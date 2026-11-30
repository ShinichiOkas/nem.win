// 文章のバッファ・ミニバッファを桁のマス目に描く（external/nem.mac/docs/spec/display.md §1・§3・§5・§7〜§9）。
// 字は自分の桁の位置に置く。字の素の送り幅は位置の計算に使わない（狭い字は桁の中央・広い字は縮めず桁の頭から）。
// 本文の桁の位置は中核が決めた Line::cellX を使う。ミニバッファ・エコー・IME の未確定は同じ規則（nem/Cells.h の cellWidth）で作る。
#include <algorithm>
#include <cmath>

#include "ShellRender.h"
#include "nem/Cells.h"

namespace nem::shell {

namespace {

constexpr float kLeftMargin = 4.0f;

size_t u16At(const view::Line& line, Pos g) {
  if (g < 0) return 0;
  const size_t i = static_cast<size_t>(g);
  if (i < line.graphemeU16.size()) return std::min<size_t>(line.graphemeU16[i], line.text.size());
  return line.text.size();
}

// 1 書記素の UTF-16 の長さ（ミニバッファ・エコー・未確定の文字だけ。本文の切れ目は中核が決める）
size_t clusterLength(const std::wstring& s, size_t i) {
  auto codePoint = [&](size_t at) -> std::pair<char32_t, size_t> {
    const wchar_t c = s[at];
    if (c >= 0xD800 && c <= 0xDBFF && at + 1 < s.size()) return {0x10000 + ((c - 0xD800) << 10) + (s[at + 1] - 0xDC00), 2};
    return {c, 1};
  };
  size_t n = codePoint(i).second;
  while (i + n < s.size()) {
    const auto [c, len] = codePoint(i + n);
    if (c == 0x200D) {  // ゼロ幅接合子は次の字まで
      n += len;
      if (i + n < s.size()) n += codePoint(i + n).second;
    } else if ((c >= 0x300 && c <= 0x36F) || c == 0x3099 || c == 0x309A || (c >= 0xFE00 && c <= 0xFE0F) ||
               (c >= 0x1F3FB && c <= 0x1F3FF)) {
      n += len;
    } else {
      break;
    }
  }
  return n;
}

// 文字列 1 つを桁に置いた行（タブは 8・display.md §9）
view::Line makeRow(const std::wstring& text) {
  view::Line line;
  line.text = text;
  int column = 0;
  for (size_t i = 0; i < text.size();) {
    const size_t n = clusterLength(text, i);
    line.graphemeU16.push_back(static_cast<std::uint32_t>(i));
    const int w = text[i] == L'\t' ? 8 - column % 8 : core::cellWidth(std::wstring_view(text).substr(i, n));
    line.cellX.push_back(column);
    line.cellW.push_back(w);
    column += w;
    i += n;
  }
  line.graphemeU16.push_back(static_cast<std::uint32_t>(text.size()));
  line.cellX.push_back(column);
  return line;
}

// 未確定の文字の中の書記素の数。u16 は UTF-16 の位置（そこより前の数を返す）
Pos piecesBefore(const std::wstring& s, int u16) {
  Pos n = 0;
  for (size_t u = 0; u < s.size() && u < static_cast<size_t>(std::max(0, u16)); u += clusterLength(s, u)) ++n;
  return n;
}

// u16 の位置を含む書記素の番号
Pos graphemeOfU16(const view::Line& line, size_t u16) {
  const auto it = std::upper_bound(line.graphemeU16.begin(), line.graphemeU16.end(), static_cast<std::uint32_t>(u16));
  return std::max<Pos>(0, static_cast<Pos>(it - line.graphemeU16.begin()) - 1);
}

// 桁（小数）にいちばん近い位置（§8。字の右半分なら次の位置）
Pos nearestInRow(const view::Line& line, double column) {
  const Pos n = static_cast<Pos>(line.cellW.size());
  if (line.cellX.size() != static_cast<size_t>(n) + 1) return 0;
  const Pos last = line.wrapped ? std::max<Pos>(0, n - 1) : n;
  const auto it = std::upper_bound(line.cellX.begin(), line.cellX.begin() + static_cast<std::ptrdiff_t>(last) + 1,
                                   static_cast<int>(std::max(0.0, column)));
  const Pos i = std::max<Pos>(0, static_cast<Pos>(it - line.cellX.begin()) - 1);
  if (i >= n || i >= last) return i;
  return column > line.cellX[static_cast<size_t>(i)] + line.cellW[static_cast<size_t>(i)] / 2.0 ? i + 1 : i;
}

// IME の未確定の文字をポイントの位置に差し込んだ行（§7。バッファは変えない）。count に差し込んだ書記素の数
view::Line composeRow(const view::Line& line, Pos at, const std::wstring& text, Pos* count) {
  view::Line r = line;
  const Pos n = static_cast<Pos>(line.cellW.size());
  at = std::clamp<Pos>(at, 0, n);
  const view::Line piece = makeRow(text);
  const Pos k = static_cast<Pos>(piece.cellW.size());
  *count = k;
  const int width = piece.cellX.back();
  const size_t u = u16At(line, at);
  r.text.insert(u, text);
  r.graphemeU16.clear();
  r.cellX.clear();
  r.cellW.clear();
  for (Pos g = 0; g < at; ++g) {
    r.graphemeU16.push_back(line.graphemeU16[static_cast<size_t>(g)]);
    r.cellX.push_back(line.cellX[static_cast<size_t>(g)]);
    r.cellW.push_back(line.cellW[static_cast<size_t>(g)]);
  }
  const int base = line.cellX[static_cast<size_t>(at)];
  for (Pos g = 0; g < k; ++g) {
    r.graphemeU16.push_back(static_cast<std::uint32_t>(u + piece.graphemeU16[static_cast<size_t>(g)]));
    r.cellX.push_back(base + piece.cellX[static_cast<size_t>(g)]);
    r.cellW.push_back(piece.cellW[static_cast<size_t>(g)]);
  }
  for (Pos g = at; g < n; ++g) {
    r.graphemeU16.push_back(static_cast<std::uint32_t>(line.graphemeU16[static_cast<size_t>(g)] + text.size()));
    r.cellX.push_back(line.cellX[static_cast<size_t>(g)] + width);
    r.cellW.push_back(line.cellW[static_cast<size_t>(g)]);
  }
  r.graphemeU16.push_back(static_cast<std::uint32_t>(r.text.size()));
  r.cellX.push_back(line.cellX.back() + width);
  for (auto& [from, to] : r.fills)  // 区切りの行の - の埋め: 差し込んだ字より後ろの分は一緒にずらす
    if (from >= base) {
      from += width;
      to += width;
    }
  for (auto& f : r.faces) {
    if (f.start >= at) f.start += k;
    if (f.end > at) f.end += k;
  }
  for (auto& o : r.overlays) {
    if (o.start >= at) o.start += k;
    if (o.end > at) o.end += k;
  }
  return r;
}

// 折り返しの表示の未確定の文字（§7）: 論理行の見えている表示行（[from, to)）をつないで差し込み、layoutLine で置き直す。
// lines の [from, to) を置き直した表示行に差し替え、未確定の中のカーソルのある表示行と位置を返す
void composeWrapped(std::vector<view::LinePtr>& lines, size_t from, size_t to, size_t cursorRow, Pos cursor,
                    const std::wstring& text, int caretU16, int tabWidth, int columns, size_t* caretRow, Pos* caretGrapheme,
                    size_t* startRow, Pos* startGrapheme) {
  view::Line all = *lines[from];
  for (size_t i = from + 1; i < to; ++i) {
    const view::Line& next = *lines[i];
    const Pos base = static_cast<Pos>(all.cellW.size());
    const std::uint32_t u = static_cast<std::uint32_t>(all.text.size());
    all.text += next.text;
    all.graphemeU16.pop_back();
    for (const std::uint32_t v : next.graphemeU16) all.graphemeU16.push_back(u + v);
    all.cellW.insert(all.cellW.end(), next.cellW.begin(), next.cellW.end());
    for (auto f : next.faces) {
      f.start += base;
      f.end += base;
      all.faces.push_back(f);
    }
    for (auto o : next.overlays) {
      o.start += base;
      o.end += base;
      all.overlays.push_back(o);
    }
  }
  // カーソルの位置（つないだ行の中）
  Pos at = cursor;
  for (size_t i = from; i < cursorRow; ++i) at += static_cast<Pos>(lines[i]->cellW.size());
  all.cellX.assign(all.cellW.size() + 1, 0);  // 桁はこの後 layoutLine が決め直す
  Pos count = 0;
  view::Line composed = composeRow(all, at, text, &count);
  const core::LineLayout layout = core::layoutLine(composed.text, composed.graphemeU16, tabWidth, std::max(1, columns - 1));
  const size_t caretAt = composed.graphemeU16[static_cast<size_t>(at)] + static_cast<size_t>(std::clamp<int>(caretU16, 0, static_cast<int>(text.size())));
  const Pos caret = caretAt >= composed.text.size() ? layout.size() : graphemeOfU16(composed, caretAt);
  std::vector<view::LinePtr> rows;
  const bool lineContinues = lines[to - 1]->wrapped;
  for (int r = 0; r < layout.rowCount(); ++r) {
    const Pos a = layout.rowBegin(r), b = layout.rowEnd(r);
    auto row = std::make_shared<view::Line>();
    row->number = composed.number;
    row->offset = lines[from]->offset + a;
    row->wrapped = r + 1 < layout.rowCount() || lineContinues;
    const std::uint32_t u0 = composed.graphemeU16[static_cast<size_t>(a)];
    row->text = composed.text.substr(u0, composed.graphemeU16[static_cast<size_t>(b)] - u0);
    for (Pos g = a; g <= b; ++g) row->graphemeU16.push_back(composed.graphemeU16[static_cast<size_t>(g)] - u0);
    for (Pos g = a; g < b; ++g) {
      row->cellX.push_back(layout.x[static_cast<size_t>(g)]);
      row->cellW.push_back(layout.widths[static_cast<size_t>(g)]);
    }
    row->cellX.push_back(b == layout.size() ? layout.x[static_cast<size_t>(b)]
                         : b > a ? layout.x[static_cast<size_t>(b) - 1] + layout.widths[static_cast<size_t>(b) - 1] : 0);
    auto slice = [&](Pos s, Pos e, Pos* outS, Pos* outE) {
      *outS = std::clamp<Pos>(s - a, 0, b - a);
      *outE = std::clamp<Pos>(e - a, 0, b - a);
      return *outE > *outS;
    };
    for (auto f : composed.faces)
      if (slice(f.start, f.end, &f.start, &f.end)) row->faces.push_back(f);
    for (auto o : composed.overlays)
      if (slice(o.start, o.end, &o.start, &o.end)) row->overlays.push_back(o);
    if (caret >= a && (caret < b || r + 1 == layout.rowCount())) {
      *caretRow = from + static_cast<size_t>(r);
      *caretGrapheme = caret - a;
    }
    if (at >= a && (at < b || r + 1 == layout.rowCount())) {
      *startRow = from + static_cast<size_t>(r);
      *startGrapheme = at - a;
    }
    rows.push_back(std::move(row));
  }
  lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(from), lines.begin() + static_cast<std::ptrdiff_t>(to));
  lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(from), rows.begin(), rows.end());
}

}  // namespace

