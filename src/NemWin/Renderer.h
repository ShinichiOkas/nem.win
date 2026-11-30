// NemWin: Direct2D + DirectWrite の等幅格子の描画。
//   複数の窓（木の配置を画素に写す）・各窓のモードライン・下 1 行のミニバッファ・カーソル・顔（色・bold・italic・underline・背景の重ね）。
//   見えている行だけ描き、再描画の依頼は 1 コマ（16 ms）に束ねる。
//
// main.cpp を Renderer に差し替える手順（main.cpp は別の役が触っているのでここに書くだけ）:
//   1. App の d2dFactory/dwriteFactory/textFormat/target/brush/cellW/cellH と CreateTextFormat/CreateDeviceIndependent/
//      CreateDeviceResources/DiscardDeviceResources/DrawLine/Paint を消し、App に `nem::win::Renderer renderer;` と `nem::win::Theme theme;` を持たせる。
//   2. wWinMain で `app.theme = nem::win::Theme::fromSystem(); app.renderer.init(app.theme, fontSize)`、WM_PAINT で
//      `app.renderer.paint(hwnd, frameModel)`（frameModel は Buffer・ミニバッファ・echo から nem::win::FrameModel を組む）、WM_SIZE で `app.renderer.resize(w, h)`。
//   3. InvalidateRect の代わりに `app.renderer.requestRedraw(hwnd)`、WM_TIMER(kRedrawTimerId) で `app.renderer.onRedrawTimer(hwnd)`、
//      WM_DPICHANGED は Dpi.h の `nem::win::onDpiChanged(hwnd, wParam, lParam, app.renderer)`。
//
// NemCore に Window／StyleTable／Faces の API がまだ無いので、ここで仮のインターフェース（ColorRef・Face・FaceTable・WindowView・LayoutNode・FrameModel）を切る。
// 中核に API が入ったら、FrameModel を組む側（main.cpp）で NemCore の値をこの形に写す。描画の中身はこの型だけを見る。
#pragma once

#include "Theme.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nem { class Buffer; }

namespace nem::win {

// ---- 顔（options-modes.md §3.6。NemCore の StyleTable／Faces ができるまでの仮の形） ----

// 顔の見た目。色は ColorRef（Theme.h）。
struct Face {
    ColorRef fg;
    ColorRef bg;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strike = false;
    bool dim = false;       // 薄い（端末の SGR 2・faint）。前景のアルファを落として描く（Renderer::drawText）
    bool isDefault() const { return fg.kind == ColorRef::Kind::None && bg.kind == ColorRef::Kind::None && !bold && !italic && !underline && !strike && !dim; }
};

// 顔の表（名前 → 顔）。組み込みの既定の顔（generated/modes.md「既定の顔」の名前）を持つ。
class FaceTable {
public:
    FaceTable();                                   // 組み込みの既定の顔を入れる
    const Face* find(std::wstring_view name) const; // 無ければ nullptr（登録されていない顔で塗った文字は既定の見た目）
    void set(std::wstring name, Face face);         // 全部を置き換える（足し合わせない）
    std::vector<std::wstring> names() const;

    // 1 文字の見た目: 顔を重ねる。bg は後の顔があれば置き換え、fg は前の顔が既定なら後の顔のものを使う（§3.5 の重ね方）。
    static Face overlay(const Face& under, const Face& over);

private:
    std::map<std::wstring, Face, std::less<>> faces_;
};

// 行の中の「同じ顔の区間」。StyleTable の番号 → 顔は、FrameModel を組む側で名前に直して渡す。
struct StyleRun {
    size_t start = 0;   // 行の中の UTF-16 の位置
    size_t length = 0;  // UTF-16 の長さ
    Face face;          // 重ねた結果の顔（複数の顔はここに来る前に FaceTable::overlay で畳む）
};

// ---- 格子（等幅。1 セル＝半角 1 桁・全角は 2 桁） ----

class Grid {
public:
    // 1 コードポイントの幅（桁）。East Asian Width の W・F は 2、結合文字（Mn/Me）・ZWJ・異体字選択子は 0、それ以外は 1。
    // 範囲表は自前（外部依存ゼロ。ICU 版は W-13 で OS の icu.dll に替える余地を残す。要確認）。
    static int charWidth(char32_t cp);
    // UTF-16 文字列の幅（桁）。サロゲートペアは 1 コードポイントにまとめる。TAB は次の tabWidth の倍数まで。
    static int textWidth(std::wstring_view s, int tabWidth = 8);
    // s の中の 1 コードポイント cp（next はその直後の UTF-16 の位置）が占める桁。VS16 の付く記号は 2。
    static int cellsAt(std::wstring_view s, size_t next, char32_t cp);
    // UTF-16 の位置 pos までの桁。
    static int columnOf(std::wstring_view s, size_t pos, int tabWidth = 8);

