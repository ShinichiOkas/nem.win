// 段落（mark-paragraph・fill-paragraph）と auto-fill（features §13）。
#include <algorithm>

#include "EditCommon.h"

namespace nem::core {
namespace {

bool isSpaceChar(wchar_t c) { return c == L' ' || c == L'\t' || c == 0x00A0 || c == 0x3000 || (c >= 0x2000 && c <= 0x200A); }

std::wstring trimSpaces(const std::wstring& s) {
  std::size_t a = 0, z = s.size();
  while (a < z && isSpaceChar(s[a])) ++a;
  while (z > a && isSpaceChar(s[z - 1])) --z;
  return s.substr(a, z - a);
}

// 全角（最初の Unicode スカラー値が U+1100 以上。幅 2）
bool isWide(const std::wstring& g) {
  if (g.empty()) return false;
  unsigned int c = g[0];
  if (c >= 0xD800 && c <= 0xDBFF && g.size() > 1) c = 0x10000 + ((c - 0xD800) << 10) + (g[1] - 0xDC00);
  return c >= 0x1100;
}

long long columnsOf(const std::wstring& s) {
  long long n = 0;
  for (const auto& g : edit::graphemes(s)) n += isWide(g) ? 2 : 1;
  return n;
}

// ^[ \t]*(?:(?://+|#+|;+|>+|\*|--)[ \t]?)?
std::wstring fillPrefix(const std::wstring& line) {
  auto blank = [](wchar_t c) { return c == L' ' || c == L'\t'; };
  std::size_t i = 0;
  while (i < line.size() && blank(line[i])) ++i;
  auto run = [&](wchar_t c) {
    std::size_t j = i;
    while (j < line.size() && line[j] == c) ++j;
    return j;
  };
  std::size_t end = i;
  if (line.compare(i, 2, L"//") == 0) end = run(L'/');
  else if (i < line.size() && (line[i] == L'#' || line[i] == L';' || line[i] == L'>')) end = run(line[i]);
  else if (i < line.size() && line[i] == L'*') end = i + 1;
  else if (line.compare(i, 2, L"--") == 0) end = i + 2;
  if (end > i && end < line.size() && blank(line[end])) ++end;
  return line.substr(0, end);
}

// 段落 = 空白だけの行で区切った行の塊（0 始まりの行）。ポイントが空の行なら次の段落。
std::optional<std::pair<LineNo, LineNo>> paragraphLines(const Buffer& b) {
  const LineNo count = b.text.lineCount();
  auto blank = [&](LineNo l) { return edit::blankLine(b.lineText(l)); };
  LineNo l = b.currentLine();
  while (l < count && blank(l)) ++l;
  if (l >= count) return std::nullopt;
  LineNo s = l, t = l;
  while (s > 0 && !blank(s - 1)) --s;
  while (t + 1 < count && !blank(t + 1)) ++t;
  return std::make_pair(s, t);
}

long long fillColumn(Editor& ed) { return std::max<long long>(10, ed.optionInt(L"fill-column", 70)); }

void fillParagraph(Editor& ed) {
  Buffer& b = ed.working();
  const auto range = paragraphLines(b);
  if (!range) return;
  const long long width = fillColumn(ed);
  std::vector<std::wstring> lines;
  for (LineNo l = range->first; l <= range->second; ++l) lines.push_back(b.lineText(l));

  const std::wstring first = fillPrefix(lines[0]);
  std::wstring prefix = first;
  if (lines.size() >= 2) {
    const std::wstring second = fillPrefix(lines[1]);
    auto marks = [](std::wstring p) {
      std::erase_if(p, [](wchar_t c) { return c == L' ' || c == L'\t'; });
      return p;
    };
    if (marks(first).rfind(marks(second), 0) == 0) {
      prefix = second;
    } else {
      std::size_t n = 0;
      while (n < first.size() && n < second.size() && first[n] == second[n]) ++n;
      prefix = first.substr(0, n);
    }
  }

  // 行をつなぐ（全角どうしの境は空白を入れない）
  std::wstring joined;
  for (const auto& l : lines) {
    const std::wstring body = trimSpaces(l.substr(fillPrefix(l).size()));
    if (body.empty()) continue;
    if (!joined.empty()) {
      const auto before = edit::graphemes(joined);
      const auto after = edit::graphemes(body);
      if (!(isWide(before.back()) && isWide(after.front()))) joined += L" ";
    }
    joined += body;
  }

  // 語に割る（全角の文字は 1 字ずつ）
  std::vector<std::pair<std::wstring, bool>> tokens;  // {語, 前に空白}
  std::wstring word;
  bool space = false;
  auto flush = [&] {
    if (!word.empty()) {
      tokens.emplace_back(word, space);
      word.clear();
      space = false;
    }
  };
  for (const auto& g : edit::graphemes(joined)) {
    if (g == L" ") {
      flush();
      space = true;
    } else if (isWide(g)) {
      flush();
      tokens.emplace_back(g, space);
      space = false;
    } else {
      word += g;
    }
  }
  flush();

  std::wstring out;
  std::wstring cur = first;
  long long curWidth = columnsOf(first);
  bool empty = true;
  for (const auto& [word_, spaceBefore] : tokens) {
    const std::wstring add = (empty || !spaceBefore ? std::wstring() : std::wstring(L" ")) + word_;
    const long long addWidth = columnsOf(add);
    if (!empty && curWidth + addWidth > width) {
      out += cur + L"\n";
      cur = prefix + word_;
      curWidth = columnsOf(cur);
    } else {
      cur += add;
      curWidth += addWidth;
    }
    empty = false;
  }
  if (!empty) out += cur;

  const Pos start = b.text.lineStart(range->first);
  const Pos end = b.text.lineEnd(range->second);
  if (b.substring(start, end) != out) b.replace(start, end, out);
  b.setPoint(start + text::graphemeCount(out));
}

// 打った後、行の頭からポイントまでの幅が fill-column を超えたら折る
void autoFill(Editor& ed) {
  Buffer& b = ed.working();
  if (b.isMinibuffer || !ed.modes().minorEnabled(L"auto-fill-mode", b.id)) return;
  const long long width = fillColumn(ed);
  for (int guard = 0; guard < 100; ++guard) {
    const LineNo line = b.currentLine();
    const Pos start = b.text.lineStart(line);
    const std::wstring head = b.substring(start, b.point());
    if (columnsOf(head) <= width) return;
    const auto gs = edit::graphemes(head);
    const std::wstring prefix = fillPrefix(b.lineText(line));
    const std::size_t prefixCount = static_cast<std::size_t>(text::graphemeCount(prefix));
    long long column = 0;
    std::optional<std::size_t> at;  // 折る位置（この書記素の前）
    for (std::size_t i = 0; i < gs.size(); ++i) {
      const bool isBlank = gs[i] == L" " || gs[i] == L"\t";
      if (i > prefixCount && column <= width && (isBlank || isWide(gs[i]))) at = i;
      column += isWide(gs[i]) ? 2 : 1;
    }
    if (!at) return;
    std::size_t from = *at, to = *at;
    while (to < gs.size() && (gs[to] == L" " || gs[to] == L"\t")) ++to;
    while (from > prefixCount && (gs[from - 1] == L" " || gs[from - 1] == L"\t")) --from;
    const Pos point = b.point();
    const Pos size = b.size();
    b.replace(start + static_cast<Pos>(from), start + static_cast<Pos>(to), L"\n" + prefix);
    b.setPoint(point + (b.size() - size));
  }
}

}  // namespace

void registerFillCommands(Editor& ed) {
  Editor* e = &ed;
  edit::implementModifying(ed, L"fill-paragraph", [e](const CallContext&) { fillParagraph(*e); });
  ed.implement(L"mark-paragraph", [e](const CallContext&) {
    Buffer& b = e->working();
    const auto range = paragraphLines(b);
    if (!range) throw NemError(L"段落がありません");
    b.setPoint(b.text.lineStart(range->first));
    b.setMark(std::min(b.size(), b.text.lineEnd(range->second) + 1));
    b.markActive = true;
    return Value::null();
  });
  // auto-fill は self-insert-command の本体の後ろに足す
  if (Command* c = ed.commands().findMutable(L"self-insert-command")) {
    auto body = c->body;
    if (body)
      c->body = [e, body](const CallContext& ctx) {
        Value r = body(ctx);
        autoFill(*e);
        return r;
      };
  }
}

}  // namespace nem::core
