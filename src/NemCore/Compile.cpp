// NemCore: M-x compile と next-error。features.md §2。Win32 の窓・描画には依存しない（kernel32 だけ）。
#include "NemCore/Compile.h"
#include "NemCore/ExternalPrograms.h"
#include "NemCore/Grep.h"
#include "NemCore/Persist.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <regex>
#include <sstream>

namespace nem {

namespace {

bool isAbsolutePath(const std::wstring& p) {
    if (p.size() >= 2 && p[1] == L':') return true;
    if (p.size() >= 2 && (p[0] == L'\\' || p[0] == L'/') && (p[1] == L'\\' || p[1] == L'/')) return true;
    return false;
}

std::wstring joinPath(const std::wstring& dir, const std::wstring& rel) {
    if (dir.empty()) return rel;
    wchar_t last = dir.back();
    if (last == L'\\' || last == L'/') return dir + rel;
    return dir + L"\\" + rel;
}

// 親のディレクトリ（ルートなら nullopt）。
std::optional<std::wstring> parentOf(const std::wstring& dir) {
    std::wstring d = dir;
    while (d.size() > 3 && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
    size_t pos = d.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return std::nullopt;
    if (pos <= 2 && d.size() >= 2 && d[1] == L':') {
        std::wstring root = d.substr(0, 3); // C:\ の形
        if (root == d) return std::nullopt;
        return root;
    }
    if (pos == 0) return std::nullopt;
    return d.substr(0, pos);
}

std::vector<std::wstring> listNames(const std::wstring& dir) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileExW(joinPath(dir, L"*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        out.push_back(n);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

std::wstring readFileUtf8(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return L"";
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) s.erase(0, 3);
    return utf8ToWide(s);
}

bool writeFileUtf8(const std::wstring& path, const std::wstring& text) {
    size_t pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos) CreateDirectoryW(path.substr(0, pos).c_str(), nullptr);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    std::string u = wideToUtf8(text);
    f.write(u.data(), static_cast<std::streamsize>(u.size()));
    return static_cast<bool>(f);
}

std::wstring normalizeDir(const std::wstring& d) {
    std::wstring r = d;
    while (r.size() > 3 && (r.back() == L'\\' || r.back() == L'/')) r.pop_back();
    return r;
}

std::wstring fmtDuration(long long ms) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%.1f", static_cast<double>(ms) / 1000.0);
    return buf;
}

} // namespace

bool markerMatches(const std::wstring& marker, const std::wstring& name) {
    size_t star = marker.find(L'*');
    if (star == std::wstring::npos) return marker == name;
    std::wstring pre = marker.substr(0, star), suf = marker.substr(star + 1);
    if (name.size() < pre.size() + suf.size()) return false;
    return name.compare(0, pre.size(), pre) == 0 && name.compare(name.size() - suf.size(), suf.size(), suf) == 0;
}

std::optional<ErrorLocation> parseErrorLine(const std::wstring& line) {
    // features.md §2 の正規表現そのまま（W-12 の拡張はしない）
    static const std::wregex re(L"^(?:\\s*-->\\s*)?([^\\s:][^:\\n]*?):(\\d+)(?::(\\d+))?(?::|\\s|$)");
    std::wsmatch m;
    if (!std::regex_search(line, m, re)) return std::nullopt;
    ErrorLocation loc;
    loc.file = m[1].str();
    try {
        loc.line = std::stoll(m[2].str());
        loc.column = m[3].matched ? std::stoll(m[3].str()) : 1;
    } catch (...) { return std::nullopt; }
    return loc;
}

std::optional<std::wstring> resolveErrorFile(const std::wstring& directory, const std::wstring& file) {
    std::wstring p = isAbsolutePath(file) ? file : joinPath(directory, file);
    DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY)) return std::nullopt;
    wchar_t full[MAX_PATH * 4];
    DWORD n = GetFullPathNameW(p.c_str(), MAX_PATH * 4, full, nullptr);
    return n ? std::wstring(full, n) : p;
}