    float cellW = 8.0f;   // 1 桁の幅（画素・DIP）
    float cellH = 20.0f;  // 1 行の高さ
    float columnX(int col) const { return col * cellW; }
    float rowY(int row) const { return row * cellH; }
    int colsFor(float width) const { return cellW > 0 ? static_cast<int>(width / cellW) : 0; }
    int rowsFor(float height) const { return cellH > 0 ? static_cast<int>(height / cellH) : 0; }
};

// ---- 窓の配置（concepts.md §7。木: 葉が窓、節が stacked／sideBySide。大きさは子の数で等分） ----

struct LayoutNode {
    enum class Kind { Leaf, Stacked, SideBySide };
    Kind kind = Kind::Leaf;
    int windowIndex = -1;            // Leaf のとき FrameModel::windows の添字
    std::vector<LayoutNode> children;

    static LayoutNode leaf(int index) { LayoutNode n; n.kind = Kind::Leaf; n.windowIndex = index; return n; }
    static LayoutNode split(Kind kind, LayoutNode a, LayoutNode b) {
        LayoutNode n; n.kind = kind; n.children.push_back(std::move(a)); n.children.push_back(std::move(b)); return n;
    }
};

// 1 窓の表示に要るもの（NemCore の Window の仮の写し）。
struct WindowView {
    const nem::Buffer* buffer = nullptr;
    size_t point = 0;          // UTF-16 の位置（窓ごとのポイント）
    size_t topLine = 0;        // 表示の先頭行
    std::wstring modeline;     // モードラインの文字列（組む側が作る。空なら Renderer が `-UUU:----F1  名前` の形を作る）
    std::vector<std::vector<StyleRun>> lineStyles; // 行ごとの顔の区間（topLine からの相対。無ければ既定の見た目）
    bool selected = false;
    int tabWidth = 8;          // このバッファの tab-width
    // IME の未確定文字列（本文に打っている間。カーソル位置に下線で重ねる）。ミニバッファの分は FrameModel の composition。
    std::wstring composition;
    size_t compositionCaret = 0;
    // リージョン（ポイントとマークの間）。regionActive が真のときだけ Theme::region() の色で塗る。位置は UTF-16 のオフセット。
    bool regionActive = false;
    size_t regionStart = 0;
    size_t regionEnd = 0;
    // isearch・query-replace のいまの一致。Theme::match() の色で塗る（リージョンより上）。位置は UTF-16 のオフセット。
    bool matchActive = false;
    size_t matchStart = 0;
    size_t matchEnd = 0;
};

// 窓の画素の矩形（桁・行の単位）。layout() の結果。
struct WindowRect {
    int windowIndex = -1;
    int col = 0, row = 0, cols = 0, rows = 0;   // rows はモードラインを含む（最後の 1 行がモードライン）
};

// 1 コマの描画に要る全部。
struct FrameModel {
    LayoutNode root = LayoutNode::leaf(0);
    std::vector<WindowView> windows;
    std::wstring minibuffer;             // 下 1 行の文字列（プロンプトを含む）。アクティブでなければエコー領域の文字列
    bool minibufferActive = false;
    size_t minibufferCursor = 0;         // minibuffer の中のカーソル位置（UTF-16）
    std::wstring composition;            // IME の未確定文字列（カーソル位置に下線で出す）
    size_t compositionCaret = 0;         // 未確定文字列の中のキャレット
    const FaceTable* faces = nullptr;    // 無ければ Renderer の既定の表
};

// 木を桁・行の矩形に写す（純粋な計算。窓無しで検査できる）。
std::vector<WindowRect> layoutWindows(const LayoutNode& root, int cols, int rows);

// 長い行の横の送り（桁）。ポイントの行だけに使う（Emacs の auto-hscroll-mode 'current-line と同じ考え。折り返しは持たない）。
//   pointColumn が窓の幅に収まれば 0。はみ出すならポイントが窓の中央に来るまで送る。
int lineScrollColumns(int pointColumn, int windowColumns);

// ---- 描画の本体 ----

// 窓の中の格子の大きさ（桁・行。行は最後のミニバッファの 1 行を含む）。
struct GridSize {
    int cols = 1;
    int rows = 2;
};

constexpr UINT_PTR kRedrawTimerId = 0x4E45; // 'NE'
constexpr UINT kRedrawIntervalMs = 16;

class Renderer {
public:
    Renderer();
    ~Renderer();

