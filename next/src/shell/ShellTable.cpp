// Markdown の表の行をそろえて描く（decisions.md W-31。表示だけ。nem.mac の編集画面には無い）。
// 列の幅は表の全部の升を字幅で測った最大（全角・代わりのフォントもそのままそろう）。窓に入り切らなければ広い列から詰めて … で切る。
// 行の高さは普通の行と同じ（折り返さない）。区切りの行は横の罫線、本文の行は 1 つおきに薄い縞。
#include "ShellRender.h"

#include <algorithm>
#include <cmath>

namespace nem::shell {

namespace {

size_t u16At(const view::Line& line, Pos g) {
  if (g < 0) return 0;
  const size_t i = static_cast<size_t>(g);
  if (i < line.graphemeU16.size()) return std::min<size_t>(line.graphemeU16[i], line.text.size());
  return line.text.size();
}

float layoutWidth(IDWriteTextLayout* layout) {
  DWRITE_TEXT_METRICS m{};
  if (!layout || FAILED(layout->GetMetrics(&m))) return 0;
  return m.widthIncludingTrailingWhitespace;
}

float cellPad(const Metrics& m) { return std::round(m.charWidth * 0.75f); }

size_t columnCount(const view::TableBlock& b) {
  size_t n = b.aligns.size();
  for (const auto& r : b.rows) n = std::max(n, r.size());
  return n;
}

}  // namespace

void Renderer::forgetTables() {
  tables_.clear();
  cellWidths_.clear();
}

float Renderer::textWidth(const std::wstring& text, bool bold) {
  if (text.empty()) return 0;
  const std::wstring key = (bold ? L"B" : L"N") + text;
  const auto it = cellWidths_.find(key);
  if (it != cellWidths_.end()) return it->second;
  auto layout = makeLayout(text, false);
  if (layout && bold) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, {0, static_cast<UINT32>(text.size())});
  const float w = layoutWidth(layout.Get());
  if (cellWidths_.size() > 20000) cellWidths_.clear();
  cellWidths_.emplace(key, w);
  return w;
}

std::vector<float> Renderer::columnWidths(const std::shared_ptr<const view::TableBlock>& block, float available) {
  if (tables_.size() > 64) tables_.clear();
  TableColumns& c = tables_[block.get()];
  if (c.keep != block) {
    c.keep = block;
    c.natural.assign(columnCount(*block), metrics_.charWidth * 2);
    for (size_t r = 0; r < block->rows.size(); ++r) {
      if (r == 1) continue;
      for (size_t k = 0; k < block->rows[r].size(); ++k)
        c.natural[k] = std::max(c.natural[k], std::ceil(textWidth(block->rows[r][k], r == 0)) + 1);
    }
  }
  std::vector<float> widths = c.natural;
  const float overhead = static_cast<float>(widths.size()) * (cellPad(metrics_) * 2 + 1) + 1;
  const float budget = available - overhead;
  float sum = 0;
  for (float w : widths) sum += w;
  if (sum > budget && !widths.empty()) {
    // 狭い列はそのまま、広い列を同じ幅の上限に詰める
    std::vector<float> sorted = widths;
    std::sort(sorted.begin(), sorted.end());
    float rest = budget, cap = 0;
    for (size_t i = 0; i < sorted.size(); ++i) {
      const float share = rest / static_cast<float>(sorted.size() - i);
      if (sorted[i] > share) {
        cap = share;
        break;
      }
      rest -= sorted[i];
      cap = sorted[i];
    }
    cap = std::max(cap, metrics_.charWidth * 3);
    for (float& w : widths) w = std::min(w, std::floor(cap));
  }
  return widths;
}

ComPtr<IDWriteTextLayout> Renderer::cellLayout(const view::Line& line, const view::TableCellSpan& cell, bool header,
                                               view::Line* sub) {
  const size_t a = u16At(line, cell.start), b = u16At(line, cell.end);
  sub->text = line.text.substr(a, b > a ? b - a : 0);
  sub->graphemeU16.clear();
  for (Pos g = cell.start; g <= cell.end; ++g) sub->graphemeU16.push_back(static_cast<std::uint32_t>(u16At(line, g) - a));
  sub->faces.clear();
  for (const view::FaceSpan& s : line.faces) {
    view::FaceSpan part = s;
    part.start = std::max(s.start, cell.start) - cell.start;
    part.end = std::min(s.end, cell.end) - cell.start;
    if (part.end > part.start) sub->faces.push_back(part);
  }
  auto layout = makeLayout(sub->text, false);
  if (!layout) return layout;
  applyFaces(layout.Get(), *sub, 0, 0);
  if (header) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, {0, static_cast<UINT32>(sub->text.size())});
  return layout;
}

float Renderer::cellOffset(view::CellAlign align, float width, float columnWidth) const {
  const float space = std::max(0.0f, columnWidth - width);
  if (align == view::CellAlign::Right) return std::floor(space);
  if (align == view::CellAlign::Center) return std::floor(space / 2);
  return 0;
}