std::wstring compileTimestamp() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &t);
    wchar_t buf[32];
    std::wcsftime(buf, 32, L"%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

// ---- CompileEngine ----

CompileEngine::CompileEngine(EditorHost& host) : host_(host) {}
CompileEngine::~CompileEngine() = default;

void CompileEngine::defineProjectType(const std::wstring& name, std::vector<std::wstring> markers,
                                      std::function<std::optional<std::wstring>(const std::wstring&)> command) {
    for (auto& t : types_) {
        if (t.name == name) { t.markers = std::move(markers); t.command = std::move(command); return; } // 同じ位置で置き換える
    }
    types_.push_back(ProjectType{name, std::move(markers), std::move(command)});
}

void CompileEngine::defineProjectType(const std::wstring& name, std::vector<std::wstring> markers, const std::wstring& command) {
    defineProjectType(name, std::move(markers), [command](const std::wstring&) -> std::optional<std::wstring> { return command; });
}

std::optional<CompileEngine::ProjectInfo> CompileEngine::findProject(const std::wstring& directory) const {
    std::optional<std::wstring> dir = normalizeDir(directory);
    while (dir) {
        std::vector<std::wstring> names = listNames(*dir);
        for (const auto& t : types_) {
            bool hit = false;
            for (const auto& mk : t.markers) {
                for (const auto& n : names) if (markerMatches(mk, n)) { hit = true; break; }
                if (hit) break;
            }
            if (!hit) continue;
            std::optional<std::wstring> cmd = t.command ? t.command(*dir) : std::nullopt;
            if (cmd) return ProjectInfo{*dir, t.name, *cmd};
        }
        dir = parentOf(*dir);
    }
    return std::nullopt;
}

Value CompileEngine::projectInfo() const {
    std::wstring dir = host_.currentDirectory ? host_.currentDirectory() : L"";
    auto p = findProject(dir);
    if (!p) return Value::null();
    Value v = Value::obj();
    v.set(L"root", Value::string(p->root));
    v.set(L"type", Value::string(p->type));
    v.set(L"command", Value::string(p->command));
    return v;
}

std::pair<std::wstring, std::wstring> CompileEngine::defaultCompileCommand(const std::wstring& directory) const {
    auto p = findProject(directory);
    if (p) {
        if (auto r = rememberedCommand(p->root)) return {*r, p->root};
        return {p->command, p->root};
    }
    std::wstring d = normalizeDir(directory);
    if (auto r = rememberedCommand(d)) return {*r, d};
    return {L"make", d};
}

std::wstring CompileEngine::stateDir() const {
    if (host_.stateDirectory) return host_.stateDirectory();
    return nemDirectory(); // ~/.nem は必ずここを通す（NEM_HOME。Persist.h）
}

std::wstring CompileEngine::compileCommandsPath() const { return stateDir() + L"\\compile-commands.json"; }

std::optional<std::wstring> CompileEngine::rememberedCommand(const std::wstring& directory) const {
    std::wstring text = readFileUtf8(compileCommandsPath());
    if (text.empty()) return std::nullopt;
    try {
        Value v = Value::parseJson(text);
        if (!v.isObject()) return std::nullopt;
        std::wstring key = normalizeDir(directory);
        for (const auto& kv : v.object) {
            if (_wcsicmp(normalizeDir(kv.first).c_str(), key.c_str()) == 0 && kv.second.isString()) return kv.second.s;
        }
    } catch (...) {}
    return std::nullopt;
}

void CompileEngine::rememberCommand(const std::wstring& directory, const std::wstring& command) {
    Value v = Value::obj();
    std::wstring text = readFileUtf8(compileCommandsPath());
    if (!text.empty()) { try { Value r = Value::parseJson(text); if (r.isObject()) v = r; } catch (...) {} }
    v.set(normalizeDir(directory), Value::string(command));
    writeFileUtf8(compileCommandsPath(), v.jsonString());
}

std::wstring CompileEngine::abbreviateHome(const std::wstring& path) {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH);
    if (!n) return path;
    std::wstring home = normalizeDir(std::wstring(buf, n));
    if (path.size() >= home.size() && _wcsnicmp(path.c_str(), home.c_str(), home.size()) == 0 &&
        (path.size() == home.size() || path[home.size()] == L'\\' || path[home.size()] == L'/')) {
        return L"~" + path.substr(home.size());
    }
    return path;
}

CompilationState* CompileEngine::stateOf(const std::wstring& bufferName) {
    auto it = states_.find(bufferName);
    return it == states_.end() ? nullptr : it->second.get();
}

