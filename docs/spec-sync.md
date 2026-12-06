# 共通仕様への各実装の適合状況（旧: 仕様の追跡表）

共通仕様の置き場は **1 か所**（nem.mac の `docs/spec/`。nem.win には `docs/spec/` にバイト単位の写しがある）で、OS ニュートラルである。OS の差分は各実装の `docs/osdepend/` にある。したがって、この表は「どちらの仕様が正か」を追う表ではなく、**各実装が共通仕様にどこまで適合しているか**（共通仕様に入っているが、ある実装が未適合の物）を 1 件 1 行で追う表である。内部の作り方は載せない。表の「Mac → Win」は **nem.win が追う物**、「Win → Mac」は **nem.mac が追う物**（共通仕様に入っている決定）と読む。

## この表の基準（2026-12-05 の時点）

| もの | 版 |
|---|---|
| nem.mac の最新（この表が調べた所まで） | `main` の [1497421](https://github.com/ShinichiOkas/nem.mac/commit/1497421)（仕様書バージョン 0.1.1。起動の引数の章 `cli.md` は 0.1.2 で要る・版は実装の追従時に上げる） |
| nem.win が合わせている nem.mac の版 | [1497421](https://github.com/ShinichiOkas/nem.mac/commit/1497421)（`main` の submodule の pin。起動の引数の章 `cli.md` と台本 `conformance/cli/` を含む写し〔仕様の版は 0.1.1 のまま。実装は未追従〕。仕様書バージョン 0.1.1〔`docs/spec/VERSION`。`M-x version`・`nem.specVersion`・nem-mcp の `serverInfo.version`・登録簿の `specVersion` に出る〕。`docs/spec/` の写しと共有 JS〔`Resources/scripts`〕はこの版。nem.win の検査が比べるのは `docs/spec/` の写しだけ） |
| nem.win の起動版 | `nem 0.1.67`（spec 0.1.1 に追従。以前の内容: `find-file` のパス途中 `~` 補完・`C-x 4` 系統 6 コマンド・起動時の窓位置デフォルト化・テーマ追従設定 `window-theme`・`auto-revert-buffer-mode` を含む。置いた時刻と commit は docs/todo.md の起動版の行） |

範囲は nem.win の作り直し（2026-11-30 以降）を中心にし、それより前に足して今も片側だけの物も入れた。nem.mac の 2026-11-30 の最初の固定の版（abb8b0b）より前の仕様は、両版の出発点なので載せていない。仕様書の nem.mac へのリンクは、すべて 72bc637 に固定してある。

## まず見る: 相手側にまだ反映されていないもの

| 向き | 件数 | 表 |
|---|---:|---|
| **Mac → Win**（nem.mac で変えた。nem.win の反映が要る） | 1 | [1](#1-mac--win-の反映が要る) |
| **Win → Mac**（決定済み。nem.win が先に実装した・実装の決定がある。nem.mac は未反映で、Mac も同じにする） | 64 | [2](#2-win--mac-の反映が要る決定済み) |
| **未決**（大原則・共通仕様・Emacs の慣習で決まらない物だけ。決まるまで両版とも今のまま） | 1 | [3](#3-未決) |
| 反映が済んでいるもの | 21 | [4](#4-反映が済んでいるもの) |
| Windows 固有（nem.mac は対象外） | 12 | [5](#5-windows-固有nemmac-は対象外) |

状態の語は [末尾](#追記の仕方)。issue は nem.win の [GitHub Issues](https://github.com/ShinichiOkas/nem.win/issues)。「mac」の付いた commit は nem.mac のもの。

## 1. Mac → Win の反映が要る

nem.mac の[変更の記録（nem.win が追うこと）][readme-log]の 72bc637 までの行は、[4](#4-反映が済んでいるもの) に移した。以降は次の 1 件。

| 番号 | 日付 | 側 | 何を追加・変更したか | 仕様書 | nem.win | nem.mac | issue・commit | 仕様の版 |
|---|---|---|---|---|---|---|---|---|
| S-102 | 12-07 | 両方（決定） | **起動の引数（コマンドライン）の章 `cli.md` を新設**: `--help`/`-h`・`--version`/`-V`（固定の文・版の表記 1 行を標準出力へ・終了コード 0）・不明なオプションと値の誤り（標準エラーに 1 行・終了コード 2）・`-q`・`-l`/`--load`・`-f`/`--funcall`・`--eval`/`--execute`・`--chdir`/`--cwd`・`+N[:M]`・`--`。オプションは AD-1 のコマンドへの口で、起動中の nem へ並べた順に取り次ぐ（`nemac://` に載せない）。`nem-mcp`・`nem-agent` も `--help`・`--version`。台本 `conformance/cli/*.json`（実行器は未対応） | 仕様: nem.mac [cli.md](https://github.com/ShinichiOkas/nem.mac/blob/1497421/docs/spec/cli.md)・[sync-spec 0.1.2](https://github.com/ShinichiOkas/nem.mac/blob/1497421/docs/spec/sync-spec.md) | 未実装（今の `parseArguments` は `-` 始まりを黙って飛ばす・`-q` と内部用の引数だけ） | 未実装（起動用のコマンドは `-q` だけ） | [#134][i134]・[#135][i135]・[#136][i136] | 0.1.2 |

## 2. Win → Mac の反映が要る（決定済み）

**ここの行は全部、決定済み**（2026-12-03 利用者「winで実装を決定したことはmacでも決定でなくてはならない」）。利用者が決めた・nem.win に実装して起動版に入れた・[nem.win の固有の決定（W-*）][wdec]に決定（仮を含む）がある、のどれかで、nem.mac は Mac も同じにする。nem.mac の側には、どれも起票していない。nem.win の側もまだ実装していない行（S-11・S-14・S-24・S-77と、2026-12-03 に未決から移した S-16〜S-62 のうち nem.win の欄が「未実装」の物）は、nem.win の欄に「未実装」と書いた。2026-12-03 に未決から移した行は、実装を「AD-1 の是正の後で実装」とした（全実装を AD-1 に従う形に直す作業が先）。**2026-12-03 に大原則（`CLAUDE.md`。[W-41][wdec]・[deviations.md](deviations.md)）で見直した**: S-26 は「Emacs のとおりに戻す」決定に直した。S-30・S-31・S-60・S-87 は、`CLAUDE.md` の決め方で書き直した（根拠は各番号の補足。共通仕様と矛盾しない決定で、Mac も同じにする）。S-58 は大原則 3 で決めた（コマンドの失敗は誤りとして返す）。S-88（`*Messages*`・mark ring）と S-90（nem.mac の仕様が Emacs と違える物）を足した。決まっていない行は[表 3](#3-未決)にある。**S-81〜S-86 は大原則 3（AD-1・AD-2）に反する実装（nem.mac の物も nem.win の物も）を直す行で、「逸脱」**（[deviations.md の逸脱の表](deviations.md#表-2-逸脱)）。nem.mac を直す項目で、nem.win は nem.mac の逸脱に追従しない。S-54・S-57 は共通仕様の文に合わせる行（コードの動きを文にする行ではない）。S-63 は Emacs の一次資料を読んで決定にした（表 2）。

| 番号 | 日付 | 側 | 何を追加・変更したか | 仕様書 | nem.win | nem.mac | issue・commit | 仕様の版 |
|---|---|---|---|---|---|---|---|---|
| [S-01](#s-01) | 11-30 | Win | コマンド `global-set-key`・`local-set-key` | 仕様書なし | 起動版 | 未反映（決定済み。Mac も同じにする） | [4619520][w-4619520]・[2f7ccfb][w-2f7ccfb] | 0.2 候補 |
| [S-02](#s-02) | 11-30 | Win | LLM の設定を `~/.nem/llm.json` に置く | [W-3][wdec]・[platform §4][p4] | 起動版 | 未反映（決定済み。Mac も同じにする） | [dc12e8d][w-dc12e8d] | 0.2 候補 |
| [S-11](#s-11) | 11-30 | 両方（決定） | エラー・grep の行の正規表現を Windows のパスと MSVC の形に広げる | [platform §4 W-12][p4] | 実装済み（2026-12-03。同梱の JS と生成物を nem.mac の 96f08e5 で直した。ボリューム名 `C:` と MSVC の `a.c(12,5):` を読む。台本 `scripts/external-test.ps1` の error-forms） | 未反映（決定済み。nem.mac の同梱の JS は直した〔96f08e5〕。Mac の取り込みは nem.mac の issue） | [96f08e5](https://github.com/ShinichiOkas/nem.mac/commit/96f08e5) | 未定 |
| S-12 | 11-30 | 両方（決定） | CP932 の変換表を Windows の表にそろえる | [platform §4 W-14][p4] | Windows の表を使う（仮） | 未反映（決定済み。Mac も同じにする） | — | 未定 |
| [S-13](#s-13) | 11-30 | 両方（決定） | 「現状」の振る舞いを GNU Emacs に寄せて直す（**項目と根拠は [S-90](#s-90) に一本化**） | [platform §4 W-16][p4] | nem.mac の現状に合わせている（仮。nem.mac を直すまで） | 未反映（決定済み。Mac も同じにする） | — | 未定 |
| S-14 | 11-30 | 両方（決定） | 端末内 AI の提供元の名前 `local-os` を足す | [platform §4 W-18][p4] | 実装済み・共通仕様に反映済み（2026-12-03。`local-os` を `apple` の別名として引数・`llm.json` で受ける。表示・補完の名前は `apple` のまま。台本 `scripts/external-test.ps1` の provider-alias。共通仕様 ai.md §1 に別名の節を足した〈nem.mac の仕様を直接直した〉） | 仕様は反映済み。実装は未（決定済み。Mac も同じにする: nem.mac の issue 8 に追従を起票） | — | 未定 |
| [S-15](#s-15) | 11-30 | Win | 外部ツールの状態の画面 `M-x customize-external-tools` | [共通仕様の文書][spec-ext]・[W-28][wdec] | 起動版 | 未反映（決定済み。Mac も同じにする） | [f553508][w-f553508]・[34724c1][w-34724c1] | 0.2 候補 |
| [S-16](#s-16) | 12-03 | 両方（決定） | 外部ツールが足りないときの `grep`・`compile` の失敗: 標準の文言（`exited abnormally with code N` など。仕様の必須）は変えず、案内（原因と `M-x customize-external-tools`）は**別の行として後ろに足す** | [共通仕様の文書][spec-ext]・[監査 features §3][au-feat] | 実装済み（2026-12-03。標準の文言は変えず、案内は別の行。エコーは改行つき・`*grep*`・`*compilation*` は終わりの行の続きの行。M-!・M-| も同じ。台本 `scripts/external-test.ps1`） | 未反映（決定済み。Mac も同じにする） | [34724c1][w-34724c1] | 0.2 候補 |
| [S-17](#s-17) | 11-30 | Win | 閉じるボタンの終了の問いの前に、検索・置換・ミニバッファを終える | 仕様書なし | 起動版 | 未反映（決定済み。Mac も同じにする） | [12dc4f6][w-12dc4f6] | 0.2 候補 |
| [S-18](#s-18) | 11-30 | Win | 未保存があれば、OS の終了・サインアウトを止めて理由を出す | [W-29][wdec] | 起動版（実際の終了では未確認） | 未反映（決定済み。Mac も同じにする） | [c7132a2][w-c7132a2] | 0.2 候補 |
| [S-19](#s-19) | 11-30 | Win | マウス: ミニバッファを押してポイントを置く・端末のホイールは指した窓へ | [W-30][wdec]・[display §8][d8] | 起動版（実物のマウスは未確認） | 未反映（決定済み。Mac も同じにする: 端末のホイール） | [23c62b8][w-23c62b8] | 0.2 候補 |
| [S-20](#s-20) | 12-03 | 両方（決定） | JS エンジンに依る振る舞いを測る台本（`24-js-engine`・データだけ）を、エンジンに依らない期待値で共通の台本に置く（エンジンの違いが出る点は仕様の側で決める） | [共通仕様の文書][spec-conf] | 実装済み（2026-12-03。共通の台本 `conformance/24-js-engine.json`〈10 段〉を nem.mac の仕様に置いた。nem.win の実行器で全段合格。nem.win 側の記録の台本 `tests/conformance-setup/s5-js-engine-v8.json` は共通の台本に置き換えて削除した） | 台本と決定は仕様に反映済み。Mac での通りは未確認（決定済み。Mac も同じにする: nem.mac の issue 8 に項目として起票。外れた段は仕様の決定のとおりに実装を直す） | [e1ca60e][w-e1ca60e] | 未定 |
| [S-24](#s-24) | 11-30 | 両方（決定） | 全体のキー割り当てと顔の既定を、コアから同梱の JS へ移す（時期未定） | [platform §4 の末尾の「保留」][p4] | 未実装（時期未定） | 未反映（決定済み。Mac も同じにする） | mac [5f9b2bb][m-5f9b2bb] | 未定 |
| [S-26](#s-26) | 12-03 | 両方（決定） | **Emacs のとおりに戻す**: API キーなどの伏せ字の入力欄（秘密入力）でも、`kill-region`・`kill-line`・`kill-word`・`backward-kill-word` は通常どおり kill ring に入れる（Emacs の `read-passwd` に kill ring を止める処理は無い）。「削除だけにする」という前の決定は、根幹ルールとの対立が書けないので取り下げた | [ai §2.4][a24] | 今も Emacs のとおり（前の決定は未実装だった） | 未反映（決定済み。Mac も同じにする: 秘密入力でも kill は通常どおり） | [#8][i8] | 0.2 候補 |
| [S-27](#s-27) | 12-03 | 両方（決定） | `warning` の顔の既定を、GNU Emacs と同じ**橙の太字**にする（番号 3 の黄をやめる）。明るいテーマでも暗いテーマでも読める | [options-modes §3.6][om36]・[生成物 modes][genmodes] | **実装済み（0.1.30・2026-12-03）**: `warning` は橙の太字（登録簿の顔と built-in の `faces.js` の宣言どおり。iface-diff の faces が突き合わせる） | 未反映（決定済み。Mac も同じにする） | [#20][i20] | 0.2 候補 |
| [S-28](#s-28) | 12-03 | Win（決定） | **JavaScript の実行の時間の上限は持つ**（nem.mac の AD-5 界面 12「JS の処理に時間の上限を設けて打ち切る」。nem.win は 30 秒）。直すのは、上限を超えた後に JS が全部使えなくなる不具合（#17）: 走っている JS を中断して JS の状態を回復する。`C-g` でも中断できるようにする | 仕様書なし（js-api §1「時間の上限は未実装（AD-5 界面 12 に予定）」を直す。[js-api §2][j22]に足す） | 実装済み（0.1.29・2026-12-03）: 上限 30 秒（`NEM_JS_TIMEOUT_MS` で試験用に縮める）を超えた JS・`C-g`（待つ間 100 ミリ秒ごとに見る）で中断した JS を打ち切り、`resetRealm` して built-in・user・init.js を読み直す（`Editor::recoverJs`）。読み直しでも止まれば諦めて JS を使えないままにする。WebView2 のプロセスが落ちた場合は回復しない（別件）。自動の打鍵（`keynow C-g`）で確かめた | 未反映（決定済み。nem.mac は上限が未実装。AD-5 界面 12 のとおり上限を足し、超えたら打ち切って JS の状態を回復する。`C-g` でも止められるようにする。Mac も同じにする） | [#17][i17] | 0.2 候補 |
| [S-29](#s-29) | 12-03 | 両方（決定） | `grep`（pattern を渡す呼び出しも）は非同期の子プロセスで走らせ、走っている間も打鍵に応じる（Emacs の `compilation-start`）。値が要る呼び出し（AI・MCP）は、打鍵を止めずに終わりを待って返す | [features §3][fe3] | 実装済み（0.1.41・2026-12-03）: `pattern` を渡す `grep` は非同期の子（`AsyncProcess`）で走り、外の口（MCP）・`M-x ai` のツールは応答を保留して終わりに返す（`Command::startAsync`・`Editor::callAsync`・口の `RemoteHost::callAsync`）。待つあいだも打鍵・他の要求・タイマー・描画は進む。JS の `nem.call`・`call-command` は同期の戻りなので主ループを回しながら待つ（`sleep-for` と同じ。キーは `C-g` だけ見る）。同時の呼び出し（再入）は独立で、`C-g` は待っている grep を全部止めて「`grep: 取り消されました`」で返す。自動の打鍵（`scripts/external-test.ps1`）と本物の口（`tests/remote/grep-async-check.ps1`）で確かめた | 未反映（決定済み。Mac も同じにする。Swift は未着手: 同期の `runShell` を非同期の子と応答の保留へ。nem.mac の仕様は features §3・remote-mcp §2.5 に足した） | [#25][i25] | 0.2 候補 |
| [S-32](#s-32) | 12-01 | Win | ファイル・文字のドラッグ＆ドロップと、メニュー「選択範囲を共有…」 | [OS 連携の対応表][os] | 起動版（D&D は利用者が確認。項目ごとと共有の画面は未確認） | 未反映（決定済み。Mac も同じにする。nem.mac の表では未着手） | [e3e9d7a][w-e3e9d7a] | 0.2 候補 |
| [S-33](#s-33) | 12-03 | 両方（決定） | 選んだ範囲の中から引くと、**選び直し**になる（文字は外へ出さない）。範囲を引きずるのは、設定項目 `mouse-drag-and-drop-region`（既定 `nil`。Emacs と同名・同じ既定）が真のときだけ 別のプログラムへ文字を引き出す動きは別の項目 `mouse-drag-and-drop-region-cross-program`（既定 `nil`）に当たる（#63・#64） | [OS 連携の対応表][os] | **実装済み（0.1.30）**: 設定項目 `mouse-drag-and-drop-region`・`-cross-program`（既定 `nil`）。範囲の中から引いても既定は選び直し。別のプログラムへ出すのは両方真のときだけ（Shell は `InputState.dragRegionOut` で見る）。Emacs の中で動かすのはコマンド `mouse-drag-and-drop-region`（台本 29 の event 段で確かめた）。OS のドラッグそのものは実機の確認が要る | 未反映（決定済み。Mac も同じにする） | [#13][i13]・[e3e9d7a][w-e3e9d7a] | 0.2 候補 |
| [S-34](#s-34) | 12-01 | Win | 長い処理が終わったことの通知（タスクバーの点滅・トースト） | [OS 連携の対応表][os] | 起動版（未確認） | 未反映（決定済み。Mac も同じにする。nem.mac の表では未着手） | — | 0.2 候補 |
| [S-36](#s-36) | 12-03 | 両方（決定） | 確かめの道具 `scripts/spec-diff.py` は、`--allow` を付けると引数の数の検査で落ちて使い物にならない。道具を直す（nem.mac） | [conformance §1][conf1] | 回り道で確かめている（`scripts/spec-allow-win.json`）。道具が直れば回り道をやめる | 未反映（決定済み。nem.mac の道具を直す） | [715d457][w-715d457] | 対象外（道具） |
| [S-37](#s-37) | 12-03 | 両方（決定） | 保存の前に、開いた後（保存した後）にファイルが外で書き換わっていないかを確かめ、書き換わっていたら「`<名前> has changed since visited or saved.  Save anyway? `」と yes/no で聞く（`no` なら「`Save not confirmed`」で保存しない）。`write-file`・「File to save in:」で既存のファイルを指したときも、Emacs と同じ問い（上書きの確認）が先に出る。訪れているバッファを最初に変更するときの確認（Emacs の `ask-user-about-supersession-threat`）は、この決定の第 2 段（実装済み 0.1.41） | [files-state §3.3][f33] | 第 1 段 実装済み（0.1.29・2026-12-03）: `save-buffer`（外で書き換わっていれば yes/no。対話でなければ誤り）・対話の `write-file` と「File to save in:」（既存のファイルなら y/n の上書きの確認）。問いは `yesOrNo`（ミニバッファ）と `y-or-n-p-insert-*`（キー状態）。台本 `tests/files-state/40-win-files-save.json`。第 2 段 実装済み（0.1.41・2026-12-03）: 最初の変更の前の `ask-user-about-supersession-threat`（キー状態 `supersession-threat`・コマンド `supersession-threat-yes`/`-no`/`-revert`/`-help`/`-other`。書き換えるコマンドの共通の入口に 1 か所）。台本 `tests/files-state/41-win-supersession.json`。nem.mac の追従を待たず仕様どおりに実装した（決定: 大原則 5。仕様が正）。**範囲の拡張（0.1.47）**: 確かめを `Buffer::prepareToModify`（バッファへのすべての変更の入口。Emacs の `prepare_to_modify_buffer`）に置き、`query-replace` の置換・JS の `nem.setBufferText`・`replace-text`・`apply-patch`・`create-file`・マウスの範囲の移動も確かめる（問えない経路は誤り `<名前> changed on disk; edit not confirmed`。`y` と答えた外の書き換えには再び問わない）。台本 `tests/files-state/42-win-supersession-paths.json` | 未反映（決定済み。Mac も同じにする） | [#1][i1] | 0.2 候補 |
| S-38 | 12-01 | 両方（決定） | 対話の `kill-buffer` が、ファイルを訪れて変更のあるバッファを閉じる前に「`Buffer <名前> modified; kill anyway? (yes/no/save and then kill) `」と聞く（Emacs の `kill-buffer--possibly-save`。対話でない呼び出しは聞かない） | [concepts §2.5][c25] | 実装済み（0.1.41・2026-12-03。nem.mac の追従を待たず仕様どおり。台本 `tests/files-state/41-win-supersession.json`） | 未反映（決定済み。Mac も同じにする。[nem.mac #7](https://github.com/ShinichiOkas/nem.mac/issues/7)） | [#2][i2] | 未定 |
| [S-39](#s-39) | 12-03 | 両方（決定） | 改行の判定を GNU Emacs と同じにする: 最初の 3 つの改行（CR LF か LF）がそろって CR LF なら `crlf`、そろって LF なら `lf`、混ざっていれば **`lf`（CR はそのまま文字として残る）**。混ざったファイルを、保存で CR LF にそろえない | [files-state §3.2][f32] | 実装済み（0.1.29・2026-12-03。`normalizeLineEndings` が最初の 3 つの改行で判定）。台本 `tests/files-state/40-win-files-save.json` | 未反映（決定済み。Mac も同じにする） | [#3][i3] | 0.2 候補 |
| [S-48](#s-48) | 12-03 | 両方（決定） | `nem.setBufferText` の後は、ファイルを訪れているバッファでは**変更あり**にする（Emacs の `insert`・`erase-buffer` と同じ）。ファイルの無い特殊なバッファ（`*Hanoi*` など）は今までどおり「変更なし」 | [js-api §3.1][j31] | 実装済み（0.1.29・2026-12-03）: ファイルを訪れているバッファは `set-buffer-text` の後も変更あり・ファイルの無い特殊なバッファは変更なし。`set-buffer-modified-p` を登録簿に足した。台本 `tests/files-state/40-win-files-save.json` | 未反映（決定済み。Mac も同じにする） | [#5][i5] | 0.2 候補 |
| [S-54](#s-54) | 12-03 | 両方（決定） | 仕様の文の直し（nem.mac）: `nem.highlight` の例の顔の名前を、options-modes §3.5 の規則（同じ見た目の顔は名前の順で最初の名前）に合わせて直す（コードの動き（見た目が同じ顔は名前の順で先の物。`f-builtin` になりうる）に合わせて書く | [js-api §3.4][j34] | nem.mac のコードと同じ作り（規則は共通仕様 §3.5 にある） | 未反映（決定済み。nem.mac の仕様の文を直す） | [11c835c][w-11c835c] | 対象外（文だけ） |
| [S-55](#s-55) | 12-03 | Win（決定） | 逐次検索の連打は GNU Emacs の `isearch-repeat` のとおり: 検索語が空なら前回の検索語を使う（文字列と正規表現で別々）、**失敗した後にもう一度 `C-s`（`C-r`）を押すと先頭（末尾）から回り込む**。nem.mac のコードを仕様の文に直す | [features §9][fe9] | 起動版（仕様の文のとおり）。コマンド化は S-81 の段 1（`isearch-repeat-forward`・`isearch-repeat-backward`。**決定**） | 未反映（決定済み。nem.mac のコードを仕様の文と Emacs に直す） | [c3c577b][w-c3c577b] | 0.2 候補 |
| [S-56](#s-56) | 12-03 | 両方（決定） | JS で定義したコマンドの宣言の戻り値の型の既定を `any` にする（Lisp の関数は値を返せる。`returnType` が `null` の宣言は、本当に値を返さないコマンドだけ）。`defineCommand` に `returnType` を書けるようにする | [commands §11.0][cm110] | 実装済み（0.1.29・2026-12-03）: `defineCommand` の第 4 引数 `{returnType}`。書かなければ登録簿に同じ名前があればその型（同梱の JS の既存の `null` は変えない）、無ければ `any` | 未反映（決定済み。Mac も同じにする） | [#18][i18] | 0.2 候補 |
| [S-57](#s-57) | 12-03 | 両方（決定） | 仕様の文の直し（nem.mac。共通仕様 options-modes §2.7 の必須の文に js-api §2.2 の表を合わせる。コードの動きを文にするのではない）: マイナーモードの `toggled` の誤りは、options-modes §2.7 と nem.mac のコードのとおり「入り切りを戻して、コマンドの誤りにする」。js-api §2.2 の表を直す | [js-api §2.2][j22]・[options-modes §2.7][om27] | nem.mac のコードと同じ | 未反映（決定済み。nem.mac の仕様の文を直す） | [a7a5a03][w-a7a5a03] | 対象外（文だけ） |
| [S-59](#s-59) | 12-01 | Win | 端末の直し 2 件（行を減らすときに残す側・複数セルの字の後ろの桁） | [terminal §3.9][t39] | 起動版 | 未反映（決定済み。Mac も同じにする） | [5abef9c][w-5abef9c]・[61281e7][w-61281e7] | 0.2 候補 |
| [S-61](#s-61) | 12-01 | Win | JS のコマンドが保存したマクロを置き換えたら、起動の知らせに出す | [platform §4 W-21][p4] | 起動版 | 未反映（決定済み。Mac も同じにする） | [a392aee][w-a392aee] | 0.2 候補 |
| [S-62](#s-62) | 12-03 | 両方（決定） | y/n・yes/no（`y-or-n-p`・`yes-or-no-p`・`read-char-choice` に当たる問い）の間は、コマンド名の入力と同じに、入力ソースを英字にする（日本語入力を閉じる） | [keys §7.2][k72] | 実装済み（0.1.29・2026-12-03）: `y-or-n-p` の状態と `yes-or-no-p` のミニバッファの間は `wantsASCIIInput`。自動の打鍵の dump の `ascii-input` で確かめた（`scripts/files-state-test.ps1`） | 未反映（決定済み。Mac も同じにする） | [#10][i10] | 0.2 候補 |
| [S-66](#s-66) | 12-02 | Win | `M-x version`（今動いているバイナリが最新かを確かめる） | [W-34][wdec] | 起動版 | 未反映（決定済み。Mac も同じにする。72bc637 の登録簿に無い） | [#35][i35]・[9e8d507][w-9e8d507] | 0.2 候補 |
| [S-67](#s-67) | 12-02 | Win | 版の表記 `nem 大版.小版.修正番号 (commit, 日時)`。大版.小版が同じなら同じ共通仕様に対応 | [版の表記](spec/features.md) | 起動版（`nem 0.1.1` から） | 未反映（決定済み。Mac も同じにする。[内容](spec/features.md#nemmac-も同じにする未反映)） | [#38][i38] | 0.2 候補 |
| [S-68](#s-68) | 12-02 | Win | Win で追加: 同梱のパッケージ（built-in package）`M-x tetris`（AI が作成）。nem.mac は未反映（同じファイルを置けば動く想定。Mac での確かめは未実施） | 仕様書なし（[作った記録](ai-tetris.md)） | 起動版（実物のキーボードでは未確認） | 未反映（決定済み。Mac も同じにする） | [#45][i45]・[3e4daed][w-3e4daed] | 0.2 候補 |
| S-69 | 12-02 | Win | JS から LLM を 1 回呼ぶ `nem.generate(request)`（Promise）と `nem.cancelGenerate(tag)`。ツールは実行せず JS が往復する。設定項目 `js-generate`（既定オン・利用者の決定 J-1）を 1 つ | [共通仕様の文書][spec-gen]・[W-35][wdec] | 起動版（0.1.6。本物の確認は ollama だけ。鍵の要る提供元は偽の応答のみ） | 未反映（決定済み。Mac も同じにする。nem.mac は未実装） | [#47][i47] | 未定 |
| [S-70](#s-70) | 12-02 | Win | Win で追加: 同梱のパッケージ（built-in package）`M-x doctor`（LLM とチャットする。Claude Code が作成）。名前だけ GNU Emacs の同名コマンドから借りた（中身は LLM とのチャット）。`nem.generate`（S-69）に依存するので、nem.mac は S-69 が入るまで動かない | 仕様書なし（`resources/scripts/doctor.js`・`tests/doctor/`） | 起動版（`nem 0.1.7`。実物のキーボードでは未確認） | 未反映（決定済み。Mac も同じにする。S-69 に依存） | [#49][i49] | 未定 |
| [S-71](#s-71) | 12-02 | Win | 利用者の JS の置き場 `~/.nem/scripts/`（設定項目 `user-scripts-directory`）と、起動の順（既定値 → custom.json → built-in package → **user package** → init.js → コマンドラインのファイル）。`custom.json` にだけ効く設定項目 `package-load-list` も同じ層 | [共通仕様の文書 §2][spec-pkg] | 起動版（`nem 0.1.8`。`package-load-list` は S-75） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-72](#s-72) | 12-02 | Win | パッケージのヘッダ（先頭の `//` コメントに `Version:`・`Package-Requires:`・`Keywords:`・`URL:`・`Author:`。Emacs の規約に倣う。ヘッダ無しの JS も有効） | [共通仕様の文書 §3][spec-pkg] | 起動版（`nem 0.1.8`。ヘッダの解析は `src/core/Packages.cpp`） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-73](#s-73) | 12-02 | Win | 必要な機能と版の宣言: `nem.features()`・`nem.specVersion`・機能ごとの版（`generate 1` のように。共通仕様の一部）。満たさないパッケージは読まず理由を出す | [共通仕様の文書 §4][spec-pkg] | 起動版（`nem 0.1.8`。機能 12 個を 1.0 で出発） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-74](#s-74) | 12-02 | Win | `nem.packages()`・`M-x list-packages`・`M-x describe-package`（`C-h P`）。同梱の JS `packages.js` | [共通仕様の文書 §3.2・§6][spec-pkg] | 起動版（`nem 0.1.8`。`C-h P` は nem.win では C-h が DEL なので `<f1> P`。`nem.packages()` の各行に `notes` を足した） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-75](#s-75) | 12-02 | Win | 起動の引数 `-q`・`--no-init-file`（init.js・custom.json・user package を読まない。Emacs と同じ名前）と、一部だけ止める設定項目 `package-load-list` | [共通仕様の文書 §5][spec-pkg] | 起動版（`nem 0.1.8`） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-76](#s-76) | 12-02 | Win | **分離設計**: 実行ファイル・共通仕様・機能・built-in package・user package・設定の版と更新の方法を分ける。**JS の追加・更新だけでは実行ファイルを作り直さず、修正番号も上げない** | [共通仕様の文書 §7][spec-pkg]・[版の表記](spec/features.md) | 起動版（`nem 0.1.8`。`scripts\deploy.ps1 -ScriptsOnly` で JS だけを配る。0.1.8 から JS だけでは上げない） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-77](#s-77) | 12-02 | 両方（決定） | パッケージ管理（Emacs の `package-install`・`package-archives`・`package-check-signature`・`package-upgrade`）は **v1 の範囲外**。名前・置き場（`package-user-dir`）だけ将来に予約 | [共通仕様の文書 §8][spec-pkg] | 決定どおり（範囲外。仕様 §8.2 が定めるのは名前の予約だけで、予約した名前は宣言しない・作らない。台本 `tests/files-state/44-win-reserved-package-names.json` が、予約の 10 の名前を呼ぶと誤りになることを確かめる） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-78](#s-78) | 12-02 | 両方（決定） | **用語の統一**（Emacs 文化に揃える）: library・package・built-in package・user package・feature。「拡張」「extension」「user-mode」を使わない | [共通仕様の文書 §1][spec-pkg] | 実装済み（0.1.47。共通仕様の文・同梱の JS の文言・nem.win のコードの文言と文書から、「拡張」「extension」「user-mode」を JS の意味で使う所を無くした。`extensions:`〔ファイルの拡張子〕・Windows の「パッケージ拡張」〔MSIX〕・端末の制御列の「拡張」は別の意味で残る） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-79](#s-79) | 12-03 | Win（決定） | **nem.mac の `modes` の撤廃・`scripts` への一本化**: JS のパッケージを入れる置き場の名前を `scripts` の 1 つにする。built-in は実行ファイルの隣（nem.win は `nem-resources\scripts\`、nem.mac は `nem.app/Contents/Resources/scripts/` とソースの `Resources/scripts/`）、user は `~/.nem/scripts/`。nem.win は旧 `nem-resources\modes\` を読まない | [共通仕様の文書 §2.1][spec-pkg]・[#52][i52] | 起動版（`nem 0.1.9`。00:30 に置いた） | **未反映（決定済み。Mac も同じにする）** | [#52][i52] | 0.2 候補 |
| [S-80](#s-80) | 12-03 | Win（決定） | **isearch の `C-w`**（Emacs の `isearch-yank-word-or-char`）: ポイント（後ろへの検索ではいまの一致の末尾）の語の終わりまで（語の直後なら次の語の終わりまで）、語でなければ 1 文字を検索語に足す。足した分は `DEL` が 1 まとまりで戻す。検索語に大文字が無ければ小文字にして足し、正規表現では記号を逃がす。以前は検索を終えて `kill-region` が走り、マークから先の本文が消えた | [features §9][spec-feat]・[#53][i53] | 起動版（`nem 0.1.10`。00:58 に置いた）。語の判定の条件は Emacs と同じに直した（[#61](https://github.com/ShinichiOkas/nem.win/issues/61)・0.1.16）。語の文字の定義だけ共通仕様（`_` を含む）で、Emacs と違う（[D-23](deviations.md)） | **未反映（決定済み。Mac も同じにする）** | [#53][i53] | 0.2 候補 |
| [S-81](#s-81) | 12-03 | 両方（決定） | **操作はすべて名前付きコマンドで、キーは割り当てにすぎない（AD-1・AD-2）**: 読み取りの状態（検索中・置換中・y/n・前置引数・`C-x e` の後の `e`・補完の SPC/?）を「キーマップを持つ一時の状態」に統一し、状態のキーマップ（`isearch`・`query-replace`・`y-or-n-p`・`universal-argument`・`kmacro-repeat`・`minibuffer-completion`）を登録簿の `keymaps` に載せ、各キーを Emacs と同名のコマンドに割り当てる。**段 1: isearch の 7 コマンド**（`isearch-repeat-forward`・`isearch-repeat-backward`・`isearch-delete-char`・`isearch-exit`・`isearch-abort`・`isearch-yank-word-or-char`・`isearch-printing-char`。`C-M-s`・`C-M-r` は検索の種類によらず繰り返す・`C-j`・`TAB` は検索語へ・検索外で呼ぶと誤り `isearch is not active`・マクロの記録は今のまま結果の `search-forward`） | [共通仕様の文書](spec/ad1-commands.md) §5・§6・[#54][i54] | 未実装（決定済み。段 1） | 未反映（決定済み。Mac も同じにする）。nem.mac の逸脱は `ISearch.swift` の `isearchHandle`・`Editor.swift` の `handleKey` | [#54][i54] | 0.2 候補 |
| [S-82](#s-82) | 12-03 | 両方（決定） | **段 2: query-replace の答え 9 つ**（`query-replace-act`・`-skip`・`-act-and-show`・`-act-and-exit`・`-exit`・`-automatic`・`-backup`・`-help`・`-quit`）・y-or-n-p（`y-or-n-p-insert-y/n/other`）・前置引数（`universal-argument-more`・`digit-argument`・`negative-argument` が `handleKey` を呼ばない）・kmacro の `e`・補完のキーマップ | [共通仕様の文書](spec/ad1-commands.md) §7 | 実装済み（0.1.23。台本 27・`bindings.js` の 5 つのキーマップ） | 未反映（決定済み。Mac も同じにする）。逸脱: `QueryReplace.swift`・`CommandSystem.swift`（`prefixHandleDigit`）・`Macros.swift`・`Editor.swift:482` | [#54][i54] | 0.2 候補 |
| [S-83](#s-83) | 12-03 | 両方（決定） | **段 3・4: 読み取りの `C-g`・`SPC` の比較を鍵の層の関数へ・端末の char モードの振り分けを端末のキーマップへ**（`terminal-char` のキーマップ。送出そのものは今のまま対象外） | [共通仕様の文書](spec/ad1-commands.md) §2.1・§9 | 段 3: 実装済み（0.1.20）。段 4: 実装済み（0.1.21、nem.win） | 未反映（決定済み。Mac も同じにする）。逸脱: `Editor.swift:384-398`・`EditingExtras.swift`・`Help.swift` | [#54][i54] | 0.2 候補 |
| [S-84](#s-84) | 12-03 | 両方（決定） | **段 5: マウス・窓・OS 連携をコマンドにする**: マウスをキー事象（`<down-mouse-1>` ほか）にして `mouse-set-point`・`mouse-set-region`・`mouse-select-window`・`mwheel-scroll` へ割り当て。窓の閉じる→`delete-frame {frame}`、OS からの open・起動引数→`find-file {path,line,column}`、共有・ドラッグ出し→`share-region`・`drag-region`（nem.win）。メニューは名前を呼ぶだけ（nem.mac は適合） | [共通仕様の文書](spec/ad1-commands.md) §8 | **実装済み**（0.1.18 窓・OS の open・メニュー・共有、0.1.25 マウス、0.1.28 端末のマウス、0.1.40 独立レビューの直し）。台本 29・regress の mouse-modeline-drag・mouse-wheel-coalesce | 未反映（決定済み。Mac も同じにする）。逸脱: `FrameView.swift`・`AppDelegate.swift`・`ExternalOpen.swift` | [#54][i54] | 0.2 候補 |
| [S-85](#s-85) | 12-03 | 両方（決定） | **段 6: JS API の直接操作をコマンド経由に**: `nem.gotoChar`・`nem.findFile`・`nem.message`・`nem.setBufferText`・`nem.insert` が登録簿のコマンドを呼ぶ。コマンド `message`・`set-buffer-text` を足す（js-api §3.1 の文を直す） | [共通仕様の文書](spec/ad1-commands.md) §8 | **実装済み（0.1.19〜0.1.22・2026-12-03）**。台本 31-js-api-commands | 未反映（決定済み。Mac も同じにする）。逸脱: `Scripting.swift:190-193`・`:224-227`・`:264-272` | [#54][i54] | 0.2 候補 |
| [S-86](#s-86) | 12-03 | Win（決定） | **再発防止 `scripts/ad1-check.ps1`**（R1 キー名・1 字の直接比較／表／定数・R2 キーの入口の実装・R3 `handleKey` の呼び出し・R5 窓/OS の層の直接編集・R6 窓/OS の入口の直接操作・R7 コアにキー名とコマンド名の表・R4 登録簿の全コマンドの整合を検出し、基線 `scripts/ad1-baseline.txt`〔場所・理由つき。直した行が残っても失敗〕に無い違反で失敗。変異試験 `tests/ad1-check/run.ps1` とともに `regress.ps1` の先頭から走る）。役への依頼の必須項目（`docs/build-brief.md`） | [共通仕様の文書](spec/ad1-commands.md) §3・[実装メモ](spec-ad1-commands-impl-win.md) §1 | 台本（製品の動作は変えない。基線 149 件） | 未反映（決定済み。Mac も同じにする: nem.mac の `Sources/` に同じ検査の台本を置き、基線を作る） | [#54][i54] | 対象外（台本） |
| [S-92](#s-92) | 12-03 | 両方（決定） | **キーの割り当て（全体・ミニバッファ・端末・検索中などの既定）と顔の既定を、コアのハードコードから built-in の JS の宣言（`bindings.js`・`faces.js`）へ**（AD-5 の保留 D・E の解除。コアは仕組み〔キーマップの登録簿・優先順位・引き〕だけ。`nem.defineKeymap`・`nem.bindKey` の第 3 引数〔API の版を上げる〕。宣言が読めなければ起動の誤り。機能のモードのキーも宣言〔S-95〕）。実施は段 1 より先の 8a（宣言の土台）と段 5 の後の 8b（顔・監査） | [共通仕様の文書](spec/ad1-commands.md) §5.5・§9 | **8a 実装済み**（0.1.12・2026-12-03。`nem.defineKeymap`・`nem.bindKey` の第 3 引数・`bindings.js`・コアの表の削除）。8b（`faces.js`・機能のモードの監査）は未実装 | 未反映（決定済み。Mac も同じにする）。**逸脱**: Swift の全体のキーの表 → nem.mac を直す項目。`bindings.js` は nem.mac の `Resources/modes/` に置いた（機能検出で、Mac が未追従の間は何もしない） | [#54][i54] | 0.2 候補 |
| [S-88](#s-88) | 12-03 | 両方（決定） | **`*Messages*` と mark ring を Emacs のとおりに作る**（`message` の履歴・`C-u C-SPC`）。W-20 の「作らない」を取り下げる | [concepts §2.2・§4.2][c22] | **実装済み（0.1.30）**: `*Messages*`（`message` の履歴・同じ文言は `[N times]`・1000 行）と mark ring（`C-u C-SPC`・最大 16）。台本 35-decided-c | 未反映（決定済み。Mac も同じにする） | [#65](https://github.com/ShinichiOkas/nem.win/issues/65) | 0.2 候補 |
| [S-90](#s-90) | 12-03 | 両方（決定） | **W-16 の 7 項目を Emacs のとおりに nem.mac で直す**（取り消しで変更の印を下ろす・レジスタはバッファを閉じたら位置を失う・`kill-buffer` の確認・連続入力の結合は 20 文字・誤った呼び出しはマクロに残さず定義も終える・再生でも直前のコマンドを変える・JS の型違いは例外。根拠は [S-90](#s-90)）。ほかの nem.mac の仕様の現状（`<f3>`・端での scroll など）は共通仕様が定めているので、そのまま | [W-16][wdec]・[platform §4][p4] | 項目 1（取り消しで変更の印を下ろす）・2（レジスタはバッファそのもの）・4（連続入力の結合は 20 コマンド）・5（誤りで終わったマクロのコマンドを捨てて定義も終える。ミニバッファの `C-g` は終えない）・6（再生の 1 つ 1 つが `last-command` を変える）は**実装済み（0.1.30）**。項目 3（`kill-buffer` の確認）は S-38 の行。項目 7（JS の型違いを例外）は**実装済み（0.1.47）**: `js/worker.js`（型違いは `TypeError`「`nem.<関数>: 引数 <名前> は <型> です（<値>）`」）と `NemApi.cpp`（線の外からの呼び出しの防御）。同梱の JS（`Resources/modes/*.js`）が型変換に頼っていないことを grep と実機で確かめた（正しい型でしか呼んでいない）。仕様 js-api §3.0 と台本 24-js-engine を直した（[#79](https://github.com/ShinichiOkas/nem.win/issues/79)） | 未反映（決定済み。nem.mac を直す） | [#66](https://github.com/ShinichiOkas/nem.win/issues/66) | 未定 |
| [S-91](#s-91) | 12-03 | 両方（決定） | **`defineMajorMode` に `revert`（JS の関数。引数はバッファの名前。Emacs の `revert-buffer-function`）を足す**。`revert-buffer` は、バッファが自分の読み直し（Dired・`*compilation*` など）を持たなければ、モードの列（子→親）の最初の `revert` を呼ぶ。`*Packages*`（`package-menu-mode`）の `g`・`r` が使う（Emacs の `package-menu-mode-map`・`special-mode-map` と同じキーに直した。nem 独自の `package-menu-refresh` は Emacs では `revert-buffer` の旧名なので廃止）。`package-menu-mark-install`・`-mark-delete`・`-execute`・`-mark-upgrades` はコアが `defineUnimplemented` で登録する（登録簿は `implemented: false`。以前は JS の `defineCommand` で `implemented: true` だった） | [共通仕様の文書 §6.2・§5.1](spec/packages.md)・[Windows の差分](osdepend/packages.md)・js-api §3.4 | 起動版（0.1.11） | 未反映（決定済み。Mac も同じにする: js-api §3.4 の `defineMajorMode` に `revert` を足す・`revert-buffer` の解決順に加える・機能 `mode` の版を 1.1 にする・同梱の `packages.js` を置く場合に、上の 4 コマンドを `defineUnimplemented` で登録し、`g`・`r`・予約キーも同じにする。**共有の `Resources/modes/packages.js` は nem.win の 1.2 に置き換え済み（nem.mac 584a23a）なので、Mac は Swift 側の追従が要る**: [nem.mac issue 1](https://github.com/ShinichiOkas/nem.mac/issues/1)。共通仕様の `generated/` と台本 26-packages は nem.win の決定に合わせて直した〔nem.mac 5ac335c・2294b02〕。nem.win の conformance は `docs/spec/` だけと比べて緑。Mac の再生成・再記録は [nem.mac issue 4](https://github.com/ShinichiOkas/nem.mac/issues/4)） | [#55][i55]・[#56][i56] | 0.2 候補 |
| [S-30](#s-30) | 12-01 | Win（決定） | 読めない `custom.json` は上書きせず、起動の知らせに出す | [options-modes §1.6][om16]・[files-state §1.4][f14] | 起動版。保存（`save-options`）は読めない `custom.json` を上書きせず誤りを返す: 台本 `tests/conformance-setup/s4-broken-custom.json` で確かめた（2026-12-03） | 未反映（決定済み。Mac も同じにする） | [c571e3d][w-c571e3d]・[b9e9149][w-b9e9149] | 0.2 候補 |
| [S-31](#s-31) | 12-01 | Win（決定） | プレビューのリンクで開く種類を絞る | [features §18][fe18] | 起動版（開く所は未確認） | 未反映（決定済み。Mac も同じにする） | [b0925d1][w-b0925d1] | 0.2 候補 |
| [S-60](#s-60) | 12-03 | 両方（決定） | 端末への貼り付け（bracketed paste、DECSET 2004 が on のとき）は、本文の中の貼り付けの終わりの制御列 `ESC [ 201 ~` を取り除いてから囲む（取り除いた後にまた現れても残らないよう、残らなくなるまで繰り返す） | [terminal §7.5][t75] | 実装済み（2026-12-03。`terminalPasteBytes` が 201~ を残らなくなるまで取り除く。単体 `tests/term-spec`） | 未反映（決定済み。Mac も同じにする。nem.mac の terminal.md §7.5 は直した〔96f08e5〕） | [#7][i7] | 0.2 候補 |
| [S-87](#s-87) | 12-03 | Win（決定） | `nemac:` のリンクで UNC（`\` で始まる）のパスを開かず理由をエコーに出す | files-state.md §4.3（`nemac://`）・[S-08](#s-08) | 起動版 | 未反映（決定済み。Mac も同じにする: Windows は UNC を断る旨を仕様に書く。Mac のコードの変更は無い） | [#6][i6] | 0.2 候補 |
| [S-58](#s-58) | 12-03 | 両方（決定） | `preview` の誤りは、js-api §2.2 の表のとおり**呼んだコマンドの誤りとして呼び手へ返す**（大原則 3: コマンドの失敗は誤りとして返る）。nem.mac の表示側（誤りをプレビューの頁の `<pre>` に出し、コマンドは成功する）を直す | [js-api §2.2][j22] | 実装済み（0.1.29・2026-12-03）: `preview-buffer` は頁（`<pre>`）に誤りを出したうえで、呼んだコマンドの誤りとして返す | 未反映（決定済み。nem.mac のコードを仕様の文に直す） | [a7a5a03][w-a7a5a03] | 0.2 候補 |
| [S-63](#s-63) | 12-03 | 両方（決定） | **画面の章の 4 点を Emacs の一次資料で決めた**: ⑴ 右の `$` は、最後の字の右端が `H + C − 1` を超えるとき（ちょうど C 桁の行にも出る）⑵ 本文の最後の行より下を押したら、末尾（`point-max`）へ ⑶ 桁の幅より広い字形は、縮めず桁の頭から描き、右へはみ出して隣の桁に重なってよい（W-32 ①） ⑷ 窓の横のずれを `window-list` の `hscroll`（Emacs の `window-hscroll`）で読めるようにし、台本 22 で `scroll-left` の結果と自動の寄せを比べる | [display][d] §1・§3・§8・[覚え][spec-wrap] | ⑴⑶ 起動版のまま。⑵ 本文の最後の行より下を押したら末尾（段 5 の `mouseEvent`）・⑷ `window-list` の `hscroll`（台本 22）は**実装済み（0.1.30）** | 未反映（決定済み。Mac も同じにする: ⑴⑶ は文だけ〔コードは決定のとおり。drawGrid〕・⑵ `FrameView.swift` の `hit` を直す・⑷ `window-list` に `hscroll`） | [#63](https://github.com/ShinichiOkas/nem.win/issues/63) | 0.2 候補 |
| [S-93](#s-93) | 12-03 | 両方（決定） | S-92・S-84 の小さい 2 点: ⑴ 宣言の評価結果の写しは**置かない**（測定済み。最初の描画と最初の打鍵が効くまでの差は 0.1 秒未満。再測定の条件つき）⑵ マウスのコマンドの `rec` は **`false`**（決定） | [共通仕様の文書](spec/ad1-commands.md) §5.5・§8.1・§11 | 決定どおり（⑴ 測定: `scripts/perf.ps1 -Select startup`。最初の描画 0.62・0.74 秒、最初の打鍵が画面に出る 0.71・0.75 秒〔空の起動の初回・2 回目以降の中央値〕。⑵ 登録簿の `mouse-*` は `rec: false` で、`iface-diff commands` が仕様と比べる） | 未反映（決定済み。Mac も同じにする） | [#54][i54] | — |
| [S-94](#s-94) | 12-03 | 両方（決定） | **段 7: isearch・query-replace の残りのキー**（`C-q`・`C-y`・`M-y`・`M-n`・`M-p`・`M-e`・`C-M-w/d/y/z`・`M-s` 系の切り替え・`M-s M-<`/`M->`・`M-%`・`ESC ESC ESC`・ヘルプ・`e`・`E`・`C-r`・`C-w`・`C-l`・`u`・`U`・`d`・スクロール）を Emacs の一次資料どおりに実装。Emacs に無かった `occur`・`highlight-regexp` 系・`exit-recursive-edit`・`abort-recursive-edit`・`help-quit` を同名で足す | [共通仕様の文書](spec/ad1-commands.md) §6.7・§7.4 | 実装済み（0.1.30。台本 26b・27b）。残っていた未対応・簡約は 0.1.47 で全部実装した: `C-u M-y`（`isearch-yank-from-kill-ring`・`isearch-yank-pop`）・`C-u M-%`・`M-- M-%`（`query-replace` の `delimited`・`backward`）・`C-q` の 8 進（桁数に上限なし・RET だけ捨てる）・入力法（`toggle-input-method`・`isearch-toggle-input-method`・`isearch-toggle-specified-input-method`）・文字の折り畳みの完全版（Emacs の `char-fold` の表。`CharFold.cpp`）・`answers` の `e`・`r`・`w`（`edits`・`query-replace-continue`）。`M-s i` は nem に見えない範囲が無いので完全な動き（根拠は §6.7）。台本 36・37・nem.win の 43 | 未反映（決定済み。Mac も同じにする）。nem.mac は nem.mac の issue #2 で追従 | [#54][i54] | 0.2 候補 |
| [S-95](#s-95) | 12-03 | 両方（決定） | **機能のモード（`special-mode`・`customize-mode`・`dired-mode`・`buffer-menu-mode`・`compilation-mode`）のキー 37 件も `bindings.js` の宣言へ**（キーマップの名前がメジャーモードの名前のとき、そのモードのキーマップに足す。AD-5「コアのままでよい」の例外を撤回。**恒久の例外という種類を廃止**）。ほかの例外・免除は AD-1 に照らして再判定（nem.win の [impl-win §6](spec-ad1-commands-impl-win.md)） | [共通仕様の文書](spec/ad1-commands.md) §5.5 の 3・[js-api](spec/js-api.md) §3.2 | 実装済み（0.1.46） | 未反映（決定済み。Mac も同じにする。nem.mac issue #2）。nem.mac は `nem.defineKeymap` を実装するまで `bindings.js` が何もしない（機能検出） | [#54][i54]・[#83][i83]（W-30 の決め直し。期限 2026-12-10） | — |
| [S-96](#s-96) | 12-03 | 両方（決定） | **全コマンドが台本から「確かめられる」**（走っただけでは足りない。AD-1）: 台本の段に `check`（効果を同じ段の中で比べる配列）・`keys`／`type`／`event`／`sleep` の段への `expect`（と `type`／`event`／`sleep` への `error`）は FAIL・戻り値が `null` だけのコマンドの `"expect": null` は確かめに数えない・実行器は「確かめた」の旗を書く・ドラッグ出しと共有は実行器のメモリ上のクリップボードへ書く。台本 60 を足し、観測の段を直前の段の `check` にまとめた | [共通仕様の文書](spec/conformance.md) §2 | 実装済み（0.1.55。`scripts/script-coverage.ps1`・`tests/script-coverage/run.ps1`） | 未反映（決定済み。Mac も同じにする。nem.mac の `docs/impl/nem-win-handoff.md` §4） | [#103][i103] | 0.2 候補 |

## 3. 未決

**未決は無い**（2026-12-03。旧・未決 19 件は全て決定へ移し〔[根拠は番号ごとの補足](#2026-12-03-の決定旧未決-19-件の根拠)〕、S-63 も Emacs の一次資料を読んで決定にし、最後に残った S-93 の小さい 2 点も測定して決定にした。S-89 は取り下げた〔Shift を文字に畳むのは nem.mac の仕様〔keys §2〕で、nem.win も同じ。番号は欠番〕）。

**未決にしてよい物**: 大原則でも、共通仕様でも、Emacs の慣習でも決まらない物だけ。そのときは、何を確かめて決まらなかったかを書く。

## 4. 反映が済んでいるもの

nem.mac で変え、nem.win の起動版に入っているもの。nem.win の確かめは、登録簿の突き合わせ（必須の食い違い 0。固有と決めた `grep-command` の既定値を除く）・台本 23 本の合格と、自動の打鍵・撮影・模擬の相手の範囲で、実物の機器や本物の通信は含まない（[章ごとの監査][au-dir]・[TODO](todo.md)）。

| 番号 | 日付 | 側 | 何を追加・変更したか | 仕様書 | nem.win | nem.mac | issue・commit | 仕様の版 |
|---|---|---|---|---|---|---|---|---|
| [S-21](#s-21) | 11-30 | Mac | `siri` を同梱の JS へ。コアは `llm {provider?}` だけ。知らない提供元は誤り | [ai §4.1][a41] | 起動版 | 反映済み | mac [89badcd][m-89badcd] | 0.1 |
| [S-22](#s-22) | 11-30 | Mac | コアの宣言を同梱の JS へ。`nem.setModeSyntax`・`nem.setSurvivalCard`、`survival-card.js`、設定項目 3 つ | [js-api §3.6][j36]・[§7][j7]・[options-modes §7][om7] | 起動版 | 反映済み | mac [5f9b2bb][m-5f9b2bb]・[39f1a80][m-39f1a80] | 0.1 |
| S-23 | 11-30 | Mac | モデル名が空なら、送らずに誤り（ollama・apple を除く） | [ai §1.2][a12] | 起動版 | 反映済み | mac [93e8feb][m-93e8feb] | 0.1 |
| S-25 | 11-30 | Mac | `grep` の結果の読み方を設定項目 `grep-result-regexp` に分けた。`grep-command` と 1 組 | [features §3][fe3] | 起動版（本物の grep は未確認） | 反映済み | mac [d17dd6a][m-d17dd6a]・[083963f][m-083963f] | 0.1 |
| [S-40](#s-40) | 12-01 | Mac | Markdown と表示の方針（端末でできる程度の表示。WYSIWYG にしない） | [display §0][d0]・[利用者の決定の原文](decisions-markdown-20261201.md) | 起動版 | 反映済み | mac [61a6d6a][m-61a6d6a] | 0.1 |
| [S-41](#s-41) | 12-01 | Mac | 字を桁のマス目に置く（全角 2 桁） | [display §1][d1] | 起動版 | 反映済み | mac [61a6d6a][m-61a6d6a]・[0bd73ac][m-0bd73ac] | 0.1 |
| S-42 | 12-01 | Mac | 折り返し（既定）と横スクロール。`truncate-lines`、`C-x x t`・`C-x <`・`C-x >` | [display §2][d2]・[§3][d3] | 起動版 | 反映済み | 同上 | 0.1 |
| S-43 | 12-01 | Mac | 上下の移動とスクロールは表示行の単位（`line-move-visual`） | [display §4][d4] | 起動版 | 反映済み | 同上 | 0.1 |
| S-44 | 12-01 | Mac | 行番号（既定はオフ）。`display-line-numbers`・`display-line-numbers-mode` | [display §5][d5] | 起動版 | 反映済み | 同上 | 0.1 |
| S-45 | 12-01 | Mac | Markdown の表の桁揃え（文法の鍵 `alignTables`） | [display §6][d6]・[options-modes §3.1][om31] | 起動版 | 反映済み | 同上 | 0.1 |
| S-46 | 12-01 | Mac | 顔 `bold-italic`（`***` の太字の斜体） | [display §0][d0]・[options-modes §3.8][om38] | 起動版 | 反映済み | 同上 | 0.1 |
| [S-47](#s-47) | 12-01 | Mac | コマンド・設定項目・顔・キーの名前は GNU Emacs に従う（まだ違う名前の扱いは未決） | [commands §10][cm10]・[§10.1][cm101] | 起動版 | 反映済み | mac [61a6d6a][m-61a6d6a] | 0.1 |
| [S-50](#s-50) | 12-01 | Mac | 罫線 U+2500〜257F は、字形でなく線を引く | [display §11][d11] | 起動版（画面の外の窓で、nem.mac の見本を文章のバッファと偽の端末、100% と 150% で撮った。実際の画面では未確認） | 反映済み | [#44](https://github.com/ShinichiOkas/nem.win/issues/44)・[#19][i19]・[d0895d1](https://github.com/ShinichiOkas/nem.win/commit/d0895d1)・mac [cc6adb3][m-cc6adb3] | 0.2 候補 |
| [S-51](#s-51) | 12-01 | Mac | 端末へ基の文字 `<`・`M-<` を送れる | [terminal §7.2][t72] | 起動版（単体の確かめ。本物の端末の子へは未確認） | 反映済み | [#42](https://github.com/ShinichiOkas/nem.win/issues/42)・[07c358a](https://github.com/ShinichiOkas/nem.win/commit/07c358a)・mac [068d237][m-068d237] | 0.2 候補 |
| [S-52](#s-52) | 12-01 | Mac | 起動用のコマンドで起こしたとき、`*scratch*` のディレクトリは打ったディレクトリ | [concepts §2.8][c28]・[files-state §4.2][f42] | 起動版（コンソールを持つ親と持たない親からの起動で確かめた。実物のエクスプローラー・スタートメニューからは未確認。仮・W-10） | 反映済み | [#43](https://github.com/ShinichiOkas/nem.win/issues/43)・[07c358a](https://github.com/ShinichiOkas/nem.win/commit/07c358a)・mac [2e5ece7][m-2e5ece7] | 0.2 候補 |
| [S-53](#s-53) | 12-01 | Mac | Markdown のプレビューの直し（リスト・脚注・GitHub の注記・参照の形のリンク・`\` のエスケープ・表の中の `\\|`・文書内のリンク） | [features §18][fe18] | 起動版（画面の外の窓で見え方と、文書内のリンク・外のリンクを押した時の移り方を確かめた。ブラウザで開く所は未確認） | 反映済み | [#40](https://github.com/ShinichiOkas/nem.win/issues/40)・[4b81c2b](https://github.com/ShinichiOkas/nem.win/commit/4b81c2b)・mac [1b1d69c][m-1b1d69c]・[0107dc2][m-0107dc2] | 0.2 候補 |
| [S-64](#s-64) | 12-02 | Mac | C 系の字下げを書き直し。`defineMajorMode` の新しい鍵 `electricWhen`、台本 `23-indent` | [options-modes §4.2][om42]・[§4.1][om41]・[§2.9][om29]・[台本 23][conf23] | 起動版（台本 23 が合格） | 反映済み | [#39](https://github.com/ShinichiOkas/nem.win/issues/39)・[4b81c2b](https://github.com/ShinichiOkas/nem.win/commit/4b81c2b)・mac [39c27ee][m-39c27ee]・[f4b99df][m-f4b99df] | 0.2 候補 |
| [S-65](#s-65) | 12-02 | Mac | `prog-mode` の説明文を実際の動きに合わせた（振る舞いは変えていない） | [生成物 modes][genmodes] | 起動版 | 反映済み | [#41](https://github.com/ShinichiOkas/nem.win/issues/41)・[4b81c2b](https://github.com/ShinichiOkas/nem.win/commit/4b81c2b)・mac [1fdafda][m-1fdafda] | 0.2 候補 |
| S-97 | 12-05 | Win | ファイル名補完のパス置換（Emacs の `substitute-in-file-name`）と `~` の `TAB` 補完（`~/` へ置換）を決定・仕様化 | `docs/spec/concepts.md` §9.2 | 起動版（`files-state-test.ps1` 合格） | 仕様書反映済み（実装は未反映） | [50a069d](https://github.com/ShinichiOkas/nem.win/commit/50a069d)・mac [0593243](https://github.com/ShinichiOkas/nem.mac/commit/0593243) | 0.1 |
| S-98 | 12-05 | Win | `C-x 4` 系統（`find-file-other-window`・`find-file-read-only-other-window`・`switch-to-buffer-other-window`・`display-buffer`・`dired-other-window`・`kill-buffer-and-window`、6 コマンド・7 割り当て）を決定・仕様化 | `docs/spec/concepts.md` §7.4・`commands.md` §11.2・台本 `61-other-window` | 起動版（台本 61・`iface-diff` 合格） | 仕様書・`bindings.js` 反映済み（実装は未反映） | [e0cfa01](https://github.com/ShinichiOkas/nem.win/commit/e0cfa01)・mac [5752836](https://github.com/ShinichiOkas/nem.mac/commit/5752836)・[2068d3c](https://github.com/ShinichiOkas/nem.mac/commit/2068d3c) | 0.1 |
| S-101 | 12-05 | Win | コーディングエージェント連携用 `auto-revert-buffer-mode`（読み取り専用の `text-mode` 派生バッファでディスク更新を自動読み直し、`lighter: "ARev"`）を決定・仕様化 | `docs/spec/files-state.md` §3.7・台本 `62-auto-revert-buffer-mode` | 起動版（台本 62・`iface-diff` 合格） | 仕様書反映済み（実装は未反映） | mac [9ef2a67](https://github.com/ShinichiOkas/nem.mac/commit/9ef2a67) | 0.1 |

## 5. Windows 固有（nem.mac は対象外）

Windows だけの違いで、利用者に見えるもの。「仮」「確定」は [nem.win の固有の決定（W-*）][wdec]の状態。

| 番号 | 日付 | 側 | 内容 | 仕様書 | nem.win | nem.mac | issue・commit | 仕様の版 |
|---|---|---|---|---|---|---|---|---|
| [S-03](#s-03) | 11-30 | Win | `grep-command` の既定は `git grep`（git が無ければ `findstr`） | [W-5][wdec]・[features §3][fe3] | 起動版（仮） | 対象外 | [34724c1][w-34724c1]・[#16][i16] | 対象外 |
| [S-04](#s-04) | 11-30 | Win | 端末内の AI（提供元 `apple`）は作らない | [W-7][wdec]・[ai §1.4][a14] | 起動版（既定の提供元は未決） | 対象外 | [#9][i9] | 対象外 |
| [S-05](#s-05) | 11-30 | Win | キー: Alt が Meta。Alt+F4・Alt+Space は OS、F10 はメニュー。端末の貼り付けは Shift+Insert と `C-y` | [W-8・W-15・W-22][wdec]・[keys §9][k9] | 起動版（仮） | 対象外 | [#12][i12] | 対象外 |
| S-06 | 11-30 | Win | シェルと引用と文字コード（端末は `pwsh` など、ほかは `cmd`） | [W-11][wdec]・[terminal §12][t12] | 起動版（仮。本物のコマンドは未確認） | 対象外 | — | 対象外 |
| S-07 | 11-30 | Win | パスの表記（`\`・ドライブ文字）、ファイル名の問いの打ち足し、起動時のディレクトリ | [W-10][wdec]・[platform §2][p2] | 起動版（仮） | 対象外 | [f53e3de][w-f53e3de] | 対象外 |
| [S-08](#s-08) | 11-30 | Win | 外部操作の口の通り道・状態の置き場・起動の口 | [W-4・W-23][wdec]・[remote-mcp §6][r6]・[files-state §4.2][f42] | 起動版（仮） | 対象外 | [#6][i6]・[d5ecbfe][w-d5ecbfe] | 対象外 |
| S-09 | 11-30 | Win | 既定のフォントは `Cascadia Mono` と `BIZ UDGothic`。API キーは資格情報マネージャー | [固有の部品の対応][wdec]・[platform §1][p1] | 起動版（本物の鍵は未確認） | 対象外 | — | 対象外 |
| S-10 | 11-30 | Win | Dired の権限の欄と自然順・クリップボードの改行などの細かい扱い | [W-19・W-20][wdec] | 起動版（仮） | 対象外 | — | 対象外 |
| [S-35](#s-35) | 11-30 | Win | メニューの構成と、OS への登録（関連付けなど。起動の時に登録） | [OS 連携の対応表][os]・[W-24][wdec] | 一部 | 対象外 | — | 対象外 |
| [S-49](#s-49) | 12-01 | Win | ホイール 1 目盛りの量・IME の変換中の折り返し直し | [W-32][wdec]・[display §10][d10] | 起動版（仮） | 対象外 | — | 対象外 |
| S-99 | 12-05 | Win | 起動時の窓の位置と大きさを既定で保存・復元しない（マルチヘッド環境での安全策。既定の大きさ＋プライマリ画面中央で開く） | `docs/osdepend/files-state.md` §1.9 | 起動版（決定） | 対象外 | [9b0ee49](https://github.com/ShinichiOkas/nem.win/commit/9b0ee49) | 対象外 |
| S-100 | 12-05 | Win | 画面の明暗テーマ追従設定 `window-theme`（`"system"` / `"light"` / `"dark"`、既定 `"system"`。OS の選択肢に合わせて選択可能） | `docs/osdepend/options-modes.md` | 起動版（決定） | 対象外 | — | 対象外 |

## 番号ごとの補足

表だけで分かる番号は省いた。

### Win で足したもの・意図して違えたもの

許された違いと逸脱の一覧は [deviations.md](deviations.md)。

#### S-01
nem.win の登録簿にだけあるコマンドは `customize-external-tools`（[S-15](#s-15)）・`global-set-key`・`local-set-key` の 3 つ。後の 2 つは、全体のキーマップ・いまのメジャーモードのキーマップにキーを割り当てる。nem.mac にあるのは JS の `nem.bindKey`（[js-api §3.2][j32]）で、コマンドは無い。nem.win に実装済み（起動版）なので決定の扱い。ただし決めた記録（共通仕様の文書・W-*）は見つからなかった。

#### S-02
鍵の名前は `llm.provider`・`llm.model.<提供元>`・`llm.ollama.host`（秘密は入れない）。nem.mac は UserDefaults。nem.win は `llm.json`（[W-3][wdec]・仮）。決定なので nem.mac も `llm.json` にそろえる（未反映。[platform §4 の W-3][p4] は nem.mac の側の記録）。

#### S-15
利用者の依頼で足した。状態は [W-28][wdec]（仮）。nem.mac も同じにする内容は[共通仕様の文書][spec-ext]に、画面・キー・書式・調べ方の約束まで書いてある。`*Customize*` の 3 行目から開く行も足している（[features §17][fe17] の書式への追加になる）。

#### S-17
nem.mac は isearch・query-replace の打鍵を先に扱うので、検索の最中に閉じるボタンを押すと、終了の問いへの答えが検索に入ると読める（コードを読んだだけで、nem.mac は動かしていない）。記録は [survival-todo][surv]。

#### S-18
Windows の仕組みは固有だが、「nem.mac にはログアウト・システム終了のとき未保存を確かめる所が無いと読める」（コードを読んだだけで、動かしていない。72bc637 でも `applicationShouldTerminate` は無い）。決定なので nem.mac も同じにする（未反映）。

#### S-19
違いは次のとおり。(1) 開いているミニバッファの入力を押すとポイントを置く（nem.mac は扱わない）(2) 端末のホイールは指している窓の端末へ送る（nem.mac はいまのバッファへ送ると読める。決定なので nem.mac も同じにする）(3) [W-30][wdec] には、押下で窓を替える前に isearch などを終える、とある（起動版での確かめはしていない）。W-30 の「1 目盛りの行数は Windows の設定」は前の版の記録で、作り直しの版のコードは縦 3 表示行（[S-49](#s-49)）。

#### S-30
nem.mac は読めない `custom.json` を黙って扱い、保存で上書きする（コードを読んだだけ）。nem.win は利用者の内容を失わないために上書きしない（起動の知らせに出す）。
**決定（2026-12-03。決め方: 共通仕様が沈黙のとき Emacs の慣習）**: 共通仕様 files-state は、読めないファイルは中身を使わずに続けることだけを定め、保存時の扱いに沈黙している（大原則からも決まらない）。**Emacs の動き**: `custom-save-all`（[lisp/cus-edit.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/cus-edit.el)）は `atomic-change-group` の中で `custom-file` の `custom-set-variables` の部分だけを書き換え、ほかの内容を残す。`custom-save-delete` は先頭で `forward-sexp` により全体が読めるか確かめ（コメント `Test for scan errors`）、読めなければ scan error で保存を中止し、ファイルは変わらない。
nem の `custom.json` も同じにする: **読めないなら上書きせず**、読めなかった理由を起動の知らせに出す。保存を呼んだときは、Emacs と同じく書かずに誤りを返す（この誤りの返し方は nem.win で未確認）。nem.mac も同じにする（nem.mac の仕様に保存時の扱いを書き足す）。**Emacs の名前**: `custom-save-all`・`custom-save-delete`。

#### S-31
nem.win が開くのは http・https・mailto と、実行されない種類のローカルのファイルだけ（nem.mac は何でも OS の既定で開く）。相対の参照で返すのは画像と CSS だけ。
**決定（2026-12-03。安全の判断）**: 大原則からは決まらない（OS の性能の話ではない）。共通仕様 [features §18][fe18] は「同じ文書の中へのリンクはプレビューの中で移り、**ほかのリンクは OS の既定のブラウザで開く**」と書く。ブラウザは `.exe` などを実行せず（保存を促すだけ）、リンクを OS の既定の動作（`ShellExecute`）に渡すと実行ファイルが起動する。後者は §18 の「ブラウザで開く」の範囲を超えるので、§18 の文と矛盾しない範囲に絞る: 開くのは http・https・mailto と、実行されない種類のローカルのファイルだけ。nem.mac も同じにする（nem.mac の §18 に、この範囲を書き足す）。**登録簿**: 関係なし（文の追記）。

#### S-32
nem.mac の[OS 連携の表][macos-os]では、ドラッグ＆ドロップと共有は未着手。nem.win 側の確かめた範囲は[OS 連携の対応表][os]と [TODO](todo.md)。

#### S-34
compile・grep の終わりや AI の応答を、nem が前面でないときに知らせる。nem.mac に手本の無い追加（[OS 連携の表][macos-os]では通知は未着手）。

#### S-59
(1) 代替画面の間に行を減らすとき、本画面は下を残し、上の行は捨てずに履歴へ送る（nem.mac は上を捨てる）(2) 2 セル以上が 1 つの書記素になる字（国旗・絵文字の組み合わせなど）の桁は、使ったマスの数で数える（nem.mac は先頭の字の幅）。両方とも決定済み。nem.mac も同じにする。

#### S-61
知らせの文は [W-21][wdec]（仮）で決めたもの。nem.mac のコードにはまだ無い（[platform §4 の W-21][p4] は nem.mac の側の記録）。

#### S-67
利用者が 2026-12-02 に決めた。全文は[版の表記](spec/features.md)。仕様の版 0.2 に含める項目の確定は、これから。

#### S-66
利用者の指示で Windows 版で追加した。引数なし。戻り値は文字列で、エコーに出す文と同じ。動いている実行ファイルの commit とビルド日時・場所を出し、起動した後に同じ場所の実行ファイルが置き換えられていたら、起動し直すよう出す。置かれている版より後に作られた版は分からないので「最新」とは言わない。文面と remote の扱いは W-34（仮）。長い文は既定の窓の幅で右が切れる（[#36][i36]）。版の番号の付け方は S-67。nem.mac の仕様に同じ名前のコマンドが入った場合は、その事実に合わせてこの行を書き直す。

#### S-79
利用者の決定（2026-12-03）。原文: 「同じ種類のものを入れるのにmodesとscriptsが両方あるのはおかしい」「もちろんmac側もmodesはやめなくてはならない」。**nem.win で実装を決めたので、nem.mac でも決定。** nem.mac で直す場所（`external/nem.mac` を読んで挙げた。読むだけで変えていない）:

1. **配布物**: `nem.app/Contents/Resources/modes/` → `Resources/scripts/`（`scripts/build-app.sh` の `cp -R Resources/modes "$APP/Contents/Resources/modes"`）。
2. **ソースのフォルダ**: `Resources/modes/*.js`（`ai-presets.js`・`c-family.js`・`grep.js`・`markdown.js`・`project-types.js`・`survival-card.js`）→ `Resources/scripts/`（`git mv`。ファイルの中身は変えない）。
3. **Swift**: `Sources/NemScript/Scripting.swift` の `bundledModesDirectory`（`appendingPathComponent("modes")`・`Resources/modes`）と `loadStartup(modes:…)` の引数名、その呼び出し（`Sources/nem/AppDelegate.swift`・`Sources/nem-agent/main.swift`・`Sources/nem-bench/main.swift`・`Sources/nem-spec/main.swift`・`Sources/nem-spec/Conformance.swift`・`Sources/nem-selftest/{main,DisplayTests,IndentTests}.swift`。selftest の `tmp.appendingPathComponent("modes")` の試験の用意も）。`Sources/NemAssist/Agent.swift`・`Sources/NemCore/Builtins.swift` の説明文と、設定項目 `ai-preset` の説明の「同梱は Resources/modes/ai-presets.js」。
4. **台本・道具**: `scripts/build-app.sh`、`scripts/spec-diff.py`（`allowed("modes", n)` は別の意味の modes か確かめる）、`README.md`・`docs/architecture.md` の `Resources/modes`。`.pair-agent/sprints/S004.json` は過去の記録なので書き換えない。
5. **共通仕様**: `docs/spec/files-state.md`・`options-modes.md`（§1.6 の読み込みの順の「同梱のモード（`Resources/modes/*.js`）」・§4.2〜§4.3 の見出し・§6 の表の「同梱のモード / `modes\*.js`」の行・§7）・`js-api.md`（§1 の目標・§5 の「同梱のファイルの置き場所（固有）」）・`README.md`（「同梱の JS `Resources/modes/*.js`」）・`platform.md` の W-9・`features.md`・`ai.md` の根拠の行・`generated/options.md`（`ai-preset` の説明）・`registry.json`（同じ説明）の「同梱のモード」「`Resources/modes`」「modes ディレクトリ」を、built-in package と `scripts` の言い方に。`generated/modes.md`（メジャー・マイナーモードの一覧）の `modes` は**別の意味**なので変えない。
6. **nem.win の側の追従（nem.mac の名前が変わるとき）**: submodule の経路が `Resources/modes` から `Resources/scripts` に変わるので、nem.win の写しの台本 `scripts/copy-builtin-scripts.ps1`（`Resources/modes` の 2 か所）・`install.bat`・`install.ps1`・`scripts/spec-test.ps1`・`scripts/survival-todo.ps1` がその経路を読む所を直す。

nem.win の側: 旧 `nem-resources\modes\` は読まない（読む場所は `scripts` だけ）。`install.ps1`・`scripts/deploy.ps1` は、前の台本が置いた物を新しい置き場へ移した後に消し、自分が置いていない物があれば消さずに警告する。built-in の置き場が空のときの誤りに「旧い modes は読まない・install.bat で入れ直す」を足した。リポジトリ内の nem.win だけの built-in（`doctor.js`・`tetris.js`・`packages.js`）は `resources/scripts/`（nem.mac の `Resources/` に倣う）へ移した。`list-packages` の要約の次の行に user package の置き場（`user-scripts-directory` の絶対パス）を 1 行出す（`package-user-directory` コマンドで読むだけ。フォルダは作らない）。

#### S-80
利用者の報告（2026-12-03）: 「C-s C-w の挙動がおかしい。仕様を確認して正しく実装して」。**nem.win で実装を決めたので、nem.mac でも決定。** 仕様（features §9）は検索中のキーに `C-w` を定めず、「既知の保留」に「`C-w`（ポイントの語を足す）は無い」と書いていた。「そのほかのキーは検索を終えてから普通に処理する」ので、`C-w` は検索を終えて `kill-region` になり、検索を始めた位置のマーク（`Mark saved where search started`）から一致までの本文が消えた（nem.mac の `ISearch.swift` も `C-w` を扱わず、同じ挙動）。次の決定で、この保留を外す（Emacs の `isearch-yank-word-or-char` と同じ）:

1. `C-w`（Emacs の `isearch-yank-word-or-char`。[#61](https://github.com/ShinichiOkas/nem.win/issues/61) で直す）: 足す文字列は、`char-after`（ポイントの次の文字）の構文が語（`w`）か、その次の文字の構文が語なら、`forward-word 1` と同じ（語の終わりまで）、そうでなければ 1 文字（改行を含む）。`char-before`（直前の文字）は見ない。Emacs の条件の「語」は構文 `w` で、`_` を含めるのは `isearch-yank-symbol-or-char` の方（`lisp/isearch.el` の `isearch--yank-char-or-syntax`。emacs-29・30・master で確認）。**nem の「語」は共通仕様（[concepts §3.4](spec/concepts.md)・[features §9](spec/features.md)）の定義**で、`forward-word` と同じ（Unicode の文字・数字・`_`。日本語は漢字とかなを 1 語とし、形態素で区切らない）。Emacs と違う（`_` を語の文字にする）が、`CLAUDE.md` の決め方（大原則 → 共通仕様 → Emacs の慣習）で共通仕様が Emacs の慣習に優先するので、これが正（2026-12-03 決定。[deviations D-23](deviations.md)）。ポイントは、後ろへの検索で一致があればいまの一致の末尾。足せない（バッファの終わり）ときは「End of buffer」と出して鳴らす。足したあとは、文字を打ったときと同じに、いまの一致の頭から探し直す。**直した（段 1・0.1.16）**: 条件は `char-after` とその次の文字（直前は見ない）。語の文字の定義は `forward-word` と同じ（concepts §3.4。`_` を含む）にそろえた（決定: `C-w` は語の条件を満たしたとき `forward-word` を呼ぶので、条件の「語」と動きの「語」を食い違わせない。`_` だけ Emacs の標準の構文表と違い、`foo_bar` は 1 語として足す。共通仕様が正のため、Emacs の構文表には合わせない）。`count` 回（`isearch-yank-word-or-char {count}`）に対応。確かめ: `regress.ps1` の `isearch-cw` に #61 の 3 例を足した
2. 大小: 検索語にまだ大文字が無いときは、足す文字列を小文字にして足す（Emacs の `search-upper-case` = `not-yanks`。足した語の大文字が検索を大小の区別ありに変えない）。大文字があるときは見たままで足す。
3. 正規表現の検索（`C-M-s`・`C-M-r`）: 足す文字列の正規表現の記号（`\ ^ $ . | ? * + ( ) [ ] { } -`）を `\` で逃がして足す（エコーにも逃がした形が出る）。
4. `DEL`: `C-w` で足した分は 1 まとまりで戻す（Emacs と同じ単位）。それ以外は今までどおり 1 文字。戻したあとは始めた位置から探し直す（features §9 の `DEL` と同じ）。
5. 後ろへの検索で一致がまだ無いときの `C-r C-w`: 足した語はポイントの後ろにあるので、ポイントの位置にその語がちょうど当たるところまでを探す（`C-r C-w` でポイントの語が見つかり、続けて `C-r` で前の同じ語へ）。
6. エコー: 検索語の改行・タブは `^J`・`^I` で見せる（エコーは 1 行）。
7. 記録（マクロ）・終わるときのマーク・`C-g`・`RET` は変えない。

確かめ: `scripts/regress.ps1` の `isearch-cw`（語の途中・続けて・`DEL`・大小・正規表現・後ろ・日本語・改行・バッファの終わり・本文が消えないこと・先に文字を打った後）。nem.mac は `ISearch.swift` の `isearchHandle` に `C-w` を足し、features §9 の表・既知の保留・台本（`conformance/*.json` に `C-s C-w` の台本）を直す。

**補足（2026-12-03）**: `C-w` の**動き**は決定済みで、起動版 0.1.10 に入っていた。コマンド化は [S-81](#s-81) の段 1 で**済んだ**（0.1.16。`isearch-yank-word-or-char`。登録簿・`keymaps.isearch`・`where-is` に出る）。

#### S-81
利用者の指摘（2026-12-03）: 「isearch-yank-word-or-charと同じです、という表現が引っ掛かった。isearch-yank-word-or-charを実装してキーをバインドしたんだよな？操作はすべてツールとして実装されていて、それにキーが割り当てられているだけという基本思想はちゃんと維持されているだよな？」→ 続けて「ストップ。全部の実装を「基本思想（AD-1）」に従ったものに直せ。てっていてきに直せ。またか？また基本ルールを無視して作って丸ごとやり直すのか？」。全体の仕様・全数の洗い出し・段階は [spec/ad1-commands.md](spec/ad1-commands.md)。段 1 の決定: 検索用のキーマップ `isearch`（Emacs の `isearch-mode-map`）に、`C-s`・`C-M-s`→`isearch-repeat-forward`、`C-r`・`C-M-r`→`isearch-repeat-backward`、`DEL`→`isearch-delete-char`、`RET`・`C-m`→`isearch-exit`、`C-g`→`isearch-abort`、`C-w`→`isearch-yank-word-or-char`、文字・`SPC`・`C-j`・`TAB`・IME 確定列（暗黙）→`isearch-printing-char`。割り当ての無いキーは検索を終えて普通に処理する（今のまま）。全部 `remote: write`・`rec: false`（検索の結果は今までどおり 1 つの `search-forward {string,count}` で記録）。検索外で呼ぶと誤り。Emacs の `isearch.el`（master）で確かめた。nem.mac の変更: features §9 の表にコマンド名の列・`commands.md`・`keys.md` §4・`concepts.md`・registry・台本 26（案）。

**段 1 の実施（2026-12-03・0.1.16）**: キー状態（`KeyState`。`Editor::pushKeyState`・`popKeyState`・`keyState<T>()`・引き順の 0 番 `KeymapStack.keyState`・文字キーの暗黙の割り当て `keyStatePrinting`）と isearch の 7 コマンド（`isearch-repeat-forward`・`-backward`・`isearch-delete-char`・`isearch-exit`・`isearch-abort`・`isearch-yank-word-or-char`・`isearch-printing-char`）を実装した。割り当て 13 件は nem.mac の `Resources/modes/bindings.js` の `nem.defineKeymap("isearch", …)`（nem.mac 2e78af7）。共通仕様の文・台本 26-isearch-commands・generated は nem.mac 8405c14・855f163。**見える変更 ⑴〜⑶**（`C-M-s`・`C-M-r` が種類によらず繰り返す／`C-j`・`TAB` が検索語に入る／検索中の `C-u`・`M-数字` が検索を終えない）を入れた（⑷ は段 2）。**決定**: ⒜ 検索中の前置引数は、段 2 までの間、既存の前置引数の処理（`handlePrefixKey`。段 2 でキー状態 `universal-argument` に作り替える）を状態を保ったまま呼ぶ ⒝ `where-is isearch-repeat-forward` は commands §11.5 の文字順で `C-M-s`（共通仕様の台本の案の `C-s` を直した） ⒞ 検索の結果の記録は、終えたコマンドが戻った後の 1 つの最も外側の呼び出し（`Editor::afterCommand`。記録の口は入れ子を記録しないため）。`call-command isearch-exit`（非対話）は記録しない（打鍵からの終了だけ記録。旧実装と同じ）⒟ `isearch-forward` を検索中に呼ぶと、前の検索を終えて（確定・記録）新しく始める ⒠ 負の `count` は逆向きに |count| 回（向きは変わったまま。Emacs は向きを戻して 1 回足す細部があるが、仕様の文は「負は逆向き」まで）。基線 R1・R2 の isearch 10 行を消した。Mac 追従は nem.mac の issue（#2 に追記）。

#### S-82
**段 2 の実装で決めたこと（2026-12-03・0.1.23。根拠は大原則・AD-1・共通仕様 §5.1・§7）**: ⑴ `query-replace` のキーに `C-m` を足す（`RET` と同じキー。isearch・minibuffer の割り当てに揃える）。⑵ `^`（`query-replace-backup`）は 1 つ前の一致の頭へ戻って探し直すだけで、置き換えは元に戻さない（今の nem.win・nem.mac の動きのまま。features §8 の文のとおり。Emacs の `backup` は置換を戻すが、これは段 7 の `undo` 系と一緒に決める）。⑶ `C-u 3 C-u 5`: 数字の後の `C-u` は数字の入力を終え、続く `5` は普通のキー（`C-u 3 C-u` で前置引数は 3 のまま。Emacs の `universal-argument-more` が整数の引数でマップを積み直さないのと同じ）。⑷ `C-u -` の後の `-` は符号を戻す（Emacs の `negative-argument` は `-` の引数を `nil` に戻す）。⑸ `C-u - C-u` は -4（Emacs）でなく従来どおり -1 のまま（符号つきの 4 の冪を持たない。まれ）。⑹ y-or-n-p を使う機能は nem にまだ無い（`Editor::yOrN` の呼び手は無い）。キー状態と 3 コマンドは入れてあり、機能が使い始めたときに効く。⑺ 補完の `SPC` は `minibuffer`（親）にも既に割り当てがある（補完しない問いの `SPC` は空白を入れる `minibuffer-complete-word` の分岐）ので、親の割り当ては変えない。
**段 2 の独立レビューの直し（2026-12-03・0.1.39。根拠は大原則・共通仕様・Emacs の一次資料）**: ⑴ 見える変更 3 点を決定として記録した（共通仕様 [ad1-commands §11](spec/ad1-commands.md)）: (a) `C-u 5 6 C-u M-4` は 4 でなく **564**（`M-4` は `digit-argument` で整数の引数に桁を足す。数字の後の `C-u` は数字の入力を終えるだけ）(b) `C-u - -` は「Negative repetition argument」の誤りでなく**符号を戻す**（Emacs の `negative-argument`: `(eq arg '-)` なら `prefix-arg` を `nil` にする。⑷と同じ）(c) query-replace の undo の粒度は**一致ごとに 1 つ**（`!` は残りの一致の数だけ戻す。Emacs の `replace.el:3375` は一致ごとに `undo-boundary`）。⑵ y-or-n-p のキーマップに `C-]`（`keyboard-quit`。Emacs の `y-or-n-p-map` の `quit`）を足した。**`ESC` は割り当てない**: Emacs の `exit-prefix`・`[escape]` は nem では `ESC` が Meta の前置き（keys §4.3）なので別のキーにならず、割り当てると前置きの待ちになって質問が終わらない（大原則: キーの意味は keys の仕様が決める。実機で確かめた）。⑶ 読み取り（`describe-key` など）とキー状態の順は、読み取りがいつも先（0.1.32 の `dispatchKey`）に揃え、`handleText`（IME の確定列）も同じ順にした。積んだ時の状態の数を覚える仕組み（`keyStateDepth`・`readerAboveKeyState`）は要らなくなって消した。再現手順 2 件（`M-% … RET … RET` → `describe-key` → `universal-argument` → `C-f`／`universal-argument`・`digit-argument 3`・`describe-key`・`universal-argument-more` → `SPC`）は `tests/ad1-state`（自前の台本。nem.mac の台本 27 に載るのは pin が段 7 に追いついたとき）。⑷ 派生の無かった `KeyReader`・`pushReader`・`readers` を消した（基線の R2 2 件）。⑸ `kmacro-repeat` の繰り返しのキーは固定の `e` のまま（変更前から同じ。[#78](https://github.com/ShinichiOkas/nem.win/issues/78)）。nem.mac の追従: bindings.js の `y-or-n-p` に `C-]`、`describe-key` など 1 打の読み取りはキー状態より先（nem.mac の issue に起票する）。
**段 2**（[共通仕様の文書](spec/ad1-commands.md) §7）。query-replace の各キーは**コマンドに割り当てる**（大原則 3: キーバインドはコマンドへの割り当て。Emacs の `query-replace-map` が「答え」を引くのは内部の作りで、nem には当てはまらない）。コマンドの名前 9 個（`query-replace-act` ほか）は Emacs・nem.mac に無い**追加**で、[deviations.md](deviations.md) の追加の一覧に載せる。割り当ての無いキーは Emacs のとおり状態を終えて普通に処理する（`replace.el:3674-3682`。見える変更）。y-or-n-p の `C-g` は質問を `Quit` で終える（Emacs は `abort-recursive-edit`。見える動きは同じ）。前置引数は `-` の条件（`when: prefix-not-integer`）・`digit-argument` の引数 `digit` を足す（§5.1）。

#### S-83
**段 3・4**（[共通仕様の文書](spec/ad1-commands.md) §2.1・§9）。`read-char`・`read-key-sequence` の基底を、キーの意味を決める基底と名前を分けて検査の対象外にし、基線に残さない。端末の char モードの振り分けは `terminal-char` のキーマップの割り当て（`bindings.js`）に置く。

**段 3 の実施（2026-12-03・0.1.20）**: 1 打を値として読む入力待ち（`read-char`・`read-key-sequence`）の基底を `KeyValueReader`（`KeyReader` と別の名前・入口は `take`）にし、機械検査 R2 の対象外にした（基線に残さない）。`C-g` の中断は Editor（`handleKey` の入力待ちの分岐）が鍵の層の関数 `key::isQuitKey` で 1 か所で扱い、読み取りは中断のキーを見ない。`SPC` は `key::insertedText`（キーの翻訳層）で空白にし、文字→キー名は `key::fromText`。`handleText` は `handleKey` を呼ばず内側の `dispatchKey` を呼ぶ（R3）。`describe-key` の端末の char モードの判定は `key::isTerminalEditorKey`（段 4 で `terminal-char` のキーマップに置き換える）。割り当て（`bindings.js`）の宣言・新しいコマンドは無い（読み取りはコマンドではなく、呼んだコマンド〔`describe-key`・`copy-to-register` など〕の入力待ち）。基線 88 → 78。見える動きは変わらない。Mac 追従: `Editor.swift:384-398`・`EditingExtras.swift`・`Help.swift` の 1 打の読み取りの基底を、キーの意味を決める基底と別の名前にし、`C-g`・`SPC` の比較をキーの翻訳層の関数へ（[nem.mac の issue #2](https://github.com/ShinichiOkas/nem.mac/issues/2)）。

#### S-84
**段 5**（[共通仕様の文書](spec/ad1-commands.md) §8.1）。マウスの事象（`<down-mouse-1>`・`<drag-motion-mouse-1>`・`<drag-mouse-1>`・`<mouse-1>`・`<double-down-mouse-1>`・ホイール）をキー事象にし、新しい入口 `handleEvent` で位置つきの事象を渡す。ドラッグ中の更新・ホイールは 1 画面の更新に 1 回に束ねる。ダブルクリックの語は `forward-word` と同じ定義。メニューは名前を呼ぶだけ。

**独立レビューの直し（0.1.40）**: ⑴ 押した所が窓の本文でなかった（モードライン・窓の外）ドラッグ・離しは事象にならない（`start` が無く `mouse-set-region` が誤りとビープを出していた回帰。`Editor::mouseEvent` が捨てる。共通仕様 §11・keys §1.3）。⑵ 束ねは実装した（`Inbox::take` が、続くドラッグは最後の位置だけ・続くホイールは刻みの合計だけにして 1 回で処理する。間に別の事象が挟まれば束ねない。端末のアプリへ送るホイールは刻みの数だけ送る）。⑶ ドラッグで端末の copy モードに入るのは `terminal-copy-mode` を名前で呼ぶ。⑷ **見える変更**: Ctrl+ホイール・Alt+ホイールは縦にスクロールしない（既定の割り当て無し。Emacs の `mwheel.el` は Ctrl が文字の大きさを変える `text-scale`・Alt は何もしない `nil`・Ctrl+Alt が `global-text-scale`。nem に文字の大きさのコマンドは無いので Ctrl 系は割り当てなし・Alt は Emacs と同じ。Shift は横スクロールのまま）。nem.mac は同じに追従する（nem.mac の issue #2）。

#### S-85
**段 6**（[共通仕様の文書](spec/ad1-commands.md) §8.1 の表）。`nem.insert` は `self-insert-command {text}` を**対話の経路**で呼ぶ（`nem.call("insert")` とは呼ぶコマンドも呼び方も違う。js-api §3.1 と矛盾しない）。`nem.gotoChar`→`goto-char`（範囲外は丸める）・`nem.findFile`→`find-file`・`nem.message`→`message`（新設）・`nem.setBufferText`→`set-buffer-text`（新設）。JS から見える誤りの出し方・戻り値は今のまま（同梱の JS の見た目が変わらない）。

#### S-92
**決定（2026-12-03）。根拠は 2 つ。① キーの割り当て（保留 D）: 利用者の指示「今はキーバインドが一部コアにハードコードされている部分もあるはずだ。そこも修正対象」と、nem.mac の `docs/architecture.md` AD-5 の決定「JS＝宣言…**キーの割り当て**…」。② 顔の既定（保留 E）: 利用者の指示には含まれない。AD-5 の本文（決定の節の「テーマなどの宣言」・界面表 9 行目「見た目: コア＝face の登録簿と描画、JS＝テーマ」）による。保留はどちらも「今変更すると混乱する」という時期の理由で、基準の例外ではないので解く）**（[共通仕様の文書](spec/ad1-commands.md) §5.5・段 8）。コアは仕組み（キーマップの登録簿・優先順位・引き・コマンド呼び出し）だけを持ち、全体・ミニバッファ・端末・検索中などのキーマップの割り当て（データ）は built-in の JS（`bindings.js`）の宣言にする。顔の既定は `faces.js`。両ファイルは nem.mac も同じものを使う。宣言が読めなければ起動の誤りとして扱う（コアに最小の表を残さない）。機能のモードのキーも宣言にする（S-95 で改めた。この決定の時点では AD-5「コアのままでよい」に従うとしたが、根拠が過去の整理だけで AD-1 に無いので撤回した）。nem.mac の Swift の表は逸脱で、直すのは nem.mac 側。検査 R7（S-86）が、コアに表を置くことを止める。

**8a の実施（2026-12-03・0.1.12）**: 割り当ては nem.mac の `Resources/modes/bindings.js`（d25792d。nem.mac の Swift は触っていない）に `nem.defineKeymap` の宣言で置いた（global 140・minibuffer 10・terminal 3。登録簿の突き合わせの食い違いは 0＝割り当ては今までと同じ）。コアは `Keymap`（登録簿・引き・`when`・親）と `KeymapService`（名前→キーマップ）だけで、`installDefault*` と登録簿の JSON からの既定の流し込みを削除した。built-in の最初に読み、読めなければ起動の誤り（エコーとダイアログ）。基線 149→102（R7 の 47 行。残る R7 の 11 行は機能のモードの表。当時は恒久の例外としたが S-95 で撤回して消した）。起動の遅れは `bindings.js` の評価 +6.5 ms（2 回目以降・同じ端末で前後を測った。WebView2 の立ち上がり約 400 ms の後で、ほかの built-in の読み込みは今までと同じ）。**Mac が追従するまでの影響（nem.mac issue #2）**: ⑴ Mac も `bindings.js` を読むが `nem.defineKeymap` が無いので何もしない（機能検出）。Mac の Swift の表がそのまま効く。⑵ 共通仕様の台本 26-packages の #1（機能 `command` 1.1）・#4（同梱の一覧の先頭に `bindings`）は、nem.mac 2294b02 で期待値を直した（Mac の再記録は nem.mac issue 4）。⑶ Mac が `bindings.js` を built-in の最初に読むようにするのは追従の項目（nem.win は `bindings.js` だけ先に読む）。⑷ `describe-key` の「定義した場所」（`built-in: bindings.js`）は 0.1.17 で nem.win に実装した（*Help* の末尾に「定義した場所: …」。user package は `user: <ファイル名>`、`init.js` は `init.js`。Mac は未追従）。**0.1.17 の直し（独立レビューの指摘）**: 起動の誤りの判定を「global が空か」から「bindings.js を最後まで読めたか」に直した（0.1.12 の判定は、`packages.js` が `<f1> P` を global に入れるので、bindings.js が無い・壊れていても誤りが出なかった）。確かめは `scripts/bindings-test.ps1`（regress に組み込み）。

**8b の実施（2026-12-03・0.1.33）**: 顔の既定は nem.mac の `Resources/modes/faces.js`（`nem.setFace` を 32 回。値・名前・順は `generated/registry.json` の `faces` と同じ。nem.mac の Swift は触っていない）に置いた。新しい API は足さず、`nem.setFace` を**同梱の JS の評価の中で呼ぶと「既定」になる**（customize の `[既定]`・`r`・保存する `@faces` の比べる相手）と決めた。機能 `face` を **1.1**（小版。`nem.features()`・packages.md §4.4・conformance 26-packages）にし、`faces.js` は `face` が 1.1 未満の実装では何もしない（Mac が追従前でも壊れない・古い nem.win のコアが `faces.js` を拾っても保存した顔を上書きしない）。**`custom.json` の `@faces` は `faces.js` の直後に当てる**（起動の順は 既定値 → `custom.json`〔`@faces` を除く〕 → `bindings.js` → `faces.js` → `@faces` → ほかの同梱 → user → `init.js`。顔の既定が先・利用者の保存値が後。読めない顔の知らせの順は今のまま）。コアは顔の名前付き登録簿と描画だけ（`Registry.cpp` の「registry.json の faces を入れる」経路を削除）。`faces.js` が読めなければ起動の誤り（`bindings.js` と別の知らせ）。**色の値の置き場**: `@名前`（`@secondary`・`@code-bg`・`@blue` など）と 0〜15 の 16 色の明暗の値は、実装の描画の層（`src/shell/ShellRender.cpp` の `themeColor`・`view::resolveColor`）が持つ（OS の色〔Windows ではアクセントカラー〕に合わせる値で、共通の宣言に入らない。AD-5 界面 9「コア: face の登録簿・描画」の描画に当たる）。**機能のモードのキーの監査**: コアにキー名とコマンド名の表を持つのは `special-mode`・`customize-mode`・`dired-mode`・`buffer-menu-mode`・`compilation-mode` の 5 つだけで（`Modes.cpp` の `registerCoreModes`。登録簿 `majorModes` の `keymap` と同じ）、AD-5 の「機能のモードとそのキー」と「モードの基本の形」に当たるとして恒久の例外にした（S-95 で撤回して宣言へ移した）。登録簿を読んでもう 1 度キーを入れる経路（`Registry.cpp`）は同じ内容で、出どころを 1 つにするため削除。基線の理由を「恒久: AD-5 …」に直した（R7 の 11 行。8b で基線の行数は増減しない）。**未確認**: nem.mac は Swift が自分の顔の表を持つので、`face` 1.1 の宣言への追従は nem.mac の issue #2（追従前は `faces.js` が黙って何もしない）。
#### S-96
**決定（2026-12-03・0.1.55。利用者の指示: 「13 は基本ルール違反、即直す」「そもそも未達になっていてはダメ」。根拠は大原則・AD-1「全コマンドは台本から検証できる」）。** 以前の `scripts/script-coverage.ps1` は「本体に入った」だけを数えていた（`expect`・`error` の無い呼び出し・`setup` の中の実行も数え、登録簿の全 341 件が「走った」になった）。これを「確かめた」に改めた。①「確かめた」の定義（共通仕様 conformance.md §2）: `setup` の外の段で本体に入り、その段が自分で確かめ（`call` の `expect`・`error`・`readFile`／`remote` の `expect`・`check`）を持ち、段と台本が合格したこと ② 台本の段の形: `check`（段のすぐ後に、効果を読む `call` を同じ段の中で比べる。観測の段を直前の段にまとめた。意味は同じ）。`keys`・`type`・`event`・`sleep` の段への `expect`（と `type`・`event`・`sleep` への `error`）は FAIL ③ 戻り値が `null` だけのコマンドへの `"expect": null` は何も比べないので確かめに数えない ④ 実行器は `<名前>TAB<1|0>` の一覧（1 = 確かめた）を書き、`scripts/script-coverage.ps1` が登録簿の実装済み全コマンドが 1 になるまで失敗にする。落ちた台本のコマンドは「確かめていない」に数え、落ちた台本があることも別に失敗として出す ⑤ 観測しにくかった効果の手: ドラッグ出し・共有は実行器のメモリ上のクリップボードへ書く（`yank` で読む）・Tetris は駒が `Math.random` で決まるので台本の `eval-expression` の中で固定して比べる・台本 60 `60-cov-effects` を足した ⑥ 試験 `tests/script-coverage/run.ps1`: 走っただけの一覧・`expect` の無い呼び出し・`setup` の実行・次の段の `expect`・落ちた台本・`check` の規則・`expect: null` を見逃さない。**nem.mac が追うこと**: 実行器の `check`・`expect` の FAIL・確かめた旗・台本の書き換え（nem.mac の `docs/impl/nem-win-handoff.md` §4）。
#### S-95
**決定（2026-12-03・0.1.46。利用者の指示、原文: 「過去がそうだったからそうする、は、理由にしない。AD-1 に照らして判断しなおし」）。** 8b で「恒久の例外」にした機能のモードのキー表（`special-mode`・`customize-mode`・`dired-mode`・`buffer-menu-mode`・`compilation-mode` の 37 件。R7 の基線 11 行）は、根拠が「AD-5 にそう整理された」だけで、AD-1（操作は名前付きコマンド・キーは割り当てにすぎない）にも大原則 2・3 にも根拠が無い。処理の本体（`dired-next-line`・`compile-goto-error` など）は名前付きコマンドでコアのまま、キーの割り当ては JS の宣言にした。

実装: nem.mac の `Resources/modes/bindings.js`（3b3c2b1。Swift は触っていない）に `nem.defineKeymap("special-mode", …)` ほか 5 つを足した。**キーマップの名前がメジャーモードの名前のときは、そのモードのキーマップに足す**（`KeymapService::find` が `ModeRegistry` のモードのキーマップを引く。`parent` は付けられない。`nem.bindKey` の `keymap` も同じ。js-api §3.2）。コアの `registerCoreModes` はモードの定義（名前・親・説明・フック）だけにした。登録簿 `majorModes` の `keymap` は移行前後で同一（実機の `--dump-registry` を移行前の版と突き合わせた。majorModes・keymaps・commands・options・faces・hooks・remote が全部同じ）。dired・customize・buffer-menu・help・compilation のキー（`n`・`p`・`d`・`u`・`s`・`^`・`g`・`q`・`SPC`・`DEL`・`<`・`>`・`TAB`・`RET`・`C-c C-c` など）は、隔離した環境の `--drive` で移行前と同じに効く。基線は 11 → 0。

**恒久の例外という種類を廃止した。** `scripts/ad1-check.ps1` は理由が「恒久」で始まる基線の行を失敗にする（変異試験に 2 件）。ほかの例外・免除（`ad1-check` の免除・`deviations.md`・`decisions.md` の W-*）は、AD-1・大原則・共通仕様に根拠が書けるものだけ残した。表は [impl-win §6](spec-ad1-commands-impl-win.md)。是正: W-16（「直すまでは nem.mac の現状が仕様」を撤回）・W-6・W-3（根拠を共通仕様・大原則 4 に書き直し）・G-07（解消）。**W-30（マウスを nem.mac の実装に合わせる）は根拠が無いので [#83][i83] で決め直す（期限 2026-12-10）。**

nem.mac は `bindings.js` を読んでも `nem.defineKeymap` が無い間は何もしない（機能検出）ので壊れない。追従は nem.mac の issue #2 に追記した（`nem.defineKeymap` の実装・名前がモードの名前のときそのモードのキーマップを指す・Swift のモードのキー表の削除）。

#### S-94
**段 7**（[共通仕様の文書](spec/ad1-commands.md) §6.7・§7.4）。実装: `SearchCommands.cpp`（`ISearch` に切り替え・履歴・貼り付け・編集・置換への移行・ヘルプの画面）・`QueryReplace.cpp`（`u`・`U` の取り消しの積み・`e`・`C-r`・`C-w`・`d`・スクロール・再帰編集の状態）・`features/occur/Occur.cpp`（`occur`・hi-lock）・`KeyName.cpp`（`quotedCharText`・`isEscapeKey`）・同梱の JS（`bindings.js` の `isearch`・`query-replace`・`isearch-help`・`recursive-edit`・`occur.js`）。キー状態に `passesThrough`（再帰編集の状態は割り当ての無いキーを終えずに通す）を足し、状態のキーマップに `M-…` があれば `ESC` を Meta の前置きとして状態で引く（`ESC x` が状態の外のコマンドなら検索を終えてから処理）。**決めたこと（利用者への確認は要らない。根拠は §6.7・§7.4）**: ⑴ `M-p`・`M-n` は Emacs の既定（`search-ring-update` = nil）どおり履歴の語をミニバッファで編集する。⑵ `M-s SPC` の既定は ~~nem の今の動き（しない）のまま~~ → **独立レビュー N5（0.1.42）で取り下げ**: Emacs のとおり文字列の検索で既定有効・`[ \t]+`（改行を含まない）。⑶ 記号（symbol）の検索は nem の語の定義（`_` を含む）と同じ範囲。⑷ 文字の折り畳みは Unicode の NFD から作る簡約版。⑸ 切り替えを使った検索の記録は `(?i)`・`(?-i)` つきの `re-search-*`。⑹ `C-q` の 8 進の後の終わりの打は捨てる（Emacs は RET・SPC 以外を読み戻す）。⑺ `u`・`U` を `answers` の語彙に足す。`e`・`C-r`・`C-w`・`d`・スクロールは `answers` に積まない（再生できない）。⑻ `exit-prefix`（`ESC`）は足さない。⑼ `help-quit` は isearch のヘルプの画面の間だけ。⑽ `C-u M-y`（キルリングの選択）・`C-u M-%`（単語区切り・後ろ向き）・入力法のキーは未対応。

**段 7 の独立レビューの直し（2026-12-03・0.1.42。根拠は大原則・Emacs の一次資料 `isearch.el`・`regex-emacs.c`）**: ⑴ N1: 台本 28-isearch-more（ゆるい空白・`M-p`/`M-n`・`M-e`・`M-y`・`C-M-w`・`M-s i`・`M-s h r`・`M-s h l`・`C-M-%`）と、共通仕様の台本がエコーを読めないので `scripts/regress.ps1` の `isearch-echo-prefix`（エコーの接頭辞）。⑵ N2: Mac の追従は nem.mac の issue #2 に追記。⑶ N3: 段 7 の版の記録を 0.1.35〜0.1.36 に直した（履歴は書き換えない）。⑷ N5（決定）: `M-s SPC` のゆるい空白は Emacs のとおり、文字列の検索は既定で有効・正規表現の検索は既定で無効、空白の連なり 1 つが `[ \t]+`（改行を含まない。正規表現の検索では `[...]` の中・逃がした空白・後ろが `*` `+` `?` `\{` の空白の連なりは字面のまま）。⑸ N6（決定）: エコーの接頭辞は Emacs の `isearch-message-prefix` のとおり（`Failing`・`Wrapped`・`Overwrapped`・`case-sensitive`・小文字の方式名。回り込みの印は `DEL` の探し直しで消える。`isearch.el` の状態の積みは nem に無いので、`DEL` は始めた位置からの探し直し）。⑹ N4（既存・回帰ではない）: `C-s` の連続検索が重なる一致を 1 文字ずつ進む件は nem.win の issue #82（期限 0.1.45。仕様 §9 の「重なる一致（必須）」・commands §9.3.1 の記録の規則と一緒に直す）。

**既知の差の解消（2026-12-03・0.1.46。大原則 4・5。根拠は Emacs の一次資料 `isearch.el` 1953 の `isearch-repeat`・`kmacro.el` の `kmacro-call-macro`）**: ⑴ #82: isearch の続けての検索は重なる一致を 1 つの一致として次へ進む（`aaaa` で `C-s aa C-s` は [2,4)。以前は 1 文字ずつ進み [1,3)）。空の一致だけ向きへ 1 文字進める。共通仕様 features §9・commands §9.3.1 の 3. を直し、台本 28-isearch-more・regress の `isearch-overlap` を足した。⑵ #78: `call-last-kbd-macro` の繰り返しのキーは呼んだキー列の最後のキー（キーマップの仮のキー名 `<repeat-key>` を状態に入るとき解く。キー名の固定は消えた）。キー列（2 打以上）で呼んだときだけ状態を積む（`M-x`・1 打の `F4` は積まない）。台本 12-macros・regress の `kmacro-repeat-key`。Mac の追従は nem.mac の issue #2 に追記（2026-12-03）。

**既知の差の解消（2026-12-03・0.1.49。大原則 4・5。根拠は Emacs の一次資料 `search.c` の `search_buffer_re`〔`re_search_2` の stop にポイント〕・`isearch.el` の `isearch-repeat`・`isearch-search`）**: ⑴ #101: 後ろ向きの正規表現（`re-search-backward`・`C-M-r`）は、一致の終わりがポイント以下のうち頭が最も後ろのもの（以前は頭から重ならない一致を並べて頭がポイントより前の最後を採った。`aaa` の末尾の `aa` は [1,3)・`aaaa` の末尾の `a+` は [3,4)）。仕様の features §9・§12 の「差」の文を、この動きの必須の記述に書き換えた。`Search.cpp` は領域の終わりをポイントにして頭を 1 つずつ戻す（近くは直接の照合、遠くは前からの全部の一致の数え上げ。約 210 万字で 1〜45 ms）。⑵ #100: `re-search-forward` は探し始めの位置の空の一致を飛ばさず採る（以前は 1 文字進めた）。isearch の続けての検索は空の一致のとき向きへ 1 文字進め（後ろ向きは戻り）、始めた直後は進めない。マクロの記録は、始めた位置から探して着かない（空の一致を重ねた）とき、isearch がしたとおりに `forward-char`・`backward-char` を検索の呼び出しの間に挟む（commands §9.3.1 の 3.）。`C-M-s ^ RET` は `re-search-forward {regexp:"^"}` 1 つで再生してもポイントは動かない。台本 `36-search-regex-backward`。nem.mac には docs/impl/features.md に申し送りを書いた

**既知の差の解消（2026-12-03・0.1.52。大原則 4・5。根拠は Emacs の一次資料 `kmacro.el` の `kmacro-call-macro`・nem の字の単位〔concepts §3.1〕）**: ⑴ #102: 後ろ向きの正規表現の探す頭は書記素の境目だけ（サロゲートペアの後半・結合文字などの途中から始まる一致を採ると、頭が次の字の頭へ丸められてポイントの位置の「成功」になっていた。#101 の直しの回帰）。`Search.cpp` の直接照合（kProbe）は書記素の位置を戻し、全部の一致を調べる走査は頭が書記素の境目の一致だけを数え、探し直しは次の書記素の境目から。台本 36-search-regex-backward・regress の `regex-backward-surrogate` を足した。⑵ #104: kmacro の繰り返しのキーは引数なしか正の数のときだけ（`C-u 0 C-x e`・負の数では状態を作らない）・「(Type e to repeat macro)」はエコーに文言が出ていれば出さない（`call-last-kbd-macro`・`kmacro-end-or-call-macro` とも）。仕様の ad1-commands §5.1・commands §9.5 に引数の条件を書き、台本 12-macros・regress の `kmacro-repeat-count` を足した。⑶ #15: 400 万字の区切りは #101 で無くなり、約 760 万字の本文でも改行をまたぐ後ろ向きの検索が正しく働くことを実機で確かめて閉じた（known-issues・spec-audit の旧い記述を直した）。

#### S-93
**決定（2026-12-03。測定して決めた）**: S-92（宣言の JS 化）と S-84（マウス）の小さい 2 点。⑴ **宣言の評価結果の写しは置かない**。測定（`scripts/perf.ps1 -Select startup`。空の起動の初回・2 回目以降の中央値。ほかの作業が走る PC で CPU 25〜40%）: 最初の描画の終わり 0.62・0.74 秒、最初の打鍵が画面に出る 0.71・0.75 秒で、その差は 0.1 秒未満（体感できない大きさ。共通仕様の目標）。宣言（`bindings.js`）の評価そのものは数十 ミリ秒で、待つ時間の大半は JS のホスト（WebView2）の立ち上がりなので、写しを置いても縮まらない。再測定の条件〔宣言の評価が 100 ミリ秒超・最初の描画と最初の打鍵の差が 0.2 秒超〕は共通仕様の文書 [spec/ad1-commands.md](spec/ad1-commands.md) §5.5 に書いた。⑵ **マウスのコマンドの `rec` は `false`**（位置と窓の id が再生で安定しない。`true` にして再生の失敗を誤りにする案は採らない）。実装は既にそうなっている（登録簿の `mouse-*`・`drag-region` は `rec: false`。`iface-diff commands` が仕様と比べる）。

**測定の内訳（追記。2026-12-03。`NEM_STARTUP_LOG` の段・`scripts/perf.ps1 -Select startup`。空の起動の初回 3 回・2 回目以降 7 回、プロセスの開始からの中央値、CPU 15% のとき）**: 最初の描画の終わり 325 ms（2 回目以降 351 ms）、最初の打鍵が画面に出る 406 ms（同 395 ms）。段別（初回・ms）: `main` 14・`window` 64・`core.state` 78・**`host.controller`（WebView2 の用意が終わる）355**・`page.request.html` 367・`core.ready` 397・`js.bindings.js`（宣言の JS の評価が終わる）462・`js.tetris.js`（同梱の JS の最後）549。つまり、宣言（`bindings.js`）から同梱の JS の最後までの評価は約 87 ms（同梱 1 本ごとに 3〜10 ms。`bindings.js` 1 本は十数 ms）で、待ちの大半は **`core.state` から `host.controller` までの約 277 ms（WebView2 の立ち上がり）**。この間に宣言の評価は含まれず、写しを置いても縮まらない（決定どおり）。最初の描画と打鍵が効くまでの差は 81 ms（0.1 秒未満）。再測定の条件（宣言の評価が 100 ミリ秒超・差が 0.2 秒超）は超えていない。

#### S-86
再発防止の台本。`scripts/ad1-check.ps1` を `scripts/regress.ps1` の先頭から走らせる。基線は 50 件（キー名の直接比較・`onKey`・`handleKey` の逆向き・窓/OS の入口）。基線は段ごとに減らし、最後に空にする。

#### S-87
**決定（2026-12-03。安全の判断）**: `nemac:` のリンクで UNC（`\` で始まる）のパスを開かず、理由をエコーに出す。共通仕様 files-state §4.3 は、`nemac://` の入口を「Web ページから呼ばれても安全なように」「開く」だけに絞る（必須）と定め、Windows の絶対パスを「ドライブ文字か UNC で始まる」とする（Windows の案・固有）。リンクから UNC を開くと OS が資格情報（NTLM）を相手のサーバーに渡すので、§4.3 の「安全なように」の目的に照らして、リンクの入口では UNC を断る（コマンドライン・`file:`・ドロップは今のまま）。大原則・Emacs からは決まらない。Windows にしか無いパスの種類の扱いなので、Mac のコードの変更は無い（Mac も同じにする: Windows は UNC のリンクを断ると §4.3 の Windows の案に書く）。

#### S-88
**Emacs の動き**: `message` は `*Messages*` バッファに履歴を残す（[src/xdisp.c](https://github.com/emacs-mirror/emacs/blob/master/src/xdisp.c) の `message3`・`message_dolog`）。`C-u C-SPC` は `set-mark-command` の引数付きで `mark-ring` を戻る（[lisp/simple.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/simple.el)）。一次資料は関数名だけで、動かして確かめていない。
**決定**: W-20 の「`*Messages*` は作らない・mark ring は作らない」を取り下げ、Emacs のとおり作る（大原則 4: 違えない。nem.mac の現状も無いので両版とも作る）。名前は `*Messages*`（バッファ）・`set-mark-command`（引数）。登録簿の変更は `set-mark-command` の引数の意味だけ。実装は AD-1 の是正の後。

#### S-89
欠番（取り下げ）。Ctrl+Shift+文字を Shift を落として `C-a` として扱うのは nem.mac の仕様（keys §2「Shift は文字に畳む」）で、nem.win も同じ（大原則 4）。決めることが無い。

#### S-90
W-16 の決定の列挙どおり **7 項目**を、Emacs のとおりに nem.mac で直す（W-16 で決定済み。項目の列挙は [platform §4][p4] の W-16 の行）。S-13 はこの行に一本化した。ほかの nem.mac の仕様の現状（`<f3>`・端での scroll・`recenter-top-bottom`・`case-replace` など）は共通仕様が定めているので、そのまま（決め方: 共通仕様が決める）。nem.win は仕様に従っているので、nem.mac が直してから追従する（片方だけ変えない）。
**Emacs の動き**（一次資料は `master`。2026-12-03 に読んだ。動かして確かめてはいない）:
1. 取り消しで変更の印を下ろす: [lisp/simple.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/simple.el) の `primitive-undo` が `(t . TIME)` の要素（元の更新時刻の記録）に当たると、ファイルの時刻と合えば `set-buffer-modified-p nil`。
2. レジスタはバッファを閉じたら位置を失う: [lisp/register.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/register.el) の `point-to-register` はマーカーを持ち、`register-val-jump-to` は `marker-buffer` が無ければ `user-error` 「`That register's buffer no longer exists`」。
3. `kill-buffer` の確認: `kill-buffer--possibly-save`（[lisp/simple.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/simple.el)）が、変更のあるファイルのバッファを閉じる前に聞く（S-38）。**nem.win は 0.1.41 で実装済み**（プロンプトは `read-multiple-choice` の long-form＝`completing-read`: 「`Buffer <名前> modified; kill anyway? (yes/no/save and then kill) `」。呼ぶ `Fkill_buffer` は対話のときだけ聞く〔`INTERACTIVE && modified`〕ので、対話でない呼び出しは聞かない。nem.mac の仕様 concepts §2.5 に書いた）。
4. 連続入力の結合は 20 文字: `amalgamating-undo-limit`（既定 20）と `undo-auto-amalgamate`（[lisp/simple.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/simple.el)）。
5. 誤った呼び出しはマクロに残さず、定義も終える: `command-error-default-function`（[src/keyboard.c](https://github.com/emacs-mirror/emacs/blob/master/src/keyboard.c)）が `Fdiscard_input` を呼び、`Fdiscard_input` は定義中のマクロなら `Fcancel_kbd_macro_events`（最後のコマンドを捨てる）に続けて `end_kbd_macro`（定義を終える）を呼ぶ。W-16 の「誤ったら記録しない」は Emacs の半分なので、**定義も終える**ところまで Emacs のとおりに直すただしミニバッファの `C-g`（`minibuffer-quit`）では定義を終えない（Emacs は `minibuffer-quit` を `discard-input` の対象にしない）。nem.mac も nem.win の今の動きも直す（未実装・決定済み）。
6. 再生でも直前のコマンドを変える: [src/macros.c](https://github.com/emacs-mirror/emacs/blob/master/src/macros.c) の `execute-kbd-macro` は、マクロの 1 つ 1 つのコマンドを `command_loop_1` で走らせるので、`last-command` が変わる。
7. JS の型違いは例外: Emacs の関数は型違いの引数に `wrong-type-argument` を出す（切り捨てて続けない）。nem は JS の呼び出しで同じく例外にする（js-api §3.0 の文を直す）。

**issue 81 の決定（2026-12-03。共通仕様に反映済み）**: ⑴ 5 は共通仕様 commands §9.4 に書いた（誤りで終わった記録は捨て定義も終える。nem.win は実装済み・nem.mac の Swift は未追従）。⑵ `quit-window` の「前のバッファ」は、その窓にこれまで出ていた最近の生きている物（Emacs の `window-prev-buffers`）。無い窓だけ `C-x b` の既定（`otherBuffer`）。`*Messages*` は Emacs でも `C-x b` の既定の候補になる（`emacs -Q` の最初の既定は `*Messages*`）ので `otherBuffer` は変えない（concepts §2.4）。nem.mac は `otherBuffer` のままなので未追従。⑶ 打ちかけのキーのエコー（`C-x-`・`C-u 3-`）は `*Messages*` に残さない（Emacs の `echo_keystrokes` は `message3_nolog`。concepts §10）。nem.mac は未追従。

#### S-91
**Emacs の動き**（一次資料: `lisp/emacs-lisp/package.el` 3127-3154・3323-3353・3829、`tabulated-list.el` 235-247、`simple.el` 580-590。[spec/packages.md §5.1](spec/packages.md)）: `package-menu-mode-map` は `r` = `revert-buffer`、`g` は親の `special-mode-map` の `revert-buffer`。`package-menu-mode` は `revert-buffer-function` を設定し、`package-menu-refresh` は `revert-buffer` の旧名（27.1）。
**決定**: nem の `*Packages*` もそのとおり（`g`・`r` = `revert-buffer`）。読み直しの中身（JS）をコマンドの界面に載せる口が無かったので、`defineMajorMode` に `revert` を足す（AD-5 の界面: モードの宣言は JS。`indent`・`preview` と同じ親子の引き方）。登録簿の `majorModes` の宣言の項（`modeDeclInfo`）には載せていない（nem.mac が足すときに揃える）。予約のコマンド 4 つは、中身が無いコマンドなのでコアが `defineUnimplemented` で登録する（nem.mac は `packages.js` を置く場合に）（CLAUDE.md の作業の約束）。新しい名前・引数は無く、登録簿の違いは `implemented: false` の 4 件だけ。

### nem.mac の更新

#### S-50
形の表と線の位置は nem.mac の `BoxDrawing.swift` と同じ作り。記号（①・☎ など）が隣と重なる件は罫線と別で、[#19][i19] に残る。

#### S-51
nem.win のコードは前からこの形で、単体の確かめに `C-M-<`（送れない）と `<>`（文字）を足した。

#### S-52
Windows では起動用のコマンドが `nem.exe` そのものなので、起こした親がコンソールを持つ起動をコマンドからとみなす（[W-10][wdec]）。起動中の nem に渡す場合は、起動中の nem のディレクトリを変えない。

#### S-53
表示側の確かめのために、nem.mac と同じ名前の試験の口 `NEM_PREVIEW_CLICK` を足した。

#### S-64
同梱の `c-family.js` は書き換えずに使う。`electricWhen` は打った 1 文字ごとにコアで見る（JS は呼ばない）。

#### S-65
`prog-mode` の説明文はコアが持つので、同じ文にした。

#### S-21
nem.win では `llm {provider: "apple"}` は理由つきの誤りになり、`siri` は同梱の JS のコマンドとして在る。

#### S-22
設定項目は `llm-instructions`・`llm-default-models`（`ai-presets.js`）と `compilation-error-regexp`（`project-types.js`）。`compilation-mode`・`grep-mode` は、同梱の JS を読む前にコアで登録する。

#### S-40
決めたのは利用者（nem.mac の側で決めた）。フォントの大きさと行の高さを変えない・TeX や Mermaid などの図を出さない・`##` などの見出し記号を出したままにする・WYSIWYG を目指さない。横スクロールと折り返し・行番号（既定オフ）・表の桁揃えは S-42・S-44・S-45。以前の nem.win の表の案は、この仕様に置き換わった（[記録][spec-table]・W-31）。

#### S-41
nem.win では、桁の幅より広い字形（①など）は縮めずに桁の頭から描く（[W-32][wdec]。nem.mac のコードに合わせた）。

#### S-47
[commands §10.1][cm101] の、GNU Emacs とまだ違う名前（`set-option`・`describe-option`・未実装の `redo`）は、直すかが未決。両版でいまの名前を使う。

### 決定済み（表 2）と未決（表 3）の補足の続き

#### S-11
今は両版とも今の正規表現。同梱の JS の既定値なので、直せば両版に効く。[W-12][wdec]（仮）で「両版で広げる」と決めた。実装はこれから。

#### S-13
W-16 の決定（すべて Emacs に寄せて nem.mac を直す）の親の行。**項目と根拠は S-90 に一本化した**（S-38 の `kill-buffer` も同じ決定）。[W-16][wdec]（仮）。nem.win は直るまで nem.mac の現状を仕様とする。

#### S-24
2026-11-30 に利用者が「後でまとめて両版で」と決めた。移す内容は決まっていて、時期が未定。

#### S-71
`user-scripts-directory`（既定 `~/.nem/scripts`）の直下の `*.js` を、built-in package の後・`init.js` の前に名前順で読む。下位のフォルダ・`.`/`#`/`~` で始まる名前は読まない。同名のファイルは両方読み、後が勝つ。`package-load-list`（既定 `["all"]`）はこの層にだけ効き、**どちらも `custom.json` からだけ効く**（init.js より前に要るため）。Emacs の User Lisp ディレクトリ（`user-lisp-directory`・init より前）に当たる。nem.win の実装の足がかり: `Startup.cpp` と `JsPort::loadStartup`。

#### S-72
ヘッダは JS のコメントなので、古い nem・nem.mac の古い版では無視され動作が変わらない。同梱の `doctor.js`・`tetris.js` と nem.mac 共通の built-in（nem.mac の `Resources/modes`。`scripts` に改める。S-79）は、この決定でバイトを変えない（ヘッダ無しの JS として有効）。

#### S-73
仕様の版 0.2 は中身が未確定なので、`nem.generate` を実装済みの nem.win も仕様の版は 0.1 のまま。仕様の版だけを要求の単位にすると `doctor.js` が読めなくなるので、機能ごとの版を持つ。機能は js-api §3 の節のまとまり（`buffer`・`command`・`option`・`mode`・`hook`・`face`・`project`・`timer`・`ai-preset`・`platform`・`generate`・`package`）で、出発は全部 1.0。互換を保つ追加は小版・壊す変更は大版。要求の判定は `nem`＝以上、機能＝大版が同じで小版が以上。**機能 `generate` は nem.mac が S-69 を取り込むまで nem.mac の `nem.features()` に無い。**

#### S-74
`list-packages` は読み取り専用の `*Packages*`（`package-menu-mode`）。Emacs の `i`・`d`・`x`・`U` は予約（v1 は未実装）。`M-x version` は実行ファイルの版だけ（変えない）。

#### S-75
nem には今 `-q` が無い。Emacs の `-q` は init ファイルとインストール済みパッケージの自動有効化を止める（Startup Summary の手順 7・8・14）。`-Q`・`--no-site-lisp` は nem に site-lisp も起動の画面も無いので作らない。`-q` の起動では `custom.json` へ保存しない（決定。[共通仕様の文書 §5.2][spec-pkg] のとおり）。

#### S-76
nem.win の決まりは [spec/features.md](spec/features.md) に書いた。0.1.5（`tetris`）・0.1.7（`doctor`）は JS だけの追加でも修正番号を上げていたが、この決まり以降は上げない。nem.mac の built-in package は署名したアプリの中なので、更新はアプリの更新（固有）。

#### S-77
**決定（2026-12-03。大原則 → 共通仕様 → Emacs の一次資料の順に確かめた）**: パッケージ管理は v1 の範囲外のまま。共通仕様 packages §8 が定める範囲は「名前の予約」と「置き場の推奨」だけで、実装する物が無い（§8.1: ダウンロードして実行する形になり、nem は API キーなどの秘密を持ち JS が外へ何でも出せるので、署名・信頼・版の固定の方針が先。Emacs の `package.el` の事実は §8 の表）。nem.win は §8.2 のとおり、予約した名前（コマンド `package-install`・`package-refresh-contents`・`package-upgrade`・`package-upgrade-all`・`package-delete`、設定項目 `package-archives`・`package-check-signature`・`package-user-dir`・`package-enable-at-startup`・`package-quickstart`）を宣言しない・作らず、台本 44 で呼ぶと誤りになることを確かめる。置き場（`<状態の置き場>/packages/<名前>-<版>/`）は、管理が入るときに作る（手で置く `scripts/` と混ぜない）。Emacs の `package.el` に当たる物。ダウンロードして実行する形になるので、署名・信頼の方針が先（それまで v1 の範囲外と決めた）。名前だけ予約した置き場: 管理される物は `~/.nem/packages/<名前>-<版>/`（`package-user-dir`）、手で置く物は `scripts/`。

#### S-78
Emacs の用語との対応表は [共通仕様の文書 §1][spec-pkg]。既存の文書の直し: この追跡表の S-68・S-70、[spec/generate.md](spec/generate.md)、[spec/features.md](spec/features.md)、issue #51。built-in package の置き場の名前は `scripts` に一本化する（決定。S-79）。

### 2026-12-03 の決定（旧・未決 19 件）の根拠

**確かめた版と方法**: GNU Emacs `master`（`configure.ac` は 32.0.50）と `emacs-30`・`emacs-29` の枝を、2026-12-03 に `raw.githubusercontent.com/emacs-mirror/emacs/…` から読んだ。関数の定義が根拠。公式マニュアル（gnu.org）は読んでいない。Emacs の URL は `master` のファイル（関数名で探す）。

**書き方**: 決めた動きは名前付きコマンド（Emacs と同名）の動きとして書く（キー名の直接処理を前提にしない）。各決定に「Emacs の名前」と「nem の登録簿での名前」を書く。登録簿は nem.mac `72bc637` の `generated/registry.json`。実装は「AD-1 の是正の後で実装」（利用者の指示 2026-12-03: 全実装を AD-1 に従う形に直す。是正の仕様は `docs/spec/ad1-commands.md`・`scripts/ad1-check.ps1`）。

#### S-16
**Emacs の動き**: [compile.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/progmodes/compile.el) の `compilation-start` は `shell-file-name` でコマンドを `start-file-process-shell-command` で非同期に走らせ、終わりは `compilation-sentinel` → `compilation-handle-exit` が「`exited abnormally with code N`」「`finished`」と書く（`grep` は [grep.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/progmodes/grep.el) の `grep` が `compilation-start` を呼ぶ）。道具が無いときも、シェルが出した文と終了コードが出るだけで、案内の文は足さない。
**決定**: 標準の文言（仕様の必須）を変えない。案内（原因と `M-x customize-external-tools`）は nem 固有の追加として**別の行**に書く（Emacs の文言と混ざらない）。nem.mac も同じにする。
**Emacs の名前**: `compilation-start`・`compilation-handle-exit`・`grep`・`compile`。**登録簿**: `grep`・`compile`（既にある）。`customize-external-tools` は nem 固有（[共通仕様の文書][spec-ext]。72bc637 の登録簿には無い）。
**行ごとの結果（#62。Emacs の動きで決める）**: ① grep の終わり: Emacs の `grep-exit-message`（[lisp/progmodes/grep.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/progmodes/grep.el)）は、出力が無ければ終了コードによらず `finished with no matches found`、終了コード 0 で出力があれば `finished with matches found`、それ以外は `compilation-handle-exit` の `exited abnormally with code N`。nem.mac の仕様（features §3）の標準の文言はこれに従うので、**標準の文言は変えない**（nem.win が今返す「`Grep: 失敗しました（終了コード N）…`」「先頭のコマンドが無ければ終了コード 1 でも `exited abnormally with code 1`」は、標準の文言を変えているので直す対象〔[deviations.md](deviations.md) の G-08〕）。② `M-!`・`M-|`・`compile` も標準の文言（`(Shell command failed with code N)`・`Compilation exited abnormally with code N`）を変えない。③ 原因の案内（先頭の語が見つからない。`M-x customize-external-tools`）は、**別の行**に足す。④ ai の提供元の誤り（`通信できません: <理由>` の後ろに足す文）・`apple` の言い替え・WebView2 が無いときの答えは、nem.win だけの状況（OS にその機能が無い）の表示で、共通仕様の固有（[spec/external-tools.md §3](spec/external-tools.md)）。nem.mac の標準の文言は変えない。

#### S-20
**Emacs の動き**: 該当なし（Emacs の Lisp 処理系は 1 つで、エンジンの差が無い）。
**決定**: 原則から導く。「Mac で作った JS は、見た目も含めて完全に同じに動く」（nem.win の合格条件）を確かめるには、エンジンの作りで決まりやすい振る舞いを測る台本が要る。共通の台本 `conformance/24-js-engine.json`（データだけ。コードは変えない）を、**エンジンに依らない期待値**（仕様が定める振る舞いだけ。エンジンのメッセージの文字列は入れない）で共通仕様に置く（2026-12-03）。エンジンの違いが出る点は仕様の側で決めた（[conformance-js-engine.md §2][spec-conf]）: ⑴ 入れ子ではマイクロタスクを一番外の入口が戻るときだけ流す（js-api §1.3） ⑵ 入れ子の内側の失敗を外が catch した後のエコーは**委任**（比べない） ⑶ 引数の型の橋の端の値は必須（js-api §3.0 の「別の実装は例外にしてもよい」を取り下げ） ⑷ 大域に `window`・`document`・`location`・`name`・`top`・`self` が無い（js-api §1.2）。
**登録簿**: コマンドは増えない（台本だけ）。nem.win は実行器で全段通る（実装の変更なし）。Mac は JavaScriptCore での通りを確かめる（nem.mac の issue）。

#### S-26
**決定（2026-12-03。前の決定を取り下げて Emacs のとおりに戻す）**: 伏せ字の入力欄でも `kill-region`・`kill-line`・`kill-word`・`backward-kill-word` は通常どおり動かし、切った字は kill ring に入る。
**Emacs の動き**: `read-passwd`（Emacs 29 までは [lisp/subr.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/subr.el)、30 以降は [lisp/auth-source.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/auth-source.el)）は、ミニバッファの準備で元に戻す記録を切り（`buffer-undo-list` を `t`）、キー入力の記録を止め（`inhibit--record-char`）、`select-active-regions` を切り、`read-passwd-map`（`minibuffer-local-map` の子で `C-u`・`TAB` だけ上書き）を使い、終わると `erase-buffer` する。**kill ring へ入れない処理は無い**（`C-k`・`C-w` は `minibuffer-local-map` のままで、ソースを読んだ範囲では切った字は kill ring に入る。動かして確かめてはいない）。
**取り下げの理由**: 前の決定（「Emacs の実装より安全側に、意図して違える」）は、大原則 4（違えてよいのは OS の性能の活用との対立だけ）に照らして根拠が書けない。共通仕様 ai §2.4 は鍵の値を出さないことを定めるだけで、kill を止めることは定めていない（仕様が沈黙）ので、Emacs の慣習のとおり。nem.mac も同じにする（今の nem.mac の動きも Emacs と同じなので、nem.mac の変更は無い）。クリップボードの履歴に鍵が残る懸念は、OS の機能（クリップボードの履歴から除く指定。os-integration.md）の活用として別に決める。
**Emacs の名前**: `read-passwd`・`kill-region`・`kill-line`。**登録簿**: 変更なし。#8 は、この決定に合わせて直した（nem.win の実装は不要）。

#### S-27
**Emacs の動き**: [lisp/faces.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/faces.el) の `defface warning`: `(default :weight bold)`・`((class color) (min-colors 16)) :foreground "DarkOrange"`・（それ以下は `yellow`）。明るい背景・暗い背景の区別は無く、**橙の太字**。
**決定**: `warning` の既定を `{"bold":true,"fg":{"named":"orange"}}`（名前付きの色 `orange`。`list-marker` と同じ名前。実際の色は固有で、明暗のテーマごとに読めるよう決める）にする。番号 3（ANSI の黄）はやめる。nem.mac の生成物 `generated/modes.md` の `warning` 行と、nem.mac のコアの顔の既定を直す。
**Emacs の名前**: face `warning`。**登録簿**: 顔 `warning`（`generated/modes.md`「既定の顔」。コマンドは無い）。

#### S-28
**決め方（大原則 → 共通仕様 → Emacs の慣習）で決め直した（2026-12-03。前の決定「上限を外す」は取り下げ）**: nem.mac の [architecture.md AD-5 の界面 12](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/architecture.md)（暴走対策・版）は、コアが「JS の処理に時間の上限を設けて打ち切る」ことを定め、js-api §1 は「時間の上限は未実装（AD-5 界面 12 に予定）」と書く。Emacs の Lisp に時間の上限が無いこと（`C-g` の `quit-flag` で止める。[src/keyboard.c](https://github.com/emacs-mirror/emacs/blob/master/src/keyboard.c)）は Emacs の慣習で、大原則・共通仕様が定めている上限を外す根拠にならない。
**決定**: 上限は大原則 2（AD-5 の界面）のとおり**持つ**（nem.win は 30 秒）。直すのは [#17][i17]: 上限を超えると以後 JS が全部使えなくなる不具合。超えたら走っている JS を中断し、JS の状態（realm）を回復して、以後の JS が使えるようにする（WebView2 の実行を中断する作り・`resetRealm`。大きい作業）。`C-g`（`keyboard-quit`）でも JS を止められるようにする（Emacs の慣習。大原則・共通仕様が沈黙）。nem.mac は上限そのものが未実装なので、AD-5 界面 12 のとおり足し、同じ回復を持たせる（Mac も同じにする）。
**Emacs の名前**: `keyboard-quit`・`inhibit-quit`。**登録簿**: `keyboard-quit`（既にある。JS の実行中にも効くようにする）。
**実装での決定（nem.win 0.1.29。大原則 → 共通仕様 → Emacs で決めた）**: ⑴ 中核は JS の答えを待つ間、100 ミリ秒ごとに待っているキーの列を見て、`keyboard-quit` に当たるキー（`key::isQuitKey`）があれば取り出して JS を打ち切る（待つ間は主ループが止まるので、キーを 1 つずつ処理する通常の経路では間に合わない）。取り出した事象も処理済みに数える。⑵ 打ち切った（時間切れ・C-g）後は JS の状態（realm）を作り直し、built-in・user・init.js を読み直す（`Editor::recoverJs`。登録簿のコマンド・フックは同じ名前が置き換わる）。回復の最中にまた止まれば諦める（以後の JS は使えない）。WebView2 のプロセスが落ちた場合は対象外。⑶ 上限は試験用に環境変数 `NEM_JS_TIMEOUT_MS` で縮められる（利用者向けの設定項目にはしない）。**Mac も同じにする**（Mac は上限そのものが未実装）。

#### S-29
**Emacs の動き**: [lisp/progmodes/grep.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/progmodes/grep.el) の `grep` は `compilation-start`（[lisp/progmodes/compile.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/progmodes/compile.el)）を呼び、`start-file-process-shell-command` の**非同期の子**として走らせ、`compilation-filter` が出力を足し、`compilation-sentinel` が終わりを書く。走っている間も編集できる。
**決定**: `grep` は非同期の子で走らせ、走っている間も打鍵に応じる。pattern を渡した呼び出し（AI・MCP）は値が要るので、打鍵を止めずに終わりを待って戻す（nem 固有の部分。非同期の戻りの作りが要る）。終了のメッセージは Emacs と同じ形の `grep-mode` の行。nem.mac も同じにする。
**Emacs の名前**: `grep`・`compilation-start`・`compilation-filter`・`compilation-sentinel`・`kill-compilation`。**登録簿**: `grep`・`compile`・`recompile`・`kill-compilation`・`next-error`（既にある）。
**実装での決定（nem.win 0.1.41。大原則 → 共通仕様 → Emacs で決めた）**: ⑴ 値の届け方は呼び出しの種類で分ける。外の口・`M-x ai` のツールは非同期（保留して完了で返す。大原則 2 の界面は変えず、コマンドの戻り値の型もそのまま）。JS の `nem.call`・`call-command` は戻り値が要る同期の呼び出しなので、主ループを回しながら待つ（remote-mcp §2.5 の「`sleep-for` の本体」と同じ作り）。 ⑵ 再入は独立（呼び出しごとに子・出力・時間切れ。完了順に返る）。同じ接続では応答が出るまで次の要求を読まない（応答の順序は §2.2 で `id` 対応なので許される。接続ごとに分ければ並ぶ）。 ⑶ `C-g`（`keyboard-quit` の本体の前）は待っている `pattern` つきの grep を止め、誤り「`grep: 取り消されました`」で返す。`*grep*` には出ていた行と `Grep interrupted`。Emacs は `C-g` で待っている処理を quit にし、`nem.generate` の取り消しも同じ向きなので、それに揃えた（仕様は沈黙だった）。 ⑷ 時間切れ・失敗・文言は 0.1.39 までと同じ（features §3）。⑸ 取り込みは子の行を 20 ミリ秒ごとのタイマーで読む（compile の `poll` と同じ作り）。**Mac も同じにする**（nem.mac の仕様は同じ commit で features §3・remote-mcp §2.5 に足した。Swift は未着手。nem.mac の issue #2 にも追記）。

#### S-33
**Emacs の動き**: [lisp/mouse.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/mouse.el) の `mouse-drag-region` は、`mouse-drag-and-drop-region` が非 nil で、押した所が選択範囲（顔 `region`）の上なら**範囲を Emacs の中で引きずり**（`mouse-drag-and-drop-region`）、そうでなければ範囲を選び直す（`mouse-drag-track`）。`mouse-drag-and-drop-region` の既定は `nil`（`:version "26.1"`）。**別のプログラムへ文字を引き出す**のは別の項目 `mouse-drag-and-drop-region-cross-program`（既定 `nil`・`:version "29.1"`）で、`mouse-drag-and-drop-region` が非 nil のときだけ意味を持つ。
**決定**: 既定は選び直し（nem.mac と同じ・Emacs と同じ）。設定項目 `mouse-drag-and-drop-region`（既定 `nil`。Emacs と同名）が真のときだけ範囲を引きずる。nem.win の今の「範囲の中から引くと文字が外へ出る」は、**別のプログラムへ出す動きなので `mouse-drag-and-drop-region-cross-program`（既定 `nil`）に当たる**と書き分け、この項目が真のときの動きにする。nem.mac にも 2 つの設定項目を足す。
**AD-1 との対応（#64）**: マウスはキー事象にして、キーマップからコマンドを呼ぶ（S-84）。選び直し＝`mouse-set-region` に当たる動き、引きずり＝`mouse-drag-and-drop-region` に当たる動き、として実装する（「操作は表示側」ではない）。実装は S-84（AD-1 の是正の段 5）。
**Emacs の名前**: `mouse-drag-region`・`mouse-drag-and-drop-region`・`mouse-drag-and-drop-region-cross-program`。**登録簿**: S-84 のマウスのコマンドが載る。設定項目 2 つは `generated/registry.json` の options に足す。

#### S-36
**Emacs の動き**: 該当なし（確かめの道具の問い）。
**決定**: 道具の直し（nem.mac）。`external/nem.mac/scripts/spec-diff.py` の `main` は、引数の数の検査（`len(args) != 2`）を、`--allow` の値の取り除きより**先**にしている。`--allow allow.json` を付けると引数が 3 つになり、使い方を出して終了コード 2 で落ちる（コードを読んで確かめた。実行はしていない）。取り除いてから数えるように直す。nem.win は直るまで回り道（`scripts/spec-allow-win.json`）を使う。
**登録簿**: 関係なし。

#### S-37
**Emacs の動き**: (1) 保存: [lisp/files.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/files.el) の `basic-save-buffer` は、`verify-visited-file-modtime` が偽（開いた・保存した後でファイルが外で変わった）なら `yes-or-no-p`「`%s has changed since visited or saved.  Save anyway? `」で聞き、`no` なら `user-error`「`Save not confirmed`」。(2) 編集の開始: [src/filelock.c](https://github.com/emacs-mirror/emacs/blob/master/src/filelock.c) の `lock_file` が、訪れているバッファが外で変わっていれば [lisp/userlock.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/userlock.el) の `ask-user-about-supersession-threat`（「`%s changed on disk; really edit the buffer? (y, n, r or C-h) `」。`r` は `revert-buffer`）を呼ぶ。(3) `write-file`（files.el）は、別の既存のファイルへ書くとき「`File `%s' exists; overwrite? `」を `y-or-n-p` で聞く。
**決定**: 第 1 段: `save-buffer` の前に外の書き換えを確かめ、書き換わっていれば (1) の問いと答えのとおりにする。`write-file`・「File to save in:」で既存のファイルを指したときは (3) の問いも先に出る。第 2 段（未実装）: 最初の変更の前の (2) の問い。対話でない呼び出し（JS・外の口）は、問えないので誤り「`<名前> has changed since visited or saved; save not confirmed`」にする。nem.mac も同じにする。
**AD-1 との対応（#64。決定）**: 問いの入力は**キーマップを持つ読み取りの状態**として実装する（キーの直接処理にしない）。`y-or-n-p`（1 字の問い）は S-82 の `y-or-n-p-insert-y`・`-n`・`-other`、`yes-or-no-p`（`yes`／`no` を打つ問い）も同じく名前付きコマンドを持つ「キーマップを持つ一時の状態」にする（S-82・S-81 の統一の方針）。`verify-visited-file-modtime` は読み取りの値で、コマンドにはしない（保存のコマンドの中の検査）。実装は S-82。
**Emacs の名前**: `basic-save-buffer`・`verify-visited-file-modtime`・`ask-user-about-supersession-threat`・`write-file`・`yes-or-no-p`・`y-or-n-p`。**登録簿**: `save-buffer`・`write-file`・`revert-buffer`（既にある）。問いの状態のコマンドは S-82 で足す。
**実装での決定（nem.win 0.1.29）**: ⑴ 外で書き換わったかは、開いた・保存したときの最終更新時刻（`FileState.lastWrite`）とディスクの時刻が違うかで見る（ファイルが無くなっていれば確かめない）。別のファイルへ結び付けた（`write-file`・保存先の問い）ときは時刻を 0 にして確かめない（Emacs の `set-visited-file-name` と同じ）。⑵ 問いの文の中のファイル名は、yes/no は `file-name-nondirectory`（Emacs の `basic-save-buffer`）、y/n の上書きの確認は絶対パス。⑶ 上書きの確認は**対話の呼び出しだけ**（Emacs の `write-file` の `confirm` は対話で真）。⑷ 非対話の `save-buffer` の誤りは `<ファイル名> has changed since visited or saved; save not confirmed`。⑸ 第 2 段（0.1.41 で実装。files-state §3.3）: 確かめは書き換えるコマンド（`modifying`）の共通の入口 `CommandRegistry::execute` の `hooks.supersession` に 1 か所。問う呼び出し（対話）は 1 打の問い（キー状態 `supersession-threat`: `y` 続ける・`n` 誤り `File changed on disk`・`r` 読み直して `File reverted`・`?`/`C-h` 説明・`C-g` やめる）を出し、`y` で同じコマンドを走り直す。中身がバッファと同じなら問わず時刻だけ覚え直す（`userlock--check-content-unchanged`）。対話でない呼び出し（JS・外の口・台本の `call`・マクロの再生）は誤り `<名前> changed on disk; edit not confirmed`。`y` の後の Emacs の「File on disk now will become a backup file…」は出さない（バックアップを作らないため）。`modifying` でない編集の道も、0.1.47 で **バッファの変更の入口**（`Buffer::insert`・`insertAtPoint`・`erase`・`replace`・`setTextKeepingUndo` の前の `prepareToModify`。Emacs の `prepare_to_modify_buffer` と同じ位置）で確かめる: `query-replace` の置換・JS の `nem.setBufferText`・`replace-text`・`apply-patch`・`create-file`・マウスの範囲の移動。この入口は問えない経路なので、確認が要るときは誤り `<名前> changed on disk; edit not confirmed` で何も変えない（問える経路〔キーの打鍵・M-x〕はコマンドの入口〔⑸の 1 段目〕が先に問う）。`y` と答えた外の書き換えは、そのときのディスクの更新時刻を覚えて再び問わない（`query-replace` の置換の続きなど。ファイルがまた書き換わって時刻が変われば、また問う）。ファイルを訪れていないバッファ（端末・`*Messages*` など）と変更の印が立ったバッファは対象外。

#### S-39
**Emacs の動き**: [src/coding.c](https://github.com/emacs-mirror/emacs/blob/master/src/coding.c) の `detect_eol` は、**最初の 3 つの改行**（`MAX_EOL_CHECK_COUNT` = 3）を見る。最初の型と違う型が来ると、CR と CR LF の取り合わせ（`^M` の混ざった CR LF のファイル）は CR LF、それ以外の混在は **LF**（`eol_seen = EOL_SEEN_LF`）とする。LF に決まったファイルでは CR は文字のまま残るので、**そのまま保存して元に戻る**。3 つとも同じ型ならその型（CR LF なら保存で全行 CR LF）。`inhibit-eol-conversion` を真にすると改行を変換しない。
**決定**: nem の `lf`・`crlf` の判定を Emacs と同じにする（nem は単独の CR を改行にしない）: 最初の 3 つの改行（CR LF か LF）がそろって CR LF なら `crlf`、そろって LF なら `lf`、混ざっていれば `lf`（CR は文字のまま）。したがって [files-state §3.2][f32] の「CR LF が 1 つでもあれば `crlf`・混在は正規化される（Emacs と同じ）」は Emacs の動きと違うので直す（3 つ目までが CR LF で後ろに LF が混ざるファイルは、Emacs でも保存で CR LF にそろう）。CP932 の「直していない行を元のバイトで保存する」（S-12）は変えない。nem.mac の `FileCoding.decode` を直す。
**Emacs の名前**: `detect_eol`（coding.c）・`set-buffer-file-coding-system`・`revert-buffer-with-coding-system`・`describe-coding-system`。**登録簿**: この 3 つのコマンドは既にある（動きの変更はコマンドの中の判定だけ）。

#### S-48
**Emacs の動き**: `insert`・`erase-buffer`（[src/insdel.c](https://github.com/emacs-mirror/emacs/blob/master/src/insdel.c)）は `MODIFF` を進めるので、バッファは**ファイルの有無によらず**変更あり（`buffer-modified-p` が `t`）になり、モードライン（[lisp/bindings.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/bindings.el) の `mode-line-modified`）に `*` が出る（#63）。`kill-buffer`（[src/buffer.c](https://github.com/emacs-mirror/emacs/blob/master/src/buffer.c) の `Fkill_buffer`）が確かめるのは `!NILP (BVAR (b, filename)) && BUF_MODIFF (b) > BUF_SAVE_MODIFF (b)`、つまりファイルを訪れているバッファだけ（`kill-buffer--possibly-save`）。
**決定**: `nem.setBufferText`（呼び先は S-85 のコマンド `set-buffer-text`）は、ファイルを訪れているバッファでは本文を書き換えた後を**変更あり**にする（`insert` と同じ）。ファイルの無い特殊なバッファ（`*Hanoi*`・`*Tick*` など。描画に使う）は今までどおり「変更なし」。**これは Emacs と見た目が違う**（Emacs は特殊なバッファもモードラインに `*` が出る）。ファイルの無い特殊なバッファを「変更なし」のままにするのは、共通仕様 js-api §3.1 の定め（描画用の書き換え）で、nem.mac の built-in の JS は 1 バイトも変えられないので、仕様のとおり（Emacs のモードラインの `*` とは違うが、仕様が決めている）。`set-buffer-modified-p` は S-85（`set-buffer-text`）と合わせて登録簿に足す（決定）。取り消しに残す扱い（W-20）は変えない。nem.mac も同じにする。
**Emacs の名前**: `insert`・`erase-buffer`・`set-buffer-modified-p`・`kill-buffer`。**登録簿**: `insert`・`erase-buffer`・`kill-buffer`（既にある）。`set-buffer-text`（S-85 で足す）。`set-buffer-modified-p`（足す）。

#### S-54
**Emacs の動き**: 該当なし（nem の仕様の文の問い）。**決定**: 共通仕様の options-modes §3.5 が既に「見た目が同じ顔は名前の順で最初の名前になる」と定めている（architecture-win.md の表・[#63](https://github.com/ShinichiOkas/nem.win/issues/63)）。js-api §3.4 の `nem.highlight` の例の顔の名前が、この規則とコード（`Highlight.swift` の `highlightHTML`。`f-builtin` になりうる。K-SPEC-4）に合っていないので、**例を §3.5 に合わせて直す**。「コードの動きを文にする」ことはしない（大原則の適合の判定: 色付けの処理本体はコア・顔は宣言で、AD-5 界面 3・9 に反しない）。nem.win は同じ作り。**登録簿**: 関係なし（JS の API の文）。

#### S-55
**Emacs の動き**: [lisp/isearch.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/isearch.el) の `isearch-repeat`（`isearch-repeat-forward`・`isearch-repeat-backward` が呼ぶ。`C-s`・`C-r`）: 検索語が空なら `search-ring`（正規表現は `regexp-search-ring`）の最後を使う。同じ向きの繰り返しで直前の検索が失敗していて `isearch-wrap-pause` が非 nil（既定 `t`）なら、`isearch-wrapped` を立てて先頭（後ろ向きなら末尾）へ飛んでから探し直す（回り込み）。一致が空のときは 1 つ進める。
**決定**: [features §9][fe9] の文（検索語が空なら前回の検索語・失敗した後にもう一度押すと回り込む）が Emacs と同じで、大原則にも反しないので、**文が正しく、nem.mac のコードを直す**（コードを読んだだけで動かして確かめていない。nem.win は文のとおりに作ってある）。正規表現の後ろ向きの連打が同じ一致に当たらないことも、`isearch-repeat` のとおり。
**AD-1 との対応（#64。決定）**: 繰り返しは S-81 の段 1 の `isearch-repeat-forward`・`isearch-repeat-backward`（名前付きコマンド。検索中のキーマップ `isearch` が `C-s`・`C-r` を割り当てる）として実装する。「候補」ではなく決定。`C-s C-w` の実装（S-80）は別件。
**Emacs の名前**: `isearch-repeat`・`isearch-repeat-forward`・`isearch-repeat-backward`・`isearch-wrap-pause`。**登録簿**: `isearch-forward`・`isearch-backward`・`isearch-forward-regexp`・`isearch-backward-regexp`（既にある）。`isearch-repeat-*` は S-81 で足す。

#### S-56
**Emacs の動き**: コマンドは Lisp の関数で、値を返せる。`call-interactively`・`funcall-interactively` は返った値をそのまま呼び出し元へ返し、コマンドループは捨てる。「戻り値の型」の宣言は Emacs には無い（`interactive` の仕様だけ）。
**決定**: nem の `returnType`（[commands §11.0][cm110]）は nem 固有の宣言。JS の `defineCommand` で定義したコマンドは宣言の既定を `null` でなく **`any`** にする（Lisp と同じく何を返してもよい）。作者は `returnType` を書いて絞れる。値を返さないと分かっているコマンド（登録簿の既存の `null`）は変えない。nem.mac の `defineCommand` を直す。
**Emacs の名前**: `call-interactively`・`funcall-interactively`・`commandp`。**登録簿**: コマンドの追加は無い（`defineCommand` の引数 `returnType` の既定）。
**実装での決定（nem.win 0.1.29）**: `defineCommand(name, fn, doc, {returnType})` の第 4 引数。書かないときは、登録簿（共通仕様の registry.json）に同じ名前があればその型のまま（同梱の JS の既存の `null` を `any` に変えない。変えると registry との突き合わせが全部食い違う）、無ければ `any`。型でない文字列は例外。

#### S-57
**Emacs の動き**（#63 で読み直した）: `define-minor-mode`（[lisp/emacs-lisp/easy-mmode.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/emacs-lisp/easy-mmode.el)）が作る関数は、変数を設定してから本体を走らせ、本体が誤りを出しても変数を戻さない（`unwind-protect`・`condition-case` が無い）。**nem.mac の options-modes §2.7（必須）は Emacs と違い**、入り切りを戻して誤りにする。
**決定**: 決めた根拠は、nem.mac のコードの動きではなく、**共通仕様の options-modes §2.7 という必須の文**（優先順位②）。js-api §2.2 の表（「誤りはエコーに出し、入り切りは済んでいる」）が §2.7 と食い違っているので、表の方を §2.7 に合わせて直す。Emacs との違いは、`toggled` が JS の関数で誤りを出しうることを、コアが受けて状態を保つ界面（AD-5 界面 2・6）の帰結（[deviations.md](deviations.md) の D-22）。nem.win は同じ。**登録簿**: 関係なし（文の直し）。

#### S-58
**決定（2026-12-03。大原則 3 で決める）**: `preview` の誤りは、js-api §2.2 の表のとおり**呼んだコマンドの誤りとして呼び手へ返す**（コマンドの失敗は誤りとして返る。AD-1）。nem.mac の表示側（`Preview.swift render`）が誤りをプレビューの頁の `<pre>` に出してコマンドを成功にしているのは、仕様の表と違う実装で、nem.mac を直す。nem.win も同じ作りなので直す（未実装）。頁にも誤りを出してよい（コマンドの誤りに加える表示）。**登録簿**: `markdown-mode` などのプレビューのコマンド（既にある）。

#### S-60
**決定（2026-12-03。共通仕様も Emacs も沈黙。大原則 2 の AD-4「xterm 互換の端末エミュレータ」〔bracketed paste を含む〕に従う）**: 端末への貼り付け（DECSET 2004 が on のとき）で、本文の中の `ESC [ 201 ~` を（取り除いた後にまた現れても残らないよう、残らなくなるまで）取り除いてから `ESC [ 200 ~`…`ESC [ 201 ~` で囲む。nem.mac の [terminal §7.5][t75] の手順 3 の前に足す（Mac も同じにする）。2004 が off のときは変えない。
**根拠**: 共通仕様 §7.5 は囲む手順を定めるだけで、本文に終わりの列が含まれる場合に沈黙している。Emacs 本体の `term` は bracketed paste を受ける側（`xterm--pasted-text`・`xterm-paste-ending-sequence`。[lisp/term/xterm.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/term/xterm.el)）で、送る側の規則を持たない。そこで AD-4 の xterm 互換に従い、xterm の動きに合わせる: xterm は貼る本文の制御文字（既定で `ESC`・`BS`・`DEL` など）を空白に置き換える（[xterm のマニュアル](https://invisible-island.net/xterm/manpage/xterm.html)の `disallowedPasteControls`）。nem は全部の `ESC` を空白にはせず、`201~` だけを取り除く（端末アプリへ貼る字の `ESC` を保つ）。
**Emacs の名前**: なし（Emacs は送る側の規則を持たない）。**登録簿**: `terminal-paste`（動きの変更だけ）。

#### S-62
**Emacs の動き**: `y-or-n-p`（[lisp/subr.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/subr.el)）は既定（`y-or-n-p-use-read-key` が `nil`）で `read-char-from-minibuffer` → `read-from-minibuffer`（`inherit-input-method` を渡さない = `nil`）。`yes-or-no-p`（[src/fns.c](https://github.com/emacs-mirror/emacs/blob/master/src/fns.c) の `Fyes_or_no_p`）も `Fread_from_minibuffer (prompt, Qnil, Qnil, Qnil, Qyes_or_no_p_history, Qnil, Qnil)` で `inherit-input-method` が `nil`。[src/minibuf.c](https://github.com/emacs-mirror/emacs/blob/master/src/minibuf.c): 「`INHERIT-INPUT-METHOD`, if non-nil, means the minibuffer inherits the current input method」。`read-char`・`read-event` も同じ。つまり**答えの入力には Emacs の入力メソッドが使われない**。
**確かめた範囲と根拠の種類（#63）**: これは Emacs 自身の入力メソッド（quail）の話で、nem が閉じるのは OS の日本語入力（TSF・入力ソース）なので、**類推**（Emacs の動きの対応づけ）。直接の根拠ではない。決定の実際の根拠は、共通仕様 keys §7.2（②。「英字だけを打つ入力の間は入力ソースを英字にする」）が、補完の表が英字だけのミニバッファに既にこの動きを定めていること、y/n の答えが英字だけの入力であること。
**決定**: y/n・yes/no の問い（`y-or-n-p`・`yes-or-no-p`・`read-char-choice` に当たる問い）の間は、英字だけを打つ入力（[keys §7.2][k72] の `wantsASCIIInput`）として扱い、入力ソースを英字にする（日本語入力を閉じる。Windows は IME を閉じる）。nem.mac も同じにする（`asciiOnly` の補完表の 2 種類に、この問いを足す）。
**AD-1 との対応**: 問いは S-82 の読み取りの状態（`y-or-n-p-insert-y`・`-n`・`-other`）で、入力ソースを英字にするのはその状態に入るときの動き。
**Emacs の名前**: `y-or-n-p`・`yes-or-no-p`・`read-char-choice`・`read-from-minibuffer`。**登録簿**: S-82 で足すコマンド。

#### S-63
**決定（2026-12-03。Emacs の一次資料を読んで決めた。#63）**: 画面の章（[display][d]）の、書いていない・読みが分かれる 4 点。共通仕様は沈黙で、大原則（描画・マウスはコア）には反しない。決め方で決める（③は共通仕様・W-32 と両版のコード、①②④は Emacs の慣習）。Emacs のソースは `master` を 2026-12-03 に読んだ。コードを読んだだけで、Emacs を動かして確かめてはいない。
1. **右の `$` の条件**: 行の右端が `H + C − 1` を超えるときだけ（最後の字の右端が `H + C − 1` を超える。ちょうど `C` 桁の行にも出る）。**Emacs の動き**: [src/xdisp.c](https://github.com/emacs-mirror/emacs/blob/master/src/xdisp.c) の `init_iterator` は、窓に右フリンジが無いとき `last_visible_x` から切り詰めグリフ 1 桁分を引き（コメント `leave room for the truncation glyph(s) at the right margin`）、`display_line` は `it->current_x > it->last_visible_x` で `produce_special_glyphs (it, IT_TRUNCATION, …)` を呼ぶ。`IT_TRUNCATION` のグリフは `'$'`（`produce_special_glyphs`）で、最後の桁を覆い、掛かる字は描かない。nem の桁の格子はフリンジの無い表示と同じ。nem.mac のコード（`FrameView.swift`）・nem.win は既にこのとおり。display §3 に条件を書く（直すコードは無い）。
2. **本文の最後の行より下を押した扱い**: **末尾（`point-max`）へ**。**Emacs の動き**: `mouse-set-point`（[lisp/mouse.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/mouse.el)）は `posn-set-point`（[lisp/subr.el](https://github.com/emacs-mirror/emacs/blob/master/lisp/subr.el)）で `posn-point` へ `goto-char` する。その位置は `buffer_posn_from_coords`（[src/dispnew.c](https://github.com/emacs-mirror/emacs/blob/master/src/dispnew.c)）が `move_it_to`（xdisp.c）でその行まで進めて得る。最後の行より下では、反復子が文書の終わりで止まる（`MOVE_POS_MATCH_OR_ZV`）ので、桁によらず `ZV` になる。display §8 に書く。nem.mac の `FrameView.swift` の `hit`（最後の表示行のその桁）と nem.win は違うので、両方を直す。
3. **桁の幅より広い字形**: 縮めず**桁の頭から**描き、右へはみ出して隣の桁に重なってよい。根拠は共通仕様 display §1（「字は自分の桁の位置に置く。字の素の送り幅は位置の計算に使わない」）と、利用者の決定「見た目も含めて Mac と完全に同じ」（W-32 ①）。nem.mac の `drawGrid`（`FrameView.swift`）も nem.win（`src/shell/ShellText.cpp`）も既にこのとおりで、直すコードは無い。display §1 に「桁の幅より狭い字は桁の中央、広い字は桁の頭から縮めずに描く」と書き足す。
4. **台本 22 の横のずれ**: 窓の横のずれを読む口を足す。**Emacs の動き**: `window-hscroll`（[src/window.c](https://github.com/emacs-mirror/emacs/blob/master/src/window.c)）が窓の横のずれ（桁数）を返す。nem は状態を読む操作もコマンドにする（commands §1 の必須）ので、`window-list` の各窓に `hscroll` を足し、台本 22 で `scroll-left` の結果と §3 の自動の寄せを比べる。nem.mac も同じにする。
**Emacs の名前**: `window-hscroll`・`mouse-set-point`・`posn-set-point`。**登録簿**: `window-list` の戻り値に `hscroll` を足す（4 のみ。ほかは文の追記と描画の直し）。

### Windows 固有

#### S-03
git の管理下では未追跡のファイルも探す。nem.mac の仕様も「道具と読み方の既定は OS ごとでよい」（mac [083963f][m-083963f]）。git が無い場合は日本語を見つけられない（[#16][i16]）。

#### S-04
提供元の既定は仕様のまま `apple` なので、選ぶ前の `M-x ai` は「未実装」になる。Windows の既定を何にするかは未決（[#9][i9]）。

#### S-05
Ctrl+V は `C-v` として端末へ送る。Ctrl+Shift+文字は `C-文字` として扱う（端末の char モードだけ `C-S-…` を残す）。

#### S-08
AF_UNIX の `%USERPROFILE%\.nem\nem.sock` が既定で、名前付きパイプは代わり。`NEM_HOME` で置き場を分けた起動は、起動の口も分ける。`nemac:` の名前は両版で同じ。Windows 版は `nemac:` のリンクからのネットワーク上の場所（`\\` で始まるパス）を開かず、理由をエコーに出す（[#6][i6]。2026-12-02）。

#### S-35
nem.mac のメニューの項目は「nem を隠す」を除いてそろえ、「nem について」「設定…」「終了」はヘルプとファイルに置く。

#### S-49
縦は 1 目盛り 3 表示行、横のホイールと Shift+ホイールは 4 桁（nem.mac の仕様には量の定めが無い）。

#### S-68
nem.win だけの built-in の置き場は根の `resources/scripts/`（nem.mac の submodule の分とは別。`scripts/copy-builtin-scripts.ps1` が両方を `nem-resources\scripts` へ写し、名前が衝突したら失敗にする）。使っているのは共通仕様の `nem.*` の API だけ。顔は `M-x tetris` の時に定義する。

#### S-70
`resources/scripts/doctor.js` 1 本だけ（コアは変えていない）。使っているのは共通仕様の `nem.*` だけ（`defineCommand`・`defineMajorMode`・`defineOption`・`setBufferText`・`setTimeout`・`getOption` ほか）と、決定済みの `nem.generate`・`nem.cancelGenerate`（S-69。nem.mac は未実装）。`nem.generate` が無い版では、送ろうとしたときに画面へ「この nem には nem.generate がありません」と出し、落ちない。コマンドは `doctor`・`doctor-new`・`doctor-send`・`doctor-newline`・`doctor-cancel`・`doctor-clear`・`doctor-quit` とモード `doctor-mode`、設定項目 `doctor-system`・`doctor-max-history`。`M-x doctor` は前置引数（C-u）を JS へ渡さない仕様（js-api §3.2）なので、新しい会話は `doctor-new` か `C-c C-k`。

## 版番号の記録（commit の題と `version.txt` の食い違い）

履歴は書き換えない。2026-12-03 の並行作業で、commit の題の版と、その commit の `version.txt` の値がずれた物がある。**正しい版は、その commit の `version.txt` の値**（`git show <commit>:version.txt`）。`version.txt` の値は 0.1.31 から 0.1.45 まで 1 つずつ増えていて、重複はない。

| commit | 題の版 | `version.txt` の値（正） | 備考 |
|---|---|---|---|
| `401f21f` | 0.1.33 | 0.1.33 | AD-1 段 8b。一致 |
| `c3cc47a` | 0.1.34 | 0.1.34 | AD-1 段 4 のレビューの直し。一致 |
| `9fb0202`・`bfcf00b` | 0.1.35 | 0.1.35 | 字の桁数の表を 1 か所に。**同じ題・同じ時刻・同じ内容の 2 つ**（並行の枝で同じ作業を 2 度 commit した複製。`HEAD` の履歴にあるのは `9fb0202`。0.1.35 を名乗る版は 1 つ） |
| `12c25e6`（複製 `12d1c06`） | 0.1.33（誤り） | 0.1.36 | AD-1 段 7。題は 0.1.33 だが実際は **0.1.36**（段 7 は 0.1.35〜0.1.36 の仕事。上の N3 で直した記録の版）。`12d1c06` は同じ題・同じ内容の複製 |
| `a0d9f9b` | 0.1.36（誤り） | 0.1.37 | 外部コマンド・端末の決定済み項目。題は 0.1.36 だが実際は **0.1.37** |
| `841c58a` | 0.1.38 | 0.1.38 | 一致 |
| `06ff39e` | 0.1.37（誤り） | 0.1.39 | AD-1 段 2 の独立レビューの直し。題は 0.1.37 だが実際は **0.1.39** |
| `424ccc7`・`50b8393`・`4e626ae`・`e8ae60e`・`bb11e48`・`8941f6d` | 0.1.40〜0.1.45 | 0.1.40〜0.1.45 | 順に一致 |
| `613eb2e`（入力の確かめの仕組み） | 0.1.47（誤り） | 0.1.50 | 題は 0.1.47 だが、並行の版の上げ（0.1.46・0.1.48・0.1.49）と重なって取り込む前に **0.1.50** へ上げ直した（題は書き換えない） |

題の版を読むときは、この表の `version.txt` の値を正とする。以後は、版を上げる commit の題と `version.txt` を同じ値にする（上げ直したときは題も直す）。
## 追記の仕方

**いつ書くか。** 外から見える面の仕様を足す・変える・違える commit と同じときに、行を足すか直す。nem.mac の版（submodule）を進めるときは、進める前に nem.mac の[変更の記録][readme-log]の新しい行を、この表に 1 件ずつ足す。相手側に反映されたら、状態を書き換えて行を「反映が済んでいるもの」へ移す。冒頭の基準の版と件数も直す。

**誰が書くか。** その変更をした人（やエージェント）。nem.mac の更新は、nem.win の側で見つけた人が書く。

**仕様の版の列。** [版の表記](spec/features.md)の仕様の版。`0.1` は両版が合わせ終えた物、`0.2 候補` は次の版に入れる候補（中身は未確定）、`未定` は、仕様の版に入れる項目をまだ決めていない物（決定済みの行も含む。未決の行も含む）、`対象外` は OS に固有の物。

**何を書くか。**

- 番号は通し番号で、**一度付けたら変えない・使い回さない**。行を別の表へ移しても番号は同じ。次の新しい番号は S-103。
- 日付は、変更・決定した日（未決は記録した日）。2026 年は月日だけを書く。
- 「側」は **Win**（nem.win で変えた・気づいて違えた）、**Mac**（nem.mac で変えた）、**両方（決定）**（両版に効く決定。どちらもまだ変えていない物を含む）、**両方（未決）**（どちらもまだ変えていない。利用者が決めていない）。根拠（commit か文書）が無ければ「不明」と書き、推測で埋めない。
- 仕様書があれば、節までのリンクを付ける。nem.mac の文書は commit を固定した URL、nem.win の文書は相対リンク。無ければ「仕様書なし」。
- 決まっていないことを、決まったように書かない。**決まったことを「提案」「提案中」と書かない**（2026-12-03 利用者「spec-sync.mdに書いてあることは提案ではないよ、提案を書いてくれといった覚えは無い。winで実装を決定したことはmacでも決定でなくてはならない。誤解のある書き方はしないで」）。決まったことは「決定」、決め方（大原則 → 共通仕様 → Emacs の慣習）で決まらない物だけ「未決」。W-* の「仮」（実装・測定して確定する）は別の語で、決定の一種。

**状態の語。**

| 列 | 語 | 意味 |
|---|---|---|
| nem.win | 起動版 | 起動版に入っている。括弧の中は、確かめていない範囲や「仮」 |
| nem.win | 一部 | 仕様の一部だけ入っている |
| nem.win | 未反映・未実装 | まだ入っていない |
| nem.win | 未確認 | 入っているかを動かして確かめていない |
| nem.win | 作業中 | いま作っている |
| nem.win | 今の仕様のまま・今の動きのまま | 未決の物。決まるまで変えない |
| nem.win | 未実装（決定済み） | 決定したが、nem.win にもまだ入っていない |
| nem.win | 台本 | 検査・試験・文書だけの変更で、製品（起動版）の動作は変えない |
| nem.mac | 反映済み | nem.mac の `main` に入っている |
| nem.mac | 未反映（決定済み。Mac も同じにする） | 利用者が決めた、または nem.win に実装した・決定（W-*。仮を含む）がある物。nem.mac も同じにする。欄に「提案」「提案中」は使わない |
| nem.mac | 未決 | `CLAUDE.md` の大原則で決まらない物。決まるまで両版とも今のまま（表 3） |
| nem.mac | 対象外 | Windows 固有で、nem.mac は変えない |

[readme-log]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/README.md#変更の記録
[d]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md
[d0]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#0-範囲--必須
[d1]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#1-桁マス目-必須
[d2]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#2-表示行と折り返し--必須
[d3]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#3-横スクロール--必須
[d4]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#4-上下の移動とスクロール--必須
[d5]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#5-行番号--必須
[d6]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#6-表の桁揃え--必須
[d8]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#8-マウス--必須
[d10]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#10-windows-で気を付けること固有
[d11]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/display.md#11-罫線u2500257f-必須形推奨太さ間隔
[t39]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/terminal.md#39-大きさを変えたときエミュレータ
[t72]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/terminal.md#72-表--必須
[t75]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/terminal.md#75-貼り付けと-bracketed-paste--必須
[t12]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/terminal.md#12-windowsnemwinでの対応案
[c25]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/concepts.md#25-バッファを閉じる
[c28]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/concepts.md#28-カレントディレクトリdefault-directory
[f14]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md#14-customjson必須
[f32]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md#32-読むときの判定の順必須
[f33]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md#33-保存必須
[f42]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md#42-コマンド-nem起動用のコマンド
[fe3]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/features.md#3-m-x-grep
[fe9]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/features.md
[fe17]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/features.md#17-customize
[fe18]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/features.md#18-markdown-モードのプレビュー
[om16]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#16-customjsonnemcustomjson-必須
[om27]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#27-マイナーモード--必須
[om29]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#29-字下げ--必須
[om31]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#31-文法の宣言の形--必須
[om36]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#36-顔と色--必須名前と表し方固有実際の色
[om38]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#38-例-同梱のモードの規則
[om41]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#41-nemdefinemajormodespec--必須
[om42]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#42-例-c-系resourcesmodesc-familyjs
[om7]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md#7-コアの宣言と同梱の-js-の宣言の振り分け--必須
[j22]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md#22-nem-から-js-を呼んだ結果の誤り
[j31]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md#31-バッファとポイント
[j32]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md#32-コマンド
[j34]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md#34-モードad-5-界面-23
[j36]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md#36-見た目ad-5-界面-9
[j7]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md#7-同梱の-js-ファイル
[a12]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md#12-単発の問い合わせm-x-llm-が使うの要求本体
[a14]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md#14-appleapple-intelligencem-x-siri-が渡す先
[a24]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md#24-秘密の扱い必須
[a41]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md#41-m-x-llmm-x-siri--領域を応答で置き換える
[cm10]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/commands.md#10-名前の付け方の約束
[cm101]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/commands.md#101-gnu-emacs-の名前とまだ違うもの
[cm110]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/commands.md#110-戻り値の型returntype-必須
[k72]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/keys.md#72-英字だけを打つ入力の間は入力ソースを英字にする--必須いつ固有どう
[k9]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/keys.md#9-windows-での対応の要約固有
[r6]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/remote-mcp.md#6-windowsnemwinでの対応案固有
[p1]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/platform.md#1-部品の対応
[p2]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/platform.md#2-パスの書き方
[p4]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/platform.md#4-未決の判断師匠に聞く
[conf1]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/conformance.md#1-登録簿の突き合わせ
[conf23]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/conformance/23-indent.json
[genmodes]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/generated/modes.md
[macos-os]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/os-integration.md
[wdec]: decisions.md
[c22]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/concepts.md
[os]: os-integration.md
[surv]: survival-todo.md
[au-dir]: spec-audit
[au-feat]: spec-audit/features.md
[spec-ext]: spec/external-tools.md
[spec-conf]: spec/conformance-js-engine.md
[spec-table]: spec/display.md
[spec-wrap]: spec/display.md
[spec-gen]: spec/generate.md
[spec-pkg]: spec/packages.md
[i52]: https://github.com/ShinichiOkas/nem.win/issues/52
[i1]: https://github.com/ShinichiOkas/nem.win/issues/1
[i2]: https://github.com/ShinichiOkas/nem.win/issues/2
[i3]: https://github.com/ShinichiOkas/nem.win/issues/3
[i5]: https://github.com/ShinichiOkas/nem.win/issues/5
[i6]: https://github.com/ShinichiOkas/nem.win/issues/6
[i7]: https://github.com/ShinichiOkas/nem.win/issues/7
[i8]: https://github.com/ShinichiOkas/nem.win/issues/8
[i9]: https://github.com/ShinichiOkas/nem.win/issues/9
[i10]: https://github.com/ShinichiOkas/nem.win/issues/10
[i12]: https://github.com/ShinichiOkas/nem.win/issues/12
[i13]: https://github.com/ShinichiOkas/nem.win/issues/13
[i16]: https://github.com/ShinichiOkas/nem.win/issues/16
[i17]: https://github.com/ShinichiOkas/nem.win/issues/17
[i18]: https://github.com/ShinichiOkas/nem.win/issues/18
[i19]: https://github.com/ShinichiOkas/nem.win/issues/19
[i20]: https://github.com/ShinichiOkas/nem.win/issues/20
[i25]: https://github.com/ShinichiOkas/nem.win/issues/25
[m-89badcd]: https://github.com/ShinichiOkas/nem.mac/commit/89badcd
[m-5f9b2bb]: https://github.com/ShinichiOkas/nem.mac/commit/5f9b2bb
[m-39f1a80]: https://github.com/ShinichiOkas/nem.mac/commit/39f1a80
[m-93e8feb]: https://github.com/ShinichiOkas/nem.mac/commit/93e8feb
[m-d17dd6a]: https://github.com/ShinichiOkas/nem.mac/commit/d17dd6a
[m-083963f]: https://github.com/ShinichiOkas/nem.mac/commit/083963f
[m-61a6d6a]: https://github.com/ShinichiOkas/nem.mac/commit/61a6d6a
[m-0bd73ac]: https://github.com/ShinichiOkas/nem.mac/commit/0bd73ac
[m-068d237]: https://github.com/ShinichiOkas/nem.mac/commit/068d237
[m-cc6adb3]: https://github.com/ShinichiOkas/nem.mac/commit/cc6adb3
[m-2e5ece7]: https://github.com/ShinichiOkas/nem.mac/commit/2e5ece7
[m-1b1d69c]: https://github.com/ShinichiOkas/nem.mac/commit/1b1d69c
[m-0107dc2]: https://github.com/ShinichiOkas/nem.mac/commit/0107dc2
[m-39c27ee]: https://github.com/ShinichiOkas/nem.mac/commit/39c27ee
[m-f4b99df]: https://github.com/ShinichiOkas/nem.mac/commit/f4b99df
[m-1fdafda]: https://github.com/ShinichiOkas/nem.mac/commit/1fdafda
[w-4619520]: https://github.com/ShinichiOkas/nem.win/commit/4619520
[w-2f7ccfb]: https://github.com/ShinichiOkas/nem.win/commit/2f7ccfb
[w-dc12e8d]: https://github.com/ShinichiOkas/nem.win/commit/dc12e8d
[w-f553508]: https://github.com/ShinichiOkas/nem.win/commit/f553508
[w-34724c1]: https://github.com/ShinichiOkas/nem.win/commit/34724c1
[w-12dc4f6]: https://github.com/ShinichiOkas/nem.win/commit/12dc4f6
[w-c7132a2]: https://github.com/ShinichiOkas/nem.win/commit/c7132a2
[w-23c62b8]: https://github.com/ShinichiOkas/nem.win/commit/23c62b8
[w-f53e3de]: https://github.com/ShinichiOkas/nem.win/commit/f53e3de
[w-d5ecbfe]: https://github.com/ShinichiOkas/nem.win/commit/d5ecbfe
[w-e1ca60e]: https://github.com/ShinichiOkas/nem.win/commit/e1ca60e
[w-c571e3d]: https://github.com/ShinichiOkas/nem.win/commit/c571e3d
[w-b9e9149]: https://github.com/ShinichiOkas/nem.win/commit/b9e9149
[w-b0925d1]: https://github.com/ShinichiOkas/nem.win/commit/b0925d1
[w-e3e9d7a]: https://github.com/ShinichiOkas/nem.win/commit/e3e9d7a
[w-5abef9c]: https://github.com/ShinichiOkas/nem.win/commit/5abef9c
[w-61281e7]: https://github.com/ShinichiOkas/nem.win/commit/61281e7
[w-a392aee]: https://github.com/ShinichiOkas/nem.win/commit/a392aee
[w-715d457]: https://github.com/ShinichiOkas/nem.win/commit/715d457
[w-11c835c]: https://github.com/ShinichiOkas/nem.win/commit/11c835c
[w-a7a5a03]: https://github.com/ShinichiOkas/nem.win/commit/a7a5a03
[w-c3c577b]: https://github.com/ShinichiOkas/nem.win/commit/c3c577b
[w-5a52da5]: https://github.com/ShinichiOkas/nem.win/commit/5a52da5
[i35]: https://github.com/ShinichiOkas/nem.win/issues/35
[i36]: https://github.com/ShinichiOkas/nem.win/issues/36
[w-9e8d507]: https://github.com/ShinichiOkas/nem.win/commit/9e8d507
[i38]: https://github.com/ShinichiOkas/nem.win/issues/38
[i45]: https://github.com/ShinichiOkas/nem.win/issues/45
[w-3e4daed]: https://github.com/ShinichiOkas/nem.win/commit/3e4daed
[i47]: https://github.com/ShinichiOkas/nem.win/issues/47
[i49]: https://github.com/ShinichiOkas/nem.win/issues/49
[i51]: https://github.com/ShinichiOkas/nem.win/issues/51
[spec-feat]: https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/features.md
[i53]: https://github.com/ShinichiOkas/nem.win/issues/53
[i54]: https://github.com/ShinichiOkas/nem.win/issues/54
[i103]: https://github.com/ShinichiOkas/nem.win/issues/103
[i55]: https://github.com/ShinichiOkas/nem.win/issues/55
[i56]: https://github.com/ShinichiOkas/nem.win/issues/56
[i83]: https://github.com/ShinichiOkas/nem.win/issues/83
[i134]: https://github.com/ShinichiOkas/nem.win/issues/134
[i135]: https://github.com/ShinichiOkas/nem.win/issues/135
[i136]: https://github.com/ShinichiOkas/nem.win/issues/136
