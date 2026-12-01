# Mac の仕様との突き合わせ（作り直し・役 L）

測り方: `powershell -File scripts\conformance.ps1`（窓なし・隔離。登録簿の突き合わせと台本 21 本。出力は `build\conformance\`）。
基準は `external/nem.mac`（083963f）の `docs/spec/generated/registry.json` と `docs/spec/conformance/*.json`。固有と決めた違いは `scripts\spec-allow-win.json`（いまは `grep-command` の既定値だけ）。
台本は compile・grep・shell のコマンドを実行しない（M-x compile・grep を実際に走らせる確かめはしていない）。

## 件数の推移

| 時刻 | 版 | 登録簿の必須の食い違い | 台本（全 21 本） |
|---|---|---|---|
| 01:04 | ad6d2ba＋実行器（最初の測定） | 8 | 5 本合格 |
| 01:08 | 打ち消し線・`grep-command` を固有に | 4 | 5 本合格 |
| 01:12 | `setModeSyntax` の色付けを登録簿に数える（役 A の recordable の直しと合わせて） | 1 | 5 本合格 |
| 01:16 | 2f594b4（役 A の台本の直し aadd6ad を含む） | 1 | **21 本合格** |
| 01:18 | 37a5ccc（役 E の dired-mode の色付けを含む） | **0** | **21 本合格** |

## いまの食い違い（01:18 の版）

登録簿の必須の食い違いも台本の失敗も無い。

## 役 L が直したもの（持ち主の居ない分）

| 内容 | 節 |
|---|---|
| 顔の打ち消し線（`strike`・`hr`・`checkbox-done`）。顔に欄が無く、画面にも引かなかった | options-modes §3.6 |
| `nem.setFace` が読めない色を黙って受けた | js-api §3.6 |
| `nem.setModeSyntax` が無いモード・オブジェクトでない syntax を黙って受けた | js-api §3.6 |
| `nem.setSurvivalCard` が形を確かめなかった | js-api §3.6 |
| 誤りを出したフックを外した知らせがエコーに出なかった | js-api §2.2 |
| マイナーモードの `toggled` の誤りがコマンドの失敗になった（仕様はエコーだけ） | js-api §2.2 |

## 台本が見ていない所の手元の確かめ（01:11〜01:16）

一時の台本で正常系と誤りの文言を流した（リポジトリには置かない）。上の表の直しのほかに合ったもの:
`nem.*` の 37 個の名前と `platform`・バッファの読み書き・`nem.call` の引数の誤りの文言・`defineCommand`・`commands()` の形・設定の項目とモードの宣言と誤り・`load-file` の行番号つきの誤りと読み直し・タイマー・同梱の JS のモードとコマンド・移動と kill／yank と取り消しのキー。

違いが残るもの: `eval-expression` のトップレベルの `let`・`const` が次の評価から見えない（K-JS-1）。

台本もこの確かめも見ていない所: 画面の見え方・色付けの割り当て・端末・Dired の操作・compile と grep の実行・AI の通信・OS との連携。

起動版 `out\next\`（01:15 の版・`dired-mode` の直しより前）の `registry.json` を `spec-diff.py` にそのまま掛けると必須 2 件: `grep-command` の既定値（固有。conformance.md の allow の例・W-5）と `dired-mode.syntax`。上の「0」は rewrite の 37a5ccc を役 L の作業ツリーでビルドした版で、固有を除いた数。
`toggled` の直しと、JS のコマンドの非同期の失敗がコマンドの誤りになること（一番外で呼んだとき。`nem.call` の入れ子は null を返す）は、01:22 の手元の確かめで通った。
