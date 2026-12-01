// NemCore: キー名（keys.md の表記）→ 端末へ送るバイト列（terminal.md §7.2・§7.3・§7.5）。
// 窓・Buffer・ConPTY に依存しない純粋な変換。
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace nem {

// キー名（`C-a`・`<up>`・`S-<f5>`・`M-RET`・`hello` など。前置きの順は C- M- S- s-）をバイト列にする。
// appCursor は DECCKM（修飾なしの矢印・Home・End を ESC O で送る）。
// 送れないキー（`<help>`・`<f13>` 以上・`S-<backtab>`・`C-<数字>`・表にない `C-<記号>`・`s-` 付き）は nullopt。
// W-22: `C-S-<文字>` は Shift を落として `C-<文字>` と同じバイトにする。
std::optional<std::string> terminalKeyBytes(std::wstring_view key, bool appCursor);

// 文字列を UTF-8 にしてそのまま（terminal-send-string。改行の変換・囲みはしない）。
std::string terminalStringBytes(std::wstring_view text);

// 貼り付け（§7.5）: \r\n と \n を \r にし、bracketed なら ESC [ 200 ~ と ESC [ 201 ~ で囲む。
std::string terminalPasteBytes(std::wstring_view text, bool bracketed);

} // namespace nem