void Renderer::forgetGlyphs() { glyphs_.clear(); }

const Renderer::Glyph* Renderer::glyph(const std::wstring& text, int style) {
  const std::wstring key = static_cast<wchar_t>(L'A' + style) + text;
  const auto it = glyphs_.find(key);
  if (it != glyphs_.end()) return &it->second;
  Glyph t;
  t.layout = makeLayout(text, false);
  if (!t.layout) return nullptr;
  const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
  if (style & 1) t.layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, all);
  if (style & 2) t.layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, all);
  DWRITE_TEXT_METRICS m{};
  if (SUCCEEDED(t.layout->GetMetrics(&m))) t.width = m.widthIncludingTrailingWhitespace;
  if (glyphs_.size() > 12000) glyphs_.clear();
  return &(glyphs_[key] = std::move(t));
}

const Renderer::Glyph* Renderer::wideRun(const std::wstring& text, int style, float cell) {
  const std::wstring key = static_cast<wchar_t>(L'a' + style) + text;
  const auto it = glyphs_.find(key);
  if (it != glyphs_.end()) return &it->second;
  std::vector<float> widths;  // glyph() は覚えを捨てうるので、値で先に集める
  widths.reserve(text.size());
  for (const wchar_t c : text) {
    const Glyph* one = glyph(std::wstring(1, c), style);
    if (!one) return nullptr;
    widths.push_back(one->width);
  }
  Glyph t;
  t.layout = makeLayout(text, false);
  ComPtr<IDWriteTextLayout1> spaced;
  if (!t.layout || FAILED(t.layout.As(&spaced))) return nullptr;
  const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
  if (style & 1) t.layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, all);
  if (style & 2) t.layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, all);
  spaced->SetPairKerning(FALSE, all);
  for (size_t i = 0; i < widths.size(); ++i) {
    const float extra = cell - widths[i];
    const float lead = std::max(0.0f, extra) / 2;
    if (FAILED(spaced->SetCharacterSpacing(lead, extra - lead, 0.0f, {static_cast<UINT32>(i), 1}))) return nullptr;
  }
  if (glyphs_.size() > 12000) glyphs_.clear();
  return &(glyphs_[key] = std::move(t));
}

