// NemWin: Direct2D + DirectWrite の描画の実装。Renderer.h を参照。
#include "Renderer.h"

#include "NemCore/Buffer.h"
#include "NemCore/Perf.h"

#include <dwrite_2.h>
#include <wincodec.h>

#include <algorithm>

using Microsoft::WRL::ComPtr;

namespace nem::win {

// ============ 格子 ============

namespace {

struct Range { char32_t lo, hi; };

// East Asian Width が W・F の範囲（UAX #11 の主要部。絵文字の幅 2 を含む）。
constexpr Range kWide[] = {
    {0x1100, 0x115F}, {0x231A, 0x231B}, {0x2329, 0x232A}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3},
    {0x25FD, 0x25FE}, {0x2614, 0x2615}, {0x2648, 0x2653}, {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1},
    {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4}, {0x26EA, 0x26EA},
    {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD}, {0x2705, 0x2705}, {0x270A, 0x270B},
    {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E}, {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797},
    {0x27B0, 0x27B0}, {0x27BF, 0x27BF}, {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55},
    {0x2E80, 0x303E}, {0x3041, 0x33FF}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF}, {0xA000, 0xA4CF}, {0xA960, 0xA97F},
    {0xAC00, 0xD7A3}, {0xF900, 0xFAFF}, {0xFE10, 0xFE19}, {0xFE30, 0xFE6F}, {0xFF01, 0xFF60}, {0xFFE0, 0xFFE6},
    {0x16FE0, 0x16FE4}, {0x17000, 0x18AFF}, {0x1B000, 0x1B2FF}, {0x1F004, 0x1F004}, {0x1F0CF, 0x1F0CF},
    {0x1F18E, 0x1F18E}, {0x1F191, 0x1F19A}, {0x1F200, 0x1F320}, {0x1F32D, 0x1F335}, {0x1F337, 0x1F37C},
    {0x1F37E, 0x1F393}, {0x1F3A0, 0x1F3CA}, {0x1F3CF, 0x1F3D3}, {0x1F3E0, 0x1F3F0}, {0x1F3F4, 0x1F3F4},
    {0x1F3F8, 0x1F43E}, {0x1F440, 0x1F440}, {0x1F442, 0x1F4FC}, {0x1F4FF, 0x1F53D}, {0x1F54B, 0x1F54E},
    {0x1F550, 0x1F567}, {0x1F57A, 0x1F57A}, {0x1F595, 0x1F596}, {0x1F5A4, 0x1F5A4}, {0x1F5FB, 0x1F64F},
    {0x1F680, 0x1F6C5}, {0x1F6CC, 0x1F6CC}, {0x1F6D0, 0x1F6D2}, {0x1F6D5, 0x1F6D7}, {0x1F6EB, 0x1F6EC},
    {0x1F6F4, 0x1F6FC}, {0x1F7E0, 0x1F7EB}, {0x1F90C, 0x1F93A}, {0x1F93C, 0x1F945}, {0x1F947, 0x1F9FF},
    {0x1FA70, 0x1FAFF}, {0x20000, 0x2FFFD}, {0x30000, 0x3FFFD},
};

// 幅 0（結合文字 Mn/Me の主要な範囲・ZWJ・異体字選択子）。
constexpr Range kZero[] = {
    {0x0300, 0x036F}, {0x0483, 0x0489}, {0x0591, 0x05BD}, {0x0610, 0x061A}, {0x064B, 0x065F}, {0x0670, 0x0670},
    {0x06D6, 0x06DC}, {0x0E31, 0x0E31}, {0x0E34, 0x0E3A}, {0x0E47, 0x0E4E}, {0x1AB0, 0x1AFF}, {0x1DC0, 0x1DFF},
    {0x200B, 0x200F}, {0x20D0, 0x20FF}, {0x3099, 0x309A}, {0xFE00, 0xFE0F}, {0xFE20, 0xFE2F}, {0xE0100, 0xE01EF},
    {0x1F3FB, 0x1F3FF},
};

template <size_t N>
bool inRanges(const Range (&table)[N], char32_t cp) {
    // 表は昇順。二分探索。
    size_t lo = 0, hi = N;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (cp < table[mid].lo) hi = mid;
        else if (cp > table[mid].hi) lo = mid + 1;
        else return true;
    }
    return false;
}

// UTF-16 の位置 i のコードポイントを読んで i を進める（不正なサロゲートは 1 単位）。
char32_t nextCodePoint(std::wstring_view s, size_t& i) {
    wchar_t c = s[i++];
    if (c >= 0xD800 && c <= 0xDBFF && i < s.size() && s[i] >= 0xDC00 && s[i] <= 0xDFFF) {
        char32_t cp = 0x10000 + ((static_cast<char32_t>(c) - 0xD800) << 10) + (static_cast<char32_t>(s[i]) - 0xDC00);
        ++i;
        return cp;
    }
    return c;
}

