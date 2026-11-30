// NemCore: Dired。features.md §1。Win32 の窓・描画には依存しない（kernel32・shlwapi・shell32 の IFileOperation）。
#include "NemCore/Dired.h"

#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace nem {

namespace {

long long fileTimeToUnix(const FILETIME& ft) {
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return static_cast<long long>(u.QuadPart / 10000000ULL) - 11644473600LL;
}

bool isSep(wchar_t c) { return c == L'\\' || c == L'/'; }

std::wstring stripTrailingSep(const std::wstring& p) {
    std::wstring r = p;
    while (r.size() > 3 && isSep(r.back())) r.pop_back();
    if (r.size() == 2 && r[1] == L':') r += L'\\';
    return r;
}

std::wstring joinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    if (isSep(dir.back())) return dir + name;
    return dir + L"\\" + name;
}

std::wstring lastName(const std::wstring& p) {
    std::wstring d = stripTrailingSep(p);
    if (d.size() == 3 && d[1] == L':') return L"";
    size_t pos = d.find_last_of(L"\\/");
    return pos == std::wstring::npos ? d : d.substr(pos + 1);
}

std::optional<std::wstring> parentDir(const std::wstring& p) {
    std::wstring d = stripTrailingSep(p);
    if (d.size() == 3 && d[1] == L':') return std::nullopt;
    size_t pos = d.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return std::nullopt;
    if (pos == 2 && d[1] == L':') return d.substr(0, 3);
    if (pos == 0) return std::nullopt;
    return d.substr(0, pos);
}

bool isDirectory(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring homeDir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH);
    return n ? stripTrailingSep(std::wstring(buf, n)) : L"";
}

std::wstring abbreviateHome(const std::wstring& path) {
    std::wstring home = homeDir();
    if (!home.empty() && path.size() >= home.size() && _wcsnicmp(path.c_str(), home.c_str(), home.size()) == 0 &&
        (path.size() == home.size() || isSep(path[home.size()]))) {
        return L"~" + path.substr(home.size());
    }
    return path;
}

bool toTrash(const std::wstring& path) {
    // W-19 の表: ごみ箱は IFileOperation（FOFX_RECYCLEONDELETE）。
    bool ok = false;
    HRESULT hrInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOperation* op = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&op)))) {
        op->SetOperationFlags(FOF_NO_UI | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION | FOF_SILENT);
        IShellItem* item = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            if (SUCCEEDED(op->DeleteItem(item, nullptr)) && SUCCEEDED(op->PerformOperations())) {
                BOOL aborted = FALSE;
                op->GetAnyOperationsAborted(&aborted);
                ok = !aborted && !exists(path);
            }
            item->Release();
        }
        op->Release();
    }
    if (SUCCEEDED(hrInit)) CoUninitialize();
    return ok;
}