void CompileEngine::appendLine(CompilationState& st, const std::wstring& line) {
    st.lines.push_back(line);
    if (host_.appendToBuffer) host_.appendToBuffer(st.bufferName, line + L"\n");
}

CompilationState& CompileEngine::startInBuffer(const std::wstring& bufferName, const std::wstring& command,
                                               const std::wstring& directory, bool isGrep) {
    // 同じバッファで走っているものがあれば止めてから始める
    if (CompilationState* old = stateOf(bufferName)) {
        if (old->process && old->process->running()) { old->process->kill(); old->process->waitAndPump(nullptr, nullptr, 3000); }
    }
    auto st = std::make_unique<CompilationState>();
    st->bufferName = bufferName;
    st->directory = normalizeDir(directory);
    st->command = command;
    st->isGrep = isGrep;
    st->currentError = 0;
    st->startTick = static_cast<long long>(GetTickCount64());
    const std::wstring mode = isGrep ? L"grep-mode" : L"compilation-mode";
    if (host_.setBufferText) host_.setBufferText(bufferName, L"", mode);
    appendLine(*st, (isGrep ? L"-*- grep; directory: " : L"-*- compilation; directory: ") + abbreviateHome(st->directory) + L" -*-");
    appendLine(*st, (isGrep ? L"Grep started at " : L"Compilation started at ") + compileTimestamp());
    appendLine(*st, L"");
    appendLine(*st, command);
    st->process = std::make_unique<AsyncProcess>();
    if (!st->process->start(command, st->directory)) {
        appendLine(*st, st->process->error());
        st->process.reset();
    }
    if (host_.displayBufferOtherWindow) host_.displayBufferOtherWindow(bufferName);
    lastBuffer_ = bufferName;
    CompilationState& ref = *st;
    states_[bufferName] = std::move(st);
    return ref;
}

CompilationState& CompileEngine::setStaticResult(const std::wstring& bufferName, const std::wstring& command,
                                                 const std::wstring& directory, const std::vector<std::wstring>& lines, bool isGrep) {
    if (CompilationState* old = stateOf(bufferName)) {
        if (old->process && old->process->running()) { old->process->kill(); old->process->waitAndPump(nullptr, nullptr, 3000); }
    }
    auto st = std::make_unique<CompilationState>();
    st->bufferName = bufferName;
    st->directory = normalizeDir(directory);
    st->command = command;
    st->isGrep = isGrep;
    st->currentError = 0;
    st->startTick = static_cast<long long>(GetTickCount64());
    const std::wstring mode = isGrep ? L"grep-mode" : L"compilation-mode";
    if (host_.setBufferText) host_.setBufferText(bufferName, L"", mode);
    for (const auto& l : lines) appendLine(*st, l);
    if (host_.displayBufferOtherWindow) host_.displayBufferOtherWindow(bufferName);
    lastBuffer_ = bufferName;
    CompilationState& ref = *st;
    states_[bufferName] = std::move(st);
    return ref;
}

Value CompileEngine::compile(const std::wstring& commandIn, const std::wstring& directoryIn) {
    std::wstring cur = host_.currentDirectory ? host_.currentDirectory() : L".";
    auto dflt = defaultCompileCommand(cur);
    std::wstring command = commandIn.empty() ? dflt.first : commandIn;
    std::wstring directory = directoryIn.empty() ? dflt.second : normalizeDir(directoryIn);
    rememberCommand(directory, command);
    lastCompile_ = std::make_pair(command, directory);
    startInBuffer(L"*compilation*", command, directory, false);
    if (host_.echo) host_.echo(L"Compiling: " + command);
    Value v = Value::obj();
    v.set(L"command", Value::string(command));
    v.set(L"directory", Value::string(directory));
    return v;
}

Value CompileEngine::recompile() {
    if (!lastCompile_) throw NemError(L"まだ M-x compile を走らせていません");
    return compile(lastCompile_->first, lastCompile_->second);
}

Value CompileEngine::killCompilation() {
    std::wstring name = host_.currentBufferName ? host_.currentBufferName() : L"";
    CompilationState* st = stateOf(name);
    if (!st) st = stateOf(L"*compilation*");
    if (!st || !st->process || !st->process->running()) throw NemError(L"No compilation is running");
    st->process->kill();
    return Value::null();
}

