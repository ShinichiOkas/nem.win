// NemScript: 外部ツールの状態の WebView2 の行（W-28）。
#include "NemScript/RuntimeStatus.h"

#include "NemScript/Loader.h"

#include <windows.h>
#include <objbase.h>

#include <WebView2.h>

namespace nem {

namespace {

const wchar_t* const kRuntimeSource = L"https://developer.microsoft.com/microsoft-edge/webview2/";

bool fileExistsAt(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

ToolReport probeRuntime(const ScriptRuntimeStatus& status) {
    ToolReport r;
    const std::wstring version = webView2RuntimeVersion();
    r.add(L"ランタイム", version.empty() ? std::wstring(L"見つかりません") : L"版 " + version);
    r.add(L"JavaScript", status.running ? L"動いている" : L"起こせていない（色付け・字下げ・init.js・eval-expression・preview-buffer が使えない）");
    const size_t files = status.modesDirectory.empty() ? 0 : Loader::listJsFiles(status.modesDirectory).size();
    r.add(L"同梱の JS", files ? status.modesDirectory + L"（" + std::to_wstring(files) + L" 本）"
                             : std::wstring(L"見つかりません（exe の隣の Resources\\modes・環境変数 NEM_RESOURCES）"));
    const std::wstring init = Loader::initJsPath();
    if (!init.empty()) r.add(L"init.js", init + (fileExistsAt(init) ? L"" : L"（無し。無くてよい）"));
    if (!status.loadSummary.empty()) r.add(L"読み込み", status.loadSummary);
    r.add(L"設定", L"変える設定項目はありません");

    r.state = ToolState::Ok;
    if (version.empty() || !status.running) {
        r.state = ToolState::Missing;
        r.fixes.push_back(std::wstring(L"WebView2 Runtime（Evergreen）を入れるか修復して、nem を起こし直す: ") + kRuntimeSource);
    } else if (!files) {
        r.state = ToolState::Partial;
        // いまの build.ps1・install.bat は exe だけを置き先へ写す（同梱の JS は写さない）
        r.fixes.push_back(L"nem.win の external\\nem.mac\\Resources\\modes を nem.exe の隣の Resources\\modes に写すか、環境変数 NEM_RESOURCES を "
                          L"nem.win の external\\nem.mac\\Resources にして nem を起こし直す");
    } else if (!status.loadSummary.empty()) {
        r.state = ToolState::Partial;
        r.fixes.push_back(L"上の誤りが出ている JS（init.js など）を直して、M-x load-file か nem の起こし直しで読み直す");
    }
    return r;
}

} // namespace

std::wstring webView2RuntimeVersion() {
    LPWSTR version = nullptr;
    if (FAILED(GetAvailableCoreWebView2BrowserVersionString(nullptr, &version)) || !version) return L"";
    std::wstring out = version;
    CoTaskMemFree(version);
    return out;
}

void registerWebView2ToolProbe(Editor& ed, std::function<ScriptRuntimeStatus()> status) {
    if (!ed.externalTools) return;
    ed.externalTools->setProbe(L"webview2", [status = std::move(status)](const ToolContext&) {
        return probeRuntime(status ? status() : ScriptRuntimeStatus{});
    });
}

void registerUnavailableScriptCommands(CommandRegistry& registry) {
    for (const wchar_t* nameText : {L"eval-expression", L"load-file"}) {
        const std::wstring name = nameText;
        const Command* existing = registry.find(name);
        if (existing && existing->implemented) continue;
        Command c;
        c.name = name;
        c.doc = L"WebView2 ランタイムが使えないので実行できない";
        c.implemented = true;
        c.recordable = false;
        c.remote = L"never";
        c.body = [name](const CallContext&) -> Value {
            throw NemError(name + L": WebView2 ランタイムが使えないので JavaScript を実行できません（状態は M-x customize-external-tools）");
        };
        registry.define(std::move(c));
    }
}

} // namespace nem
