// 描画の写し（nem/Snapshot.h）を D3D11＋DXGI flip＋DirectComposition＋Direct2D/DirectWrite で描く（見え方は mac-behavior.md §4）。
// 文章のバッファもミニバッファも桁のマス目に置く（display.md §1。実装は ShellText.cpp）。端末（Layout::Cells）はエミュレータの格子。
#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "nem/Snapshot.h"

namespace nem::shell {

using Microsoft::WRL::ComPtr;

// 試験の形だけの拡大率の指定（NEM_TEST_SCALE。OS の拡大率は変えない）。0 は指定なし。窓を作る前に Shell が入れる
void setTestDpi(UINT dpi);
UINT testDpi();
UINT windowDpi(HWND hwnd);  // 窓の描画と座標に使う DPI（指定があればそれ、無ければ GetDpiForWindow）

// 窓の中の寸法（DIP）
struct Metrics {
  float lineHeight = 18;
  float charWidth = 8;
  bool monospace = true;  // ASCII の字送りが 'M' の幅にそろうフォントか（そろえば ASCII の続きをまとめて描く）
  float modeHeight() const { return lineHeight + 4; }
  float minibufferHeight() const { return lineHeight + 6; }
};

// IME の未確定の文字（カーソルの位置に下線つきで重ねて描く。バッファには入れない・keys §7.3）
struct Composition {
  std::wstring text;
  int caret = 0;  // text の中の UTF-16 の位置
  int targetStart = 0, targetEnd = 0;  // 変換中の文節（太い下線・display.md §7）。無ければ同じ値
};

struct Hit {
  WindowId window{};
  int lineIndex = -1;  // 行の外は -1・モードラインは -2
  Pos grapheme = 0;
  int column = -1;     // 端末の格子だけ: 押したマスの桁
  bool inWindow = false;
};

// 窓 1 つ分の出力先（swap chain と DirectComposition の木）
struct Surface {
  HWND hwnd = nullptr;
  ComPtr<IDXGISwapChain1> swapChain;
  ComPtr<IDCompositionDevice> dcomp;
  ComPtr<IDCompositionTarget> target;
  ComPtr<IDCompositionVisual> visual;
  ComPtr<ID2D1DeviceContext> context;
  UINT width = 0, height = 0;
};

class Renderer {
 public:
  bool createDevice();  // どのスレッドからでも（起動では裏のスレッドで呼ぶ）
  void releaseDevice();
  bool hasDevice() const { return d2dDevice_ != nullptr; }

  // 写しのフォント・顔の表・明暗。変われば行の覚えを捨てる。戻り値: 寸法が変わったか
  bool setStyle(const std::wstring& family, int sizePt, const std::vector<view::FaceStyle>& faces, bool dark);
  const Metrics& metrics() const { return metrics_; }

  // 描いて出す。caret には IME の候補窓を出す所（クライアントの DIP）。false は装置を失った（作り直して描き直す）
  bool draw(Surface& s, HWND hwnd, const view::FrameView* frame, const Composition& comp, D2D1_RECT_F* caret,
            const wchar_t* capturePath);
  // その窓の矩形（DIP）。無ければ false（役 K が追加・ドラッグを押した窓に寄せる）
  bool windowRect(const view::FrameView& frame, WindowId id, float width, float height, D2D1_RECT_F* out) const {
    const auto rects = windowRects(frame, width, height);
    for (std::size_t i = 0; i < frame.windows.size() && i < rects.size(); ++i)
      if (frame.windows[i].id == id) {
        *out = rects[i];
        return true;
      }
    return false;
  }
  Hit hitTest(const view::FrameView& frame, float x, float y, float width, float height);

