// NemCore: 外部操作の口（AD-3・remote-mcp.md）の実装。Win32 の窓・描画には依存しない（Winsock2 と ACL のみ）。
#include "RemoteServer.h"
#include "nem/core/Persist.h"

#include <winsock2.h>
#include <afunix.h>
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <shlobj.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstring>
#include <regex>

namespace nem {

namespace {

constexpr std::uintptr_t kInvalid = ~static_cast<std::uintptr_t>(0);

// Winsock を最初に 1 回だけ初期化する（プロセスの終わりまで解放しない）。
void ensureWinsock() {
    static const int rc = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d);
    }();
    (void)rc;
}

std::wstring envVar(const wchar_t* name) {
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return L"";
    std::wstring v(n, L'\0');
    DWORD got = GetEnvironmentVariableW(name, v.data(), n);
    v.resize(got);
    return v;
}

// AF_UNIX のアドレスを作る。入らなければ false（sun_path は 108 バイト・NUL 込み）。
bool makeAddr(const std::wstring& path, sockaddr_un& addr) {
    std::string u8 = wideToUtf8(path);
    std::memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (u8.size() >= sizeof(addr.sun_path)) return false;
    std::memcpy(addr.sun_path, u8.data(), u8.size());
    return true;
}

std::wstring parentDirectory(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    if (p == std::wstring::npos) return L"";
    return path.substr(0, p);
}

// ---- ACL（0600・0700 に当たる: 本人と SYSTEM だけ） ----

// 現在のユーザーの SID 文字列。取れなければ空。
std::wstring currentUserSidString() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return L"";
    DWORD len = 0;
    GetTokenInformation(tok, TokenUser, nullptr, 0, &len);
    std::vector<BYTE> buf(len ? len : 1);
    std::wstring out;
    if (GetTokenInformation(tok, TokenUser, buf.data(), len, &len)) {
        auto* tu = reinterpret_cast<TOKEN_USER*>(buf.data());
        LPWSTR s = nullptr;
        if (ConvertSidToStringSidW(tu->User.Sid, &s)) {
            out = s;
            LocalFree(s);
        }
    }
    CloseHandle(tok);
    return out;
}

// 本人と SYSTEM だけに限る、継承を切った DACL の記述子（SDDL）。呼び手が LocalFree する。
PSECURITY_DESCRIPTOR privateSecurityDescriptor(bool withOwner = false) {
    std::wstring sid = currentUserSidString();
    if (sid.empty()) return nullptr;
    std::wstring sddl = (withOwner ? L"O:" + sid : std::wstring()) + L"D:P(A;OICI;GA;;;SY)(A;OICI;GA;;;" + sid + L")";
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr)) return nullptr;
    return sd;
}

// ディレクトリを（中間も含め）本人と SYSTEM だけの ACL で作る。既にあれば触らない（mac の createDirectory と同じ）。
bool createPrivateDirectory(const std::wstring& dir) {
    if (dir.empty()) return true;
    DWORD attr = GetFileAttributesW(dir.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES) return true;
    PSECURITY_DESCRIPTOR sd = privateSecurityDescriptor();
    if (!sd) return false;
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    int r = SHCreateDirectoryExW(nullptr, dir.c_str(), &sa);
    LocalFree(sd);
    return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS;
}

// 既にあるファイル（ソケット）に、継承を切った同じ ACL を付ける。
bool protectFile(const std::wstring& path) {
    PSECURITY_DESCRIPTOR sd = privateSecurityDescriptor();
    if (!sd) return false;
    BOOL present = FALSE, defaulted = FALSE;
    PACL dacl = nullptr;
    bool ok = false;
    if (GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted) && present && dacl) {
        DWORD r = SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
                                        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                        nullptr, nullptr, dacl, nullptr);
        ok = (r == ERROR_SUCCESS);
    }
    LocalFree(sd);
    return ok;
}

// ---- 名前付きパイプ（§6.3: NEM_SOCKET が \\.\pipe\ で始まるとき） ----
// 同じハンドルの読みと書きが詰まらないよう、重ね合わせで読み書きする。

bool isPipePath(const std::wstring& path) { return path.size() > 9 && _wcsnicmp(path.c_str(), L"\\\\.\\pipe\\", 9) == 0; }

