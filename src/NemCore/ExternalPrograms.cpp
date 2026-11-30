// NemCore: 外部の実行ファイルの見つけ方・版（W-28）。
#include "NemCore/ExternalPrograms.h"

#include "NemCore/ProcessRunner.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <vector>

namespace nem {

namespace {

std::wstring envValue(const wchar_t* name) {
    const DWORD need = GetEnvironmentVariableW(name, nullptr, 0);
    if (need == 0) return L"";
    std::wstring v(need, L'\0');
    const DWORD n = GetEnvironmentVariableW(name, v.data(), need);
    v.resize(n < need ? n : 0);
    return v;
}

std::wstring lowerCase(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

std::vector<std::wstring> splitList(const std::wstring& s) {
    std::vector<std::wstring> out;
    std::wstring cur;
    bool quoted = false;
    for (wchar_t c : s) {
        if (c == L'"') { quoted = !quoted; continue; }
        if (c == L';' && !quoted) { if (!cur.empty()) out.push_back(cur); cur.clear(); continue; }
        cur += c;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

bool isFile(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool isAbsolute(const std::wstring& p) {
    return (p.size() >= 3 && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) || (p.size() >= 2 && p[0] == L'\\' && p[1] == L'\\');
}

std::wstring join(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    return dir.back() == L'\\' || dir.back() == L'/' ? dir + name : dir + L"\\" + name;
}

std::wstring fullPath(const std::wstring& p) {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetFullPathNameW(p.c_str(), static_cast<DWORD>(std::size(buf)), buf, nullptr);
    return n > 0 && n < std::size(buf) ? std::wstring(buf, n) : p;
}

// base そのもの（拡張子があるとき）か、base＋PATHEXT の拡張子。
std::optional<std::wstring> tryBase(const std::wstring& base, const std::vector<std::wstring>& extensions) {
    const size_t slash = base.find_last_of(L'\\');
    const size_t dot = base.find_last_of(L'.');
    if (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash) && isFile(base)) return fullPath(base);
    for (const std::wstring& e : extensions)
        if (isFile(base + e)) return fullPath(base + e);
    return std::nullopt;
}

bool isCmdBuiltin(const std::wstring& word) {
    static const wchar_t* const names[] = {
        L"assoc", L"break", L"call", L"cd", L"chcp", L"chdir", L"cls", L"color", L"copy", L"date", L"del", L"dir", L"echo", L"endlocal",
        L"erase", L"exit", L"for", L"ftype", L"goto", L"if", L"md", L"mkdir", L"mklink", L"move", L"path", L"pause", L"popd", L"prompt",
        L"pushd", L"rd", L"rem", L"ren", L"rename", L"rmdir", L"set", L"setlocal", L"shift", L"start", L"time", L"title", L"type", L"ver",
        L"verify", L"vol"};
    // `dir/s`・`echo.` のように、内部コマンドは区切り無しで引数が続くことがある
    const std::wstring head = word.substr(0, word.find_first_of(L"/.:,;="));
    for (const wchar_t* n : names)
        if (head == n) return true;
    return false;
}

std::wstring baseNameLower(const std::wstring& path) {
    std::wstring n = path.substr(path.find_last_of(L"\\/") + 1);
    return lowerCase(n);
}

// 版を尋ねても利用者の外へ出ない（通信・取り寄せをしない）と分かっている道具と、その引数。
const wchar_t* versionArgument(const std::wstring& exeName) {
    if (exeName == L"go.exe") return L"version";
    for (const wchar_t* n : {L"git.exe", L"rg.exe", L"cmake.exe", L"cargo.exe", L"make.exe", L"swift.exe", L"gmake.exe"})
        if (exeName == n) return L"--version";
    return nullptr;
}

} // namespace

std::optional<std::wstring> findProgram(const std::wstring& nameIn, const std::wstring& directory) {
    std::wstring name = nameIn;
    std::replace(name.begin(), name.end(), L'/', L'\\');
    if (name.empty()) return std::nullopt;
    std::wstring pathExt = envValue(L"PATHEXT");
    if (pathExt.empty()) pathExt = L".COM;.EXE;.BAT;.CMD";
    std::vector<std::wstring> extensions = splitList(lowerCase(pathExt));
    if (name.find(L'\\') != std::wstring::npos || name.find(L':') != std::wstring::npos) {
        return tryBase(isAbsolute(name) || directory.empty() ? name : join(directory, name), extensions);
    }
    if (!directory.empty())
        if (auto found = tryBase(join(directory, name), extensions)) return found;
    for (const std::wstring& entry : splitList(envValue(L"PATH"))) {
        if (!isAbsolute(entry)) continue;
        if (auto found = tryBase(join(entry, name), extensions)) return found;
    }
    return std::nullopt;
}

std::wstring firstCommandWord(const std::wstring& line) {
    size_t i = 0;
    while (i < line.size() && (iswspace(line[i]) || line[i] == L'@' || line[i] == L'(')) ++i;
    if (i >= line.size()) return L"";
    if (line[i] == L'"') {
        const size_t end = line.find(L'"', i + 1);
        return line.substr(i + 1, end == std::wstring::npos ? std::wstring::npos : end - i - 1);
    }
    size_t e = i;
    while (e < line.size() && !iswspace(line[e]) && std::wstring(L"&|<>()\"").find(line[e]) == std::wstring::npos) ++e;
    return line.substr(i, e - i);
}

std::optional<std::wstring> missingProgram(const std::wstring& commandLine, const std::wstring& directory) {
    const std::wstring word = firstCommandWord(commandLine);
    if (word.empty() || word.find_first_of(L"%!^*?") != std::wstring::npos) return std::nullopt;
    if (isCmdBuiltin(lowerCase(word))) return std::nullopt;
    if (findProgram(word, directory)) return std::nullopt;
    return word;
}

std::wstring missingProgramText(const std::wstring& program) {
    return program + L" が見つかりません（このディレクトリと PATH）";
}

bool insideGitWorkTree(const std::wstring& directory) {
    if (!envValue(L"GIT_DIR").empty()) return true;
    if (directory.empty()) return false;
    auto normalize = [](std::wstring d) {
        std::replace(d.begin(), d.end(), L'/', L'\\');
        while (d.size() > 3 && d.back() == L'\\') d.pop_back();
        return d;
    };
    std::vector<std::wstring> ceilings;
    for (const std::wstring& c : splitList(envValue(L"GIT_CEILING_DIRECTORIES"))) ceilings.push_back(lowerCase(normalize(c)));
    std::wstring d = normalize(fullPath(directory));
    const std::wstring start = d;
    for (;;) {
        // 天井のディレクトリそのものは調べない（そこから始めたときは調べる。git と同じ）
        if (d != start && std::find(ceilings.begin(), ceilings.end(), lowerCase(d)) != ceilings.end()) return false;
        if (GetFileAttributesW(join(d, L".git").c_str()) != INVALID_FILE_ATTRIBUTES) return true;
        const size_t slash = d.find_last_of(L'\\');
        if (slash == std::wstring::npos || slash < 2) return false;
        std::wstring parent = d.substr(0, slash);
        if (parent.size() == 2 && parent[1] == L':') parent += L"\\"; // ドライブの根
        if (parent == d) return false;
        d = parent;
    }
}

std::wstring fileVersion(const std::wstring& path) {
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (size == 0) return L"";
    std::vector<unsigned char> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return L"";
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<LPVOID*>(&info), &length) || !info || length < sizeof(*info)) return L"";
    if (info->dwFileVersionMS == 0 && info->dwFileVersionLS == 0) return L"";
    return std::to_wstring(HIWORD(info->dwFileVersionMS)) + L"." + std::to_wstring(LOWORD(info->dwFileVersionMS)) + L"." +
           std::to_wstring(HIWORD(info->dwFileVersionLS)) + L"." + std::to_wstring(LOWORD(info->dwFileVersionLS));
}

namespace {

// .exe・.com（Windows がファイルの形そのものを起こす拡張子）か。
bool isImageName(const std::wstring& path) {
    const std::wstring name = baseNameLower(path);
    const size_t dot = name.find_last_of(L'.');
    return dot != std::wstring::npos && (name.compare(dot, std::wstring::npos, L".exe") == 0 || name.compare(dot, std::wstring::npos, L".com") == 0);
}

} // namespace

bool runnableProgram(const std::wstring& path) {
    return !isImageName(path) || isAppExecutionAlias(path) || executableProblem(path).empty();
}

ToolLine programLine(const std::wstring& label, const std::wstring& path) {
    ToolLine line;
    line.label = label;
    if (isImageName(path)) {
        if (isAppExecutionAlias(path)) {
            line.value = path + L"（アプリの実行エイリアス。版は調べない）";
            return line;
        }
        const std::wstring problem = executableProblem(path);
        if (!problem.empty()) {
            line.value = path + L"（壊れている／この PC で動かない: " + problem + L"。起こさない）";
            line.unusable = true;
            return line;
        }
    }
    const std::wstring version = fileVersion(path);
    if (!version.empty()) {
        line.value = path + L"（版 " + version + L"）";
        return line;
    }
    const wchar_t* argument = versionArgument(baseNameLower(path));
    if (!argument || path.find_first_of(L"%\"") != std::wstring::npos) {
        line.value = path;
        return line;
    }
    line.value = path + L"（版を確認中…）";
    line.deferred = [path, argument = std::wstring(argument)]() -> ToolLater {
        wchar_t system[MAX_PATH] = {};
        GetSystemDirectoryW(system, MAX_PATH); // 利用者のプロジェクトの設定（go.mod・rust-toolchain.toml）に引かれない場所で走らせる
        EnvPairs env = toolEnv();
        env.emplace_back(L"GOTOOLCHAIN", L"local");     // go: 別の版を取り寄せない
        env.emplace_back(L"RUSTUP_AUTO_INSTALL", L"0"); // rustup: 道具の組を取り寄せない
        const ProcessResult r = runProgram(path, argument, system, 5, env);
        if (!r.error.empty()) return ToolLater{path + L"（版を取れません: " + r.error + L"）", ToolState::Partial, {}};
        std::wstring first = r.output.substr(0, r.output.find(L'\n'));
        if (first.size() > 80) first = first.substr(0, 80) + L"…";
        ToolLater later;
        if (r.timedOut) later.value = path + L"（版を取れません: 5 秒で時間切れ）";
        else if (r.status != 0 || first.empty())
            later.value = path + L"（版を取れません: 終了コード " + std::to_wstring(r.status) + (first.empty() ? L"" : L"・" + first) + L"）";
        else later.value = path + L"（" + first + L"）";
        if (r.timedOut || r.status != 0) later.state = ToolState::Partial; // 見つかるが、起こすと失敗する
        return later;
    };
    return line;
}

} // namespace nem