D2D1_COLOR_F toD2d(const Rgba& c) { return D2D1_COLOR_F{ c.r, c.g, c.b, c.a }; }

} // namespace

int Grid::charWidth(char32_t cp) {
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) return 0;   // 制御文字（TAB は textWidth が別に扱う）
    if (cp < 0x300) return 1;                                // 速い道: ASCII・Latin-1・拡張ラテン
    if (inRanges(kZero, cp)) return 0;
    if (inRanges(kWide, cp)) return 2;
    return 1;
}

int Grid::textWidth(std::wstring_view s, int tabWidth) {
    int col = 0;
    for (size_t i = 0; i < s.size();) {
        char32_t cp = nextCodePoint(s, i);
        if (cp == U'\t') { int tw = tabWidth > 0 ? tabWidth : 8; col += tw - (col % tw); continue; }
        col += cellsAt(s, i, cp);
    }
    return col;
}

// 記号（U+2000 以上の幅 1）の直後が VS16（U+FE0F）なら絵文字の姿になり、書体は 2 桁の幅で描く。
int Grid::cellsAt(std::wstring_view s, size_t next, char32_t cp) {
    const int w = charWidth(cp);
    if (w == 1 && cp >= 0x2000 && next < s.size() && s[next] == 0xFE0F) return 2;
    return w;
}

int Grid::columnOf(std::wstring_view s, size_t pos, int tabWidth) {
    return textWidth(s.substr(0, std::min(pos, s.size())), tabWidth);
}

// ============ 顔の表 ============

FaceTable::FaceTable() {
    auto n = [](const wchar_t* name) { return ColorRef::named(name); };
    auto ix = [](int i) { return ColorRef::indexed(i); };
    auto add = [this](const wchar_t* name, ColorRef fg, ColorRef bg, bool bold, bool italic, bool underline, bool strike) {
        Face f; f.fg = std::move(fg); f.bg = std::move(bg); f.bold = bold; f.italic = italic; f.underline = underline; f.strike = strike;
        faces_.emplace(name, std::move(f));
    };
    const ColorRef none;
    // generated/modes.md「既定の顔」の写し。
    add(L"bold", none, none, true, false, false, false);
    add(L"builtin", ix(6), none, false, false, false, false);
    add(L"checkbox", n(L"green"), none, true, false, false, false);
    add(L"checkbox-done", n(L"secondary"), none, false, false, false, true);
    add(L"code", n(L"pink"), n(L"code-bg"), false, false, false, false);
    add(L"code-block", none, n(L"code-bg"), false, false, false, false);
    add(L"comment", ix(8), none, false, true, false, false);
    add(L"constant", ix(3), none, false, false, false, false);
    add(L"error", ix(1), none, false, false, false, false);
    add(L"error-location", ix(4), none, false, false, true, false);
    add(L"function-name", ix(4), none, false, false, false, false);
    add(L"heading-1", n(L"blue"), none, true, false, true, false);
    add(L"heading-2", n(L"purple"), none, true, false, false, false);
    add(L"heading-3", n(L"teal"), none, true, false, false, false);
    add(L"heading-4", n(L"indigo"), none, true, false, false, false);
    add(L"hr", n(L"tertiary"), none, false, false, false, true);
    add(L"italic", none, none, false, true, false, false);
    add(L"keyword", ix(5), none, false, false, false, false);
    add(L"link", n(L"link"), none, false, false, true, false);
    add(L"list-marker", n(L"orange"), none, true, false, false, false);
    add(L"markup", n(L"tertiary"), none, false, false, false, false);
    add(L"number", ix(3), none, false, false, false, false);
    add(L"preprocessor", ix(1), none, false, false, false, false);
    add(L"quote", n(L"secondary"), n(L"quote-bg"), false, true, false, false);
    add(L"strike", n(L"secondary"), none, false, false, false, true);
    add(L"string", ix(2), none, false, false, false, false);
    add(L"table", n(L"tertiary"), none, false, false, false, false);
    add(L"type", ix(6), none, false, false, false, false);
    add(L"url", n(L"secondary"), none, false, false, false, false);
    add(L"variable", ix(4), none, false, false, false, false);
    add(L"warning", ix(3), none, false, false, false, false);
}

const Face* FaceTable::find(std::wstring_view name) const {
    auto it = faces_.find(name);
    return it == faces_.end() ? nullptr : &it->second;
}

void FaceTable::set(std::wstring name, Face face) { faces_[std::move(name)] = std::move(face); }

std::vector<std::wstring> FaceTable::names() const {
    std::vector<std::wstring> v;
    v.reserve(faces_.size());
    for (auto& kv : faces_) v.push_back(kv.first);
    return v;
}

Face FaceTable::overlay(const Face& under, const Face& over) {
    Face r = under;
    if (over.bg.kind != ColorRef::Kind::None) r.bg = over.bg;          // 背景は後の顔が置き換える
    if (under.fg.kind == ColorRef::Kind::None) r.fg = over.fg;         // 前景は前の顔が既定なら後の顔のもの
    r.bold = under.bold || over.bold;
    r.italic = under.italic || over.italic;
    r.underline = under.underline || over.underline;
    r.strike = under.strike || over.strike;
    r.dim = under.dim || over.dim;
    return r;
}

