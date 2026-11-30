// NemScript: 起動時の JS の読み込み（Loader.h の説明を参照）。
#include "NemScript/Loader.h"
#include "NemCore/Perf.h"
#include "NemCore/Persist.h"

#include "NemCore/FileIO.h"
#include "NemCore/Value.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>

namespace nem {

namespace {

bool validUtf8(const std::string& s) {
    size_t i = 0, n = s.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (len == 0 || i + len > n) return false;
        for (size_t k = 1; k < len; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += len;
    }
    return true;
}

bool directoryExists(const std::wstring& dir) {
    if (dir.empty()) return false;
    DWORD a = GetFileAttributesW(dir.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring joinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (a.back() == L'\\' || a.back() == L'/') return a + b;
    return a + L"\\" + b;
}

std::wstring parentDir(const std::wstring& p) {
    size_t i = p.find_last_of(L"\\/");
    if (i == std::wstring::npos || i == 0) return L"";
    return p.substr(0, i);
}

std::wstring envVar(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD n = GetEnvironmentVariableW(name, buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0 || n >= std::size(buf)) return L"";
    return buf;
}

} // namespace

size_t Loader::Result::errorCount() const {
    size_t n = 0;
    for (const auto& f : files) if (!f.error.empty()) ++n;
    return n;
}

std::vector<std::wstring> Loader::listJsFiles(const std::wstring& dir) {
    std::vector<std::wstring> names;
    if (!directoryExists(dir)) return names;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(joinPath(dir, L"*.js").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return names;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring n = fd.cFileName;
        // *.js は "x.json" も拾わない（FindFirstFile は短い名前で誤って合うことがある）
        if (n.size() < 3 || _wcsicmp(n.c_str() + n.size() - 3, L".js") != 0) continue;
        names.push_back(n);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    // ファイル名のバイト順（wcscmp。ロケールに依らない）
    std::sort(names.begin(), names.end(), [](const std::wstring& a, const std::wstring& b) { return wcscmp(a.c_str(), b.c_str()) < 0; });
    std::vector<std::wstring> out;
    for (const auto& n : names) out.push_back(joinPath(dir, n));
    return out;
}

std::wstring Loader::bundledModesDirectory(const std::wstring& exeDir) {
    // ① exe の隣（導入した nem。build.ps1 が置く）。置き先は他の道具と共有する bin フォルダなので、名前は nem のものと分かる
    //    nem-resources にする（汎用の Resources は見ない: 他の道具の *.js を読んで走らせない）
    std::wstring d = joinPath(exeDir, L"nem-resources\\modes");
    if (directoryExists(d)) return d;
    // ② NEM_RESOURCES
    std::wstring env = envVar(L"NEM_RESOURCES");
    if (!env.empty()) {
        d = joinPath(env, L"modes");
        if (directoryExists(d)) return d;
        if (directoryExists(env)) return env;
    }
    // ③ 開発時: exeDir の上を辿って external\nem.mac\Resources\modes（build\Release\nem.exe など）
    std::wstring cur = exeDir;
    for (int i = 0; i < 6 && !cur.empty(); ++i) {
        d = joinPath(cur, L"external\\nem.mac\\Resources\\modes");
        if (directoryExists(d)) return d;
        cur = parentDir(cur);
    }
    return L"";
}

std::wstring Loader::initJsPath() {
    // 状態の置き場（NEM_HOME か %USERPROFILE%\.nem）の init.js。撮影・検証の起動（NEM_SNAPSHOT）は読まない（files-state.md §1.1）
    if (isSnapshotLaunch() || nemDirectory().empty()) return L"";
    return stateFilePath(StateFile::InitJs);
}

Loader::FileResult Loader::loadFile(const std::wstring& path, const std::wstring& displayName) {
    FileResult r;
    r.path = path;
    r.name = displayName;
    std::optional<std::vector<unsigned char>> bytes;
    try { bytes = readFileBytes(path); } catch (const NemError&) { bytes.reset(); }
    if (!bytes) return r;   // 無い・読めない: 黙って飛ばす
    std::string u8(bytes->begin(), bytes->end());
    if (u8.size() >= 3 && static_cast<unsigned char>(u8[0]) == 0xEF && static_cast<unsigned char>(u8[1]) == 0xBB &&
        static_cast<unsigned char>(u8[2]) == 0xBF)
        u8.erase(0, 3);   // BOM は許す
    if (!validUtf8(u8)) return r;   // UTF-8 でない: 黙って飛ばす
    r.read = true;
    std::wstring code = utf8ToWide(u8);
    std::wstring res = host_.eval(L"__nemLoad(" + ScriptHost::jsonQuote(code) + L")");
    if (perf::enabled()) perf::mark("js.load " + wideToUtf8(displayName));
    try {
        Value v = Value::parseJson(res);
        if (v.isString()) { r.error = v.s; return r; }   // eval 自体の失敗（"JS error: …"）
        if (v.isObject()) {
            if (const Value* e = v.get(L"error")) r.error = e->isString() ? e->s : e->jsonString();
        }
    } catch (const NemError&) {
        r.error = L"JS error: 評価の結果を読めません: " + res;
    }
    return r;
}

Loader::Result Loader::loadAll(const std::wstring& bundledDir, const std::wstring& initPath) {
    Result out;
    for (const auto& p : listJsFiles(bundledDir)) {
        std::wstring name = p.substr(p.find_last_of(L"\\/") + 1);
        out.files.push_back(loadFile(p, name));
    }
    if (!initPath.empty() && fileExists(initPath)) out.files.push_back(loadFile(initPath, L"init.js"));
    // 誤りを 1 つの文言にまとめる（js-api.md §5・§2.2）
    std::wstring s;
    for (const auto& f : out.files) {
        if (f.error.empty()) continue;
        if (!s.empty()) s += L" / ";
        s += f.name + L": " + f.error;
    }
    if (!s.empty()) out.summary = L"JS の読み込みで誤り: " + s;
    return out;
}

} // namespace nem
