# Mac の仕様との突き合わせ（作り直し・役 L）

測り方: `powershell -File next\conformance.ps1`（窓なし・隔離。登録簿の突き合わせと台本 21 本。出力は `next\build\conformance\`）。
基準は `external/nem.mac`（083963f）の `docs/spec/generated/registry.json` と `docs/spec/conformance/*.json`。固有と決めた違いは `next/spec-allow-win.json`。

## 件数の推移

| 時刻 | 版 | 登録簿の必須の食い違い | 台本（全 21 本） |
|---|---|---|---|
| 01:04 | ad6d2ba＋実行器 | 8 | 5 本合格 |
| 01:08 | 22597bf＋打ち消し線・grep-command を固有に | 4 | 5 本合格 |

## いまの食い違い（大きいもの順・01:08 の版）

### 台本の失敗（振る舞い。16 本が落ちる）

| 順 | 食い違い | 落ちる台本 | 持ち場 |
|---|---|---|---|
| 1 | `insert` が挿入した後の位置（integer）でなく null を返す | 03・06・07・08・09・11 ほか 13・15・17・18・20・21（12 本） | A（中核） |
| 2 | 戻り値の型が宣言と違う: `save-buffer` がパスを返す・`set-mark` が 0・`kill-buffer` が true・`auto-fill-mode`／`read-only-mode` が文字列（どれも仕様は null） | 05・09・10・11・16 | A |
| 3 | `buffer-list` が名前の配列。仕様は `{name, file, size, modified}` の配列で、並びも違う | 09・10 | A |
| 4 | isearch・対話の query-replace の結果がマクロに記録されない（K-ED-1） | 20 | A |
| 5 | `call-command` の入れ子が誤りにならない | 06 | A |
| 6 | `transpose-chars` が実装されていて本文が変わる（仕様の台本では誤り） | 13 | A |
| 7 | `completing-read-candidates` が未実装 | 14 | A |
| 8 | `apropos-command` の一覧に `kill-compilation` が無い（`compile` の組が未実装のため） | 14 | E |

### 登録簿の必須の食い違い（4 件。01:04 の 8 件から、打ち消し線 3 件は直し、grep-command は固有にした）

| 内容 | 件数 | 持ち場 |
|---|---|---|
| `compilation-mode`・`grep-mode`・`dired-mode` の色付け（syntax）が無い | 3 | E |
| `save-options` の recordable が違う | 1 | H |