// ============ 窓の配置 ============

namespace {

void layoutRec(const LayoutNode& n, int col, int row, int cols, int rows, std::vector<WindowRect>& out) {
    if (n.kind == LayoutNode::Kind::Leaf || n.children.empty()) {
        WindowRect r; r.windowIndex = n.windowIndex; r.col = col; r.row = row; r.cols = std::max(cols, 0); r.rows = std::max(rows, 0);
        out.push_back(r);
        return;
    }
    int count = static_cast<int>(n.children.size());
    if (n.kind == LayoutNode::Kind::Stacked) {
        // 上下に積む: 行を等分（余りは先の子へ）。
        int base = rows / count, extra = rows % count, y = row;
        for (int i = 0; i < count; ++i) {
            int h = base + (i < extra ? 1 : 0);
            layoutRec(n.children[static_cast<size_t>(i)], col, y, cols, h, out);
            y += h;
        }
    } else {
        // 左右に並べる: 子の間に 1 桁の区切りを置き、残りを等分。
        int avail = cols - (count - 1);
        int base = avail / count, extra = avail % count, x = col;
        for (int i = 0; i < count; ++i) {
            int w = base + (i < extra ? 1 : 0);
            layoutRec(n.children[static_cast<size_t>(i)], x, row, w, rows, out);
            x += w + 1;
        }
    }
}

} // namespace

std::vector<WindowRect> layoutWindows(const LayoutNode& root, int cols, int rows) {
    std::vector<WindowRect> out;
    layoutRec(root, 0, 0, cols, rows, out);
    return out;
}

int lineScrollColumns(int pointColumn, int windowColumns) {
    if (windowColumns <= 2 || pointColumn < windowColumns - 1) return 0;
    return pointColumn - windowColumns / 2;
}

// ============ Renderer ============

Renderer::Renderer() = default;
Renderer::~Renderer() = default;

bool Renderer::init(const Theme& theme, float fontSize, std::wstring fontFamily) {
    theme_ = theme;
    fontSize_ = fontSize;
    fontFamily_ = std::move(fontFamily);
    {
        const perf::Span span("init.d2dFactory");
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf()))) return false;
    }
    {
        const perf::Span span("init.dwriteFactory");
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) return false;
    }
    const perf::Span span("init.fonts");
    return createTextFormats();
}

void Renderer::setTheme(const Theme& theme) { theme_ = theme; }

bool Renderer::setFont(float fontSize, const std::wstring& fontFamily) {
    if (fontSize <= 0 || (fontSize == fontSize_ && fontFamily == fontFamily_)) return false;
    fontSize_ = fontSize;
    fontFamily_ = fontFamily;
    if (dwrite_) createTextFormats();
    return true;
}

void Renderer::setDpi(float dpi) {
    if (dpi <= 0) return;
    dpi_ = dpi;
    if (target_) target_->SetDpi(dpi_, dpi_);
}

