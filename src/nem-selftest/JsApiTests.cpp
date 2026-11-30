// nem-selftest: nem.*（Bindings・Bootstrap.js.h・Loader）の検査。js-api.md §3・§5。
//   WebView2 ランタイムが無いときは skip ではなく失敗にする（ScriptTests.cpp と同じ）。
//   見る物: 同梱の JS が 0 件の誤りで読める・nem.call の引数が届く・引数の誤りの文言・defineMajorMode が受け皿に届く・
//   eval-expression の往復・nem.platform が "win" で読み取り専用。
#include "NemCore/Editor.h"
#include "NemCore/Value.h"
#include "NemScript/Bindings.h"
#include "NemScript/Loader.h"
#include "NemScript/ScriptHost.h"

#include <windows.h>

#include <cwchar>
#include <fstream>
#include <string>

namespace nemtest {

namespace {

std::wstring exeDirectory() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0 || n >= std::size(buf)) return L"";
    std::wstring p(buf, n);
    size_t i = p.find_last_of(L"\\/");
    return i == std::wstring::npos ? L"" : p.substr(0, i);
}

} // namespace

void runJsApiTests(void (*check)(bool, const wchar_t*)) {
    using nem::Value;
    nem::Editor ed;
    nem::ScriptHost host(ed.registry, [&](const std::wstring& t) { ed.echo(t); });
    bool started = host.start(nullptr);
    check(started, L"js-api: ScriptHost::start (WebView2 environment requested)");
    if (!started) return;
    bool ready = host.waitReady(15000);
    check(ready, L"js-api: ScriptHost becomes ready within 15 s (WebView2 runtime present)");
    if (!ready) return;

    nem::Bindings bindings(ed, host);

    // 1. platform・version・別名（Bootstrap.js.h が kBootstrap の後に連なっている）
    check(host.eval(L"nem.platform") == L"\"win\"", L"js-api: nem.platform === 'win'");
    check(host.eval(L"(function(){try{nem.platform='x'}catch(e){}return nem.platform})()") == L"\"win\"",
          L"js-api: nem.platform is read-only");
    check(host.eval(L"typeof nem.version === 'string' && ne === nem && typeof nem.defineMajorMode === 'function'") == L"true",
          L"js-api: nem.version, ne alias, nem.* functions present");

    // 2. 同梱の JS（Resources/modes/*.js）が 0 件の誤りで読める。init.js は読まない（検査の隔離）
    std::wstring dir = nem::Loader::bundledModesDirectory(exeDirectory());
    check(!dir.empty(), L"js-api: bundled modes directory found (nem-resources\\modes / NEM_RESOURCES / external\\nem.mac)");
    if (!dir.empty()) {
        nem::Loader loader(host);
        nem::Loader::Result r = loader.loadAll(dir, L"");
        wchar_t buf[1024];
        swprintf(buf, 1024, L"js-api: bundled JS loads with 0 errors (%zu files, %zu errors)%s%.800s",
                 r.files.size(), r.errorCount(), r.summary.empty() ? L"" : L": ", r.summary.c_str());
        check(!r.files.empty() && r.errorCount() == 0, buf);
        // 同梱の JS が宣言する物が受け皿に届いている（ai-presets.js → AIPresets、c-family.js → c-mode、grep.js → grep-command）
        check(!bindings.presets().names().empty(), L"js-api: ai-presets.js reaches AIPresets (defineAIPreset)");
        check(ed.modes.findMajor(L"c-mode") != nullptr, L"js-api: c-family.js reaches ModeRegistry (defineMajorMode c-mode)");
        check(ed.options.find(L"c-basic-offset") != nullptr, L"js-api: c-family.js reaches OptionRegistry (defineOption c-basic-offset)");

        // 開いたファイルに色が付く（find-file の後、窓の描画と同じ fontify → 行の見た目を引く）
        wchar_t temp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, temp);
        const std::wstring cFile = std::wstring(temp) + L"nem-selftest-highlight-" + std::to_wstring(GetCurrentProcessId()) + L".c";
        { std::ofstream out(cFile.c_str(), std::ios::binary); out << "/* comment */\nint x;\n"; }
        ed.registry.call(L"find-file", Value::obj({{L"path", Value::string(cFile)}}));
        nem::Buffer& opened = ed.currentBuffer();
        ed.highlighter.fontify(opened, opened.lineCount() - 1);
        check(opened.majorMode == L"c-mode" && ed.highlighter.styleAt(opened, 3) != 0 &&
                  ed.highlighter.styleAt(opened, opened.lineStartOfLine(2) + 1) != 0,
              L"js-api: a .c file opened with find-file is highlighted (comment and type)");
        // モードを手で変えると色付けもそのモードに従う
        ed.registry.call(L"text-mode", Value::obj({}));
        ed.highlighter.fontify(opened, opened.lineCount() - 1);
        check(opened.majorMode == L"text-mode" && ed.highlighter.styleAt(opened, 3) == 0,
              L"js-api: changing the major mode changes the highlighting");
        ed.registry.call(L"kill-buffer", Value::obj({}));
        DeleteFileW(cFile.c_str());
    }

    // 3. nem.call の引数が届く（goto-char の param は position）
    ed.insertText(L"abcdef");
    check(host.evalDisplay(L"nem.call('goto-char', {position: 3})") == L"3", L"js-api: nem.call(goto-char, {position:3}) returns 3");
    check(ed.currentBuffer().point() == 3, L"js-api: nem.call(goto-char) moves the point (argument reaches the core)");
    check(host.evalDisplay(L"nem.point()") == L"3", L"js-api: nem.point() reads the point");
    check(host.evalDisplay(L"nem.bufferString()") == L"abcdef", L"js-api: nem.bufferString()");

    // 4. 引数の誤りの文言（コアの checkArguments がそのまま JS の例外になる）
    check(host.evalDisplay(L"try { nem.call('goto-char', {position: 'x'}) } catch (e) { String(e) }")
              == L"Error: goto-char: 引数 position は integer です（\"x\"）",
          L"js-api: argument type error wording");
    check(host.evalDisplay(L"try { nem.call('goto-char', {pos: 1}) } catch (e) { String(e) }") == L"Error: goto-char: 知らない引数 pos",
          L"js-api: unknown argument wording");
    check(host.evalDisplay(L"try { nem.call('goto-char', {position: 1.5}) } catch (e) { String(e) }")
              == L"Error: goto-char: 引数 position の 1.5（数は整数だけ）",
          L"js-api: non-integer number wording (JS-side conv)");
    check(host.evalDisplay(L"try { nem.call('no-such-cmd-zz') } catch (e) { String(e) }") == L"Error: no-such-cmd-zz は定義されていません",
          L"js-api: undefined command wording");

    // 5. defineMajorMode の宣言が受け皿（ModeRegistry）に届く。keys の誤りの文言
    host.eval(L"nem.defineMajorMode({name: 'zz-test-mode', extensions: ['zz'], keys: {'C-c z': 'goto-char'}})");
    check(ed.modes.findMajor(L"zz-test-mode") != nullptr, L"js-api: defineMajorMode reaches ModeRegistry");
    check(host.evalDisplay(L"try { nem.defineMajorMode({name: 'zz-bad', keys: 'x'}) } catch (e) { String(e) }")
              == L"Error: zz-bad: keys はオブジェクト（キー → コマンド名）",
          L"js-api: defineMajorMode keys error wording");
    check(host.evalDisplay(L"try { nem.defineMajorMode({}) } catch (e) { String(e) }") == L"Error: defineMajorMode: name が要ります",
          L"js-api: defineMajorMode name required wording");

    // 6. defineCommand → 登録簿 → nem.call（args で包む）
    host.eval(L"nem.defineCommand('zz-echo', function (a) { return 'js:' + JSON.stringify(a); }, 'doc')");
    const nem::Command* c = ed.registry.find(L"zz-echo");
    check(c != nullptr && c->implemented && c->doc == L"doc", L"js-api: defineCommand registers in registry with doc");
    check(host.evalDisplay(L"nem.call('zz-echo', {args: {n: 1}})") == L"js:{\"n\":1}", L"js-api: nem.call(js cmd, {args}) passes args");

    // 7. eval-expression の往復（登録簿から呼ぶ。誤りは戻りの文字列）
    bool threw = false;
    Value r;
    try { r = ed.registry.call(L"eval-expression", Value::obj({{L"code", Value::string(L"1+2")}})); } catch (const nem::NemError&) { threw = true; }
    check(!threw && r == Value::string(L"3"), L"js-api: eval-expression(1+2) -> \"3\"");
    threw = false;
    try { r = ed.registry.call(L"eval-expression", Value::obj({{L"code", Value::string(L"throw new Error('boom')")}})); } catch (const nem::NemError&) { threw = true; }
    check(!threw && r == Value::string(L"JS error: Error: boom"), L"js-api: eval-expression error is the returned string JS error: ...");
    threw = false;
    try { r = ed.registry.call(L"eval-expression", Value::obj({{L"code", Value::string(L"undefined")}})); } catch (const nem::NemError&) { threw = true; }
    check(!threw && r == Value::string(L"undefined"), L"js-api: eval-expression(undefined) -> undefined");
    const nem::Command* ee = ed.registry.find(L"eval-expression");
    check(ee && ee->interactive && ee->recordable && ee->returnType == L"string" && ee->remote == L"write",
          L"js-api: eval-expression registered as interactive/recordable/string/remote write");

    // 8. タイマー（id は 1 から・clearAllTimers）
    check(host.eval(L"(function(){var a=nem.setTimeout(function(){},0);var b=nem.setTimeout(function(){},-5);nem.clearAllTimers();return a>=1&&b===a+1})()") == L"true",
          L"js-api: setTimeout ids start at 1 and increase; clearAllTimers");
}

} // namespace nemtest