void Renderer::drawTableLine(const view::Line& line, float x, float y, float right) {
  const view::TableRow& t = *line.table;
  if (!t.block) return;
  const std::vector<float> widths = columnWidths(t.block, right - x);
  const float pad = cellPad(metrics_);
  const float lh = metrics_.lineHeight;
  float total = 1;
  for (float w : widths) total += w + pad * 2 + 1;
  Rgba rule = themeColor(L"tertiary");
  for (const view::FaceStyle& f : faces_)  // 罫線の色は顔 table の字の色（customize で変えられる）
    if (f.name == L"table") {
      rule = resolve(f.fg, false, rule);
      break;
    }
  const bool header = t.row == 0;
  const bool separator = t.row == 1;
  if (t.row >= 2 && (t.row - 2) % 2 == 1) fill({x, y, x + total, y + lh}, themeColor(L"code-bg"));
  if (header) fill({x, y, x + total, y + 1}, rule);
  if (t.row + 1 == static_cast<int>(t.block->rows.size())) fill({x, y + lh - 1, x + total, y + lh}, rule);
  if (separator) {
    const float mid = y + std::floor(lh / 2);
    fill({x, mid, x + total, mid + 1}, rule);
  }
  float bx = x;
  fill({bx, y, bx + 1, y + lh}, rule);
  for (size_t k = 0; k < widths.size(); ++k) {
    const float inner = bx + 1 + pad;
    if (!separator && k < t.cells.size() && t.cells[k].end > t.cells[k].start) {
      view::Line sub;
      auto layout = cellLayout(line, t.cells[k], header, &sub);
      if (layout) {
        const float tw = layoutWidth(layout.Get());
        const view::CellAlign align = k < t.block->aligns.size() ? t.block->aligns[k] : view::CellAlign::None;
        const float tx = inner + cellOffset(align, tw, widths[k]);
        if (tw > widths[k] + 0.5f) {
          layout->SetMaxWidth(widths[k]);
          const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
          ComPtr<IDWriteInlineObject> ellipsis;
          if (SUCCEEDED(dwrite_->CreateEllipsisTrimmingSign(layout.Get(), &ellipsis))) layout->SetTrimming(&trimming, ellipsis.Get());
        }
        dc_->PushAxisAlignedClip(D2D1::RectF(inner, y, inner + widths[k] + pad / 2, y + lh), D2D1_ANTIALIAS_MODE_ALIASED);
        for (const view::FaceSpan& s : sub.faces) {  // 顔の背景（行内のコードなど）
          if (s.face >= faces_.size()) continue;
          const view::FaceStyle& f = faces_[s.face];
          if (f.bg.kind == view::Color::Kind::Default && !f.inverse) continue;
          const Rgba bg = f.inverse ? resolve(f.fg, f.bold, foreground()) : resolve(f.bg, false, background());
          float x0 = 0, x1 = 0, hy = 0;
          DWRITE_HIT_TEST_METRICS hm{};
          layout->HitTestTextPosition(static_cast<UINT32>(u16At(sub, s.start)), FALSE, &x0, &hy, &hm);
          layout->HitTestTextPosition(static_cast<UINT32>(u16At(sub, s.end)), FALSE, &x1, &hy, &hm);
          fill({tx + x0, y + 1, tx + x1, y + lh - 1}, bg);
        }
        dc_->DrawTextLayout({tx, y}, layout.Get(), brush(foreground()), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        dc_->PopAxisAlignedClip();
      }
    }
    bx += widths[k] + pad * 2 + 1;
    fill({bx, y, bx + 1, y + lh}, rule);
  }
}

// そろえて描いた行を押した位置 → 行の中の書記素の位置（lx は本文の左端からの DIP）
Pos Renderer::tableHit(const view::Line& line, float lx, float available) {
  const view::TableRow& t = *line.table;
  const Pos end = line.graphemeU16.empty() ? 0 : static_cast<Pos>(line.graphemeU16.size()) - 1;
  if (!t.block || t.row == 1) return 0;
  const std::vector<float> widths = columnWidths(t.block, available);
  const float pad = cellPad(metrics_);
  float bx = 0;
  for (size_t k = 0; k < widths.size() && k < t.cells.size(); ++k) {
    const float next = bx + widths[k] + pad * 2 + 1;
    if (lx < next) {
      view::Line sub;
      auto layout = cellLayout(line, t.cells[k], t.row == 0, &sub);
      if (!layout) return t.cells[k].start;
      const view::CellAlign align = k < t.block->aligns.size() ? t.block->aligns[k] : view::CellAlign::None;
      const float tx = bx + 1 + pad + cellOffset(align, layoutWidth(layout.Get()), widths[k]);
      BOOL trailing = FALSE, inside = FALSE;
      DWRITE_HIT_TEST_METRICS hm{};
      layout->HitTestPoint(std::max(0.0f, lx - tx), metrics_.lineHeight / 2, &trailing, &inside, &hm);
      const size_t u16 = hm.textPosition + (trailing ? hm.length : 0);
      const auto it = std::lower_bound(sub.graphemeU16.begin(), sub.graphemeU16.end(), static_cast<std::uint32_t>(u16));
      const Pos local = static_cast<Pos>(it - sub.graphemeU16.begin());
      return std::min(t.cells[k].start + local, t.cells[k].end);
    }
    bx = next;
  }
  return end;
}

}  // namespace nem::shell
