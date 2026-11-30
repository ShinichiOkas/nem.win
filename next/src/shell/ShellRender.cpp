// 描画の写しを描く。寸法・色・重ねの順は mac-behavior.md §4（nem.mac の FrameView.swift）。
#include "ShellRender.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nem::shell {

namespace {

constexpr float kLeftMargin = 4.0f;
constexpr float kHuge = 1.0e6f;

// 全角（2 桁）の字か（端末の格子だけで使う）
bool isWide(char32_t c) {
  return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0x303E) || (c >= 0x3041 && c <= 0x33FF) ||
         (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xA000 && c <= 0xA4CF) ||
         (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) ||
         (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1F64F) ||
         (c >= 0x1F900 && c <= 0x1F9FF) || (c >= 0x20000 && c <= 0x3FFFD);
}

size_t graphemeStart(const view::Line& line, Pos g) {
  if (g < 0) return 0;
  const size_t i = static_cast<size_t>(g);
  if (i < line.graphemeU16.size()) return std::min<size_t>(line.graphemeU16[i], line.text.size());
  return line.text.size();
}

Pos graphemeCount(const view::Line& line) {
  return line.graphemeU16.empty() ? 0 : static_cast<Pos>(line.graphemeU16.size()) - 1;
}

// UTF-16 の位置 → その位置の書記素の番号（書記素の途中は次の頭へ）
Pos graphemeAt(const view::Line& line, size_t u16) {
  const auto it = std::lower_bound(line.graphemeU16.begin(), line.graphemeU16.end(), static_cast<std::uint32_t>(u16));
  const Pos i = static_cast<Pos>(it - line.graphemeU16.begin());
  return std::min(i, graphemeCount(line));
}

// 格子: 書記素 i の頭の桁
std::vector<int> cellColumns(const view::Line& line) {
  std::vector<int> cols;
  int col = 0;
  const Pos n = graphemeCount(line);
  for (Pos g = 0; g < n; ++g) {
    cols.push_back(col);
    const size_t u = graphemeStart(line, g);
    char32_t c = u < line.text.size() ? line.text[u] : L' ';
    if (c >= 0xD800 && c <= 0xDBFF && u + 1 < line.text.size())
      c = 0x10000 + ((c - 0xD800) << 10) + (line.text[u + 1] - 0xDC00);
    col += isWide(c) ? 2 : 1;
  }
  cols.push_back(col);
  return cols;
}

}  // namespace

bool Renderer::ensureDWrite() {
  if (dwrite_) return true;
  return SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory2),
                                       reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())));
}

bool Renderer::createDevice() {
  const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION,
                                 &d3d_, nullptr, nullptr);
  if (FAILED(hr))
    hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &d3d_,
                           nullptr, nullptr);
  if (FAILED(hr)) return false;
  if (!d2dFactory_) {
    D2D1_FACTORY_OPTIONS options{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), &options,
                                 reinterpret_cast<void**>(d2dFactory_.GetAddressOf()))))
      return false;
  }
  ComPtr<IDXGIDevice> dxgi;
  if (FAILED(d3d_.As(&dxgi))) return false;
  return SUCCEEDED(d2dFactory_->CreateDevice(dxgi.Get(), &d2dDevice_));
}

void Renderer::releaseDevice() {
  lines_.clear();
  brushes_.clear();
  d2dDevice_.Reset();
  d3d_.Reset();
}

bool Renderer::createFormats() {
  if (!ensureDWrite()) return false;
  ComPtr<IDWriteFontCollection> fonts;
  dwrite_->GetSystemFontCollection(&fonts);
  auto exists = [&](const wchar_t* name) {
    UINT32 index = 0;
    BOOL found = FALSE;
    return fonts && SUCCEEDED(fonts->FindFamilyName(name, &index, &found)) && found;
  };
  std::wstring family = family_;
  if (family.empty() || !exists(family.c_str())) family = exists(L"Cascadia Mono") ? L"Cascadia Mono" : L"Consolas";
  const float size = static_cast<float>(sizePt_ > 0 ? sizePt_ : 13);
  format_.Reset();
  formatBold_.Reset();
  if (FAILED(dwrite_->CreateTextFormat(family.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                       DWRITE_FONT_STRETCH_NORMAL, size, L"ja-jp", &format_)))
    return false;
  dwrite_->CreateTextFormat(family.c_str(), nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                            DWRITE_FONT_STRETCH_NORMAL, size, L"ja-jp", &formatBold_);

  // 日本語の代わりは BIZ UDGothic、ほかは OS の代替
  if (!fallback_) {
    ComPtr<IDWriteFontFallbackBuilder> builder;
    ComPtr<IDWriteFontFallback> system;
    if (SUCCEEDED(dwrite_->CreateFontFallbackBuilder(&builder)) && SUCCEEDED(dwrite_->GetSystemFontFallback(&system))) {
      const DWRITE_UNICODE_RANGE ranges[] = {{0x3000, 0x30FF}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF},
                                             {0xF900, 0xFAFF}, {0xFF00, 0xFFEF}};
      const WCHAR* names[] = {L"BIZ UDGothic"};
      if (exists(L"BIZ UDGothic")) builder->AddMapping(ranges, ARRAYSIZE(ranges), names, 1);
      builder->AddMappings(system.Get());
      builder->CreateFontFallback(&fallback_);
    }
  }

  // 行の高さ = ceil(ascent + descent + leading) + 2、'M' の幅（mac-behavior.md §4）
  float ascent = size, descent = size * 0.25f, gap = 0;
  UINT32 index = 0;
  BOOL found = FALSE;
  ComPtr<IDWriteFontFamily> fam;
  ComPtr<IDWriteFont> font;
  if (fonts && SUCCEEDED(fonts->FindFamilyName(family.c_str(), &index, &found)) && found &&
      SUCCEEDED(fonts->GetFontFamily(index, &fam)) &&
      SUCCEEDED(fam->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                          DWRITE_FONT_STYLE_NORMAL, &font))) {
    DWRITE_FONT_METRICS m{};
    font->GetMetrics(&m);
    const float scale = size / m.designUnitsPerEm;
    ascent = m.ascent * scale;
    descent = m.descent * scale;
    gap = m.lineGap * scale;
  }
  metrics_.lineHeight = std::ceil(ascent + descent + gap) + 2;
  const float baseline = std::ceil(ascent) + 1;
  for (IDWriteTextFormat* f : {format_.Get(), formatBold_.Get()}) {
    if (!f) continue;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, metrics_.lineHeight, baseline);
  }
  ComPtr<IDWriteTextLayout> m;
  if (SUCCEEDED(dwrite_->CreateTextLayout(L"M", 1, format_.Get(), kHuge, metrics_.lineHeight, &m))) {
    DWRITE_TEXT_METRICS tm{};
    m->GetMetrics(&tm);
    metrics_.charWidth = std::max(1.0f, tm.widthIncludingTrailingWhitespace);
  }
  auto wide = makeLayout(L"あ", false);
  if (wide) {
    DWRITE_TEXT_METRICS tm{};
    wide->GetMetrics(&tm);
    metrics_.wideColumns = std::clamp(tm.widthIncludingTrailingWhitespace / metrics_.charWidth, 1.0f, 2.5f);
  }
  format_->SetIncrementalTabStop(metrics_.charWidth * 8);
  if (formatBold_) formatBold_->SetIncrementalTabStop(metrics_.charWidth * 8);
  return true;
}

