// 列の桁は端末と同じ勘定（全角は 2 桁）で決める。表の見分け方は同梱の markdown.js の mdBlocks と同じ（| を含む行の次が区切りの行。| を含む空でない行が続く間が表。
// コードのフェンス・HTML のコメント・先頭の YAML の中は表にしない）。`\|` は升の区切りにしない。引用（>）の中の表は元のまま。
// 本文の版が変わった時だけ全部の行を読み直し、バッファに覚える（描画のたびには引くだけ）。
#include "MarkdownTable.h"

#include <algorithm>
#include <cwctype>
#include <map>

#include "../terminal/TerminalEmulator.h"

namespace nem::core {
namespace {

struct Slice {
  std::size_t start = 0, end = 0;  // 行の中の UTF-16（前後の空白を除いた升の中身）
};

struct Entry {
  std::shared_ptr<const view::TableBlock> block;
  int row = 0;
  std::vector<Slice> cells;
  std::shared_ptr<const view::TableRow> drawn;
};

struct Cache {
  bool valid = false;
  Version version = 0;
  std::map<LineNo, Entry> lines;
};

bool isBlank(const std::wstring& s) {
  return std::all_of(s.begin(), s.end(), [](wchar_t c) { return iswspace(c) != 0; });
}

std::size_t firstNonSpace(const std::wstring& s) {
  std::size_t i = 0;
  while (i < s.size() && iswspace(s[i])) ++i;
  return i;
}

std::vector<Slice> splitCells(const std::wstring& s) {
  std::size_t from = firstNonSpace(s), to = s.size();
  while (to > from && iswspace(s[to - 1])) --to;
  if (from < to && s[from] == L'|') ++from;
  auto escaped = [&](std::size_t i) {
    std::size_t n = 0;
    while (i > n && s[i - 1 - n] == L'\\') ++n;
    return n % 2 == 1;
  };
  if (to > from && s[to - 1] == L'|' && !escaped(to - 1)) --to;
  std::vector<Slice> out;
  std::size_t a = from;
  for (std::size_t i = from; i <= to; ++i) {
    if (i < to && !(s[i] == L'|' && !escaped(i))) continue;
    std::size_t x = a, y = i;
    while (x < y && iswspace(s[x])) ++x;
    while (y > x && iswspace(s[y - 1])) --y;
    out.push_back({x, y});
    a = i + 1;
  }
  return out;
}

// 区切りの行: ^\s*\|?\s*:?-+:?\s*(\|\s*:?-+:?\s*)+\|?\s*$（升は 2 つ以上）
bool isDelimiter(const std::wstring& s) {
  std::size_t i = firstNonSpace(s);
  if (i < s.size() && s[i] == L'|') ++i;
  int cells = 0, bars = 0;
  auto spaces = [&] {
    while (i < s.size() && iswspace(s[i])) ++i;
  };
  while (true) {
    spaces();
    if (i < s.size() && s[i] == L':') ++i;
    std::size_t dashes = 0;
    while (i < s.size() && s[i] == L'-') ++i, ++dashes;
    if (dashes == 0) return false;
    if (i < s.size() && s[i] == L':') ++i;
    ++cells;
    spaces();
    if (i >= s.size()) break;
    if (s[i] != L'|') return false;
    ++i;
    ++bars;
    spaces();
    if (i >= s.size()) break;
  }
  return cells >= 2 && bars >= 1;
}

// 書記素 1 つの桁の数（端末と同じ勘定: 全角は 2・結合の字は 0。絵文字の表示の指定 U+FE0F は 2・タブは 1）
std::uint8_t graphemeColumns(const std::wstring& s, std::size_t from, std::size_t to) {
  if (from >= to || from >= s.size()) return 0;
  char32_t c = s[from];
  if (c >= 0xD800 && c <= 0xDBFF && from + 1 < to) c = 0x10000 + ((c - 0xD800) << 10) + (s[from + 1] - 0xDC00);
  for (std::size_t i = from; i < to && i < s.size(); ++i)
    if (s[i] == 0xFE0F) return 2;
  if (c == L'\t') return 1;
  return static_cast<std::uint8_t>(std::clamp(termCharWidth(c), 0, 2));
}

// 行の中の UTF-16 の範囲 [from, to) の書記素ごとの桁の数
std::vector<std::uint8_t> columnsOf(const Buffer& b, LineNo n, const std::wstring& line, Pos from, Pos to) {
  const U16 u0 = b.text.toU16(b.text.lineStart(n));
  std::vector<std::uint8_t> r;
  for (Pos p = from; p < to; ++p)
    r.push_back(graphemeColumns(line, static_cast<std::size_t>(b.text.toU16(p) - u0), static_cast<std::size_t>(b.text.toU16(p + 1) - u0)));
  return r;
}

// 見出し（#〜###### の後に空白）。markdown.js は表より先に見出しと読む
bool isHeading(const std::wstring& s) {
  std::size_t i = 0;
  while (i < s.size() && s[i] == L'#') ++i;
  return i >= 1 && i <= 6 && i < s.size() && iswspace(s[i]) != 0;
}

// コードのフェンスの開き（```・~~~）。違えば空
std::wstring fenceOf(const std::wstring& s) {
  const std::size_t i = firstNonSpace(s);
  if (s.compare(i, 3, L"```") == 0) return L"```";
  if (s.compare(i, 3, L"~~~") == 0) return L"~~~";
  return {};
}

void parse(Buffer& b, Cache& c) {
  c.lines.clear();
  std::vector<std::wstring> text;
  std::vector<Pos> starts;
  b.text.lines(0, b.text.lineCount(), text, starts);
  const std::size_t n = text.size();
  std::size_t i = 0;
  if (n > 0 && text[0] == L"---") {
    for (std::size_t j = 1; j < n; ++j)
      if (text[j] == L"---") {
        i = j + 1;
        break;
      }
  }
  while (i < n) {
    const std::wstring& line = text[i];
    if (const std::wstring fence = fenceOf(line); !fence.empty()) {
      ++i;
      while (i < n) {
        const std::wstring& l = text[i++];
        const std::size_t k = firstNonSpace(l);
        if (l.compare(k, 3, fence) == 0 && isBlank(l.substr(k + 3))) break;
      }
      continue;
    }
    const std::size_t head = firstNonSpace(line);
    if (line.compare(head, 4, L"<!--") == 0) {
      while (i < n && text[i].find(L"-->") == std::wstring::npos) ++i;
      ++i;
      continue;
    }
    if ((head < line.size() && line[head] == L'>') || isHeading(line) || line.find(L'|') == std::wstring::npos || i + 1 >= n ||
        !isDelimiter(text[i + 1])) {
      ++i;
      continue;
    }
    std::size_t end = i + 2;
    while (end < n && text[end].find(L'|') != std::wstring::npos && !isBlank(text[end])) ++end;
    auto block = std::make_shared<view::TableBlock>();
    for (const Slice& s : splitCells(text[i + 1])) {
      const std::wstring d = text[i + 1].substr(s.start, s.end - s.start);
      const bool left = !d.empty() && d.front() == L':', right = !d.empty() && d.back() == L':';
      block->aligns.push_back(left && right ? view::CellAlign::Center
                              : right       ? view::CellAlign::Right
                              : left        ? view::CellAlign::Left
                                            : view::CellAlign::None);
    }
    std::vector<std::vector<Slice>> slices;
    for (std::size_t r = i; r < end; ++r) {
      slices.push_back(splitCells(text[r]));
      const std::size_t k = firstNonSpace(text[r]);
      if (k < text[r].size() && text[r][k] == L'|') block->leadingBar = true;
    }
    // 列の桁の数は表の全部の行の最大。区切りの行は - が 1 つと : が残る分まで
    std::size_t columns = block->aligns.size();
    for (const auto& row : slices) columns = std::max(columns, row.size());
    block->widths.assign(columns, 1);
    for (std::size_t k = 0; k < block->aligns.size(); ++k) {
      const view::CellAlign al = block->aligns[k];
      block->widths[k] = al == view::CellAlign::Center ? 3 : al == view::CellAlign::None ? 1 : 2;
    }
    for (std::size_t r = i; r < end; ++r) {
      if (r == i + 1) continue;
      const LineNo n = static_cast<LineNo>(r);
      const Pos ls = b.text.lineStart(n);
      const U16 u0 = b.text.toU16(ls);
      const std::vector<Slice>& cells = slices[r - i];
      for (std::size_t k = 0; k < cells.size(); ++k) {
        int w = 0;
        for (std::uint8_t c1 : columnsOf(b, n, text[r], b.text.fromU16(u0 + static_cast<U16>(cells[k].start)),
                                         b.text.fromU16(u0 + static_cast<U16>(cells[k].end))))
          w += c1;
        block->widths[k] = std::max(block->widths[k], w);
      }
    }
    const std::shared_ptr<const view::TableBlock> shared = block;
    for (std::size_t r = i; r < end; ++r)
      c.lines[static_cast<LineNo>(r)] = Entry{shared, static_cast<int>(r - i), std::move(slices[r - i]), nullptr};
    i = end;
  }
}

}  // namespace

std::shared_ptr<const view::TableRow> markdownTableRow(Editor& ed, Buffer& b, LineNo n) {
  if (b.isMinibuffer) return nullptr;
  const Value mode = ed.modes().modeInfo(b.id);
  const Value* major = mode.get(L"major");
  if (!major) return nullptr;
  const std::vector<std::wstring> chain = ed.modes().chain(major->s);
  if (std::find(chain.begin(), chain.end(), L"markdown-mode") == chain.end()) return nullptr;
  const Value on = ed.options().value(L"markdown-table-display", b.id);
  if (on.isBool() && !on.b) return nullptr;
  Cache& c = b.ensure<Cache>(L"markdown-tables");
  if (!c.valid || c.version != b.text.version()) {
    parse(b, c);
    c.valid = true;
    c.version = b.text.version();
  }
  const auto it = c.lines.find(n);
  if (it == c.lines.end()) return nullptr;
  Entry& e = it->second;
  if (!e.drawn) {  // 行の描き方は初めて見えた時に作り、本文が変わるまで同じものを返す
    auto row = std::make_shared<view::TableRow>();
    row->block = e.block;
    row->row = e.row;
    const Pos ls = b.text.lineStart(n);
    const U16 u0 = b.text.toU16(ls);
    const std::wstring line = b.text.lineText(n);
    for (const Slice& sl : e.cells) {
      view::TableCellSpan span;
      const Pos from = b.text.fromU16(u0 + static_cast<U16>(sl.start)), to = b.text.fromU16(u0 + static_cast<U16>(sl.end));
      span.start = from - ls;
      span.end = to - ls;
      span.columns = columnsOf(b, n, line, from, to);
      row->cells.push_back(std::move(span));
    }
    e.drawn = std::move(row);
  }
  return e.drawn;
}

}  // namespace nem::core