// 重ね合わせの 1 回の接続待ち・読み・書き。stop（手で戻すイベント。無ければ null）が立つか timeoutMs を過ぎたら取り消す。
// 戻り値は移したバイト数（失敗は -1）
enum class PipeOp { Connect, Read, Write };
int pipeIo(HANDLE h, PipeOp op, char* data, DWORD len, HANDLE stop, DWORD timeoutMs = INFINITE) {
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) return -1;
    struct Guard { HANDLE e; ~Guard() { CloseHandle(e); } } guard{ov.hEvent};
    BOOL ok = op == PipeOp::Connect ? ConnectNamedPipe(h, &ov)
              : op == PipeOp::Read  ? ReadFile(h, data, len, nullptr, &ov)
                                    : WriteFile(h, data, len, nullptr, &ov);
    if (!ok) {
        const DWORD e = GetLastError();
        if (op == PipeOp::Connect && e == ERROR_PIPE_CONNECTED) return 0;
        if (e != ERROR_IO_PENDING) return -1;
    }
    const HANDLE waits[2] = {ov.hEvent, stop};
    if (WaitForMultipleObjects(stop ? 2 : 1, waits, FALSE, timeoutMs) != WAIT_OBJECT_0) CancelIoEx(h, &ov);
    DWORD done = 0;
    if (!GetOverlappedResult(h, &ov, &done, TRUE)) return -1;
    return static_cast<int>(done);
}

// 待ち受けのパイプを 1 つ作る（本人と SYSTEM だけ・持ち主は本人・遠隔は拒む）。first は同じ名前が既にあれば失敗する
HANDLE createPipeInstance(const std::wstring& path, bool first) {
    PSECURITY_DESCRIPTOR sd = privateSecurityDescriptor(true);
    if (!sd) return INVALID_HANDLE_VALUE;
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    HANDLE h = CreateNamedPipeW(path.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
                                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, &sa);
    const DWORD e = GetLastError();
    LocalFree(sd);
    SetLastError(e);
    return h;
}

// つないだ相手のパイプの持ち主が本人か（同じ名前を先に作った別のユーザーに要求を送らない）
bool pipeOwnedByMe(HANDLE h) {
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetSecurityInfo(h, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &sd) != ERROR_SUCCESS)
        return false;
    bool same = false;
    LPWSTR text = nullptr;
    if (owner && ConvertSidToStringSidW(owner, &text)) {
        same = currentUserSidString() == text;
        LocalFree(text);
    }
    LocalFree(sd);
    return same;
}

// ---- 非整数の前処理 ----
// Value の JSON 読みは整数でない数（1.5）を誤りにするが、口では「許可の後に」数を検査して
// 「<name>: args が読めません（…）」と答える（台本 17）。行全体を落とさないよう、整数でない数の記号を
// 目印の文字列に置き換えてから読む。

const std::wstring& nonIntegerMark() {
    static const std::wstring m = std::wstring(1, L'\x01') + L"nonint:";  // 後ろに元の数の書き方が続く
    return m;
}

std::wstring neutralizeNonIntegers(const std::wstring& t) {
    std::wstring out;
    out.reserve(t.size());
    bool inStr = false;
    for (size_t i = 0; i < t.size();) {
        wchar_t c = t[i];
        if (inStr) {
            out += c;
            ++i;
            if (c == L'\\' && i < t.size()) { out += t[i]; ++i; }
            else if (c == L'"') inStr = false;
            continue;
        }
        if (c == L'"') { inStr = true; out += c; ++i; continue; }
        if (c == L'-' || (c >= L'0' && c <= L'9')) {
            size_t j = i;
            if (t[j] == L'-' || t[j] == L'+') ++j;
            bool frac = false;
            while (j < t.size()) {
                wchar_t d = t[j];
                if (d >= L'0' && d <= L'9') { ++j; continue; }
                if (d == L'.' || d == L'e' || d == L'E') { frac = true; ++j; if (j < t.size() && (t[j] == L'-' || t[j] == L'+') && (d == L'e' || d == L'E')) ++j; continue; }
                break;
            }
            std::wstring tok = t.substr(i, j - i);
            bool integral = true;
            if (frac) {
                try {
                    double d = std::stod(tok);
                    long long ll = static_cast<long long>(d);
                    integral = std::isfinite(d) && std::fabs(d) < 9.2e18 && static_cast<double>(ll) == d;
                } catch (...) { integral = true; } // 読めない数は Value の読みに任せる（JSON が読めません）
            }
            if (integral) out += tok;
            else out += L"\"" + std::wstring(L"\\u0001nonint:") + tok + L"\"";
            i = j;
            continue;
        }
        out += c;
        ++i;
    }
    return out;
}

