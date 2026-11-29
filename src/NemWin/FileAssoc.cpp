// NemWin: ファイルの関連付けと URL スキーム `nemac:` の登録の本体（FileAssoc.h。W-6・W-24）。
//   HKCU\Software\Classes だけに書く（管理者権限なし・install.bat では触らない）。既に同じ値なら書かない。
#include "NemWin/FileAssoc.h"

#include <windows.h>

#include <iterator>
#include <string>
#include <vector>

namespace nem::assoc {

namespace {

const wchar_t* kClassesRoot = L"Software\\Classes";
const wchar_t* kAppKey = L"Applications\\nem.exe";   // 「プログラムから開く」の一覧に出る名前（exe のファイル名）
const wchar_t* kTypeName = L"nem テキスト";

// 書く 1 件: HKCU\Software\Classes\<subKey> の <valueName>（空なら (Default)）= data（REG_SZ）
struct Entry {
    std::wstring subKey;
    std::wstring valueName;
    std::wstring data;
};

std::wstring classesPath(const std::wstring& subKey) {
    return std::wstring(kClassesRoot) + L"\\" + subKey;
}

// いまの値（REG_SZ）を読む。無ければ nullopt 相当として false。
bool readString(const std::wstring& subKey, const std::wstring& valueName, std::wstring& out) {
    DWORD type = 0, size = 0;
    std::wstring key = classesPath(subKey);
    LSTATUS st = RegGetValueW(HKEY_CURRENT_USER, key.c_str(), valueName.empty() ? nullptr : valueName.c_str(),
                              RRF_RT_REG_SZ, &type, nullptr, &size);
    if (st != ERROR_SUCCESS || size == 0) return false;
    std::wstring buf(size / sizeof(wchar_t), L'\0');
    st = RegGetValueW(HKEY_CURRENT_USER, key.c_str(), valueName.empty() ? nullptr : valueName.c_str(),
                      RRF_RT_REG_SZ, &type, buf.data(), &size);
    if (st != ERROR_SUCCESS) return false;
    // 終端の NUL を落とす
    while (!buf.empty() && buf.back() == L'\0') buf.pop_back();
    out = buf;
    return true;
}

std::wstring lastErrorText(LSTATUS st) {
    wchar_t buf[256] = {};
    DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                             static_cast<DWORD>(st), 0, buf, static_cast<DWORD>(std::size(buf)), nullptr);
    std::wstring s(buf, n);
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    return s.empty() ? (L"error " + std::to_wstring(st)) : s;
}

// 書く（キーが無ければ作る）。
LSTATUS writeString(const Entry& e) {
    HKEY key = nullptr;
    std::wstring path = classesPath(e.subKey);
    LSTATUS st = RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                                 KEY_SET_VALUE, nullptr, &key, nullptr);
    if (st != ERROR_SUCCESS) return st;
    const DWORD bytes = static_cast<DWORD>((e.data.size() + 1) * sizeof(wchar_t));
    st = RegSetValueExW(key, e.valueName.empty() ? nullptr : e.valueName.c_str(), 0, REG_SZ,
                        reinterpret_cast<const BYTE*>(e.data.c_str()), bytes);
    RegCloseKey(key);
    return st;
}

