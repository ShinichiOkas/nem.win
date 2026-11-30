// NemWin: 起動の口の本体（Launch.h）。files-state.md §4・W-23・W-25・W-27。
#include "NemWin/Launch.h"

#include "NemCore/FileIO.h"
#include "NemCore/Persist.h"
#include "NemCore/RemoteServer.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cwctype>
#include <iterator>
#include <string>

namespace nem::launch {

std::wstring instanceSuffix(const std::wstring& stateDirectory, const std::wstring& defaultDirectory) {
    auto normalized = [](std::wstring s) {
        for (auto& ch : s) ch = ch == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(ch));
        while (!s.empty() && s.back() == L'\\') s.pop_back();
        return s;
    };
    const std::wstring dir = normalized(stateDirectory);
    if (dir.empty() || dir == normalized(defaultDirectory)) return L"";
    unsigned long long hash = 14695981039346656037ULL; // FNV-1a
    for (wchar_t ch : dir) { hash ^= static_cast<unsigned long long>(ch); hash *= 1099511628211ULL; }
    std::wstring out = L".";
    for (int shift = 60; shift >= 0; shift -= 4) out += L"0123456789abcdef"[(hash >> shift) & 0xF];
    return out;
}

namespace {

const wchar_t* kMainWindowClass = L"NemWinMain";
const wchar_t* kMutexName = L"Local\\nem.win.instance";

std::wstring defaultStateDirectory() {
    std::wstring home;
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &p)) && p) home = p;
    if (p) CoTaskMemFree(p);
    return home.empty() ? home : home + L"\\.nem";
}

// この起動の接尾辞。NEM_HOME を指定していなければ空（利用者のふだんの nem）。
std::wstring currentInstanceSuffix() {
    wchar_t one[2] = {};
    if (GetEnvironmentVariableW(L"NEM_HOME", one, 2) == 0) return L"";
    return instanceSuffix(nemDirectory(), defaultStateDirectory());
}

bool isDecimal(const std::wstring& s) {
    if (s.empty()) return false;
    for (wchar_t c : s) if (c < L'0' || c > L'9') return false;
    return true;
}

std::optional<long long> parseInteger(const std::wstring& s) {
    if (!isDecimal(s) || s.size() > 18) return std::nullopt;
    long long v = 0;
    for (wchar_t c : s) v = v * 10 + (c - L'0');
    return v;
}

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

bool startsWithNoCase(const std::wstring& s, const wchar_t* prefix) {
    std::wstring p(prefix);
    if (s.size() < p.size()) return false;
    return lower(s.substr(0, p.size())) == lower(p);
}

int hexValue(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

// `file:///C:/x` → `C:/x`、`file://server/share/x` → `\\server\share\x`。
std::wstring fileUrlToPath(const std::wstring& afterScheme) {
    // afterScheme は "//..." の後ろから（ホスト部を含む）
    std::wstring s = afterScheme;
    if (s.rfind(L"//", 0) == 0) s = s.substr(2);
    size_t slash = s.find(L'/');
    std::wstring host = (slash == std::wstring::npos) ? s : s.substr(0, slash);
    std::wstring rest = (slash == std::wstring::npos) ? L"" : s.substr(slash);
    std::wstring decodedRest = percentDecode(rest);
    if (host.empty() || lower(host) == L"localhost") {
        // "/C:/x" → "C:/x"
        if (decodedRest.size() >= 3 && decodedRest[0] == L'/' && std::iswalpha(decodedRest[1]) && decodedRest[2] == L':')
            return decodedRest.substr(1);
        return decodedRest;
    }
    // UNC
    std::wstring unc = L"\\\\" + percentDecode(host) + decodedRest;
    for (auto& c : unc) if (c == L'/') c = L'\\';
    return unc;
}

} // namespace

// ---- OpenRequest ----

Value OpenRequest::toArgs() const {
    Value a = Value::obj();
    a.set(L"path", Value::string(path));
    if (line) a.set(L"line", Value::integer(*line));
    if (column) a.set(L"column", Value::integer(*column));
    return a;
}

Value OpenRequest::toRemoteRequest() const {
    Value r = Value::obj();
    r.set(L"command", Value::string(L"find-file"));
    r.set(L"args", toArgs());
    return r;
}

// ---- パーセント符号化 ----

std::wstring percentDecode(const std::wstring& s) {
    std::string bytes;
    bytes.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        wchar_t c = s[i];
        if (c == L'%' && i + 2 < s.size()) {
            int hi = hexValue(s[i + 1]), lo = hexValue(s[i + 2]);
            if (hi >= 0 && lo >= 0) { bytes.push_back(static_cast<char>(hi * 16 + lo)); i += 2; continue; }
        }
        if (c < 0x80) { bytes.push_back(static_cast<char>(c)); continue; }
        // 非 ASCII はそのまま UTF-8 に
        std::string u = wideToUtf8(std::wstring(1, c));
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s.size()) { u = wideToUtf8(s.substr(i, 2)); ++i; }
        bytes += u;
    }
    return utf8ToWide(bytes);
}