bool containsNonInteger(const Value& v) {
    switch (v.kind) {
    case Value::Kind::String: return v.s.rfind(nonIntegerMark(), 0) == 0;
    case Value::Kind::List:
        for (const auto& e : v.list) if (containsNonInteger(e)) return true;
        return false;
    case Value::Kind::Object:
        for (const auto& kv : v.object) if (containsNonInteger(kv.second)) return true;
        return false;
    default: return false;
    }
}

// 口の共有の状態（受け付けたスレッドと主スレッドに渡した仕事が、サーバーの寿命と無関係に使えるよう shared_ptr で持つ）
struct Shared {
    RemoteHost host;
};

bool allowedWith(const RemoteHost& h, const std::wstring& name) {
    if (!h.exists || !h.exists(name)) return false;
    if (h.implemented && !h.implemented(name)) return false;
    if (RemoteServer::neverCommands().count(name)) return false;
    if (RemoteServer::readCommands().count(name)) return true;
    return h.allowWrite && h.allowWrite();
}

// 要求の id に整数でない数があれば、目印の文字列を元の数の書き方に戻す（id は任意の JSON 値をそのまま写す・§2.3）
std::wstring withOriginalId(std::wstring json, const Value& id) {
    const std::wstring asRead = id.jsonString();
    const std::wstring head = Value::string(nonIntegerMark()).jsonString();
    const std::wstring open = head.substr(0, head.size() - 1);
    std::wstring restored = asRead;
    for (size_t at = restored.find(open); at != std::wstring::npos; at = restored.find(open, at + 1)) {
        const size_t begin = at + open.size();
        const size_t end = restored.find(L'"', begin);
        if (end == std::wstring::npos) break;
        const std::wstring number = restored.substr(begin, end - begin);
        // 相手が目印で始まる文字列を送っても、JSON の数でなければ戻さない（壊れた JSON の行を返さない）
        static const std::wregex jsonNumber(L"-?(0|[1-9][0-9]*)(\\.[0-9]+)?([eE][-+]?[0-9]+)?");
        if (!std::regex_match(number, jsonNumber)) continue;
        restored.replace(at, end + 1 - at, number);
    }
    if (restored == asRead) return json;
    const std::wstring member = L"\"id\":";
    const size_t at = json.find(member + asRead);
    if (at != std::wstring::npos) json.replace(at, member.size() + asRead.size(), member + restored);
    return json;
}

std::string replyLine(const Value& o) {
    const Value* id = o.get(L"id");
    return wideToUtf8(id ? withOriginalId(o.jsonString(), *id) : o.jsonString());
}

Value failure(const Value& id, const std::wstring& msg, bool withId = true) {
    Value o = Value::obj();
    if (withId) o.set(L"id", id);
    o.set(L"ok", Value::boolean(false));
    o.set(L"error", Value::string(msg));
    return o;
}

Value toolsListWith(const RemoteHost& h) {
    std::vector<std::wstring> names = h.names ? h.names() : std::vector<std::wstring>{};
    std::sort(names.begin(), names.end());
    Value list = Value::array();
    for (const auto& n : names) {
        if (!allowedWith(h, n)) continue;
        if (h.schema) list.list.push_back(h.schema(n));
    }
    return list;
}

