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
PSECURITY_DESCRIPTOR privateSecurityDescriptor() {
    std::wstring sid = currentUserSidString();
    if (sid.empty()) return nullptr;
    std::wstring sddl = L"D:P(A;OICI;GA;;;SY)(A;OICI;GA;;;" + sid + L")";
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

// ---- 非整数の前処理 ----
// Value の JSON 読みは整数でない数（1.5）を誤りにするが、口では「許可の後に」数を検査して
// 「<name>: args が読めません（…）」と答える（台本 17）。行全体を落とさないよう、整数でない数の記号を
// 目印の文字列に置き換えてから読む。

const std::wstring& nonIntegerMark() {
    static const std::wstring m = std::wstring(1, L'\x01') + L"nonint";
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
            else out += L"\"" + std::wstring(L"\\u0001nonint") + L"\"";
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
    case Value::Kind::String: return v.s == nonIntegerMark();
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

std::string replyLine(const Value& o) { return wideToUtf8(o.jsonString()); }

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
std::string handleLine(const RemoteHost& h, const std::string& lineUtf8) {
    Value req;
    bool readable = true;
    try {
        req = Value::parseJson(neutralizeNonIntegers(utf8ToWide(lineUtf8)));
    } catch (const NemError&) {
        readable = false;
    }
    if (!readable || !req.isObject()) return replyLine(failure(Value::null(), L"JSON が読めません", false));

    Value id = Value::null();
    if (const Value* i = req.get(L"id")) {
        if (!(i->isString() && i->s == nonIntegerMark())) id = *i;
    }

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
    std::mutex writeMutex;
    std::atomic<bool> closed{false};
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
            int n = ::send(static_cast<SOCKET>(sock), out.data() + sent, static_cast<int>(out.size() - sent), 0);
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
            ::closesocket(static_cast<SOCKET>(sock));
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

Value RemoteServer::toolsList() const { return toolsListWith(host_); }

void RemoteServer::start() {
    ensureWinsock();
    if (running_.load()) return;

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
    if (acceptThread_.joinable()) acceptThread_.join();
    if (listenSocket_ != kInvalid) {
        ::closesocket(static_cast<SOCKET>(listenSocket_));
        listenSocket_ = kInvalid;
    }
    std::vector<std::shared_ptr<Client>> cs;
    {
        std::lock_guard<std::mutex> lk(clientsMutex_);
        cs.swap(clients_);
    }
    for (auto& c : cs) {
        c->markClosed();
        if (c->sock != kInvalid) ::shutdown(static_cast<SOCKET>(c->sock), SD_BOTH);
    }
    for (auto& c : cs) {
        if (c->thread.joinable()) c->thread.join();
        c->closeSocket();
    }
    DeleteFileW(path_.c_str());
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
}

void RemoteServer::clientLoop(std::shared_ptr<Client> c) {
    std::string buf;
    std::vector<char> chunk(65536);
    while (!c->closed.load()) {
        int n = ::recv(static_cast<SOCKET>(c->sock), chunk.data(), static_cast<int>(chunk.size()), 0);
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
            if (const Value* i = req.get(L"id")) if (!(i->isString() && i->s == nonIntegerMark())) id = *i;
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
    auto task = [shared, line, st] {
        std::string out = handleLine(shared->host, line);
        std::lock_guard<std::mutex> lk(st->m);
        st->out = std::move(out);
        st->done = true;
        st->cv.notify_all();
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

std::string ask(const std::wstring& path, const std::string& lineUtf8, int timeoutSeconds) {
    ensureWinsock();
    const std::wstring closedMsg = L"nem が起動していないか、外からの口が閉じています（" + path + L"）";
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
