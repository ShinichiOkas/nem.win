// Markdown の表の行を、列の位置をそろえて描く（decisions.md W-31。表示だけ。docs/proposal-markdown-table.md）。
// 端末（文字の格子）で表せる物だけ: 1 桁は 'M' の幅・全角は 2 桁。縦の区切りは本文の | をそのまま、区切りの行は本文の - と : を
// 列の幅まで - で伸ばし、足りない分は空白（寄せも空白の入れ方）。色は今の顔だけ。| は桁の位置に固定するので、字形の幅が違ってもずれない。
// 窓より広い表は切り詰めない（ほかの長い行と同じに、横に送り、続きがある側に "$"）。折り返す窓では中核が表の行にしない。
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

Pos graphemeOfU16(const view::Line& line, size_t u16) {
  const auto it = std::lower_bound(line.graphemeU16.begin(), line.graphemeU16.end(), static_cast<std::uint32_t>(u16));
  return static_cast<Pos>(it - line.graphemeU16.begin());
}

// 見せる物 1 つ: 桁の位置と、元の行の書記素（クリックの位置と顔）
struct Piece {
  int column = 0, columns = 1;
  Pos source = 0;
  wchar_t made = 0;  // 0 は元の書記素をそのまま。ほかは作って見せる字（区切りの行の - と :）
};
struct Blank {  // 空白の桁の範囲（クリックが字の外だった時の位置）
  int from = 0, to = 0;
  Pos source = 0;
};
struct Plan {
  std::vector<Piece> pieces;  // 桁の順
  std::vector<Blank> blanks;
};

Plan planRow(const view::Line& line) {
  Plan plan;
  const view::TableRow& t = *line.table;
  const view::TableBlock& b = *t.block;
  const std::wstring& s = line.text;
  auto space = [&](size_t i) { return s[i] == L' ' || s[i] == L'\t' || s[i] == 0x3000; };
  // 本文の u16 の位置から空白を飛ばした所が | なら、その | を桁 column に置く
  auto bar = [&](size_t from, int column) {
    while (from < s.size() && space(from)) ++from;
    if (from < s.size() && s[from] == L'|') plan.pieces.push_back({column, 1, graphemeOfU16(line, from), 0});
  };
  int col = 0;
  if (b.leadingBar) {
    bar(0, 0);
    col = 1;
  }
  for (size_t k = 0; k < b.widths.size() && k < t.cells.size(); ++k) {
    const view::TableCellSpan& cell = t.cells[k];
    const int width = b.widths[k];
    if (b.leadingBar || k > 0) {
      plan.blanks.push_back({col, col + 1, cell.start});
      ++col;
    }
    if (t.row == 1) {  // 区切りの行: 両端の : はそのまま、- を列の幅まで
      const size_t a = u16At(line, cell.start), z = u16At(line, cell.end);
      const bool left = z > a && s[a] == L':';
      const bool right = z > a && s[z - 1] == L':';
      const Pos last = std::max<Pos>(cell.start, cell.end - 1);
      for (int i = 0; i < width; ++i) {
        Piece p{col + i, 1, std::min<Pos>(cell.start + i, last), L'-'};
        if (i == 0 && left) p.made = L':';
        if (i == width - 1 && right) {
          p.made = L':';
          p.source = last;
        }
        plan.pieces.push_back(p);
      }
    } else {
      int used = 0;
      for (std::uint8_t c : cell.columns) used += c;
      const int room = std::max(0, width - used);
      const view::CellAlign align = k < b.aligns.size() ? b.aligns[k] : view::CellAlign::None;
      const int before = align == view::CellAlign::Right ? room : align == view::CellAlign::Center ? room / 2 : 0;
      if (before > 0) plan.blanks.push_back({col, col + before, cell.start});
      int at = col + before;
      for (size_t i = 0; i < cell.columns.size(); ++i) {
        plan.pieces.push_back({at, cell.columns[i], cell.start + static_cast<Pos>(i), 0});
        at += cell.columns[i];
      }
      if (at < col + width) plan.blanks.push_back({at, col + width, cell.end});
    }
    col += width;
    plan.blanks.push_back({col, col + 1, cell.end});
    ++col;
    bar(u16At(line, cell.end), col);
    ++col;
  }
  return plan;
}

}  // namespace

void Renderer::forgetTables() { tableTexts_.clear(); }

const Renderer::TableText* Renderer::tableText(const std::wstring& text, const view::FaceStyle* f) {
  const int style = f ? (f->bold ? 1 : 0) | (f->italic ? 2 : 0) | (f->underline ? 4 : 0) | (f->strike ? 8 : 0) : 0;
  const std::wstring key = static_cast<wchar_t>(L'A' + style) + text;
  const auto it = tableTexts_.find(key);
  if (it != tableTexts_.end()) return &it->second;
  TableText t;
  t.layout = makeLayout(text, false);
  if (!t.layout) return nullptr;
  const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
  if (style & 1) t.layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, all);
  if (style & 2) t.layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, all);
  if (style & 4) t.layout->SetUnderline(TRUE, all);
  if (style & 8) t.layout->SetStrikethrough(TRUE, all);
  DWRITE_TEXT_METRICS m{};
  if (SUCCEEDED(t.layout->GetMetrics(&m))) t.width = m.widthIncludingTrailingWhitespace;
  if (tableTexts_.size() > 8000) tableTexts_.clear();
  return &(tableTexts_[key] = std::move(t));
}

