// 編集コマンドの残り（役 I）の部品の中だけで使う共通の口。
#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "nem/core/Editor.h"
#include "nem/core/SyntaxHighlighter.h"

namespace nem::core {

void registerRegisterCommands(Editor& ed);
void registerFillCommands(Editor& ed);
void registerDabbrevCommands(Editor& ed);
void registerMacroCommands(Editor& ed);
void registerCommentCommands(Editor& ed);
void registerGotoCommands(Editor& ed);

namespace edit {

// バッファのメジャーモードの色付けの規則（コメントの書き方・語の記号）
inline std::optional<text::SyntaxInfo> syntaxInfoOf(Editor& ed, const Buffer& b) {
  auto* h = dynamic_cast<SyntaxHighlighter*>(ed.highlighter());
  const BufferModeState* state = ed.modes().findState(b.id);
  if (!h || !state) return std::nullopt;
  return h->info(ed, state->major);
}

// 書記素の並び
inline std::vector<std::wstring> graphemes(const std::wstring& s) {
  std::vector<std::wstring> out;
  text::Text t(s);
  const Pos n = t.size();
  out.reserve(static_cast<std::size_t>(n));
  for (Pos i = 0; i < n; ++i) out.push_back(t.substring(i, i + 1));
  return out;
}

// 語の文字（文字・数字。かな・漢字・代用対を含む）
inline bool letterOrDigit(const std::wstring& g) {
  if (g.empty()) return false;
  const wchar_t ch = g[0];
  if (IS_HIGH_SURROGATE(ch)) return true;
  WORD type = 0;
  if (!GetStringTypeW(CT_CTYPE1, &ch, 1, &type)) return false;
  if (type & (C1_ALPHA | C1_DIGIT)) return true;
  return (ch >= 0x3040 && ch <= 0x30FF) || (ch >= 0x4E00 && ch <= 0x9FFF);
}

inline bool blankLine(const std::wstring& s) {
  for (wchar_t c : s)
    if (!(c == L' ' || c == L'\t' || c == 0x00A0 || c == 0x3000 || (c >= 0x2000 && c <= 0x200A))) return false;
  return true;
}

// 本体を入れて、読み取り専用のバッファでは本体の前に拒む（commands.md §7）
inline Command& implementModifying(Editor& ed, const wchar_t* name, std::function<void(const CallContext&)> body) {
  Command& c = ed.implement(name, [body](const CallContext& ctx) {
    body(ctx);
    return Value::null();
  });
  c.modifying = true;
  return c;
}

}  // namespace edit
}  // namespace nem::core