std::wstring percentEncode(const std::wstring& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string in = wideToUtf8(s);
    std::string out;
    for (unsigned char b : in) {
        bool keep = (b >= '0' && b <= '9') || (b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') ||
                    b == '.' || b == '/' || b == '~' || b == '_' || b == '-';
        if (keep) { out.push_back(static_cast<char>(b)); continue; }
        out.push_back('%'); out.push_back(hex[b >> 4]); out.push_back(hex[b & 15]);
    }
    return utf8ToWide(out);
}

// ---- URL（§4.3） ----

std::optional<OpenRequest> parseNemacUrl(const std::wstring& url) {
    // file:// は path だけの要求に
    if (startsWithNoCase(url, L"file:")) {
        std::wstring p = fileUrlToPath(url.substr(5));
        if (p.empty() || !isAbsolutePath(p)) return std::nullopt;
        OpenRequest r; r.path = absolutePath(p, L"");
        return r;
    }
    if (!startsWithNoCase(url, L"nemac:")) return std::nullopt;
    std::wstring rest = url.substr(6);
    if (rest.rfind(L"//", 0) == 0) rest = rest.substr(2);
    // ホスト
    size_t q = rest.find_first_of(L"?/");
    std::wstring host = (q == std::wstring::npos) ? rest : rest.substr(0, q);
    if (lower(host) != L"open") return std::nullopt;
    size_t qm = rest.find(L'?');
    if (qm == std::wstring::npos) return std::nullopt;
    std::wstring query = rest.substr(qm + 1);
    size_t hash = query.find(L'#');
    if (hash != std::wstring::npos) query = query.substr(0, hash);

    OpenRequest r;
    bool hasPath = false;
    size_t pos = 0;
    while (pos <= query.size()) {
        size_t amp = query.find(L'&', pos);
        std::wstring kv = (amp == std::wstring::npos) ? query.substr(pos) : query.substr(pos, amp - pos);
        size_t eq = kv.find(L'=');
        std::wstring key = lower(kv.substr(0, eq));
        std::wstring val = (eq == std::wstring::npos) ? L"" : kv.substr(eq + 1);
        if (key == L"path") { r.path = percentDecode(val); hasPath = true; }
        else if (key == L"line") { r.line = parseInteger(percentDecode(val)); }
        else if (key == L"column") { r.column = parseInteger(percentDecode(val)); }
        if (amp == std::wstring::npos) break;
        pos = amp + 1;
    }
    if (!hasPath || r.path.empty()) return std::nullopt;
    // Windows の絶対パス: ドライブ文字か UNC（files-state.md §4.3 の Windows の案）
    if (!isAbsolutePath(r.path)) return std::nullopt;
    r.path = absolutePath(r.path, L"");
    return r;
}

// ---- 引数（§4.2） ----

std::vector<OpenRequest> parseArguments(const std::vector<std::wstring>& args, const std::wstring& cwd) {
    std::vector<OpenRequest> out;
    std::optional<long long> pendingLine;
    for (const std::wstring& a : args) {
        if (a.empty()) continue;
        // `+N`: 直後の 1 つのファイルの行。`+` だけ・数でないものはファイル名として扱う。
        if (a[0] == L'+' && a.size() > 1 && isDecimal(a.substr(1))) {
            pendingLine = parseInteger(a.substr(1));
            continue;
        }
        // `-` で始まるものは OS のフラグとして飛ばす（独自の `--…` は作らない・W-25）
        if (a[0] == L'-') { continue; }
        if (startsWithNoCase(a, L"nemac:") || startsWithNoCase(a, L"file:")) {
            auto r = parseNemacUrl(a);
            if (r) {
                if (pendingLine && !r->line) r->line = pendingLine;
                out.push_back(*r);
            }
            pendingLine.reset();
            continue;
        }
        OpenRequest r;
        r.path = absolutePath(a, cwd);   // `~`・相対・`/`→`\`・UNC（`\\wsl$\…` はそのまま・W-27）
        r.line = pendingLine;
        pendingLine.reset();
        out.push_back(std::move(r));
    }
    return out; // 末尾の `+N` だけなら捨てる
}

std::vector<OpenRequest> parseCommandLine(const wchar_t* commandLine) {
    std::vector<std::wstring> args;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(commandLine ? commandLine : L"", &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
        LocalFree(argv);
    }
    wchar_t cwd[MAX_PATH * 4] = {};
    DWORD n = GetCurrentDirectoryW(static_cast<DWORD>(std::size(cwd)), cwd);
    return parseArguments(args, (n > 0 && n < std::size(cwd)) ? std::wstring(cwd, n) : std::wstring());
}

// ---- 単一インスタンス ----

const wchar_t* SingleInstance::mutexName() {
    static const std::wstring name = kMutexName + currentInstanceSuffix();
    return name.c_str();
}

SingleInstance::SingleInstance() {
    HANDLE h = CreateMutexW(nullptr, FALSE, mutexName());
    handle_ = h;
    // 既にあれば ERROR_ALREADY_EXISTS（ハンドルは取れる。閉じれば十分）
    first_ = (h != nullptr) && (GetLastError() != ERROR_ALREADY_EXISTS);
}

SingleInstance::~SingleInstance() {
    if (handle_) CloseHandle(static_cast<HANDLE>(handle_));
}

// ---- WM_COPYDATA のペイロード ----

std::string encodeCopyData(const std::vector<OpenRequest>& requests) {
    std::string out;
    for (const auto& r : requests) {
        out += wideToUtf8(r.toRemoteRequest().jsonString());
        out.push_back('\n');
    }
    return out;
}

std::vector<OpenRequest> decodeCopyData(const std::string& payloadUtf8) {
    std::vector<OpenRequest> out;
    size_t pos = 0;
    while (pos < payloadUtf8.size()) {
        size_t nl = payloadUtf8.find('\n', pos);
        std::string line = (nl == std::string::npos) ? payloadUtf8.substr(pos) : payloadUtf8.substr(pos, nl - pos);
        pos = (nl == std::string::npos) ? payloadUtf8.size() : nl + 1;
        if (line.empty()) continue;
        try {
            Value v = Value::parseJson(utf8ToWide(line));
            const Value* cmd = v.get(L"command");
            const Value* args = v.get(L"args");
            if (!cmd || !cmd->isString() || cmd->s != L"find-file" || !args || !args->isObject()) continue;
            const Value* p = args->get(L"path");
            if (!p || !p->isString() || p->s.empty()) continue;
            OpenRequest r;
            r.path = p->s;
            if (const Value* l = args->get(L"line"); l && l->isInt()) r.line = l->i;
            if (const Value* c = args->get(L"column"); c && c->isInt()) r.column = c->i;
            out.push_back(std::move(r));
        } catch (const NemError&) {
            // 読めない行は捨てる
        }
    }
    return out;
}

const wchar_t* mainWindowClassName() {
    static const std::wstring name = kMainWindowClass + currentInstanceSuffix();
    return name.c_str();
}

// ---- 起動中の nem へ渡す ----

bool sendToRunningInstance(const std::vector<OpenRequest>& requests) {
    // 1. 外部操作の口（要求があるときだけ。前に出すだけなら窓へ）
    if (!requests.empty()) {
        std::wstring sock = RemoteServer::resolveSocketPath();
        if (RemoteServer::isListening(sock)) {
            bool allOk = true;
            for (const auto& r : requests) {
                try {
                    Value resp = remote_client::ask(sock, r.toRemoteRequest(), 10);
                    const Value* ok = resp.get(L"ok");
                    if (!ok || !ok->isBool() || !ok->b) { allOk = false; break; } // find-file は read でないので allow-write が nil なら ok:false
                } catch (const NemError&) {
                    allOk = false; break;
                }
            }
            if (allOk) return true;
        }
    }
    // 2. WM_COPYDATA
    HWND hwnd = FindWindowW(mainWindowClassName(), nullptr);
    if (!hwnd) return false;
    std::string payload = encodeCopyData(requests);
    COPYDATASTRUCT cds{};
    cds.dwData = static_cast<ULONG_PTR>(kCopyDataMagic);
    cds.cbData = static_cast<DWORD>(payload.size());
    cds.lpData = payload.empty() ? nullptr : const_cast<char*>(payload.data());
    LRESULT r = SendMessageW(hwnd, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds));
    return r != 0;
}

// ---- 受け側 ----

std::intptr_t onCopyData(std::intptr_t lParam, const std::function<void(const OpenRequest&)>& open,
                         const std::function<void()>& raise) {
    const COPYDATASTRUCT* cds = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
    if (!cds || cds->dwData != static_cast<ULONG_PTR>(kCopyDataMagic)) return 0;
    std::string payload;
    if (cds->lpData && cds->cbData > 0) payload.assign(static_cast<const char*>(cds->lpData), cds->cbData);
    std::vector<OpenRequest> reqs = decodeCopyData(payload);
    if (raise) raise();
    if (open) for (const auto& r : reqs) open(r);
    return 1;
}

} // namespace nem::launch
