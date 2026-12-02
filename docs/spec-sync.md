# nem.win と nem.mac の仕様の追跡表

nem.win（Windows 版）と nem.mac（macOS 版）は同じ仕様で作る。この表は、外から見える面の仕様（コマンド・キー・設定項目・JS API・`~/.nem`・外部操作の口・AI の組・画面の見せ方）を、**どちらで追加・変更したか**と、**相手側に反映されたか**を 1 件 1 行で追う。内部の作り方は載せない。

## この表の基準（2026-12-02 の時点）

| もの | 版 |
|---|---|
| nem.mac の最新（この表が調べた所まで） | `main` の [72bc637](https://github.com/ShinichiOkas/nem.mac/commit/72bc637) |
| nem.win が合わせている nem.mac の版 | [72bc637](https://github.com/ShinichiOkas/nem.mac/commit/72bc637)（`main` の submodule） |
| nem.win の起動版 | `nem 0.1.10`（`C-s C-w`（S-80）・`nem.generate`・`M-x doctor`・パッケージ（S-71〜S-76）を含む。置いた時刻と commit は docs/todo.md の起動版の行） |

範囲は nem.win の作り直し（2026-11-30 以降）を中心にし、それより前に足して今も片側だけの物も入れた。nem.mac の 2026-11-30 の最初の固定の版（abb8b0b）より前の仕様は、両版の出発点なので載せていない。仕様書の nem.mac へのリンクは、すべて 72bc637 に固定してある。

## まず見る: 相手側にまだ反映されていないもの

| 向き | 件数 | 表 |
|---|---:|---|
| **Mac → Win**（nem.mac で変えた。nem.win の反映が要る） | 0 | [1](#1-mac--win-の反映が要る) |
| **Win → Mac**（決定済み。nem.win が先に実装した・実装の決定がある。nem.mac は未反映で、Mac も同じにする） | 33 | [2](#2-win--mac-の反映が要る決定済み) |
| **未決**（利用者の判断待ち。決まるまで両版とも今のまま） | 19 | [3](#3-未決利用者の判断待ち) |
| 反映が済んでいるもの | 18 | [4](#4-反映が済んでいるもの) |
| Windows 固有（nem.mac は対象外） | 10 | [5](#5-windows-固有nemmac-は対象外) |

状態の語は [末尾](#追記の仕方)。issue は nem.win の [GitHub Issues](https://github.com/ShinichiOkas/nem.win/issues)。「mac」の付いた commit は nem.mac のもの。

## 1. Mac → Win の反映が要る

今は無い。nem.mac の[変更の記録（nem.win が追うこと）][readme-log]の 72bc637 までの行は、[4](#4-反映が済んでいるもの) に移した。

## 2. Win → Mac の反映が要る（決定済み）

**ここの行は全部、決定済み**（2026-12-03 利用者「winで実装を決定したことはmacでも決定でなくてはならない」）。利用者が決めた・nem.win に実装して起動版に入れた・[nem.win の固有の決定（W-*）][wdec]に決定（仮を含む）がある、のどれかで、nem.mac は Mac も同じにする。nem.mac の側には、どれも起票していない。nem.win の側もまだ実装していない行（S-11・S-14・S-24・S-77）は、nem.win の欄に「未実装」と書いた。決まっていない行は[表 3](#3-未決利用者の判断待ち)にある。

| 番号 | 日付 | 側 | 何を追加・変更したか | 仕様書 | nem.win | nem.mac | issue・commit | 仕様の版 |
|---|---|---|---|---|---|---|---|---|
| [S-01](#s-01) | 11-30 | Win | コマンド `global-set-key`・`local-set-key` | 仕様書なし | 起動版 | 未反映（決定済み。Mac も同じにする） | [4619520][w-4619520]・[2f7ccfb][w-2f7ccfb] | 0.2 候補 |
| [S-02](#s-02) | 11-30 | Win | LLM の設定を `~/.nem/llm.json` に置く | [W-3][wdec]・[platform §4][p4] | 起動版 | 未反映（決定済み。Mac も同じにする） | [dc12e8d][w-dc12e8d] | 0.2 候補 |
| [S-11](#s-11) | 11-30 | 両方（決定） | エラー・grep の行の正規表現を Windows のパスと MSVC の形に広げる | [platform §4 W-12][p4] | 未実装（決定済み。実装まで今の正規表現のまま） | 未反映（決定済み。Mac も同じにする） | — | 未定 |
| S-12 | 11-30 | 両方（決定） | CP932 の変換表を Windows の表にそろえる | [platform §4 W-14][p4] | Windows の表を使う（仮） | 未反映（決定済み。Mac も同じにする） | — | 未定 |
| [S-13](#s-13) | 11-30 | 両方（決定） | 「現状」の振る舞いを GNU Emacs に寄せて直す | [platform §4 W-16][p4] | nem.mac の現状に合わせている（仮。nem.mac を直すまで） | 未反映（決定済み。Mac も同じにする） | — | 未定 |
| S-14 | 11-30 | 両方（決定） | 端末内 AI の提供元の名前 `local-os` を足す | [platform §4 W-18][p4] | 未実装（決定済み） | 未反映（決定済み。Mac も同じにする） | — | 未定 |
| [S-15](#s-15) | 11-30 | Win | 外部ツールの状態の画面 `M-x customize-external-tools` | [共通仕様の文書][spec-ext]・[W-28][wdec] | 起動版 | 未反映（決定済み。Mac も同じにする） | [f553508][w-f553508]・[34724c1][w-34724c1] | 0.2 候補 |
| [S-17](#s-17) | 11-30 | Win | 閉じるボタンの終了の問いの前に、検索・置換・ミニバッファを終える | 仕様書なし | 起動版 | 未反映（決定済み。Mac も同じにする） | [12dc4f6][w-12dc4f6] | 0.2 候補 |
| [S-18](#s-18) | 11-30 | Win | 未保存があれば、OS の終了・サインアウトを止めて理由を出す | [W-29][wdec] | 起動版（実際の終了では未確認） | 未反映（決定済み。Mac も同じにする） | [c7132a2][w-c7132a2] | 0.2 候補 |
| [S-19](#s-19) | 11-30 | Win | マウス: ミニバッファを押してポイントを置く・端末のホイールは指した窓へ | [W-30][wdec]・[display §8][d8] | 起動版（実物のマウスは未確認） | 未反映（決定済み。Mac も同じにする: 端末のホイール） | [23c62b8][w-23c62b8] | 0.2 候補 |
| [S-24](#s-24) | 11-30 | 両方（決定） | 全体のキー割り当てと顔の既定を、コアから同梱の JS へ移す（時期未定） | [platform §4 の末尾の「保留」][p4] | 未実装（時期未定） | 未反映（決定済み。Mac も同じにする） | mac [5f9b2bb][m-5f9b2bb] | 未定 |
| [S-30](#s-30) | 12-01 | Win | 読めない `custom.json` は上書きせず、起動の知らせに出す | [options-modes §1.6][om16]・[files-state §1.4][f14] | 起動版 | 未反映（決定済み。Mac も同じにする） | [c571e3d][w-c571e3d]・[b9e9149][w-b9e9149] | 0.2 候補 |
| [S-31](#s-31) | 12-01 | Win | プレビューのリンクで開く種類を絞る | [features §18][fe18] | 起動版（開く所は未確認） | 未反映（決定済み。Mac も同じにする） | [b0925d1][w-b0925d1] | 0.2 候補 |
| [S-32](#s-32) | 12-01 | Win | ファイル・文字のドラッグ＆ドロップと、メニュー「選択範囲を共有…」 | [OS 連携の対応表][os] | 起動版（D&D は利用者が確認。項目ごとと共有の画面は未確認） | 未反映（決定済み。Mac も同じにする。nem.mac の表では未着手） | [e3e9d7a][w-e3e9d7a] | 0.2 候補 |
| [S-34](#s-34) | 12-01 | Win | 長い処理が終わったことの通知（タスクバーの点滅・トースト） | [OS 連携の対応表][os] | 起動版（未確認） | 未反映（決定済み。Mac も同じにする。nem.mac の表では未着手） | — | 0.2 候補 |
| S-38 | 12-01 | 両方（決定） | `kill-buffer` が未保存でも確かめない | [concepts §2.5][c25] | nem.mac の現状に合わせている（仮。nem.mac を直すまで） | 未反映（決定済み。Mac も同じにする） | [#2][i2] | 未定 |
| [S-59](#s-59) | 12-01 | Win | 端末の直し 2 件（行を減らすときに残す側・複数セルの字の後ろの桁） | [terminal §3.9][t39] | 起動版 | 未反映（決定済み。Mac も同じにする） | [5abef9c][w-5abef9c]・[61281e7][w-61281e7] | 0.2 候補 |
| [S-61](#s-61) | 12-01 | Win | JS のコマンドが保存したマクロを置き換えたら、起動の知らせに出す | [platform §4 W-21][p4] | 起動版 | 未反映（決定済み。Mac も同じにする） | [a392aee][w-a392aee] | 0.2 候補 |
| [S-66](#s-66) | 12-02 | Win | `M-x version`（今動いているバイナリが最新かを確かめる） | [W-34][wdec] | 起動版 | 未反映（決定済み。Mac も同じにする。72bc637 の登録簿に無い） | [#35][i35]・[9e8d507][w-9e8d507] | 0.2 候補 |
| [S-67](#s-67) | 12-02 | Win | 版の表記 `nem 大版.小版.修正番号 (commit, 日時)`。大版.小版が同じなら同じ共通仕様に対応 | [版の表記](spec-versioning.md) | 起動版（`nem 0.1.1` から） | 未反映（決定済み。Mac も同じにする。[内容](spec-versioning.md#nemmac-も同じにする未反映)） | [#38][i38] | 0.2 候補 |
| [S-68](#s-68) | 12-02 | Win | Win で追加: 同梱のパッケージ（built-in package）`M-x tetris`（AI が作成）。nem.mac は未反映（同じファイルを置けば動く想定。Mac での確かめは未実施） | 仕様書なし（[作った記録](ai-tetris.md)） | 起動版（実物のキーボードでは未確認） | 未反映（決定済み。Mac も同じにする） | [#45][i45]・[3e4daed][w-3e4daed] | 0.2 候補 |
| S-69 | 12-02 | Win | JS から LLM を 1 回呼ぶ `nem.generate(request)`（Promise）と `nem.cancelGenerate(tag)`。ツールは実行せず JS が往復する。設定項目 `js-generate`（既定オン・利用者の決定 J-1）を 1 つ | [共通仕様の文書][spec-gen]・[W-35][wdec] | 起動版（0.1.6。本物の確認は ollama だけ。鍵の要る提供元は偽の応答のみ） | 未反映（決定済み。Mac も同じにする。nem.mac は未実装） | [#47][i47] | 未定 |
| [S-70](#s-70) | 12-02 | Win | Win で追加: 同梱のパッケージ（built-in package）`M-x doctor`（LLM とチャットする。Claude Code が作成）。名前だけ GNU Emacs の同名コマンドから借りた（中身は LLM とのチャット）。`nem.generate`（S-69）に依存するので、nem.mac は S-69 が入るまで動かない | 仕様書なし（`resources/scripts/doctor.js`・`tests/doctor/`） | 起動版（`nem 0.1.7`。実物のキーボードでは未確認） | 未反映（決定済み。Mac も同じにする。S-69 に依存） | [#49][i49] | 未定 |
| [S-71](#s-71) | 12-02 | Win | 利用者の JS の置き場 `~/.nem/scripts/`（設定項目 `user-scripts-directory`）と、起動の順（既定値 → custom.json → built-in package → **user package** → init.js → コマンドラインのファイル）。`custom.json` にだけ効く設定項目 `package-load-list` も同じ層 | [共通仕様の文書 §3][spec-pkg] | 起動版（`nem 0.1.8`。`package-load-list` は S-75） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-72](#s-72) | 12-02 | Win | パッケージのヘッダ（先頭の `//` コメントに `Version:`・`Package-Requires:`・`Keywords:`・`URL:`・`Author:`。Emacs の規約に倣う。ヘッダ無しの JS も有効） | [共通仕様の文書 §4][spec-pkg] | 起動版（`nem 0.1.8`。ヘッダの解析は `src/core/Packages.cpp`） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-73](#s-73) | 12-02 | Win | 必要な機能と版の宣言: `nem.features()`・`nem.specVersion`・機能ごとの版（`generate 1` のように。共通仕様の一部）。満たさないパッケージは読まず理由を出す | [共通仕様の文書 §5][spec-pkg] | 起動版（`nem 0.1.8`。機能 12 個を 1.0 で出発） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-74](#s-74) | 12-02 | Win | `nem.packages()`・`M-x list-packages`・`M-x describe-package`（`C-h P`）。同梱の JS `packages.js` | [共通仕様の文書 §4.2・§7][spec-pkg] | 起動版（`nem 0.1.8`。`C-h P` は nem.win では C-h が DEL なので `<f1> P`。`nem.packages()` の各行に `notes` を足した） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-75](#s-75) | 12-02 | Win | 起動の引数 `-q`・`--no-init-file`（init.js・custom.json・user package を読まない。Emacs と同じ名前）と、一部だけ止める設定項目 `package-load-list` | [共通仕様の文書 §6][spec-pkg] | 起動版（`nem 0.1.8`） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-76](#s-76) | 12-02 | Win | **分離設計**: 実行ファイル・共通仕様・機能・built-in package・user package・設定の版と更新の方法を分ける。**JS の追加・更新だけでは実行ファイルを作り直さず、修正番号も上げない** | [共通仕様の文書 §8][spec-pkg]・[版の表記](spec-versioning.md) | 起動版（`nem 0.1.8`。`scripts\deploy.ps1 -ScriptsOnly` で JS だけを配る。0.1.8 から JS だけでは上げない） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-77](#s-77) | 12-02 | 両方（決定） | パッケージ管理（Emacs の `package-install`・`package-archives`・`package-check-signature`・`package-upgrade`）は **v1 の範囲外**。名前・置き場（`package-user-dir`）だけ将来に予約 | [共通仕様の文書 §9][spec-pkg] | 未実装（将来） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-78](#s-78) | 12-02 | 両方（決定） | **用語の統一**（Emacs 文化に揃える）: library・package・built-in package・user package・feature。「拡張」「extension」「user-mode」を使わない | [共通仕様の文書 §2][spec-pkg] | 一部（文書の用語を直した。コードでは built-in package・user package・feature の語を `list-packages` などに使った） | 未反映（決定済み。Mac も同じにする） | [#51][i51] | 未定 |
| [S-79](#s-79) | 12-03 | Win（決定） | **nem.mac の `modes` の撤廃・`scripts` への一本化**: JS のパッケージを入れる置き場の名前を `scripts` の 1 つにする。built-in は実行ファイルの隣（nem.win は `nem-resources\scripts\`、nem.mac は `nem.app/Contents/Resources/scripts/` とソースの `Resources/scripts/`）、user は `~/.nem/scripts/`。nem.win は旧 `nem-resources\modes\` を読まない | [共通仕様の文書 §2・§14 の 9][spec-pkg]・[#52][i52] | 起動版（`nem 0.1.9`。00:30 に置いた） | **未反映（決定済み。Mac も同じにする）** | [#52][i52] | 0.2 候補 |
| [S-80](#s-80) | 12-03 | Win（決定） | **isearch の `C-w`**（Emacs の `isearch-yank-word-or-char`）: ポイント（後ろへの検索ではいまの一致の末尾）の語の終わりまで（語の直後なら次の語の終わりまで）、語でなければ 1 文字を検索語に足す。足した分は `DEL` が 1 まとまりで戻す。検索語に大文字が無ければ小文字にして足し、正規表現では記号を逃がす。以前は検索を終えて `kill-region` が走り、マークから先の本文が消えた | [features §9][spec-feat]・[#53][i53] | 起動版（`nem 0.1.10`。00:58 に置いた） | **未反映（決定済み。Mac も同じにする）** | [#53][i53] | 0.2 候補 |

## 3. 未決（利用者の判断待ち）

直すなら共通仕様の変更になり、両版に効く物。**どれも利用者がまだ決めていない**（決まるまで両版とも今のまま）。S-16・S-28・S-33・S-55 は nem.win に実装があるが、どちらの側を直すかが決まっていない（S-28 は nem.win の不具合 [#17][i17] の直し方にも関わる）。S-20・S-26・S-27・S-29・S-36・S-37・S-39・S-48・S-54〜S-58・S-60・S-62・S-63 は、見つけた不具合・仕様の文の食い違いで、どう直すかを利用者が決めていない。

| 番号 | 日付 | 側 | 未決の内容 | 仕様書 | nem.win | nem.mac | issue・commit | 仕様の版 |
|---|---|---|---|---|---|---|---|---|
| [S-16](#s-16) | 11-30 | Win | 外部ツールが足りないときの `grep`・`compile` の失敗の文言 | [共通仕様の文書][spec-ext]・[監査 features §3][au-feat] | 起動版 | 未決 | [34724c1][w-34724c1] | 0.2 候補 |
| [S-20](#s-20) | 11-30 | 両方（未決） | JS エンジンに依る振る舞いを測る台本を足す | [共通仕様の文書（未決）][spec-conf] | 見立てで作った（未確認） | 未決 | [e1ca60e][w-e1ca60e] | 未定 |
| [S-26](#s-26) | 12-01 | 両方（未決） | API キーの入力欄で切り取った字が kill ring とクリップボードに入る | [ai §2.4][a24] | 今の動きのまま | 未決 | [#8][i8] | 未定 |
| [S-27](#s-27) | 12-01 | 両方（未決） | 明るいテーマの `warning`（黄）が読みにくい | [options-modes §3.6][om36] | 今の仕様のまま | 未決 | [#20][i20] | 未定 |
| [S-28](#s-28) | 12-01 | Win | JavaScript の実行に 30 秒の上限がある（nem.mac は上限なし） | 仕様書なし | 起動版（超えた後に不具合） | 未決 | [#17][i17] | 0.2 候補 |
| S-29 | 12-01 | 両方（未決） | pattern を渡した `grep` は終わるまで打鍵に応じない | [features §3][fe3] | 今の動きのまま | 未決 | [#25][i25] | 未定 |
| [S-33](#s-33) | 12-01 | Win | 選んだ範囲の中から引くと、選び直しでなく文字を外へ出す | [OS 連携の対応表][os] | 起動版（どちらにするか未決） | 未決 | [#13][i13]・[e3e9d7a][w-e3e9d7a] | 0.2 候補 |
| S-36 | 12-01 | 両方（未決） | `spec-diff.py` の `--allow` が効かない（確かめの道具の直し） | [conformance §1][conf1] | 回り道で確かめている | 未決 | [715d457][w-715d457] | 未定 |
| S-37 | 12-01 | 両方（未決） | 外で書き換わったファイルを確かめずに上書きする | [files-state §3.3][f33] | 今の動きのまま | 未決 | [#1][i1] | 未定 |
| [S-39](#s-39) | 12-01 | 両方（未決） | 改行の混ざったファイルは保存で CR LF にそろう | [files-state §3.2][f32] | 今の仕様のまま | 未決 | [#3][i3] | 未定 |
| S-48 | 12-01 | 両方（未決） | `nem.setBufferText` の後は「変更なし」になり、確かめずに終了できる | [js-api §3.1][j31] | 今の仕様のまま | 未決 | [#5][i5] | 未定 |
| S-54 | 12-01 | 両方（未決） | 仕様の文の直し: `nem.highlight` の例の顔の名前 | [js-api §3.4][j34] | nem.mac のコードと同じ作り | 未決 | [11c835c][w-11c835c] | 未定 |
| [S-55](#s-55) | 12-01 | Win | 逐次検索の連打: nem.mac のコードが仕様の文と違うと読める（nem.win は仕様の文に合わせた） | [features §9][fe9] | 起動版 | 未決 | [c3c577b][w-c3c577b] | 0.2 候補 |
| S-56 | 12-01 | 両方（未決） | JS のコマンドは宣言の戻り値の型が null なのに値を返す | [commands §11.0][cm110] | nem.mac と同じ動き | 未決 | [#18][i18] | 未定 |
| S-57 | 12-01 | 両方（未決） | 仕様の文の直し: マイナーモードの `toggled` の誤りの扱いが章で食い違う | [js-api §2.2][j22]・[options-modes §2.7][om27] | nem.mac のコードと同じ | 未決 | [a7a5a03][w-a7a5a03] | 未定 |
| S-58 | 12-01 | 両方（未決） | 仕様の文の直し: `preview` の誤りの伝わり方 | [js-api §2.2][j22] | nem.mac のコードと同じ | 未決 | [a7a5a03][w-a7a5a03] | 未定 |
| [S-60](#s-60) | 12-01 | 両方（未決） | 端末への貼り付けで、貼り付けの終わりの制御列を取り除いていない | [terminal §7.5][t75] | 今の動きのまま | 未決 | [#7][i7] | 未定 |
| S-62 | 12-01 | 両方（未決） | y/n・yes/no の問いで日本語入力を閉じない | [keys §7.2][k72] | 今の仕様のまま | 未決 | [#10][i10] | 未定 |
| [S-63](#s-63) | 12-01 | 両方（未決） | 仕様の文の直し: 画面の章で、書いていない・読みが分かれる所 | [display][d] | nem.mac のコードに合わせた | 未決 | [覚え][spec-wrap] | 未定 |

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

## 番号ごとの補足

表だけで分かる番号は省いた。

### Win で足した・違えたもの

#### S-01
nem.win の登録簿にだけあるコマンドは `customize-external-tools`（[S-15](#s-15)）・`global-set-key`・`local-set-key` の 3 つ。後の 2 つは、全体のキーマップ・いまのメジャーモードのキーマップにキーを割り当てる。nem.mac にあるのは JS の `nem.bindKey`（[js-api §3.2][j32]）で、コマンドは無い。nem.win に実装済み（起動版）なので決定の扱い。ただし決めた記録（共通仕様の文書・W-*）は見つからなかった。

#### S-02
鍵の名前は `llm.provider`・`llm.model.<提供元>`・`llm.ollama.host`（秘密は入れない）。nem.mac は UserDefaults。nem.win は `llm.json`（[W-3][wdec]・仮）。決定なので nem.mac も `llm.json` にそろえる（未反映。[platform §4 の W-3][p4] は nem.mac の側の記録）。

#### S-15
利用者の依頼で足した。状態は [W-28][wdec]（仮）。nem.mac も同じにする内容は[共通仕様の文書][spec-ext]に、画面・キー・書式・調べ方の約束まで書いてある。`*Customize*` の 3 行目から開く行も足している（[features §17][fe17] の書式への追加になる）。

#### S-16
道具が無い・失敗したときに、仕様の文言の後ろへ原因と `M-x customize-external-tools` の案内を足している。**仕様の必須の文言と違う。** W-28 を確定するときに、nem.mac の仕様を変えるか nem.win をそろえるかを決める。

#### S-17
nem.mac は isearch・query-replace の打鍵を先に扱うので、検索の最中に閉じるボタンを押すと、終了の問いへの答えが検索に入ると読める（コードを読んだだけで、nem.mac は動かしていない）。記録は [survival-todo][surv]。

#### S-18
Windows の仕組みは固有だが、「nem.mac にはログアウト・システム終了のとき未保存を確かめる所が無いと読める」（コードを読んだだけで、動かしていない。72bc637 でも `applicationShouldTerminate` は無い）。決定なので nem.mac も同じにする（未反映）。

#### S-19
違いは次のとおり。(1) 開いているミニバッファの入力を押すとポイントを置く（nem.mac は扱わない）(2) 端末のホイールは指している窓の端末へ送る（nem.mac はいまのバッファへ送ると読める。決定なので nem.mac も同じにする）(3) [W-30][wdec] には、押下で窓を替える前に isearch などを終える、とある（起動版での確かめはしていない）。W-30 の「1 目盛りの行数は Windows の設定」は前の版の記録で、作り直しの版のコードは縦 3 表示行（[S-49](#s-49)）。

#### S-28
固まって保存できなくなるのを避けるための上限。超えた後は JavaScript が全部使えなくなる不具合がある（[#17][i17]）。仕様に上限の定めは無い。

#### S-30
nem.mac は読めない `custom.json` を黙って扱い、上書きする。利用者の内容を失わないために違えてある。

#### S-31
nem.win が開くのは http・https・mailto と、実行されない種類のローカルのファイルだけ（nem.mac は何でも OS の既定で開く）。相対の参照で返すのは画像と CSS だけ。安全のための違い。

#### S-32
nem.mac の[OS 連携の表][macos-os]では、ドラッグ＆ドロップと共有は未着手。nem.win 側の確かめた範囲は[OS 連携の対応表][os]と [TODO](todo.md)。

#### S-33
nem.mac は範囲の中から引くと選び直しになる。外への文字のドラッグと、nem.mac と同じ選び直しのどちらを取るかは決まっていない。

#### S-34
compile・grep の終わりや AI の応答を、nem が前面でないときに知らせる。nem.mac に手本の無い追加（[OS 連携の表][macos-os]では通知は未着手）。

#### S-55
nem.mac の `isearchHandle` は、失敗した後にもう一度 `C-s` を押しても回り込まず、正規表現の後ろ向きの連打は同じ一致に当たりうる、と読める（コードを読んだだけ）。nem.mac で確かめてから、コードを直すか仕様を直すかを決める。

#### S-59
(1) 代替画面の間に行を減らすとき、本画面は下を残し、上の行は捨てずに履歴へ送る（nem.mac は上を捨てる）(2) 2 セル以上が 1 つの書記素になる字（国旗・絵文字の組み合わせなど）の桁は、使ったマスの数で数える（nem.mac は先頭の字の幅）。両方とも決定済み。nem.mac も同じにする。

#### S-61
知らせの文は [W-21][wdec]（仮）で決めたもの。nem.mac のコードにはまだ無い（[platform §4 の W-21][p4] は nem.mac の側の記録）。

#### S-67
利用者が 2026-12-02 に決めた。全文は[版の表記](spec-versioning.md)。仕様の版 0.2 に含める項目の確定は、これから。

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

1. `C-w`: 足す文字列の始点は、ポイント（後ろへの検索で一致があれば、いまの一致の末尾）。始点の前か後ろの文字が語の文字（文字・数字・`_`。concepts §3.4 の `forward-word` と同じ規則）なら、`forward-word` と同じに語の終わりまで（語の直後なら間の記号と空白を飛ばして次の語の終わりまで）、そうでなければ 1 文字（改行を含む）。足せない（バッファの終わり）ときは「End of buffer」と出して鳴らす。足したあとは、文字を打ったときと同じに、いまの一致の頭から探し直す。
2. 大小: 検索語にまだ大文字が無いときは、足す文字列を小文字にして足す（Emacs の `search-upper-case` = `not-yanks`。足した語の大文字が検索を大小の区別ありに変えない）。大文字があるときは見たままで足す。
3. 正規表現の検索（`C-M-s`・`C-M-r`）: 足す文字列の正規表現の記号（`\ ^ $ . | ? * + ( ) [ ] { } -`）を `\` で逃がして足す（エコーにも逃がした形が出る）。
4. `DEL`: `C-w` で足した分は 1 まとまりで戻す（Emacs と同じ単位）。それ以外は今までどおり 1 文字。戻したあとは始めた位置から探し直す（features §9 の `DEL` と同じ）。
5. 後ろへの検索で一致がまだ無いときの `C-r C-w`: 足した語はポイントの後ろにあるので、ポイントの位置にその語がちょうど当たるところまでを探す（`C-r C-w` でポイントの語が見つかり、続けて `C-r` で前の同じ語へ）。
6. エコー: 検索語の改行・タブは `^J`・`^I` で見せる（エコーは 1 行）。
7. 記録（マクロ）・終わるときのマーク・`C-g`・`RET` は変えない。

確かめ: `scripts/regress.ps1` の `isearch-cw`（語の途中・続けて・`DEL`・大小・正規表現・後ろ・日本語・改行・バッファの終わり・本文が消えないこと・先に文字を打った後）。nem.mac は `ISearch.swift` の `isearchHandle` に `C-w` を足し、features §9 の表・既知の保留・台本（`conformance/*.json` に `C-s C-w` の台本）を直す。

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
対象は、取り消しで変更の印を下ろさない・位置のレジスタがバッファを名前で覚える・`kill-buffer` が確かめない、など。一覧は [platform §4][p4]。[W-16][wdec]（仮）で「すべて Emacs に寄せて nem.mac を直す」と決めた。nem.win は直すまで nem.mac の現状を仕様とする。S-38（`kill-buffer`）も同じ決定。

#### S-20
台本 `24-js-engine`（データだけ。nem.mac のコードは変えない）を足すかは**未決**。72bc637 の台本は 23 本で、この台本は無い。

#### S-24
2026-11-30 に利用者が「後でまとめて両版で」と決めた。移す内容は決まっていて、時期が未定。

#### S-26
nem.win の [#8][i8] に書いた直す案は「伏せ字の入力で切り取った字は、kill ring にもクリップボードにも入れない」。利用者はまだ決めていない。両版で同じ作りなので、直すなら共通の変更。

#### S-27
顔の指定と色の表は両版で同じ。nem.mac の画面での見え方は確かめていない。

#### S-39
CP932 と読めるバイナリも、同じ形でバイトが変わる。S-12 に関係して、nem.win は CP932 のファイルの直していない行を元のバイトのまま保存する（[5a52da5][w-5a52da5]）。nem.mac が同じ振る舞いかは**不明**。

#### S-60
貼る内容に `ESC [201~` があると、その後ろが打鍵として扱われうる。直すなら両版で取り除く。

#### S-63
挙げた点は、(1) 横スクロールの右の `$` を出す条件の式が無い (2) 本文の最後の行より下を押した扱いが無い (3) 桁の幅より広い字形の扱いが無い (4) 台本 22 は横のずれを確かめていない。72bc637 の画面の章に足されたのは罫線の §11 で、この 4 点の追記は無い。

#### S-71
`user-scripts-directory`（既定 `~/.nem/scripts`）の直下の `*.js` を、built-in package の後・`init.js` の前に名前順で読む。下位のフォルダ・`.`/`#`/`~` で始まる名前は読まない。同名のファイルは両方読み、後が勝つ。`package-load-list`（既定 `["all"]`）はこの層にだけ効き、**どちらも `custom.json` からだけ効く**（init.js より前に要るため）。Emacs の User Lisp ディレクトリ（`user-lisp-directory`・init より前）に当たる。nem.win の実装の足がかり: `Startup.cpp` と `JsPort::loadStartup`。

#### S-72
ヘッダは JS のコメントなので、古い nem・nem.mac の古い版では無視され動作が変わらない。同梱の `doctor.js`・`tetris.js` と nem.mac 共通の built-in（nem.mac の `Resources/modes`。`scripts` に改める。S-79）は、この決定でバイトを変えない（ヘッダ無しの JS として有効）。

#### S-73
仕様の版 0.2 は中身が未確定なので、`nem.generate` を実装済みの nem.win も仕様の版は 0.1 のまま。仕様の版だけを要求の単位にすると `doctor.js` が読めなくなるので、機能ごとの版を持つ。機能は js-api §3 の節のまとまり（`buffer`・`command`・`option`・`mode`・`hook`・`face`・`project`・`timer`・`ai-preset`・`platform`・`generate`・`package`）で、出発は全部 1.0。互換を保つ追加は小版・壊す変更は大版。要求の判定は `nem`＝以上、機能＝大版が同じで小版が以上。**機能 `generate` は nem.mac が S-69 を取り込むまで nem.mac の `nem.features()` に無い。**

#### S-74
`list-packages` は読み取り専用の `*Packages*`（`package-menu-mode`）。Emacs の `i`・`d`・`x`・`U` は予約（v1 は未実装）。`M-x version` は実行ファイルの版だけ（変えない）。

#### S-75
nem には今 `-q` が無い。Emacs の `-q` は init ファイルとインストール済みパッケージの自動有効化を止める（Startup Summary の手順 7・8・14）。`-Q`・`--no-site-lisp` は nem に site-lisp も起動の画面も無いので作らない。`-q` の起動では `custom.json` へ保存しない（決定。[共通仕様の文書][spec-pkg] §14 の推奨のとおり）。

#### S-76
nem.win の決まりは [spec-versioning.md](spec-versioning.md) に書いた。0.1.5（`tetris`）・0.1.7（`doctor`）は JS だけの追加でも修正番号を上げていたが、この決まり以降は上げない。nem.mac の built-in package は署名したアプリの中なので、更新はアプリの更新（固有）。

#### S-77
Emacs の `package.el` に当たる物。ダウンロードして実行する形になるので、署名・信頼の方針が先（それまで v1 の範囲外と決めた）。名前だけ予約した置き場: 管理される物は `~/.nem/packages/<名前>-<版>/`（`package-user-dir`）、手で置く物は `scripts/`。

#### S-78
Emacs の用語との対応表は [共通仕様の文書 §2][spec-pkg]。既存の文書の直し: この追跡表の S-68・S-70、[spec-generate.md](spec-generate.md)、[spec-versioning.md](spec-versioning.md)、issue #51。built-in package の置き場の名前は `scripts` に一本化する（決定。S-79）。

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

## 追記の仕方

**いつ書くか。** 外から見える面の仕様を足す・変える・違える commit と同じときに、行を足すか直す。nem.mac の版（submodule）を進めるときは、進める前に nem.mac の[変更の記録][readme-log]の新しい行を、この表に 1 件ずつ足す。相手側に反映されたら、状態を書き換えて行を「反映が済んでいるもの」へ移す。冒頭の基準の版と件数も直す。

**誰が書くか。** その変更をした人（やエージェント）。nem.mac の更新は、nem.win の側で見つけた人が書く。

**仕様の版の列。** [版の表記](spec-versioning.md)の仕様の版。`0.1` は両版が合わせ終えた物、`0.2 候補` は次の版に入れる候補（中身は未確定）、`未定` は未決の物（決まっていない）、`対象外` は OS に固有の物。

**何を書くか。**

- 番号は通し番号で、**一度付けたら変えない・使い回さない**。行を別の表へ移しても番号は同じ。次の新しい番号は S-81。
- 日付は、変更・決定した日（未決は記録した日）。2026 年は月日だけを書く。
- 「側」は **Win**（nem.win で変えた・気づいて違えた）、**Mac**（nem.mac で変えた）、**両方（決定）**（両版に効く決定。どちらもまだ変えていない物を含む）、**両方（未決）**（どちらもまだ変えていない。利用者が決めていない）。根拠（commit か文書）が無ければ「不明」と書き、推測で埋めない。
- 仕様書があれば、節までのリンクを付ける。nem.mac の文書は commit を固定した URL、nem.win の文書は相対リンク。無ければ「仕様書なし」。
- 決まっていないことを、決まったように書かない。**決まったことを「提案」「提案中」と書かない**（2026-12-03 利用者「spec-sync.mdに書いてあることは提案ではないよ、提案を書いてくれといった覚えは無い。winで実装を決定したことはmacでも決定でなくてはならない。誤解のある書き方はしないで」）。決まったことは「決定」、利用者の判断待ちだけ「未決」。W-* の「仮」（実装・測定して確定する）は別の語で、決定の一種。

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
| nem.mac | 反映済み | nem.mac の `main` に入っている |
| nem.mac | 未反映（決定済み。Mac も同じにする） | 利用者が決めた、または nem.win に実装した・決定（W-*。仮を含む）がある物。nem.mac も同じにする。欄に「提案」「提案中」は使わない |
| nem.mac | 未決 | 利用者の判断待ち。決まるまで両版とも今のまま（表 3） |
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
[os]: os-integration.md
[surv]: survival-todo.md
[au-dir]: spec-audit
[au-feat]: spec-audit/features.md
[spec-ext]: spec-external-tools.md
[spec-conf]: spec-conformance-ui.md
[spec-table]: spec-markdown-table.md
[spec-wrap]: spec-wrap-linenumbers.md
[spec-gen]: spec-generate.md
[spec-pkg]: spec-packages.md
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
