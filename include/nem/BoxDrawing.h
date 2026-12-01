// 罫線（U+2500〜257F）の形と線の位置（display.md §11。nem.mac の NemCore/BoxDrawing.swift と同じ）。
// 端末と文章のバッファが同じ物を描く。窓・描画の API に依存しない（塗るのと丸い角の曲線は表示の側）。
#pragma once
#include <optional>
#include <vector>

namespace nem::box {

struct Glyph {
  int up = 0, right = 0, down = 0, left = 0;  // 腕: 0 無し・1 細・2 太・3 二重
  int dashes = 0;                             // 破線の 1 マスの本数（0 なら実線）
  bool round = false;                         // 角を丸める（╭╮╯╰）
};

struct Rect {
  float x0, y0, x1, y1;  // 左・上・右・下
};

// 罫線でない字と斜線（╱╲╳。字形で出す）は nullopt
std::optional<Glyph> glyph(char32_t scalar);

// マス cell の中で、中心 (cx, cy) に引く線を、塗る矩形で返す（丸い角は表示の側が曲線で引く）。light は細い線の太さ。
// 二重線は中心から light × 1.5 ずつ離した 2 本。交点では、内側の線が交わらないように手前で止める
std::vector<Rect> rects(const Glyph& g, const Rect& cell, float cx, float cy, float light);

}  // namespace nem::box