// 書く値の一覧（FileAssoc.h の「書く値の設計」）。
std::vector<Entry> entriesFor(const std::wstring& exePath) {
    const std::wstring cmd = openCommandFor(exePath);
    std::vector<Entry> v;
    // ProgID
    v.push_back({kProgId, L"", kTypeName});
    v.push_back({kProgId, L"FriendlyTypeName", kTypeName});
    v.push_back({std::wstring(kProgId) + L"\\DefaultIcon", L"", exePath + L",0"});
    v.push_back({std::wstring(kProgId) + L"\\shell\\open\\command", L"", cmd});
    // 拡張子: 「プログラムから開く」の候補（既定は奪わない）
    for (const auto& ext : extensions()) {
        v.push_back({ext + L"\\OpenWithProgids", kProgId, L""});
    }
    // Applications\nem.exe: 「プログラムから開く」の一覧に nem を出す
    v.push_back({std::wstring(kAppKey) + L"\\shell\\open\\command", L"", cmd});
    v.push_back({kAppKey, L"FriendlyAppName", L"nem"});
    for (const auto& ext : extensions()) {
        v.push_back({std::wstring(kAppKey) + L"\\SupportedTypes", ext, L""});
    }
    // URL スキーム nemac:（W-6）。%1 に nemac://open?… がそのまま入る
    v.push_back({kUrlScheme, L"", L"URL:nem"});
    v.push_back({kUrlScheme, L"URL Protocol", L""});
    v.push_back({std::wstring(kUrlScheme) + L"\\DefaultIcon", L"", exePath + L",0"});
    v.push_back({std::wstring(kUrlScheme) + L"\\shell\\open\\command", L"", cmd});
    return v;
}

} // namespace

const std::vector<std::wstring>& extensions() {
    static const std::vector<std::wstring> exts = {
        L".c", L".h", L".cpp", L".java", L".js", L".swift", L".md", L".txt",
    };
    return exts;
}

std::wstring currentExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return L"";
        if (n < buf.size()) { buf.resize(n); return buf; }
        buf.resize(buf.size() * 2); // 足りなければ広げる
    }
}

std::wstring openCommandFor(const std::wstring& exePath) {
    return L"\"" + exePath + L"\" \"%1\"";
}

RegisterResult registerIfNeeded(const std::wstring& exePath, bool dryRun) {
    RegisterResult res;
    if (exePath.empty()) { res.errors.push_back(L"exe のパスが空"); return res; }
    for (const Entry& e : entriesFor(exePath)) {
        std::wstring cur;
        if (readString(e.subKey, e.valueName, cur) && cur == e.data) { ++res.unchanged; continue; }
        if (dryRun) { ++res.written; continue; }
        LSTATUS st = writeString(e);
        if (st == ERROR_SUCCESS) ++res.written;
        else res.errors.push_back(e.subKey + L"\\" + (e.valueName.empty() ? L"(Default)" : e.valueName) + L": " + lastErrorText(st));
    }
    return res;
}

bool isRegistered(const std::wstring& exePath) {
    RegisterResult r = registerIfNeeded(exePath, true);
    return r.ok() && r.written == 0;
}

RegisterResult unregister() {
    RegisterResult res;
    auto deleteTree = [&](const std::wstring& subKey) {
        std::wstring path = classesPath(subKey);
        LSTATUS st = RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
        if (st == ERROR_SUCCESS) ++res.written;
        else if (st == ERROR_FILE_NOT_FOUND) ++res.unchanged;
        else res.errors.push_back(subKey + L": " + lastErrorText(st));
    };
    deleteTree(kProgId);
    deleteTree(kAppKey);
    deleteTree(kUrlScheme);
    // 拡張子の OpenWithProgids から自分の値だけ消す（ほかのアプリの値には触らない。.ext のキーも残す）
    for (const auto& ext : extensions()) {
        std::wstring path = classesPath(ext + L"\\OpenWithProgids");
        HKEY key = nullptr;
        LSTATUS st = RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_SET_VALUE, &key);
        if (st == ERROR_FILE_NOT_FOUND) { ++res.unchanged; continue; }
        if (st != ERROR_SUCCESS) { res.errors.push_back(ext + L": " + lastErrorText(st)); continue; }
        st = RegDeleteValueW(key, kProgId);
        RegCloseKey(key);
        if (st == ERROR_SUCCESS) ++res.written;
        else if (st == ERROR_FILE_NOT_FOUND) ++res.unchanged;
        else res.errors.push_back(ext + L"\\OpenWithProgids: " + lastErrorText(st));
    }
    return res;
}

} // namespace nem::assoc
