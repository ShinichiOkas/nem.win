# 適合の台本 `24-js-engine`（Windows の差分）

共通仕様は nem.mac の `docs/spec/conformance-js-engine.md`。この文書は Windows の実装（WebView2 の V8）の差分だけを書く。決定の経緯: [../spec-conformance-ui.md](../spec-conformance-ui.md)・追跡表 S-20。

- nem.win は `docs/mac-behavior.md` の見立てで作り、台本の 1〜3（入れ子の `async` の即時の失敗・内側の失敗のエコー・橋の端の値と大域の名前）は共通の台本が入るまで「未確認」と書く（`docs/architecture-win.md` の B4）。
- 台本は nem.win の実行器で通す。V8 の結果が nem.mac の記録と食い違えば、直すのは nem.win の側（JS は 1 バイトも変えない）。
