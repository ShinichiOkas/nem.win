// nem-selftest: NemWin の描画周り（Renderer・Theme・Clipboard）の窓無しで通る検査。
//   Direct2D の窓・DirectWrite のフォントは触らない（selftest はコンソール exe）。純粋な計算だけを見る。
//   ビルド未確認（この PC に Build Tools が無い）。
#include "NemCore/Editor.h"
#include "NemCore/Grep.h"
#include "NemWin/Clipboard.h"
#include "NemWin/KeyTranslate.h"
#include "NemWin/Renderer.h"
#include "NemWin/Theme.h"
#include "NemWin/ViewModel.h"

#include <algorithm>
#include <string>
#include <vector>

namespace nemtest {

using nem::win::ColorRef;
using nem::win::Face;
using nem::win::FaceTable;
using nem::win::Grid;
using nem::win::LayoutNode;
using nem::win::Rgba;
using nem::win::Theme;
using nem::win::WindowRect;

namespace {

bool sameColor(const Rgba& a, const Rgba& b) {
    auto nearEq = [](float x, float y) { return x > y ? x - y < 0.002f : y - x < 0.002f; };
    return nearEq(a.r, b.r) && nearEq(a.g, b.g) && nearEq(a.b, b.b);
}

// 16 色の表が「全部そろって・白と黒が明暗で反転している」ことを見る。
void checkPalette(const Theme& t, bool dark, void (*check)(bool, const wchar_t*)) {
    const auto& p = t.palette16();
    check(p.size() == 16, dark ? L"Theme::dark palette16 has 16 entries" : L"Theme::light palette16 has 16 entries");
    if (p.size() != 16) return;
    // 0 と 15 は明暗で違う（反転の向き: 暗い外観では 15 の方が明るい、明るい外観では 0 の方が暗い）
    auto lum = [](const Rgba& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; };
    check(lum(p[0]) < lum(p[15]), dark ? L"dark: palette 0 darker than 15" : L"light: palette 0 darker than 15");
    // 1〜6 と 9〜14 は彩度のある色（真っ黒・真っ白ではない）
    bool chromatic = true;
    for (int i : { 1, 2, 3, 4, 5, 6, 9, 10, 11, 12, 13, 14 }) {
        const Rgba& c = p[static_cast<size_t>(i)];
        float mx = std::max({ c.r, c.g, c.b }), mn = std::min({ c.r, c.g, c.b });
        if (mx - mn < 0.1f) chromatic = false;
    }
    check(chromatic, dark ? L"dark: palette 1-6,9-14 are chromatic" : L"light: palette 1-6,9-14 are chromatic");
}

} // namespace

void runRenderTests(void (*check)(bool, const wchar_t*)) {
    // ---- 1. 格子: 1 コードポイントの幅 ----
    check(Grid::charWidth(U'a') == 1, L"Grid::charWidth('a') == 1");
    check(Grid::charWidth(U'あ') == 2, L"Grid::charWidth(hiragana) == 2");
    check(Grid::charWidth(U'漢') == 2, L"Grid::charWidth(kanji) == 2");
    check(Grid::charWidth(U'Ａ') == 2, L"Grid::charWidth(fullwidth A) == 2");
    check(Grid::charWidth(U'ｱ') == 1, L"Grid::charWidth(halfwidth katakana) == 1");
    check(Grid::charWidth(0x0301) == 0, L"Grid::charWidth(combining acute) == 0");
    check(Grid::charWidth(0x200D) == 0, L"Grid::charWidth(ZWJ) == 0");
    check(Grid::charWidth(0xFE0F) == 0, L"Grid::charWidth(VS16) == 0");
    check(Grid::charWidth(0x1F600) == 2, L"Grid::charWidth(emoji) == 2");

    // ---- 2. 格子: 文字列の幅と桁 ----
    check(Grid::textWidth(L"abc") == 3, L"Grid::textWidth(abc) == 3");
    check(Grid::textWidth(L"aあb") == 4, L"Grid::textWidth(a-hiragana-b) == 4");
    check(Grid::textWidth(L"\tx") == 9, L"Grid::textWidth(TAB x) == 9 (tab to 8)");
    check(Grid::textWidth(L"ab\tx") == 9, L"Grid::textWidth(ab TAB x) == 9");
    check(Grid::textWidth(L"ab\tx", 4) == 5, L"Grid::textWidth(ab TAB x, tab=4) == 5");
    check(Grid::textWidth(L"\xD83D\xDE00") == 2, L"Grid::textWidth(surrogate pair emoji) == 2");
    check(Grid::textWidth(L"\x270C\xFE0Fx") == 3 && Grid::textWidth(L"\x270Cx") == 2, L"Grid::textWidth(symbol + VS16) takes 2 cells");
    check(Grid::columnOf(L"aあb", 0) == 0, L"Grid::columnOf(pos 0) == 0");
    check(Grid::columnOf(L"aあb", 1) == 1, L"Grid::columnOf(pos 1) == 1");
    check(Grid::columnOf(L"aあb", 2) == 3, L"Grid::columnOf(pos 2, after wide) == 3");
    check(Grid::columnOf(L"aあb", 3) == 4, L"Grid::columnOf(pos end) == 4");

    Grid g;
    g.cellW = 8.0f;
    g.cellH = 20.0f;
    check(g.colsFor(800.0f) == 100 && g.rowsFor(600.0f) == 30, L"Grid::colsFor/rowsFor");
    check(g.columnX(3) == 24.0f && g.rowY(2) == 40.0f, L"Grid::columnX/rowY");

    // ---- 3. 窓の配置（concepts.md §7） ----
    {
        auto rects = nem::win::layoutWindows(LayoutNode::leaf(0), 80, 24);
        check(rects.size() == 1 && rects[0].col == 0 && rects[0].row == 0 && rects[0].cols == 80 && rects[0].rows == 24,
              L"layoutWindows(leaf) fills the whole area");
    }
    {
        auto root = LayoutNode::split(LayoutNode::Kind::Stacked, LayoutNode::leaf(0), LayoutNode::leaf(1));
        auto rects = nem::win::layoutWindows(root, 80, 24);
        check(rects.size() == 2, L"layoutWindows(stacked) yields 2 rects");
        if (rects.size() == 2) {
            const WindowRect* a = &rects[0];
            const WindowRect* b = &rects[1];
            if (a->windowIndex != 0) std::swap(a, b);
            check(a->cols == 80 && b->cols == 80, L"stacked: both full width");
            check(a->rows + b->rows == 24, L"stacked: rows sum to total");
            check(a->row == 0 && b->row == a->rows, L"stacked: second starts below first");
            check(a->rows >= 11 && a->rows <= 13, L"stacked: split roughly in half");
        }
    }
    {
        auto root = LayoutNode::split(LayoutNode::Kind::SideBySide, LayoutNode::leaf(0), LayoutNode::leaf(1));
        auto rects = nem::win::layoutWindows(root, 81, 24);
        check(rects.size() == 2, L"layoutWindows(sideBySide) yields 2 rects");
        if (rects.size() == 2) {
            const WindowRect* a = &rects[0];
            const WindowRect* b = &rects[1];
            if (a->windowIndex != 0) std::swap(a, b);
            check(a->rows == 24 && b->rows == 24, L"sideBySide: both full height");
            check(a->col == 0 && b->col > a->col + a->cols - 1, L"sideBySide: second right of first");
            check(a->cols + b->cols <= 81 && a->cols + b->cols >= 79, L"sideBySide: cols sum to total minus separator");
        }
    }
    {
        // 入れ子: 上下に割った下を左右に割る
        auto root = LayoutNode::split(LayoutNode::Kind::Stacked, LayoutNode::leaf(0),
                                      LayoutNode::split(LayoutNode::Kind::SideBySide, LayoutNode::leaf(1), LayoutNode::leaf(2)));
        auto rects = nem::win::layoutWindows(root, 80, 24);
        check(rects.size() == 3, L"layoutWindows(nested) yields 3 rects");
        bool allInside = true;
        for (const auto& r : rects) {
            if (r.col < 0 || r.row < 0 || r.col + r.cols > 80 || r.row + r.rows > 24 || r.cols <= 0 || r.rows <= 0) allInside = false;
        }
        check(allInside, L"nested: every rect inside the area and non-empty");
    }

    // ---- 4. 顔（options-modes.md §3.6） ----
    {
        FaceTable faces;
        check(faces.find(L"default") != nullptr || !faces.names().empty(), L"FaceTable has built-in faces");
        check(faces.find(L"no-such-face") == nullptr, L"FaceTable::find(unknown) == nullptr");
        Face bold;
        bold.bold = true;
        faces.set(L"my-face", bold);
        const Face* f = faces.find(L"my-face");
        check(f && f->bold && !f->italic, L"FaceTable::set/find round trip");

        // 重ね: bg は後が勝つ、fg は前が既定なら後の物
        Face under;
        under.fg = ColorRef::named(L"red");
        under.bg = ColorRef::indexed(1);
        Face over;
        over.bg = ColorRef::indexed(2);
        Face r = FaceTable::overlay(under, over);
        check(r.bg.kind == ColorRef::Kind::Indexed && r.bg.index == 2, L"overlay: bg replaced by later face");
        check(r.fg.kind == ColorRef::Kind::Named && r.fg.name == L"red", L"overlay: fg kept when later face has none");
        Face under2;
        Face over2;
        over2.fg = ColorRef::named(L"blue");
        Face r2 = FaceTable::overlay(under2, over2);
        check(r2.fg.kind == ColorRef::Kind::Named && r2.fg.name == L"blue", L"overlay: fg taken from later face when earlier is default");
        check(Face{}.isDefault() && !bold.isDefault(), L"Face::isDefault");
    }

    // ---- 5. ColorRef の表記 ----
    {
        ColorRef c;
        check(ColorRef::parse(L"12", c) && c.kind == ColorRef::Kind::Indexed && c.index == 12, L"ColorRef::parse(12)");
        check(ColorRef::parse(L"255", c) && c.index == 255, L"ColorRef::parse(255)");
        check(!ColorRef::parse(L"256", c), L"ColorRef::parse(256) fails");
        check(ColorRef::parse(L"#1A2b3C", c) && c.kind == ColorRef::Kind::Rgb && c.rgb == 0x1A2B3C, L"ColorRef::parse(#rrggbb)");
        check(!ColorRef::parse(L"#12345", c), L"ColorRef::parse(short hex) fails");
        check(ColorRef::parse(L"@link", c) && c.kind == ColorRef::Kind::Named && c.name == L"link", L"ColorRef::parse(@link)");
        check(!ColorRef::parse(L"@", c), L"ColorRef::parse(@ alone) fails");
        check(!ColorRef::parse(L"", c), L"ColorRef::parse(empty) fails");
    }

    // ---- 6. Theme: 明暗の固定表と色の割り当て ----
    {
        Theme light = Theme::light();
        Theme dark = Theme::dark();
        check(!light.isDark() && dark.isDark(), L"Theme::light/dark isDark");
        checkPalette(light, false, check);
        checkPalette(dark, true, check);

        // named 色: 表の名前が全部解決できる（明暗とも）
        const auto& names = nem::win::namedColorNames();
        check(names.size() == 16, L"namedColorNames has 16 names");
        bool allLight = true, allDark = true;
        for (const auto& n : names) {
            Rgba out;
            if (!light.named(n, out)) allLight = false;
            if (!dark.named(n, out)) allDark = false;
        }
        check(allLight, L"Theme::light resolves every named colour");
        check(allDark, L"Theme::dark resolves every named colour");
        Rgba tmp;
        check(!light.named(L"no-such-colour", tmp), L"Theme::named(unknown) == false");

        // link と accent はアクセント色
        Rgba link, accent;
        check(light.named(L"link", link) && light.named(L"accent", accent) && sameColor(link, accent) && sameColor(link, light.accent()),
              L"named link == accent == Theme::accent()");

        // secondary は前景と背景の間
        Rgba secondary;
        light.named(L"secondary", secondary);
        auto lum = [](const Rgba& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; };
        float lf = lum(light.foreground()), lb = lum(light.background()), ls = lum(secondary);
        check((ls > std::min(lf, lb)) && (ls < std::max(lf, lb)), L"named secondary lies between fg and bg");

        // 番号: 0〜255 全部、256 は範囲外
        bool allIdx = true;
        for (int i = 0; i < 256; ++i) { Rgba o; if (!dark.indexed(i, o)) allIdx = false; }
        check(allIdx, L"Theme::indexed resolves 0..255");
        Rgba o;
        check(!dark.indexed(256, o) && !dark.indexed(-1, o), L"Theme::indexed(256/-1) == false");
        check(dark.indexed(16, o) && sameColor(o, Rgba::fromRgb(0x000000)), L"indexed 16 is cube black");
        check(dark.indexed(231, o) && sameColor(o, Rgba::fromRgb(0xFFFFFF)), L"indexed 231 is cube white");
        check(dark.indexed(196, o) && sameColor(o, Rgba::fromRgb(0xFF0000)), L"indexed 196 is pure red");
        check(dark.indexed(232, o) && sameColor(o, Rgba::fromRgb(0x080808)), L"indexed 232 is grey 8");
        check(dark.indexed(255, o) && sameColor(o, Rgba::fromRgb(0xEEEEEE)), L"indexed 255 is grey 238");

        // resolve: None は既定、Rgb はそのまま、知らない名前は既定
        Rgba def = Rgba::fromRgb(0x123456);
        check(sameColor(dark.resolve(ColorRef::none(), def), def), L"resolve(None) -> default");
        check(sameColor(dark.resolve(ColorRef::fromRgb(0xABCDEF), def), Rgba::fromRgb(0xABCDEF)), L"resolve(Rgb) -> itself");
        check(sameColor(dark.resolve(ColorRef::named(L"nope"), def), def), L"resolve(unknown named) -> default");
        check(sameColor(dark.resolve(ColorRef::indexed(196), def), Rgba::fromRgb(0xFF0000)), L"resolve(indexed 196) -> red");

        // モードラインの背景は本体の背景と違う
        check(!sameColor(dark.modelineBackground(), dark.background()), L"modeline bg differs from bg");
        check(!sameColor(dark.modelineBackground(), dark.modelineInactiveBackground()), L"active/inactive modeline bg differ");
    }

    // ---- 7. クリップボードの行末（W-20） ----
    {
        using nem::win::fromClipboardText;
        using nem::win::toClipboardText;
        check(toClipboardText(L"a\nb\n") == L"a\r\nb\r\n", L"toClipboardText LF -> CRLF");
        check(toClipboardText(L"a\r\nb") == L"a\r\nb", L"toClipboardText keeps existing CRLF (no doubling)");
        check(toClipboardText(L"") == L"", L"toClipboardText(empty)");
        check(toClipboardText(L"no newline") == L"no newline", L"toClipboardText(no newline) unchanged");
        check(fromClipboardText(L"a\r\nb\r\n") == L"a\nb\n", L"fromClipboardText CRLF -> LF");
        check(fromClipboardText(L"a\rb") == L"a\rb", L"fromClipboardText keeps lone CR");
        check(fromClipboardText(L"a\nb") == L"a\nb", L"fromClipboardText LF unchanged");
        check(fromClipboardText(toClipboardText(L"x\ny\nz")) == L"x\ny\nz", L"clipboard round trip");

        // beforeYank の同期の規則（OS のクリップボードは触らない: writeText が失敗しても lastSynced が動かないことだけ見る）
        nem::win::ClipboardBridge bridge;
        check(bridge.lastSynced().empty(), L"ClipboardBridge starts with no synced text");
    }

    // ---- 8. 中核の窓 → 描画の形（ViewModel） ----
    {
        nem::Editor ed;
        nem::Buffer& b = ed.currentBuffer();
        b.setText(L"\xD83D\xDE00\xD83D\xDE00x\nsecond\nthird\n"); // 絵文字 2 つ（書記素 2・UTF-16 で 4）
        nem::Window& w = ed.frames().selectedWindow();
        w.gotoPoint(3); // 1 行目の末尾（書記素で 3）
        auto v = nem::win::makeWindowView(w, true);
        check(v.point == 5, L"makeWindowView: point is a UTF-16 offset (surrogate pairs)");
        check(v.topLine == 0, L"makeWindowView: topLine is 0-based (first line is not skipped)");
        check(!v.regionActive, L"makeWindowView: no region without an active mark");
        b.setMark(1);
        b.markActive = true;
        v = nem::win::makeWindowView(w, true);
        check(v.regionActive && v.regionStart == 2 && v.regionEnd == 5, L"makeWindowView: region is in UTF-16 offsets");
        check(!nem::win::makeWindowView(w, false).regionActive, L"makeWindowView: region only on the selected window");
        w.gotoPoint(0);
        v = nem::win::makeWindowView(w, true);
        check(v.regionActive && v.regionStart == 0 && v.regionEnd == 2, L"makeWindowView: region with point before mark");
    }
    {
        nem::Editor ed;
        std::wstring text;
        for (int i = 1; i <= 100; ++i) text += L"line " + std::to_wstring(i) + L"\n";
        nem::Buffer& b = ed.currentBuffer();
        b.setText(text);
        nem::Window& w = ed.frames().selectedWindow();
        w.recenterRequested = false;
        w.gotoPoint(0);
        const nem::win::GridSize grid{ 80, 22 }; // 下 1 行はミニバッファ、窓の最後の 1 行はモードライン → 本文 20 行
        nem::win::syncWindowGeometry(ed.frames().current(), grid);
        check(w.visibleLines == 20 && w.visibleColumns == 80, L"syncWindowGeometry: lines/columns from the grid");
        check(nem::win::makeWindowView(w, true).topLine == 0, L"syncWindowGeometry: no scroll while point is visible");
        check(!nem::win::syncWindowGeometry(ed.frames().current(), grid), L"syncWindowGeometry: unchanged size -> false");
        w.gotoPoint(b.lineStartOfLine(50));
        nem::win::syncWindowGeometry(ed.frames().current(), grid);
        check(w.startLine() == 40, L"syncWindowGeometry: scrolls so that point is centered");
        w.gotoPoint(b.lineStartOfLine(55));
        w.recenterRequested = true; // C-l
        nem::win::syncWindowGeometry(ed.frames().current(), grid);
        check(w.startLine() == 45 && !w.recenterRequested, L"syncWindowGeometry: recenter request is honored");
        ed.frames().current().split(true); // 左右
        check(nem::win::syncWindowGeometry(ed.frames().current(), grid), L"syncWindowGeometry: split changes size");
        const auto ws = ed.frames().current().windows();
        check(ws.size() == 2 && ws[0]->visibleColumns + ws[1]->visibleColumns == 79 && ws[1]->visibleLines == 20,
              L"syncWindowGeometry: side by side shares the columns");
    }
    check(nem::win::lineScrollColumns(0, 80) == 0 && nem::win::lineScrollColumns(78, 80) == 0,
          L"lineScrollColumns: no scroll while the cursor fits");
    check(nem::win::lineScrollColumns(79, 80) == 39 && nem::win::lineScrollColumns(150, 80) == 110,
          L"lineScrollColumns: scrolls the cursor to the middle when it would leave the window");

    // ---- compile・grep の出力のバッファは「変更あり」にしない（モードラインは %%。nem.mac と同じ） ----
    {
        nem::Editor ed;
        bool unmodified = true;
        for (const wchar_t* name : {L"*grep*", L"*compilation*"}) {
            ed.compile->setStaticResult(name, L"cmd", L".", {L"one", L"two"}, name[1] == L'g');
            nem::Buffer* out = ed.findBuffer(name);
            if (!out || out->modified() || out->text().find(L"two") == std::wstring::npos) { unmodified = false; continue; }
            ed.switchToBuffer(name);
            const std::wstring line = nem::win::modeLineText(ed.frames().selectedWindow(), nem::FileCoding{}, true, false, L"Grep");
            if (line.find(L"U:%%") == std::wstring::npos) unmodified = false;
        }
        check(unmodified, L"modeline: *grep* and *compilation* show %% (output is not a modification)");
    }

    // ---- ミニバッファの 1 行の横の送り（fitMinibuffer）: 打っている所と後ろの注記が必ず見える ----
    {
        using nem::win::fitMinibuffer;
        using nem::win::Grid;
        auto cursorColumn = [](const nem::win::MinibufferLine& l) { return Grid::columnOf(l.text, l.cursor); };
        const auto fits = fitMinibuffer(L"Find file: ", L"~/a.txt", 7, L"", L"", 80);
        check(fits.text == L"Find file: ~/a.txt" && fits.cursor == fits.text.size(), L"fitMinibuffer: a short line is left as it is");

        std::wstring path = L"~/";
        for (int i = 0; i < 12; ++i) path += L"directory" + std::to_wstring(i) + L"/";
        path += L"tail.txt";
        const auto longPath = fitMinibuffer(L"Find file: ", path, path.size(), L"", L"", 40);
        check(Grid::textWidth(longPath.text) <= 40 && cursorColumn(longPath) == 39 && longPath.cursor == longPath.text.size() &&
                  longPath.text.rfind(L"Find file: $", 0) == 0 && longPath.text.size() >= 8 &&
                  longPath.text.substr(longPath.text.size() - 8) == L"tail.txt",
              L"fitMinibuffer: a long path keeps the prompt, marks the cut with $ and shows the end with the cursor");

        const std::wstring note = L" [No match]";
        const auto noted = fitMinibuffer(L"Find file: ", path, path.size(), note, L"", 40);
        check(Grid::textWidth(noted.text) <= 40 && noted.text.find(L"tail.txt [No match]") != std::wstring::npos &&
                  noted.cursor + note.size() == noted.text.size(),
              L"fitMinibuffer: the transient note stays visible behind the cursor");

        const auto longNote = fitMinibuffer(L"M-x ", L"abcdefghij", 10, std::wstring(100, L'n'), L"", 30);
        check(Grid::textWidth(longNote.text) <= 30 && longNote.text.find(L"cdefghij") != std::wstring::npos && cursorColumn(longNote) < 30,
              L"fitMinibuffer: a very long note never pushes the typed text out of sight");

        const std::wstring question(60, L'q');
        const auto longPrompt = fitMinibuffer(question + L" (yes or no) ", L"ye", 2, L"", L"", 40);
        check(Grid::textWidth(longPrompt.text) <= 40 && longPrompt.text[0] == L'$' && cursorColumn(longPrompt) == 39 &&
                  longPrompt.text.find(L"(yes or no) ye") != std::wstring::npos,
              L"fitMinibuffer: a prompt longer than half the window scrolls with the input");

        const std::wstring wide(40, L'\x6F22'); // 全角
        const auto japanese = fitMinibuffer(L"Find file: ", wide, wide.size(), L"", L"", 30);
        check(Grid::textWidth(japanese.text) <= 30 && cursorColumn(japanese) <= 29 && cursorColumn(japanese) >= 28,
              L"fitMinibuffer: full-width characters are not split and the cursor stays inside");

        const std::wstring composition = L"\x306B\x307B\x3093";
        const auto composing = fitMinibuffer(L"Find file: ", path, path.size(), L"", composition, 40);
        check(cursorColumn(composing) + Grid::textWidth(composition) + 1 <= 40,
              L"fitMinibuffer: room is left for the IME composition and its caret");

        bool inside = true;
        for (int cols = 2; cols <= 60; ++cols) {
            const auto l = fitMinibuffer(L"Find file: ", path, path.size(), L" [Sole completion]", L"", cols);
            if (l.cursor > l.text.size() || cursorColumn(l) >= cols || Grid::textWidth(l.text) > cols) inside = false;
        }
        check(inside, L"fitMinibuffer: the cursor is inside the window at every width from 2 to 60");
    }

    // ---- 13. C-v／M-v ----
    {
        nem::Editor ed;
        std::wstring text;
        for (int i = 1; i <= 100; ++i) text += L"line " + std::to_wstring(i) + L"\n";
        nem::Buffer& b = ed.currentBuffer();
        b.setText(text);
        b.setPoint(0);
        ed.syncPointToWindow();
        nem::Window& w = ed.frames().selectedWindow();
        w.visibleLines = 20;
        w.recenterRequested = false;
        ed.feedKeys(L"C-v");
        check(w.startLine() == 19 && b.lineOf(b.point()) == 19 && w.point() == b.point(), L"C-v scrolls one screen and keeps point visible");
        ed.feedKeys(L"C-v M-v");
        check(w.startLine() == 19, L"M-v scrolls back one screen");
        ed.feedKeys(L"C-u 3 C-v");
        check(w.startLine() == 22, L"C-u 3 C-v scrolls 3 lines");
        ed.feedKeys(L"M-v M-v");
        check(w.startLine() == 1 && b.lineOf(b.point()) <= 20, L"M-v stops at the top and keeps point visible");
    }

    // ---- 12. モードラインと一致の強調 ----
    {
        nem::Editor ed;
        nem::Buffer& b = ed.currentBuffer();
        b.setText(L"\xD83D\xDE00 abc\n");
        nem::Window& w = ed.frames().selectedWindow();
        w.visibleLines = 20;
        w.gotoPoint(2);
        nem::FileCoding coding;
        check(nem::win::modeLineText(w, coding, false, false, L"Fundamental") ==
                  L" U:--  " + b.name() + L"    All  L1  C2    (Fundamental)",
              L"modeLineText: UTF-8/LF unmodified");
        coding.encoding = nem::Encoding::Cp932;
        coding.lineEnding = nem::LineEnding::Crlf;
        b.setModified(true);
        check(nem::win::modeLineText(w, coding, false, false, L"Text").rfind(L" S\\**  ", 0) == 0, L"modeLineText: CP932/CRLF modified");
        check(nem::win::modeLineText(w, coding, true, false, L"Text").rfind(L" S\\%*  ", 0) == 0, L"modeLineText: read-only modified");
        b.setModified(false);
        check(nem::win::modeLineText(w, coding, true, false, L"Text").rfind(L" S\\%%  ", 0) == 0, L"modeLineText: read-only");
        check(nem::win::modeLineText(w, coding, true, true, L"Term:char").rfind(L" S\\--  ", 0) == 0, L"modeLineText: a terminal is not shown as read-only");
        std::wstring many;
        for (int i = 0; i < 100; ++i) many += L"x\n";
        b.setText(many);
        w.visibleLines = 21;
        w.setStartLine(1);
        check(nem::win::modeLineText(w, coding, false, false, L"m").find(L"    Top  ") != std::wstring::npos, L"modeLineText: Top");
        w.setStartLine(41);
        check(nem::win::modeLineText(w, coding, false, false, L"m").find(L"    50%  ") != std::wstring::npos, L"modeLineText: percent");
        w.setStartLine(101);
        check(nem::win::modeLineText(w, coding, false, false, L"m").find(L"    Bot  ") != std::wstring::npos, L"modeLineText: Bot");

        b.setText(L"\xD83D\xDE00 abc\n");
        auto v = nem::win::makeWindowView(w, true, nem::win::GraphemeRange{ 2, 5 });
        check(v.matchActive && v.matchStart == 3 && v.matchEnd == 6, L"makeWindowView: the search match is in UTF-16 offsets");
        check(!nem::win::makeWindowView(w, false, nem::win::GraphemeRange{ 2, 5 }).matchActive,
              L"makeWindowView: the search match only on the selected window");
    }
    {
        // レジスタの 1 文字読みに修飾つきのキーが来たら、言って止める
        nem::Editor ed;
        std::wstring lastEcho;
        ed.echoCallback = [&lastEcho](const std::wstring& s) { lastEcho = s; };
        ed.currentBuffer().setText(L"abc");
        ed.readChar = [](const std::wstring&, std::function<void(const std::wstring&)> done) { done(L"C-a"); };
        ed.feedKeys(L"C-x r SPC");
        check(lastEcho == L"レジスタには 1 文字を使います: C-a", L"register: a modified key is refused with a message");
    }

    // ---- 11. M-x compile の問い ----
    {
        nem::Editor ed;
        std::wstring prompt, history, initial;
        ed.askString = [&](const std::wstring& p, const std::wstring& h, nem::AskStringHook::Done, const nem::AskOptions& o) {
            prompt = p;
            history = h;
            initial = o.initial;
        };
        ed.registry.run(L"compile");
        check(prompt == L"Compile command: " && history == L"compile" && !initial.empty(),
              L"M-x compile asks with the default command as the initial input");
        check(!ed.compile->running(), L"M-x compile does not start before the answer");
        ed.registry.run(L"grep");
        check(prompt == L"Run grep (like this): " && history == L"grep" && initial == ed.grep->grepCommand() + L" ",
              L"M-x grep asks with grep-command as the initial input");
    }

    // ---- 10. OS のキー → キー名（日本語配列と US 配列で同じになる打鍵だけを見る） ----
    {
        auto name = [](WPARAM vk, bool ctrl, bool alt, bool shift) {
            nem::win::Modifiers m;
            m.ctrl = ctrl;
            m.alt = alt;
            m.shift = shift;
            return nem::win::translateKeyDown(vk, 0, true, m).keyName;
        };
        check(name('5', true, true, true) == L"C-M-%", L"key: Ctrl+Alt+Shift+5 -> C-M-%");
        check(nem::win::asciiCapableChar(L"(", L"*") == L"(", L"key: after a prefix the current layout wins (JIS Shift+8 is '(')");
        check(nem::win::asciiCapableChar(L"\x0439", L"q") == L"q" && nem::win::asciiCapableChar(L"", L"x") == L"x",
              L"key: after a prefix a non-ASCII layout falls back to the US layout");
        check(name('A', true, false, true) == L"C-a", L"key: Ctrl+Shift+A -> C-a (W-22)");
        check(name('A', false, true, true) == L"M-A", L"key: Alt+Shift+A -> M-A");
        check(name('E', true, false, false) == L"C-e", L"key: Ctrl+E -> C-e");
    }

    // ---- 9. 窓の普通の文字（insertText）とキーの扱い ----
    {
        nem::Editor ed;
        std::wstring lastEcho;
        ed.echoCallback = [&lastEcho](const std::wstring& s) { lastEcho = s; };
        nem::Buffer& b = ed.currentBuffer();
        b.setText(L"a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\n");
        b.setPoint(0);
        ed.syncPointFromWindow();
        ed.frames().selectedWindow().gotoPoint(0);
        const std::wstring before = b.text();
        ed.feedKey(L"C-u");
        ed.insertText(L"1");
        ed.insertText(L"0");
        ed.feedKey(L"C-n");
        check(b.text() == before && b.lineOf(b.point()) == 11, L"insertText: digits after C-u extend the prefix argument");
        ed.feedKey(L"C-x");
        check(lastEcho == L"C-x-", L"feedKey: pending prefix is echoed");
        ed.feedKey(L"o");
        check(lastEcho.empty(), L"feedKey: the prefix echo is cleared when the command resolves");
        ed.keymaps.localSetKey(L"z", L"end-of-buffer");
        ed.insertText(L"z");
        check(b.text() == before && b.point() == b.size(), L"insertText: a character bound by the mode runs its command");
        ed.insertText(L"y");
        check(b.text() == before + L"y", L"insertText: an unbound character is inserted");
    }
}

} // namespace nemtest