bool Renderer::setStyle(const std::wstring& family, int sizePt, const std::vector<view::FaceStyle>& faces, bool dark) {
  const bool fontChanged = !format_ || family != family_ || sizePt != sizePt_;
  bool facesChanged = faces.size() != faces_.size() || dark != dark_;
  for (size_t i = 0; !facesChanged && i < faces.size(); ++i) {
    const auto &a = faces[i], &b = faces_[i];
    auto same = [](const view::Color& x, const view::Color& y) {
      return x.kind == y.kind && x.index == y.index && x.rgb == y.rgb && x.name == y.name;
    };
    facesChanged = !(same(a.fg, b.fg) && same(a.bg, b.bg) && a.bold == b.bold && a.italic == b.italic &&
                     a.underline == b.underline && a.inverse == b.inverse && a.dim == b.dim && a.strike == b.strike);
  }
  family_ = family;
  sizePt_ = sizePt;
  faces_ = faces;
  dark_ = dark;
  if (fontChanged) createFormats();
  if (fontChanged || facesChanged) lines_.clear();
  if (fontChanged) forgetTables();
  return fontChanged;
}

Renderer::Rgba Renderer::themeColor(const std::wstring& name) const {
  auto rgb = [](std::uint32_t v, float a = 1.0f) {
    return Rgba{((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f, a};
  };
  const bool d = dark_;
  if (name == L"fg") return rgb(d ? 0xE6E6E6 : 0x000000);
  if (name == L"bg") return rgb(d ? 0x1E1E1E : 0xFFFFFF);
  if (name == L"accent" || name == L"cursor") {
    DWORD color = 0;
    BOOL opaque = FALSE;
    using Fn = HRESULT(WINAPI*)(DWORD*, BOOL*);
    static const Fn get = [] {
      HMODULE m = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
      return m ? reinterpret_cast<Fn>(GetProcAddress(m, "DwmGetColorizationColor")) : nullptr;
    }();
    if (get && SUCCEEDED(get(&color, &opaque))) return rgb(color & 0xFFFFFF);
    return rgb(d ? 0x4CC2FF : 0x0067C0);
  }
  if (name == L"region") return rgb(d ? 0x3F638B : 0xB3D7FF);
  if (name == L"match") return rgb(d ? 0xFFD600 : 0xFFCC00, 0.55f);  // 代用値（HIG の Yellow）に nem.mac の 55%
  if (name == L"modeline") return rgb(d ? 0xFFFFFF : 0x000000, 0.20f);
  if (name == L"modeline-inactive") return rgb(d ? 0xFFFFFF : 0x000000, 0.07f);
  if (name == L"separator") return rgb(d ? 0xFFFFFF : 0x000000, 0.15f);
  if (name == L"link") return rgb(d ? 0x4CC2FF : 0x0067C0);
  if (name == L"secondary") return rgb(d ? 0xFFFFFF : 0x000000, 0.55f);
  if (name == L"tertiary") return rgb(d ? 0xFFFFFF : 0x000000, 0.30f);
  if (name == L"code-bg") return rgb(d ? 0xFFFFFF : 0x000000, 0.07f);
  if (name == L"quote-bg") {
    Rgba c = themeColor(L"accent");
    c.a = 0.08f;
    return c;
  }
  // 代用値: Mac の systemBlue などは macOS が値を決める（nem.mac のコードに値は無い）。下は Apple の HIG「Color」の表の値
  // （gray は出典未確認）。実機の値は docs/mac-appearance-dump.swift で取って合わせる（docs/appearance-parity.md の B）
  if (name == L"blue") return rgb(d ? 0x0091FF : 0x0088FF);
  if (name == L"purple") return rgb(d ? 0xDB34F2 : 0xCB30E0);
  if (name == L"teal") return rgb(d ? 0x00D2E0 : 0x00C3D0);
  if (name == L"green") return rgb(d ? 0x30D158 : 0x34C759);
  if (name == L"orange") return rgb(d ? 0xFF9230 : 0xFF8D28);
  if (name == L"red") return rgb(d ? 0xFF4245 : 0xFF383C);
  if (name == L"pink") return rgb(d ? 0xFF375F : 0xFF2D55);
  if (name == L"indigo") return rgb(d ? 0x6D7CFF : 0x6155F5);
  if (name == L"brown") return rgb(d ? 0xB78A66 : 0xAC7F5E);
  if (name == L"gray") return rgb(0x8E8E93);
  return rgb(d ? 0xE6E6E6 : 0x000000);
}

Renderer::Rgba Renderer::resolve(const view::Color& c, bool bold, Rgba fallback) const {
  if (c.kind == view::Color::Kind::Default) return fallback;
  if (c.kind == view::Color::Kind::Named) return themeColor(c.name);
  const auto v = view::resolveColor(c, dark_, bold);
  if (!v) return fallback;
  return {((*v >> 16) & 255) / 255.0f, ((*v >> 8) & 255) / 255.0f, (*v & 255) / 255.0f, 1.0f};
}

ID2D1SolidColorBrush* Renderer::brush(Rgba c) {
  auto byte = [](float f) { return static_cast<std::uint32_t>(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f); };
  const std::uint32_t key = (byte(c.a) << 24) | (byte(c.r) << 16) | (byte(c.g) << 8) | byte(c.b);
  auto& slot = brushes_[key];
  if (!slot && dc_) dc_->CreateSolidColorBrush(D2D1::ColorF(c.r, c.g, c.b, c.a), &slot);
  return slot.Get();
}

void Renderer::fill(const D2D1_RECT_F& r, Rgba c) {
  if (r.right > r.left && r.bottom > r.top) dc_->FillRectangle(r, brush(c));
}

ComPtr<IDWriteTextLayout> Renderer::makeLayout(const std::wstring& text, bool bold) {
  ComPtr<IDWriteTextLayout> layout;
  IDWriteTextFormat* f = bold && formatBold_ ? formatBold_.Get() : format_.Get();
  if (!f) return layout;
  dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), f, kHuge, metrics_.lineHeight, &layout);
  if (layout && fallback_) {
    ComPtr<IDWriteTextLayout2> l2;
    if (SUCCEEDED(layout.As(&l2))) l2->SetFontFallback(fallback_.Get());
  }
  return layout;
}

