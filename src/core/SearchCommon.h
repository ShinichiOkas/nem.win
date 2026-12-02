// 検索の共通の小さな部品（SearchCommands.cpp の isearch・検索コマンドと、QueryReplace.cpp の置換が使う）。
#pragma once

#include <optional>
#include <string>

#include "nem/core/Editor.h"

namespace nem::core {

// 検索から置換へ（isearch-query-replace）: 次の query-replace・query-replace-regexp の from の既定。1 回使ったら消える
inline std::optional<std::wstring>& queryReplacePrefill() {
  static std::optional<std::wstring> v;
  return v;
}

inline text::SearchSpec makeSpec(const std::wstring& pattern, bool regex, bool backward) {
  text::SearchSpec s;
  s.pattern = pattern;
  s.regex = regex;
  s.backward = backward;
  s.caseFold = !text::patternHasUppercase(pattern, regex);
  return s;
}

// from から 1 件。読めないパターンは NemError。
inline std::optional<text::Match> findOne(Buffer& b, const text::SearchSpec& spec, Pos from, Pos limit) {
  auto r = text::search(b.text, spec, from, limit);
  if (!r.status.isOk()) throw NemError(r.status.message);
  return r.value;
}

}  // namespace nem::core