bool deleteRecursive(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return false;
    if ((a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW(joinPath(path, L"*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                std::wstring n = fd.cFileName;
                if (n == L"." || n == L"..") continue;
                deleteRecursive(joinPath(path, n));
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        return RemoveDirectoryW(path.c_str()) != 0;
    }
    if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), a & ~FILE_ATTRIBUTE_READONLY);
    if (a & FILE_ATTRIBUTE_DIRECTORY) return RemoveDirectoryW(path.c_str()) != 0;
    return DeleteFileW(path.c_str()) != 0;
}

bool copyRecursive(const std::wstring& from, const std::wstring& to) {
    if (isDirectory(from)) {
        if (!CreateDirectoryW(to.c_str(), nullptr)) return false;
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW(joinPath(from, L"*").c_str(), &fd);
        bool ok = true;
        if (h != INVALID_HANDLE_VALUE) {
            do {
                std::wstring n = fd.cFileName;
                if (n == L"." || n == L"..") continue;
                if (!copyRecursive(joinPath(from, n), joinPath(to, n))) ok = false;
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        return ok;
    }
    return CopyFileW(from.c_str(), to.c_str(), TRUE) != 0;
}

} // namespace

// ---- 書式 ----

int naturalCompare(const std::wstring& a, const std::wstring& b) {
    return StrCmpLogicalW(a.c_str(), b.c_str());
}

std::wstring formatDiredSize(unsigned long long bytes) {
    if (bytes < 1024) return std::to_wstring(bytes);
    static const wchar_t* units = L"KMGT";
    double v = static_cast<double>(bytes);
    int u = -1;
    while (v >= 1024.0 && u < 3) { v /= 1024.0; ++u; }
    wchar_t buf[32];
    if (v < 10.0) std::swprintf(buf, 32, L"%.1f%lc", v, units[u]);
    else std::swprintf(buf, 32, L"%.0f%lc", v, units[u]);
    return buf;
}

std::wstring formatDiredTime(long long unixSeconds) {
    std::time_t t = static_cast<std::time_t>(unixSeconds);
    std::tm tm{};
    localtime_s(&tm, &t);
    wchar_t buf[32];
    std::wcsftime(buf, 32, L"%Y-%m-%d %H:%M", &tm);
    return buf;
}

std::wstring formatIso8601Utc(long long unixSeconds) {
    std::time_t t = static_cast<std::time_t>(unixSeconds);
    std::tm tm{};
    gmtime_s(&tm, &t);
    wchar_t buf[32];
    std::wcsftime(buf, 32, L"%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

std::wstring formatDiredLine(const DiredEntry& e) {
    std::wstring line;
    line += e.flagged ? L"D" : L" ";
    line += L" ";
    line += e.symlink ? L"l" : (e.dir ? L"d" : L"-");
    line += e.readOnly ? L"r-xr-xr-x" : L"rwxrwxrwx"; // W-19
    line += L"  ";
    std::wstring size = formatDiredSize(e.size);
    if (size.size() < 7) line += std::wstring(7 - size.size(), L' ');
    line += size;
    line += L"  ";
    line += formatDiredTime(e.modifiedUnix);
    line += L"  ";
    if (line.size() < static_cast<size_t>(kDiredNameColumn)) line += std::wstring(static_cast<size_t>(kDiredNameColumn) - line.size(), L' ');
    line += e.name;
    if (e.dir) line += L"/";
    return line;
}

std::wstring formatDiredHeader(const std::wstring& directory) {
    return L"  " + abbreviateHome(directory) + L":";
}

std::vector<DiredEntry> readDirectory(const std::wstring& directory) {
    std::vector<DiredEntry> out;
    DiredEntry up;
    up.name = L"..";
    up.dir = true;
    {
        std::optional<std::wstring> parent = parentDir(directory);
        std::wstring target = parent ? *parent : directory;
        WIN32_FILE_ATTRIBUTE_DATA ad{};
        if (GetFileAttributesExW(target.c_str(), GetFileExInfoStandard, &ad)) {
            up.modifiedUnix = fileTimeToUnix(ad.ftLastWriteTime);
            up.readOnly = (ad.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
        }
    }
    out.push_back(up);
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileExW(joinPath(directory, L"*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        DiredEntry e;
        e.name = n;
        e.symlink = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && fd.dwReserved0 == IO_REPARSE_TAG_SYMLINK;
        e.dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (e.symlink && !e.dir) e.dir = isDirectory(joinPath(directory, n)); // ディレクトリを指すリンク
        e.readOnly = (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
        e.size = (static_cast<unsigned long long>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
        e.modifiedUnix = fileTimeToUnix(fd.ftLastWriteTime);
        out.push_back(e);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

void sortDiredEntries(std::vector<DiredEntry>& entries, bool byDate) {
    if (entries.size() < 2) return;
    // `..` は常に先頭（入力の並びに依らず前へ寄せる）
    auto begin = std::stable_partition(entries.begin(), entries.end(), [](const DiredEntry& e) { return e.name == L".."; });
    if (byDate) {
        std::stable_sort(begin, entries.end(), [](const DiredEntry& a, const DiredEntry& b) {
            if (a.modifiedUnix != b.modifiedUnix) return a.modifiedUnix > b.modifiedUnix;
            return naturalCompare(a.name, b.name) < 0;
        });
    } else {
        std::stable_sort(begin, entries.end(), [](const DiredEntry& a, const DiredEntry& b) { return naturalCompare(a.name, b.name) < 0; });
    }
}

// ---- DiredState ----

std::wstring DiredState::text() const {
    std::wstring t = formatDiredHeader(directory) + L"\n";
    for (const auto& e : entries) t += formatDiredLine(e) + L"\n";
    return t;
}

const DiredEntry* DiredState::entryAtPoint() const {
    long long idx = pointLine - 2;
    if (idx < 0 || idx >= entryCount()) return nullptr;
    return &entries[static_cast<size_t>(idx)];
}

DiredEntry* DiredState::entryAtPoint() {
    long long idx = pointLine - 2;
    if (idx < 0 || idx >= entryCount()) return nullptr;
    return &entries[static_cast<size_t>(idx)];
}

// ---- DiredEngine ----

DiredEngine::DiredEngine(EditorHost& host) : host_(host) {}

std::wstring DiredEngine::normalizePath(const std::wstring& pathIn, const std::wstring& base) {
    std::wstring p = pathIn;
    if (!p.empty() && p[0] == L'~' && (p.size() == 1 || isSep(p[1]))) p = homeDir() + p.substr(1);
    bool absolute = (p.size() >= 2 && p[1] == L':') || (p.size() >= 2 && isSep(p[0]) && isSep(p[1]));
    if (!absolute && !p.empty() && isSep(p[0])) absolute = true;
    if (!absolute && !base.empty()) p = joinPath(base, p);
    wchar_t full[MAX_PATH * 4];
    DWORD n = GetFullPathNameW(p.c_str(), MAX_PATH * 4, full, nullptr);
    std::wstring r = n ? std::wstring(full, n) : p;
    if (r.size() >= 2 && r[1] == L':') r[0] = static_cast<wchar_t>(towupper(r[0])); // W-10: ドライブ文字は大文字
    return stripTrailingSep(r);
}

std::wstring DiredEngine::currentBufferName() const {
    return host_.currentBufferName ? host_.currentBufferName() : L"";
}

DiredState* DiredEngine::stateOf(const std::wstring& bufferName) {
    auto it = states_.find(bufferName);
    return it == states_.end() ? nullptr : &it->second;
}

DiredState* DiredEngine::current() { return stateOf(currentBufferName()); }

DiredState* DiredEngine::stateForDirectory(const std::wstring& directory) {
    for (auto& kv : states_) if (_wcsicmp(kv.second.directory.c_str(), directory.c_str()) == 0) return &kv.second;
    return nullptr;
}

std::wstring DiredEngine::bufferNameFor(const std::wstring& directory) const {
    std::wstring base = lastName(directory);
    base = base.empty() ? L"/" : base + L"/";
    std::wstring name = base;
    int n = 2;
    while (states_.count(name)) name = base + L"<" + std::to_wstring(n++) + L">";
    return name;
}

void DiredEngine::syncFromBuffer(DiredState& st) {
    // 正はバッファのポイント。いまのバッファが st のときだけ、ポイントの行を取り込む（C-n・goto-line などで動いた分）。
    if (!host_.currentLine || currentBufferName() != st.bufferName) return;
    long long line = host_.currentLine();
    if (line >= 1) st.pointLine = line;
}

void DiredEngine::gotoPointLine(DiredState& st) {
    if (host_.moveBufferWindowToLine) host_.moveBufferWindowToLine(st.bufferName, st.pointLine);
}

void DiredEngine::render(DiredState& st) {
    if (host_.setBufferText) host_.setBufferText(st.bufferName, st.text(), L"dired-mode");
    gotoPointLine(st);
}

void DiredEngine::refresh(DiredState& st, bool keepFlags) {
    std::map<std::wstring, bool> flags;
    std::wstring pointName;
    if (const DiredEntry* cur = st.entryAtPoint()) pointName = cur->name;
    if (keepFlags) for (const auto& e : st.entries) if (e.flagged) flags[e.name] = true;
    st.entries = readDirectory(st.directory);
    for (auto& e : st.entries) if (flags.count(e.name)) e.flagged = true; // 無くなった名前の印は捨てる
    sortDiredEntries(st.entries, st.byDate);
    st.pointLine = 2;
    for (size_t i = 0; i < st.entries.size(); ++i) if (st.entries[i].name == pointName) { st.pointLine = static_cast<long long>(i + 2); break; }
    render(st);
}

DiredState& DiredEngine::open(const std::wstring& directory) {
    if (DiredState* existing = stateForDirectory(directory)) {
        if (host_.switchToBuffer) host_.switchToBuffer(existing->bufferName);
        return *existing;
    }
    DiredState st;
    st.directory = directory;
    st.bufferName = bufferNameFor(directory);
    st.entries = readDirectory(directory);
    sortDiredEntries(st.entries, false);
    st.pointLine = 2;
    auto& ref = states_[st.bufferName] = std::move(st);
    render(ref);
    if (host_.switchToBuffer) host_.switchToBuffer(ref.bufferName);
    return ref;
}

Value DiredEngine::dired(const std::wstring& directoryIn) {
    std::wstring base = host_.currentDirectory ? host_.currentDirectory() : L".";
    std::wstring dir = normalizePath(directoryIn.empty() ? base : directoryIn, base);
    if (!isDirectory(dir)) throw NemError(L"ディレクトリではありません: " + (directoryIn.empty() ? dir : directoryIn));
    return Value::string(open(dir).bufferName);
}

Value DiredEngine::diredList() {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    Value v = Value::obj();
    v.set(L"directory", Value::string(st->directory));
    std::vector<Value> entries;
    for (const auto& e : st->entries) {
        Value o = Value::obj();
        o.set(L"name", Value::string(e.name));
        o.set(L"dir", Value::boolean(e.dir));
        o.set(L"size", Value::integer(static_cast<long long>(e.size)));
        o.set(L"modified", Value::string(formatIso8601Utc(e.modifiedUnix)));
        o.set(L"flagged", Value::boolean(e.flagged));
        entries.push_back(o);
    }
    v.set(L"entries", Value::array(entries));
    return v;
}

Value DiredEngine::flagFileDeletion(long long count) {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    for (long long i = 0; i < count; ++i) {
        if (DiredEntry* e = st->entryAtPoint()) { if (e->name != L"..") e->flagged = true; }
        if (st->pointLine < st->entryCount() + 1) ++st->pointLine;
    }
    render(*st);
    return Value::null();
}

Value DiredEngine::unmark(long long count) {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    for (long long i = 0; i < count; ++i) {
        if (DiredEntry* e = st->entryAtPoint()) e->flagged = false;
        if (st->pointLine < st->entryCount() + 1) ++st->pointLine;
    }
    render(*st);
    return Value::null();
}

Value DiredEngine::doFlaggedDelete(bool confirm) {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    std::vector<std::wstring> names;
    for (const auto& e : st->entries) if (e.flagged) names.push_back(e.name);
    if (names.empty()) { if (host_.echo) host_.echo(L"(No deletions requested)"); return Value::integer(0); }
    if (!confirm) throw NemError(L"confirm: true で消す");
    bool trash = true;
    if (host_.getOption) { auto v = host_.getOption(L"delete-by-moving-to-trash"); if (v && v->isBool()) trash = v->b; }
    long long done = 0;
    std::vector<std::wstring> failed;
    for (const auto& n : names) {
        std::wstring p = joinPath(st->directory, n);
        bool ok = trash ? toTrash(p) : deleteRecursive(p);
        if (ok) ++done; else failed.push_back(n);
    }
    refresh(*st, true); // 消せなかったものは印が残る
    if (host_.echo) {
        if (failed.empty()) {
            host_.echo((trash ? L"Moved to Trash " : L"Deleted ") + std::to_wstring(done) + (done == 1 ? L" file" : L" files"));
        } else {
            std::wstring list;
            for (size_t i = 0; i < failed.size(); ++i) { if (i) list += L", "; list += failed[i]; }
            host_.echo(std::to_wstring(done) + L" 件を消し、" + std::to_wstring(failed.size()) + L" 件は消せませんでした: " + list);
        }
    }
    return Value::integer(done);
}

Value DiredEngine::doCopy(const std::wstring& to) {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    const DiredEntry* e = st->entryAtPoint();
    if (!e || e->name == L"..") throw NemError(L"写すファイルの行で使います");
    std::wstring from = joinPath(st->directory, e->name);
    std::wstring dest = normalizePath(to, st->directory);
    if (isDirectory(dest)) dest = joinPath(dest, e->name);
    if (exists(dest)) throw NemError(L"既にあります: " + dest);
    if (!copyRecursive(from, dest)) throw NemError(L"写せません: " + dest);
    refresh(*st, true);
    if (host_.echo) host_.echo(L"Copied " + e->name + L" → " + dest);
    return Value::null();
}

Value DiredEngine::findFile() {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    const DiredEntry* e = st->entryAtPoint();
    if (!e) throw NemError(L"項目の行で使います");
    if (e->name == L"..") return upDirectory();
    std::wstring p = joinPath(st->directory, e->name);
    if (e->dir) return Value::string(open(normalizePath(p, st->directory)).bufferName);
    if (host_.openFileOtherWindow) host_.openFileOtherWindow(p, 1, 1); // 窓の切り替えは中核が決める（仮）
    return Value::string(p);
}

Value DiredEngine::upDirectory() {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    std::optional<std::wstring> parent = parentDir(st->directory);
    if (!parent) return Value::null();
    std::wstring was = lastName(st->directory);
    DiredState& up = open(*parent);
    for (size_t i = 0; i < up.entries.size(); ++i) if (_wcsicmp(up.entries[i].name.c_str(), was.c_str()) == 0) { up.pointLine = static_cast<long long>(i + 2); break; }
    gotoPointLine(up);
    return Value::string(up.bufferName);
}

Value DiredEngine::sortToggle() {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    st->byDate = !st->byDate;
    refresh(*st, true);
    if (host_.echo) host_.echo(st->byDate ? L"Dired by date" : L"Dired by name");
    return Value::null();
}

Value DiredEngine::nextLine(long long count) {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    long long target = st->pointLine + count;
    if (target < 2) target = 2;
    if (target > st->entryCount() + 1) target = st->entryCount() + 1;
    st->pointLine = target;
    gotoPointLine(*st);
    return Value::integer(st->pointLine);
}

Value DiredEngine::revert() {
    DiredState* st = current();
    if (!st) throw NemError(L"Dired のバッファで使います");
    syncFromBuffer(*st);
    refresh(*st, true);
    return Value::null();
}

Value DiredEngine::quit() {
    // quit-window は窓の役。ここでは状態を捨てず、中核が bury する（未接続なら何もしない）。
    return Value::null();
}

void DiredEngine::registerCommands(CommandRegistry& reg) {
    auto wrap = [](std::function<Value()> f) {
        return [f]() -> std::wstring { try { return f().description(); } catch (const NemError& e) { return e.message; } };
    };
    reg.define(L"dired", L"ディレクトリの一覧を開く", wrap([this] { return dired(L""); }));
    reg.define(L"dired-list", L"Dired の一覧を構造化して返す", wrap([this] { return diredList(); }));
    reg.define(L"dired-flag-file-deletion", L"消す印を付けて次の行へ", wrap([this] { return flagFileDeletion(1); }));
    reg.define(L"dired-unmark", L"印を外して次の行へ", wrap([this] { return unmark(1); }));
    reg.define(L"dired-do-flagged-delete", L"印のあるものを消す（ゴミ箱へ）", wrap([this] { return doFlaggedDelete(false); }));
    reg.define(L"dired-find-file", L"ポイントの行を開く（ディレクトリなら Dired）", wrap([this] { return findFile(); }));
    reg.define(L"dired-up-directory", L"上のディレクトリの Dired へ", wrap([this] { return upDirectory(); }));
    reg.define(L"dired-sort-toggle-or-edit", L"名前順と日付順を切り替える", wrap([this] { return sortToggle(); }));
    reg.define(L"dired-next-line", L"次の項目へ", wrap([this] { return nextLine(1); }));
    reg.define(L"dired-previous-line", L"前の項目へ", wrap([this] { return previousLine(1); }));
    reg.define(L"dired-do-copy", L"ポイントの行のファイルを写す", [this]() -> std::wstring { (void)this; return L"Copy to: "; });
}

} // namespace nem
