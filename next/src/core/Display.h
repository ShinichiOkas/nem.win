// 長い行の折り返し（W-32）。見える行の切れ目は中核が桁（'M' の幅の個数）で決める（端末で表せる形）。
// 画素への置き方は Shell。ここは Win32 の窓・描画に依存しない。
#pragma once
#include <string>
#include <vector>

#include "nem/core/Editor.h"

namespace nem::core {

// 行の中の書記素の位置 → UTF-16 の位置（大きさは書記素の数 + 1）
std::vector<std::uint32_t> graphemeOffsets(const Buffer& b, LineNo line);

// 1 行の見える行ごとの始まり（書記素の位置。最初は 0）。columns が 0 以下なら折り返さない（{0}）
std::vector<Pos> wrapStarts(const std::wstring& text, const std::vector<std::uint32_t>& offsets, int columns, int tabWidth,
                            float wideColumns);
std::vector<Pos> wrapStarts(const Buffer& b, LineNo line, const Window& w);

// 見える行の位置: 本文の行と、その行の何番目の見える行か
struct VisualRow {
  LineNo line = 0;
  int sub = 0;
  bool operator<(const VisualRow& o) const { return line != o.line ? line < o.line : sub < o.sub; }
};
int subOfColumn(const std::vector<Pos>& starts, Pos column);
VisualRow rowOfPoint(const Buffer& b, Pos point, const Window& w);
// delta 行ぶん下（負は上）へ。本文の端で止まる
VisualRow moveRows(const Buffer& b, VisualRow from, long long delta, const Window& w);
// 窓の先頭の見える行（w.top が他の所で書き換えられていれば、その行の頭）
VisualRow windowTopRow(const Window& w);
void setWindowTopRow(Window& w, VisualRow row);
// 折り返している窓で、先頭の行を delta 行ぶん動かし、ポイントを見える範囲に寄せた位置を返す
Pos scrollWrapped(const Buffer& b, Window& w, Pos point, long long delta);
// 行の表示の桁数（横送りの上限に使う）
long long displayColumns(const std::wstring& text, int tabWidth);

}  // namespace nem::core
