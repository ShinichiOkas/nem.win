// NemScript: 外部ツールの状態の画面（W-28）の WebView2 の行と、JavaScript を起こせないときのコマンドの応答。
#pragma once

#include "NemCore/Editor.h"

#include <functional>
#include <string>

namespace nem {

// この PC の WebView2 ランタイムの版。無ければ空（ブラウザは起こさない）。
std::wstring webView2RuntimeVersion();

// 起動した nem の JavaScript の様子（NemWin が答える）。
struct ScriptRuntimeStatus {
    bool running = false;       // 非表示の WebView2 が JS を評価できる
    std::wstring loadSummary;   // 同梱の JS・init.js の読み込みの誤り（無ければ空）
    std::wstring modesDirectory; // 同梱の JS の置き場（見つからなければ空）
};

// webview2 の行の調べ方を差す。
void registerWebView2ToolProbe(Editor& ed, std::function<ScriptRuntimeStatus()> status);

// WebView2 を起こせなかったとき: eval-expression・load-file を「定義されていない」でなく、原因を言う誤りで登録する。
//   既に本実装があるものは触らない。
void registerUnavailableScriptCommands(CommandRegistry& registry);

} // namespace nem