// 1 行の要求を処理して 1 行の応答（UTF-8）を返す（主スレッドで呼ぶ）。
// asyncReply があれば、非同期の本体を持つコマンド（S-29）は応答を保留する: deferred を true にして空の文字列を返し、応答は後で asyncReply を呼んで渡す
// （主スレッドから。呼ぶのは 1 回）。asyncReply が無ければ、いつもその場で値を作って返す（同期）。
std::string handleLine(const RemoteHost& h, const std::string& lineUtf8, const std::function<void(std::string)>* asyncReply = nullptr,
                       bool* deferred = nullptr) {
    Value req;
    bool readable = true;
    try {
        req = Value::parseJson(neutralizeNonIntegers(utf8ToWide(lineUtf8)));
    } catch (const NemError&) {
        readable = false;
    }
    if (!readable || !req.isObject()) return replyLine(failure(Value::null(), L"JSON が読めません", false));

    Value id = Value::null();
    if (const Value* i = req.get(L"id")) id = *i;

    const Value* method = req.get(L"method");
    if (method && method->isString() && method->s == L"tools") {
        Value o = Value::obj();
        o.set(L"id", id);
        o.set(L"ok", Value::boolean(true));
        o.set(L"write", Value::boolean(h.allowWrite && h.allowWrite()));
        o.set(L"result", toolsListWith(h));
        return replyLine(o);
    }

    const Value* cmd = req.get(L"command");
    if (!cmd || !cmd->isString()) return replyLine(failure(id, L"command が要ります"));
    const std::wstring name = cmd->s;
    if (!h.exists || !h.exists(name)) return replyLine(failure(id, name + L" は定義されていません"));
    if (!allowedWith(h, name)) {
        return replyLine(failure(id, name + L" は外からは呼べません（読むだけのコマンドに限っています。書き換えを許すなら nem で M-x set-option remote-allow-write t）"));
    }

    Value args = Value::obj();
    if (const Value* a = req.get(L"args")) {
        if (!a->isNull()) {
            // 読めない値（整数でない数など）を黙って捨てない
            if (!a->isObject() || containsNonInteger(*a)) {
                return replyLine(failure(id, name + L": args が読めません（オブジェクトで、数は整数だけ）"));
            }
            args = *a;
        }
    }

    // call-command で包んでも、中のコマンドに同じ許可を当てる（never のものを通さない）
    if (name == L"call-command") {
        std::wstring inner;
        if (const Value* n = args.get(L"name")) if (n->isString()) inner = n->s;
        if (!allowedWith(h, inner)) return replyLine(failure(id, inner + L" は外からは呼べません"));
    }

    if (asyncReply && h.callAsync && deferred) {
        try {
            const std::function<void(std::string)> reply = *asyncReply;
            const std::function<void()> redisplay = h.redisplay;
            if (h.callAsync(name, args, [reply, redisplay, id](bool ok, Value result, std::wstring error) {
                    if (redisplay) redisplay();
                    Value o = Value::obj();
                    o.set(L"id", id);
                    o.set(L"ok", Value::boolean(ok));
                    if (ok) o.set(L"result", std::move(result));
                    else o.set(L"error", Value::string(error));
                    reply(replyLine(o));
                })) {
                *deferred = true;
                return std::string();
            }
        } catch (const NemError& e) {
            return replyLine(failure(id, e.message));
        } catch (const std::exception& e) {
            return replyLine(failure(id, utf8ToWide(e.what())));
        }
    }

    try {
        Value v = h.call ? h.call(name, args) : Value::null();
        if (h.redisplay) h.redisplay();
        Value o = Value::obj();
        o.set(L"id", id);
        o.set(L"ok", Value::boolean(true));
        o.set(L"result", v);
        return replyLine(o);
    } catch (const NemError& e) {
        return replyLine(failure(id, e.message));
    } catch (const std::exception& e) {
        return replyLine(failure(id, utf8ToWide(e.what())));
    }
}

} // namespace

// ---- 静的な表 ----

const std::set<std::wstring>& RemoteServer::readCommands() {
    static const std::set<std::wstring> s = {
        L"buffer-list", L"buffer-info", L"buffer-lines", L"search-lines", L"buffer-substring", L"buffer-name",
        L"point", L"region", L"window-list", L"frame-list", L"current-message", L"mode-info", L"describe-command",
        L"get-option", L"list-options", L"project-info", L"dired-list", L"kbd-macro-contents", L"ai-status", L"pwd",
        L"terminal-screen", L"minibuffer-history", L"completing-read-candidates", L"describe-coding-system",
        L"sleep-for", L"buffer-string",
    };
    return s;
}

const std::set<std::wstring>& RemoteServer::neverCommands() {
    static const std::set<std::wstring> s = {
        L"save-buffers-kill-terminal", L"llm-set-api-key", L"ui-key-event", L"ui-mouse-event",
    };
    return s;
}

// ---- つなぎ先 ----

std::wstring RemoteServer::defaultSocketPath() {
    // 状態の置き場（NEM_HOME か %USERPROFILE%\.nem）の nem.sock。環境変数がどちらも無いときだけ OS に聞く
    const std::wstring dir = nem::core::nemDirectory();
    if (!dir.empty()) return dir + L"\\nem.sock";
    std::wstring home;
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &p)) && p) {
        home = p;
        CoTaskMemFree(p);
    }
    return home + L"\\.nem\\nem.sock";
}

bool RemoteServer::socketPathFromEnvironment(std::wstring& out) {
    std::wstring v = envVar(L"NEM_SOCKET");
    if (v.empty()) return false;
    out = v;
    return true;
}

std::wstring RemoteServer::resolveSocketPath() {
    std::wstring p;
    if (socketPathFromEnvironment(p)) return p;
    return defaultSocketPath();
}