// 顔の字の色・太字・斜体・下線を当てる。insertAt の位置に insertLen の字（未確定）が入っていればその分ずらす
void Renderer::applyFaces(IDWriteTextLayout* layout, const view::Line& line, size_t insertAt, size_t insertLen) {
  for (const auto& span : line.faces) {
    if (span.face >= faces_.size()) continue;
    const view::FaceStyle& f = faces_[span.face];
    size_t a = graphemeStart(line, span.start), b = graphemeStart(line, span.end);
    if (insertLen) {
      if (a >= insertAt) a += insertLen;
      if (b > insertAt) b += insertLen;
    }
    if (b <= a) continue;
    const DWRITE_TEXT_RANGE range{static_cast<UINT32>(a), static_cast<UINT32>(b - a)};
    Rgba fg = resolve(f.fg, f.bold, foreground());
    if (f.inverse) fg = resolve(f.bg, false, background());
    if (f.dim) fg.a *= 0.6f;
    if (f.fg.kind != view::Color::Kind::Default || f.inverse || f.dim) layout->SetDrawingEffect(brush(fg), range);
    if (f.bold) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range);
    if (f.italic) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, range);
    if (f.underline) layout->SetUnderline(TRUE, range);
    if (f.strike) layout->SetStrikethrough(TRUE, range);
  }
}

void Renderer::setTabWidth(IDWriteTextLayout* layout, int tabWidth) const {
  if (layout && tabWidth != 8) layout->SetIncrementalTabStop(metrics_.charWidth * static_cast<float>(std::max(1, tabWidth)));
}

ComPtr<IDWriteTextLayout> Renderer::cachedLayout(const view::LinePtr& line, int tabWidth) {
  CachedLine& c = lines_[line.get()];
  if (!c.layout || c.tabWidth != tabWidth) {
    c.keep = line;
    c.tabWidth = tabWidth;
    c.layout = makeLayout(line->text, false);
    if (c.layout) {
      applyFaces(c.layout.Get(), *line, 0, 0);
      setTabWidth(c.layout.Get(), tabWidth);
    }
  }
  c.used = drawCount_;
  return c.layout;
}

D2D1_RECT_F Renderer::drawTextLine(IDWriteTextLayout* layout, const std::wstring& text, float x, float y,
                                   const DrawnCursor& cursor) {
  if (!layout) return {x, y, x + metrics_.charWidth, y + metrics_.lineHeight};
  D2D1_RECT_F rect{x, y, x + metrics_.charWidth, y + metrics_.lineHeight};
  if (cursor.style != view::Cursor::Style::Hidden) {
    float cx = 0, cy = 0;
    DWRITE_HIT_TEST_METRICS hm{};
    layout->HitTestTextPosition(static_cast<UINT32>(std::min(cursor.u16, text.size())), FALSE, &cx, &cy, &hm);
    float w = metrics_.charWidth;
    if (cursor.u16 < text.size() && text[cursor.u16] != L'\t') w = std::max(2.0f, hm.width);
    rect = {x + cx, y, x + cx + w, y + metrics_.lineHeight};
  }
  if (cursor.style == view::Cursor::Style::Box) fill(rect, themeColor(L"cursor"));
  const D2D1_DRAW_TEXT_OPTIONS options = D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT;
  dc_->DrawTextLayout({x, y}, layout, brush(foreground()), options);
  if (cursor.style == view::Cursor::Style::Box && cursor.u16 < text.size()) {
    // 箱の下の字は白（nem.mac は字の色だけを白にし、太字・斜体は変えない）: 箱を塗り直し、その字の色だけを白にして描く
    float cx = 0, cy = 0;
    DWRITE_HIT_TEST_METRICS hm{};
    layout->HitTestTextPosition(static_cast<UINT32>(cursor.u16), FALSE, &cx, &cy, &hm);
    const DWRITE_TEXT_RANGE at{static_cast<UINT32>(cursor.u16), std::max<UINT32>(1, hm.length)};
    ComPtr<IUnknown> before;
    layout->GetDrawingEffect(at.startPosition, &before);
    layout->SetDrawingEffect(brush({1, 1, 1, 1}), at);
    dc_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_ALIASED);
    fill(rect, themeColor(L"cursor"));
    dc_->DrawTextLayout({x, y}, layout, brush(foreground()), options);
    dc_->PopAxisAlignedClip();
    layout->SetDrawingEffect(before.Get(), at);
  }
  if (cursor.style == view::Cursor::Style::Hollow)
    dc_->DrawRectangle(D2D1::RectF(rect.left + 0.5f, rect.top + 0.5f, rect.right - 0.5f, rect.bottom - 0.5f),
                       brush(themeColor(L"cursor")), 1.0f);
  return rect;
}

// 長い行の横送り（利用者の報告 R02。旧 nem.win と同じ見せ方で、nem.mac には無い）: カーソルのある行だけ、カーソルが右に
// はみ出すなら、窓の中ほどに来るまで左へ送り、左端に "$" を出す。戻り値は送る量（DIP。0 は送らない）。
// 描画とクリックの位置は同じ値を使う。
float Renderer::lineShift(IDWriteTextLayout* layout, const std::wstring& text, size_t cursorU16, float width) const {
  if (!layout) return 0;
  const float cw = metrics_.charWidth;
  float cx = 0, cy = 0;
  DWRITE_HIT_TEST_METRICS hm{};
  layout->HitTestTextPosition(static_cast<UINT32>(std::min(cursorU16, text.size())), FALSE, &cx, &cy, &hm);
  float w = cw;
  if (cursorU16 < text.size() && text[cursorU16] != L'\t') w = std::max(2.0f, hm.width);
  if (cx + w <= width) return 0;
  // 字の途中で切れないように、"$" のすぐ右が字の頭になる量にする
  BOOL trailing = FALSE, inside = FALSE;
  DWRITE_HIT_TEST_METRICS at{};
  layout->HitTestPoint(std::max(0.0f, cx - width / 2), metrics_.lineHeight / 2, &trailing, &inside, &at);
  const float shift = std::max(0.0f, at.left - cw);
  return std::max(shift, cx + w - width);  // 狭い窓でもカーソルは必ず見える
}

float Renderer::windowShift(const view::WindowView& w, long long line, IDWriteTextLayout* layout, const std::wstring& text,
                            size_t cursorU16, float width) {
  if (!layout) return 0;
  KeptShift& kept = keptShifts_[w.id.v];
  if (kept.buffer == w.buffer.v && kept.line == line && kept.shift > 0) {
    float cx = 0, cy = 0;
    DWRITE_HIT_TEST_METRICS hm{};
    layout->HitTestTextPosition(static_cast<UINT32>(std::min(cursorU16, text.size())), FALSE, &cx, &cy, &hm);
    float cw = metrics_.charWidth;
    if (cursorU16 < text.size() && text[cursorU16] != L'	') cw = std::max(2.0f, hm.width);
    DWRITE_TEXT_METRICS all{};
    layout->GetMetrics(&all);
    // 行の全部が入る幅になった・カーソルが "$" の下か右の外へ出た時は、決め直す
    if (all.widthIncludingTrailingWhitespace + metrics_.charWidth > width && cx >= kept.shift + metrics_.charWidth &&
        cx + cw <= kept.shift + width)
      return kept.shift;
  }
  const float shift = lineShift(layout, text, cursorU16, width);
  kept = {w.buffer.v, line, shift};
  return shift;
}

