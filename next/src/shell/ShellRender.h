// 描画の写し（nem/Snapshot.h）を D3D11＋DXGI flip＋DirectComposition＋Direct2D/DirectWrite で描く（見え方は mac-behavior.md §4）。
// 普通のバッファはフォントの字幅で置く（行ごとの IDWriteTextLayout を LinePtr で覚える）。格子は端末（Layout::Cells）だけ。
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

// 窓の中の寸法（DIP）
struct Metrics {
  float lineHeight = 18;
  float charWidth = 8;
  float wideColumns = 2;  // 全角の字の幅が 'M' の何個分か（折り返し・W-32）
  float modeHeight() const { return lineHeight + 4; }
  float minibufferHeight() const { return lineHeight + 6; }
};

// IME の未確定の文字（カーソルの位置に下線つきで重ねて描く。バッファには入れない・keys §7.3）
struct Composition {
  std::wstring text;
  int caret = 0;  // text の中の UTF-16 の位置
};

struct Hit {
  WindowId window{};
  int lineIndex = -1;  // 行の外は -1・モードラインは -2
  Pos grapheme = 0;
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
  struct CachedLine {
    view::LinePtr keep;
    ComPtr<IDWriteTextLayout> layout;
    std::uint64_t used = 0;
    int tabWidth = 8;
  };
  struct Rgba {
    float r = 0, g = 0, b = 0, a = 1;
  };
  // Markdown の表（W-31。文字の格子で置く。実装は ShellTable.cpp）
  struct TableText {  // 1 つの並び（ASCII の続きか書記素 1 つ）の整形の覚え
    ComPtr<IDWriteTextLayout> layout;
    float width = 0;
  };
  std::unordered_map<std::wstring, TableText> tableTexts_;  // 鍵の頭の 1 字は太字・斜体などの組
  const TableText* tableText(const std::wstring& text, const view::FaceStyle* face);
  void drawTableLine(const view::Line& line, float x, float y, float right, float shift);  // shift は横に送った量
  Pos tableHit(const view::Line& line, float lx);
  void forgetTables();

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
  std::unordered_map<const view::Line*, CachedLine> lines_;
  std::map<std::uint32_t, ComPtr<ID2D1SolidColorBrush>> brushes_;
  std::uint64_t drawCount_ = 0;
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
  void applyFaces(IDWriteTextLayout* layout, const view::Line& line, size_t insertAt, size_t insertLen);
  ComPtr<IDWriteTextLayout> cachedLayout(const view::LinePtr& line, int tabWidth);
  void setTabWidth(IDWriteTextLayout* layout, int tabWidth) const;

  struct DrawnCursor {
    view::Cursor::Style style = view::Cursor::Style::Hidden;
    size_t u16 = 0;
  };
  // 1 行（普通のバッファ・ミニバッファ）。カーソルの矩形を返す
  D2D1_RECT_F drawTextLine(IDWriteTextLayout* layout, const std::wstring& text, float x, float y, const DrawnCursor& cursor);
  // 長い行の横送り（カーソルのある行だけ・左端に "$"）。描画とクリックの位置で使う
  float lineShift(IDWriteTextLayout* layout, const std::wstring& text, size_t cursorU16, float width) const;
  // カーソルのある行の送り量。前に描いた量のままでカーソルが見えるなら変えない
  // （押した字へカーソルが移っても字がポインターの下から動かないように。K-OS-8）
  float windowShift(const view::WindowView& w, long long line, IDWriteTextLayout* layout, const std::wstring& text,
                    size_t cursorU16, float width);
  struct KeptShift {
    unsigned long long buffer = 0;
    long long line = -1;
    float shift = 0;
  };
  std::map<unsigned long long, KeptShift> keptShifts_;  // 窓の番号ごと
  void drawShiftMark(float x, float y);
  // 本文の 1 行の横の送り（W-32）。利用者が横に送っていればその量、そうでなければカーソルのある行だけカーソルを追う
  struct LineView {
    float shift = 0;
    bool moreRight = false;  // 右に続きがある（右端に "$"）
  };
  LineView lineView(const view::WindowView& w, long long line, IDWriteTextLayout* layout, const std::wstring& text,
                    bool hasCursor, size_t cursorU16, float width);
  float gutterWidth(const view::WindowView& w) const;  // 行番号の欄の幅（W-32）
  void drawLineNumber(long long number, int digits, float x, float y, bool current);
  void drawWindow(const view::WindowView& w, const D2D1_RECT_F& r, float frameWidth, const Composition* comp, D2D1_RECT_F* caret);
  bool drawBox(wchar_t ch, float x, float y, float w, Rgba color);  // 端末の罫線を線で引く
  void drawCells(const view::WindowView& w, const D2D1_RECT_F& r, const Composition* comp, D2D1_RECT_F* caret);
  void drawMinibuffer(const view::FrameView& f, const D2D1_RECT_F& r, bool selected, const Composition* comp, D2D1_RECT_F* caret);
  void fill(const D2D1_RECT_F& r, Rgba c);
  std::vector<D2D1_RECT_F> windowRects(const view::FrameView& frame, float width, float height) const;
  void capture(Surface& s, const wchar_t* path);
};

}  // namespace nem::shell
