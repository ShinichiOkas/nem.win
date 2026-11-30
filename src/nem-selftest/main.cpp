// nem-selftest: NemCore を叩く最小の検査（コンソール exe）。失敗があれば終了コード 1。
#include "NemCore/Buffer.h"
#include "NemCore/Command.h"
#include "NemCore/Persist.h"

#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <filesystem>
#include <string>

// RemoteTests.cpp（外部操作の口と nem-mcp の検査）
namespace nemtest { void runRemoteTests(void (*check)(bool, const wchar_t*)); }
// TerminalTests.cpp（端末エミュレータ・キー表・ConPTY の検査）
namespace nemtest { void runTerminalTests(void (*check)(bool, const wchar_t*)); }
// ScriptTests.cpp（ScriptHost: 非表示の WebView2・nem.*・W-2）。WebView2 SDK があるときだけ（CMake の NEM_HAVE_WEBVIEW2）
#ifdef NEM_HAVE_WEBVIEW2
namespace nemtest { void runScriptTests(void (*check)(bool, const wchar_t*)); }
// JsApiTests.cpp（nem.* の受け皿 Bindings・Bootstrap.js.h・Loader: 同梱 JS の読み込み・nem.call の引数・文言・defineMajorMode・eval-expression）
namespace nemtest { void runJsApiTests(void (*check)(bool, const wchar_t*)); }
#endif
// FeaturesTests.cpp（機能群: ProcessRunner・shell-command・compile・grep・Dired・customize・help）
namespace nemtest { void runFeaturesTests(void (*check)(bool, const wchar_t*)); }
// DiredMiscTests.cpp（survival-todo T034〜T049: Dired のキーと対話・quit-window・fill-paragraph・revert-buffer・dabbrev-expand）
namespace nemtest { void runDiredMiscTests(void (*check)(bool, const wchar_t*)); }
// RenderTests.cpp（NemWin: 格子・窓の配置・顔・Theme の色表・クリップボードの行末。窓無しの計算だけ）
namespace nemtest { void runRenderTests(void (*check)(bool, const wchar_t*)); }
// KeymapTests.cpp（キー名・キーマップ・前置き。conformance 19-keys）／OptionsModesTests.cpp（設定項目・モード・フック。conformance 11-options-modes）
namespace nemtest { void runKeymapTests(void (*check)(bool, const wchar_t*)); void runOptionsModesTests(void (*check)(bool, const wchar_t*)); }
// HighlightTests.cpp（色付けの処理本体・jit-lock・顔の登録簿・AI の組。JS は使わず規則を C++ のデータで渡す・AD-5）
namespace nemtest { void runHighlightTests(void (*check)(bool, const wchar_t*)); }
// FilesWindowsTests.cpp（文字コード・ファイル入出力・~/.nem の状態・部分編集・窓とフレーム。台本 08/09/10/15/16）
namespace nemtest { void runFilesWindowsTests(void (*check)(bool, const wchar_t*)); }
// LaunchTests.cpp（起動の口: 引数 +行／nemac: URL・WM_COPYDATA の往復・FileAssoc の dryRun・HDROP。窓なし・レジストリに書かない）
namespace nemtest { void runLaunchTests(void (*check)(bool, const wchar_t*)); }
// CoreTests.cpp（中核: Value/JSON・引数の検査の文言・書記素の位置・kill ring・取り消し・前置引数・mark/領域・読み取り専用。台本 01〜06 の要点）
namespace nemtest { void runCoreTests(void (*check)(bool, const wchar_t*)); }
// 字下げ・electric・プレビューの解決子（IndentTests.cpp・options-modes.md §2.9・features.md §18）
namespace nemtest { void runIndentTests(void (*check)(bool, const wchar_t*)); }
// SearchMacroTests.cpp（検索・置換・マクロ・レジスタ・ミニバッファ履歴。台本 07/12/13/20/21）
namespace nemtest { void runSearchMacroTests(void (*check)(bool, const wchar_t*)); }
// AssistTests.cpp（NemAssist: LLM の要求の形・SSE・ツールの往復・資格情報・*AI* の書式・ai の開始検査。実 API は呼ばない）
namespace nemtest { void runAssistTests(void (*check)(bool, const wchar_t*)); }
// EditorIntegrationTests.cpp（Editor の統合点: Frames・部分編集・set-option の 2 段の対話・機能群の宣言と registry.json の突き合わせ。台本 08/10/15）
namespace nemtest { void runEditorIntegrationTests(void (*check)(bool, const wchar_t*)); }
// TerminalSessionTests.cpp（端末のバッファ: TerminalSession・TerminalBuffer・TerminalHost・端末コマンド。窓なし・ConPTY なし。terminal.md）
namespace nemtest { void runTerminalSessionTests(void (*check)(bool, const wchar_t*)); }
// MacroHelpCustomizeTests.cpp（キーボードマクロ・customize・ヘルプ。docs/survival-todo.md の T069〜T086）
namespace nemtest { void runMacroHelpCustomizeTests(void (*check)(bool, const wchar_t*)); }
// InteractiveTests.cpp（対話の引数収集: 全コマンドの collect の洗い出しと履歴 M-p/M-n）
namespace nemtest { void runInteractiveTests(void (*check)(bool, const wchar_t*)); }
// ExternalToolsTests.cpp（外部ツールの状態の画面と、依存が足りないときの失敗の表示。W-28）
namespace nemtest { void runExternalToolsTests(void (*check)(bool, const wchar_t*)); }
namespace nemtest { void runMinibufferTests(void (*check)(bool, const wchar_t*)); }
// CloseTests.cpp（窓の閉じるボタン: 未保存の確かめ・複数のフレーム・別の問いの最中・検索の最中）
namespace nemtest { void runCloseTests(void (*check)(bool, const wchar_t*)); }
// MouseTests.cpp（マウス: 点 → 窓・位置、クリックとホイールの中核の操作、端末）
namespace nemtest { void runMouseTests(void (*check)(bool, const wchar_t*)); }

