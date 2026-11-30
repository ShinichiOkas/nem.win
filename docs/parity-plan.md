# nem.mac と同じ仕様にする計画（2026-11-30）

## なぜ大きい抜けが残ったか

1. **数える単位が違った。** 進捗にしていたのは Survival Card のキー 88 件で、共通仕様の章ではない。`features.md` の §17（customize）・§18（Markdown のプレビュー）・§19（C-x 5）は仕様に書いてあったのに、章ごとの突き合わせをしていなかった。
2. **検査が窓を通っていなかった。** selftest と共通台本は窓なしで走る。今日の大きい抜けの多くは、中核にはあって窓につながっていなかった（フレーム・compile の取り込み・ミニバッファ・マウス・閉じるボタン）。
3. **順序が逆だった。** 入口と正常系がそろう前に、細目・異常系・性能に時間を使った。見つけた票は並べ替えずに積んでいた。

## 進め方

### 段階 1: 網羅表（直さずに、抜けを全部出す）

行は仕様の節と、その中の必須の振る舞い。列は「中核にある／窓につながっている／窓で確認した記録がある」。
段階 1 はコードと仕様を読むだけで作る。「窓で確認」が空の行は、動くと言わない。

| 担当 | 範囲 | 置き場 |
|---|---|---|
| 1 | concepts.md・keys.md（generated/keys.md） | `docs/spec-coverage/concepts-keys.md` |
| 2 | features.md の 21 節 | `docs/spec-coverage/features.md` |
| 3 | nem.mac の窓の側（`Sources/nem`）・os-integration.md・platform.md、中核の差し込み口と `src/NemWin` の対応 | `docs/spec-coverage/window.md` |
| 4 | commands.md・options-modes.md・files-state.md・js-api.md、spec-diff の必須 61 件 | `docs/spec-coverage/core-api.md` |
| 5 | terminal.md・remote-mcp.md・ai.md | `docs/spec-coverage/terminal-remote-ai.md` |

まとめは `docs/spec-coverage.md`（章ごとの件数と、優先順に並べた抜けの一覧）。以後の全体の進捗はこの表で示す。`survival-todo.md` の 88/88 は全体の進捗に使わない。

### 段階 2: 優先順に直す（順番は固定）

| 順 | 区分 |
|---|---|
| 1 | 章・入口が丸ごと無い、または窓につながっていない |
| 2 | 正常系が動かない |
| 3 | データが失われる |
| 4 | 準正常系・細目 |
| 5 | 性能・見た目 |

- 4 と 5 は、1〜3 が空になるまで着手しない（速度の直し 3 件も後ろに回す）。ただし 3 は、見つけた時点で先に直す。
- 直しは「窓で nem.mac と同じに動く」を撮影で確かめて閉じる。
- 着手する前に、まとまりごとの件数と見込みを出す。件数の決まらない追加は出さない。

### いま走っている直し

利用者の報告 3 件（R03 フレーム・R04 フォントの設定・R05 Markdown の表）は区分 1 なので続ける。ほかの直しは、網羅表が出るまで起こさない。
