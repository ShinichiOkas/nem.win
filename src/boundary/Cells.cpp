// 画面の桁の計算（display.md §1・§2）。
#include "nem/Cells.h"

#include <icu.h>

#include <algorithm>

namespace nem::core {

namespace {

struct Range {
  char32_t from, to;
};

// §1.1 の 2 桁の範囲
constexpr Range kWide[] = {{0x1100, 0x115F},   {0x2E80, 0x303E},   {0x3041, 0x33FF},   {0x3400, 0x4DBF},
                           {0x4E00, 0x9FFF},   {0xA000, 0xA4CF},   {0xA960, 0xA97F},   {0xAC00, 0xD7A3},
                           {0xF900, 0xFAFF},   {0xFE10, 0xFE19},   {0xFE30, 0xFE6F},   {0xFF00, 0xFF60},
                           {0xFFE0, 0xFFE6},   {0x1F300, 0x1F64F}, {0x1F900, 0x1F9FF}, {0x20000, 0x2FFFD},
                           {0x30000, 0x3FFFD}};

// Unicode の Emoji_Presentation（emoji-data.txt。OS には聞かない）
constexpr Range kEmoji[] = {
    {0x231A, 0x231B},   {0x23E9, 0x23EC},   {0x23F0, 0x23F0},   {0x23F3, 0x23F3},   {0x25FD, 0x25FE},
    {0x2614, 0x2615},   {0x2648, 0x2653},   {0x267F, 0x267F},   {0x2693, 0x2693},   {0x26A1, 0x26A1},
    {0x26AA, 0x26AB},   {0x26BD, 0x26BE},   {0x26C4, 0x26C5},   {0x26CE, 0x26CE},   {0x26D4, 0x26D4},
    {0x26EA, 0x26EA},   {0x26F2, 0x26F3},   {0x26F5, 0x26F5},   {0x26FA, 0x26FA},   {0x26FD, 0x26FD},
    {0x2705, 0x2705},   {0x270A, 0x270B},   {0x2728, 0x2728},   {0x274C, 0x274C},   {0x274E, 0x274E},
    {0x2753, 0x2755},   {0x2757, 0x2757},   {0x2795, 0x2797},   {0x27B0, 0x27B0},   {0x27BF, 0x27BF},
    {0x2B1B, 0x2B1C},   {0x2B50, 0x2B50},   {0x2B55, 0x2B55},   {0x1F004, 0x1F004}, {0x1F0CF, 0x1F0CF},
    {0x1F18E, 0x1F18E}, {0x1F191, 0x1F19A}, {0x1F1E6, 0x1F1FF}, {0x1F201, 0x1F201}, {0x1F21A, 0x1F21A},
    {0x1F22F, 0x1F22F}, {0x1F232, 0x1F236}, {0x1F238, 0x1F23A}, {0x1F250, 0x1F251}, {0x1F680, 0x1F6C5},
    {0x1F6CC, 0x1F6CC}, {0x1F6D0, 0x1F6D2}, {0x1F6D5, 0x1F6D7}, {0x1F6DC, 0x1F6DF}, {0x1F6EB, 0x1F6EC},
    {0x1F6F4, 0x1F6FC}, {0x1F7E0, 0x1F7EB}, {0x1F7F0, 0x1F7F0}, {0x1FA70, 0x1FA7C}, {0x1FA80, 0x1FA89},
    {0x1FA8F, 0x1FAC6}, {0x1FACE, 0x1FADC}, {0x1FADF, 0x1FAE9}, {0x1FAF0, 0x1FAF8}};

template <std::size_t N>
bool contains(const Range (&table)[N], char32_t v) {
  for (const Range& r : table)
    if (v >= r.from && v <= r.to) return true;
  return false;
}

}  // namespace

bool wideScalar(char32_t v) { return v >= 0x1100 && (contains(kWide, v) || contains(kEmoji, v)); }

int gridCells(std::wstring_view g) {
  int cells = 0;
  for (std::size_t i = 0; i < g.size(); ++i) {
    char32_t c = g[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < g.size() && g[i + 1] >= 0xDC00 && g[i + 1] <= 0xDFFF)
      c = 0x10000 + ((c - 0xD800) << 10) + (g[++i] - 0xDC00);
    if (cells > 0 && c >= 0x300) {  // 続きの結合文字は直前のセルにつく（terminal.md §3.7。TerminalEmulator と同じ規則）
      if (c == 0x200D || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0x1F3FB && c <= 0x1F3FF)) continue;
      const int8_t type = u_charType(static_cast<UChar32>(c));
      if (type == U_NON_SPACING_MARK || type == U_ENCLOSING_MARK || type == U_COMBINING_SPACING_MARK) continue;
    }
    cells += wideScalar(c) ? 2 : 1;
  }
  return cells > 0 ? cells : 1;
}