bool RemoteServer::isListening(const std::wstring& path) {
    if (isPipePath(path)) return WaitNamedPipeW(path.c_str(), 1) || GetLastError() == ERROR_SEM_TIMEOUT;
    ensureWinsock();
    sockaddr_un addr;
    if (!makeAddr(path, addr)) return false;
    SOCKET s = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) return false;
    bool ok = ::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
    ::closesocket(s);
    return ok;
}

// ---- クライアント 1 つ ----

struct RemoteServer::Client {
    std::uintptr_t sock = kInvalid;
    bool pipe = false;  // sock は名前付きパイプのハンドル
    std::mutex writeMutex;
    std::atomic<bool> closed{false};
    HANDLE stopEvent = nullptr;         // 口を閉じる合図（パイプの読み書きの待ちを解く。持ち主はサーバー）
    std::atomic<bool> finished{false};
    std::thread thread;

    // 1 行（LF は足す）を送る。閉じていれば捨てる。
    void sendLine(const std::string& line) {
        std::lock_guard<std::mutex> lk(writeMutex);
        if (closed.load() || sock == kInvalid) return;
        std::string out = line;
        out += '\n';
        size_t sent = 0;
        while (sent < out.size()) {
            int n = pipe ? pipeIo(reinterpret_cast<HANDLE>(sock), PipeOp::Write, out.data() + sent, static_cast<DWORD>(out.size() - sent), stopEvent)
                         : ::send(static_cast<SOCKET>(sock), out.data() + sent, static_cast<int>(out.size() - sent), 0);
            if (n <= 0) return;
            sent += static_cast<size_t>(n);
        }
    }
    void markClosed() {
        std::lock_guard<std::mutex> lk(writeMutex);
        closed.store(true);
    }
    void closeSocket() {
        std::lock_guard<std::mutex> lk(writeMutex);
        closed.store(true);
        if (sock != kInvalid) {
            if (pipe) CloseHandle(reinterpret_cast<HANDLE>(sock));
            else ::closesocket(static_cast<SOCKET>(sock));
            sock = kInvalid;
        }
    }
};

// ---- サーバー ----

RemoteServer::RemoteServer(RemoteHost host, std::wstring path)
    : host_(std::move(host)), path_(std::move(path)) {}

RemoteServer::~RemoteServer() { stop(); }

bool RemoteServer::allowed(const std::wstring& name) const { return allowedWith(host_, name); }

std::string RemoteServer::handle(const std::string& lineUtf8) const { return handleLine(host_, lineUtf8); }

std::wstring RemoteServer::neutralizeNonIntegerNumbers(const std::wstring& json) { return neutralizeNonIntegers(json); }

std::wstring RemoteServer::restoreId(const std::wstring& json, const Value& id) { return withOriginalId(json, id); }

Value RemoteServer::toolsList() const { return toolsListWith(host_); }

void RemoteServer::start() {
    ensureWinsock();
    if (running_.load()) return;

    if (isPipePath(path_)) {
        if (path_.size() > 256) throw NemError(L"ソケットのパスが長すぎます: " + path_);
        const HANDLE h = createPipeInstance(path_, true);
        if (h == INVALID_HANDLE_VALUE) {
            const DWORD e = GetLastError();
            if (isListening(path_) || e == ERROR_ACCESS_DENIED || e == ERROR_PIPE_BUSY)
                throw NemError(L"ほかの nem が " + path_ + L" で受けています");
            throw NemError(L"ソケットを開けません: " + path_ + L"（Windows " + std::to_wstring(e) + L"）");
        }
        pipeStop_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!pipeStop_) {
            CloseHandle(h);
            throw NemError(L"ソケットを開けません: " + path_ + L"（Windows " + std::to_wstring(GetLastError()) + L"）");
        }
        listenSocket_ = reinterpret_cast<std::uintptr_t>(h);
        running_.store(true);
        acceptThread_ = std::thread([this] { acceptPipeLoop(); });
        return;
    }

    // 1. 親ディレクトリを作る（本人と SYSTEM だけの ACL。0700 に当たる）
    std::wstring dir = parentDirectory(path_);
    if (!createPrivateDirectory(dir)) throw NemError(L"ソケットを開けません: " + path_ + L"（ディレクトリを作れません）");

    // 2. ほかの nem が生きて受けていれば奪わない。死んだ残りだけ消す
    sockaddr_un addr;
    if (!makeAddr(path_, addr)) throw NemError(L"ソケットのパスが長すぎます: " + path_);
    if (isListening(path_)) throw NemError(L"ほかの nem が " + path_ + L" で受けています");
    DeleteFileW(path_.c_str());

    // 3. socket → bind → ACL（chmod 0600 に当たる）→ listen
    SOCKET s = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) throw NemError(L"ソケットを作れません");
    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        int e = WSAGetLastError();
        ::closesocket(s);
        throw NemError(L"ソケットを開けません: " + path_ + L"（WSA " + std::to_wstring(e) + L"）");
    }
    if (!protectFile(path_)) {
        ::closesocket(s);
        DeleteFileW(path_.c_str());
        throw NemError(L"ソケットを開けません: " + path_ + L"（アクセス権を設定できません）");
    }
    ::listen(s, 8);
    listenSocket_ = s;
    running_.store(true);
    acceptThread_ = std::thread([this] { acceptLoop(); });
}

