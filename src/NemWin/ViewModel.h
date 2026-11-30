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

namespace nem::win {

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

} // namespace nem::win
