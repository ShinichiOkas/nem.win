// NemWin: 外観の実装。OS の値は C++/WinRT の Windows.UI.ViewManagement.UISettings（Windows SDK 同梱・windowsapp.lib）。
#include "Theme.h"

#include <dwmapi.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.ViewManagement.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <map>
#include <mutex>

namespace nem::win {

namespace {

// options-modes.md §3.6 の表の順。
const std::vector<std::wstring> kNamedColorNames = {
    L"link", L"secondary", L"tertiary", L"accent", L"code-bg", L"quote-bg",
    L"blue", L"purple", L"teal", L"green", L"orange", L"red", L"pink", L"indigo", L"brown", L"gray",
};

// 明暗それぞれの system 各色（同じ色相。値は Windows 11 のアクセント群と Fluent の既定色から選んだ。decisions.md の対応表「外観」）。
struct SystemColors { uint32_t blue, purple, teal, green, orange, red, pink, indigo, brown, gray; };
constexpr SystemColors kLight{ 0x0067C0, 0x8764B8, 0x00B294, 0x107C10, 0xCA5010, 0xC42B1C, 0xE3008C, 0x4F6BED, 0x8E562E, 0x6E6E6E };
constexpr SystemColors kDark { 0x4CC2FF, 0xB4A0FF, 0x41D8C0, 0x6CCB5F, 0xF7A86B, 0xFF99A4, 0xFF8FD0, 0x8FA2FF, 0xC48A66, 0xA6A6A6 };

// xterm の 16 色。0・7・15 は明暗で変える（options-modes.md §3.6）。
std::vector<Rgba> make16(bool dark) {
    std::vector<Rgba> p;
    p.reserve(16);
    // 0 黒（暗い外観では背景に沈まないよう濃い灰、明るい外観では黒）
    p.push_back(Rgba::fromRgb(dark ? 0x2B2B2B : 0x000000));
    p.push_back(Rgba::fromRgb(dark ? 0xF14C4C : 0xCD3131)); // 1 赤
    p.push_back(Rgba::fromRgb(dark ? 0x23D18B : 0x0DBC79)); // 2 緑
    p.push_back(Rgba::fromRgb(dark ? 0xF5F543 : 0xE5E510)); // 3 黄
    p.push_back(Rgba::fromRgb(dark ? 0x3B8EEA : 0x2472C8)); // 4 青
    p.push_back(Rgba::fromRgb(dark ? 0xD670D6 : 0xBC3FBC)); // 5 紫
    p.push_back(Rgba::fromRgb(dark ? 0x29B8DB : 0x11A8CD)); // 6 青緑
    // 7 白（灰）: 暗い外観では明るい灰、明るい外観では中の灰
    p.push_back(Rgba::fromRgb(dark ? 0xE5E5E5 : 0x8E8E8E));
    p.push_back(Rgba::fromRgb(dark ? 0x666666 : 0x767676)); // 8 明るい黒
    p.push_back(Rgba::fromRgb(0xF14C4C));                   // 9
    p.push_back(Rgba::fromRgb(0x23D18B));                   // 10
    p.push_back(Rgba::fromRgb(0xF5F543));                   // 11
    p.push_back(Rgba::fromRgb(0x3B8EEA));                   // 12
    p.push_back(Rgba::fromRgb(0xD670D6));                   // 13
    p.push_back(Rgba::fromRgb(0x29B8DB));                   // 14
    // 15 明るい白: 暗い外観では白、明るい外観では前景に見えるよう濃い灰
    p.push_back(Rgba::fromRgb(dark ? 0xFFFFFF : 0x3C3C3C));
    return p;
}

float luminance(const Rgba& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

// 前景色の上に透明度 a で色を重ねた結果（ブラシは不透明で持つので、背景と合成した色を返す）。
Rgba blendOver(const Rgba& over, float a, const Rgba& under) {
    return { over.r * a + under.r * (1 - a), over.g * a + under.g * (1 - a), over.b * a + under.b * (1 - a), 1.0f };
}

Rgba fromWinRt(winrt::Windows::UI::Color c) { return { c.R / 255.0f, c.G / 255.0f, c.B / 255.0f, 1.0f }; }

// ColorValuesChanged の購読を token で持つ（UISettings を生かしておかないと事象が来ない）。
struct Watch { winrt::Windows::UI::ViewManagement::UISettings settings{ nullptr }; winrt::event_token token{}; };
std::mutex g_watchMutex;
std::map<uint64_t, Watch> g_watches;
uint64_t g_nextWatch = 1;

} // namespace

const std::vector<std::wstring>& namedColorNames() { return kNamedColorNames; }

bool ColorRef::parse(std::wstring_view s, ColorRef& out) {
    if (s.empty()) return false;
    if (s[0] == L'@') { out = named(std::wstring(s.substr(1))); return s.size() > 1; }
    if (s[0] == L'#') {
        if (s.size() != 7) return false;
        uint32_t v = 0;
        for (size_t i = 1; i < 7; ++i) {
            wchar_t ch = s[i]; int d;
            if (ch >= L'0' && ch <= L'9') d = ch - L'0';
            else if (ch >= L'a' && ch <= L'f') d = ch - L'a' + 10;
            else if (ch >= L'A' && ch <= L'F') d = ch - L'A' + 10;
            else return false;
            v = (v << 4) | static_cast<uint32_t>(d);
        }
        out = fromRgb(v);
        return true;
    }
    int v = 0;
    if (s.size() > 3) return false;
    for (wchar_t ch : s) { if (ch < L'0' || ch > L'9') return false; v = v * 10 + (ch - L'0'); }
    if (v > 255) return false;
    out = indexed(v);
    return true;
}

Theme Theme::build(bool dark, Rgba fg, Rgba bg, Rgba accent) {
    Theme t;
    t.dark_ = dark; t.fg_ = fg; t.bg_ = bg; t.accent_ = accent;
    t.palette16_ = make16(dark);
    return t;
}

Theme Theme::light() { return build(false, Rgba::fromRgb(0x1B1B1B), Rgba::fromRgb(0xFFFFFF), Rgba::fromRgb(0x0067C0)); }
Theme Theme::dark()  { return build(true,  Rgba::fromRgb(0xE6E6E6), Rgba::fromRgb(0x1F1F1F), Rgba::fromRgb(0x4CC2FF)); }

Theme Theme::fromSystem() {
    try {
        using namespace winrt::Windows::UI::ViewManagement;
        UISettings ui;
        Rgba bg = fromWinRt(ui.GetColorValue(UIColorType::Background));
        Rgba fg = fromWinRt(ui.GetColorValue(UIColorType::Foreground));
        Rgba accent = fromWinRt(ui.GetColorValue(UIColorType::Accent));
        bool dark = luminance(bg) < 0.5f;
        // 暗い外観では真っ黒・真っ白を少し和らげる（Windows 11 の既定の Mica 風の面）。
        if (dark && luminance(bg) < 0.02f) bg = Rgba::fromRgb(0x1F1F1F);
        if (dark && luminance(fg) > 0.98f) fg = Rgba::fromRgb(0xE6E6E6);
        return build(dark, fg, bg, accent);
    } catch (...) {
        return dark();
    }
}

Rgba Theme::modelineBackground() const {
    return dark_ ? blendOver(fg_, 0.18f, bg_) : blendOver(fg_, 0.12f, bg_);
}
Rgba Theme::modelineInactiveBackground() const {
    return dark_ ? blendOver(fg_, 0.08f, bg_) : blendOver(fg_, 0.06f, bg_);
}
Rgba Theme::match() const {
    return blendOver(Rgba::fromRgb(dark_ ? 0xFFD60A : 0xFFCC00), dark_ ? 0.45f : 0.55f, bg_);
}

Rgba Theme::region() const {
    return dark_ ? blendOver(accent_, 0.38f, bg_) : blendOver(accent_, 0.28f, bg_);
}

bool Theme::named(std::wstring_view name, Rgba& out) const {
    const SystemColors& sc = dark_ ? kDark : kLight;
    if (name == L"link" || name == L"accent") { out = accent_; return true; }
    if (name == L"secondary") { out = blendOver(fg_, 0.60f, bg_); return true; }
    if (name == L"tertiary")  { out = blendOver(fg_, 0.30f, bg_); return true; }
    if (name == L"code-bg")   { out = blendOver(fg_, 0.07f, bg_); return true; }
    if (name == L"quote-bg")  { out = blendOver(accent_, 0.08f, bg_); return true; }
    if (name == L"blue")   { out = Rgba::fromRgb(sc.blue);   return true; }
    if (name == L"purple") { out = Rgba::fromRgb(sc.purple); return true; }
    if (name == L"teal")   { out = Rgba::fromRgb(sc.teal);   return true; }
    if (name == L"green")  { out = Rgba::fromRgb(sc.green);  return true; }
    if (name == L"orange") { out = Rgba::fromRgb(sc.orange); return true; }
    if (name == L"red")    { out = Rgba::fromRgb(sc.red);    return true; }
    if (name == L"pink")   { out = Rgba::fromRgb(sc.pink);   return true; }
    if (name == L"indigo") { out = Rgba::fromRgb(sc.indigo); return true; }
    if (name == L"brown")  { out = Rgba::fromRgb(sc.brown);  return true; }
    if (name == L"gray")   { out = Rgba::fromRgb(sc.gray);   return true; }
    return false;
}

bool Theme::indexed(int index, Rgba& out) const {
    if (index < 0 || index > 255) return false;
    if (index < 16) { out = palette16_[static_cast<size_t>(index)]; return true; }
    if (index < 232) {
        // 6×6×6 の色立方体（xterm: 0,95,135,175,215,255）
        static const int steps[6] = { 0, 95, 135, 175, 215, 255 };
        int i = index - 16;
        int r = steps[(i / 36) % 6], g = steps[(i / 6) % 6], b = steps[i % 6];
        out = { r / 255.0f, g / 255.0f, b / 255.0f, 1.0f };
        return true;
    }
    int v = 8 + (index - 232) * 10; // 232〜255: 8,18,…,238
    out = { v / 255.0f, v / 255.0f, v / 255.0f, 1.0f };
    return true;
}

Rgba Theme::resolve(const ColorRef& ref, const Rgba& defaultFor) const {
    Rgba out;
    switch (ref.kind) {
    case ColorRef::Kind::Indexed: return indexed(ref.index, out) ? out : defaultFor;
    case ColorRef::Kind::Rgb:     return Rgba::fromRgb(ref.rgb);
    case ColorRef::Kind::Named:   return named(ref.name, out) ? out : defaultFor;
    case ColorRef::Kind::None:
    default:                      return defaultFor;
    }
}

uint64_t Theme::watch(HWND hwnd) {
    try {
        using namespace winrt::Windows::UI::ViewManagement;
        Watch w;
        w.settings = UISettings();
        w.token = w.settings.ColorValuesChanged([hwnd](UISettings const&, winrt::Windows::Foundation::IInspectable const&) {
            // 別スレッドから来るので窓へ投げるだけ（描画はウィンドウスレッド）。
            PostMessageW(hwnd, WM_NEM_THEME_CHANGED, 0, 0);
        });
        std::lock_guard<std::mutex> lock(g_watchMutex);
        uint64_t id = g_nextWatch++;
        g_watches.emplace(id, std::move(w));
        return id;
    } catch (...) {
        return 0;
    }
}

void Theme::unwatch(uint64_t token) {
    if (token == 0) return;
    Watch w;
    {
        std::lock_guard<std::mutex> lock(g_watchMutex);
        auto it = g_watches.find(token);
        if (it == g_watches.end()) return;
        w = std::move(it->second);
        g_watches.erase(it);
    }
    try { if (w.settings) w.settings.ColorValuesChanged(w.token); } catch (...) {}
}

void Theme::applyToTitleBar(HWND hwnd) const {
    BOOL useDark = dark_ ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
}

} // namespace nem::win