void RemoteServer::stop() {
    if (!running_.exchange(false)) return;
    if (pipeStop_) SetEvent(static_cast<HANDLE>(pipeStop_));  // パイプの待ち受けと読み書きを解く
    if (acceptThread_.joinable()) acceptThread_.join();
    const bool pipes = isPipePath(path_);
    if (listenSocket_ != kInvalid) {
        if (pipes) CloseHandle(reinterpret_cast<HANDLE>(listenSocket_));
        else ::closesocket(static_cast<SOCKET>(listenSocket_));
        listenSocket_ = kInvalid;
    }
    std::vector<std::shared_ptr<Client>> cs;
    {
        std::lock_guard<std::mutex> lk(clientsMutex_);
        cs.swap(clients_);
    }
    for (auto& c : cs) {
        c->markClosed();
        if (!c->pipe && c->sock != kInvalid) ::shutdown(static_cast<SOCKET>(c->sock), SD_BOTH);
    }
    for (auto& c : cs) {
        if (c->thread.joinable()) c->thread.join();
        c->closeSocket();
    }
    if (pipeStop_) {
        CloseHandle(static_cast<HANDLE>(pipeStop_));
        pipeStop_ = nullptr;
    }
    if (!pipes) DeleteFileW(path_.c_str());
}

void RemoteServer::acceptPipeLoop() {
    while (running_.load()) {
        if (listenSocket_ == kInvalid) {  // 次の待ち受けを作れなかった: 少し待って作り直す
            const HANDLE h = createPipeInstance(path_, false);
            if (h == INVALID_HANDLE_VALUE) { Sleep(200); continue; }
            listenSocket_ = reinterpret_cast<std::uintptr_t>(h);
        }
        const HANDLE h = reinterpret_cast<HANDLE>(listenSocket_);
        const bool connected = pipeIo(h, PipeOp::Connect, nullptr, 0, static_cast<HANDLE>(pipeStop_)) >= 0;
        if (!running_.load()) break;  // 待ち受けのハンドルは stop が閉じる
        // 先に次の待ち受けを作る（名前が途切れて、ほかの者が作れる間を空けない）
        const HANDLE next = createPipeInstance(path_, false);
        listenSocket_ = next == INVALID_HANDLE_VALUE ? kInvalid : reinterpret_cast<std::uintptr_t>(next);
        if (!connected) {  // つなぐ前に相手が閉じたなど
            CloseHandle(h);
            continue;
        }
        auto c = std::make_shared<Client>();
        c->pipe = true;
        c->stopEvent = static_cast<HANDLE>(pipeStop_);
        c->sock = reinterpret_cast<std::uintptr_t>(h);
        serve(c);
    }
}

void RemoteServer::serve(std::shared_ptr<Client> c) {
    {
        std::lock_guard<std::mutex> lk(clientsMutex_);
        // 終わったクライアントを片付ける
        for (auto it = clients_.begin(); it != clients_.end();) {
            if ((*it)->finished.load()) {
                if ((*it)->thread.joinable()) (*it)->thread.join();
                it = clients_.erase(it);
            } else {
                ++it;
            }
        }
        clients_.push_back(c);
    }
    c->thread = std::thread([this, c] { clientLoop(c); });
}

void RemoteServer::acceptLoop() {
    while (running_.load()) {
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(static_cast<SOCKET>(listenSocket_), &rs);
        timeval tv{0, 200 * 1000};
        int r = ::select(0, &rs, nullptr, nullptr, &tv);
        if (r <= 0) continue;
        SOCKET cs = ::accept(static_cast<SOCKET>(listenSocket_), nullptr, nullptr);
        if (cs == INVALID_SOCKET) continue;
        auto c = std::make_shared<Client>();
        c->sock = cs;
        serve(c);
    }
}

