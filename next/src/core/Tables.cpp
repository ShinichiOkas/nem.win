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

// 行 1 つの測り。行の字だけで決まるので、その行が書き換わるまで使い回す（大きい表を打鍵のたびに読み直さない）
struct RowInfo {
  bool pipe = false;       // エスケープされていない | を含む（表の塊の行）
  bool measured = false;   // ここから下を測った
  bool separator = false;  // 区切りの行の形
  std::size_t prefix = 0;  // 頭の終わり
  int prefixWidth = 0;
  struct Span {
    std::uint32_t from = 0, to = 0;
    int width = 0;
    bool closed = false;
  };
  std::vector<Span> cells;
};

// | を含む行が続く塊 [first, last] の中の表。列の幅と寄せは表の全部の行で決まる
struct Block {
  LineNo first = 0, last = 0;
  LineNo separator = -1;  // 無ければ表ではない
  int prefixWidth = 0;
  std::vector<int> widths;
  std::vector<Align> aligns;
};

struct Cache {
  bool valid = false;
  Version version = 0;
  std::wstring mode;
  std::uint64_t rules = 0;
  bool align = false;      // このモードは表をそろえる
  bool codeBlock = false;  // コードブロックのある規則
  std::vector<std::shared_ptr<RowInfo>> rows;  // 添字は行。測っていない行は空。書き換えた行は本文の差分で捨てる
  std::vector<Block> blocks;                   // この版で調べた塊
  std::map<LineNo, std::shared_ptr<const TableLine>> lines;  // この版で尋ねられた行（表でなければ nullptr）
};

// 本文の差分で、行ごとの測りを今の本文の行にそろえる
void followChanges(const Buffer& b, Cache& c) {
  const std::size_t count = static_cast<std::size_t>(b.text.lineCount());
  if (!c.rows.empty()) {
    bool truncated = false;
    for (const nem::text::Change& change : b.text.changesSince(c.version, truncated)) {
      const std::size_t first = static_cast<std::size_t>(change.firstLine);
      const std::size_t removed = static_cast<std::size_t>(change.linesRemoved);
      if (first + removed > c.rows.size()) {
        c.rows.clear();
        break;
      }
      const auto at = c.rows.begin() + static_cast<std::ptrdiff_t>(first);
      const auto next = c.rows.erase(at, at + static_cast<std::ptrdiff_t>(removed));
      c.rows.insert(next, static_cast<std::size_t>(change.linesInserted), nullptr);
    }
    if (truncated) c.rows.clear();
  }
  if (c.rows.size() != count) c.rows.assign(count, nullptr);
}

RowInfo& infoOf(const Buffer& b, Cache& c, LineNo n) {
  std::shared_ptr<RowInfo>& slot = c.rows[static_cast<std::size_t>(n)];
  if (!slot) {
    slot = std::make_shared<RowInfo>();
    slot->pipe = hasPipe(b.text.lineText(n));
  }
  return *slot;
}

const RowInfo& measuredOf(const Buffer& b, Cache& c, LineNo n) {
  RowInfo& info = infoOf(b, c, n);
  if (info.measured) return info;
  const Row row = rowOf(b, n);
  const Cells parsed = split(row);
  info.separator = isSeparator(row);
  info.prefix = parsed.prefix;
  info.prefixWidth = widthOf(row, 0, parsed.prefix);
  info.cells.reserve(parsed.cells.size());
  for (const Cell& cell : parsed.cells)
    info.cells.push_back({static_cast<std::uint32_t>(cell.from), static_cast<std::uint32_t>(cell.to),
                          widthOf(row, cell.from, cell.to), cell.closed});
  info.measured = true;
  return info;
}