void Renderer::drawTableLine(const view::Line& line, float x, float y, float right, float shift) {
  if (!line.table || !line.table->block) return;
  const Plan plan = planRow(line);
  const float cw = metrics_.charWidth, lh = metrics_.lineHeight;
  int total = 0;
  for (const Piece& p : plan.pieces) total = std::max(total, p.column + p.columns);
  const bool more = cw * static_cast<float>(total) - shift > right - x + 0.5f;
  dc_->PushAxisAlignedClip(D2D1::RectF(shift > 0 ? x + cw : x - cw, y, more ? right - cw : right, y + lh), D2D1_ANTIALIAS_MODE_ALIASED);
  auto faceAt = [&](Pos g) -> const view::FaceStyle* {
    for (const auto& s : line.faces)
      if (g >= s.start && g < s.end && s.face < faces_.size()) return &faces_[s.face];
    return nullptr;
  };
  auto textOf = [&](const Piece& p) {
    if (p.made) return std::wstring(1, p.made);
    const size_t a = u16At(line, p.source), b = u16At(line, p.source + 1);
    return line.text.substr(a, b > a ? b - a : 0);
  };
  // 1 桁の ASCII（| を除く）の同じ顔の続きは 1 つの並びで描く（等幅の字送り = 'M' の幅）
  auto runnable = [](const Piece& p, const std::wstring& t) {
    return p.columns == 1 && t.size() == 1 && t[0] >= 0x20 && t[0] <= 0x7E && t[0] != L'|';
  };
  for (size_t i = 0; i < plan.pieces.size();) {
    const Piece& first = plan.pieces[i];
    const float px = x - shift + cw * static_cast<float>(first.column);
    if (px >= right) break;
    const view::FaceStyle* f = faceAt(first.source);
    std::wstring text = textOf(first);
    int columns = first.columns;
    const bool run = runnable(first, text);
    for (++i; run && i < plan.pieces.size(); ++i) {
      const Piece& p = plan.pieces[i];
      if (p.column != first.column + columns || faceAt(p.source) != f) break;
      const std::wstring t = textOf(p);
      if (!runnable(p, t)) break;
      text += t;
      columns += p.columns;
    }
    if (text == L"\t" || text == L" " || columns <= 0) continue;
    const TableText* t = tableText(text, f);
    if (!t) continue;
    const float room = cw * static_cast<float>(columns);
    Rgba fg = foreground();
    if (f) {
      if (f->bg.kind != view::Color::Kind::Default || f->inverse) {
        const Rgba bg = f->inverse ? resolve(f->fg, f->bold, foreground()) : resolve(f->bg, false, background());
        fill({px, y, px + room, y + lh}, bg);
      }
      fg = f->inverse ? resolve(f->bg, false, background()) : resolve(f->fg, f->bold, foreground());
      if (f->dim) fg.a *= 0.6f;
    }
    D2D1_MATRIX_3X2_F before;
    dc_->GetTransform(&before);
    float dx = 0;
    if (!run && t->width > room + 0.5f)  // 割り当てより広い字形は横に縮めて桁に収める
      dc_->SetTransform(D2D1::Matrix3x2F::Scale(room / t->width, 1.0f, D2D1::Point2F(px, y)) * before);
    else if (!run)
      dx = std::max(0.0f, room - t->width) / 2;  // 狭い字形は桁の中央（端末の描き方と同じ）
    dc_->DrawTextLayout({px + dx, y}, t->layout.Get(), brush(fg), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    dc_->SetTransform(before);
  }
  dc_->PopAxisAlignedClip();
  if (shift > 0) drawShiftMark(x, y);
  if (more) drawShiftMark(right - cw, y);
}

// そろえて描いた行を押した位置 → 行の中の書記素の位置（lx は行の頭からの DIP・横に送った量を足した値）
Pos Renderer::tableHit(const view::Line& line, float lx) {
  const Pos end = line.graphemeU16.empty() ? 0 : static_cast<Pos>(line.graphemeU16.size()) - 1;
  if (!line.table || !line.table->block) return 0;
  const Plan plan = planRow(line);
  const float at = std::max(0.0f, lx) / metrics_.charWidth;
  for (const Piece& p : plan.pieces) {
    if (at < static_cast<float>(p.column) || at >= static_cast<float>(p.column + p.columns)) continue;
    return std::min<Pos>(end, p.source + (at - static_cast<float>(p.column) > static_cast<float>(p.columns) / 2 ? 1 : 0));
  }
  for (const Blank& s : plan.blanks)
    if (at >= static_cast<float>(s.from) && at < static_cast<float>(s.to)) return std::min(end, s.source);
  return end;
}

}  // namespace nem::shell
