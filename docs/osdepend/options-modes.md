# options-modes.md の Windows の差分

共通仕様（nem.mac `docs/spec/options-modes.md`）のうち、Windows（nem.win）で具体が決まる箇所。章・節の番号は共通仕様に合わせる。決定の本体は `docs/decisions.md` の W-*（ここは要約）。

## 状態の置き場（§1.6・§4.4）

- 状態の置き場は `%USERPROFILE%\.nem\`（W-23。環境変数 `NEM_HOME` で既定と違う所にできる）。`custom.json`・`init.js` はここに置く。ファイルの形は共通仕様と同じ。
- `user-scripts-directory` の既定は `%USERPROFILE%\.nem\scripts`（W-36）。
- customize の画面の「保存先:」の縮め方（ホームの下の表記）は W-10 の表記の決めに従う（`~` は `~/`＋残りを OS の区切りで扱う）。

## 同梱のモードの置き場所（§4.4）

- 同梱の JS は nem.mac の `Resources/modes/*.js` を git submodule で取り込み、実行ファイルの隣の `nem-resources\scripts` へ置く（W-9・W-37）。同じファイルを同じ順で読む。

## JS の実行系（§1.5・§7）

- Windows 標準の WebView2 ランタイム（Edge の V8）。同じ `nem` の API・例外の扱いを満たす（W-2）。コアの宣言は C++20 のネイティブコードで書く（W-1）。

## システムの色（§3.6）

| 名前 | Windows の値（案） |
|---|---|
| `link` | `COLOR_HOTLIGHT`／UWP の Accent |
| `secondary` | 前景の 60% 程度の不透明度 |
| `tertiary` | 前景の 30% 程度 |
| `accent` | 利用者のアクセント色（`UISettings.GetColorValue(Accent)`） |
| `code-bg` | 前景色の 7% の不透明度（共通仕様の式） |
| `quote-bg` | アクセント色の 8% の不透明度（共通仕様の式） |
| `blue` `purple` `teal` `green` `orange` `red` `pink` `indigo` `brown` `gray` | 明暗それぞれで同じ色相の色を選ぶ |

16 色の 0・7・15 は、アプリのテーマ（明・暗）で同じように変える。

## 正規表現（§3.9・§3.3）

- OS の ICU（`icu.dll` の `uregex_*`）を使い、同じ方言・オプションにする（W-13。ICU の版は揃えない）。`std::regex`（ECMAScript）は後読みが無いので使わない。
- `uregex_*` の位置は UTF-16。色を付けるときに文字（書記素クラスタ）の位置へ直す。

## customize のキー（§1.7）

- `customize` に割り当てるキーは `docs/decisions.md` とキー表（`generated/keys.md`）に従う。

## 同梱の JS の振り分け（§7）

- AI の組の派生コマンド `siri`（ai-presets.js）の提供元は、Windows では `local-os`（仮・W-18）。
- プロジェクトの種類 `xcode` は mac だけで有効。`gradle` などの目印の違いは `docs/decisions.md` 参照。

## 差の宣言（機械検査。形式は docs/spec-audit/iface-families.md §3）

<!-- iface-diff:begin -->
| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |
|---|---|---|---|---|
| `win:options.attr.grep-command.default` | 設定項目 `grep-command` | 既定値が `grep -rnHI --exclude-dir=.git -e` でなく `git grep -n`（git の管理外は `git grep --no-index -n`、git が無ければ `findstr /s /n`） | Windows に標準の `grep` は無く、外部の grep は同梱しない（コアは OS 同梱の物だけを使う）。Git for Windows 同梱の `git grep` はネイティブ C 実装で、複数スレッドで走り、インデックスと `.gitignore` を使って走査を減らす（OS 標準の `findstr` は語ごとの OR になる・終了コードが不正確で代替にしかならない。2026-11-30 実測）。大きい非 git の木での速さの測定は未（W-5 を確定する前に取る） | W-5 |
<!-- iface-diff:end -->

