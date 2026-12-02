# docs/osdepend: Windows の差分

このディレクトリには、**共通仕様（`external/nem.mac/docs/spec/`）に対する Windows の差分だけ**を書く。macOS の差分は書かない（nem.mac の `docs/osdepend/` にある）。共通仕様の本文は OS ニュートラルで、OS 名・OS の API・OS 流の表記を書かない（`scripts/spec-neutral-check.ps1` が検査する）。

- 章ごとに `<章>.md`（共通仕様の章と同じ名前）。節番号は共通仕様の章に合わせる
- 実装の決定（W-1〜）の本体は `docs/decisions.md`。ここには Windows の差分としての要約と本体への参照を書く
- 実装メモ（ソースの file:行・基線・現状の違反）は OS の差分ではない。各文書（`docs/spec-ad1-commands-impl-win.md` など）に置く
- 共通仕様の章を直すときは、nem.mac のリポジトリで直す（片方だけ変えない）