// 行 n（| を含む）の塊を調べる
const Block& blockOf(Editor& ed, SyntaxHighlighter& syntax, Buffer& b, Cache& c, LineNo n) {
  for (const Block& k : c.blocks)
    if (n >= k.first && n <= k.last) return k;
  Block k;
  k.first = k.last = n;
  while (k.first > 0 && infoOf(b, c, k.first - 1).pipe) --k.first;
  while (k.last + 1 < b.text.lineCount() && infoOf(b, c, k.last + 1).pipe) ++k.last;
  for (LineNo l = k.first + 1; l <= k.last; ++l)
    if (measuredOf(b, c, l).separator && !(c.codeBlock && syntax.inCodeBlock(ed, b, l))) {
      k.separator = l;
      break;
    }
  if (k.separator >= 0) {
    for (LineNo l = k.separator - 1; l <= k.last; ++l) {  // 見出しから塊の終わりまで
      const RowInfo& info = measuredOf(b, c, l);
      k.prefixWidth = std::max(k.prefixWidth, info.prefixWidth);
      for (std::size_t i = 0; i < info.cells.size(); ++i) {
        if (i == k.widths.size()) k.widths.push_back(0);
        k.widths[i] = std::max(k.widths[i], info.cells[i].width);
      }
    }
    const Row separator = rowOf(b, k.separator);
    for (const Cell& cell : split(separator).cells) {
      const std::wstring t = squeeze(separator, cell);
      const bool l = !t.empty() && t.front() == L':', r = !t.empty() && t.back() == L':';
      k.aligns.push_back(l && r ? Align::Center : r ? Align::Right : Align::Left);
    }
  }
  c.blocks.push_back(std::move(k));
  return c.blocks.back();
}

// 表の行 n の置き方（尋ねられた行だけ作る）
std::shared_ptr<const TableLine> place(const Buffer& b, Cache& c, const Block& k, LineNo n) {
  if (k.separator < 0 || n < k.separator - 1) return nullptr;
  const RowInfo& info = measuredOf(b, c, n);
  auto table = std::make_shared<TableLine>();
  table->first = k.separator - 1;  // 見出し
  table->last = k.last;
  table->separator = n == k.separator;
  auto pad = [&](std::size_t at, int w) {
    if (w > 0) table->padding[static_cast<Pos>(at)] += w;
  };
  pad(info.prefix, k.prefixWidth - info.prefixWidth);
  const Row row = table->separator ? rowOf(b, n) : Row();
  for (std::size_t i = 0; i < info.cells.size(); ++i) {
    const RowInfo::Span& cell = info.cells[i];
    const int d = k.widths[i] - cell.width;
    if (d <= 0) continue;
    if (table->separator) {  // 線を伸ばすのは最後の "-" の後ろ（":" は端に残る）
      if (cell.closed) {
        std::size_t at = cell.to;
        for (std::size_t j = cell.to; j > cell.from; --j)
          if (is(row[j - 1], L'-')) {
            at = j;
            break;
          }
        pad(at, d);
      }
      continue;
    }
    switch (i < k.aligns.size() ? k.aligns[i] : Align::Left) {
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
  return table;
}

}  // namespace

std::shared_ptr<const TableLine> tableLine(Editor& ed, Buffer& b, LineNo n) {
  if (b.isMinibuffer || b.cells || n < 0 || n >= b.text.lineCount()) return nullptr;
  auto* syntax = dynamic_cast<SyntaxHighlighter*>(ed.highlighter());
  const BufferModeState* state = ed.modes().findState(b.id);
  if (!syntax || !state) return nullptr;
  Cache& c = b.ensure<Cache>(L"tables");
  if (!c.valid || c.version != b.text.version() || c.mode != state->major || c.rules != syntax->generation()) {
    if (!c.rows.empty()) followChanges(b, c);  // 前の版からの差分で測りを持ち越す
    c.lines.clear();
    c.blocks.clear();
    c.valid = true;
    c.version = b.text.version();
    c.mode = state->major;
    c.rules = syntax->generation();
    const auto info = syntax->info(ed, state->major);
    c.align = info && info->alignTables;
    c.codeBlock = info && info->codeBlock;
    if (!c.align)
      c.rows.clear();  // そろえないモードの間は測りを持たない
    else if (c.rows.size() != static_cast<std::size_t>(b.text.lineCount()))
      c.rows.assign(static_cast<std::size_t>(b.text.lineCount()), nullptr);
  }
  if (!c.align) return nullptr;
  if (const auto it = c.lines.find(n); it != c.lines.end()) return it->second;
  std::shared_ptr<const TableLine> placed;
  if (infoOf(b, c, n).pipe) placed = place(b, c, blockOf(ed, *syntax, b, c, n), n);
  c.lines[n] = placed;
  return placed;
}

}  // namespace nem::core
