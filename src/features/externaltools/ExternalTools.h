// 外部の道具（外部の実行ファイル・外部の仕組み）の状態の画面と、依存が足りないときの失敗の表示（W-28・役 N）。
// main の src/NemCore/ExternalTools・ExternalPrograms の載せ替え。画面は M-x customize-external-tools（*Customize External Tools*）。
// 調べる間も画面を止めない: すぐ分かること（ファイルの有無）はその場で返し、時間のかかること（版の取得・接続）は
//   行の deferred に包んで裏のスレッドで走らせる。
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "nem/core/Editor.h"

namespace nem::core::tools {

// 行の状態。表示は [未確認]・[確認中]・[使える]・[一部使えない]・[使えない]。
enum class ToolState { Unchecked, Checking, Ok, Partial, Missing };

// 裏で調べた結果。
struct ToolLater {
  std::wstring value;                // 行の値を置き換える
  std::optional<ToolState> state;    // 行の持ち主の状態を、これより悪ければこれにする（Missing > Partial > Ok）
  std::vector<std::wstring> fixes;   // 足す「直し方」
};

// 画面の 1 行（`    <label>: <value>`）。option があれば設定項目の行で、RET でその項目の customize を開く。
struct ToolLine {
  std::wstring label;
  std::wstring value;
  std::wstring option;
  std::function<ToolLater()> deferred;  // 参照を持たず値だけを捕まえる（裏のスレッドで走る）
  bool unusable = false;                // 見つかったが起こせないファイル
};

struct ToolReport {
  ToolState state = ToolState::Unchecked;
  std::vector<ToolLine> lines;
  std::vector<std::wstring> fixes;
  ToolLine& add(std::wstring label, std::wstring value) {
    ToolLine l;
    l.label = std::move(label);
    l.value = std::move(value);
    lines.push_back(std::move(l));
    return lines.back();
  }
};

struct ToolEntry {
  std::wstring id, title, commands;
  std::function<ToolReport(Editor&, const std::wstring& directory)> probe;  // 中核のスレッドで走る
};

// 9 行（画面の順）。coreGrepDefault は同梱の JS が読み込まれる前の grep-command の宣言の既定。
std::vector<ToolEntry> toolEntries(const std::wstring& coreGrepDefault);

// ---- 外部の実行ファイル（cmd.exe が起こすときと同じ見つけ方: 走らせるディレクトリ → PATH、拡張子は PATHEXT）
std::optional<std::wstring> findProgram(const std::wstring& name, const std::wstring& directory = L"");
std::wstring firstCommandWord(const std::wstring& commandLine);
// 先頭の語が、cmd の内部コマンドでもなく、directory と PATH のどこにも無ければ、その語。調べるのは先頭の語だけ。
std::optional<std::wstring> missingProgram(const std::wstring& commandLine, const std::wstring& directory);
// 見つかった実行ファイルの 1 行（場所と版。起こせない .exe は起こさず「壊れている」と書く）
ToolLine programLine(const std::wstring& label, const std::wstring& path);

}  // namespace nem::core::tools

namespace nem::core {

// 失敗の表示に足す文: コマンドの先頭の道具が無ければ「<語> が見つかりません（PATH）。M-x customize-external-tools」。
// 分からない・見つかるなら空。M-x grep・compile・M-!・M-| の失敗が使う。
std::wstring missingToolNote(const std::wstring& commandLine, const std::wstring& directory);

}  // namespace nem::core
