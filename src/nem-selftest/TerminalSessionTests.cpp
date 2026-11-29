// TerminalSessionTests.cpp: 端末のバッファ（TerminalSession・TerminalBuffer・TerminalHost・端末コマンド）の検査。
//   窓なし・ConPTY なし: startDetached/injectOutput/injectExit の口と makeSession/startSession の差し替えで、
//   子の出力と終了を注入し、Buffer の行・キーの振り分け・bracketed paste・リサイズ・終了行の文言を見る（terminal.md）。
#include "NemCore/Editor.h"
#include "NemCore/TerminalSession.h"

#include <string>
#include <vector>

namespace nemtest {

namespace {

std::wstring errorOf(nem::Editor& ed, const wchar_t* name, const nem::Value& args = nem::Value::obj()) {
    try {
        ed.registry.call(name, args);
        return L"";
    } catch (const nem::NemError& e) {
        return e.message;
    }
}

bool endsWith(const std::wstring& s, const std::wstring& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // namespace

void runTerminalSessionTests(void (*check)(bool, const wchar_t*)) {
    using nem::Value;
    using Mode = nem::TerminalSession::InputMode;
    using Route = nem::TerminalKeyRoute;

    // ---- 純粋な関数: 終了行（§2.7）・OSC 7（§2.6・W-10）・キーの振り分け（§6） ----
    check(nem::terminalExitText(0) == L"\n\n[Process exited 0]\n", L"terminal: exit text wording (code 0)");
    check(nem::terminalExitText(3221225786u) == L"\n\n[Process exited 3221225786]\n", L"terminal: exit text is unsigned decimal");

    check(nem::terminalDirectoryFromUri("file:///C:/Users/a/") == std::wstring(L"C:\\Users\\a"), L"OSC 7: file:///C:/Users/a/ -> C:\\Users\\a (W-10, trailing slash dropped)");
    check(nem::terminalDirectoryFromUri("file://host/c:/x%20y") == std::wstring(L"C:\\x y"), L"OSC 7: host ignored, %20 decoded, drive upper-cased");
    check(nem::terminalDirectoryFromUri("file:///C:/") == std::wstring(L"C:\\"), L"OSC 7: drive root keeps backslash");
    check(nem::terminalDirectoryFromUri("file:///home/a/") == std::wstring(L"/home/a"), L"OSC 7: non-drive path kept as is");
    check(!nem::terminalDirectoryFromUri("http://example/x").has_value(), L"OSC 7: non-file URI is ignored");

    check(nem::routeTerminalKey(L"C-x", Mode::Char, false) == Route::Editor && nem::routeTerminalKey(L"M-x", Mode::Char, false) == Route::Editor &&
              nem::routeTerminalKey(L"C-c", Mode::Char, false) == Route::Editor && nem::routeTerminalKey(L"<f10>", Mode::Char, false) == Route::Editor,
          L"char mode: C-x / M-x / C-c / <f10> stay with the editor");
    check(nem::routeTerminalKey(L"C-y", Mode::Char, false) == Route::Paste && nem::routeTerminalKey(L"S-<insert>", Mode::Char, false) == Route::Paste,
          L"char mode: C-y and S-<insert> are terminal-paste (W-8)");
    check(nem::routeTerminalKey(L"C-v", Mode::Char, false) == Route::Terminal && nem::routeTerminalKey(L"C-g", Mode::Char, false) == Route::Terminal &&
              nem::routeTerminalKey(L"ESC", Mode::Char, false) == Route::Terminal && nem::routeTerminalKey(L"C-S-a", Mode::Char, false) == Route::Terminal &&
              nem::routeTerminalKey(L"a", Mode::Char, false) == Route::Terminal,
          L"char mode: C-v / C-g / ESC / C-S-a / a go to the terminal (W-8, W-22)");
    check(nem::routeTerminalKey(L"a", Mode::Copy, false) == Route::Editor && nem::routeTerminalKey(L"a", Mode::Char, true) == Route::Editor,
          L"copy mode and exited: every key is the editor's");

    // ---- セッション単体（子なし）: 出力 → 画面、キー・貼り付け → 書き込み、リサイズ、終了 ----
    {
        std::unique_ptr<nem::TerminalSession> s = nem::TerminalSession::create(20, 5);
        std::string sink;
        int wakes = 0;
        std::vector<std::wstring> lastLines;
        std::optional<uint32_t> exitSeen;
        nem::TerminalSessionCallbacks cb;
        cb.onScreen = [&](const std::vector<nem::TerminalLine>&, const nem::TerminalScreenSnapshot& snap) {
            lastLines.clear();
            for (const nem::TerminalLine& l : snap.lines) lastLines.push_back(l.text);
        };
        cb.onExit = [&](uint32_t code) { exitSeen = code; };
        cb.onWake = [&]() { ++wakes; };
        s->startDetached(std::move(cb), [&](std::string_view b) { sink.append(b.data(), b.size()); });

        s->injectOutput("hello\r\nworld");
        s->injectOutput("!");
        check(wakes == 1, L"session: onWake fires once on clean -> dirty");
        check(s->pump() && lastLines.size() == 5 && lastLines[0] == L"hello" && lastLines[1] == L"world!", L"session: fed output appears as screen lines");
        check(!s->pump(), L"session: second pump has nothing to deliver");
        nem::TerminalScreenSnapshot snap = s->snapshot();
        check(snap.cursorRow == 1 && snap.cursorCol == 6 && snap.cursorTextOffset == 6, L"session: snapshot cursor row/col/text offset");

        sink.clear();
        check(s->sendKey(L"<up>") && sink == "\x1b[A", L"session: sendKey <up> writes CSI A");
        check(!s->sendKey(L"<f13>"), L"session: unsendable key returns false");
        sink.clear();
        s->sendString(L"ab");
        check(sink == "ab", L"session: sendString writes the text");
        sink.clear();
        s->paste(L"a\r\nb\nc");
        check(sink == "a\rb\rc", L"session: paste without DECSET 2004 converts CRLF/LF to CR, no wrapping");
        s->injectOutput("\x1b[?2004h");
        sink.clear();
        s->paste(L"x");
        check(sink == "\x1b[200~x\x1b[201~", L"session: paste with DECSET 2004 is wrapped in bracketed paste");
        sink.clear();
        s->interrupt();
        check(sink == "\x03", L"session: interrupt writes 0x03");

        s->resize(40, 10);
        check(s->cols() == 40 && s->rows() == 10, L"session: resize changes cols/rows");
        s->resize(3, 1);
        check(s->cols() == 10 && s->rows() == 2, L"session: resize clamps to 10x2");
        check(s->pump(), L"session: resize leaves a screen to deliver");

        check(s->running() && !s->exitCode().has_value(), L"session: running before exit");
        s->injectExit(7);
        check(s->pump() && exitSeen == 7u && !s->running() && s->exitCode() == 7u, L"session: injected exit is delivered with its code");
        sink.clear();
        s->sendString(L"z");
        s->paste(L"z");
        s->interrupt();
        check(s->sendKey(L"RET") && sink.empty(), L"session: send commands after exit do nothing silently");
    }

    // ---- TerminalHost + Editor + 端末コマンド（§2・§4・§7・§9）。ConPTY は起こさない ----
    {
        nem::Editor ed;
        nem::TerminalSession* last = nullptr;
        std::string sink;
        nem::TerminalHostHooks hooks;
        hooks.windows = [&ed]() { return ed.frames().allWindows(); };
        hooks.makeSession = [&last](int cols, int rows) {
            std::unique_ptr<nem::TerminalSession> s = nem::TerminalSession::create(cols, rows);
            last = s.get();
            return s;
        };
        hooks.startSession = [&sink](nem::TerminalSession& s, const nem::ConPtyOptions&, nem::TerminalSessionCallbacks cb, std::wstring*) {
            s.startDetached(std::move(cb), [&sink](std::string_view b) { sink.append(b.data(), b.size()); });
            return true;
        };
        nem::TerminalHost host(ed, std::move(hooks));
        nem::registerTerminalCommands(ed, host);

        const nem::Command* tc = ed.registry.find(L"terminal");
        check(tc && tc->implemented && tc->interactive && tc->recordable && tc->remote == L"write" && tc->returnType == L"string" &&
                  tc->params.size() == 1 && tc->params[0].name == L"command" && !tc->params[0].required(),
              L"registry: terminal (command optional, interactive, string)");
        const nem::Command* ts = ed.registry.find(L"terminal-screen");
        check(ts && !ts->recordable && ts->remote == L"read" && ts->returnType == L"object", L"registry: terminal-screen (not recorded, remote read, object)");
        const nem::Command* tm = ed.registry.find(L"terminal-mouse");
        check(tm && !tm->recordable && tm->params.size() == 5 && tm->params[3].def == Value::integer(0) && tm->params[4].def == Value::string(L""),
              L"registry: terminal-mouse (button=0, modifiers=\"\" defaults)");
        check(ed.registry.find(L"shell") && ed.registry.find(L"terminal-char-mode") && ed.registry.find(L"terminal-copy-mode") &&
                  ed.registry.find(L"terminal-interrupt") && ed.registry.find(L"terminal-paste") && ed.registry.find(L"terminal-send-key") &&
                  ed.registry.find(L"terminal-send-string"),
              L"registry: all 10 terminal commands are registered");
        check(static_cast<bool>(ed.host.startTerminal), L"registry: ed.host.startTerminal is connected");

        check(errorOf(ed, L"terminal-send-string", Value::obj({{L"text", Value::string(L"x")}})) == L"端末のバッファではありません: *scratch*",
              L"send on a non-terminal buffer: error wording");

        Value r = ed.registry.call(L"terminal");
        check(r == Value::string(L"*terminal*") && ed.currentBuffer().name() == L"*terminal*" && ed.currentBuffer().readOnly() && last != nullptr,
              L"terminal: opens *terminal*, selects it, read-only");
        check(host.modeLineName(ed.currentBuffer()) == L"Term:char", L"terminal: starts in Term:char");
        nem::Buffer& b = ed.currentBuffer();
        nem::TerminalSession* s1 = last;

        s1->injectOutput("line1\r\nline2");
        check(host.pumpAll(), L"host: pumpAll projects the screen");
        check(b.text().rfind(L"line1\nline2", 0) == 0 && b.lineCount() == static_cast<long long>(s1->rows()) && !b.modified(),
              L"projection: screen rows become buffer lines, buffer stays unmodified");
        check(b.point() == 11, L"projection: char mode puts point at the terminal cursor");

        // キーの振り分け（handleKey → registry.run → 端末）
        sink.clear();
        check(host.handleKey(L"a") && sink == "a", L"handleKey: self-insertable key goes to the terminal as text");
        sink.clear();
        check(host.handleKey(L"C-v") && sink == "\x16", L"handleKey: C-v is sent as C-v (W-8), not paste");
        check(!host.handleKey(L"C-x") && !host.handleKey(L"C-c"), L"handleKey: C-x / C-c are left to the editor");
        ed.clipboardRead = []() { return std::optional<std::wstring>(L"clip"); };
        sink.clear();
        check(host.handleKey(L"C-y") && sink == "clip", L"handleKey: C-y pastes the clipboard");
        sink.clear();
        check(host.handleKey(L"S-<insert>") && sink == "clip", L"handleKey: S-<insert> pastes the clipboard");
        sink.clear();
        ed.registry.call(L"terminal-paste", Value::obj({{L"text", Value::string(L"p\r\nq")}}));
        check(sink == "p\rq", L"terminal-paste: explicit text, CRLF -> CR");
        ed.clipboardRead = []() { return std::optional<std::wstring>(); };
        check(errorOf(ed, L"terminal-paste") == L"貼る文字列がありません", L"terminal-paste: nothing to paste wording");
        check(errorOf(ed, L"terminal-send-key", Value::obj({{L"key", Value::string(L"<f13>")}})) == L"端末へ送れないキー: <f13>",
              L"terminal-send-key: unsendable key wording");
        check(errorOf(ed, L"terminal-mouse", Value::obj({{L"event", Value::string(L"tap")}, {L"col", Value::integer(0)}, {L"row", Value::integer(0)}})) ==
                  L"event が読めません: tap",
              L"terminal-mouse: unreadable event wording");
        Value sent = ed.registry.call(L"terminal-mouse", Value::obj({{L"event", Value::string(L"press")}, {L"col", Value::integer(1)}, {L"row", Value::integer(1)}}));
        check(sent == Value::boolean(false), L"terminal-mouse: false when the app is not tracking");

        // copy モード ↔ char モード
        ed.registry.call(L"terminal-copy-mode");
        check(host.modeLineName(b) == L"Term:copy" && !host.handleKey(L"a"), L"terminal-copy-mode: Term:copy and keys stay with the editor");
        ed.registry.call(L"terminal-char-mode");
        check(host.modeLineName(b) == L"Term:char", L"terminal-char-mode: back to Term:char");

        // terminal-screen
        Value scr = ed.registry.call(L"terminal-screen");
        const Value* lines = scr.get(L"lines");
        const Value* cursor = scr.get(L"cursor");
        check(lines && lines->list.size() == static_cast<size_t>(s1->rows()) && lines->list[0] == Value::string(L"line1") && cursor && cursor->get(L"row") &&
                  scr.get(L"rows") && scr.get(L"cols") && scr.get(L"title") && scr.get(L"alt_screen") && *scr.get(L"running") == Value::boolean(true),
              L"terminal-screen: {lines, cursor, rows, cols, title, alt_screen, running}");

        // リサイズ（§10）: 窓の大きさに追従
        nem::Window& w = ed.frames().selectedWindow();
        w.visibleColumns = 100;
        w.visibleLines = 30;
        check(host.pumpAll() && s1->cols() == 100 && s1->rows() == 30 && b.lineCount() == 30, L"resize: terminal follows the window size and reprojects");

        // 2 本目は <2>
        Value r2 = ed.registry.call(L"terminal", Value::obj({{L"command", Value::string(L"claude")}}));
        check(r2 == Value::string(L"*claude*"), L"terminal: command names the buffer *claude*");
        Value r3 = ed.registry.call(L"terminal", Value::obj({{L"command", Value::string(L"claude")}}));
        check(r3 == Value::string(L"*claude*<2>"), L"terminal: duplicate name gets <2>");
        Value r4 = ed.registry.call(L"shell");
        check(r4 == Value::string(L"*shell*"), L"shell: opens *shell*");

        // 終了（§2.7）
        ed.switchToBuffer(L"*terminal*");
        s1->injectExit(2);
        host.pumpAll();
        check(endsWith(b.text(), L"\n\n[Process exited 2]\n") && !b.modified(), L"exit: buffer ends with the exit line, unmodified");
        check(host.modeLineName(b) == L"Term:exited", L"exit: mode line is Term:exited");
        check(ed.currentMessage() == L"*terminal*: プロセスが終了しました", L"exit: echo wording");
        check(errorOf(ed, L"terminal-char-mode") == L"プロセスは終了しています", L"exit: terminal-char-mode errors");
        sink.clear();
        check(errorOf(ed, L"terminal-send-string", Value::obj({{L"text", Value::string(L"x")}})).empty() && errorOf(ed, L"terminal-interrupt").empty() &&
                  errorOf(ed, L"terminal-send-key", Value::obj({{L"key", Value::string(L"RET")}})).empty() && sink.empty(),
              L"exit: send commands do nothing silently");
        check(!host.handleKey(L"a"), L"exit: keys go to the editor");
        Value scr2 = ed.registry.call(L"terminal-screen");
        check(*scr2.get(L"running") == Value::boolean(false), L"exit: terminal-screen running=false");

        // バッファを消すと端末の結び付きも消える
        ed.killBuffer(L"*shell*");
        check(host.find(ed.findBuffer(L"*shell*")) == nullptr && host.modeLineName(ed.currentBuffer()).empty() == (host.find(&ed.currentBuffer()) == nullptr),
              L"kill: terminal binding is swept when the buffer is gone");
    }
}

} // namespace nemtest
