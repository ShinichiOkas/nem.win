// comment-line（C-x C-;）と comment-dwim（M-;）（features §14）。書き方はメジャーモードの色付けの規則から取る。
#include <algorithm>

#include "EditCommon.h"

namespace nem::core {
namespace {

std::size_t indentOf(const std::wstring& s) {
  std::size_t i = 0;
  while (i < s.size() && (s[i] == L' ' || s[i] == L'\t')) ++i;
  return i;
}

void commentLines(Editor& ed, long long count) {
  Buffer& b = ed.working();
  const auto info = edit::syntaxInfoOf(ed, b);
  std::wstring open, close;
  if (info && !info->lineComment.empty()) {
    open = info->lineComment.front();
  } else if (info && !info->blockOpen.empty()) {
    open = info->blockOpen;
    close = info->blockClose;
  }
  if (open.empty()) throw NemError(L"このモードにはコメントの書き方がありません");

  const LineNo total = b.text.lineCount();
  LineNo first = b.currentLine(), last = first;
  bool fromRegion = false;
  if (b.markActive) {
    if (auto r = b.region(); r && r->second > r->first) {
      first = b.text.lineOf(r->first);
      last = b.text.lineOf(r->second - 1);
      fromRegion = true;
    }
  }
  if (!fromRegion) last = std::min<LineNo>(total - 1, first + std::max<long long>(1, count) - 1);

  std::vector<LineNo> targets;
  bool all = true;
  std::size_t shallow = static_cast<std::size_t>(-1);
  for (LineNo l = first; l <= last; ++l) {
    const std::wstring line = b.lineText(l);
    if (edit::blankLine(line)) continue;
    const std::size_t in = indentOf(line);
    targets.push_back(l);
    shallow = std::min(shallow, in);
    if (line.compare(in, open.size(), open) != 0) all = false;
  }
  // 下の行から直す（上の行の位置がずれない）
  for (auto it = targets.rbegin(); it != targets.rend(); ++it) {
    const std::wstring line = b.lineText(*it);
    const Pos start = b.text.lineStart(*it);
    if (all) {
      const std::size_t in = indentOf(line);
      std::size_t end = in + open.size();
      if (end < line.size() && line[end] == L' ') ++end;
      std::wstring out = line.substr(0, in) + line.substr(end);
      if (!close.empty() && out.size() >= close.size() && out.compare(out.size() - close.size(), close.size(), close) == 0) {
        out.resize(out.size() - close.size());
        if (!out.empty() && out.back() == L' ') out.pop_back();
      }
      b.replace(start, b.text.lineEnd(*it), out);
    } else {
      // 字下げは空白とタブだけなので、書記素の数と UTF-16 の長さが同じ
      if (!close.empty()) b.insert(b.text.lineEnd(*it), L" " + close);
      b.insert(start + static_cast<Pos>(shallow), open + L" ");
    }
  }
  b.markActive = false;
  if (!fromRegion) {
    if (last + 1 < b.text.lineCount()) b.setPoint(b.text.lineStart(last + 1));
    else b.setPoint(b.size());
  }
}

}  // namespace

void registerCommentCommands(Editor& ed) {
  Editor* e = &ed;
  edit::implementModifying(ed, L"comment-line", [e](const CallContext& c) { commentLines(*e, c.integer(L"count", 1)); });
  edit::implementModifying(ed, L"comment-dwim", [e](const CallContext&) { commentLines(*e, 1); });
}

}  // namespace nem::core
