// nem-selftest: 端末エミュレータ・キー表・ConPTY の検査（AD-4）。
// 台本は ANSI の列を feed して、画面・カーソル・応答を見る。main.cpp の check を受け取って数える。
#include "NemCore/ConPtyProcess.h"
#include "NemCore/TerminalEmulator.h"
#include "NemCore/TerminalKeys.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>

namespace nemtest {

using CheckFn = void (*)(bool, const wchar_t*);

namespace {

using nem::TerminalEmulator;

bool hasLine(const TerminalEmulator& t, const std::wstring& text) {
    for (const std::wstring& l : t.screenLines()) {
        if (l == text) return true;
    }
    return false;
}

void emulatorTests(CheckFn check) {
    // 1. カーソル移動（CUP）と文字の置き場所
    {
        TerminalEmulator t(10, 5);
        t.feed("\x1b[3;5Hx");
        check(t.screen()[2][4].ch == U'x' && t.cursor().row == 2 && t.cursor().col == 5, L"term: CUP moves cursor and writes");
        t.feed("\x1b[2A\x1b[3D");
        check(t.cursor().row == 0 && t.cursor().col == 2, L"term: CUU/CUB relative movement");
    }
    // 2. SGR の基本（太字・16 色）とリセット
    {
        TerminalEmulator t(10, 3);
        t.feed("\x1b[1;31mA\x1b[0mB");
        const auto& a = t.style(t.screen()[0][0].style);
        const auto& b = t.style(t.screen()[0][1].style);
        check((a.attrs & nem::TermBold) && a.fg.kind == nem::TermColor::Palette && a.fg.value == 1 && b.attrs == 0 &&
                  b.fg.kind == nem::TermColor::Default,
              L"term: SGR bold+red then reset");
    }
    // 3. SGR 256 色・truecolor
    {
        TerminalEmulator t(10, 3);
        t.feed("\x1b[38;5;200mA\x1b[48;2;1;2;3mB\x1b[38:2::9:8:7mC");
        const auto& a = t.style(t.screen()[0][0].style);
        const auto& b = t.style(t.screen()[0][1].style);
        const auto& c = t.style(t.screen()[0][2].style);
        check(a.fg.kind == nem::TermColor::Palette && a.fg.value == 200 && b.bg.kind == nem::TermColor::Rgb &&
                  b.bg.value == 0x010203 && c.fg.kind == nem::TermColor::Rgb && c.fg.value == 0x090807,
              L"term: SGR 256 color and truecolor (; and : forms)");
    }
    // 4. 消去（EL・ED）
    {
        TerminalEmulator t(10, 3);
        t.feed("abcdef\r\x1b[3C\x1b[K");
        check(t.screenLines()[0] == L"abc", L"term: EL 0 erases to end of line");
        t.feed("\x1b[2J");
        check(t.screenLines()[0].empty() && t.screenLines()[1].empty(), L"term: ED 2 clears the screen");
    }
    // 5. スクロール領域（領域の中だけが動き、履歴は積まない）
    {
        TerminalEmulator t(5, 5);
        t.feed("a\r\nb\r\nc\r\nd\r\ne");
        t.feed("\x1b[2;4r");
        t.feed("\x1b[4;1H\n");
        auto l = t.screenLines();
        check(l[0] == L"a" && l[1] == L"c" && l[2] == L"d" && l[3].empty() && l[4] == L"e" && t.scrollback().empty(),
              L"term: scroll region scrolls only inside, no history");
    }
    // 6. 履歴（本画面で上端からあふれた行）
    {
        TerminalEmulator t(5, 3);
        t.feed("1\r\n2\r\n3\r\n4");
        auto l = t.screenLines();
        check(t.scrollback().size() == 1 && t.rowText(t.scrollback()[0]) == L"1" && l[0] == L"2" && l[1] == L"3" &&
                  l[2] == L"4",
              L"term: line feed at bottom pushes to scrollback");
    }
    // 7. 代替画面（1049）: 入ると空、出ると本画面とカーソルが戻る
    {
        TerminalEmulator t(10, 3);
        t.feed("main");
        t.feed("\x1b[?1049h");
        bool inAlt = t.modes().altScreen && t.screenLines()[0].empty();
        t.feed("ALT");
        t.feed("\x1b[?1049l");
        check(inAlt && !t.modes().altScreen && t.screenLines()[0] == L"main" && t.cursor().col == 4,
              L"term: alt screen 1049 saves and restores main screen and cursor");
    }
    // 8. 全角は 2 セル
    {
        TerminalEmulator t(10, 3);
        t.feed("\xE3\x81\x82" "a"); // あ a
        const auto& r = t.screen()[0];
        check(r[0].width == 2 && r[1].width == 0 && r[2].ch == U'a' && t.cursor().col == 3 &&
                  t.screenLines()[0] == L"あa",
              L"term: East Asian full-width takes 2 cells");
    }
    // 9. bracketed paste（モードの on/off と囲み）
    {
        TerminalEmulator t(10, 3);
        t.feed("\x1b[?2004h");
        bool on = t.modes().bracketedPaste;
        std::string wrapped = nem::terminalPasteBytes(L"a\nb", t.modes().bracketedPaste);
        t.feed("\x1b[?2004l");
        std::string plain = nem::terminalPasteBytes(L"a\r\nb", t.modes().bracketedPaste);
        check(on && wrapped == "\x1b[200~a\rb\x1b[201~" && plain == "a\rb", L"term: bracketed paste wraps and converts newlines");
    }
    // 10. DSR・DA・OSC 11 の応答
    {
        TerminalEmulator t(10, 5);
        std::string r1 = t.feed("\x1b[5n");
        std::string r2 = t.feed("\x1b[2;3H\x1b[6n");
        std::string r3 = t.feed("\x1b[c");
        t.setDefaultColors(0xCCCCCC, 0x102030);
        std::string r4 = t.feed("\x1b]11;?\x07");
        check(r1 == "\x1b[0n" && r2 == "\x1b[2;3R" && r3 == "\x1b[?62;22c" && r4 == "\x1b]11;rgb:1010/2020/3030\x07",
              L"term: DSR 5/6, DA and OSC 11 query replies");
    }
    // 11. 折り返し待ち（行末の次の文字で折り返す）
    {
        TerminalEmulator t(4, 3);
        t.feed("abcd");
        bool pending = t.cursor().row == 0 && t.cursor().col == 3;
        t.feed("X");
        check(pending && t.screenLines()[0] == L"abcd" && t.screenLines()[1] == L"X", L"term: delayed wrap at the right margin");
    }
    // 12. 題名（OSC 0）・結合文字・不正な UTF-8
    {
        TerminalEmulator t(10, 3);
        t.feed("\x1b]0;hello\x07");
        t.feed("e\xCC\x81" "\xFF");
        check(t.title() == L"hello" && t.screenLines()[0] == L"é�", L"term: OSC 0 title, combining mark, invalid UTF-8");
    }
    // 13. 大きさの変更（reflow しない）
    {
        TerminalEmulator t(10, 4);
        t.feed("abc");
        t.resize(6, 2);
        check(t.cols() == 6 && t.rows() == 2 && t.screen().size() == 2 && t.screenLines()[0] == L"abc" &&
                  t.cursor().row < 2,
              L"term: resize without reflow keeps text");
    }
}

void keyTests(CheckFn check) {
    using nem::terminalKeyBytes;
    TerminalEmulator t(10, 3);
    t.feed("\x1b[?1h");
    auto up = terminalKeyBytes(L"<up>", t.modes().appCursor);
    check(up && *up == "\x1bOA" && *terminalKeyBytes(L"<up>", false) == "\x1b[A", L"keys: <up> follows DECCKM");
    check(*terminalKeyBytes(L"C-c", false) == "\x03" && *terminalKeyBytes(L"C-a", false) == "\x01" &&
              *terminalKeyBytes(L"C-S-a", false) == "\x01",
          L"keys: C-a / C-c / C-S-a (W-22)");
    check(*terminalKeyBytes(L"M-f", false) == std::string("\x1b") + "f" &&
              *terminalKeyBytes(L"C-M-a", false) == std::string("\x1b") + "\x01",
          L"keys: M-f is ESC f, C-M-a is ESC 01");
    check(*terminalKeyBytes(L"S-<up>", false) == "\x1b[1;2A" && *terminalKeyBytes(L"C-<right>", true) == "\x1b[1;5C" &&
              *terminalKeyBytes(L"<f5>", false) == "\x1b[15~" && *terminalKeyBytes(L"C-<f5>", false) == "\x1b[15;5~" &&
              *terminalKeyBytes(L"<f1>", false) == "\x1bOP" && *terminalKeyBytes(L"S-RET", false) == "\x1b\r",
          L"keys: modified named keys, F-keys, S-RET");
    check(!terminalKeyBytes(L"<help>", false) && !terminalKeyBytes(L"<f13>", false) && !terminalKeyBytes(L"C-1", false) &&
              *terminalKeyBytes(L"hello", false) == "hello" && *terminalKeyBytes(L"<", false) == "<",
          L"keys: unsendable keys are rejected, plain strings pass through");
}

// ConPTY: cmd.exe /c echo hi の出力が届き、終了が分かる。
void conPtyTest(CheckFn check) {
    std::mutex m;
    std::condition_variable cv;
    bool exited = false;
    uint32_t code = 0xFFFFFFFF;
    TerminalEmulator emu(80, 24);

    nem::ConPtyProcess proc;
    nem::ConPtyOptions opts;
    opts.command = L"cmd.exe /c echo hi";
    opts.cols = 80;
    opts.rows = 24;
    bool started = proc.start(
        opts,
        [&](std::string_view bytes) {
            std::lock_guard<std::mutex> lock(m);
            std::string reply = emu.feed(bytes);
            if (!reply.empty()) proc.write(reply); // conhost の問い合わせ（DSR など）に答える
        },
        [&](uint32_t c) {
            std::lock_guard<std::mutex> lock(m);
            code = c;
            exited = true;
            cv.notify_all();
        });
    if (!started) {
        check(false, L"conpty: start failed");
        return;
    }
    bool done;
    {
        std::unique_lock<std::mutex> lock(m);
        done = cv.wait_for(lock, std::chrono::seconds(15), [&] { return exited; });
    }
    proc.kill();
    std::lock_guard<std::mutex> lock(m);
    check(done && code == 0 && hasLine(emu, L"hi"), L"conpty: cmd.exe /c echo hi delivers 'hi' and exits 0");
}

} // namespace

void runTerminalTests(CheckFn check) {
    emulatorTests(check);
    keyTests(check);
    conPtyTest(check);
}

} // namespace nemtest
