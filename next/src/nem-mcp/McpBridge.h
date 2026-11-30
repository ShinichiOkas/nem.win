// nem-mcp: JSON-RPC（MCP の stdio）1 メッセージを nem の口へ取り次ぐ（remote-mcp.md §3）。
// main.cpp（標準入出力の入口）と nem-selftest（直接呼ぶ）が共有する。
#pragma once

#include <string>

namespace nem_mcp {

// 1 つの JSON-RPC メッセージ（UTF-8・LF なし）を処理して応答（UTF-8・LF なし）を返す。
// 答えないとき（id の無い通知・JSON として読めない行）は空文字列。
// socketPath は nem の口（NEM_SOCKET か既定の %USERPROFILE%\.nem\nem.sock）。
// 状態はツール名の対応表（MCP の名前 → コマンド名。tools/list のたびに作り直す）だけ。
std::string handleMessage(const std::wstring& socketPath, const std::string& lineUtf8);

// 対応表を空にする（検査用）。
void resetToolNames();

} // namespace nem_mcp
