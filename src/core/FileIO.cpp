// NemCore: ファイルの読み書き（files-state.md §3）とパスの表記（W-10）の実装。
#include "nem/core/FileIO.h"
#include "nem/Base.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

namespace nem::core {

namespace {

bool isSep(wchar_t c) { return c == L'\\' || c == L'/'; }

bool startsWithNoCase(const std::wstring& s, const std::wstring& prefix) {
    if (s.size() < prefix.size()) return false;
    return CompareStringOrdinal(s.c_str(), static_cast<int>(prefix.size()), prefix.c_str(),
                                static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL;
}

// ルート（`C:\`・`\\server\share`）か。
bool isRootPath(const std::wstring& p) {
    if (p.size() == 3 && p[1] == L':' && isSep(p[2])) return true;
    if (p.size() >= 2 && isSep(p[0]) && isSep(p[1])) {
        // \\server\share の区切りの数が 3 以下ならルート
        int seps = 0;
        for (size_t i = 2; i < p.size(); ++i) if (isSep(p[i])) ++seps;
        return seps <= 1;
    }
    return false;
}

// シンボリックリンクなら指す先（置き換えでリンクが普通のファイルに化けて、指す先が古いまま残らないように）。
std::wstring linkTarget(const std::wstring& absPath) {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(osPath(absPath).c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return absPath;
    FindClose(f);
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || fd.dwReserved0 != IO_REPARSE_TAG_SYMLINK) return absPath;
    HANDLE h = CreateFileW(osPath(absPath).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return absPath;
    std::wstring out(32768, L'\0');
    const DWORD n = GetFinalPathNameByHandleW(h, out.data(), static_cast<DWORD>(out.size()), VOLUME_NAME_DOS);
    CloseHandle(h);
    if (n == 0 || n >= out.size()) return absPath;
    out.resize(n);
    return out;
}

void ensureDirectory(const std::wstring& dir) {
    if (dir.empty() || isRootPath(dir) || isDirectory(dir)) return;
    ensureDirectory(directoryOf(dir));
    if (!CreateDirectoryW(osPath(dir).c_str(), nullptr)) {
        const DWORD e = GetLastError();
        if (e != ERROR_ALREADY_EXISTS) throw NemError(dir + L" に書けません: " + win32ErrorMessage(e));
    }
}

} // namespace

// ---- パス ----

// OS に渡す形。長いパス（MAX_PATH の手前から）は \\?\ を付ける（付けないと「無いファイル」に見え、開くと空になる）。
std::wstring osPath(const std::wstring& p) {
    if (p.size() < 240 || p.compare(0, 4, L"\\\\?\\") == 0) return p;
    if (p.size() >= 3 && p[1] == L':' && isSep(p[2])) return L"\\\\?\\" + p;
    if (p.size() >= 2 && isSep(p[0]) && isSep(p[1])) return L"\\\\?\\UNC\\" + p.substr(2);
    return p;
}

std::wstring homeDirectory() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0 || n >= std::size(buf)) return L"";
    std::wstring h(buf, n);
    while (h.size() > 3 && isSep(h.back())) h.pop_back();
    return h;
}

std::wstring expandTilde(const std::wstring& path) {
    if (path.empty() || path[0] != L'~') return path;
    if (path.size() == 1) return homeDirectory();
    if (isSep(path[1])) return homeDirectory() + L"\\" + path.substr(2);
    return path;
}

bool isAbsolutePath(const std::wstring& path) {
    if (path.size() >= 3 && ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
        path[1] == L':' && isSep(path[2])) return true;
    if (path.size() >= 2 && isSep(path[0]) && isSep(path[1])) return true;
    return false;
}

std::wstring absolutePath(const std::wstring& path, const std::wstring& baseDir) {
    std::wstring p = expandTilde(path);
    if (!isAbsolutePath(p)) {
        std::wstring base = expandTilde(baseDir);
        if (base.empty()) {
            wchar_t cwd[MAX_PATH * 4];
            const DWORD n = GetCurrentDirectoryW(static_cast<DWORD>(std::size(cwd)), cwd);
            base = (n > 0 && n < std::size(cwd)) ? std::wstring(cwd, n) : L"";
        }
        if (!base.empty() && !isSep(base.back())) base += L'\\';
        p = base + p;
    }
    // `.`・`..` を解き、`/` を `\` に
    std::wstring full;
    {
        DWORD n = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
        if (n == 0) {
            full = p;
        } else {
            full.resize(n);
            n = GetFullPathNameW(p.c_str(), n, full.data(), nullptr);
            full.resize(n);
        }
    }
    for (auto& c : full) if (c == L'/') c = L'\\';
    if (full.size() >= 2 && full[1] == L':' && full[0] >= L'a' && full[0] <= L'z') full[0] = static_cast<wchar_t>(full[0] - L'a' + L'A');
    while (full.size() > 1 && isSep(full.back()) && !isRootPath(full)) full.pop_back();
    return full;
}

std::wstring startupDirectory(const std::wstring& cwd, const std::wstring& systemRoot) {
    std::wstring d = cwd;
    while (d.size() > 1 && isSep(d.back()) && !isRootPath(d)) d.pop_back();
    if (d.empty() || isRootPath(d)) return homeDirectory();
    if (!systemRoot.empty() && startsWithNoCase(d, systemRoot) && (d.size() == systemRoot.size() || isSep(d[systemRoot.size()])))
        return homeDirectory();
    return d;
}

namespace {
// 起動用のコマンド（nem）で起こしたか: 起こした親がコンソールを持つ（コマンドプロンプト・PowerShell などで打った）。
// エクスプローラー・スタートメニュー・タスクバーからの起動では親にコンソールが無い。付いたらすぐ放し、
// 標準の入出力は元に戻す（後で起こす子に、放したコンソールの口を引き継がせない）
bool startedFromCommandLine() {
    const DWORD ids[] = {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
    HANDLE saved[3];
    for (int i = 0; i < 3; ++i) saved[i] = GetStdHandle(ids[i]);
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return false;
    FreeConsole();
    for (int i = 0; i < 3; ++i) SetStdHandle(ids[i], saved[i]);
    return true;
}
}  // namespace

std::wstring startupDirectory() {
    wchar_t cwd[MAX_PATH * 4] = {};
    const DWORD n = GetCurrentDirectoryW(static_cast<DWORD>(std::size(cwd)), cwd);
    wchar_t root[MAX_PATH] = {};
    const UINT r = GetSystemWindowsDirectoryW(root, MAX_PATH);
    std::wstring typed = (n > 0 && n < std::size(cwd)) ? std::wstring(cwd, n) : std::wstring();
    std::wstring d = startupDirectory(typed, (r > 0 && r < MAX_PATH) ? std::wstring(root, r) : std::wstring());
    // 起動用のコマンドで起こせば、打ったディレクトリのまま（ルートやシステムの場所でも。concepts §2.8）。
    // 置き換わる時だけ、起こし方を調べる
    while (typed.size() > 1 && isSep(typed.back()) && !isRootPath(typed)) typed.pop_back();
    if (!typed.empty() && d != typed && startedFromCommandLine()) return typed;
    return d;
}

std::wstring substituteTypedPath(const std::wstring& typed) {
    const size_t n = typed.size();
    size_t start = 0;
    for (size_t i = 1; i < n; ++i) {
        if (!isSep(typed[i - 1])) continue;
        const wchar_t c = typed[i];
        const bool letter = (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z');
        const bool drive = letter && i + 1 < n && typed[i + 1] == L':' && (i + 2 == n || isSep(typed[i + 2]));
        const bool home = c == L'~' && (i + 1 == n || isSep(typed[i + 1]));
        const bool unc = c == L'\\' && i + 1 < n && typed[i + 1] == L'\\';
        if (drive || home || unc) {
            start = i;
            if (unc) ++i; // UNC の 2 文字目から数え直さない
        }
    }
    return typed.substr(start);
}

std::wstring displayPath(const std::wstring& absPath) {
    const std::wstring home = homeDirectory();
    if (home.empty()) return absPath;
    if (CompareStringOrdinal(absPath.c_str(), -1, home.c_str(), -1, TRUE) == CSTR_EQUAL) return L"~";
    if (startsWithNoCase(absPath, home + L"\\")) return L"~/" + absPath.substr(home.size() + 1);
    return absPath;
}

std::wstring fileNameOf(const std::wstring& path) {
    size_t i = path.size();
    while (i > 0 && isSep(path[i - 1])) --i;
    const size_t end = i;
    while (i > 0 && !isSep(path[i - 1])) --i;
    return path.substr(i, end - i);
}

std::wstring directoryOf(const std::wstring& path) {
    if (isRootPath(path)) return path;
    size_t i = path.size();
    while (i > 0 && isSep(path[i - 1])) --i;
    while (i > 0 && !isSep(path[i - 1])) --i;
    std::wstring d = path.substr(0, i);
    while (d.size() > 1 && isSep(d.back()) && !isRootPath(d)) d.pop_back();
    return d;
}

std::wstring toSlashes(const std::wstring& path) {
    std::wstring s = path;
    for (auto& c : s) if (c == L'\\') c = L'/';
    return s;
}

// ---- OS のファイル ----

std::wstring win32ErrorMessage(unsigned long code) {
    wchar_t* buf = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, code, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::wstring m;
    if (n > 0 && buf) {
        m.assign(buf, n);
        LocalFree(buf);
    } else {
        m = L"error " + std::to_wstring(code);
    }
    while (!m.empty() && (m.back() == L'\r' || m.back() == L'\n' || m.back() == L' ')) m.pop_back();
    return m;
}

bool fileExists(const std::wstring& absPath) {
    return GetFileAttributesW(osPath(absPath).c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool isDirectory(const std::wstring& absPath) {
    const DWORD a = GetFileAttributesW(osPath(absPath).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

std::optional<std::vector<unsigned char>> readFileBytes(const std::wstring& absPath) {
    HANDLE h = CreateFileW(osPath(absPath).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return std::nullopt;
        throw NemError(L"Cannot read " + absPath + L": " + win32ErrorMessage(e));
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size)) {
        const DWORD e = GetLastError();
        CloseHandle(h);
        throw NemError(L"Cannot read " + absPath + L": " + win32ErrorMessage(e));
    }
    std::vector<unsigned char> out(static_cast<size_t>(size.QuadPart));
    size_t done = 0;
    while (done < out.size()) {
        DWORD got = 0;
        const DWORD want = static_cast<DWORD>(std::min<size_t>(out.size() - done, 1u << 30));
        if (!ReadFile(h, out.data() + done, want, &got, nullptr)) {
            const DWORD e = GetLastError();
            CloseHandle(h);
            throw NemError(L"Cannot read " + absPath + L": " + win32ErrorMessage(e));
        }
        if (got == 0) break;
        done += got;
    }
    out.resize(done);
    CloseHandle(h);
    return out;
}

void writeFileAtomic(const std::wstring& absPath, const std::vector<unsigned char>& bytes) {
    ensureDirectory(directoryOf(absPath));
    const std::wstring target = linkTarget(absPath);
    // 名前が長いファイルは、後ろに足すと名前の長さの上限を超えて保存できないので、同じフォルダの短い名前にする
    const std::wstring suffix = L".nem-tmp-" + std::to_wstring(GetCurrentProcessId());
    const std::wstring tmp = osPath(fileNameOf(target).size() < 220 ? target + suffix : directoryOf(target) + L"\\" + suffix);
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) throw NemError(absPath + L" に書けません: " + win32ErrorMessage(GetLastError()));
    // どの段で失敗しても元のファイルは置き換えない（一杯のディスク・切れた共有は確定や閉じる時に初めて分かることがある）
    auto fail = [&](DWORD e) {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        DeleteFileW(tmp.c_str());
        throw NemError(absPath + L" に書けません: " + win32ErrorMessage(e));
    };
    size_t done = 0;
    while (done < bytes.size()) {
        DWORD put = 0;
        const DWORD want = static_cast<DWORD>(std::min<size_t>(bytes.size() - done, 1u << 30));
        if (!WriteFile(h, bytes.data() + done, want, &put, nullptr)) fail(GetLastError());
        if (put == 0) fail(ERROR_DISK_FULL);
        done += put;
    }
    if (!FlushFileBuffers(h)) fail(GetLastError());
    const BOOL closed = CloseHandle(h);
    h = INVALID_HANDLE_VALUE;
    if (!closed) fail(GetLastError());
    const std::wstring dest = osPath(target);
    // 置き換えで隠し・システムの属性が消えないように
    const DWORD old = GetFileAttributesW(dest.c_str());
    if (old != INVALID_FILE_ATTRIBUTES && (old & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)))
        SetFileAttributesW(tmp.c_str(), old & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE));
    // 在るファイルは ReplaceFileW で置き換える（個別の権限・代替データストリーム・属性・作成日時を引き継ぐ）
    if (old != INVALID_FILE_ATTRIBUTES &&
        ReplaceFileW(dest.c_str(), tmp.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS | REPLACEFILE_IGNORE_ACL_ERRORS, nullptr, nullptr))
        return;
    // 新しいファイルと、ReplaceFileW が使えない置き場（一部のファイルシステム・共有）
    if (!MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD e = GetLastError();
        // 元のファイルがその名前に無いときは、書いた中身（一時ファイル）を消さない
        if (old != INVALID_FILE_ATTRIBUTES && GetFileAttributesW(dest.c_str()) == INVALID_FILE_ATTRIBUTES)
            throw NemError(absPath + L" に書けません: " + win32ErrorMessage(e) + L"（書いた中身は " + tmp + L" にあります）");
        fail(e);
    }
}

std::optional<unsigned long long> lastWriteTime(const std::wstring& absPath) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(osPath(absPath).c_str(), GetFileExInfoStandard, &d)) return std::nullopt;
    ULARGE_INTEGER t;
    t.LowPart = d.ftLastWriteTime.dwLowDateTime;
    t.HighPart = d.ftLastWriteTime.dwHighDateTime;
    return t.QuadPart;
}

namespace {

// 消す直前に「ごみ箱へ移せる」ことを確かめる。FOF_NOCONFIRMATION の下では、ごみ箱の無い場所のものは
// 何も尋ねずに完全に消えるので、TSF_DELETE_RECYCLE_IF_POSSIBLE が立っていなければ止める。
// 移した先（ごみ箱の中の実体のパス）も覚える。呼び出しの間だけ生きるので参照は数えない。
class RecycleOnlySink final : public IFileOperationProgressSink {
public:
    bool refused = false;
    std::wstring recycledPath;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IFileOperationProgressSink)) {
            *out = static_cast<IFileOperationProgressSink*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE StartOperations() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD flags, IShellItem*) override {
        if (flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) return S_OK;
        refused = true;
        return E_ABORT;
    }
    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD, IShellItem*, HRESULT, IShellItem* newlyCreated) override {
        PWSTR path = nullptr;
        if (newlyCreated && SUCCEEDED(newlyCreated->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
            if (recycledPath.empty()) recycledPath = path; // ディレクトリは先に中身の通知が来ることがある
            CoTaskMemFree(path);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResetTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PauseTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResumeTimer() override { return S_OK; }
};

} // namespace

std::wstring moveToTrash(const std::wstring& absPath) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool uninit = SUCCEEDED(init); // RPC_E_CHANGED_MODE なら既に初期化済み（Uninitialize しない）
    auto fail = [&](HRESULT hr) {
        if (uninit) CoUninitialize();
        throw NemError(absPath + L" をごみ箱へ移せません: " + win32ErrorMessage(static_cast<unsigned long>(hr)));
    };
    IFileOperation* op = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&op));
    if (FAILED(hr)) fail(hr);
    hr = op->SetOperationFlags(FOF_NO_UI | FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE);
    if (FAILED(hr)) { op->Release(); fail(hr); }
    IShellItem* item = nullptr;
    hr = SHCreateItemFromParsingName(absPath.c_str(), nullptr, IID_PPV_ARGS(&item));
    if (FAILED(hr)) { op->Release(); fail(hr); }
    RecycleOnlySink sink;
    hr = op->DeleteItem(item, &sink);
    item->Release();
    if (FAILED(hr)) { op->Release(); fail(hr); }
    hr = op->PerformOperations();
    BOOL aborted = FALSE;
    op->GetAnyOperationsAborted(&aborted);
    op->Release();
    if (sink.refused) {
        if (uninit) CoUninitialize();
        throw NemError(absPath + L" をごみ箱へ移せません: この場所はごみ箱を使えません（消していません）");
    }
    if (FAILED(hr)) fail(hr);
    if (aborted) fail(E_ABORT);
    if (uninit) CoUninitialize();
    return sink.recycledPath;
}