 private:
  struct Rgba {
    float r = 0, g = 0, b = 0, a = 1;
  };
  // 桁のマス目（display.md。実装は ShellText.cpp）
  struct Glyph {  // 1 つの並び（ASCII の続きか書記素 1 つ）の整形の覚え
    ComPtr<IDWriteTextLayout> layout;
    float width = 0;
  };
  std::unordered_map<std::wstring, Glyph> glyphs_;  // 鍵の頭の 1 字は太字・斜体の組
  const Glyph* glyph(const std::wstring& text, int style);
  // 全角の字の続きの 1 つの並び。1 字ずつ描くのと同じ位置になるように、字ごとに送りを cell にそろえる
  // （狭い字は桁の中央・広い字は桁の頭から）。作れなければ nullptr
  const Glyph* wideRun(const std::wstring& text, int style, float cell);
  void forgetGlyphs();

  ComPtr<ID3D11Device> d3d_;
  ComPtr<ID2D1Factory1> d2dFactory_;
  ComPtr<ID2D1Device> d2dDevice_;
  ComPtr<IDWriteFactory2> dwrite_;
  ComPtr<IDWriteTextFormat> format_, formatBold_;
  ComPtr<IDWriteFontFallback> fallback_;
  Metrics metrics_;
  std::wstring family_;
  int sizePt_ = -1;
  std::vector<view::FaceStyle> faces_;
  bool dark_ = false;
  std::map<std::uint32_t, ComPtr<ID2D1SolidColorBrush>> brushes_;
  ID2D1DeviceContext* dc_ = nullptr;  // 描いている間だけ

  bool ensureSurface(Surface& s, HWND hwnd);
  bool ensureDWrite();
  bool createFormats();
  ComPtr<IDWriteTextLayout> makeLayout(const std::wstring& text, bool bold);
  ID2D1SolidColorBrush* brush(Rgba c);
  Rgba themeColor(const std::wstring& name) const;
  Rgba foreground() const { return themeColor(L"fg"); }
  Rgba background() const { return themeColor(L"bg"); }
  Rgba resolve(const view::Color& c, bool bold, Rgba fallback) const;
  struct RowStyle {
    int columns = 80;        // 本文の幅 C
    bool rightMark = false;  // はみ出す行の右端に「$」を出す
    Pos cursor = 0;
    view::Cursor::Style cursorStyle = view::Cursor::Style::Hidden;
    Pos tintEnd = 0;         // この位置より前は青（ミニバッファの問い）
    Pos underlineFrom = 0, underlineTo = 0;  // IME の未確定
    Pos thickFrom = 0, thickTo = 0;          // そのうち変換中の文節（太い下線）
  };
  // 1 表示行を桁の位置に描く。x0 は本文の左端。カーソルの矩形を返す
  D2D1_RECT_F drawRow(const view::Line& line, float x0, float y, const RowStyle& style);
  void drawMark(wchar_t mark, float x, float y);
  void drawTextWindow(const view::WindowView& w, const D2D1_RECT_F& r, float right, float bottom, const Composition* comp,
                      D2D1_RECT_F* caret);
  Pos textHit(const view::WindowView& w, const view::Line& line, float x) const;  // x は窓の左端からの DIP
  view::Line minibufferRow(const view::MinibufferView& m, float width, Pos* cursor, int* columns) const;
  Pos minibufferHit(const view::MinibufferView& m, float x, float width) const;
  void drawWindow(const view::WindowView& w, const D2D1_RECT_F& r, float frameWidth, const Composition* comp, D2D1_RECT_F* caret);
  bool drawBox(wchar_t ch, float x, float y, float w, Rgba color);  // 罫線を線で引く（端末と文章のバッファ）
  void drawCells(const view::WindowView& w, const D2D1_RECT_F& r, const Composition* comp, D2D1_RECT_F* caret);
  void drawMinibuffer(const view::FrameView& f, const D2D1_RECT_F& r, bool selected, const Composition* comp, D2D1_RECT_F* caret);
  void fill(const D2D1_RECT_F& r, Rgba c);
  std::vector<D2D1_RECT_F> windowRects(const view::FrameView& frame, float width, float height) const;
  void capture(Surface& s, const wchar_t* path);
};

}  // namespace nem::shell
