// 導入した nem の自己検査（build.ps1 が置き先の nem.exe を起こす）。
//   環境変数 NEM_INSTALL_CHECK=<報告を書くファイル> があるときだけ、窓を作らず・単一インスタンスの口も開けずに
//   「この exe がどこの同梱の JS を読むか」と「全部が誤りなく読めるか」を調べて報告を書き、終わる。
//   本体の起動と同じ Loader::bundledModesDirectory・ScriptHost・Bindings・Loader を使う（置き場の探し方を写して持たない）。
//   ~/.nem（init.js・custom.json）は読まない・書かない。シェルへの登録・クリップボード・外からの口にも触らない。
#pragma once

#include <optional>

namespace nem::win {

// NEM_INSTALL_CHECK が無ければ nullopt（ふだんの起動を続ける）。あれば検査を走らせ、プロセスの終了コード（0: 合格、1: 不合格）を返す。
//   報告（UTF-8・LF・タブ区切り）: exe / modes-dir / script（ok・failed）/ file <名前> <ok・unread・error> [文言] / result（ok・ng）
std::optional<int> runInstallCheckIfRequested();

} // namespace nem::win
