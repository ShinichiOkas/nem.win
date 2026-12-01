// 表（| で区切る Markdown の表）の桁揃え（external/nem.mac/docs/spec/display.md §6。nem.mac の Tables.swift と同じ）。
// ファイルは書き換えず、画面に置くときに足りない桁を空けるだけ。どのモードで揃えるかは色付けの規則の alignTables で宣言する（AD-5）。
// 詰め物を入れた桁の計算は Cells.h の layoutLine（描画・カーソル・マウス・上下の移動が同じ結果を使う）。
#pragma once
#include <memory>

#include "nem/Cells.h"
#include "nem/core/Editor.h"

namespace nem::core {

// 行 n が表の中なら、その置き方。表でない・揃えないモード・端末・ミニバッファは nullptr。
// 本文かモードか規則が変わるまで、同じ行には同じものを返す。
std::shared_ptr<const TableLine> tableLine(Editor& ed, Buffer& b, LineNo n);

}  // namespace nem::core
