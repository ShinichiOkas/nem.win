// nem-selftest: ScriptHost（非表示の WebView2・W-2）の検査。
//   WebView2 ランタイムが無いときは skip ではなく失敗にする（最新の Windows には入っている前提）。
//   nem.* は Bootstrap.js.h（{"ok":…} 形式）が常に載るので、JsApiTests と同じく Editor＋Bindings を載せて通す。
#include "NemCore/Command.h"
#include "NemCore/Editor.h"
#include "NemScript/Bindings.h"
#include "NemScript/ScriptHost.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <string>
#include <vector>

namespace nemtest {

void runScriptTests(void (*check)(bool, const wchar_t*)) {
    nem::Editor ed;
    std::wstring lastMessage;
    ed.registry.define(L"hello", L"test", []() { return std::wstring(L"hi"); });
    ed.registry.defineUnimplemented(L"zzz-unimplemented");

    nem::ScriptHost host(ed.registry, [&](const std::wstring& t) { lastMessage = t; ed.echo(t); });
    bool started = host.start(nullptr);
    check(started, L"ScriptHost::start (WebView2 environment requested)");
    if (!started) return;

    bool ready = host.waitReady(15000);
    check(ready, L"ScriptHost becomes ready within 15 s (WebView2 runtime present)");
    if (!ready) return;

    nem::Bindings bindings(ed, host);

    // 1. eval("1+2") -> "3"（ExecuteScript の結果 JSON）
    check(host.eval(L"1+2") == L"3", L"eval(1+2) -> 3");
    check(host.evalDisplay(L"1+2") == L"3", L"evalDisplay(1+2) -> 3");
    check(host.evalDisplay(L"'a'+'b'") == L"ab", L"evalDisplay('a'+'b') -> ab");
    check(host.evalDisplay(L"({x:1})") == L"{\"x\":1}", L"evalDisplay object -> JSON");
    check(host.evalDisplay(L"undefined") == L"undefined", L"evalDisplay(undefined) -> undefined");

    // 起動の間は打鍵をキューに残す: eval が回すメッセージの輪はキーのメッセージを取り出さない（起動の要求のファイルが開く前に打たせない）
    {
        MSG m{};
        auto queued = [&m] { return PeekMessageW(&m, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_NOREMOVE) != FALSE; };
        while (PeekMessageW(&m, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE)) {}
        host.setHoldKeyboardInput(true);
        PostThreadMessageW(GetCurrentThreadId(), WM_CHAR, L'Z', 1);
        PostThreadMessageW(GetCurrentThreadId(), WM_CHAR, L'Y', 1);
        const bool evaluated = host.eval(L"40+2") == L"42";
        check(evaluated && queued() && m.wParam == L'Z', L"hold keyboard: eval completes and leaves key messages queued");
        const bool first = PeekMessageW(&m, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE) && m.wParam == L'Z';
        const bool second = PeekMessageW(&m, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE) && m.wParam == L'Y';
        check(first && second, L"hold keyboard: the held keys come out later in the order they were typed");
        host.setHoldKeyboardInput(false);
        PostThreadMessageW(GetCurrentThreadId(), WM_CHAR, L'Z', 1);
        host.eval(L"1");
        check(!queued(), L"hold keyboard: after startup the pump takes key messages as before");
    }

    // 2. 例外は "JS error: <String(e)>"（js-api.md 2.2）
    std::wstring err = host.evalDisplay(L"throw new Error('boom')");
    check(err == L"JS error: Error: boom", L"evalDisplay(throw) -> JS error: Error: boom");

    // 3. グローバル nem と別名 ne、console
    check(host.eval(L"typeof nem === 'object' && nem === ne") == L"true", L"nem exists and ne === nem");
    check(host.eval(L"Object.keys(console).sort().join()") == L"\"error,log\"", L"console is {log, error} only");

    // 4. nem.message がホストのミニバッファに届く（Bindings 経由。エコーは current-message で読む）
    host.eval(L"nem.message('hello from js')");
    check(host.evalDisplay(L"nem.call('current-message')") == L"hello from js", L"nem.message reaches host (current-message)");
    host.eval(L"console.log('a', 1)");
    check(host.evalDisplay(L"nem.call('current-message')") == L"a 1", L"console.log joins args with space into nem.message");

    // 5. nem.call が登録簿に届く
    check(host.evalDisplay(L"nem.call('hello')") == L"hi", L"nem.call(hello) -> hi (reaches registry)");
    check(host.evalDisplay(L"try { nem.call('no-such') } catch (e) { String(e) }") == L"Error: no-such は定義されていません",
          L"nem.call(unknown) throws <name> は定義されていません");
    check(host.evalDisplay(L"try { nem.call('zzz-unimplemented') } catch (e) { String(e) }") == L"Error: 未実装: zzz-unimplemented",
          L"nem.call(unimplemented) throws 未実装: <name>");

    // 6. nem.defineCommand が登録簿に載り、登録簿から呼べる（AD-1）
    host.eval(L"nem.defineCommand('js-hello', function (args) { return 'js:' + JSON.stringify(args); }, 'doc')");
    const nem::Command* c = ed.registry.find(L"js-hello");
    check(c != nullptr && c->implemented && c->doc == L"doc", L"defineCommand registers implemented command with doc");
    // 互換の最小 API（optional<wstring>）は const 版。非 const だと Value 版が選ばれるので const 参照を通す
    const nem::CommandRegistry& creg = ed.registry;
    auto r = creg.call(L"js-hello");
    check(r.has_value() && *r == L"js:{}", L"registry.call(js-hello) runs JS with {} args");
    check(host.evalDisplay(L"nem.call('js-hello', {args: {n: 1}})") == L"js:{\"n\":1}", L"nem.call(js cmd, {args}) passes args");
    host.eval(L"nem.defineCommand('js-boom', function () { throw new Error('bad'); })");
    auto rb = creg.call(L"js-boom");
    check(rb.has_value() && *rb == L"JS error: Error: bad", L"JS command error -> JS error: Error: bad");
    const nem::Command* boom = ed.registry.find(L"js-boom");
    check(boom && boom->doc == L"JavaScript で定義", L"defineCommand default doc");

    // 7. 測定: ホスト -> V8 -> ホストの往復（nem.call を 1000 回、中央値）と初期化時間。失敗にはしない
    std::vector<double> samples;
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    for (int i = 0; i < 1000; ++i) {
        QueryPerformanceCounter(&t0);
        host.eval(L"nem.call('hello')");
        QueryPerformanceCounter(&t1);
        samples.push_back(static_cast<double>(t1.QuadPart - t0.QuadPart) * 1000.0 / static_cast<double>(f.QuadPart));
    }
    std::sort(samples.begin(), samples.end());
    wchar_t buf[160];
    swprintf(buf, 160, L"measure: host->V8->host round trip median %.3f ms (1000 x nem.call), init %.0f ms",
             samples[samples.size() / 2], host.initMillis());
    check(true, buf);
}

} // namespace nemtest
