// 罫線（U+2500〜257F）の線の位置の観測（display.md §11・§11.2）。窓も描画も使わない（nem::box::rects が返す矩形だけを見る）。
// build.ps1 -Target nem-box-test で作り、そのまま走らせる。出力は 1 字 1 行: "U+XXXX reach=<上右下左の 4 桁 0|1 か -> raster=<5 行を / で区切った 5 桁 0|1>"
//   reach: 腕の側の端（マスの縁）まで矩形が届くか（破線・丸い角は "-"）。raster: 中心から細線の太さの 1.5 倍ずつ（-3〜+3）の 5×5 の点が塗られるか（上の行から）。
#include <cstdio>

#include "nem/BoxDrawing.h"

int main() {
  using nem::box::Rect;
  const float W = 80.0f, light = 4.0f, cx = 40.0f, cy = 40.0f;
  const Rect cell{0, 0, W, W};
  for (char32_t cp = 0x2500; cp <= 0x257F; ++cp) {
    const auto g = nem::box::glyph(cp);
    if (!g) {
      std::printf("U+%04X reach=- raster=-\n", static_cast<unsigned>(cp));
      continue;
    }
    const auto rs = nem::box::rects(*g, cell, cx, cy, light);
    auto covered = [&](float px, float py) {
      for (const Rect& r : rs)
        if (r.x0 <= px && px <= r.x1 && r.y0 <= py && py <= r.y1) return true;
      return false;
    };
    char reach[5] = {'-', '-', '-', '-', 0};
    if (g->dashes == 0 && !g->round) {
      bool up = false, right = false, down = false, left = false;
      for (const Rect& r : rs) {
        up = up || r.y0 <= 0.001f;
        down = down || r.y1 >= W - 0.001f;
        left = left || r.x0 <= 0.001f;
        right = right || r.x1 >= W - 0.001f;
      }
      reach[0] = up ? '1' : '0';
      reach[1] = right ? '1' : '0';
      reach[2] = down ? '1' : '0';
      reach[3] = left ? '1' : '0';
    }
    std::printf("U+%04X reach=%s raster=", static_cast<unsigned>(cp), reach);
    for (int dy = -2; dy <= 2; ++dy) {
      for (int dx = -2; dx <= 2; ++dx) std::printf("%c", covered(cx + dx * 6.0f, cy + dy * 6.0f) ? '1' : '0');
      if (dy < 2) std::printf("/");
    }
    std::printf("\n");
  }
  return 0;
}
