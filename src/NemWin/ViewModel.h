// NemWin: 中核の窓（nem::Window・nem::Layout）から描画の形（Renderer の WindowView・LayoutNode）への変換。
//   窓・Direct2D に触らない純粋な計算（nem-selftest で検査する）。
//   中核の位置は書記素の単位・行番号は 1 始まり。描画が受けるのは UTF-16 のオフセット・読み飛ばす行の数（0 始まり）。
#pragma once

#include "NemCore/Frames.h"
#include "NemWin/Renderer.h"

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
WindowView makeWindowView(const nem::Window& window, bool selected);

} // namespace nem::win
