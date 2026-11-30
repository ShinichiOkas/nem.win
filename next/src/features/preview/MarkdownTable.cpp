// 表の見分け方は同梱の markdown.js の mdBlocks と同じ（| を含む行の次が区切りの行。| を含む空でない行が続く間が表。
// コードのフェンス・HTML のコメント・先頭の YAML の中は表にしない）。`\|` は升の区切りにしない。引用（>）の中の表は元のまま。
// 本文の版が変わった時だけ全部の行を読み直し、バッファに覚える（描画のたびには引くだけ）。
#include "MarkdownTable.h"

#include <algorithm>
#include <cwctype>
#include <map>

namespace nem::core {
namespace {

struct Slice {
  std::size_t start = 0, end = 0;  // 行の中の UTF-16（前後の空白を除いた升の中身）
};

struct Entry {
  std::shared_ptr<const view::TableBlock> block;
  int row = 0;
  std::vector<Slice> cells;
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
      std::vector<Slice> cells = r == i + 1 ? std::vector<Slice>() : splitCells(text[r]);
      std::vector<std::wstring> row;
      for (const Slice& s : cells) row.push_back(text[r].substr(s.start, s.end - s.start));
      block->rows.push_back(std::move(row));
      slices.push_back(std::move(cells));
    }
    const std::shared_ptr<const view::TableBlock> shared = block;
    for (std::size_t r = i; r < end; ++r)
      c.lines[static_cast<LineNo>(r)] = Entry{shared, static_cast<int>(r - i), std::move(slices[r - i])};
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
  auto row = std::make_shared<view::TableRow>();
  row->block = it->second.block;
  row->row = it->second.row;
  const Pos ls = b.text.lineStart(n);
  const U16 u0 = b.text.toU16(ls);
  for (const Slice& s : it->second.cells) {
    view::TableCellSpan span;
    span.start = b.text.fromU16(u0 + static_cast<U16>(s.start)) - ls;
    span.end = b.text.fromU16(u0 + static_cast<U16>(s.end)) - ls;
    row->cells.push_back(span);
  }
  return row;
}

}  // namespace nem::core
