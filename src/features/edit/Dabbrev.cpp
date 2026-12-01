// M-/ dabbrev-expand（features §7）。
#include <set>

#include "EditCommon.h"

namespace nem::core {
namespace {

struct State {
  BufferId buffer;
  Pos start = 0;
  std::wstring prefix;
  std::vector<std::wstring> candidates;
  std::size_t index = 0;
};

bool wordChar(const std::wstring& g, const std::wstring& extra) {
  return edit::letterOrDigit(g) || (g.size() == 1 && extra.find(g[0]) != std::wstring::npos);
}

struct Word {
  Pos position;
  Pos length;
  std::wstring text;
};

std::vector<Word> wordsOf(const std::vector<std::wstring>& gs, const std::wstring& extra) {
  std::vector<Word> out;
  std::size_t i = 0;
  while (i < gs.size()) {
    if (!wordChar(gs[i], extra)) {
      ++i;
      continue;
    }
    std::size_t j = i;
    std::wstring w;
    while (j < gs.size() && wordChar(gs[j], extra)) w += gs[j++];
    out.push_back({static_cast<Pos>(i), static_cast<Pos>(j - i), w});
    i = j;
  }
  return out;
}

void put(Buffer& b, Pos start, Pos end, const std::wstring& s) {
  b.replace(start, end, s);
  b.setPoint(start + text::graphemeCount(s));
}

void expand(Editor& ed, std::optional<State>& state) {
  Buffer& b = ed.working();
  // 続けて押したら次の候補へ
  if (state && ed.lastCommand() == L"dabbrev-expand" && state->buffer == b.id) {
    State s = *state;
    const std::wstring cur = s.candidates[s.index];
    const Pos curEnd = s.start + text::graphemeCount(cur);
    if (curEnd <= b.size() && b.substring(s.start, curEnd) == cur && b.point() == curEnd) {
      ++s.index;
      const bool spent = s.index >= s.candidates.size();
      put(b, s.start, curEnd, spent ? s.prefix : s.candidates[s.index]);
      if (spent) {
        state.reset();
        throw NemError(L"No further dynamic expansion for ‘" + s.prefix + L"’ found");
      }
      state = s;
      return;
    }
  }
  state.reset();

  std::wstring extra = L"_";
  if (const auto info = edit::syntaxInfoOf(ed, b)) extra += info->extraWordChars;
  const std::vector<std::wstring> here = edit::graphemes(b.allText());
  const Pos point = b.point();
  Pos start = point;
  while (start > 0 && wordChar(here[static_cast<std::size_t>(start - 1)], extra)) --start;
  const std::wstring prefix = b.substring(start, point);
  if (prefix.empty()) throw NemError(L"No dynamic expansion for “” found");

  std::set<std::wstring> seen = {prefix};
  std::vector<std::wstring> candidates;
  auto take = [&](const std::wstring& w) {
    if (w.rfind(prefix, 0) == 0 && seen.insert(w).second) candidates.push_back(w);
  };
  std::vector<Word> before, after;
  for (const Word& w : wordsOf(here, extra)) {
    if ((w.position < point && w.position + w.length > start) || w.position == start) continue;
    (w.position < start ? before : after).push_back(w);
  }
  for (auto it = before.rbegin(); it != before.rend(); ++it) take(it->text);
  for (const Word& w : after) take(w.text);
  for (Buffer* other : ed.bufferList()) {
    if (other->id == b.id || other->internal || (!other->name.empty() && other->name[0] == L' ')) continue;
    const BufferModeState* m = ed.modes().findState(other->id);
    if (m && m->terminal) continue;
    if (other->size() > 2'000'000) continue;
    for (const Word& w : wordsOf(edit::graphemes(other->allText()), extra)) take(w.text);
  }
  if (candidates.empty()) throw NemError(L"No dynamic expansion for ‘" + prefix + L"’ found");

  put(b, start, point, candidates[0]);
  state = State{b.id, start, prefix, std::move(candidates), 0};
}

}  // namespace

void registerDabbrevCommands(Editor& ed) {
  Editor* e = &ed;
  auto state = std::make_shared<std::optional<State>>();
  edit::implementModifying(ed, L"dabbrev-expand", [e, state](const CallContext&) { expand(*e, *state); });
}

}  // namespace nem::core
