// 画面の表示行（external/nem.mac/docs/spec/display.md。nem.mac の Display.swift の WindowLines と同じ）。
// 描画・カーソル・マウス・上下の移動・スクロールは、すべて ScreenLines の結果を使う（桁の計算は Cells.h）。
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "nem/Cells.h"
#include "nem/core/Editor.h"

namespace nem::core {

// 行の中の書記素の位置 → UTF-16 の位置（大きさは書記素の数 + 1）
std::vector<std::uint32_t> graphemeOffsets(const Buffer& b, LineNo line);

bool bufferBool(Editor& ed, const Buffer& b, const std::wstring& name);
int lineNumberColumns(Editor& ed, const Buffer& b);  // 行番号の欄の桁数（出さないときは 0・§5）
bool truncatesLines(Editor& ed, const Buffer& b);     // 折り返さず横に送るか（端末もそう）

// 見える行の位置: 本文の行と、その行の何番目の表示行か
struct VisualRow {
  LineNo line = 0;
  int sub = 0;
  bool operator<(const VisualRow& o) const { return line != o.line ? line < o.line : sub < o.sub; }
  bool operator==(const VisualRow& o) const { return line == o.line && sub == o.sub; }
};

// これより長い行（書記素の数）は「とても長い行」: 置き方をバッファに覚え、写しと色付けは見える所だけにする
constexpr Pos kLongLine = 4096;

// 窓の中で行を置く（1 回の処理の中で使い回す）
class ScreenLines {
 public:
  // noWrap: 表示行でなく論理行で数える（line-move-visual が nil の上下の移動）
  ScreenLines(Editor& ed, const Window& w, Buffer& b, bool noWrap = false);

  int columns() const { return columns_; }       // 本文の幅 C（§2）
  int numberColumns() const { return numbers_; }  // 行番号の欄
  int tabWidth() const { return tab_; }
  bool truncated() const { return truncated_; }

  struct Placed {
    LineLayout layout;
    std::shared_ptr<const TableLine> table;  // 表の行
    std::vector<std::uint32_t> offsets;      // 端末のバッファでは空
  };
  const Placed& line(LineNo n);  // 返す参照はこの ScreenLines がある間有効

  VisualRow rowOf(Pos point);
  Pos start(VisualRow r);                           // 表示行の頭の本文の位置
  VisualRow moved(VisualRow from, long long delta);  // delta 本ずらす（本文の端で止まる）
  VisualRow top(const Window& w);                    // 窓の先頭の表示行
  void setTop(Window& w, VisualRow r);              // 窓の先頭を、その表示行の頭の位置の目印にする
  // この行を横にずらせるか（横スクロールの表示の全部の行と、折り返しの表示ではポイントのある表の行・§3・§6.4）
  bool scrollsHorizontally(LineNo n, LineNo pointLine);

 private:
  Editor& ed_;
  Buffer& b_;
  int columns_ = 80, numbers_ = 0, tab_ = 8;
  bool truncated_ = false, noWrap_ = false, terminal_ = false;
  std::map<LineNo, std::shared_ptr<const Placed>> cache_;
};

// 表示行の単位で delta 本スクロールする。ポイントが窓から出れば、端の表示行の頭の位置を返す（出なければ point）
Pos scrollRows(Editor& ed, Window& w, Buffer& b, Pos point, long long delta);
// 横に delta 桁ずらす（正で右の方を見せる）。ずらせない状態なら偽
bool scrollColumns(Editor& ed, Window& w, Buffer& b, Pos point, long long delta);

}  // namespace nem::core