namespace {

int g_failed = 0;
int g_total = 0;

void check(bool ok, const wchar_t* what) {
    ++g_total;
    if (ok) {
        std::wprintf(L"ok   %ls\n", what);
    } else {
        ++g_failed;
        std::wprintf(L"FAIL %ls\n", what);
    }
    // 落ちたときに、直前の検査まで出力が残るようにする（ファイルへ向けるとバッファされ、落ちた位置が分からなくなる）
    std::fflush(stdout);
}

// 検査は利用者の状態に触れない。呼び出し側の指定に関係なく、起動の最初に自分の一時フォルダへ向け、終わったら消す。
//   NEM_HOME が状態の置き場。USERPROFILE も別の空フォルダにする（NEM_HOME を見ずに ~/.nem を組む経路や、
//   NEM_HOME を消したままにする検査があっても利用者の場所へ届かず、そこに .nem ができたら検査の失敗にする）。
//   NEM_SOCKET（利用者の起動中の nem を指し得る）と NEM_SNAPSHOT は外し、シェルへの登録も止める。
struct Sandbox {
    std::filesystem::path root, home, profile;
    Sandbox() {
        root = std::filesystem::temp_directory_path() /
               (L"nem-selftest-sandbox-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        home = root / L"nemhome";
        profile = root / L"profile";
        std::filesystem::create_directories(home);
        std::filesystem::create_directories(profile);
        const bool ok = SetEnvironmentVariableW(L"NEM_HOME", home.c_str()) && SetEnvironmentVariableW(L"USERPROFILE", profile.c_str());
        SetEnvironmentVariableW(L"NEM_SOCKET", nullptr);
        SetEnvironmentVariableW(L"NEM_SNAPSHOT", nullptr);
        SetEnvironmentVariableW(L"NEM_NO_SHELL_REGISTER", L"1");
        if (!ok) {
            std::wprintf(L"FAIL sandbox: cannot set NEM_HOME / USERPROFILE\n");
            std::exit(1);
        }
    }
    ~Sandbox() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    bool wroteUnderProfile() const {
        std::error_code ec;
        return std::filesystem::exists(profile / L".nem", ec);
    }
};

} // namespace

int wmain() {
    // 日本語を含む出力を壊さないため UTF-16 でコンソールへ出す。
    _setmode(_fileno(stdout), _O_U16TEXT);

    const Sandbox sandbox;

    // DPI の認識を nem.exe と同じにする。WebView2 は同じユーザーデータのフォルダを DPI の認識が違うプロセスと共有できず、
    //   nem が起動中だと JavaScript の検査が準備できずに落ちる（2026-11-30 実測。install.bat はこの検査を走らせる）。
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // 未捕捉の例外で落ちるとき、中身を出してから終わる（落ちた原因が 0xC0000409 だけでは分からないため）
    std::set_terminate([] {
        try {
            if (auto e = std::current_exception()) std::rethrow_exception(e);
        } catch (const nem::NemError& ex) {
            std::wprintf(L"TERMINATE NemError: %ls\n", ex.message.c_str());
        } catch (const std::exception& ex) {
            std::printf("TERMINATE std::exception: %s\n", ex.what());
        } catch (...) {
            std::wprintf(L"TERMINATE unknown exception\n");
        }
        std::fflush(stdout);
        std::abort();
    });

    nem::CommandRegistry reg;
    nem::registerSurvivalCommands(reg);

    // 1. Survival Card の基本コマンドが 20 件以上、未実装として載っている
    check(reg.size() >= 20, L"registry has >= 20 commands");
    const nem::Command* ff = reg.find(L"find-file");
    check(ff != nullptr, L"find-file is registered");
    check(ff && !ff->implemented, L"find-file is implemented=false");

    // 2. 未実装のコマンドを呼ぶと「未実装: <name>」
    // 互換の最小 API（optional<wstring>）は const 版。非 const の reg からだと Value 版が選ばれるので const 参照を通す
    const nem::CommandRegistry& creg = reg;
    auto r = creg.call(L"find-file");
    check(r.has_value() && *r == L"未実装: find-file", L"call(find-file) -> 未実装: find-file");

    // 3. 無い名前は nullopt
    check(!creg.call(L"no-such-command").has_value(), L"call(no-such-command) -> nullopt");

    // 4. 実装つきの登録は呼べる
    reg.define(L"hello", L"test", []() { return std::wstring(L"hi"); });
    auto h = creg.call(L"hello");
    check(h.has_value() && *h == L"hi" && reg.find(L"hello")->implemented, L"define(hello) runs and implemented=true");

    // 5. names() は辞書順
    auto names = reg.names();
    bool sorted = true;
    for (size_t i = 1; i < names.size(); ++i) if (names[i - 1] > names[i]) sorted = false;
    check(sorted && names.size() == reg.size(), L"names() sorted and complete");

    // 6. Buffer の最小
    nem::Buffer b;
    check(b.name() == L"*scratch*", L"Buffer default name is *scratch*");
    b.setText(L"abc");
    b.append(L"あ");
    check(b.text() == L"abcあ" && b.length() == 4, L"Buffer setText/append/length");

    // 7. 外部操作の口と nem-mcp（RemoteTests.cpp）
    nemtest::runRemoteTests(check);

    // 8. 端末（TerminalTests.cpp）
    nemtest::runTerminalTests(check);

    // 9. JS（ScriptTests.cpp）: WebView2 ランタイムが無ければ失敗（skip にしない・W-2）。SDK が無いビルドでは検査そのものが入らない
#ifdef NEM_HAVE_WEBVIEW2
    nemtest::runScriptTests(check);
#endif

    // 10. 描画周り（RenderTests.cpp）: 格子・配置・顔・Theme の色表・クリップボードの行末
    nemtest::runRenderTests(check);

    // 11. 機能群（FeaturesTests.cpp）: ProcessRunner（W-11）・shell-command・compile・grep（W-5）・Dired（W-19）・customize・help
    nemtest::runFeaturesTests(check);
    nemtest::runDiredMiscTests(check);

    // 12. 色付け（HighlightTests.cpp）: 処理本体・jit-lock・codeBlock・highlightHTML・顔の登録簿・AI の組
    nemtest::runHighlightTests(check);

    // 13. ファイル・文字コード・~/.nem・部分編集・窓とフレーム（FilesWindowsTests.cpp）: 台本 08/09/10/15/16
    nemtest::runFilesWindowsTests(check);

    // 14. 起動の口（LaunchTests.cpp）: 引数 +行／nemac: URL・WM_COPYDATA の往復・FileAssoc の dryRun・HDROP（窓なし・レジストリに書かない）
    nemtest::runLaunchTests(check);

    // 15. キー（KeymapTests.cpp）: 台本 19／設定項目・モード・フック（OptionsModesTests.cpp）: 台本 11
    nemtest::runKeymapTests(check);
    nemtest::runOptionsModesTests(check);

    // 16. 検索・置換・マクロ・レジスタ・ミニバッファ履歴（SearchMacroTests.cpp）: 台本 07/12/13/20/21
    nemtest::runSearchMacroTests(check);

    // 17. 中核（CoreTests.cpp）: Value/JSON・引数の検査の文言・書記素の位置・kill ring・取り消し・前置引数・mark/領域・読み取り専用（台本 01〜06 の要点）
    nemtest::runCoreTests(check);

    // 17b. 字下げ・electric・プレビューの解決子（IndentTests.cpp）: TAB・RET・electric・preview-buffer が ModeRegistry の解決子を呼ぶ／空なら既定（options-modes.md §2.9・features.md §18）
    nemtest::runIndentTests(check);

    // 18. LLM の仕組み（AssistTests.cpp）: 要求の形・SSE・ツールの往復・資格情報（app.nem.win.test/ に書いて消す）・*AI* の書式・ai の開始検査（ai.md）
    nemtest::runAssistTests(check);

    // 19. 端末のバッファ（TerminalSessionTests.cpp）: 出力 → Buffer の行・キーの振り分け（W-8・W-22）・bracketed paste・リサイズ・終了行の文言（terminal.md）
    nemtest::runTerminalSessionTests(check);

    // 20. Editor の統合点（EditorIntegrationTests.cpp）: Frames・部分編集・set-option の 2 段の対話・機能群の宣言と registry.json の突き合わせ（台本 08/10/15）
    nemtest::runEditorIntegrationTests(check);

    // 20b. キーボードマクロ・customize・ヘルプ（MacroHelpCustomizeTests.cpp）: キー列と偽のミニバッファ（T069〜T086）
    nemtest::runMacroHelpCustomizeTests(check);

    // 20c. 対話の引数収集と履歴（InteractiveTests.cpp）
    nemtest::runInteractiveTests(check);

    // 20d. 外部ツールの状態の画面と、依存が足りないときの失敗の表示（ExternalToolsTests.cpp。W-28）
    nemtest::runExternalToolsTests(check);
    nemtest::runMinibufferTests(check);
    nemtest::runCloseTests(check);
    nemtest::runMouseTests(check);

    // 21. nem.*（JsApiTests.cpp）: Bindings・Bootstrap.js.h・Loader。WebView2 ランタイムが無ければ失敗（skip にしない・W-2）
#ifdef NEM_HAVE_WEBVIEW2
    nemtest::runJsApiTests(check);
#endif

    // 22. 状態の置き場の漏れ（利用者の ~/.nem に届く経路が無いこと）
    check(nem::nemDirectory() == sandbox.home.wstring(), L"sandbox: no test left NEM_HOME changed or cleared");
    check(!sandbox.wroteUnderProfile(), L"sandbox: nothing wrote %USERPROFILE%\\.nem (every state path goes through NEM_HOME)");

    std::wprintf(L"%d/%d passed\n", g_total - g_failed, g_total);
    return g_failed == 0 ? 0 : 1;
}
