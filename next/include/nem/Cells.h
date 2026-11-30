// 画面の桁の計算（external/nem.mac/docs/spec/display.md。nem.mac の Display.swift の TextCells・LineLayout と同じ）。
// 論理行を、画面の表示行と桁に置く。描画・カーソル・マウス・上下の移動・スクロールは、すべてここの結果を使う（別々に数えない）。
// 文字の桁数はフォントや OS に聞かず、§1.1 の規則で決める。
#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "nem/Base.h"

namespace nem::core {

// 2 桁で見せるスカラーか（§1.1 の範囲と Emoji_Presentation〈Unicode 16〉。端末のエミュレータもこれを使う）
bool wideScalar(char32_t v);
// 端末の格子で 1 書記素が使うマスの数。エミュレータは結合文字でない字ごとにセルを作るので、2 セル以上の字が
// 1 つの書記素にまとまる物（ZWJ で繋いだ絵文字・国旗・インド系の結合子音）は、その全部の幅になる
int gridCells(std::wstring_view grapheme);
// 文章のバッファの 1 書記素の桁数（§1.1。タブは別に数える）
int cellWidth(std::wstring_view grapheme);

// 表の行（§6。見つけ方・割り方・幅・空ける位置を決める側が作る）
struct TableLine {
  std::map<Pos, int> padding;  // その位置（行の中の書記素）の字の前に空ける桁数。書記素の数の位置は行末の後ろ
  bool separator = false;      // 区切りの行（空けた桁を - で埋めて見せる）
  LineNo first = 0, last = 0;  // その表の行の範囲（両端を含む。§6.4 の横送り）
};

// 1 論理行を画面に置いた結果。位置は行の中の書記素（0 … size()）
struct LineLayout {
  std::vector<int> x;           // 字の左端の桁（その表示行の左端から。表の詰め物を含む）。大きさは size()+1（最後は行末）
  std::vector<int> widths;      // 字そのものの桁数（詰め物を含まない）。大きさは size()
  std::vector<Pos> rowStarts;   // 表示行ごとの最初の字の位置（昇順・先頭は 0）
  std::vector<std::pair<int, int>> fills;  // 詰め物を線で埋める桁の範囲 [from, to)（表の区切りの行。折り返さない行だけ）

  Pos size() const { return static_cast<Pos>(widths.size()); }
  int rowCount() const { return static_cast<int>(rowStarts.size()); }
  int rowOf(Pos i) const;
  Pos rowBegin(int r) const { return rowStarts[static_cast<std::size_t>(r)]; }
  Pos rowEnd(int r) const { return r + 1 < rowCount() ? rowStarts[static_cast<std::size_t>(r) + 1] : size(); }  // 字の範囲の終わり
  Pos lastPosition(int r) const;                // その表示行にポイントを置ける最後の位置（最後の表示行だけは行末も含む）
  Pos index(int r, long long column) const;     // 桁が column 以下の最後の位置（上下の移動・§4.1）
  Pos nearest(int r, double column) const;      // 桁（小数）にいちばん近い位置（マウス・§8。字の右半分なら次の位置）
  int endColumn() const { return x.empty() ? 0 : x.back(); }  // 行末の桁（折り返さない行の横幅）
};

// offsets: 書記素 i は text の [offsets[i], offsets[i+1])。大きさは書記素の数 + 1。
// wrapLimit: 中身の桁の上限（§2 の C − 1）。0 以下は折り返さない。table: 表の行の詰め物（無ければ nullptr）
LineLayout layoutLine(std::wstring_view text, const std::vector<std::uint32_t>& offsets, int tabWidth, int wrapLimit,
                      const TableLine* table = nullptr);
// 同じ置き方を l に書く（l の確保を使い回す）
void layoutLine(LineLayout& l, std::wstring_view text, const std::vector<std::uint32_t>& offsets, int tabWidth, int wrapLimit,
                const TableLine* table = nullptr);

}  // namespace nem::core
