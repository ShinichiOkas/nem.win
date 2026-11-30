// NemWin: 中核の窓（nem::Window・nem::Layout）から描画の形（Renderer の WindowView・LayoutNode）への変換。
//   窓・Direct2D に触らない純粋な計算（nem-selftest で検査する）。
//   中核の位置は書記素の単位・行番号は 1 始まり。描画が受けるのは UTF-16 のオフセット・読み飛ばす行の数（0 始まり）。
#pragma once

#include "NemCore/Coding.h"
#include "NemCore/Frames.h"
#include "NemWin/Renderer.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace nem { class Editor; class OptionRegistry; }

namespace nem::win {

// 設定の font-size（ポイント）・font-family を Renderer に当てる。変わったら true。窓ごとの Renderer に、描画の前に呼ぶ
//   （set-option・customize・custom.json・init.js のどの経路の値もここで効く）。1 ポイントは 96/72 DIP。0 以下は既定の 13。
bool applyFontOptions(Renderer& renderer, const nem::OptionRegistry& options);
// そのバッファでの tab-width（1 以上。描画とマウスが同じ値を使う）。
int tabWidthOf(const nem::OptionRegistry& options, const nem::Buffer& buffer);

// 中核の Layout（木）を LayoutNode に写す。葉は order（frame.windows() の順）の添字。
LayoutNode toLayoutNode(const nem::Layout& layout, const std::vector<nem::Window*>& order);

// 描画の前: 各窓に見える行数（モードラインの 1 行を除く）・桁数を入れ、ポイントが見えるように先頭行を合わせる
//   （nem.mac の FrameView.drawWindow と同じ順。C-l の recenterRequested もここで効く）。
//   格子は paint と同じもの（下の 1 行はミニバッファ）。どれかの窓の大きさが替わったら true（端末の大きさを追従させる）。
bool syncWindowGeometry(nem::Frame& frame, const GridSize& grid);

// 1 窓の buffer・point・topLine・selected・リージョンを組む（modeline・lineStyles は組まない）。
//   リージョンは選んでいる窓にだけ出す（nem.mac と同じ。Emacs の highlight-nonselected-windows の既定）。
//   match は isearch・query-replace のいまの一致（書記素の位置の [begin, end)）。選んでいる窓にだけ出す。
using GraphemeRange = std::pair<long long, long long>;
WindowView makeWindowView(const nem::Window& window, bool selected, const std::optional<GraphemeRange>& match = std::nullopt);

// モードラインの文字列（nem.mac FrameView.drawWindow と同じ形）:
//   " <文字コード><改行><状態>  <名前>    <位置>  L<行>  C<桁>    (<モード>)"
//   文字コードは UTF-8 が U・CP932 が S、改行は LF が ":"・CRLF が "\"。状態は -- ／ **（変更あり）、読み取り専用は %% ／ %*。
//   端末のバッファは仕組みとして読み取り専用にしているだけなので %% にしない。位置は All／Top／Bot／割合。
//   window.visibleLines を使うので syncWindowGeometry の後に呼ぶ。
std::wstring modeLineText(const nem::Window& window, const nem::FileCoding& coding, bool readOnly, bool terminal,
                          const std::wstring& modeName);

// 下の 1 行（ミニバッファ）を窓の幅（columns 桁）に収めた形。
struct MinibufferLine {
    std::wstring text;   // 画面に出す文字列（columns 桁に収まる）
    size_t cursor = 0;   // text の中のカーソルの位置（UTF-16）
    // 画面の位置を入力の位置へ戻すため（マウス）: text の inputStart から後ろが、入力の inputSkipped から後ろ。
    size_t inputStart = 0;   // text の中で、見えている入力の始まる位置（問い・"$" の後ろ）
    size_t inputSkipped = 0; // 左へ送って隠れている入力の長さ（UTF-16）
};
// ミニバッファの入力を 1 行に出す形にする（UTF-16 の長さは変えないので、カーソルの位置はそのまま使える）。
//   改行は ↵。伏せ字（API キーなど）は全部 *。
std::wstring minibufferDisplay(const std::wstring& input, bool secret);
// 「問い + 入力 + 一時の注記（ [No match] など）」の 1 行を、打っている所が必ず見えるように横へ送る。
//   inputCursor は input の中のカーソル（UTF-16）。composition は IME の未確定文字列（カーソルの位置に重ねて出すので、その幅も空ける）。
//   収まればそのまま。はみ出すなら入力の頭の側を削って左端に "$" を出し、カーソルと後ろの注記が見える量だけ送る。
//   問いが窓の幅の半分までなら問いは残して入力だけを送る。長ければ問いごと送る。
//   （nem.mac のミニバッファは送らず右で切れる。送るのは nem.win の振る舞い。エコー領域は nem.mac と同じく送らず右で切る）
MinibufferLine fitMinibuffer(const std::wstring& prompt, const std::wstring& input, size_t inputCursor,
                             const std::wstring& note, const std::wstring& composition, int columns);
// 開いているミニバッファの 1 行（開いていることは呼ぶ側が確かめる）。描画とマウスが同じ形を使う。
//   composition は IME の未確定文字列（ミニバッファの窓を選んでいる間だけ幅を空ける）。
MinibufferLine coreMinibufferLine(const nem::Editor& editor, const std::wstring& composition, int columns);

// ---- マウス: 画面の点 → 場所・位置（窓に触らない純粋な計算。描画と同じ格子の計算を使う） ----

// 点が指す所。
struct PointerHit {
    enum class Area { None, Text, Modeline, Minibuffer };
    Area area = Area::None;
    int windowIndex = -1;   // Text・Modeline: frame.windows() の添字
    int windowColumns = 0;  // Text・Modeline: その窓の幅（桁）
    int row = 0;            // Text: 窓の本文の中の画面の行（0 始まり）。Modeline: 本文の最後の行
    double column = 0;      // Text・Modeline: 窓の左端からの桁（小数）。Minibuffer: 下の 1 行の左端からの桁
};
// x・y はクライアント座標の物理画素、cellWidth・cellHeight は 1 桁・1 行の物理画素（DPI を掛けた値）。
//   下の 1 行とその下の余りはミニバッファ。右端の窓は右の余りも含む。左右の窓の間の区切りの桁はどの窓でもない。
PointerHit hitFrame(const LayoutNode& root, const GridSize& grid, double cellWidth, double cellHeight, int x, int y);

// 窓の本文の画面の行（0 始まり）・桁（小数）が指すバッファの位置（書記素）。Renderer::drawWindow と同じ数え方:
//   先頭行は startLine、桁は Grid::columnOf、ポイントのある行だけ lineScrollColumns ぶん左へ送ってある。
//   字の左半分はその字の前、右半分は後ろ（nem.mac の CTLineGetStringIndexForPosition と同じ）。cellGrid（端末）は
//   指した桁の字そのもの（nem.mac はマス目の桁で数える）。行末より右は行末、最後の行より下は最後の行。
long long positionAtCell(const nem::Window& window, int windowColumns, int row, double column, bool cellGrid, int tabWidth = 8);

// 下の 1 行の桁（小数）が指す、ミニバッファの入力の位置（UTF-16）。問いと "$" の上は見えている入力の頭、
//   入力より右（注記の上も）は入力の末尾より先へは行かない。
size_t minibufferInputOffsetAt(const MinibufferLine& line, double column, size_t inputLength);

// ホイールの回転（WM_MOUSEWHEEL の delta。手前から奥が正）をまとめて、送る行数（下へが正）にする。端数は持ち越す
//   （細かい delta を送るタッチパッド・高精度ホイール）。linesPerNotch は OS の設定（SPI_GETWHEELSCROLLLINES）。
//   WHEEL_PAGESCROLL（UINT_MAX）なら 1 目盛りで pageLines 行。0 は送らない。
struct WheelAccumulator {
    double remainder = 0;
    long long add(int delta, unsigned linesPerNotch, long long pageLines);
};

} // namespace nem::win
