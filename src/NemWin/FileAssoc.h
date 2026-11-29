// NemWin: ファイルの関連付けと URL スキーム `nemac:` の登録（W-6・W-24・os-integration.md）。
//   初回起動時に `HKCU\Software\Classes` へ書く（install.bat では触らない・W-24）。管理者権限は要らない。
//   既に同じ値なら書かない（起動のたびにレジストリを汚さない）。
//   利用者の「既定のアプリ」（UserChoice）は OS が守っていてスクリプトからは書けないので、ここでは触らない
//   （利用者が設定アプリ ms-settings:defaultapps で選ぶ）。
//
// main.cpp への配線（3 行）:
//   1. `#include "NemWin/FileAssoc.h"`
//   2. 窓を出した後（最初の nem のときだけ）に `nem::assoc::registerIfNeeded(nem::assoc::currentExePath());`
//   3. 戻り値の RegisterResult を起動のまとめ（echo）に出す: 書いた件数・失敗の文（失敗しても起動は続ける）
#pragma once

#include <string>
#include <vector>

namespace nem::assoc {

// ProgID（`HKCU\Software\Classes\<ProgID>`）。文書の種類は 1 つにまとめる（テキストならどの拡張子も同じ開き方）。
constexpr const wchar_t* kProgId = L"nem.win.file";
// URL スキーム（W-6: 両版とも nemac）。
constexpr const wchar_t* kUrlScheme = L"nemac";

// 登録する拡張子（W-24: 同梱モードが知る物。先頭の `.` 付き）。
const std::vector<std::wstring>& extensions();

// いまの exe の絶対パス（GetModuleFileNameW）。
std::wstring currentExePath();

// 書く値の設計（HKCU\Software\Classes の下）:
//   <ProgId>                       (Default)="nem テキスト"  FriendlyTypeName  (任意)
//   <ProgId>\DefaultIcon           (Default)="<exe>,0"
//   <ProgId>\shell\open\command    (Default)="\"<exe>\" \"%1\""          ← W-25 の文法（ファイルだけ。独自の `--…` は作らない）
//   .ext\OpenWithProgids           <ProgId>=""                            ← 「プログラムから開く」の候補に載る（既定は奪わない）
//   Applications\nem.exe\shell\open\command  (Default)="\"<exe>\" \"%1\""  ← 「プログラムから開く」の一覧に nem を出す
//   Applications\nem.exe\SupportedTypes      .ext=""（各拡張子）
//   <Scheme>                       (Default)="URL:nem"  "URL Protocol"=""
//   <Scheme>\shell\open\command    (Default)="\"<exe>\" \"%1\""          ← %1 に nemac://open?… が入る（Launch.h の parseNemacUrl）

struct RegisterResult {
    int written = 0;                  // 実際に書いた値の数（既に同じなら数えない）
    int unchanged = 0;                // 既に同じだった値の数
    std::vector<std::wstring> errors; // 書けなかった値（キー\名前: 理由）。空なら成功
    bool ok() const { return errors.empty(); }
};

// 必要な値だけを書く。exePath は絶対パス（引用は中で付ける）。dryRun なら読むだけで書かず、written に「書くはずの数」を入れる。
// この PC では実行しない（役の制約）。selftest も dryRun だけを通す。
RegisterResult registerIfNeeded(const std::wstring& exePath, bool dryRun = false);

// 全部登録済みか（dryRun で written == 0 と同じ意味。起動のたびに呼んでよい）。
bool isRegistered(const std::wstring& exePath);

// 登録を外す（HKCU の自分の鍵だけ。OpenWithProgids の自分の値と Applications\nem.exe・<ProgId>・<Scheme>）。
// 設定の「関連付けを外す」から呼ぶ想定。ほかのアプリの値には触らない。
RegisterResult unregister();

// shell\open\command の値（検査用: `"<exe>" "%1"`）。
std::wstring openCommandFor(const std::wstring& exePath);

} // namespace nem::assoc
