// NemCore: 中核が知る依存の行の宣言と調べ方（W-28）。
//   行はここで全部宣言する（並びが画面の順）。AI の 3 行は NemAssist、WebView2 の行は NemScript が調べ方を差す。
#include "NemCore/Editor.h"

namespace nem {

void registerExternalToolProbes(Editor& ed) {
    ExternalTools& t = *ed.externalTools;
    t.declare(L"grep", L"grep（git grep／findstr）", L"grep、*grep* の g、AI と MCP の grep");
    t.declare(L"shell", L"シェルのコマンド（cmd.exe）", L"shell-command（M-!）、shell-command-on-region（M-|）");
    t.declare(L"terminal", L"端末（ConPTY とシェル）", L"terminal、shell、shell-command の末尾 &、terminal-*");
    t.declare(L"compile", L"ビルド（compile の既定コマンドと道具）", L"compile、recompile、next-error");
    t.declare(L"webview2", L"WebView2 ランタイム（JavaScript）", L"init.js と同梱の JS（色付け・字下げ・AI の組）、eval-expression、load-file、preview-buffer");
    t.declare(L"llm", L"AI の提供元（選択中）", L"llm、ai、llm-select-provider、llm-set-model、llm-list-models");
    t.declare(L"ollama", L"ollama（ローカルの LLM）", L"提供元を ollama にした llm、ai");
    t.declare(L"llm-keys", L"クラウドの AI の API キー", L"llm-set-api-key、提供元を anthropic・openai・gemini・grok にした llm、ai");
    t.declare(L"remote", L"外からの口（nem-mcp・nem-agent）", L"nem-mcp（Claude Code などの MCP）、nem-agent");
}

} // namespace nem