// ---- バッファのファイルの状態 ----

LoadResult loadFile(const std::wstring& absPath, std::optional<Encoding> forced) {
    LoadResult r;
    std::optional<std::vector<unsigned char>> bytes = readFileBytes(absPath);
    if (!bytes.has_value()) {
        r.existed = false;
        r.coding = FileCoding::defaults();
        return r;
    }
    r.existed = true;
    try {
        DecodeResult d = decodeFileBytes(*bytes, forced);
        r.text = std::move(d.text);
        r.coding = d.coding;
        if (r.coding.encoding == Encoding::Cp932) r.originals = cp932Originals(*bytes, r.coding.lineEnding);
    } catch (const NemError& e) {
        throw NemError(L"Cannot read " + absPath + L": " + e.message);
    }
    r.lastWrite = lastWriteTime(absPath).value_or(0);
    return r;
}

bool modifiedOutside(const FileState& st) {
    if (!st.path.has_value() || st.lastWrite == 0) return false;
    auto t = lastWriteTime(*st.path);
    return t.has_value() && *t != st.lastWrite;
}

std::vector<unsigned char> encodeForSave(const std::wstring& text, const FileState& st) {
    return encodeFileBytesKeeping(text, st.coding, st.originals.get());
}

void saveToFile(FileState& st, const std::wstring& text) {
    if (!st.path.has_value()) throw NemError(L"Buffer has no file（path を与える）");
    const auto bytes = encodeForSave(text, st);
    writeFileAtomic(*st.path, bytes);
    st.lastWrite = lastWriteTime(*st.path).value_or(0);
    if (fileEvents().saved) fileEvents().saved(*st.path);
}

