// MouseTests.cpp: マウス。画面の点 → 場所・位置の純粋な計算（ViewModel）と、中核の操作（MouseInput.cpp）。
//   窓は作らず、実際のマウスも動かさない。端末は子を起こさず、出力を注ぎ込んで子へ書くバイト列を見る。
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h"
#include "NemCore/TerminalSession.h"
#include "NemWin/ViewModel.h"

#include <string>
#include <vector>

namespace nemtest {

namespace {

using Check = void (*)(bool, const wchar_t*);
using nem::MouseModifiers;
using nem::MousePoint;
using nem::win::Grid;
using nem::win::PointerHit;
using Area = nem::win::PointerHit::Area;

bool has(const std::wstring& s, const std::wstring& sub) { return s.find(sub) != std::wstring::npos; }

nem::win::LayoutNode layoutOf(nem::Frame& f) { return nem::win::toLayoutNode(f.layout(), f.windows()); }

// ---- 点 → 窓・行・桁 ----
void testHitFrame(Check check) {
    nem::Editor ed;
    nem::Frame& f = ed.frames().current();
    const nem::win::GridSize grid{ 80, 22 }; // 窓は 21 行（最後はモードライン）、下の 1 行はミニバッファ
    const double cw = 10.0, ch = 20.0;
    auto hit = [&](int x, int y) { return nem::win::hitFrame(layoutOf(f), grid, cw, ch, x, y); };
    PointerHit h = hit(0, 0);
    check(h.area == Area::Text && h.windowIndex == 0 && h.row == 0 && h.column == 0.0 && h.windowColumns == 80,
          L"mouse: the top-left pixel is row 0 column 0 of the window");
    h = hit(35, 59);
    check(h.area == Area::Text && h.row == 2 && h.column == 3.5, L"mouse: pixels map to a row and a fractional column");
    check(hit(35, 20 * 20).area == Area::Modeline && hit(35, 20 * 20 - 1).area == Area::Text, L"mouse: the last row of a window is its modeline");
    check(hit(35, 21 * 20).area == Area::Minibuffer && hit(35, 5000).area == Area::Minibuffer,
          L"mouse: the bottom row and the pixels below it are the minibuffer");
    check(hit(-1, 10).area == Area::None && hit(10, -1).area == Area::None, L"mouse: points above or left of the window hit nothing");
    check(hit(80 * 10 + 5, 10).area == Area::Text, L"mouse: the leftover pixels at the right belong to the rightmost window");

    f.split(true); // 左右: 79 桁を 40 と 39 に分け、間の 1 桁が区切り
    h = hit(39 * 10 + 9, 10);
    check(h.windowIndex == 0 && h.windowColumns == 40, L"mouse: side by side, the left window ends before the separator");
    check(hit(40 * 10 + 5, 10).area == Area::None, L"mouse: the separator column belongs to no window");
    h = hit(41 * 10 + 15, 10);
    check(h.windowIndex == 1 && h.windowColumns == 39 && h.column == 1.5, L"mouse: columns are counted from the right window's left edge");

    f.deleteOtherWindows();
    f.split(false); // 上下: 21 行を 11 と 10 に
    h = hit(5, 11 * 20 + 1);
    check(h.windowIndex == 1 && h.area == Area::Text && h.row == 0, L"mouse: stacked, the lower window starts after the upper modeline");
    check(hit(5, 10 * 20 + 1).area == Area::Modeline && hit(5, 10 * 20 + 1).windowIndex == 0, L"mouse: the upper modeline belongs to the upper window");

    const nem::win::PointerHit scaled = nem::win::hitFrame(layoutOf(f), grid, cw * 1.5, ch * 1.5, 52, 61);
    check(scaled.row == 2 && scaled.column > 3.4 && scaled.column < 3.5, L"mouse: cell sizes in physical pixels carry the display scale");
}

// ---- 行・桁 → 位置（描画のカーソルと同じ数え方からの往復） ----
void testPositionRoundTrip(Check check) {
    nem::Editor ed;
    nem::Buffer& b = ed.currentBuffer();
    // 全角・サロゲートの絵文字・VS16・ZWJ の家族・結合文字・TAB・半角
    const std::wstring tricky = L"a\x6F22\x5B57" L"b\tc\xD83D\xDE00" L"d\x2764\xFE0F" L"e\xD83D\xDC68\x200D\xD83D\xDC69\x200D\xD83D\xDC67"
                                L"f e\x0301g\t\t\xFF21.";
    b.setText(L"first\n" + tricky + L"\nlast");
    nem::Window& w = ed.frames().selectedWindow();
    w.visibleLines = 20;
    w.gotoPoint(0);
    const long long start = b.lineStartOfLine(2), end = b.lineEnd(start);
    const size_t start16 = b.utf16Offset(start);
    auto columnOf = [&](long long p) { return Grid::columnOf(std::wstring_view(b.text()).substr(start16), b.utf16Offset(p) - start16); };
    bool left = true, right = true, grid = true;
    int checked = 0;
    for (long long p = start; p < end; ++p) {
        const int c0 = columnOf(p), c1 = columnOf(p + 1);
        if (c1 == c0) continue;
        ++checked;
        const double quarter = (c1 - c0) / 4.0;
        if (nem::win::positionAtCell(w, 80, 1, c0 + quarter, false) != p) left = false;
        if (nem::win::positionAtCell(w, 80, 1, c1 - quarter, false) != p + 1) right = false;
        if (nem::win::positionAtCell(w, 80, 1, c1 - 0.01, true) != p) grid = false;
    }
    check(checked >= 16, L"mouse: (setup) the mixed line has many clickable characters");
    check(left, L"mouse: the left half of every character gives the position before it (wide, emoji, VS16, ZWJ, combining, TAB)");
    check(right, L"mouse: the right half gives the position after it");
    check(grid, L"mouse: on a cell grid any part of a character gives that character");
    check(columnOf(start + 3) == 5 && nem::win::positionAtCell(w, 80, 1, 5.4, false) == start + 3 &&
              nem::win::positionAtCell(w, 80, 1, 5.6, false) == start + 4,
          L"mouse: (check) the b after two wide characters sits at column 5");
    check(nem::win::positionAtCell(w, 80, 1, 79.0, false) == end, L"mouse: past the end of a line gives the end of that line");
    check(nem::win::positionAtCell(w, 80, 15, 2.2, false) == b.lineStartOfLine(3) + 2, L"mouse: below the last line uses the last line");

    std::wstring many;
    for (int i = 1; i <= 100; ++i) many += L"line " + std::to_wstring(i) + L"\n";
    b.setText(many);
    w.setStartLine(41);
    w.gotoPoint(b.lineStartOfLine(41));
    check(nem::win::positionAtCell(w, 80, 3, 2.2, false) == b.lineStartOfLine(44) + 2, L"mouse: rows count from the window's first line");
}

void testScrolledLongLine(Check check) {
    nem::Editor ed;
    nem::Buffer& b = ed.currentBuffer();
    std::wstring longLine;
    for (int i = 0; i < 200; ++i) longLine += static_cast<wchar_t>(L'a' + i % 26);
    b.setText(longLine + L"\n" + longLine + L"\n");
    nem::Window& w = ed.frames().selectedWindow();
    w.visibleLines = 20;
    w.gotoPoint(200); // 1 行目の末尾。80 桁の窓では 160 桁ぶん左へ送って描く
    const int scrolled = nem::win::lineScrollColumns(200, 80);
    check(scrolled == 160 && nem::win::positionAtCell(w, 80, 0, 10.2, false) == 160 + 10,
          L"mouse: on the horizontally scrolled line the scrolled columns are added");
    check(nem::win::positionAtCell(w, 80, 1, 10.2, false) == b.lineStartOfLine(2) + 10,
          L"mouse: other lines are not scrolled");
    check(nem::win::positionAtCell(w, 39, 0, 5.2, false) == nem::win::lineScrollColumns(200, 39) + 5,
          L"mouse: the scroll follows the window's own width (side by side)");
}

// ---- 下の 1 行 → 入力の位置 ----
// 見えている入力の字を 1 つずつ指して、その字の位置が返ることを確かめる。
bool minibufferRoundTrip(const nem::win::MinibufferLine& l, const std::wstring& input) {
    int pointed = 0;
    for (size_t k = l.inputSkipped; k < input.size(); ++k) {
        const size_t at = l.inputStart + (k - l.inputSkipped);
        if (at >= l.text.size()) break;
        const bool low = input[k] >= 0xDC00 && input[k] <= 0xDFFF;
        if (low) continue;
        if (l.text[at] != input[k]) return false;
        const double column = Grid::columnOf(l.text, at) + 0.25;
        if (nem::win::minibufferInputOffsetAt(l, column, input.size()) != k) return false;
        ++pointed;
    }
    return pointed > 0;
}

void testMinibufferOffsets(Check check) {
    using nem::win::fitMinibuffer;
    using nem::win::minibufferInputOffsetAt;
    const auto fits = fitMinibuffer(L"M-x ", L"abc", 3, L" [No match]", L"", 80);
    check(minibufferInputOffsetAt(fits, 4.2, 3) == 0 && minibufferInputOffsetAt(fits, 5.8, 3) == 2 &&
              minibufferInputOffsetAt(fits, 6.9, 3) == 3,
          L"mouse: minibuffer columns map to the nearest boundary of the input");
    check(minibufferInputOffsetAt(fits, 0.5, 3) == 0, L"mouse: the prompt gives the head of the input");
    check(minibufferInputOffsetAt(fits, 12.0, 3) == 3 && minibufferInputOffsetAt(fits, 70.0, 3) == 3,
          L"mouse: the note and the empty space give the end of the input");
    const std::wstring wide = L"\x65E5\x672C\xD83D\xDE00x";
    const auto japanese = fitMinibuffer(L"Find file: ", wide, 0, L"", L"", 80);
    check(minibufferRoundTrip(japanese, wide) && minibufferInputOffsetAt(japanese, 11 + 1.9, wide.size()) == 1,
          L"mouse: full-width characters and surrogate pairs in the minibuffer");

    std::wstring path = L"~/";
    for (int i = 0; i < 12; ++i) path += L"directory" + std::to_wstring(i) + L"/";
    path += L"tail.txt";
    const auto scrolled = fitMinibuffer(L"Find file: ", path, path.size(), L"", L"", 40);
    check(scrolled.inputSkipped > 0 && minibufferRoundTrip(scrolled, path),
          L"mouse: a scrolled minibuffer maps the visible characters back to the hidden-prefix offsets");
    check(minibufferInputOffsetAt(scrolled, 0.5, path.size()) == scrolled.inputSkipped,
          L"mouse: the prompt of a scrolled line gives the first visible character");
    const std::wstring question = std::wstring(60, L'q') + L" (yes or no) ";
    for (int cols : { 40, 70, 100 }) {
        const auto l = fitMinibuffer(question, path, path.size(), L"", L"", cols);
        check(minibufferRoundTrip(l, path), L"mouse: a long prompt scrolls with the input and offsets still match");
    }
    const auto middle = fitMinibuffer(L"Find file: ", path, 5, L"", L"", 40);
    check(minibufferRoundTrip(middle, path), L"mouse: offsets match while the cursor is near the head of a long input");
}

void testWheelAccumulator(Check check) {
    nem::win::WheelAccumulator w;
    check(w.add(120, 3, 20) == -3 && w.add(-120, 3, 20) == 3, L"mouse: one notch is the system's lines; away from the user scrolls up");
    check(w.add(-40, 3, 20) == 1 && w.add(-40, 3, 20) == 1 && w.add(-40, 3, 20) == 1, L"mouse: small deltas scroll as they add up");
    long long total = 0;
    for (int i = 0; i < 120; ++i) total += w.add(-1, 3, 20);
    check(total >= 2 && total <= 3 && w.remainder < 1.0, L"mouse: very fine deltas are carried over, not lost");
    nem::win::WheelAccumulator page;
    check(page.add(120, 0xFFFFFFFFu, 19) == -19, L"mouse: the one-screen setting scrolls a page");
    check(page.add(120, 0, 19) == 0, L"mouse: zero lines per notch does not scroll");
}

// ---- 中核の操作 ----
struct Two {
    nem::Editor ed;
    nem::Window* top = nullptr;
    nem::Window* bottom = nullptr;
    Two() {
        ed.useCoreMinibuffer();
        nem::Buffer& a = ed.getOrCreateBuffer(L"a");
        std::wstring text;
        for (int i = 1; i <= 100; ++i) text += L"line " + std::to_wstring(i) + L"\n";
        a.setText(text);
        nem::Buffer& b = ed.getOrCreateBuffer(L"b");
        b.setText(L"alpha beta\ngamma delta\n");
        ed.switchToBuffer(L"a");
        a.setPoint(0);
        ed.syncPointToWindow();
        ed.registry.run(L"split-window-below");
        const auto ws = ed.frames().current().windows();
        top = ws[0];
        bottom = ws[1];
        ed.selectWindow(*bottom);
        ed.switchToBuffer(L"b");
        ed.currentBuffer().setPoint(0);
        ed.syncPointToWindow();
        ed.selectWindow(*top);
        for (nem::Window* w : ws) { w->visibleLines = 10; w->recenterRequested = false; w->setStartLine(1); }
    }
    nem::Window& selected() { return ed.frames().selectedWindow(); }
    bool click(nem::Window& w, long long position, int button = 0) {
        MousePoint at;
        at.position = position;
        return ed.mousePress(w, at, button, MouseModifiers{});
    }
};

void testClick(Check check) {
    {
        Two t;
        t.click(*t.bottom, 6);
        check(&t.selected() == t.bottom && t.ed.currentBuffer().name() == L"b" && t.ed.currentBuffer().point() == 6 && t.bottom->point() == 6,
              L"mouse: a click selects the clicked window and puts point there");
        check(t.top->point() == 0, L"mouse: the other window keeps its point");
        t.ed.insertText(L"Z");
        check(t.ed.currentBuffer().text() == L"alpha Zbeta\ngamma delta\n", L"mouse: typing goes to the clicked position");
    }
    {
        Two t;
        t.ed.mousePress(*t.bottom, std::nullopt, 0, MouseModifiers{});
        check(&t.selected() == t.bottom && t.ed.currentBuffer().point() == 0, L"mouse: a click on a modeline only selects the window");
        t.ed.selectWindow(*t.top);
        t.click(*t.bottom, 6, 2);
        t.click(*t.top, 3, 1);
        check(&t.selected() == t.top && t.ed.currentBuffer().point() == 0 && t.bottom->point() == 0,
              L"mouse: right and middle buttons select the window without moving point");
    }
    {
        Two t;
        t.ed.feedKeys(L"C-SPC C-f C-f C-f");
        check(t.ed.currentBuffer().markActive, L"mouse: (setup) a region is active");
        t.click(*t.top, 10);
        check(!t.ed.currentBuffer().markActive && t.ed.currentBuffer().point() == 10, L"mouse: a click deactivates the region");
    }
    {
        Two t;
        t.ed.feedKeys(L"C-k");
        t.click(*t.top, t.ed.currentBuffer().lineStartOfLine(5));
        t.ed.feedKeys(L"C-k");
        check(t.ed.killRingEntry(0).value_or(L"") == L"line 5", L"mouse: kills on both sides of a click are not joined");
    }
    {
        Two t;
        t.ed.feedKeys(L"C-n C-e C-n");
        t.click(*t.top, t.ed.currentBuffer().lineStartOfLine(5) + 1);
        t.ed.feedKeys(L"C-n");
        check(t.ed.currentBuffer().columnOf(t.ed.currentBuffer().point()) == 1, L"mouse: the goal column is taken from the clicked position");
    }
    {
        Two t;
        t.ed.feedKeys(L"C-x");
        t.click(*t.top, 0);
        t.ed.feedKeys(L"2");
        check(t.ed.frames().current().windows().size() == 2 && t.ed.currentBuffer().text().rfind(L"2line 1", 0) == 0,
              L"mouse: a click drops a pending prefix key");
    }
    {
        Two t;
        t.ed.feedKeys(L"M-%");
        t.ed.insertText(L"line");
        t.ed.feedKeys(L"RET");
        t.ed.insertText(L"row");
        t.ed.feedKeys(L"RET");
        check(t.ed.extras->queryReplace.active(), L"mouse: (setup) query-replace is active");
        const std::wstring before = t.ed.findBuffer(L"b")->text();
        t.click(*t.bottom, 0);
        t.ed.insertText(L"y");
        check(!t.ed.extras->queryReplace.active() && t.ed.findBuffer(L"b")->text() == L"y" + before,
              L"mouse: clicking another window ends query-replace so it never edits the other buffer");
    }
    {
        Two t;
        t.ed.feedKeys(L"C-s");
        t.ed.insertText(L"line 3");
        t.click(*t.bottom, 2);
        check(!t.ed.extras->isearch.active() && t.ed.currentBuffer().name() == L"b" && t.ed.currentBuffer().point() == 2,
              L"mouse: a click ends isearch");
    }
}

void testClickMinibuffer(Check check) {
    Two t;
    t.ed.mouseClickMinibuffer(2);
    check(!t.ed.minibufferOpen() && &t.selected() == t.top, L"mouse: the echo area ignores clicks");
    t.ed.feedKeys(L"M-x");
    for (const wchar_t* c : { L"a", L"b", L"c" }) t.ed.insertText(c);
    t.ed.mouseClickMinibuffer(1);
    t.ed.insertText(L"X");
    check(t.ed.minibufferBuffer().text() == L"aXbc", L"mouse: a click in the minibuffer moves its point");
    t.click(*t.bottom, 3);
    check(t.ed.minibufferOpen() && !t.ed.minibufferSelected() && &t.selected() == t.bottom && t.ed.currentBuffer().point() == 3,
          L"mouse: with a question open, clicking a window selects it and keeps the question");
    t.ed.mouseClickMinibuffer(100);
    t.ed.insertText(L"Y");
    check(t.ed.minibufferSelected() && t.ed.minibufferBuffer().text() == L"aXbcY", L"mouse: clicking the minibuffer selects it again (past the end = end)");
    t.ed.feedKeys(L"C-g");
    check(!t.ed.minibufferOpen() && &t.selected() == t.bottom, L"mouse: closing the question returns to the window clicked last");
}

void testWheel(Check check) {
    Two t;
    MousePoint at;
    t.ed.mouseWheel(*t.top, at, 3, MouseModifiers{});
    check(t.top->startLine() == 4 && t.ed.currentBuffer().lineOf(t.ed.currentBuffer().point()) == 4 && &t.selected() == t.top,
          L"mouse: the wheel scrolls the selected window and point follows into view");
    t.ed.mouseWheel(*t.top, at, -3, MouseModifiers{});
    check(t.top->startLine() == 1 && t.ed.currentBuffer().lineOf(t.ed.currentBuffer().point()) == 4,
          L"mouse: scrolling back keeps point while it stays visible");
    const long long before = t.ed.currentBuffer().point();
    t.ed.selectWindow(*t.bottom);
    t.ed.mouseWheel(*t.top, at, 30, MouseModifiers{});
    check(&t.selected() == t.bottom && t.top->startLine() == 31 && t.top->point() != before &&
              t.ed.currentBuffer().name() == L"b" && t.ed.currentBuffer().point() == 0,
          L"mouse: the wheel scrolls the window under the pointer without selecting it");
    t.ed.mouseWheel(*t.top, at, 1000, MouseModifiers{});
    check(t.top->startLine() == t.top->buffer().lineCount(), L"mouse: the wheel stops at the last line");
    t.ed.mouseWheel(*t.top, at, -1000, MouseModifiers{});
    check(t.top->startLine() == 1, L"mouse: and at the first line");
    // 同じバッファを 2 つの窓で出し、選んでいない方を送っても選んでいる窓のポイントは動かない
    t.ed.selectWindow(*t.bottom);
    t.ed.switchToBuffer(L"a");
    t.ed.currentBuffer().setPoint(0);
    t.ed.syncPointToWindow();
    t.ed.mouseWheel(*t.top, at, 40, MouseModifiers{});
    check(t.ed.currentBuffer().point() == 0 && t.bottom->point() == 0 && t.top->startLine() == 41,
          L"mouse: scrolling another window of the same buffer leaves the selected point alone");
}

void testTerminal(Check check) {
    nem::Editor ed;
    std::string sent;
    nem::TerminalSession* session = nullptr;
    ed.terminalHost().hooks.windows = [&ed]() { return ed.frames().allWindows(); };
    ed.terminalHost().hooks.startSession = [&sent, &session](nem::TerminalSession& s, const nem::ConPtyOptions&,
                                                             nem::TerminalSessionCallbacks cb, std::wstring*) {
        session = &s;
        s.startDetached(std::move(cb), [&sent](std::string_view bytes) { sent.append(bytes.data(), bytes.size()); });
        return true;
    };
    ed.registry.call(L"shell");
    nem::Window& term = ed.frames().selectedWindow();
    term.visibleLines = 10;
    term.visibleColumns = 80;
    ed.terminalHost().pumpAll();
    for (int i = 1; i <= 60; ++i) session->injectOutput("row " + std::to_string(i) + "\r\n");
    ed.terminalHost().pumpAll();
    nem::TerminalBuffer* tb = ed.terminalHost().current();
    check(tb && session && tb->scrollbackLines() > 0, L"mouse: (setup) a detached terminal with scrollback");
    if (!tb || !session) return;
    ed.registry.run(L"split-window-below");
    const auto ws = ed.frames().current().windows();
    nem::Window& other = *ws[1];
    other.visibleLines = 10;
    ed.selectWindow(other);
    ed.switchToBuffer(L"*scratch*");
    const std::wstring scratch = ed.currentBuffer().text();

    const long long screenTop = tb->scrollbackLines() + 1; // 画面の 1 行目の行番号（1 始まり）
    term.setStartLine(screenTop);
    term.gotoPoint(term.buffer().lineStartOfLine(screenTop));
    MousePoint at;
    at.row = 2;
    at.column = 5;
    at.position = term.buffer().lineStartOfLine(screenTop + 2) + 3;
    const long long point = term.point();

    sent.clear();
    check(!ed.mousePress(term, at, 0, MouseModifiers{}) && sent.empty() && &ed.frames().selectedWindow() == &term && term.point() == point,
          L"mouse: in char mode without mouse tracking a click selects the window but does not move point");

    session->injectOutput("\x1b[?1000h\x1b[?1006h");
    sent.clear();
    const bool forwarded = ed.mousePress(term, at, 0, MouseModifiers{});
    check(forwarded && sent == "\x1b[<0;6;3M", L"mouse: an application that tracks the mouse receives the press at the screen cell");
    sent.clear();
    ed.mouseRelease(term, at, 0, MouseModifiers{});
    check(sent == "\x1b[<0;6;3m", L"mouse: and the release");
    sent.clear();
    ed.mousePress(term, at, 2, MouseModifiers{});
    check(sent == "\x1b[<2;6;3M", L"mouse: the right button is forwarded as button 2");

    ed.selectWindow(other);
    sent.clear();
    ed.mouseWheel(term, at, -3, MouseModifiers{});
    check(sent == "\x1b[<64;6;3M\x1b[<64;6;3M\x1b[<64;6;3M" && &ed.frames().selectedWindow() == &other && ed.currentBuffer().text() == scratch,
          L"mouse: the wheel goes to the terminal under the pointer even when another window is selected");
    sent.clear();
    ed.mouseWheel(term, at, 25, MouseModifiers{});
    size_t events = 0;
    for (size_t p = sent.find("<65;"); p != std::string::npos; p = sent.find("<65;", p + 1)) ++events;
    check(events == 10, L"mouse: at most ten wheel events per message");

    session->injectOutput("\x1b[?1000l\x1b[?1049h");
    ed.terminalHost().pumpAll();
    sent.clear();
    ed.mouseWheel(term, at, -2, MouseModifiers{});
    check(sent == "\x1b[A\x1b[A", L"mouse: on the alternate screen the wheel sends up arrows");
    sent.clear();
    ed.mouseWheel(term, at, 1, MouseModifiers{});
    check(sent == "\x1b[B", L"mouse: and down arrows");

    session->injectOutput("\x1b[?1049l");
    ed.terminalHost().pumpAll();
    term.visibleLines = 10;
    const long long start = term.startLine();
    sent.clear();
    ed.mouseWheel(term, at, -4, MouseModifiers{});
    check(sent.empty() && term.startLine() == start - 4, L"mouse: otherwise the wheel scrolls back through the terminal's history");

    ed.selectWindow(term);
    ed.registry.run(L"terminal-copy-mode");
    MousePoint copy = at;
    copy.position = 7;
    sent.clear();
    ed.mousePress(term, copy, 0, MouseModifiers{});
    check(sent.empty() && ed.currentBuffer().point() == 7, L"mouse: in copy mode a click places point as in any buffer");
}

} // namespace

void runMouseTests(void (*check)(bool, const wchar_t*)) {
    testHitFrame(check);
    testPositionRoundTrip(check);
    testScrolledLongLine(check);
    testMinibufferOffsets(check);
    testWheelAccumulator(check);
    testClick(check);
    testClickMinibuffer(check);
    testWheel(check);
    testTerminal(check);
}

} // namespace nemtest
