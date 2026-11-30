// 導入した nem の自己検査（InstallCheck.h の説明を参照）。
#include "NemWin/InstallCheck.h"

#include "NemCore/Editor.h"
#include "NemCore/Value.h"
#include "NemScript/Bindings.h"
#include "NemScript/Loader.h"
#include "NemScript/ScriptHost.h"
#include "NemWin/Dpi.h"

#include <windows.h>

#include <fstream>
#include <string>
#include <vector>

namespace nem::win {

namespace {

std::wstring environmentValue(const wchar_t* name) {
    const DWORD need = GetEnvironmentVariableW(name, nullptr, 0);
    if (need == 0) return L"";
    std::wstring v(need, L'\0');
    const DWORD n = GetEnvironmentVariableW(name, v.data(), need);
    v.resize(n < need ? n : 0);
    return v;
}

std::wstring executablePath() {
    std::vector<wchar_t> buf(32768);
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    return std::wstring(buf.data(), n);
}

// 報告の 1 欄（タブと改行は欄の区切りなので空白にする）
std::wstring field(std::wstring s) {
    for (wchar_t& c : s)
        if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    return s;
}

} // namespace

std::optional<int> runInstallCheckIfRequested() {
    const std::wstring reportPath = environmentValue(L"NEM_INSTALL_CHECK");
    if (reportPath.empty()) return std::nullopt;
    // 利用者の状態を読まない・書かない（files-state.md §1.1 の撮影・検証の起動と同じ印）
    SetEnvironmentVariableW(L"NEM_SNAPSHOT", L"1");
    // DPI の認識はふだんの起動と同じにする（違うと、起動中の別の nem と WebView2 のユーザーデータを共有できず、JavaScript が起きない）
    enablePerMonitorV2();

    const std::wstring exe = executablePath();
    const std::wstring exeDir = exe.substr(0, exe.find_last_of(L"\\/"));
    const std::wstring modes = nem::Loader::bundledModesDirectory(exeDir);

    std::wstring report = L"exe\t" + field(exe) + L"\n" + L"modes-dir\t" + field(modes) + L"\n";
    bool ok = !modes.empty();
    {
        nem::Editor editor;
        nem::ScriptHost script(editor.registry, [](const std::wstring&) {});
        if (!script.start(nullptr) || !script.waitReady(30000)) {
            report += L"script\tfailed\n";
            ok = false;
        } else {
            report += L"script\tok\n";
            nem::Bindings bindings(editor, script);
            nem::Loader loader(script);
            const auto result = loader.loadAll(modes, L""); // init.js は読まない
            if (result.files.empty()) ok = false;
            for (const auto& f : result.files) {
                const wchar_t* state = !f.read ? L"unread" : f.error.empty() ? L"ok" : L"error";
                if (!f.read || !f.error.empty()) ok = false;
                report += L"file\t" + field(f.name) + L"\t" + state + L"\t" + field(f.error) + L"\n";
            }
        }
    }
    report += std::wstring(L"result\t") + (ok ? L"ok" : L"ng") + L"\n";

    std::ofstream out(reportPath.c_str(), std::ios::binary | std::ios::trunc);
    const std::string bytes = nem::wideToUtf8(report);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    return ok && out ? 0 : 1;
}

} // namespace nem::win