Renderer::LineView Renderer::lineView(const view::WindowView& w, long long line, IDWriteTextLayout* layout,
                                      const std::wstring& text, bool hasCursor, size_t cursorU16, float width) {
  LineView v;
  DWRITE_TEXT_METRICS all{};
  layout->GetMetrics(&all);
  const float total = all.widthIncludingTrailingWhitespace;
  const bool truncated = w.wrapColumns == 0;
  // 右に続きがある行は、右端の 1 個分を "$" に使う
  const float usable = truncated && total > width ? width - metrics_.charWidth : width;
  if (truncated && w.hscroll > 0)
    v.shift = metrics_.charWidth * static_cast<float>(w.hscroll);
  else if (hasCursor)
    v.shift = windowShift(w, line, layout, text, cursorU16, usable);
  v.moreRight = truncated && total - v.shift > width + 0.5f;
  return v;
}

void Renderer::drawShiftMark(float x, float y) {
  auto mark = makeLayout(L"$", false);
  if (mark) dc_->DrawTextLayout({x, y}, mark.Get(), brush(themeColor(L"secondary")));
}

// 行番号の欄（W-32）: 'M' の幅の digits + 1 個分。番号は右寄せで、後ろに 1 個分あける
float Renderer::gutterWidth(const view::WindowView& w) const {
  return w.lineNumberDigits > 0 ? metrics_.charWidth * static_cast<float>(w.lineNumberDigits + 1) : 0.0f;
}

void Renderer::drawLineNumber(long long number, int digits, float x, float y, bool current) {
  std::wstring text = std::to_wstring(number);
  if (text.size() < static_cast<size_t>(digits)) text.insert(0, static_cast<size_t>(digits) - text.size(), L' ');
  auto layout = makeLayout(text, false);
  if (layout) dc_->DrawTextLayout({x, y}, layout.Get(), brush(current ? foreground() : themeColor(L"tertiary")));
}

// 窓の配置: 行の高さと 'M' の幅の単位（Rect）を、本文の領域の画素に比で割り当てる
std::vector<D2D1_RECT_F> Renderer::windowRects(const view::FrameView& frame, float width, float height) const {
  const float area = std::max(0.0f, height - metrics_.minibufferHeight());
  int rows = 1, cols = 1;
  for (const auto& w : frame.windows) {
    rows = std::max(rows, w.rect.row + w.rect.rows);
    cols = std::max(cols, w.rect.col + w.rect.cols);
  }
  std::vector<D2D1_RECT_F> out;
  for (const auto& w : frame.windows) {
    out.push_back({std::floor(width * w.rect.col / cols), std::floor(area * w.rect.row / rows),
                   std::floor(width * (w.rect.col + w.rect.cols) / cols),
                   std::floor(area * (w.rect.row + w.rect.rows) / rows)});
  }
  return out;
}

