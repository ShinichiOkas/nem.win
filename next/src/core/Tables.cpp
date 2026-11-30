// display.md §6。表の見つけ方（§6.1）・行の割り方（§6.2）・幅と空ける位置（§6.3）。位置は行の中の書記素。
#include "Tables.h"

#include <algorithm>
#include <cwctype>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "nem/core/SyntaxHighlighter.h"

namespace nem::core {
namespace {

enum class Align { Left, Right, Center };

// 1 行を書記素に分けたもの
using Row = std::vector<std::wstring>;

Row rowOf(const Buffer& b, LineNo n) {
  const std::wstring text = b.text.lineText(n);
  const Pos ls = b.text.lineStart(n), le = b.text.lineEnd(n);
  const U16 u0 = b.text.toU16(ls);
  Row r;
  r.reserve(static_cast<std::size_t>(le - ls));
  std::size_t from = 0;
  for (Pos p = ls; p < le; ++p) {
    const std::size_t to = std::min(text.size(), static_cast<std::size_t>(b.text.toU16(p + 1) - u0));
    r.push_back(text.substr(from, to - from));
    from = to;
  }
  return r;
}

bool is(std::wstring_view g, wchar_t c) { return g.size() == 1 && g[0] == c; }
bool isSpace(std::wstring_view g) { return !g.empty() && (iswspace(g[0]) != 0 || g[0] == 0x3000 || g[0] == 0x00A0); }

// エスケープされていない |（直前の \ が偶数個）を含むか
bool hasPipe(const std::wstring& s) {
  bool escaped = false;
  for (const wchar_t c : s) {
    if (c == L'|' && !escaped) return true;
    escaped = c == L'\\' && !escaped;
  }
  return false;
}

struct Cell {
  std::size_t from = 0, to = 0;
  bool closed = false;  // 後ろに | がある
};
struct Cells {
  std::size_t prefix = 0;  // 頭（字下げと先頭の |）の終わり
  std::vector<Cell> cells;
};

Cells split(const Row& g) {
  std::vector<std::size_t> pipes;
  bool escaped = false;
  for (std::size_t i = 0; i < g.size(); ++i) {
    if (is(g[i], L'|') && !escaped) pipes.push_back(i);
    escaped = is(g[i], L'\\') && !escaped;
  }
  std::size_t indent = 0;
  while (indent < g.size() && (is(g[indent], L' ') || is(g[indent], L'\t'))) ++indent;
  std::size_t start = indent, first = 0;
  if (!pipes.empty() && pipes[0] == indent) {
    start = indent + 1;
    first = 1;
  }
  Cells r;
  r.prefix = start;
  for (std::size_t k = first; k < pipes.size(); ++k) {
    r.cells.push_back({start, pipes[k], true});
    start = pipes[k] + 1;
  }
  for (std::size_t i = start; i < g.size(); ++i)
    if (!isSpace(g[i])) {
      r.cells.push_back({start, g.size(), false});
      break;
    }
  return r;
}

// セルの字から空白を除いたもの
std::wstring squeeze(const Row& g, const Cell& c) {
  std::wstring t;
  for (std::size_t i = c.from; i < c.to; ++i)
    if (!isSpace(g[i])) t += g[i];
  return t;
}

// 区切りの行（|---|:--:|）
bool isSeparator(const Row& r) {
  bool dash = false, pipe = false;
  for (const std::wstring& g : r) {
    if (g.size() != 1 || std::wstring_view(L"|-: \t").find(g[0]) == std::wstring_view::npos) return false;
    dash = dash || g[0] == L'-';
    pipe = pipe || g[0] == L'|';
  }
  if (!dash || !pipe) return false;
  const Cells c = split(r);
  if (c.cells.empty()) return false;
  for (const Cell& cell : c.cells) {
    std::wstring t = squeeze(r, cell);
    if (!t.empty() && t.front() == L':') t.erase(0, 1);
    if (!t.empty() && t.back() == L':') t.pop_back();
    if (t.empty() || t.find_first_not_of(L'-') != std::wstring::npos) return false;
  }
  return true;
}

// 桁数（§1.1。タブは 1 と数える）
int widthOf(const Row& g, std::size_t from, std::size_t to) {
  int w = 0;
  for (std::size_t i = from; i < to; ++i) w += is(g[i], L'\t') ? 1 : cellWidth(g[i]);
  return w;
}

struct Cache {
  bool valid = false;
  Version version = 0;
  std::wstring mode;
  std::uint64_t rules = 0;
  bool align = false;      // このモードは表をそろえる
  bool codeBlock = false;  // コードブロックのある規則
  std::map<LineNo, std::shared_ptr<const TableLine>> lines;  // 調べた行（表でなければ nullptr）
};

// 行 [first, last]（| を含む行が続く塊）の中の表を覚える
void parseBlock(Editor& ed, SyntaxHighlighter& syntax, Buffer& b, Cache& c, LineNo first, LineNo last) {
  for (LineNo l = first; l <= last; ++l) c.lines[l] = nullptr;
  LineNo separator = -1;
  for (LineNo l = first + 1; l <= last; ++l)
    if (isSeparator(rowOf(b, l)) && !(c.codeBlock && syntax.inCodeBlock(ed, b, l))) {
      separator = l;
      break;
    }
  if (separator < 0) return;
  const LineNo top = separator - 1;  // 見出し
  std::vector<Row> rows;
  std::vector<Cells> parsed;
  for (LineNo l = top; l <= last; ++l) {
    rows.push_back(rowOf(b, l));
    parsed.push_back(split(rows.back()));
  }
  std::vector<int> prefixes, widths;
  int prefixWidth = 0;
  for (std::size_t n = 0; n < rows.size(); ++n) {
    prefixes.push_back(widthOf(rows[n], 0, parsed[n].prefix));
    prefixWidth = std::max(prefixWidth, prefixes.back());
    for (std::size_t k = 0; k < parsed[n].cells.size(); ++k) {
      if (k == widths.size()) widths.push_back(0);
      widths[k] = std::max(widths[k], widthOf(rows[n], parsed[n].cells[k].from, parsed[n].cells[k].to));
    }
  }
  const std::size_t sepIndex = static_cast<std::size_t>(separator - top);
  std::vector<Align> aligns;
  for (const Cell& cell : parsed[sepIndex].cells) {
    const std::wstring t = squeeze(rows[sepIndex], cell);
    const bool l = !t.empty() && t.front() == L':', r = !t.empty() && t.back() == L':';
    aligns.push_back(l && r ? Align::Center : r ? Align::Right : Align::Left);
  }
  for (std::size_t n = 0; n < rows.size(); ++n) {
    auto table = std::make_shared<TableLine>();
    table->first = top;
    table->last = last;
    table->separator = n == sepIndex;
    auto pad = [&](std::size_t at, int w) {
      if (w > 0) table->padding[static_cast<Pos>(at)] += w;
    };
    pad(parsed[n].prefix, prefixWidth - prefixes[n]);
    for (std::size_t k = 0; k < parsed[n].cells.size(); ++k) {
      const Cell& cell = parsed[n].cells[k];
      const int d = widths[k] - widthOf(rows[n], cell.from, cell.to);
      if (d <= 0) continue;
      if (n == sepIndex) {  // 線を伸ばすのは最後の "-" の後ろ（":" は端に残る）
        if (cell.closed) {
          std::size_t at = cell.to;
          for (std::size_t i = cell.to; i > cell.from; --i)
            if (is(rows[n][i - 1], L'-')) {
              at = i;
              break;
            }
          pad(at, d);
        }
        continue;
      }
      switch (k < aligns.size() ? aligns[k] : Align::Left) {
        case Align::Left:
          if (cell.closed) pad(cell.to, d);
          break;
        case Align::Right:
          pad(cell.from, d);
          break;
        case Align::Center:
          pad(cell.from, d / 2);
          if (cell.closed) pad(cell.to, d - d / 2);
          break;
      }
    }
    c.lines[top + static_cast<LineNo>(n)] = std::move(table);
  }
}

}  // namespace

std::shared_ptr<const TableLine> tableLine(Editor& ed, Buffer& b, LineNo n) {
  if (b.isMinibuffer || b.cells || n < 0 || n >= b.text.lineCount()) return nullptr;
  auto* syntax = dynamic_cast<SyntaxHighlighter*>(ed.highlighter());
  const BufferModeState* state = ed.modes().findState(b.id);
  if (!syntax || !state) return nullptr;
  Cache& c = b.ensure<Cache>(L"tables");
  if (!c.valid || c.version != b.text.version() || c.mode != state->major || c.rules != syntax->generation()) {
    c.lines.clear();
    c.valid = true;
    c.version = b.text.version();
    c.mode = state->major;
    c.rules = syntax->generation();
    const auto info = syntax->info(ed, state->major);
    c.align = info && info->alignTables;
    c.codeBlock = info && info->codeBlock;
  }
  if (!c.align) return nullptr;
  if (const auto it = c.lines.find(n); it != c.lines.end()) return it->second;
  if (!hasPipe(b.text.lineText(n))) {
    c.lines[n] = nullptr;
    return nullptr;
  }
  LineNo first = n, last = n;
  while (first > 0 && hasPipe(b.text.lineText(first - 1))) --first;
  while (last + 1 < b.text.lineCount() && hasPipe(b.text.lineText(last + 1))) ++last;
  parseBlock(ed, *syntax, b, c, first, last);
  return c.lines[n];
}

}  // namespace nem::core