bool Renderer::createTextFormats() {
    // 既定は Cascadia Mono（Windows 11 同梱）。font-family が指定されていればそれを先に試す。Consolas は最後の手段（OS 同梱）。
    std::vector<std::wstring> families;
    if (!fontFamily_.empty()) families.push_back(fontFamily_);
    families.push_back(L"Cascadia Mono");
    families.push_back(L"Consolas");

    ComPtr<IDWriteFontCollection> coll;
    dwrite_->GetSystemFontCollection(&coll);

    // 日本語の代替は BIZ UDGothic。MS Gothic などレガシーには落とさず、無ければ DirectWrite のフォントフォールバックに任せる。
    ComPtr<IDWriteFontFallback> fallback;
    {
        ComPtr<IDWriteFactory2> f2;
        if (SUCCEEDED(dwrite_.As(&f2))) {
            ComPtr<IDWriteFontFallbackBuilder> builder;
            bool haveBiz = false;
            if (coll) { UINT32 idx = 0; BOOL exists = FALSE; coll->FindFamilyName(L"BIZ UDGothic", &idx, &exists); haveBiz = exists != FALSE; }
            if (haveBiz && SUCCEEDED(f2->CreateFontFallbackBuilder(&builder))) {
                static const DWRITE_UNICODE_RANGE ranges[] = {
                    { 0x3000, 0x30FF }, { 0x3400, 0x4DBF }, { 0x4E00, 0x9FFF }, { 0xF900, 0xFAFF }, { 0xFF00, 0xFFEF },
                };
                const WCHAR* names[] = { L"BIZ UDGothic" };
                builder->AddMapping(ranges, static_cast<UINT32>(std::size(ranges)), names, 1);
                ComPtr<IDWriteFontFallback> sys;
                if (SUCCEEDED(f2->GetSystemFontFallback(&sys))) builder->AddMappings(sys.Get());
                builder->CreateFontFallback(&fallback);
            }
        }
    }

    auto make = [&](const std::wstring& family, DWRITE_FONT_WEIGHT w, DWRITE_FONT_STYLE s, ComPtr<IDWriteTextFormat>& out) -> bool {
        ComPtr<IDWriteTextFormat> fmt;
        if (FAILED(dwrite_->CreateTextFormat(family.c_str(), nullptr, w, s, DWRITE_FONT_STRETCH_NORMAL, fontSize_, L"ja-jp", &fmt))) return false;
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (fallback) {
            ComPtr<IDWriteTextFormat1> f1;
            if (SUCCEEDED(fmt.As(&f1))) f1->SetFontFallback(fallback.Get());
        }
        out = fmt;
        return true;
    };

    for (const std::wstring& family : families) {
        if (coll) {
            UINT32 idx = 0; BOOL exists = FALSE;
            coll->FindFamilyName(family.c_str(), &idx, &exists);
            if (!exists) continue;  // 無い名前でも CreateTextFormat は成功するので、実在を先に確かめる
        }
        if (!make(family, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, formatNormal_)) continue;
        make(family, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, formatBold_);
        make(family, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_ITALIC, formatItalic_);
        make(family, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_ITALIC, formatBoldItalic_);
        measureGrid();
        // 行の高さと基線を主の書体に固定する。代替の書体（絵文字・記号・和文）の行で基線が下がって字の下が欠けるのを防ぐ。
        ComPtr<IDWriteTextLayout> probe;
        DWRITE_LINE_METRICS line{};
        UINT32 lineCount = 0;
        if (SUCCEEDED(dwrite_->CreateTextLayout(L"M", 1, formatNormal_.Get(), 1000.0f, 1000.0f, &probe)) &&
            SUCCEEDED(probe->GetLineMetrics(&line, 1, &lineCount)) && lineCount == 1) {
            for (IDWriteTextFormat* f : { formatNormal_.Get(), formatBold_.Get(), formatItalic_.Get(), formatBoldItalic_.Get() }) {
                if (f) f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, line.height, line.baseline);
            }
        }
        return true;
    }
    return false;
}

void Renderer::measureGrid() {
    // 格子の寸法: 「M」1 文字のレイアウトから 1 桁の幅と 1 行の高さを取る。
    ComPtr<IDWriteTextLayout> layout;
    if (SUCCEEDED(dwrite_->CreateTextLayout(L"M", 1, formatNormal_.Get(), 1000.0f, 1000.0f, &layout))) {
        DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(layout->GetMetrics(&m))) {
            grid_.cellW = m.widthIncludingTrailingWhitespace;
            grid_.cellH = m.height;
        }
    }
}

bool Renderer::createDeviceResources(HWND hwnd) {
    if (target_) return true;
    const perf::Span span("draw.createDevice");
    RECT rc{};
    GetClientRect(hwnd, &rc);
    D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(rc.right - rc.left), static_cast<UINT32>(rc.bottom - rc.top));
    // DPI は Per-Monitor V2 の窓の値を Direct2D にも合わせる（描画は DIP）。
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_IGNORE), dpi_, dpi_);
    HRESULT hr = d2d_->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(hwnd, size), &hwndTarget_);
    if (FAILED(hr)) return false;
    target_ = hwndTarget_;
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    target_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &solid_);
    return solid_ != nullptr;
}

void Renderer::discardDeviceResources() {
    solid_.Reset();
    target_.Reset();
    hwndTarget_.Reset();
}

void Renderer::bind(HWND hwnd) {
    if (hwnd == bound_) return;
    if (bound_) parked_[bound_] = Surface{ hwndTarget_, solid_, dpi_, caretRect_ };
    if (auto it = parked_.find(hwnd); it != parked_.end()) {
        hwndTarget_ = it->second.hwndTarget;
        solid_ = it->second.solid;
        dpi_ = it->second.dpi;
        caretRect_ = it->second.caret;
        parked_.erase(it);
    } else {
        hwndTarget_.Reset();
        solid_.Reset();
        const UINT dpi = GetDpiForWindow(hwnd);
        dpi_ = dpi ? static_cast<float>(dpi) : 96.0f;
        caretRect_.reset();
    }
    target_ = hwndTarget_;
    bound_ = hwnd;
}

void Renderer::release(HWND hwnd) {
    parked_.erase(hwnd);
    if (hwnd != bound_) return;
    discardDeviceResources();
    caretRect_.reset();
    bound_ = nullptr;
}

void Renderer::resize(UINT width, UINT height) {
    width_ = width; height_ = height;
    if (hwndTarget_) hwndTarget_->Resize(D2D1::SizeU(width, height));
}