void Renderer::drawWindow(const view::WindowView& w, const D2D1_RECT_F& r, float frameWidth, const Composition* comp,
                          D2D1_RECT_F* caret) {
  const float lh = metrics_.lineHeight;
  const float textBottom = std::max(r.top, r.bottom - metrics_.modeHeight());
  const bool sideBorder = r.right < frameWidth - 1;
  dc_->PushAxisAlignedClip(D2D1::RectF(r.left, r.top, r.right - (sideBorder ? 1 : 0), textBottom), D2D1_ANTIALIAS_MODE_ALIASED);
  if (w.layout == view::Layout::Cells) {
    drawCells(w, r, comp, caret);
  } else {
    const float x = r.left + kLeftMargin + gutterWidth(w);
    for (size_t i = 0; i < w.lines.size(); ++i) {
      const float y = r.top + lh * static_cast<float>(i);
      if (y >= textBottom) break;
      if (!w.lines[i]) continue;
      const view::Line& line = *w.lines[i];
      const bool hasCursor = static_cast<int>(i) == w.cursor.lineIndex;
      if (w.lineNumberDigits > 0 && line.offset == 0) drawLineNumber(  // 折り返しの続きには番号を出さない
          line.number + 1, w.lineNumberDigits, r.left + kLeftMargin, y, hasCursor);
      if (line.table && !hasCursor) {
        drawTableLine(line, x, y, r.right - (sideBorder ? 1 : 0), metrics_.charWidth * static_cast<float>(w.hscroll));
        continue;
      }
      const size_t cursorU16 = hasCursor ? graphemeStart(line, w.cursor.grapheme) : 0;
      ComPtr<IDWriteTextLayout> layout;
      std::wstring text = line.text;
      DrawnCursor dcur;
      if (hasCursor) {
        dcur.style = w.cursor.style;
        dcur.u16 = cursorU16;
      }
      const bool composing = hasCursor && comp && !comp->text.empty();
      if (composing) {
        text.insert(cursorU16, comp->text);
        layout = makeLayout(text, false);
        if (layout) {
          applyFaces(layout.Get(), line, cursorU16, comp->text.size());
          layout->SetUnderline(TRUE, {static_cast<UINT32>(cursorU16), static_cast<UINT32>(comp->text.size())});
          setTabWidth(layout.Get(), w.tabWidth);
        }
        dcur.u16 = cursorU16 + static_cast<size_t>(std::clamp<int>(comp->caret, 0, static_cast<int>(comp->text.size())));
        dcur.style = view::Cursor::Style::Hidden;
      } else {
        layout = cachedLayout(w.lines[i], w.tabWidth);
      }
      if (!layout) continue;

      const float right = r.right - (sideBorder ? 1 : 0);
      const LineView lv = lineView(w, line.number, layout.Get(), text, hasCursor, dcur.u16, right - x);
      const float shift = lv.shift;
      const float lineX = x - shift;
      const bool clipped = shift > 0 || lv.moreRight;
      if (clipped)
        dc_->PushAxisAlignedClip(D2D1::RectF(shift > 0 ? x + metrics_.charWidth : r.left, y,
                                             lv.moreRight ? right - metrics_.charWidth : right, y + lh),
                                 D2D1_ANTIALIAS_MODE_ALIASED);

      auto fillRange = [&](size_t a, size_t b, Rgba color) {
        if (composing) {
          if (a >= cursorU16) a += comp->text.size();
          if (b > cursorU16) b += comp->text.size();
        }
        float x0 = 0, x1 = 0, hy = 0;
        DWRITE_HIT_TEST_METRICS hm{};
        layout->HitTestTextPosition(static_cast<UINT32>(std::min(a, text.size())), FALSE, &x0, &hy, &hm);
        layout->HitTestTextPosition(static_cast<UINT32>(std::min(b, text.size())), FALSE, &x1, &hy, &hm);
        fill({lineX + x0, y, lineX + x1, y + lh}, color);
      };
      // 背景の重ね順: 色付けの bg → 領域 → isearch（後が上）
      for (const auto& span : line.faces) {
        if (span.face >= faces_.size()) continue;
        const view::FaceStyle& f = faces_[span.face];
        if (f.bg.kind == view::Color::Kind::Default && !f.inverse) continue;
        const Rgba bg = f.inverse ? resolve(f.fg, f.bold, foreground()) : resolve(f.bg, false, background());
        fillRange(graphemeStart(line, span.start), graphemeStart(line, span.end), bg);
      }
      for (const auto kind : {view::Overlay::Kind::Region, view::Overlay::Kind::IsearchMatch}) {
        for (const auto& o : line.overlays) {
          if (o.kind != kind) continue;
          // 行末を越える領域でも塗るのは行末まで（nem.mac の FrameView.drawWindow は改行の分を塗らない）
          fillRange(graphemeStart(line, o.start), graphemeStart(line, o.end),
                    themeColor(kind == view::Overlay::Kind::Region ? L"region" : L"match"));
        }
      }
      const D2D1_RECT_F cr = drawTextLine(layout.Get(), text, lineX, y, dcur);
      if (hasCursor && caret && w.selected) {
        D2D1_RECT_F at = cr;
        if (composing) {
          float cx = 0, cy = 0;
          DWRITE_HIT_TEST_METRICS hm{};
          layout->HitTestTextPosition(static_cast<UINT32>(cursorU16), FALSE, &cx, &cy, &hm);
          at = {lineX + cx, y, lineX + cx + 2, y + lh};
          float ix = 0;
          layout->HitTestTextPosition(static_cast<UINT32>(std::min(dcur.u16, text.size())), FALSE, &ix, &cy, &hm);
          fill({lineX + ix, y, lineX + ix + 2, y + lh}, themeColor(L"cursor"));
        }
        *caret = at;
      }
      if (clipped) {
        dc_->PopAxisAlignedClip();
        if (shift > 0 && !text.empty()) drawShiftMark(x, y);
        if (lv.moreRight) drawShiftMark(right - metrics_.charWidth, y);
      }
      if (line.wrapped) {  // 折り返しの印
        auto mark = makeLayout(L"\\", false);
        if (mark)
          dc_->DrawTextLayout({std::min(x + metrics_.charWidth * static_cast<float>(w.wrapColumns), right - metrics_.charWidth), y},
                              mark.Get(), brush(themeColor(L"secondary")));
      }
    }
  }
  dc_->PopAxisAlignedClip();

  if (sideBorder) fill({r.right - 1, r.top, r.right, r.bottom}, themeColor(L"separator"));
  // モードライン
  const D2D1_RECT_F mr{r.left, textBottom, r.right - (sideBorder ? 1 : 0), r.bottom};
  fill(mr, themeColor(w.modeLineSelected ? L"modeline" : L"modeline-inactive"));
  auto layout = makeLayout(w.modeLine, w.modeLineSelected);
  if (layout) {
    dc_->PushAxisAlignedClip(mr, D2D1_ANTIALIAS_MODE_ALIASED);
    dc_->DrawTextLayout({mr.left + 2, mr.top + 2}, layout.Get(),
                        brush(w.modeLineSelected ? foreground() : themeColor(L"secondary")),
                        D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    dc_->PopAxisAlignedClip();
  }
}

// 罫線（U+2500〜）を線で引く（nem.mac の FrameView.drawBox）。行の高さは字形より大きいので、字形のままだと縦の線が切れる。
// 描けたら true
bool Renderer::drawBox(wchar_t ch, float x, float y, float w, Rgba color) {
  // 上・右・下・左の太さ（0: 無し 1: 細 2: 太 3: 二重）と、角を丸めるか
  struct Arms {
    int up, right, down, left;
    bool round = false;
  };
  Arms t{};
  switch (ch) {
    case 0x2500: case 0x2504: case 0x2508: case 0x254C: t = {0, 1, 0, 1}; break;
    case 0x2501: case 0x2505: case 0x2509: case 0x254D: t = {0, 2, 0, 2}; break;
    case 0x2502: case 0x2506: case 0x250A: case 0x254E: t = {1, 0, 1, 0}; break;
    case 0x2503: case 0x2507: case 0x250B: case 0x254F: t = {2, 0, 2, 0}; break;
    case 0x250C: t = {0, 1, 1, 0}; break;
    case 0x2510: t = {0, 0, 1, 1}; break;
    case 0x2514: t = {1, 1, 0, 0}; break;
    case 0x2518: t = {1, 0, 0, 1}; break;
    case 0x250F: t = {0, 2, 2, 0}; break;
    case 0x2513: t = {0, 0, 2, 2}; break;
    case 0x2517: t = {2, 2, 0, 0}; break;
    case 0x251B: t = {2, 0, 0, 2}; break;
    case 0x251C: t = {1, 1, 1, 0}; break;
    case 0x2524: t = {1, 0, 1, 1}; break;
    case 0x252C: t = {0, 1, 1, 1}; break;
    case 0x2534: t = {1, 1, 0, 1}; break;
    case 0x253C: t = {1, 1, 1, 1}; break;
    case 0x2550: t = {0, 3, 0, 3}; break;
    case 0x2551: t = {3, 0, 3, 0}; break;
    case 0x2554: t = {0, 3, 3, 0}; break;
    case 0x2557: t = {0, 0, 3, 3}; break;
    case 0x255A: t = {3, 3, 0, 0}; break;
    case 0x255D: t = {3, 0, 0, 3}; break;
    case 0x256D: t = {0, 1, 1, 0, true}; break;
    case 0x256E: t = {0, 0, 1, 1, true}; break;
    case 0x256F: t = {1, 0, 0, 1, true}; break;
    case 0x2570: t = {1, 1, 0, 0, true}; break;
    case 0x2574: t = {0, 0, 0, 1}; break;
    case 0x2575: t = {1, 0, 0, 0}; break;
    case 0x2576: t = {0, 1, 0, 0}; break;
    case 0x2577: t = {0, 0, 1, 0}; break;
    default: return false;
  }
  const float h = metrics_.lineHeight;
  const float mx = std::floor(x + w / 2) + 0.5f, my = std::floor(y + h / 2) + 0.5f;
  const float light = std::max(1.0f, std::round(metrics_.charWidth / 8));
  ID2D1SolidColorBrush* b = brush(color);
  // まっすぐな線は縁をぼかさない（画面の倍率が半端だと、マスのつなぎ目が薄くなって点線に見える）
  const D2D1_ANTIALIAS_MODE smooth = dc_->GetAntialiasMode();
  struct Restore {
    ID2D1DeviceContext* dc;
    D2D1_ANTIALIAS_MODE mode;
    ~Restore() { dc->SetAntialiasMode(mode); }
  } restore{dc_, smooth};
  dc_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
  auto line = [&](float x0, float y0, float x1, float y1, float width) {
    dc_->DrawLine({x0, y0}, {x1, y1}, b, width);
  };
  // 二重線の角: 外側と内側をそれぞれ 1 本の折れ線にする
  const int arms[] = {t.up, t.right, t.down, t.left};
  int count = 0, doubles = 0;
  for (int a : arms) {
    count += a > 0;
    doubles += a == 3;
  }
  if (count == 2 && doubles == 2 && (t.up == 3) != (t.down == 3) && (t.left == 3) != (t.right == 3)) {
    const float hd = t.right == 3 ? 1.0f : -1.0f, vd = t.down == 3 ? 1.0f : -1.0f, o = light * 1.5f;
    const float ex = t.right == 3 ? x + w : x, ey = t.down == 3 ? y + h : y;
    for (const float side : {-1.0f, 1.0f}) {
      const float cx = mx + side * hd * o, cy = my + side * vd * o;
      line(ex, cy, cx, cy, light);
      line(cx, cy, cx, ey, light);
    }
    return true;
  }
  if (t.round) {
    const float r = std::min(w, h) / 2;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(d2dFactory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return false;
    sink->BeginFigure({mx, t.up > 0 ? y : y + h}, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLine({mx, my + (t.up > 0 ? -r : r)});
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment({mx, my}, {mx + (t.right > 0 ? r : -r), my}));
    sink->AddLine({t.right > 0 ? x + w : x, my});
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return false;
    dc_->SetAntialiasMode(smooth);
    dc_->DrawGeometry(path.Get(), b, light);
    return true;
  }
  // 腕 1 本: (x0,y0)-(x1,y1)。二重線は直交する向きに 2 本
  auto arm = [&](int weight, float x0, float y0, float x1, float y1) {
    if (weight <= 0) return;
    if (weight == 3) {
      const bool horizontal = y0 == y1;
      for (const float d : {-light * 1.5f, light * 1.5f})
        line(x0 + (horizontal ? 0 : d), y0 + (horizontal ? d : 0), x1 + (horizontal ? 0 : d), y1 + (horizontal ? d : 0), light);
      return;
    }
    line(x0, y0, x1, y1, weight == 2 ? light * 2 : light);
  };
  arm(t.up, mx, y, mx, my);
  arm(t.down, mx, my, mx, y + h);
  arm(t.left, x, my, mx, my);
  arm(t.right, mx, my, x + w, my);
  // 縦横の線を中央で隙間なくつなぐ
  if ((t.up > 0 || t.down > 0) && (t.left > 0 || t.right > 0)) {
    const float wd = std::max({t.up, t.down, t.left, t.right}) >= 2 ? light * 2 : light;
    fill({mx - wd / 2, my - wd / 2, mx + wd / 2, my + wd / 2}, color);
  }
  return true;
}

// 端末: 1 字を 1 桁（全角は 2 桁）の格子に置く
void Renderer::drawCells(const view::WindowView& w, const D2D1_RECT_F& r, const Composition* comp, D2D1_RECT_F* caret) {
  const float lh = metrics_.lineHeight, cw = metrics_.charWidth, x = r.left + kLeftMargin;
  for (size_t i = 0; i < w.lines.size(); ++i) {
    const float y = r.top + lh * static_cast<float>(i);
    if (y >= r.bottom) break;
    if (!w.lines[i]) continue;
    const view::Line& line = *w.lines[i];
    const std::vector<int> cols = cellColumns(line);
    const Pos n = graphemeCount(line);
    auto colX = [&](Pos g) {
      if (g <= n) return x + cw * static_cast<float>(cols[static_cast<size_t>(std::max<Pos>(g, 0))]);
      return x + cw * static_cast<float>(cols.back() + (g - n));
    };
    auto faceAt = [&](Pos g) -> const view::FaceStyle* {
      for (const auto& s : line.faces)
        if (g >= s.start && g < s.end && s.face < faces_.size()) return &faces_[s.face];
      return nullptr;
    };
    for (const auto& span : line.faces) {
      if (span.face >= faces_.size()) continue;
      const view::FaceStyle& f = faces_[span.face];
      if (f.bg.kind == view::Color::Kind::Default && !f.inverse) continue;
      const Rgba bg = f.inverse ? resolve(f.fg, f.bold, foreground()) : resolve(f.bg, false, background());
      fill({colX(span.start), y, colX(std::min(span.end, n)), y + lh}, bg);
    }
    for (const auto& o : line.overlays)
      fill({colX(o.start), y, colX(std::min(o.end, n)), y + lh},
           themeColor(o.kind == view::Overlay::Kind::Region ? L"region" : L"match"));
    const bool hasCursor = static_cast<int>(i) == w.cursor.lineIndex && w.cursor.style != view::Cursor::Style::Hidden;
    D2D1_RECT_F cr{};
    if (hasCursor) {
      const Pos g = w.cursor.grapheme;
      cr = {colX(g), y, colX(g + 1), y + lh};
      if (w.cursor.style == view::Cursor::Style::Box) fill(cr, themeColor(L"cursor"));
    }
    // 同じ顔の ASCII の続きは 1 つの並びで描く（等幅の字送り = 'M' の幅。1 字ずつ整形すると画面 1 枚で数千回になる）
    auto ascii = [&](Pos g) {
      const size_t a = graphemeStart(line, g), b = graphemeStart(line, g + 1);
      return b == a + 1 && line.text[a] >= 0x20 && line.text[a] <= 0x7E;
    };
    auto cursorCell = [&](Pos g) { return hasCursor && g == w.cursor.grapheme; };
    for (Pos g = 0; g < n; ++g) {
      const size_t a = graphemeStart(line, g);
      size_t b = graphemeStart(line, g + 1);
      if (b <= a || (b - a == 1 && line.text[a] == L' ')) continue;
      const view::FaceStyle* f = faceAt(g);
      const Pos first = g;
      if (ascii(g) && !cursorCell(g)) {
        while (g + 1 < n && ascii(g + 1) && !cursorCell(g + 1) && faceAt(g + 1) == f) ++g;
        b = graphemeStart(line, g + 1);
      }
      if (line.text[a] >= 0x2500 && line.text[a] <= 0x257F) {
        Rgba color = foreground();
        if (f) {
          color = f->inverse ? resolve(f->bg, false, background()) : resolve(f->fg, f->bold, foreground());
          if (f->dim) color.a *= 0.6f;
        }
        if (cursorCell(first) && w.cursor.style == view::Cursor::Style::Box) color = {1, 1, 1, 1};
        if (drawBox(line.text[a], colX(first), y, colX(first + 1) - colX(first), color)) continue;
      }
      auto layout = makeLayout(line.text.substr(a, b - a), false);
      if (!layout) continue;
      Rgba fg = foreground();
      const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(b - a)};
      if (f) {
        fg = f->inverse ? resolve(f->bg, false, background()) : resolve(f->fg, f->bold, foreground());
        if (f->dim) fg.a *= 0.6f;
        if (f->bold) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, all);
        if (f->italic) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, all);
        if (f->underline) layout->SetUnderline(TRUE, all);
        if (f->strike) layout->SetStrikethrough(TRUE, all);
      }
      if (cursorCell(first) && w.cursor.style == view::Cursor::Style::Box) fg = {1, 1, 1, 1};
      // 字形の幅がマスと違う字（全角・代わりのフォント）はマスの中央に置く（nem.mac の drawGrid）
      float dx = 0;
      if (!ascii(first)) {
        DWRITE_TEXT_METRICS tm{};
        if (SUCCEEDED(layout->GetMetrics(&tm)))
          dx = std::max(0.0f, (colX(first + 1) - colX(first) - tm.widthIncludingTrailingWhitespace) / 2);
      }
      dc_->DrawTextLayout({colX(first) + dx, y}, layout.Get(), brush(fg), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    }
    if (hasCursor && w.cursor.style == view::Cursor::Style::Hollow)
      dc_->DrawRectangle(D2D1::RectF(cr.left + 0.5f, cr.top + 0.5f, cr.right - 0.5f, cr.bottom - 0.5f),
                         brush(themeColor(L"cursor")), 1.0f);
    if (static_cast<int>(i) == w.cursor.lineIndex && caret && w.selected) {
      const float cx = colX(w.cursor.grapheme);
      *caret = {cx, y, cx + cw, y + lh};
      if (comp && !comp->text.empty()) {
        auto layout = makeLayout(comp->text, false);
        if (layout) {
          layout->SetUnderline(TRUE, {0, static_cast<UINT32>(comp->text.size())});
          DWRITE_TEXT_METRICS tm{};
          layout->GetMetrics(&tm);
          fill({cx, y, cx + tm.widthIncludingTrailingWhitespace, y + lh}, background());
          dc_->DrawTextLayout({cx, y}, layout.Get(), brush(foreground()), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        }
      }
    }
  }
}

void Renderer::drawMinibuffer(const view::FrameView& f, const D2D1_RECT_F& r, bool selected, const Composition* comp,
                              D2D1_RECT_F* caret) {
  fill({r.left, r.top, r.right, r.top + 1}, themeColor(L"separator"));
  const float x = r.left + kLeftMargin, y = r.top + 3;
  const view::MinibufferView& m = f.minibuffer;
  if (!m.active) {
    if (f.echo.empty()) return;
    auto layout = makeLayout(f.echo, false);
    drawTextLine(layout.Get(), f.echo, x, y, {});
    return;
  }
  size_t cursorU16 = m.input.size();
  if (m.cursor >= 0 && static_cast<size_t>(m.cursor) < m.inputGraphemeU16.size())
    cursorU16 = std::min<size_t>(m.inputGraphemeU16[static_cast<size_t>(m.cursor)], m.input.size());
  cursorU16 += m.prompt.size();
  std::wstring text = m.prompt + m.input + m.notice;
  const bool composing = selected && comp && !comp->text.empty();
  if (composing) text.insert(cursorU16, comp->text);
  auto layout = makeLayout(text, false);
  if (!layout) return;
  layout->SetDrawingEffect(brush(themeColor(L"blue")), {0, static_cast<UINT32>(m.prompt.size())});
  DrawnCursor cur;
  cur.style = selected ? view::Cursor::Style::Box : view::Cursor::Style::Hollow;
  cur.u16 = cursorU16;
  if (composing) {
    layout->SetUnderline(TRUE, {static_cast<UINT32>(cursorU16), static_cast<UINT32>(comp->text.size())});
    cur.style = view::Cursor::Style::Hidden;
  }
  // 長い入力は本文の行と同じく横に送る（変換中は未確定の中のカーソルを追う）
  const size_t follow =
      composing ? cursorU16 + static_cast<size_t>(std::clamp<int>(comp->caret, 0, static_cast<int>(comp->text.size()))) : cursorU16;
  const float shift = lineShift(layout.Get(), text, follow, r.right - x);
  const float lineX = x - shift;
  if (shift > 0)
    dc_->PushAxisAlignedClip(D2D1::RectF(x + metrics_.charWidth, y, r.right, y + metrics_.lineHeight), D2D1_ANTIALIAS_MODE_ALIASED);
  const D2D1_RECT_F cr = drawTextLine(layout.Get(), text, lineX, y, cur);
  if (selected && caret) {
    float cx = 0, cy = 0;
    DWRITE_HIT_TEST_METRICS hm{};
    layout->HitTestTextPosition(static_cast<UINT32>(cursorU16), FALSE, &cx, &cy, &hm);
    *caret = composing ? D2D1_RECT_F{lineX + cx, y, lineX + cx + 2, y + metrics_.lineHeight} : cr;
    if (composing) {
      layout->HitTestTextPosition(static_cast<UINT32>(follow), FALSE, &cx, &cy, &hm);
      fill({lineX + cx, y, lineX + cx + 2, y + metrics_.lineHeight}, themeColor(L"cursor"));
    }
  }
  if (shift > 0) {
    dc_->PopAxisAlignedClip();
    drawShiftMark(x, y);
  }
}

bool Renderer::ensureSurface(Surface& s, HWND hwnd) {
  RECT rc{};
  GetClientRect(hwnd, &rc);
  const UINT w = std::max<LONG>(1, rc.right - rc.left), h = std::max<LONG>(1, rc.bottom - rc.top);
  const float dpi = static_cast<float>(GetDpiForWindow(hwnd));
  if (!s.swapChain) {
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(d3d_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))))
      return false;
    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = w;
    d.Height = h;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    if (FAILED(factory->CreateSwapChainForComposition(d3d_.Get(), &d, nullptr, &s.swapChain))) return false;
    if (FAILED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&s.dcomp)))) return false;
    if (FAILED(s.dcomp->CreateTargetForHwnd(hwnd, TRUE, &s.target))) return false;
    if (FAILED(s.dcomp->CreateVisual(&s.visual))) return false;
    s.visual->SetContent(s.swapChain.Get());
    s.target->SetRoot(s.visual.Get());
    s.dcomp->Commit();
    if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &s.context))) return false;
    s.hwnd = hwnd;
    s.width = w;
    s.height = h;
  } else if (w != s.width || h != s.height) {
    s.context->SetTarget(nullptr);
    if (FAILED(s.swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0))) return false;
    s.width = w;
    s.height = h;
  }
  s.context->SetDpi(dpi, dpi);
  return true;
}