std::optional<std::pair<std::wstring, ErrorLocation>> CompileEngine::errorAt(const CompilationState& st, long long line1) const {
    if (line1 < 1 || line1 > static_cast<long long>(st.lines.size())) return std::nullopt;
    auto loc = parseErrorLine(st.lines[static_cast<size_t>(line1 - 1)]);
    if (!loc) return std::nullopt;
    auto path = resolveErrorFile(st.directory, loc->file);
    if (!path) return std::nullopt;
    return std::make_pair(*path, *loc);
}

long long CompileEngine::countErrors(const CompilationState& st) const {
    long long n = 0;
    for (size_t i = 0; i < st.lines.size(); ++i) if (errorAt(st, static_cast<long long>(i + 1))) ++n;
    return n;
}

Value CompileEngine::nextError(long long count) {
    CompilationState* st = stateOf(lastBuffer_);
    if (!st) throw NemError(L"No compilation or grep buffer");
    if (count == 0) return Value::null();
    const long long step = count > 0 ? 1 : -1;
    long long remain = count > 0 ? count : -count;
    long long cur = st->currentError;
    const long long total = static_cast<long long>(st->lines.size());
    while (remain > 0) {
        cur += step;
        while (cur >= 1 && cur <= total && !errorAt(*st, cur)) cur += step;
        if (cur < 1) throw NemError(L"Moved back before first error");
        if (cur > total) throw NemError(L"Moved past last error");
        --remain;
    }
    st->currentError = cur;
    auto e = errorAt(*st, cur);
    if (host_.moveBufferWindowToLine) host_.moveBufferWindowToLine(st->bufferName, cur);
    if (host_.openFileOtherWindow) host_.openFileOtherWindow(e->first, e->second.line, e->second.column);
    if (host_.echo) host_.echo(st->lines[static_cast<size_t>(cur - 1)]);
    return Value::null();
}

Value CompileEngine::compileGotoError() {
    std::wstring name = host_.currentBufferName ? host_.currentBufferName() : L"";
    CompilationState* st = stateOf(name);
    if (!st) throw NemError(L"*compilation*・*grep* の中で使います");
    long long line = host_.currentLine ? host_.currentLine() : 0;
    auto e = errorAt(*st, line);
    if (!e) throw NemError(L"No error here");
    st->currentError = line;
    lastBuffer_ = name;
    if (host_.openFileOtherWindow) host_.openFileOtherWindow(e->first, e->second.line, e->second.column);
    if (host_.echo) host_.echo(st->lines[static_cast<size_t>(line - 1)]);
    return Value::null();
}

Value CompileEngine::compilationNextError(long long count) {
    std::wstring name = host_.currentBufferName ? host_.currentBufferName() : L"";
    CompilationState* st = stateOf(name);
    if (!st) throw NemError(L"*compilation*・*grep* の中で使います");
    if (count == 0) return Value::null();
    const long long step = count > 0 ? 1 : -1;
    long long remain = count > 0 ? count : -count;
    long long cur = host_.currentLine ? host_.currentLine() : 0;
    const long long total = static_cast<long long>(st->lines.size());
    while (remain > 0) {
        cur += step;
        while (cur >= 1 && cur <= total && !errorAt(*st, cur)) cur += step;
        if (cur < 1) throw NemError(L"Moved back before first error");
        if (cur > total) throw NemError(L"Moved past last error");
        --remain;
    }
    st->currentError = cur;
    if (host_.moveBufferWindowToLine) host_.moveBufferWindowToLine(st->bufferName, cur);
    return Value::null();
}

