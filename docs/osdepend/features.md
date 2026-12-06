# 機能ごとの振る舞い — Windows の差分（nem.win）

この文書は nem.mac の `docs/spec/features.md`（OS ニュートラルな共通仕様）に対する、nem.win（Windows）だけの差分である。章の節番号に合わせる。W-n の本体は `docs/decisions.md`。macOS の差分は nem.mac の `docs/osdepend/features.md`。

## §0 共通の約束

- **状態の置き場**: `%USERPROFILE%\.nem`。仕様の `<状態の置き場>/custom.json` は `%USERPROFILE%\.nem\custom.json`、`init.js`・`macros.json`・`compile-commands.json` も同じ場所。

## §1 Dired

- 権限の 9 字の出し方と自然順の比べ方は **W-19**（仮）: 読み取り専用なら `r-xr-xr-x`、ほかは `rwxrwxrwx`。自然順は `StrCmpLogicalW`（エクスプローラーと同じ）。どちらにしても「41 桁目から名前」は守る。
- ごみ箱へ移す削除は `SHFileOperation`／`IFileOperation` の取り消し可能な削除を推す。

## §2 compile

- プロジェクトの種類（同梱の `project-types.js`）: `gradle` は目印 `gradlew.bat`・コマンド `gradlew.bat build`（`nem.platform === "win"` の分岐）。nem.win で足す種類（`*.sln` → `msbuild`／`dotnet build` など）は、同梱のファイルに `nem.platform === "win"` の分岐として足し、nem.mac と同じファイルを保つ（案）。
- 走らせ方: シェル・引用・出力の文字コードは **W-11**（仮）。推奨は `cmd.exe /d /s /c`。環境に `TERM=dumb`・`NO_COLOR=1`・`CLICOLOR=0` を足し、標準入力は空、標準出力と標準エラーは混ぜる。
- エラーの行の解析: Windows のパス（`C:\src\a.c:12:5`）は群 1 の `[^:\n]` がドライブの `:` で切れるので一致しない。MSVC の形 `a.c(12,5): error` も一致しない。この正規表現を広げるかは **W-12**（未決。広げるまでは今の正規表現のまま）。

## §3 grep

- Windows には標準の grep が無い。何を既定の道具にするかは **W-5**（仮）。読み方の既定値を Windows で変えるときは、同梱の `grep.js` に `nem.platform === "win"` の分岐を足す。
- `grep.js` が探す ripgrep の場所: `C:/ProgramData/chocolatey/bin/rg.exe`（`nem.platform` で分ける）。
- シェルの引用は **W-11**（未決）。

## §4 シェルのコマンド

- 走らせ方・compile・末尾 `&`・端末は **W-11**（platform.md §4）。

## §12 正規表現

- ICU 以外の正規表現（.NET の `Regex`・`std::regex` など）を使うなら、ICU と違う書き方（`\Q…\E`・Unicode のクラス名など）の差を吸収するか、ICU（Windows 10 以降は `icu.dll` が OS にある）を使うのを推す。

## §16 Survival Card

- 2 行目の Meta の言い方は、`survival-card.js` が `nem.platform === "win"` のとき「Option」を「Alt」にする（「M-x は Alt を押しながら x」）。
- `siri` の提供元 `apple`（端末内のモデル）の Windows での相当物は **W-7**・**W-18**（未決。無ければ誤りを返す）。

## §17 customize

- キー: `Ctrl+,` を案とする。

## §18 Markdown のプレビュー

- 実行されうる種類の判定は `AssocIsDangerous`。
- 基準の場所の形は仮の origin（WebView2 の資源の処理）。
- ウェブ表示の部品は WebView2 を推す（案）。
- 頁の中の JS を走らせない扱い（共通仕様 features §18 では共通の必須ではない扱い）を nem.win に揃えるかは未決。

## §22 版の表記と version

- 番号は `version.txt` と exe の版の情報（**W-34**）。`<場所>` は exe のパス。仕様の版（`spec <仕様の版>`・`nem.specVersion`・nem-mcp の `serverInfo.version` の `+spec.`・登録簿の `specVersion`）は `docs/spec/VERSION` を CMake が読んで `nem_version.h` の `NEM_SPEC_VERSION` に入れる（手書きの定数にしない）。exe の版の情報の `NemSpec` にも入り、置き換えの検知は仕様の版も比べる。仕様の版を持たない旧い exe が置かれていたら `spec 不明` として違う版に数える。