// ---- §4.1 開く要求（起動の口の OpenRequest::toArgs() が作る引数を受ける側） ----

OpenArgs parseOpenArgs(const Value& args, const std::wstring& baseDir) {
    OpenArgs o;
    if (args.isString()) {
        // 旧い呼び方（文字列 1 つ）はそれを path とみなす
        o.path = absolutePath(args.s, baseDir);
        return o;
    }
    const Value* p = args.get(L"path");
    if (!p || !p->isString() || p->s.empty()) throw NemError(L"path を与える");
    o.path = absolutePath(p->s, baseDir);
    if (const Value* l = args.get(L"line"); l && l->kind == Value::Kind::Int) o.line = l->i;
    if (const Value* c = args.get(L"column"); c && c->kind == Value::Kind::Int) o.column = c->i;
    return o;
}



FileEvents& fileEvents() {
    static FileEvents ev;
    return ev;
}

void notifyFileOpened(const std::wstring& absPath) {
    if (fileEvents().opened) fileEvents().opened(absPath);
}

std::wstring setBufferFileCodingSystem(FileState& st, const std::optional<std::wstring>& coding, const std::optional<std::wstring>& eol) {
    FileCoding c = st.coding;
    if (coding.has_value() && !coding->empty()) {
        ParsedCodingName p = parseCodingName(*coding);
        c.encoding = p.encoding;
        c.bom = (p.encoding == Encoding::Utf8) ? p.bom : false;
        if (p.lineEnding.has_value()) c.lineEnding = *p.lineEnding;
    }
    if (eol.has_value() && !eol->empty()) c.lineEnding = parseEolName(*eol); // eol が勝つ
    st.coding = c;
    st.saveExplicit = c;
    return c.name();
}