void RemoteServer::clientLoop(std::shared_ptr<Client> c) {
    std::string buf;
    std::vector<char> chunk(65536);
    while (!c->closed.load()) {
        int n = c->pipe ? pipeIo(reinterpret_cast<HANDLE>(c->sock), PipeOp::Read, chunk.data(), static_cast<DWORD>(chunk.size()), c->stopEvent)
                        : ::recv(static_cast<SOCKET>(c->sock), chunk.data(), static_cast<int>(chunk.size()), 0);
        if (n <= 0) break; // 相手が閉じた（またはエラー）
        buf.append(chunk.data(), static_cast<size_t>(n));
        size_t nl;
        while ((nl = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, nl);
            buf.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            process(c, line);
        }
    }
    c->closeSocket();
    c->finished.store(true);
}

void RemoteServer::process(std::shared_ptr<Client> c, const std::string& line) {
    // sleep-for は主スレッドを止めずに待ち、時間が来てから返す（§2.5）。allowed の判定も登録簿の実行も通さない。
    {
        Value req;
        bool ok = true;
        try { req = Value::parseJson(neutralizeNonIntegers(utf8ToWide(line))); } catch (const NemError&) { ok = false; }
        const Value* cmd = ok && req.isObject() ? req.get(L"command") : nullptr;
        if (cmd && cmd->isString() && cmd->s == L"sleep-for") {
            long long secs = 1;
            if (const Value* a = req.get(L"args")) {
                if (const Value* s = a->get(L"seconds")) if (s->isInt()) secs = s->i;
            }
            secs = std::max<long long>(0, std::min<long long>(10, secs));
            Value id = Value::null();
            if (const Value* i = req.get(L"id")) id = *i;
            Value o = Value::obj();
            o.set(L"id", id);
            o.set(L"ok", Value::boolean(true));
            o.set(L"result", Value::null());
            std::string reply = replyLine(o);
            // 検査中の相手が閉じたらやめる（50 ms ごとに見る）。サーバーには触らない
            std::thread([c, reply, secs] {
                auto until = std::chrono::steady_clock::now() + std::chrono::seconds(secs);
                while (std::chrono::steady_clock::now() < until) {
                    if (c->closed.load()) return;
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                c->sendLine(reply);
            }).detach();
            return;
        }
    }

    // ほかは主スレッドで 1 件ずつ処理する（runOnMain）。結果を待つあいだも相手が閉じたら諦める。
    struct State {
        std::mutex m;
        std::condition_variable cv;
        bool done = false;
        std::string out;
    };
    auto st = std::make_shared<State>();
    auto shared = std::make_shared<Shared>();
    shared->host = host_;
    // 値が後で届くコマンド（pattern つきの grep。S-29）は、主スレッドを止めずに待つ: 応答は終わりに届き、この接続の読み手だけがそれまで待つ
    // （ほかの接続・主スレッドの打鍵・タイマー・描画は進む）。同じ接続では、応答が出るまで次の要求を読まない。
    auto task = [shared, line, st] {
        const std::function<void(std::string)> finish = [st](std::string out) {
            std::lock_guard<std::mutex> lk(st->m);
            st->out = std::move(out);
            st->done = true;
            st->cv.notify_all();
        };
        bool deferred = false;
        std::string out = handleLine(shared->host, line, &finish, &deferred);
        if (!deferred) finish(std::move(out));
    };
    if (host_.runOnMain) {
        host_.runOnMain(task);
    } else {
        static std::mutex inlineMutex;
        std::lock_guard<std::mutex> lk(inlineMutex);
        task();
    }
    std::unique_lock<std::mutex> lk(st->m);
    while (!st->done) {
        if (c->closed.load()) return;
        st->cv.wait_for(lk, std::chrono::milliseconds(50));
    }
    std::string out = std::move(st->out);
    lk.unlock();
    c->sendLine(out);
}

// ---- つなぐ側 ----

namespace remote_client {

// 名前付きパイプへ 1 行送って 1 行受ける
std::string askPipe(const std::wstring& path, const std::string& lineUtf8, int timeoutSeconds, const std::wstring& closedMsg) {
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 20 && h == INVALID_HANDLE_VALUE; ++i) {
        h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                        FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (h == INVALID_HANDLE_VALUE && (GetLastError() != ERROR_PIPE_BUSY || !WaitNamedPipeW(path.c_str(), 100))) {
            if (GetLastError() != ERROR_SEM_TIMEOUT) break;
        }
    }
    if (h == INVALID_HANDLE_VALUE) throw NemError(closedMsg);
    struct Guard { HANDLE h; ~Guard() { CloseHandle(h); } } guard{h};
    if (!pipeOwnedByMe(h)) throw NemError(closedMsg);
    const DWORD ms = static_cast<DWORD>(timeoutSeconds) * 1000;
    std::string out = lineUtf8;
    out += '\n';
    size_t sent = 0;
    while (sent < out.size()) {
        int n = pipeIo(h, PipeOp::Write, out.data() + sent, static_cast<DWORD>(out.size() - sent), nullptr, ms);
        if (n <= 0) throw NemError(L"nem から応答がありません");
        sent += static_cast<size_t>(n);
    }
    std::string data;
    std::vector<char> chunk(65536);
    while (data.find('\n') == std::string::npos) {
        int n = pipeIo(h, PipeOp::Read, chunk.data(), static_cast<DWORD>(chunk.size()), nullptr, ms);
        if (n <= 0) break;
        data.append(chunk.data(), static_cast<size_t>(n));
    }
    size_t nl = data.find('\n');
    if (nl == std::string::npos) throw NemError(L"nem から応答がありません");
    return data.substr(0, nl);
}

std::string ask(const std::wstring& path, const std::string& lineUtf8, int timeoutSeconds) {
    ensureWinsock();
    const std::wstring closedMsg = L"nem が起動していないか、外からの口が閉じています（" + path + L"）";
    if (isPipePath(path)) return askPipe(path, lineUtf8, timeoutSeconds, closedMsg);
    sockaddr_un addr;
    if (!makeAddr(path, addr)) throw NemError(closedMsg);
    SOCKET s = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) throw NemError(L"ソケットを作れません");
    struct Guard { SOCKET s; ~Guard() { ::closesocket(s); } } guard{s};
    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) throw NemError(closedMsg);
    DWORD ms = static_cast<DWORD>(timeoutSeconds) * 1000;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));

    std::string out = lineUtf8;
    out += '\n';
    size_t sent = 0;
    while (sent < out.size()) {
        int n = ::send(s, out.data() + sent, static_cast<int>(out.size() - sent), 0);
        if (n <= 0) throw NemError(L"nem から応答がありません");
        sent += static_cast<size_t>(n);
    }
    std::string data;
    std::vector<char> chunk(65536);
    while (data.find('\n') == std::string::npos) {
        int n = ::recv(s, chunk.data(), static_cast<int>(chunk.size()), 0);
        if (n <= 0) break;
        data.append(chunk.data(), static_cast<size_t>(n));
    }
    size_t nl = data.find('\n');
    if (nl == std::string::npos) throw NemError(L"nem から応答がありません");
    return data.substr(0, nl);
}

