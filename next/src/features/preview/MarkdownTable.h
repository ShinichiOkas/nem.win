// 編集画面で Markdown の表をそろえて描くための表の読み取り（decisions.md W-31。Windows 版だけ。表示だけで本文は変えない）。
#pragma once
#include <memory>

#include "nem/core/Editor.h"

namespace nem::core {

// 行 n が markdown-mode の表の行で、設定 markdown-table-display が真なら、その行の描き方。ほかは nullptr。
std::shared_ptr<const view::TableRow> markdownTableRow(Editor& ed, Buffer& b, LineNo n);

}  // namespace nem::core