bool Renderer::draw(Surface& s, HWND hwnd, const view::FrameView* frame, const Composition& comp, D2D1_RECT_F* caret,
                    const wchar_t* capturePath) {
  if (!hasDevice() || !format_ || !ensureSurface(s, hwnd)) return false;
  ComPtr<IDXGISurface> back;
  if (FAILED(s.swapChain->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
  const float dpi = static_cast<float>(GetDpiForWindow(hwnd));
  ComPtr<ID2D1Bitmap1> target;
  const D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi, dpi);
  if (FAILED(s.context->CreateBitmapFromDxgiSurface(back.Get(), &bp, &target))) return false;
  s.context->SetTarget(target.Get());
  dc_ = s.context.Get();
  ++drawCount_;
  const float width = s.width * 96.0f / dpi, height = s.height * 96.0f / dpi;
  dc_->BeginDraw();
  const Rgba bg = background();
  dc_->Clear(D2D1::ColorF(bg.r, bg.g, bg.b));
  if (frame) {
    const auto rects = windowRects(*frame, width, height);
    bool windowSelected = false;
    for (const auto& w : frame->windows) windowSelected = windowSelected || w.selected;
    const bool minibufferSelected = frame->minibuffer.active && !windowSelected;
    for (size_t i = 0; i < frame->windows.size(); ++i) {
      const auto& w = frame->windows[i];
      drawWindow(w, rects[i], width, (w.selected && !minibufferSelected) ? &comp : nullptr, caret);
    }
    drawMinibuffer(*frame, {0, height - metrics_.minibufferHeight(), width, height}, minibufferSelected, &comp, caret);
  }
  const HRESULT hr = dc_->EndDraw();
  dc_ = nullptr;
  s.context->SetTarget(nullptr);
  if (FAILED(hr)) return false;
  if (capturePath) capture(s, capturePath);
  const HRESULT presented = s.swapChain->Present(1, 0);
  if (presented == DXGI_ERROR_DEVICE_REMOVED || presented == DXGI_ERROR_DEVICE_RESET) return false;
  // この描画で使わなかった行の覚えは捨てる（窓が複数のときのために少し残す）
  if (lines_.size() > 2000) {
    for (auto it = lines_.begin(); it != lines_.end();) {
      if (it->second.used + 8 < drawCount_) it = lines_.erase(it);
      else ++it;
    }
  }
  return true;
}

// 撮影: 出す前の絵を BMP に書く（scripts/snapshot.ps1・NEM_SNAPSHOT）
void Renderer::capture(Surface& s, const wchar_t* path) {
  ComPtr<ID3D11Texture2D> back;
  if (FAILED(s.swapChain->GetBuffer(0, IID_PPV_ARGS(&back)))) return;
  D3D11_TEXTURE2D_DESC d{};
  back->GetDesc(&d);
  d.Usage = D3D11_USAGE_STAGING;
  d.BindFlags = 0;
  d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  d.MiscFlags = 0;
  ComPtr<ID3D11Texture2D> staging;
  if (FAILED(d3d_->CreateTexture2D(&d, nullptr, &staging))) return;
  ComPtr<ID3D11DeviceContext> ctx;
  d3d_->GetImmediateContext(&ctx);
  ctx->CopyResource(staging.Get(), back.Get());
  D3D11_MAPPED_SUBRESOURCE m{};
  if (FAILED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m))) return;
  BITMAPINFOHEADER ih{};
  ih.biSize = sizeof(ih);
  ih.biWidth = static_cast<LONG>(d.Width);
  ih.biHeight = -static_cast<LONG>(d.Height);
  ih.biPlanes = 1;
  ih.biBitCount = 32;
  ih.biCompression = BI_RGB;
  const DWORD size = d.Width * d.Height * 4;
  BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(sizeof(fh) + sizeof(ih) + size), 0, 0,
                      static_cast<DWORD>(sizeof(fh) + sizeof(ih))};
  FILE* f = nullptr;
  if (_wfopen_s(&f, path, L"wb") == 0 && f) {
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&ih, sizeof(ih), 1, f);
    for (UINT y = 0; y < d.Height; ++y)
      fwrite(static_cast<const BYTE*>(m.pData) + static_cast<size_t>(m.RowPitch) * y, 1, d.Width * 4, f);
    fclose(f);
  }
  ctx->Unmap(staging.Get(), 0);
}

