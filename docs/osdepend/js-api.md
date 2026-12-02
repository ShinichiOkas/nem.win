# js-api.md の Windows 差分

この文書は nem.win（Windows）だけの差分を書く。共通仕様は nem.mac の `docs/spec/js-api.md`（`external/nem.mac/docs/spec/js-api.md`）。節番号はそちらに合わせる。W-n は `docs/decisions.md` の決定番号。

## 冒頭 状態の置き場・ホームの省略記法

- 状態の置き場は `%USERPROFILE%\.nem`（`init.js`・`custom.json`・`scripts\` などを置く。ファイルの章の構成と揃える）。
- ホームの省略記法は `~`。`%USERPROFILE%` に展開する（`nem.fileExists`・`nem.readFile`・`nem.findFile`・`load-file` の `path`）。

## §1.1 エンジンと言語の版

- JS エンジンは Windows 標準の WebView2 ランタイムの V8（W-2）。ホストと V8 の往復は `src/jshost/` で束ねる。
- ChakraCore は後読みに対応しないため**使えない**。QuickJS も後読みを満たすが、同梱の JS エンジンは置かない（W-2）。

## §1.3 マイクロタスク

- 埋め込み側で明示的に流す。V8 は `MicrotasksPolicy::kAuto` か、呼び出しごとに `PerformMicrotaskCheckpoint`。QuickJS なら `JS_ExecutePendingJob` を空になるまで。

## §3.0 位置の単位

- UTF-16 に寄せず、書記素クラスタで数える。`nem.charCount` は ICU の `ubrk` か同等のもの（Windows 10 以降の `icu.dll`）で数える。

## §3.1 `nem.setBufferText`

- 取り消しの記録に残るか: 未決 W-20。

## §3.4 `syntax` の正規表現

- `syntax.patterns[].match`・`codeBlock.begin/end`・`filePatterns` は、Windows 10 以降の `icu.dll` の ICU の正規表現（または ICU と同じ書き方を受ける正規表現）で解く。

## §3.6 `setFace` の `"@名前"`

- システムの色の名前と Windows での対応は、見た目の章（`docs/spec/display.md`）の対応表。

## §3.7 パス

- `\` と `/` の両方を受け、`~` を `%USERPROFILE%` に展開する（推奨）。同梱の `project-types.js` は `root + "/package.json"` と書く。

## §3.10 `nem.platform`

- 値は `"win"`。

## §3.11 `apple`（端末内モデル）

- 端末内モデルは使えない。`apple` を指定した生成は `Siri: Apple Intelligence が使えません（…）` で棄却する（固有）。表示名は `Siri`。

## §3.12 パッケージ

- `nem.packages()` の `file` は `/` 区切りの絶対パス。
- `nem.specVersion` は `"0.1"`。

## §5 読み込みの順と場所

- **同梱のファイルの置き場所**: インストール先の `resources\modes\` など（推奨: 実行ファイルの隣の `modes\`）。中身のファイルは nem.mac と同じファイル（git submodule で取り込む・W-9）。
- **`init.js` の場所**: `%USERPROFILE%\.nem\init.js`（推奨）。
- 文字コード: BOM の扱いは未決 W-20。
- **旧い版からの引き継ぎ**: nem.win には旧版が無いので不要。

## §6 `load-file` の読み直し

- トップレベルの `const`/`let`/`class` の宣言を 2 度読んだときは V8 の `SyntaxError`（QuickJS も同じ）。

## §7.1 `ai-presets.js`

- 指示の文言は `nem.platform` が `"win"` のとき「…for Windows」「(an embedded engine, NOT Node.js…」。

## §7.3 `grep.js`

- rg の場所: `C:/ProgramData/chocolatey/bin/rg.exe`。

## §7.4 `markdown.js`

- CSS のフォント: `"Segoe UI", "Yu Gothic UI", Meiryo`・`Consolas, "Cascadia Mono"`。

## §7.5 `project-types.js`

- `gradle`: `gradlew.bat` → `gradlew.bat build`。
- `xcode` は `nem.platform` が `"win"` のとき登録しない。

## §7.6 `survival-card.js`

- 2 行目の修飾キーの呼び名は「Alt」（`nem.platform` が `"win"` のとき）。

## §9 未決（実装メモ）

- §3.0 の型の変換（JavaScriptCore の切り捨て・`String(x)`）を両実装でどちらに揃えるかは未決 W-16（platform.md §4）。それまでは、同梱のファイルは正しい型でしか呼ばない（必須）。