GridSize Renderer::gridSize(HWND hwnd) const {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    float dpi = dpi_;
    if (auto it = parked_.find(hwnd); it != parked_.end()) dpi = it->second.dpi;
    const float toDip = 96.0f / dpi;
    GridSize g;
    g.cols = std::max(1, grid_.colsFor(static_cast<float>(rc.right - rc.left) * toDip));
    g.rows = std::max(2, grid_.rowsFor(static_cast<float>(rc.bottom - rc.top) * toDip));
    return g;
}

ID2D1SolidColorBrush* Renderer::brush(const D2D1_COLOR_F& color) {
    solid_->SetColor(color);
    return solid_.Get();
}

void Renderer::drawText(std::wstring_view text, int col, int row, const Face& face, const D2D1_COLOR_F& defaultFg) {
    if (text.empty()) return;
    int cols = Grid::textWidth(text);
    float x = grid_.columnX(col), y = grid_.rowY(row);
    float w = cols * grid_.cellW, h = grid_.cellH;
    Rgba defFg{ defaultFg.r, defaultFg.g, defaultFg.b, defaultFg.a };
    Rgba fg = theme_.resolve(face.fg, defFg);
    if (face.dim) fg.a *= 0.55f; // 薄い（SGR 2・faint）: 前景のアルファを落とす（背景・下線・打ち消し線も同じ筆で薄くなる）
    if (face.bg.kind != ColorRef::Kind::None) {
        target_->FillRectangle(D2D1::RectF(x, y, x + w, y + h), brush(toD2d(theme_.resolve(face.bg, theme_.background()))));
    }
    IDWriteTextFormat* fmt = formatNormal_.Get();
    if (face.bold && face.italic && formatBoldItalic_) fmt = formatBoldItalic_.Get();
    else if (face.bold && formatBold_) fmt = formatBold_.Get();
    else if (face.italic && formatItalic_) fmt = formatItalic_.Get();
    target_->DrawText(text.data(), static_cast<UINT32>(text.size()), fmt, D2D1::RectF(x, y, x + w + grid_.cellW, y + h),
                      brush(toD2d(fg)), D2D1_DRAW_TEXT_OPTIONS_CLIP | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    if (face.underline) {
        float uy = y + h - 2.0f;
        target_->DrawLine(D2D1::Point2F(x, uy), D2D1::Point2F(x + w, uy), brush(toD2d(fg)), 1.0f);
    }
    if (face.strike) {
        float sy = y + h * 0.5f;
        target_->DrawLine(D2D1::Point2F(x, sy), D2D1::Point2F(x + w, sy), brush(toD2d(fg)), 1.0f);
    }
}

namespace {

const Face* faceAt(const std::vector<StyleRun>* runs, size_t pos) {
    if (!runs) return nullptr;
    for (const StyleRun& r : *runs) if (pos >= r.start && pos < r.start + r.length) return &r.face;
    return nullptr;
}

bool sameFace(const Face* a, const Face* b) {
    if (a == b) return true;
    if (!a || !b) return false;
    return a->fg.kind == b->fg.kind && a->fg.index == b->fg.index && a->fg.rgb == b->fg.rgb && a->fg.name == b->fg.name &&
           a->bg.kind == b->bg.kind && a->bg.index == b->bg.index && a->bg.rgb == b->bg.rgb && a->bg.name == b->bg.name &&
           a->bold == b->bold && a->italic == b->italic && a->underline == b->underline && a->strike == b->strike && a->dim == b->dim;
}

} // namespace

void Renderer::drawWindow(const WindowView& view, const WindowRect& rect, const FaceTable&) {
    const int tabWidth = view.tabWidth;
    const int textRows = rect.rows - 1;  // 最後の 1 行はモードライン
    if (!view.buffer || textRows <= 0) { drawModeline(view, rect); return; }

    const Face defaultFace;
    const D2D1_COLOR_F defFg = toD2d(theme_.foreground());
    const std::wstring& text = view.buffer->text();

    // 表示の先頭行まで読み飛ばす。
    size_t pos = 0;
    {
        const perf::Span span("draw.skipToTop");
        for (size_t line = 0; line < view.topLine; ++line) {
            size_t nl = text.find(L'\n', pos);
            if (nl == std::wstring::npos) { pos = text.size() + 1; break; }
            pos = nl + 1;
        }
    }

    // 見えている行だけ描く。
    bool caretDone = false;
    for (int r = 0; r < textRows && pos <= text.size(); ++r) {
        size_t nl = text.find(L'\n', pos);
        size_t end = (nl == std::wstring::npos) ? text.size() : nl;
        std::wstring_view line(text.data() + pos, end - pos);
        const std::vector<StyleRun>* runs = (static_cast<size_t>(r) < view.lineStyles.size()) ? &view.lineStyles[static_cast<size_t>(r)] : nullptr;

        // 長い行: ポイントがこの行にあって窓の右にはみ出すなら、この行だけ左へ送る（左端に "$"）。
        const bool pointHere = !caretDone && view.point >= pos && view.point <= end;
        const int hs = pointHere ? lineScrollColumns(Grid::columnOf(line, view.point - pos, tabWidth), rect.cols) : 0;
        const int firstVisible = hs > 0 ? 1 : 0;   // 送っている行の左端の 1 桁は "$"

        // リージョン（ポイントとマークの間）と、検索・置換のいまの一致の背景。文字より先に塗る。改行を含む行は行末に 1 セル足す（Emacs と同じ見た目）。
        auto paintRange = [&](size_t from, size_t to, const Rgba& color) {
            if (to <= from) return;
            const size_t lineEndWithNl = (nl == std::wstring::npos) ? end : end + 1;
            if (from >= lineEndWithNl || to <= pos) return;
            const size_t s = std::max(from, pos);
            const size_t e = std::min(to, end);
            int c0 = Grid::columnOf(line, s - pos, tabWidth);
            int c1 = (e > s) ? Grid::columnOf(line, e - pos, tabWidth) : c0;
            if (to > end && nl != std::wstring::npos) c1 = std::max(c1, Grid::textWidth(line, tabWidth)) + 1;
            c0 = std::max(c0 - hs, firstVisible);
            c1 = std::min(c1 - hs, rect.cols);
            if (c1 > c0) {
                float x0 = grid_.columnX(rect.col + c0), x1 = grid_.columnX(rect.col + c1), y0 = grid_.rowY(rect.row + r);
                target_->FillRectangle(D2D1::RectF(x0, y0, x1, y0 + grid_.cellH), brush(toD2d(color)));
            }
        };
        if (view.regionActive) paintRange(view.regionStart, view.regionEnd, theme_.region());
        if (view.matchActive) paintRange(view.matchStart, view.matchEnd, theme_.match());

        // 1 行を「同じ顔の半角の連続」「全角 1 字」「TAB」に分けて桁へ置く。
        int col = 0;
        std::wstring pending;
        int pendingCol = 0;
        const Face* pendingFace = nullptr;
        auto flush = [&]() {
            if (!pending.empty()) {
                if (pendingCol < rect.cols) drawText(pending, rect.col + pendingCol, rect.row + r, pendingFace ? *pendingFace : defaultFace, defFg);
                pending.clear();
            }
        };
        // col は行の中の桁。画面の桁は col - hs。
        for (size_t i = 0; i < line.size() && col - hs < rect.cols;) {
            size_t start = i;
            char32_t cp = nextCodePoint(line, i);
            const Face* face = faceAt(runs, start);
            std::wstring_view piece = line.substr(start, i - start);
            if (cp == U'\t') {
                flush();
                int tw = tabWidth > 0 ? tabWidth : 8;
                int adv = tw - (col % tw);
                if (face && face->bg.kind != ColorRef::Kind::None && col - hs >= firstVisible) {
                    Face blank = *face;
                    drawText(std::wstring(static_cast<size_t>(adv), L' '), rect.col + col - hs, rect.row + r, blank, defFg);
                }
                col += adv;
                continue;
            }
            const int w = Grid::cellsAt(line, i, cp);
            if (w == 2 && Grid::charWidth(cp) == 1) { ++i; piece = line.substr(start, i - start); } // VS16 は同じ塊で描く
            if (w == 0) {           // 結合文字は直前の文字と同じ塊に入れる（無ければ捨てる）
                if (!pending.empty()) pending.append(piece);
                continue;
            }
            // 全角と、代替の書体になりうる記号（U+2000 以上）は 1 字ずつ桁に置く（字送りが違っても格子が崩れない）
            if (w == 2 || cp >= 0x2000) {
                flush();
                if (col - hs >= firstVisible && col - hs < rect.cols) drawText(piece, rect.col + col - hs, rect.row + r, face ? *face : defaultFace, defFg);
                col += w;
                continue;
            }
            if (col - hs < firstVisible) { col += 1; continue; }   // 左へ送って隠れた桁
            if (pending.empty()) { pendingCol = col - hs; pendingFace = face; }
            else if (!sameFace(pendingFace, face)) { flush(); pendingCol = col - hs; pendingFace = face; }
            pending.append(piece);
            col += 1;
        }
        flush();
        if (hs > 0) drawText(L"$", rect.col, rect.row + r, defaultFace, defFg);

        // ポイントがこの行にあれば、カーソルの位置を取る。
        if (pointHere) {
            int pc = Grid::columnOf(line, view.point - pos, tabWidth) - hs;
            // 選んでいる窓だけ箱のカーソル。そうでない窓は枠だけ。
            float x = grid_.columnX(rect.col + pc), y = grid_.rowY(rect.row + r);
            int cw = 1;
            if (view.point < end) { size_t p = view.point - pos; const char32_t at = nextCodePoint(line, p); cw = std::max(1, Grid::cellsAt(line, p, at)); }
            D2D1_RECT_F cr = D2D1::RectF(x, y, x + cw * grid_.cellW, y + grid_.cellH);
            if (pc < rect.cols) {
                if (view.selected) {
                    target_->FillRectangle(cr, brush(toD2d(theme_.cursor().withAlpha(0.65f))));
                    float s = dpi_ / 96.0f;
                    caretRect_ = RECT{ static_cast<LONG>(cr.left * s), static_cast<LONG>(cr.top * s),
                                       static_cast<LONG>(cr.right * s), static_cast<LONG>(cr.bottom * s) };
                } else {
                    target_->DrawRectangle(cr, brush(toD2d(theme_.cursor())), 1.0f);
                }
                if (view.selected && !view.composition.empty()) {
                    drawComposition(view.composition, view.compositionCaret, rect.col + pc, rect.row + r);
                }
            }
            caretDone = true;
        }
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
    }
    drawModeline(view, rect);
}

void Renderer::drawModeline(const WindowView& view, const WindowRect& rect) {
    int row = rect.row + rect.rows - 1;
    float x = grid_.columnX(rect.col), y = grid_.rowY(row), w = rect.cols * grid_.cellW;
    Rgba bg = view.selected ? theme_.modelineBackground() : theme_.modelineInactiveBackground();
    target_->FillRectangle(D2D1::RectF(x, y, x + w, y + grid_.cellH), brush(toD2d(bg)));
    std::wstring s = view.modeline;
    if (s.empty()) s = L"-UUU:----F1  " + (view.buffer ? view.buffer->name() : std::wstring());
    // 窓の幅に収める（全角を考慮して桁で切る）。
    int col = 0;
    size_t i = 0;
    while (i < s.size()) {
        size_t before = i;
        char32_t cp = nextCodePoint(s, i);
        int cw = Grid::charWidth(cp);
        if (col + cw > rect.cols) { s.resize(before); break; }
        col += cw;
    }
    Face f;
    f.bold = view.selected;
    drawText(s, rect.col, row, f, toD2d(theme_.foreground()));
}

// 1 行を格子に置いて描く: 半角はまとめて、全角と代替の書体になりうる記号は 1 字ずつ桁に置く（カーソルの桁と字がずれない）。
void Renderer::drawCells(std::wstring_view text, int row, int cols, const Face& face, const D2D1_COLOR_F& defaultFg) {
    int col = 0;
    std::wstring pending;
    int pendingCol = 0;
    auto flush = [&]() {
        if (!pending.empty()) { drawText(pending, pendingCol, row, face, defaultFg); pending.clear(); }
    };
    for (size_t i = 0; i < text.size() && col < cols;) {
        const size_t start = i;
        const char32_t cp = nextCodePoint(text, i);
        const int w = Grid::cellsAt(text, i, cp);
        if (w == 2 && Grid::charWidth(cp) == 1) ++i; // VS16 は同じ塊で描く
        while (i < text.size()) { // 結合文字は直前の字と同じ塊にする
            size_t next = i;
            if (Grid::charWidth(nextCodePoint(text, next)) != 0) break;
            i = next;
        }
        const std::wstring_view piece = text.substr(start, i - start);
        if (w == 2 || cp >= 0x2000) {
            flush();
            drawText(piece, col, row, face, defaultFg);
        } else {
            if (pending.empty()) pendingCol = col;
            pending.append(piece);
        }
        col += w;
    }
    flush();
}

void Renderer::drawMinibuffer(const FrameModel& model, int row, int cols) {
    Face f;
    drawCells(model.minibuffer, row, cols, f, toD2d(theme_.foreground()));
    if (!model.minibufferActive) return;
    size_t pos = std::min(model.minibufferCursor, model.minibuffer.size());
    int pc = Grid::columnOf(model.minibuffer, pos);
    if (pc >= cols) return;
    int cw = 1;
    if (pos < model.minibuffer.size()) { size_t p = pos; cw = std::max(1, Grid::charWidth(nextCodePoint(model.minibuffer, p))); }
    float x = grid_.columnX(pc), y = grid_.rowY(row);
    D2D1_RECT_F cr = D2D1::RectF(x, y, x + cw * grid_.cellW, y + grid_.cellH);
    target_->FillRectangle(cr, brush(toD2d(theme_.cursor().withAlpha(0.65f))));
    float s = dpi_ / 96.0f;
    caretRect_ = RECT{ static_cast<LONG>(cr.left * s), static_cast<LONG>(cr.top * s),
                       static_cast<LONG>(cr.right * s), static_cast<LONG>(cr.bottom * s) };
    if (!model.composition.empty()) drawComposition(model.composition, model.compositionCaret, pc, row);
}

void Renderer::drawComposition(const std::wstring& composition, size_t caret, int col, int row) {
    Face face;
    face.underline = true;
    face.bg = ColorRef::named(L"code-bg");
    drawText(composition, col, row, face, toD2d(theme_.foreground()));
    const int caretCols = Grid::columnOf(composition, std::min(caret, composition.size()));
    const float x = grid_.columnX(col + caretCols), y = grid_.rowY(row);
    target_->DrawLine(D2D1::Point2F(x, y), D2D1::Point2F(x, y + grid_.cellH), brush(toD2d(theme_.cursor())), 1.0f);
    const float s = dpi_ / 96.0f;
    caretRect_ = RECT{ static_cast<LONG>(x * s), static_cast<LONG>(y * s),
                       static_cast<LONG>((x + grid_.cellW) * s), static_cast<LONG>((y + grid_.cellH) * s) };
}

void Renderer::paint(HWND hwnd, const FrameModel& model) {
    if (!d2d_ || !dwrite_ || !formatNormal_) return;
    bind(hwnd);
    if (!createDeviceResources(hwnd)) return;
    caretRect_.reset();
    perf::drawBegin();
    {
        const perf::Span span("draw.record"); // 描画の命令を積む（DrawText のレイアウトを含む）
        target_->BeginDraw();
        drawFrame(model, gridSize(hwnd));
    }
    // 積んだ命令の送り出しと、画面への提示の待ちを分ける（計測のときだけ。NEM_PERF_NO_FLUSH で外して影響を比べられる）
    if (perf::enabled() && !perf::noFlush()) {
        const perf::Span span("draw.flush");
        target_->Flush();
    }
    HRESULT hr;
    {
        const perf::Span span("draw.present"); // EndDraw（提示。垂直同期の待ちを含みうる）
        hr = target_->EndDraw();
    }
    if (perf::enabled() && hwndTarget_) lastPaintOccluded_ = (hwndTarget_->CheckWindowState() & D2D1_WINDOW_STATE_OCCLUDED) != 0;
    if (hr == D2DERR_RECREATE_TARGET) discardDeviceResources();
}

void Renderer::drawFrame(const FrameModel& model, const GridSize& size) {
    target_->Clear(toD2d(theme_.background()));

    const int cols = size.cols;
    const int rows = size.rows;
    const FaceTable& faces = model.faces ? *model.faces : defaultFaces_;

    // 窓の領域は上から (rows - 1) 行。最後の 1 行がミニバッファ。
    std::vector<WindowRect> rects = layoutWindows(model.root, cols, rows - 1);
    for (const WindowRect& r : rects) {
        if (r.windowIndex < 0 || static_cast<size_t>(r.windowIndex) >= model.windows.size()) continue;
        drawWindow(model.windows[static_cast<size_t>(r.windowIndex)], r, faces);
        // 左右分割の区切り（右に別の窓がある）。
        if (r.col + r.cols < cols) {
            float x = grid_.columnX(r.col + r.cols) + grid_.cellW * 0.5f;
            target_->DrawLine(D2D1::Point2F(x, grid_.rowY(r.row)), D2D1::Point2F(x, grid_.rowY(r.row + r.rows)),
                              brush(toD2d(theme_.modelineBackground())), 1.0f);
        }
    }
    drawMinibuffer(model, rows - 1, cols);
}

bool Renderer::renderToPng(HWND hwnd, const FrameModel& model, const std::wstring& path) {
    if (!d2d_ || !dwrite_ || !formatNormal_) return false;
    bind(hwnd);
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const UINT w = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    const UINT h = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    if (FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return false;
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi_, dpi_);
    ComPtr<ID2D1RenderTarget> offscreen;
    if (FAILED(d2d_->CreateWicBitmapRenderTarget(bitmap.Get(), props, &offscreen))) return false;
    offscreen->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    ComPtr<ID2D1SolidColorBrush> offscreenBrush;
    if (FAILED(offscreen->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &offscreenBrush))) return false;

    // 描画の本体は窓と同じもの。面とブラシとカーソルの矩形だけ差し替えて、終わったら戻す。
    const ComPtr<ID2D1RenderTarget> savedTarget = target_;
    const ComPtr<ID2D1SolidColorBrush> savedBrush = solid_;
    const std::optional<RECT> savedCaret = caretRect_;
    target_ = offscreen;
    solid_ = offscreenBrush;
    target_->BeginDraw();
    drawFrame(model, gridSize(hwnd));
    const HRESULT drawn = target_->EndDraw();
    target_ = savedTarget;
    solid_ = savedBrush;
    caretRect_ = savedCaret;
    if (FAILED(drawn)) return false;

    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) return false;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return false;
    if (FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr))) return false;
    if (FAILED(frame->WriteSource(bitmap.Get(), nullptr)) || FAILED(frame->Commit())) return false;
    return SUCCEEDED(encoder->Commit());
}

void Renderer::requestRedraw(HWND hwnd) {
    if (redrawPending_) return;
    redrawPending_ = true;
    SetTimer(hwnd, kRedrawTimerId, kRedrawIntervalMs, nullptr);
}

void Renderer::onRedrawTimer(HWND hwnd) {
    KillTimer(hwnd, kRedrawTimerId);
    redrawPending_ = false;
    InvalidateRect(hwnd, nullptr, FALSE);
}

} // namespace nem::win
