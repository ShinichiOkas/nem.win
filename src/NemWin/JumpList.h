// NemWin: ジャンプリスト（os-integration.md・W-25）。
//   タスクバーの nem の右クリックに、タスク「新しい窓」と「最近使ったファイル」を出す。
//   タスクの引数は W-25 の文法だけ（`nem.exe` を引数なしで起こす＝新しい窓。独自の `--…` は作らない）。
//   最近使ったファイルは SHAddToRecentDocs（ファイルを開く・保存するたび）。OS が自動の「最近」の区分に出す
//   （ファイルの関連付け〈FileAssoc.h〉が登録済みで、exe に AppUserModelID が付いているときに出る）。
//
// main.cpp への配線（3 行）:
//   1. `#include "NemWin/JumpList.h"`。wWinMain の先頭（窓を作る前）で `nem::jumplist::setAppUserModelId();`
//   2. 窓を出した後に `nem::jumplist::rebuild(nem::assoc::currentExePath());`（失敗しても起動は続ける。戻りの文を echo に）
//   3. find-file／save-buffer の本体の後（ExecuteHooks::afterBody か Editor 側）で `nem::jumplist::noteRecentFile(path);`
#pragma once

#include <string>

namespace nem::jumplist {

// AppUserModelID（パッケージ ID を持たない exe の識別子。ジャンプリスト・トースト〈W-26〉で共用）。
constexpr const wchar_t* kAppUserModelId = L"nem.win";

// いまのプロセスに AppUserModelID を付ける（SetCurrentProcessExplicitAppUserModelID）。窓を作る前に呼ぶ。
// 失敗しても致命ではない（ジャンプリストの「最近」が出ないだけ）。戻りは成功か。
bool setAppUserModelId();

// ジャンプリストを作り直す（ICustomDestinationList）。
//   タスク: 「新しい窓」= `"<exe>"`（引数なし・W-25）
//   区分: 自動の「最近」（KDC_RECENT）を出す
// 成功なら空、失敗なら理由の文（HRESULT の 16 進を含む）。COM は中で CoInitializeEx する（既に初期化済みなら RPC_E_CHANGED_MODE を無視）。
std::wstring rebuild(const std::wstring& exePath);

// 最近使ったファイルに加える（SHAddToRecentDocs・SHARD_PATHW）。開く・保存するたびに呼ぶ。
// path は絶対パス。空なら何もしない。関連付けが無い拡張子は OS が無視することがある（W-24 の測定の手掛かり）。
void noteRecentFile(const std::wstring& path);

// 最近使ったファイルを全部消す（SHAddToRecentDocs に nullptr）。設定の「履歴を消す」から呼ぶ想定。
void clearRecentFiles();

} // namespace nem::jumplist