void CompileEngine::finished(CompilationState& st, int status, bool killed) {
    const long long ms = static_cast<long long>(GetTickCount64()) - st.startTick;
    const std::wstring at = compileTimestamp();
    const long long errors = countErrors(st);
    // 出力の最初の空でない行（見出しの 4 行の後。失敗の原因に使う）
    std::wstring firstOutput;
    for (size_t i = 4; i < st.lines.size() && firstOutput.empty(); ++i)
        if (st.lines[i].find_first_not_of(L" \t\r") != std::wstring::npos) firstOutput = st.lines[i];
    appendLine(st, L"");
    if (st.isGrep) {
        const bool failed = !killed && grepFailed(st.command, st.directory, status);
        std::wstring tail;
        if (killed) tail = L"Grep interrupted";
        else if (!failed && (status == 0 || status == 1)) {
            if (errors == 0) tail = L"Grep finished with no matches found";
            else tail = L"Grep finished with " + std::to_wstring(errors) + (errors == 1 ? L" match found" : L" matches found");
        } else tail = L"Grep exited abnormally with code " + std::to_wstring(status);
        appendLine(st, tail + L" at " + at);
        if (host_.echo) {
            // 失敗は「見つかりません」と言わず、原因を言う
            if (errors > 0) host_.echo(L"Grep: " + std::to_wstring(errors) + L" 件（C-x ` で次へ）" +
                                       (failed ? L"。終了コード " + std::to_wstring(status) : std::wstring()));
            else if (failed)
                host_.echo(L"Grep: 失敗しました（終了コード " + std::to_wstring(status) + L"）: " +
                           grepFailureCause(st.command, st.directory, firstOutput) + L"（状態は M-x customize-external-tools）");
            else host_.echo(L"Grep: 見つかりません");
        }
    } else {
        std::wstring head;
        if (killed) head = L"Compilation interrupt at ";
        else if (status == 0) head = L"Compilation finished at ";
        else head = L"Compilation exited abnormally with code " + std::to_wstring(status) + L" at ";
        appendLine(st, head + at + L", duration " + fmtDuration(ms) + L" s");
        std::wstring e = killed ? L"Compilation interrupt" : (status == 0 ? L"Compilation finished" : L"Compilation exited abnormally with code " + std::to_wstring(status));
        if (!killed && status != 0) {
            if (const auto missing = missingProgram(st.command, st.directory))
                e += L": " + missingProgramText(*missing) + L"（状態は M-x customize-external-tools）";
        }
        if (errors > 0) e += L"（エラー・警告 " + std::to_wstring(errors) + L" 件。C-x ` で次へ）";
        if (host_.echo) host_.echo(e);
    }
}

bool CompileEngine::pump() {
    bool changed = false;
    for (auto& kv : states_) {
        CompilationState& st = *kv.second;
        if (!st.process || !st.process->running()) continue;
        st.process->pump(
            [&](const std::wstring& line) { appendLine(st, stripAnsiColors(line)); changed = true; },
            [&](int status, bool killed) { finished(st, status, killed); changed = true; });
    }
    return changed;
}

bool CompileEngine::running() const {
    for (const auto& kv : states_) if (kv.second->process && kv.second->process->running()) return true;
    return false;
}

void CompileEngine::waitAll(int timeoutMs) {
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeoutMs);
    for (;;) {
        pump();
        bool any = false;
        for (auto& kv : states_) if (kv.second->process && kv.second->process->running()) any = true;
        if (!any) return;
        if (GetTickCount64() >= deadline) {
            for (auto& kv : states_) if (kv.second->process && kv.second->process->running()) kv.second->process->kill();
        }
        Sleep(5);
    }
}

void CompileEngine::registerCommands(CommandRegistry& reg) {
    auto wrap = [](std::function<Value()> f) {
        return [f]() -> std::wstring { try { return f().description(); } catch (const NemError& e) { return e.message; } };
    };
    reg.define(L"compile", L"プロジェクトの既定のコマンドでビルドする（*compilation*。裏で走る）", wrap([this] { return compile(L"", L""); }));
    reg.define(L"recompile", L"最後のコンパイルを同じディレクトリでもう一度", wrap([this] { return recompile(); }));
    reg.define(L"kill-compilation", L"走っているコンパイルを止める", wrap([this] { return killCompilation(); }));
    reg.define(L"next-error", L"次のエラーの場所へ", wrap([this] { return nextError(1); }));
    reg.define(L"previous-error", L"前のエラーの場所へ", wrap([this] { return previousError(1); }));
    reg.define(L"compile-goto-error", L"ポイントの行のエラーへ", wrap([this] { return compileGotoError(); }));
    reg.define(L"compilation-next-error", L"バッファの中で次のエラーの行へ", wrap([this] { return compilationNextError(1); }));
    reg.define(L"compilation-previous-error", L"バッファの中で前のエラーの行へ", wrap([this] { return compilationPreviousError(1); }));
    reg.define(L"project-info", L"プロジェクトの根・種類・既定のコマンド", wrap([this] { return projectInfo(); }));
}

} // namespace nem
