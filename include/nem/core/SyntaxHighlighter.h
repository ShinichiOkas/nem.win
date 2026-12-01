// 色付けの本体（nem/Highlight.h・役 C）を中核の口 core::Highlighter につなぐ物。実装は src/text/CoreHighlighter.cpp（NemCore の部品）。
// 使い方（役 A）:
//   auto h = makeSyntaxHighlighter();  SyntaxHighlighter* syntax = h.get();  editor.setHighlighter(std::move(h));
//   nem.defineMajorMode: syntax->define(name, spec の "syntax"（無ければ null）) を呼び、誤りなら「<name>: <message>」で
//     例外にしてモードを登録しない。定義し直したら、そのモードのバッファに当て直す（既存の rehighlight）。
//   nem.highlight(code, lang): syntax->html(editor, code, lang)
#pragma once
#include <memory>
#include <optional>

#include "nem/Highlight.h"
#include "nem/core/Editor.h"

namespace nem::core {

class SyntaxHighlighter : public Highlighter {
 public:
  // モードの色付けの規則（options-modes §3.1 の形）。spec が null なら規則を外す。
  virtual Status define(const std::wstring& mode, const Value& spec) = 0;
  // 規則だけを確かめる（モードを登録する前の検査）
  virtual Status check(const Value& spec) const = 0;
  virtual std::wstring html(Editor& ed, const std::wstring& code, const std::wstring& lang) = 0;
  // モードの規則（親をたどる）のコメントの書き方・語の記号。規則が無ければ nullopt。
  virtual std::optional<text::SyntaxInfo> info(Editor& ed, const std::wstring& mode) = 0;
  // 行 n がコードブロックの中で始まるか（表を探すときに除く・display.md §6.1）
  virtual bool inCodeBlock(Editor& ed, Buffer& b, LineNo n) = 0;
  // 規則を定義し直すたびに増える（規則から作った覚えを捨てる判定に使う）
  virtual std::uint64_t generation() const = 0;
};

std::unique_ptr<SyntaxHighlighter> makeSyntaxHighlighter();

}  // namespace nem::core