Hit Renderer::hitTest(const view::FrameView& frame, float x, float y, float width, float height) {
  Hit hit;
  const view::MinibufferView& m = frame.minibuffer;
  if (y >= height - metrics_.minibufferHeight() && m.active) {  // ミニバッファの入力（描くのと同じ並びと横送りで数える・W-30）
    const std::wstring text = m.prompt + m.input + m.notice;
    auto layout = makeLayout(text, false);
    if (!layout) return hit;
    size_t cursorU16 = m.input.size();
    if (m.cursor >= 0 && static_cast<size_t>(m.cursor) < m.inputGraphemeU16.size())
      cursorU16 = std::min<size_t>(m.inputGraphemeU16[static_cast<size_t>(m.cursor)], m.input.size());
    const float shift = lineShift(layout.Get(), text, m.prompt.size() + cursorU16, width - kLeftMargin);
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS hm{};
    layout->HitTestPoint(std::max(0.0f, x - kLeftMargin) + shift, metrics_.lineHeight / 2, &trailing, &inside, &hm);
    const size_t u16 = hm.textPosition + (trailing ? hm.length : 0);
    const size_t inInput = u16 > m.prompt.size() ? std::min(u16 - m.prompt.size(), m.input.size()) : 0;
    Pos g = 0;
    while (static_cast<size_t>(g) + 1 < m.inputGraphemeU16.size() && m.inputGraphemeU16[static_cast<size_t>(g) + 1] <= inInput) ++g;
    hit.lineIndex = -3;
    hit.grapheme = g;
    hit.inWindow = true;
    return hit;
  }
  const auto rects = windowRects(frame, width, height);
  for (size_t i = 0; i < frame.windows.size(); ++i) {
    const auto& r = rects[i];
    if (x < r.left || x >= r.right || y < r.top || y >= r.bottom) continue;
    const auto& w = frame.windows[i];
    hit.window = w.id;
    hit.inWindow = true;
    if (y >= r.bottom - metrics_.modeHeight()) {
      hit.lineIndex = -2;
      return hit;
    }
    const int row = static_cast<int>((y - r.top) / metrics_.lineHeight);
    if (w.lines.empty()) return hit;
    if (row < 0 || row >= static_cast<int>(w.lines.size())) return hit;  // 行の外は -1（nem/Input.h）
    const int index = row;
    hit.lineIndex = index;
    if (!w.lines[static_cast<size_t>(index)]) return hit;
    const view::Line& line = *w.lines[static_cast<size_t>(index)];
    const float gutter = w.layout == view::Layout::Cells ? 0.0f : gutterWidth(w);
    const float lx = x - r.left - kLeftMargin - gutter;
    if (w.layout == view::Layout::Cells) {
      const std::vector<int> cols = cellColumns(line);
      const int col = static_cast<int>(std::max(0.0f, lx) / metrics_.charWidth);
      Pos g = 0;
      while (g < graphemeCount(line) && cols[static_cast<size_t>(g) + 1] <= col) ++g;
      hit.grapheme = g;
      return hit;
    }
    if (line.table && index != w.cursor.lineIndex) {
      hit.grapheme = tableHit(line, std::max(0.0f, lx) + metrics_.charWidth * static_cast<float>(w.hscroll));
      return hit;
    }
    auto layout = makeLayout(line.text, false);
    if (!layout) return hit;
    setTabWidth(layout.Get(), w.tabWidth);
    // 横に送って描いた行は、送った分を足して字の位置にする
    const bool cursorLine = index == w.cursor.lineIndex;
    const float shift = lineView(w, line.number, layout.Get(), line.text, cursorLine,
                                 cursorLine ? graphemeStart(line, w.cursor.grapheme) : 0,
                                 r.right - (r.right < width - 1 ? 1 : 0) - r.left - kLeftMargin - gutter).shift;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS hm{};
    layout->HitTestPoint(std::max(0.0f, lx) + shift, metrics_.lineHeight / 2, &trailing, &inside, &hm);
    const size_t u16 = hm.textPosition + (trailing ? hm.length : 0);
    hit.grapheme = graphemeAt(line, u16);
    return hit;
  }
  return hit;
}

}  // namespace nem::shell
