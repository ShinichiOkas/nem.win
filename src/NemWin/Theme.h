// NemWin: 外観（明暗テーマ・アクセント色）と色の解決。
//   `named` 色（options-modes.md §3.6 の表: link・secondary・tertiary・accent・code-bg・quote-bg・blue…gray）と
//   16 色番号（0〜15。明暗で 0・7・15 を変える）・256 色（16〜231 の色立方体・232〜255 の灰）を、
//   Windows の明暗テーマ（UISettings の背景色／前景色）とアクセント色（UISettings.GetColorValue(Accent)）に割り当てる。
//   テーマの切り替え（UISettings.ColorValuesChanged）は Theme::watch で受け、窓へ WM_NEM_THEME_CHANGED を送る。
//   OS の値は Theme::fromSystem()（C++/WinRT。Windows SDK 同梱）。窓無しの検査では Theme::light()／dark() の固定表を使う。
#pragma once

#include <windows.h>
#include <d2d1.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace nem::win {

// 色の参照（options-modes.md §3.6 の 3 種 ＋ なし）。
struct ColorRef {
    enum class Kind { None, Indexed, Rgb, Named };
    Kind kind = Kind::None;
    int index = 0;              // Indexed: 0〜255
    uint32_t rgb = 0;           // Rgb: 0xRRGGBB
    std::wstring name;          // Named: "link" など（`@` は付けない）

    static ColorRef none() { return {}; }
    static ColorRef indexed(int i) { ColorRef c; c.kind = Kind::Indexed; c.index = i; return c; }
    static ColorRef fromRgb(uint32_t v) { ColorRef c; c.kind = Kind::Rgb; c.rgb = v & 0xFFFFFF; return c; }
    static ColorRef named(std::wstring n) { ColorRef c; c.kind = Kind::Named; c.name = std::move(n); return c; }

    // 顔の文字表記の色（`0`〜`255`・`#rrggbb`・`@名前`）を読む。読めなければ false。
    static bool parse(std::wstring_view s, ColorRef& out);
};

// RGBA（0〜1）。D2D1_COLOR_F と同じ並び。
struct Rgba {
    float r = 0, g = 0, b = 0, a = 1;
    static Rgba fromRgb(uint32_t v, float a = 1.0f) {
        return { ((v >> 16) & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, (v & 0xFF) / 255.0f, a };
    }
    D2D1_COLOR_F d2d() const { return D2D1_COLOR_F{ r, g, b, a }; }
    Rgba withAlpha(float na) const { Rgba c = *this; c.a = na; return c; }
};

// `named` 色の名前の全部（options-modes.md §3.6 の表の順）。selftest で割り当て表の網羅を確かめる。
const std::vector<std::wstring>& namedColorNames();

constexpr UINT WM_NEM_THEME_CHANGED = WM_APP + 0x54; // 'T'

class Theme {
public:
    // OS の値から作る（UISettings: Background／Foreground／Accent。暗いかは背景の明度で判定）。失敗したら dark() を返す。
    static Theme fromSystem();
    // 固定の表（窓無しの検査・UISettings が無いとき）。
    static Theme light();
    static Theme dark();

    bool isDark() const { return dark_; }
    Rgba foreground() const { return fg_; }
    Rgba background() const { return bg_; }
    Rgba accent() const { return accent_; }
    Rgba modelineBackground() const;   // 選んでいる窓のモードライン
    Rgba modelineInactiveBackground() const;
    Rgba cursor() const { return fg_; }
    Rgba region() const;               // リージョン（ポイントとマークの間）の背景。アクセント色を背景に重ねる
    Rgba match() const;                // 検索・置換のいまの一致の背景。黄を背景に重ねる（nem.mac の systemYellow 55%）

    // ColorRef → 実際の色。None と知らない名前は defaultFor（既定の前景色か背景色）を返す。
    Rgba resolve(const ColorRef& ref, const Rgba& defaultFor) const;
    // `named` 色（`@` 無しの名前）。知らない名前は false。
    bool named(std::wstring_view name, Rgba& out) const;
    // 0〜255 の番号。範囲外は false。
    bool indexed(int index, Rgba& out) const;
    // 16 色の表（0〜15）。selftest で 16 色全部があることを確かめる。
    const std::vector<Rgba>& palette16() const { return palette16_; }

    // テーマ・アクセント色の変化を受けて hwnd に WM_NEM_THEME_CHANGED を送る（UISettings.ColorValuesChanged）。
    // 戻り値はトークン。解除は unwatch。C++/WinRT が無効なときは何もしないで 0 を返す。
    static uint64_t watch(HWND hwnd);
    static void unwatch(uint64_t token);

    // タイトルバーを明暗に合わせる（DwmSetWindowAttribute(DWMWA_USE_IMMERSIVE_DARK_MODE)）。
    void applyToTitleBar(HWND hwnd) const;

private:
    static Theme build(bool dark, Rgba fg, Rgba bg, Rgba accent);

    bool dark_ = true;
    Rgba fg_, bg_, accent_;
    std::vector<Rgba> palette16_;
};

} // namespace nem::win