void Renderer::drawMark(wchar_t mark, float x, float y) {
  const Glyph* g = glyph(std::wstring(1, mark), 0);
  if (g) dc_->DrawTextLayout({x, y}, g->layout.Get(), brush(themeColor(L"tertiary")));
}

D2D1_RECT_F Renderer::drawRow(const view::Line& line, float x0, float y, const RowStyle& st) {
  const float cw = metrics_.charWidth, lh = metrics_.lineHeight;
  const Pos n = static_cast<Pos>(line.cellW.size());
  const int H = line.hscroll, C = std::max(2, st.columns);
  auto colX = [&](int column) { return x0 + cw * static_cast<float>(column - H); };
  if (line.cellX.size() != static_cast<size_t>(n) + 1) return {x0, y, x0 + cw, y + lh};
  // 印（§3）: 横にずらした行の左端の「$」・はみ出す行の右端の「$」・折り返しの「\」。印の桁に掛かる字は描かない
  const bool markLeft = H > 0 && n > 0;
  const int lastRight = n > 0 ? line.cellX[static_cast<size_t>(n) - 1] + line.cellW[static_cast<size_t>(n) - 1] : 0;
  const bool markRight = st.rightMark && !line.wrapped && n > 0 && lastRight - H > C - 1;
  const int lo = H + (markLeft ? 1 : 0), hi = H + C - (markRight ? 1 : 0);
  auto fillColumns = [&](int a, int b, Rgba color) {
    a = std::max(a, lo);
    b = std::min(b, hi);
    if (b > a) fill({colX(a), y, colX(b), y + lh}, color);
  };
  auto xOf = [&](Pos g) { return line.cellX[static_cast<size_t>(std::clamp<Pos>(g, 0, n))]; };

  // 背景の重ね順: 色付けの bg → 領域 → isearch（後が上）
  for (const auto& span : line.faces) {
    if (span.face >= faces_.size()) continue;
    const view::FaceStyle& f = faces_[span.face];
    if (f.bg.kind == view::Color::Kind::Default && !f.inverse) continue;
    fillColumns(xOf(span.start), xOf(span.end), f.inverse ? resolve(f.fg, f.bold, foreground()) : resolve(f.bg, false, background()));
  }
  for (const auto kind : {view::Overlay::Kind::Region, view::Overlay::Kind::IsearchMatch})
    for (const auto& o : line.overlays)
      if (o.kind == kind) fillColumns(xOf(o.start), xOf(o.end), themeColor(kind == view::Overlay::Kind::Region ? L"region" : L"match"));

  // カーソル（行末とタブは 1 桁）
  const Pos cg = std::clamp<Pos>(st.cursor, 0, n);
  const int cx = xOf(cg);
  const int cells = cg < n && line.text[u16At(line, cg)] != L'\t' ? std::max(1, line.cellW[static_cast<size_t>(cg)]) : 1;
  const D2D1_RECT_F cursorRect{colX(cx), y, colX(cx + cells), y + lh};
  const bool cursorShown = cx >= H && cx - H < C;  // 手で横にずらして窓の外へ出たカーソルは描かない
  const bool box = cursorShown && st.cursorStyle == view::Cursor::Style::Box;
  if (box) fill(cursorRect, themeColor(L"cursor"));

  size_t spanAt = 0;  // 顔の区間は昇順
  auto faceAt = [&](Pos g) -> const view::FaceStyle* {
    while (spanAt < line.faces.size() && line.faces[spanAt].end <= g) ++spanAt;
    if (spanAt < line.faces.size() && g >= line.faces[spanAt].start && line.faces[spanAt].face < faces_.size())
      return &faces_[line.faces[spanAt].face];
    return nullptr;
  };
  auto colorOf = [&](const view::FaceStyle* f, Rgba fallback) {
    if (!f) return fallback;
    Rgba c = f->inverse ? resolve(f->bg, false, background()) : resolve(f->fg, f->bold, fallback);
    if (f->dim) c.a *= 0.6f;
    return c;
  };
  auto asciiAt = [&](Pos g) {
    const size_t a = u16At(line, g);
    return u16At(line, g + 1) == a + 1 && line.text[a] >= 0x20 && line.text[a] <= 0x7E && line.cellW[static_cast<size_t>(g)] == 1;
  };
  // まとめて描ける全角の字（前後の字で形が変わらない、かな・漢字・全角の英数と主な約物）
  auto wideAt = [&](Pos g) {
    if (line.cellW[static_cast<size_t>(g)] != 2) return false;
    const size_t a = u16At(line, g);
    if (u16At(line, g + 1) != a + 1) return false;
    const wchar_t c = line.text[a];
    return (c >= 0x3041 && c <= 0x3096) || (c >= 0x30A1 && c <= 0x30FE) || (c >= 0x4E00 && c <= 0x9FFF) ||
           (c >= 0x3001 && c <= 0x3002) || (c >= 0x300C && c <= 0x300F) || (c >= 0xFF01 && c <= 0xFF5E);
  };
  // 左の端の外は飛ばす
  Pos g = static_cast<Pos>(std::lower_bound(line.cellX.begin(), line.cellX.begin() + static_cast<std::ptrdiff_t>(n), lo) -
                           line.cellX.begin());
  while (g < n && line.cellX[static_cast<size_t>(g)] < hi) {
    const Pos first = g;
    const int column = line.cellX[static_cast<size_t>(g)], width = line.cellW[static_cast<size_t>(g)];
    ++g;
    if (column < lo || column + width > hi) continue;
    const view::FaceStyle* f = faceAt(first);
    const size_t a = u16At(line, first);
    size_t b = u16At(line, first + 1);
    if (b <= a || line.text[a] < 0x20 || (line.text[a] >= 0x7F && line.text[a] <= 0x9F)) continue;  // タブと制御文字は空白
    const bool underCursor = box && first == cg;
    const bool tinted = first < st.tintEnd;
    int columns = width;
    // 同じ顔の ASCII の続きは 1 つの並びで描く（等幅のフォントなら字送り = 'M' の幅）
    const bool run = metrics_.monospace && asciiAt(first) && !underCursor;
    if (run) {
      while (g < n && asciiAt(g) && !(box && g == cg) && line.cellX[static_cast<size_t>(g)] == column + columns &&
             column + columns + 1 <= hi && (g < st.tintEnd) == tinted) {
        const view::FaceStyle* next = faceAt(g);
        if (next != f) break;
        ++columns;
        ++g;
      }
      b = u16At(line, g);
    }
    // 同じ顔の全角の続きも 1 つの並びで描く（日本語の多い画面は 1 字ずつだと 1 画面で 2000 回を超える）
    const bool wide = !run && !underCursor && wideAt(first);
    if (wide) {
      while (g < n && wideAt(g) && !(box && g == cg) && line.cellX[static_cast<size_t>(g)] == column + columns &&
             column + columns + 2 <= hi && (g < st.tintEnd) == tinted) {
        if (faceAt(g) != f) break;
        columns += 2;
        ++g;
      }
      b = u16At(line, g);
    }
    const std::wstring text = line.text.substr(a, b - a);
    if (text == L" " || columns <= 0) continue;
    const float px = colX(column), room = cw * static_cast<float>(columns);
    Rgba color = colorOf(f, tinted ? themeColor(L"blue") : foreground());
    if (underCursor) color = {1, 1, 1, 1};
    // 罫線は字形でなく線で引く（nem.mac の drawGrid は文章のバッファも同じ）
    if (text[0] >= 0x2500 && text[0] <= 0x257F && drawBox(text[0], px, y, room, color)) continue;
    const int style = f ? (f->bold ? 1 : 0) | (f->italic ? 2 : 0) : 0;
    const bool joined = wide && text.size() > 1;
    const Glyph* t = joined ? wideRun(text, style, cw * 2) : glyph(text, style);
    if (joined && !t) {  // 並びにできないフォントは 1 字ずつ
      for (size_t i = 0; i < text.size(); ++i)
        if (const Glyph* one = glyph(text.substr(i, 1), style))
          dc_->DrawTextLayout({px + cw * 2 * static_cast<float>(i) + std::max(0.0f, cw * 2 - one->width) / 2, y}, one->layout.Get(),
                              brush(color), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
      continue;
    }
    if (!t) continue;
    // 桁より狭い字は中央に置き、広い字は桁の頭からそのまま描く（縮めない・nem.mac の drawGrid）
    const float dx = run || joined ? 0.0f : std::max(0.0f, room - t->width) / 2;
    dc_->DrawTextLayout({px + dx, y}, t->layout.Get(), brush(color), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
  }
  // 下線と打ち消し線は桁の範囲に引く
  auto rule = [&](int a, int b, float at, Rgba color, float thick) {
    a = std::max(a, lo);
    b = std::min(b, hi);
    if (b > a) fill({colX(a), at, colX(b), at + thick}, color);
  };
  for (const auto& span : line.faces) {
    if (span.face >= faces_.size()) continue;
    const view::FaceStyle& f = faces_[span.face];
    if (f.underline) rule(xOf(span.start), xOf(span.end), y + lh - 2, colorOf(&f, foreground()), 1);
    if (f.strike) rule(xOf(span.start), xOf(span.end), std::floor(y + lh / 2), colorOf(&f, foreground()), 1);
  }
  if (st.underlineTo > st.underlineFrom) rule(xOf(st.underlineFrom), xOf(st.underlineTo), y + lh - 2, foreground(), 1);
  if (st.thickTo > st.thickFrom) rule(xOf(st.thickFrom), xOf(st.thickTo), y + lh - 2, foreground(), 2);
  // 空けた桁を - で埋める（表の区切りの行・§6.3）
  const view::FaceStyle* tableFace = nullptr;  // 色は顔 table の字の色（nem.mac の FrameView と同じ）
  if (!line.fills.empty())
    for (const view::FaceStyle& f : faces_)
      if (f.name == L"table") {
        tableFace = &f;
        break;
      }
  for (const auto& [from, to] : line.fills) {
    const Glyph* dash = glyph(L"-", 0);
    for (int c = std::max(from, lo); dash && c < std::min(to, hi); ++c)
      dc_->DrawTextLayout({colX(c), y}, dash->layout.Get(), brush(colorOf(tableFace, foreground())));
  }
  if (cursorShown && st.cursorStyle == view::Cursor::Style::Hollow)
    dc_->DrawRectangle(D2D1::RectF(cursorRect.left + 0.5f, cursorRect.top + 0.5f, cursorRect.right - 0.5f, cursorRect.bottom - 0.5f),
                       brush(themeColor(L"cursor")), 1.0f);
  if (markLeft) drawMark(L'$', x0, y);
  if (markRight) drawMark(L'$', x0 + cw * static_cast<float>(C - 1), y);
  if (line.wrapped) drawMark(L'\\', x0 + cw * static_cast<float>(C - 1), y);
  return cursorRect;
}

void Renderer::drawTextWindow(const view::WindowView& w, const D2D1_RECT_F& r, float right, float bottom, const Composition* comp,
                              D2D1_RECT_F* caret) {
  const float cw = metrics_.charWidth, lh = metrics_.lineHeight;
  const float left = r.left + kLeftMargin;
  const float x0 = left + cw * static_cast<float>(w.lineNumberColumns);
  LineNo current = -1;  // ポイントのある論理行の番号は濃く
  if (w.cursor.lineIndex >= 0 && w.cursor.lineIndex < static_cast<int>(w.lines.size()) && w.lines[static_cast<size_t>(w.cursor.lineIndex)])
    current = w.lines[static_cast<size_t>(w.cursor.lineIndex)]->number;
  const bool composing = comp && !comp->text.empty() && w.cursor.lineIndex >= 0 &&
                         w.cursor.lineIndex < static_cast<int>(w.lines.size());
  // 折り返しの表示の未確定は、置き直した表示行の並びにする
  std::vector<view::LinePtr> composed;
  const std::vector<view::LinePtr>* lines = &w.lines;
  size_t caretRow = 0, startRow = 0, skip = 0;
  Pos caretGrapheme = 0, startGrapheme = 0;
  const bool rewrap = composing && w.wrapLines && !w.lines[static_cast<size_t>(w.cursor.lineIndex)]->table;
  if (rewrap) {
    composed = w.lines;
    const size_t cursorRow = static_cast<size_t>(w.cursor.lineIndex);
    size_t from = cursorRow, to = cursorRow + 1;
    while (from > 0 && w.lines[from - 1]->number == w.lines[cursorRow]->number) --from;
    while (to < w.lines.size() && w.lines[to]->number == w.lines[cursorRow]->number) ++to;
    composeWrapped(composed, from, to, cursorRow, w.cursor.grapheme, comp->text, comp->caret, w.tabWidth, w.textColumns,
                   &caretRow, &caretGrapheme, &startRow, &startGrapheme);
    lines = &composed;
    // 未確定のカーソルが窓の下へ出るなら、上の行を詰めて見せる
    const size_t visible = static_cast<size_t>(std::max(1.0f, std::floor((bottom - r.top) / lh)));
    if (caretRow >= visible) skip = caretRow - visible + 1;
  }
  // 横にずらす表示・表の行の未確定: 差し込んだ中のカーソルが見えなければ H を寄せ直し、一緒にずれる行（横にずらす表示は
  // 窓の全部の行、折り返しの表示ではポイントのある表の行・§6.4）も同じ H にする（ずらすのが 1 行だけだと表の列がずれる）
  view::Line pointRow;
  Pos composedCount = 0;
  int composedColumn = 0;
  size_t groupFrom = 0, groupTo = 0;
  int groupScroll = 0;
  if (composing && !rewrap && w.lines[static_cast<size_t>(w.cursor.lineIndex)]) {
    const size_t cursorRow = static_cast<size_t>(w.cursor.lineIndex);
    const view::Line& line = *w.lines[cursorRow];
    pointRow = composeRow(line, w.cursor.grapheme, comp->text, &composedCount);
    const size_t at = u16At(pointRow, w.cursor.grapheme) +
                      static_cast<size_t>(std::clamp<int>(comp->caret, 0, static_cast<int>(comp->text.size())));
    const Pos inner = at >= pointRow.text.size() ? static_cast<Pos>(pointRow.cellW.size()) : graphemeOfU16(pointRow, at);
    composedColumn = pointRow.cellX[static_cast<size_t>(inner)];
    // 右の外へ出る時と、手で横に送って差し込みの頭が左の外（「$」の印の下を含む）にある時（K-DISP-8）
    const int startColumn = pointRow.cellX[static_cast<size_t>(w.cursor.grapheme)];
    if (composedColumn > pointRow.hscroll + w.textColumns - 2 || (pointRow.hscroll > 0 && startColumn < pointRow.hscroll + 1)) {
      pointRow.hscroll = std::max(0, composedColumn - w.textColumns / 2);
      groupScroll = pointRow.hscroll;
      groupFrom = cursorRow;
      groupTo = cursorRow + 1;
      auto together = [&](size_t i) { return w.lines[i] && (!w.wrapLines || (line.table && w.lines[i]->table)); };
      while (groupFrom > 0 && together(groupFrom - 1)) --groupFrom;
      while (groupTo < w.lines.size() && together(groupTo)) ++groupTo;
    }
  }
  for (size_t i = skip; i < lines->size(); ++i) {
    const float y = r.top + lh * static_cast<float>(i - skip);
    if (y >= bottom) break;
    if (!(*lines)[i]) continue;
    const view::Line& line = *(*lines)[i];
    if (w.lineNumberColumns > 0 && line.offset == 0) {  // 右寄せ・欄の右に 1 桁の空き。折り返した続きは空欄
      const std::wstring number = std::to_wstring(line.number + 1);
      const Glyph* t = glyph(number, 0);
      if (t)
        dc_->DrawTextLayout({left + cw * static_cast<float>(w.lineNumberColumns - 1) - t->width, y}, t->layout.Get(),
                            brush(line.number == current ? foreground() : themeColor(L"tertiary")));
    }
    const bool hasCursor = !rewrap && static_cast<int>(i) == w.cursor.lineIndex;
    RowStyle st;
    st.columns = w.textColumns;
    st.rightMark = true;
    if (hasCursor) {
      st.cursor = w.cursor.grapheme;
      st.cursorStyle = w.cursor.style;
    }
    dc_->PushAxisAlignedClip(D2D1::RectF(r.left, y, right, y + lh), D2D1_ANTIALIAS_MODE_ALIASED);
    if (rewrap) {
      // 下線は差し込んだ文字の範囲（表示行をまたぐ）
      if (line.number == (*lines)[startRow]->number) {
        const Pos begin = (*lines)[startRow]->offset + startGrapheme;
        Pos pieces = 0;
        for (size_t u = 0; u < comp->text.size(); u += clusterLength(comp->text, u)) ++pieces;
        st.underlineFrom = std::clamp<Pos>(begin - line.offset, 0, static_cast<Pos>(line.cellW.size()));
        st.underlineTo = std::clamp<Pos>(begin + pieces - line.offset, 0, static_cast<Pos>(line.cellW.size()));
        const Pos from = begin + piecesBefore(comp->text, comp->targetStart), to = begin + piecesBefore(comp->text, comp->targetEnd);
        st.thickFrom = std::clamp<Pos>(from - line.offset, 0, static_cast<Pos>(line.cellW.size()));
        st.thickTo = std::clamp<Pos>(to - line.offset, 0, static_cast<Pos>(line.cellW.size()));
      }
      drawRow(line, x0, y, st);
      if (i == caretRow) {
        const float bar = x0 + cw * static_cast<float>(line.cellX[static_cast<size_t>(caretGrapheme)]);
        fill({bar, y, bar + 2, y + lh}, themeColor(L"cursor"));
      }
      if (i == startRow && caret && w.selected) {
        const float start = x0 + cw * static_cast<float>(line.cellX[static_cast<size_t>(startGrapheme)]);
        *caret = {start, y, start + 2, y + lh};
      }
    } else if (hasCursor && composing) {  // 横にずらす表示・表の行
      st.cursorStyle = view::Cursor::Style::Hidden;
      st.underlineFrom = w.cursor.grapheme;
      st.underlineTo = w.cursor.grapheme + composedCount;
      st.thickFrom = w.cursor.grapheme + piecesBefore(comp->text, comp->targetStart);
      st.thickTo = w.cursor.grapheme + piecesBefore(comp->text, comp->targetEnd);
      drawRow(pointRow, x0, y, st);
      const float bar = x0 + cw * static_cast<float>(composedColumn - pointRow.hscroll);
      fill({bar, y, bar + 2, y + lh}, themeColor(L"cursor"));
      if (caret && w.selected) {
        const float start = x0 + cw * static_cast<float>(pointRow.cellX[static_cast<size_t>(w.cursor.grapheme)] - pointRow.hscroll);
        *caret = {start, y, start + 2, y + lh};
      }
    } else if (i >= groupFrom && i < groupTo) {  // 未確定の行と一緒にずれる行
      view::Line moved = line;
      moved.hscroll = groupScroll;
      drawRow(moved, x0, y, st);
    } else {
      const D2D1_RECT_F cr = drawRow(line, x0, y, st);
      if (hasCursor && caret && w.selected) *caret = cr;
    }
    dc_->PopAxisAlignedClip();
  }
}

Pos Renderer::textHit(const view::WindowView& w, const view::Line& line, float x) const {
  // 行番号の欄は本文の左端と同じ（§8）
  const float lx = x - kLeftMargin - metrics_.charWidth * static_cast<float>(w.lineNumberColumns);
  return nearestInRow(line, std::max(0.0f, lx) / metrics_.charWidth + line.hscroll);
}

// ミニバッファの行を桁に置き、カーソルが見える横のずれを決める（§9: cx < C − 2 なら 0、そうでなければ cx − C × 2 / 3）
view::Line Renderer::minibufferRow(const view::MinibufferView& m, float width, Pos* cursor, int* columns) const {
  size_t inInput = m.input.size();
  if (m.cursor >= 0 && static_cast<size_t>(m.cursor) < m.inputGraphemeU16.size())
    inInput = std::min<size_t>(m.inputGraphemeU16[static_cast<size_t>(m.cursor)], m.input.size());
  const size_t at = m.prompt.size() + inInput;
  view::Line row = makeRow(m.prompt + m.input + m.notice);
  *cursor = at >= row.text.size() ? static_cast<Pos>(row.cellW.size()) : graphemeOfU16(row, at);
  *columns = std::max(2, static_cast<int>(width / metrics_.charWidth));
  const int cx = row.cellX[static_cast<size_t>(*cursor)];
  row.hscroll = cx < *columns - 2 ? 0 : cx - *columns * 2 / 3;
  return row;
}

Pos Renderer::minibufferHit(const view::MinibufferView& m, float x, float width) const {
  Pos cursor = 0;
  int columns = 0;
  const view::Line row = minibufferRow(m, width - 8, &cursor, &columns);
  const Pos g = nearestInRow(row, std::max(0.0f, x - kLeftMargin) / metrics_.charWidth + row.hscroll);
  const size_t u = u16At(row, g);
  const size_t inInput = u > m.prompt.size() ? std::min(u - m.prompt.size(), m.input.size()) : 0;
  Pos r = 0;
  while (static_cast<size_t>(r) + 1 < m.inputGraphemeU16.size() && m.inputGraphemeU16[static_cast<size_t>(r) + 1] <= inInput) ++r;
  return r;
}

void Renderer::drawMinibuffer(const view::FrameView& f, const D2D1_RECT_F& r, bool selected, const Composition* comp,
                              D2D1_RECT_F* caret) {
  fill({r.left, r.top, r.right, r.top + 1}, themeColor(L"separator"));
  const float x = r.left + kLeftMargin, y = r.top + 3;
  const view::MinibufferView& m = f.minibuffer;
  RowStyle st;
  if (!m.active) {
    if (f.echo.empty()) return;
    std::wstring echo = f.echo;
    std::replace(echo.begin(), echo.end(), L'\n', L' ');
    if (echo.size() > 2000) echo.resize(2000);
    st.columns = std::max(2, static_cast<int>((r.right - r.left - 8) / metrics_.charWidth));
    st.rightMark = true;
    st.cursorStyle = view::Cursor::Style::Hidden;
    drawRow(makeRow(echo), x, y, st);
    return;
  }
  Pos cursor = 0;
  view::Line row = minibufferRow(m, r.right - r.left - 8, &cursor, &st.columns);
  st.rightMark = true;
  st.tintEnd = static_cast<Pos>(std::lower_bound(row.graphemeU16.begin(), row.graphemeU16.end(),
                                                 static_cast<std::uint32_t>(m.prompt.size())) -
                                row.graphemeU16.begin());
  st.cursor = cursor;
  st.cursorStyle = selected ? view::Cursor::Style::Box : view::Cursor::Style::Hollow;
  if (selected && comp && !comp->text.empty()) {
    Pos count = 0;
    view::Line composed = composeRow(row, cursor, comp->text, &count);
    const size_t at = u16At(composed, cursor) + static_cast<size_t>(std::clamp<int>(comp->caret, 0, static_cast<int>(comp->text.size())));
    const Pos inner = at >= composed.text.size() ? static_cast<Pos>(composed.cellW.size()) : graphemeOfU16(composed, at);
    const int column = composed.cellX[static_cast<size_t>(inner)];
    if (column > composed.hscroll + st.columns - 2) composed.hscroll = std::max(0, column - st.columns * 2 / 3);
    st.cursorStyle = view::Cursor::Style::Hidden;
    st.underlineFrom = cursor;
    st.underlineTo = cursor + count;
    st.thickFrom = cursor + piecesBefore(comp->text, comp->targetStart);
    st.thickTo = cursor + piecesBefore(comp->text, comp->targetEnd);
    drawRow(composed, x, y, st);
    const float bar = x + metrics_.charWidth * static_cast<float>(column - composed.hscroll);
    fill({bar, y, bar + 2, y + metrics_.lineHeight}, themeColor(L"cursor"));
    if (caret) {
      const float start = x + metrics_.charWidth * static_cast<float>(composed.cellX[static_cast<size_t>(cursor)] - composed.hscroll);
      *caret = {start, y, start + 2, y + metrics_.lineHeight};
    }
    return;
  }
  const D2D1_RECT_F cr = drawRow(row, x, y, st);
  if (selected && caret) *caret = cr;
}

}  // namespace nem::shell