Value ask(const std::wstring& path, const Value& request, int timeoutSeconds) {
    std::string reply = ask(path, wideToUtf8(request.jsonString()), timeoutSeconds);
    try {
        return Value::parseJson(utf8ToWide(reply));
    } catch (const NemError&) {
        throw NemError(L"nem から応答がありません");
    }
}

} // namespace remote_client

// ---- 文字列の規則 ----

std::wstring remoteResultText(const Value& v) {
    switch (v.kind) {
    case Value::Kind::Null: return L"ok";
    case Value::Kind::String: return v.s;
    case Value::Kind::Bool: return v.b ? L"true" : L"false";
    case Value::Kind::Int: return std::to_wstring(v.i);
    default: return v.jsonString(); // 配列・オブジェクト: 鍵を整列した JSON（/ はエスケープしない）
    }
}

std::wstring mcpToolName(const std::wstring& n) {
    std::wstring out;
    for (size_t i = 0; i < n.size(); ++i) {
        wchar_t ch = n[i];
        if (ch == L'+') {
            out += L"plus";
        } else if ((ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9') || ch == L'_' || ch == L'-') {
            out += ch;
        } else {
            // サロゲートペアは 1 文字として 1 つの `_` にする
            if (ch >= 0xD800 && ch <= 0xDBFF && i + 1 < n.size() && n[i + 1] >= 0xDC00 && n[i + 1] <= 0xDFFF) ++i;
            out += L'_';
        }
    }
    if (out.size() > 64) out.resize(64);
    return out;
}

} // namespace nem
