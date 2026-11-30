// nem-selftest: NemWin の描画周り（Renderer・Theme・Clipboard）の窓無しで通る検査。
//   Direct2D の窓・DirectWrite のフォントは触らない（selftest はコンソール exe）。純粋な計算だけを見る。
//   ビルド未確認（この PC に Build Tools が無い）。
#include "NemWin/Clipboard.h"
#include "NemWin/Renderer.h"
#include "NemWin/Theme.h"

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
}

} // namespace nemtest