int cellWidth(std::wstring_view g) {
  if (g.empty()) return 1;
  if (g.size() == 1 && g[0] < 0x80) return 1;
  if (g.find(static_cast<wchar_t>(0xFE0F)) != std::wstring_view::npos) return 2;
  char32_t v = g[0];
  if (v >= 0xD800 && v <= 0xDBFF && g.size() > 1) v = 0x10000 + ((v - 0xD800) << 10) + (g[1] - 0xDC00);
  return wideScalar(v) ? 2 : 1;
}

int LineLayout::rowOf(Pos i) const {
  const auto it = std::upper_bound(rowStarts.begin(), rowStarts.end(), i);
  return std::max(0, static_cast<int>(it - rowStarts.begin()) - 1);
}

Pos LineLayout::lastPosition(int r) const {
  return r + 1 < rowCount() ? std::max(rowBegin(r), rowEnd(r) - 1) : size();
}

Pos LineLayout::index(int r, long long column) const {
  Pos lo = rowBegin(r), hi = lastPosition(r);
  while (lo < hi) {
    const Pos m = (lo + hi + 1) / 2;
    if (x[static_cast<std::size_t>(m)] <= column) lo = m;
    else hi = m - 1;
  }
  return lo;
}

Pos LineLayout::nearest(int r, double column) const {
  const Pos i = index(r, static_cast<long long>(std::max(0.0, column)));
  if (i >= size() || i >= lastPosition(r)) return i;
  return column > x[static_cast<std::size_t>(i)] + widths[static_cast<std::size_t>(i)] / 2.0 ? i + 1 : i;
}

LineLayout layoutLine(std::wstring_view text, const std::vector<std::uint32_t>& offsets, int tabWidth, int wrapLimit,
                      const TableLine* table) {
  LineLayout l;
  layoutLine(l, text, offsets, tabWidth, wrapLimit, table);
  return l;
}

void layoutLine(LineLayout& l, std::wstring_view text, const std::vector<std::uint32_t>& offsets, int tabWidth, int wrapLimit,
                const TableLine* table) {
  l.rowStarts.clear();
  l.fills.clear();
  const Pos n = offsets.empty() ? 0 : static_cast<Pos>(offsets.size()) - 1;
  // 数百万字の行を打つたびに置き直すので、先に大きさを取って書き込む
  l.x.resize(static_cast<std::size_t>(n) + 1);
  l.widths.resize(static_cast<std::size_t>(n));
  l.rowStarts.push_back(0);
  const int tab = std::max(1, tabWidth);
  long long logical = 0;  // 論理行の頭からの桁（タブの位置の基準）
  int col = 0;            // 表示行の中の桁
  auto padAt = [&](Pos i) {
    if (!table) return 0;
    const auto it = table->padding.find(i);
    return it == table->padding.end() ? 0 : it->second;
  };
  const bool fill = table && table->separator;
  for (Pos i = 0; i < n; ++i) {
    if (!table) {
      // タブでない ASCII の続きは、表示行の残りの分をまとめて置く（下の 1 字ずつと同じ結果。数百万字の行で効く）
      const Pos room = wrapLimit > 0 ? std::max<Pos>(0, wrapLimit - col) : n;
      const Pos stop = std::min<Pos>(n, i + room);
      const std::uint32_t* const at = offsets.data();
      int* const xs = l.x.data();
      int* const ws = l.widths.data();
      Pos j = i;
      for (; j < stop; ++j) {
        const std::uint32_t o = at[j];
        if (at[j + 1] - o != 1 || text[o] >= 0x80 || text[o] == L'\t') break;
        xs[j] = col++;
        ws[j] = 1;
      }
      if (j > i) {
        logical += j - i;
        i = j - 1;  // for の ++i で次の字へ
        continue;
      }
    }
    const std::size_t a = offsets[static_cast<std::size_t>(i)], b = offsets[static_cast<std::size_t>(i) + 1];
    const int pad = padAt(i);
    // ASCII・かな・漢字の 1 字は表を引かない（とても長い行で効く。cellWidth と同じ値）
    int w;
    if (b - a != 1) {
      w = cellWidth(text.substr(a, b - a));
    } else {
      const wchar_t c = text[a];
      if (c < 0x80)
        w = c == L'\t' ? tab - static_cast<int>((logical + pad) % tab) : 1;
      else if ((c >= 0x3041 && c <= 0x33FF) || (c >= 0x4E00 && c <= 0x9FFF))
        w = 2;
      else
        w = cellWidth(text.substr(a, 1));
    }
    if (wrapLimit > 0 && col + pad + w > wrapLimit && i > l.rowStarts.back()) {
      l.rowStarts.push_back(i);
      col = 0;
    }
    if (fill && pad > 0) l.fills.push_back({col, col + pad});
    l.x[static_cast<std::size_t>(i)] = col + pad;
    l.widths[static_cast<std::size_t>(i)] = w;
    col += pad + w;
    logical += pad + w;
  }
  const int last = padAt(n);
  if (fill && last > 0) l.fills.push_back({col, col + last});
  l.x[static_cast<std::size_t>(n)] = col + last;
}

}  // namespace nem::core