namespace {

LoadResult reread(FileState& st, std::optional<Encoding> forced) {
    if (!st.path.has_value()) throw NemError(L"このバッファは読み直せません");
    LoadResult r = loadFile(*st.path, forced);
    // 無いファイルは「空の新規」として読めてしまう。読み直しでは誤りにする（本文を空で置き換えない。nem.mac も読めずに誤り）
    if (!r.existed) throw NemError(L"ファイルが無いので読み直せません: " + *st.path);
    st.lastWrite = r.lastWrite;
    st.originals = r.originals;
    st.coding = st.saveExplicit.has_value() ? *st.saveExplicit : r.coding;
    return r;
}

} // namespace

LoadResult revertWithCoding(FileState& st, const std::optional<std::wstring>& coding) {
    // 読めなかったら、覚えている文字コードは呼ぶ前のまま（nem.mac と同じ）
    const FileState before = st;
    try {
        if (coding.has_value() && !coding->empty()) {
            ParsedCodingName p = parseCodingName(*coding); // -with-signature・-dos は読むときには使わない
            st.readExplicit = p.encoding;
            st.saveExplicit.reset();
            return reread(st, p.encoding);
        }
        st.readExplicit.reset();
        return reread(st, std::nullopt);
    } catch (const NemError&) {
        st = before;
        throw;
    }
}

LoadResult revertBuffer(FileState& st) {
    return reread(st, st.readExplicit);
}

CodingDescription describeCoding(const FileCoding& c) {
    return CodingDescription{c.codingName(), c.eolName(), c.encoding == Encoding::Utf8 && c.bom, c.name()};
}

std::wstring uniqueBufferName(const std::wstring& base, const std::vector<std::wstring>& existing) {
    auto taken = [&](const std::wstring& n) { return std::find(existing.begin(), existing.end(), n) != existing.end(); };
    if (!taken(base)) return base;
    for (int k = 2;; ++k) {
        const std::wstring n = base + L"<" + std::to_wstring(k) + L">";
        if (!taken(n)) return n;
    }
}

} // namespace nem::core

namespace nem::core {

std::vector<std::pair<std::wstring, bool>> listDirectory(const std::wstring& absDir) {
    std::vector<std::pair<std::wstring, bool>> r;
    std::wstring pattern = absDir;
    if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') pattern += L'\\';
    pattern += L'*';
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return r;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        r.emplace_back(n, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return r;
}

}  // namespace nem::core