    // DirectWrite／Direct2D のファクトリと文字の書式を作る。fontFamily が空なら Cascadia Mono、日本語の代替は BIZ UDGothic（decisions.md）。
    bool init(const Theme& theme, float fontSize = 16.0f, std::wstring fontFamily = L"");
    void setTheme(const Theme& theme);            // テーマが替わったら呼ぶ（ブラシを作り直す）
    bool setFont(float fontSize, const std::wstring& fontFamily); // 文字の大きさ（DIP）と名前を替える（変わったら格子を再計算して true）
    void setDpi(float dpi);                       // Direct2D の DPI（Per-Monitor V2。既定 96）

    // 窓（フレーム）ごとの面・DPI・カーソルの矩形を切り替える。書体・色・格子はすべての窓で共有する。
    //   resize・setDpi・cellPixels・caretRect は直前に bind した窓のもの（paint・renderToPng は自分で bind する）。
    void bind(HWND hwnd);
    void release(HWND hwnd);                      // 窓を壊すとき
    void resize(UINT width, UINT height);         // WM_SIZE
    void paint(HWND hwnd, const FrameModel& model); // WM_PAINT の中で呼ぶ（BeginPaint/EndPaint は呼ぶ側）
    // 撮影（scripts/snapshot.ps1）用: 同じコマを画面に依らず窓の大きさの PNG に描く。画面が消えている・窓が隠れていると
    //   窓の面は更新されず、窓を写しても白いままになる。タイトルバーは写らない。
    bool renderToPng(HWND hwnd, const FrameModel& model, const std::wstring& path);

    // 再描画の依頼の束ね: 何度呼んでも 1 コマ（16 ms）に 1 回の InvalidateRect になる。
    void requestRedraw(HWND hwnd);
    void onRedrawTimer(HWND hwnd);                // WM_TIMER(kRedrawTimerId)

    const Grid& grid() const { return grid_; }
    // クライアント領域に入る格子の大きさ（paint と、描画の前に各窓の行数・桁数を決める側が同じ式を使う）。
    GridSize gridSize(HWND hwnd) const;
    // 1 桁の幅と 1 行の高さ（物理画素。描画は DIP なので DPI を掛ける）。マウスの座標を格子に戻すのに使う。
    std::pair<double, double> cellPixels() const {
        return { grid_.cellW * dpi_ / 96.0, grid_.cellH * dpi_ / 96.0 };
    }
    float fontSize() const { return fontSize_; }

    // カーソル（選んでいる窓のポイント）の画素の矩形。TSF の GetTextExt・候補窓の位置に使う。paint の後に有効。
    std::optional<RECT> caretRect() const { return caretRect_; }

    // 計測のときだけ調べる: 直前の paint の後に Direct2D が窓を「隠れている」と答えたか（隠れていれば描画は省かれる）。
    bool lastPaintOccluded() const { return lastPaintOccluded_; }

private:
    bool createTextFormats();
    bool createDeviceResources(HWND hwnd);
    void discardDeviceResources();
    void measureGrid();
    void drawFrame(const FrameModel& model, const GridSize& size); // target_ へ 1 コマ描く（BeginDraw/EndDraw は呼ぶ側）
    ID2D1SolidColorBrush* brush(const D2D1_COLOR_F& color);
    void drawText(std::wstring_view text, int col, int row, const Face& face, const D2D1_COLOR_F& defaultFg);
    void drawWindow(const WindowView& view, const WindowRect& rect, const FaceTable& faces);
    void drawModeline(const WindowView& view, const WindowRect& rect);
    void drawCells(std::wstring_view text, int row, int cols, const Face& face, const D2D1_COLOR_F& defaultFg);
    void drawMinibuffer(const FrameModel& model, int row, int cols);
    // IME の未確定文字列を桁・行の位置に重ねる（下線つき）。キャレットの線を引き、候補窓の位置（caretRect_）をそこにする。
    void drawComposition(const std::wstring& composition, size_t caret, int col, int row);

    Microsoft::WRL::ComPtr<ID2D1Factory> d2d_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> formatNormal_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> formatBold_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> formatItalic_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> formatBoldItalic_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> hwndTarget_; // 窓の面
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target_;         // いま描いている面（ふだんは窓の面。renderToPng の間だけ画面外）
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> solid_;   // 1 本のブラシの色を替えて使う
    Theme theme_;
    FaceTable defaultFaces_;
    Grid grid_;
    float fontSize_ = 16.0f;
    float dpi_ = 96.0f;
    std::wstring fontFamily_;
    UINT width_ = 0, height_ = 0;
    bool redrawPending_ = false;
    bool lastPaintOccluded_ = false;
    std::optional<RECT> caretRect_;
    // bind していない窓の面の控え
    struct Surface {
        Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> hwndTarget;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> solid;
        float dpi = 96.0f;
        std::optional<RECT> caret;
    };
    std::map<HWND, Surface> parked_;
    HWND bound_ = nullptr;
};

} // namespace nem::win
