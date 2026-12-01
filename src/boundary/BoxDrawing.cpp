// 罫線の形の表は Unicode の文字の名前（BOX DRAWINGS …）のとおり。nem.mac の NemCore/BoxDrawing.swift の表と同じ並び。
#include "nem/BoxDrawing.h"

#include <algorithm>
#include <cstring>

namespace nem::box {

namespace {
// 上・右・下・左の順の 4 桁。続く "d3" は破線の本数、"r" は丸い角
const char* const kTable[0x80] = {
    "0101", "0202", "1010", "2020", "0101d3", "0202d3", "1010d3", "2020d3",  // 2500
    "0101d4", "0202d4", "1010d4", "2020d4", "0110", "0210", "0120", "0220",  // 2508
    "0011", "0012", "0021", "0022", "1100", "1200", "2100", "2200",          // 2510
    "1001", "1002", "2001", "2002", "1110", "1210", "2110", "1120",          // 2518
    "2120", "2210", "1220", "2220", "1011", "1012", "2011", "1021",          // 2520
    "2021", "2012", "1022", "2022", "0111", "0112", "0211", "0212",          // 2528
    "0121", "0122", "0221", "0222", "1101", "1102", "1201", "1202",          // 2530
    "2101", "2102", "2201", "2202", "1111", "1112", "1211", "1212",          // 2538
    "2111", "1121", "2121", "2112", "2211", "1122", "1221", "2212",          // 2540
    "1222", "2122", "2221", "2222", "0101d2", "0202d2", "1010d2", "2020d2",  // 2548
    "0303", "3030", "0310", "0130", "0330", "0013", "0031", "0033",          // 2550
    "1300", "3100", "3300", "1003", "3001", "3003", "1310", "3130",          // 2558
    "3330", "1013", "3031", "3033", "0313", "0131", "0333", "1303",          // 2560
    "3101", "3303", "1313", "3131", "3333", "0110r", "0011r", "1001r",       // 2568
    "1100r", "", "", "", "0001", "1000", "0100", "0010",                     // 2570
    "0002", "2000", "0200", "0020", "0201", "1020", "0102", "2010",          // 2578
};
}  // namespace

std::optional<Glyph> glyph(char32_t scalar) {
  if (scalar < 0x2500 || scalar > 0x257F) return std::nullopt;
  const char* s = kTable[scalar - 0x2500];
  const size_t n = std::strlen(s);
  if (n < 4) return std::nullopt;
  auto digit = [s](int i) { return s[i] - '0'; };
  return Glyph{digit(0), digit(1), digit(2), digit(3), n == 6 ? digit(5) : 0, n == 5};
}

std::vector<Rect> rects(const Glyph& g, const Rect& cell, float cx, float cy, float light) {
  const float o = light * 1.5f;
  auto thick = [light](int w) { return w == 2 ? light * 2 : light; };
  std::vector<Rect> out;

  if (g.dashes > 0) {
    const bool horizontal = g.left > 0;
    const int w = horizontal ? g.left : g.up;
    const float length = horizontal ? cell.x1 - cell.x0 : cell.y1 - cell.y0;
    const float period = length / static_cast<float>(g.dashes);
    const float gap = std::min(period / 2, std::max(light, period * 0.3f));
    for (int i = 0; i < g.dashes; ++i) {
      const float at = static_cast<float>(i) * period + gap / 2;
      if (horizontal) out.push_back({cell.x0 + at, cy - thick(w) / 2, cell.x0 + at + period - gap, cy + thick(w) / 2});
      else out.push_back({cx - thick(w) / 2, cell.y0 + at, cx + thick(w) / 2, cell.y0 + at + period - gap});
    }
    return out;
  }

  // 腕を 1 本。sign は中心から端への向き。perpA は座標の小さい側（上か左）、perpB は大きい側の直交する腕
  auto arm = [&](int w, bool horizontal, float sign, int opposite, int perpA, int perpB) {
    if (w <= 0) return;
    const float along = horizontal ? cx : cy;
    const float across = horizontal ? cy : cx;
    const float edge = horizontal ? (sign > 0 ? cell.x1 : cell.x0) : (sign > 0 ? cell.y1 : cell.y0);
    // 中心から stop だけ端へ寄った所から端まで。join は角を埋めるために手前へ延ばす長さ
    auto line = [&](float offset, float t, float stop, float join) {
      const float inner = along + sign * (stop - join);
      const float lo = std::min(inner, edge), hi = std::max(inner, edge), side = across + offset - t / 2;
      if (horizontal) out.push_back({lo, side, hi, side + t});
      else out.push_back({side, lo, side + t, hi});
    };
    if (w == 3) {
      for (const float s : {-1.0f, 1.0f}) {
        const int nearArm = s < 0 ? perpA : perpB, farArm = s < 0 ? perpB : perpA;
        // 同じ側に二重の腕があれば手前の線で折れる。反対側だけなら、通り抜けないときは奥の線まで回り込む
        const float stop = nearArm == 3 ? o : (farArm == 3 ? (opposite == 3 ? 0 : -o) : 0);
        line(s * o, light, stop, light / 2);
      }
    } else if (perpA == 3 || perpB == 3) {
      // 二重線に突き当たる細い線: 通り抜けるなら中心まで。T の字は手前の線で、角は奥の線で止める
      const float stop = opposite > 0 ? 0 : (perpA == 3 && perpB == 3 ? o : -o);
      line(0, thick(w), stop, light / 2);
    } else {
      const int cross = std::max(perpA, perpB);
      line(0, thick(w), 0, cross > 0 ? thick(cross) / 2 : 0);
    }
  };
  arm(g.up, false, -1, g.down, g.left, g.right);
  arm(g.down, false, 1, g.up, g.left, g.right);
  arm(g.left, true, -1, g.right, g.up, g.down);
  arm(g.right, true, 1, g.left, g.up, g.down);
  return out;
}

}  // namespace nem::box
