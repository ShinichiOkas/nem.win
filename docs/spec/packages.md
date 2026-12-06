# ユーザーの JS の置き場・パッケージ・機能の版（共通仕様）

この章は、利用者の JS を実行ファイルとは別に配って読ませる仕組み——**置き場・起動の順・パッケージのヘッダ・機能ごとの版・無効化（`-q`）・一覧と説明の画面・配る単位の分離**——を定める。
目標は「利用者が書いた・配られた JS（user package）と同梱の JS（built-in package）が、どの実装でも**同じファイルのまま**同じ順に読まれ、必要な機能が無ければ読む前に理由つきで分かる」こと。

規範の強さ（**必須**・**推奨**・**固有**・**未実装**・**未決**）は README.md の「規範の強さ」と js-api.md の冒頭に従う。**固有**は意味（満たすべき条件）を本文に書き、OS ごとの具体は各実装の `docs/osdepend/packages.md` に書く。

**状態の置き場**: 利用者ごとの設定・状態を置くディレクトリ。具体の場所は実装が決める（OS 差分）。中身の一覧は files-state.md §1.2。この章では `<状態の置き場>/scripts/` のように書く。

## 0. 要約

- 利用者の JS の置き場を **`<状態の置き場>/scripts/`** に決める。設定項目 `user-scripts-directory`。`*.js` を名前順に読む。起動の順は「既定値 → `custom.json` → built-in package → **user package** → `init.js` → コマンドラインのファイル」。
- **用語を GNU Emacs に揃えて統一する**: library（読まれる JS ファイル）・package（版・依存を持つ配る単位。1 ファイル = 1 パッケージ）・built-in package（同梱）・user package（`user-scripts-directory`）・feature（API のまとまり）。`extension`・`user-mode` の呼び名は使わない。同梱の置き場の名前も `scripts` の 1 つだけで、`modes` は無い（§1）。
- パッケージは先頭の `//` コメントに **Emacs のヘッダ**（`Version:`・`Package-Requires:`・`Keywords:`・`URL:`）を書ける。無くても有効（§3）。
- **必要な機能は版つきで宣言する**。`nem`（共通仕様の版）と**機能ごとの版**（`generate 1` のように）。`nem.features()`・`nem.specVersion`。満たさないパッケージは**読まず**、`list-packages` に理由を出す（§4）。
- **無効化は Emacs の `-q`（`--no-init-file`）**。`init.js`・`custom.json`・user package を読まない。一部だけ止めるのは設定項目 `package-load-list`（§5）。
- 一覧は `M-x list-packages`、詳細は `M-x describe-package`。JS の `nem.packages()` が元（§6）。
- **分離設計（§7）**: 実装本体・共通仕様・機能・built-in package・user package・設定を、版と更新の方法を分けて表にする。**JS の追加・更新だけでは実装本体を作り直さず、実装本体の版（修正番号）も上げない。**
- Emacs の package.el に当たる**パッケージ管理（`package-install`・`package-archives`・署名の検証）は範囲外**。ダウンロードして実行する形になるので、信頼と署名の方針が先（§8）。用語・名前だけ予約する。

## 1. 用語（Emacs の用語 ⇔ nem の用語）

**この表を共通仕様の用語にする**。他の章・追跡表・利用者向けの文で「拡張」「extension」「user-mode」と呼んでいたものは、この表の語に直す。

| Emacs | nem | 意味・違い |
|---|---|---|
| library | **library** | `load` で読まれる 1 つのファイル。nem では `.js`。`load-file` で読むのも library |
| package | **package** | 版・依存・説明のヘッダを持つ、配る単位。**1 ファイル = 1 パッケージ**（Emacs の single-file package）。複数ファイルのパッケージは範囲外（§9） |
| built-in package | **built-in package** | 同梱の物。Emacs の `built-in`（`list-packages` の状態の語）に倣う。配布物の中の `scripts` ディレクトリの `*.js`。**ディレクトリ名は user package と同じ `scripts` に一本化する**（`modes` という名前は無い。同じ種類のものを入れるディレクトリに 2 つの名前を持たない） |
| installed package | **user package** | `user-scripts-directory` の物。Emacs では `package-user-dir` の物が installed。nem では**手で置いたファイル**が user package（Emacs の `user-lisp-directory` の物は厳密には library で package ではないが、nem はヘッダを読むので package と呼ぶ。**Emacs とのずれ**） |
| feature（`provide`・`featurep`） | **feature** | API のまとまり（例 `generate`）。版を持つ（§4）。Emacs では library が自分で `provide` する名前。nem では**本体が持つ**物だけ（user package が feature を提供する道は無い） |
| `user-lisp-directory` | **`user-scripts-directory`** | 利用者が自分の JS を置く場所 |
| `load-path` | なし | nem の library は `user-scripts-directory` の 1 つだけ（検索の道を持たない。他の場所は `load-file`） |
| `package-user-dir` | （予約）`package-user-dir` | パッケージ管理が入れる場所（§8）。作らない |
| init file | `init.js`（`<状態の置き場>/init.js`） | |
| early init file | なし | 近い物は `custom.json` と、そこにだけ効く設定項目 `user-scripts-directory`・`package-load-list`（§2.4） |
| `-q`・`--no-init-file` | **`-q`・`--no-init-file`** | 設定を読まずに起動する（§5） |
| `package-load-list` | **`package-load-list`** | どの user package を読むか（§5.3） |
| `list-packages`・`describe-package`（`C-h P`）・`package-menu-mode` | 同名 | §6 |
| `emacs`（`Package-Requires` の疑似パッケージ） | `nem` | 共通仕様の版を指す疑似の名前（§4） |
| `emacs-version` | `version`（features.md §22） | 実装本体の版。パッケージの版は含めない（§7.3） |
| `package-archives`・`package-install`・`package-upgrade`・`package-delete`・`package-check-signature` | 同名（**予約**。作らない） | §8 |
| `-Q`・`--no-site-lisp` | 作らない | nem には site-lisp も起動の画面も無く、`-Q` は `-q` と同じになる（§5.4） |

## 2. 置き場と起動の順

### 2.1 置き場（必須）

- **`<状態の置き場>/scripts/`**。設定項目 **`user-scripts-directory`**（string・既定は状態の置き場の `scripts`・群 `package`）。変えたら起動し直す。値には、絶対のパス・ホームを表す記号で始まるパス・状態の置き場からの相対のパスを書ける（相対は状態の置き場が基準。記号と区切りの扱いは**固有**）。
- **ディレクトリが無ければ作らない**（読むだけ。無いのは誤りではない。files-state.md §1.1 の「書くとき作る」は読む側に当てない）。
- 対象は**直下の `*.js` だけ**。下位のフォルダは対象外（§9）。名前が `.`・`#`・チルダで始まるファイル（エディタの一時ファイル `.#foo.js`・`#foo.js` など）と、`.js` で終わらないファイル（`foo.js` の末尾にチルダが付いたバックアップ・`foo.txt` など）は飛ばす。
- 並べ方は built-in package と同じ**ファイル名の順（バイトの順）**。
- 文字コードは UTF-8（BOM があれば外す）。読めなければ黙って飛ばす（同梱と同じ）。
- **Emacs での位置づけ**: User Lisp ディレクトリ（変数 `user-lisp-directory`）。「存在すれば init より前に処理される」「パッケージのインストールより単純な仕組み」。利用者ごとの `site-lisp` は既定に無く、自分のライブラリは init で `load-path` へ足すのが慣習。nem の `scripts` は前者に当たる。

### 2.2 起動の順（必須。files-state.md §1.3・js-api.md §5 の順はこれに従う）

1. 旧い名前の状態の置き場からの引き継ぎ（ある実装だけ。**固有**）
2. `macros.json`・`history.json`・`compile-commands.json`
3. `custom.json`（`-q` では読まない・§5）
4. **built-in package**（同梱の `scripts` の `*.js` を名前順）
5. **user package**（`user-scripts-directory` の `*.js` を名前順。`package-load-list` で選ぶ。`-q` では読まない）
6. `init.js`（`-q` では読まない）
7. 外の口（remote-mcp.md）を開く
8. コマンドラインで渡されたファイルを開く

- **同名のファイルは両方を読み**、後に読んだ定義が前を上書きする（built-in の `foo.js` と user の `foo.js` があれば、built-in → user の順で両方走る。同名のモード・コマンド・組・キーは後が勝つ）。パッケージの名前は衝突するので、`nem.packages()` には**両方が別の行**で出る（`origin` が違う）。
- **`init.js` の前に処理する理由**: Emacs の User Lisp ディレクトリも「init より前」であり、パッケージの自動有効化も init の前（Emacs マニュアル「Startup Summary」）。`init.js` が user package の定義を上書き・調整できる。逆順にすると、配られた JS が利用者の `init.js` の設定を上書きしてしまう。
- 1 つの誤りで後を止めない（files-state.md §1.3 の規則）。誤りの文言は **`JS の読み込みで誤り: <ファイル名>: <誤り>`**（ファイル名は `scripts` の中でも名前だけ）。

### 2.3 起動の知らせ（必須）

読み込まなかったパッケージ（§4.5）は、files-state.md §1.3 の起動の知らせの「JS の読み込みで誤り」と「型の合わない設定の値を捨てました」の間に、次の項目を入れる:

`パッケージを読み込まなかった: <名前>（<理由>）, <名前>（<理由>）`

`-q` や `package-load-list` で意図して読まなかった物は知らせに出さない（`list-packages` にだけ出る）。

### 2.4 設定項目（コアの宣言・必須）

| 名前 | 型 | 既定 | 範囲 | 群 | 説明 |
|---|---|---|---|---|---|
| `user-scripts-directory` | string | 状態の置き場の `scripts`（登録簿の既定値の書き方は osdepend） | global | package | 利用者の JS（user package）を置く場所（変えたら起動し直す） |
| `package-load-list` | array | `["all"]` | global | package | 読む user package（§5.3。変えたら起動し直す） |

**この 2 つは user package・`init.js` より前に要る**ので、実際に効くのは `custom.json`（と `-q` の有無）だけ（`init.js` や `set-option` で変えても、その起動では効かず、次の起動から効く）。Emacs の early init file が `package-load-list` を読む前に設定できる場所であるのに近い。`describe-option` の説明に「次の起動から効く」と書く（推奨）。コアが読むので、コアの宣言（architecture.md AD-5: 起動の読み込みはコア）。

## 3. パッケージのヘッダ

### 3.1 形（必須）

Emacs の単一ファイルのパッケージの規約に倣い、**ファイル先頭の連続する `//` の行**に書く。

```js
// doctor --- LLM とチャットする
// Author: Claude Code
// Version: 1.0
// Package-Requires: nem 0.1, generate 1
// Keywords: ai, chat
// URL: https://example.invalid/doctor
//
// Commentary: …（ここから先は自由な文）
(function () {
  …
})();
```

規則:

1. ヘッダの範囲 = ファイル（BOM があれば外す）の**先頭から、`//` で始まらない最初の行の手前まで**（空行も終わり）。
2. **1 行目** `// <名前> --- <短い説明>`（` --- ` は半角の空白に挟まれた 3 つのハイフン）。説明が `list-packages` の説明の欄になる。**名前は飾り**で、パッケージの名前は**ファイル名（拡張子を除く）**で決まる（Emacs はファイル名と合わせる規約。nem は食い違っても誤りにせず、注記 `ヘッダの名前 <名前> はファイル名と違う（名前はファイル名で決まる）` を付ける）。1 行目がこの形でなければ説明は無い。
3. **`// Key: value`**（鍵の大小は区別しない・`//` と鍵の間は空白 1 つ）。知っている鍵は下の表。**同じ鍵が複数あれば最初の物**。知らない鍵・ほかの行は無視する。
4. **続きの行**: `//` の後に空白が 3 つ以上で始まる行は、直前の鍵の値の続き（空白を 1 つに詰めてつなぐ。Emacs の `;;   ` の続きの行に倣う）。
5. ヘッダの範囲に知っている鍵が 1 つも無く、1 行目も `---` の形でなければ**ヘッダ無し**。**ヘッダ無しの JS も有効**: 名前はファイル名・版は無し（`null`）・要求は無し（確かめない）。

| 鍵 | 値 | 意味・Emacs との違い |
|---|---|---|
| `Version` | `1`・`1.2`・`1.2.3`（数字と `.` だけ） | パッケージの版。形が違えば版は `null` とし、注記 `Version の形が読めない（版は不明として読む）: <先頭 40 字>` を付けて**読み込みは続ける**。Emacs の `Package-Version` は作らない |
| `Package-Requires` | `名前 版, 名前 版`（カンマ区切り） | 必要な機能と版（§4）。Emacs は Lisp の組 `((emacs "27.1"))`。**Lisp の書き方を JS に持ち込まない**ので、カンマ区切りにした。形が違えば**そのパッケージは読まない**（要求を確かめられないまま走らせない）。理由は `Package-Requires の形が読めない: <先頭 40 字>` |
| `Keywords` | カンマ区切りの語 | `list-packages` の絞り込みなどのため |
| `URL` | 1 つの URL | 配布元（参考。nem は取りに行かない） |
| `Author`・`Maintainer` | 文 | 表示するだけ。`Maintainer` は `Author` が無いときの `author` に使う |

- 値は文字列。**コメントだけなので、ヘッダを知らない古い実装では無視され、動作は何も変わらない**（後方互換）。
- 実装間で共有する built-in の JS にヘッダを足すのは別の変更で、足すなら全実装で同じファイルを 1 バイトも違えない。ヘッダ無しの JS は有効なので、ヘッダの追加を待たずに読める。

### 3.2 `nem.packages()` に出る形（必須）

```js
nem.packages()
// → [{name: "doctor", file: "<配布先>/scripts/doctor.js", origin: "built-in", version: "1.0",
//     description: "LLM とチャットする", requires: [{name: "nem", version: "0.1"}, {name: "generate", version: "1"}],
//     keywords: ["ai", "chat"], url: null, author: "Claude Code", status: "loaded", reason: null, notes: []}, …]
```

行の鍵（**この順**。必須）:

| 鍵 | 型 | 意味 |
|---|---|---|
| `name` | string | ファイル名（`.js` を除く） |
| `file` | string | 絶対パス（パスの形は js-api.md §3.7 の「パス」の規則） |
| `origin` | `"built-in"`・`"user"` | 同梱／`user-scripts-directory` |
| `version` | string \| null | `Version`。無ければ null（版は不明） |
| `description` | string \| null | 1 行目の説明 |
| `requires` | array | `[{name, version}]`（`version` は書かれた文字列のまま）。無ければ `[]` |
| `keywords` | string[] | 無ければ `[]` |
| `url`・`author` | string \| null | |
| `status` | string | `"loaded"`（読んだ）・`"skipped"`（要求を満たさず読まなかった）・`"error"`（読んだが評価が誤りになった）・`"disabled"`（`-q`・`package-load-list` で意図して読まなかった） |
| `reason` | string \| null | `skipped`・`error`・`disabled` の理由の文 |
| `notes` | string[] | ヘッダの注記（§3.1 の名前の食い違い・`Version` の形）。無ければ `[]`。互換を保つ追加として足した鍵（機能 `package` の小版） |

並びは**読んだ順**（built-in → user。それぞれ名前順）。呼ぶたびに今の状態の写しを返す（`load-file` で読み直しても表は変わらない。`load-file` はパッケージの外の手動の読み込み）。`reason` の文言は §4.5・§5 で定める。JS は値を読むだけ（`defineCommand` の `list-packages` が整形）。

## 4. 必要な機能と版

### 4.1 なぜ版が要るか

`typeof nem.generate` のような有無の確かめでは、**引数の鍵・戻り値・動きの違い**が区別できず、読んでからしか分からない。しかも**共通仕様の版（0.1・0.2）だけでは足りない**: 仕様の版は項目が全実装に揃ってから上がるので、ある機能を実装済みでも仕様の版は動かないことがある。仕様の版だけを要求の単位にすると、その機能を使う JS が読めなくなる。そこで **機能ごとの版**を持つ。

### 4.2 要求の名前は 2 種類

| 名前 | 意味 | 版 |
|---|---|---|
| `nem` | 共通仕様の版（Emacs の `emacs`。疑似パッケージ） | `大.小.改訂`（正は `docs/spec/VERSION`。`nem 0.1` のように 2 桁で書いても欠けた桁は 0 とみなす）。**その版以上**で満たす |
| 機能名（例 `generate`） | その機能（API のまとまり）の版 | `大.小`。**大版が同じで、小版がその版以上**で満たす（§4.3） |

書き方: `// Package-Requires: nem 0.1, generate 1`（`generate 1` は `generate 1.0` の略。版の欠けた桁は 0 とみなす）。

### 4.3 機能の版（必須）

- **機能の版は共通仕様の一部**（`nem.features()` は全実装が同じ番号を返す）。
- **大.小の上げ方**:
  - **小版を上げる（互換を保つ追加）**: 関数を足す・省略できる鍵を足す・受け付ける値を足す・戻り値に鍵を足す・列挙の値を足す（書き手は知らない値を「その他」として扱う）。
  - **大版を上げる（互換を壊す変更）**: 鍵の名前・型・意味を変える・関数を消す・戻り値の形を変える・誤りにならなかった呼び方を誤りにする（逆も。誤りになっていた物を許すのは小版）・既定の動きを変える。上げたら小版は 0 に戻す。
- **要求の判定が「大版が同じ」である理由**: 大版が上がるのは互換の壊れる変更。`generate 1` を要求するパッケージが、`generate 2.0` の実装で走って壊れるのを防ぐ。`nem`（共通仕様）は Emacs の `emacs` と同じく「以上」にする: 仕様の版は 1.0 まで中身が増える方向だけで動く。
- **例**: `nem.generate` の `request` の鍵 `temperature` を足す → `generate 1.1`（小版。`generate 1` を要求した JS はそのまま動く）。`maxTokens` を `maxOutputTokens` に改名する・`messages[].content` を配列にする・`stopReason` の `"end"` を `"stop"` に変える → `generate 2.0`。

### 4.4 機能の版の一覧（必須）

js-api.md §3 の節のまとまりを機能にする。**この名前と版は全実装で同じ**。

| 機能 | 含む API | js-api.md の節 | 版 |
|---|---|---|---|
| `buffer` | `message`・`insert`・`point`・`gotoChar`・`bufferString`・`bufferName`・`lineText`・`lineCount`・`currentLine`・`charCount`・`lineStart`・`setBufferText`・`findFile` | 3.1 | 1.0 |
| `command` | `call`・`commands`・`runCommand`・`keys`・`bindKey`・`defineKeymap`・`defineCommand` | 3.2 | **1.1**（`bindKey` の第 3 引数と `defineKeymap` を足した小版。ad1-commands §5.5） |
| `option` | `defineOption`・`setOption`・`getOption` | 3.3 | 1.0 |
| `mode` | `defineMajorMode`・`defineMinorMode`・`highlight` | 3.4 | **1.1**（`defineMajorMode` の鍵 `revert` を足した小版。§6.2） |
| `hook` | `addHook`・`removeHook` | 3.5 | 1.0 |
| `face` | `setFace`・`setModeSyntax`・`setSurvivalCard` | 3.6 | **1.1**（同梱の JS が `setFace` で宣言した顔は「既定」になり、`custom.json` の `@faces` はその後に当たる小版。同梱の `faces.js`〔js-api §7.12〕が顔の既定を宣言する。ad1-commands §5.5） |
| `project` | `defineProjectType`・`fileExists`・`readFile` | 3.7 | 1.0 |
| `timer` | `setTimeout`・`clearTimeout`・`clearAllTimers` | 3.8 | 1.0 |
| `ai-preset` | `defineAIPreset` | 3.9 | 1.0 |
| `platform` | `platform`（値） | 3.10 | 1.0 |
| `generate` | `generate`・`cancelGenerate` | 3.11 | 1.0 |
| `package` | `packages`・`features`・`specVersion` | 3.12 | 1.0 |

- **出発の時点の API をそれぞれ 1.0 とし、以降の追加と変更から版を動かす**（過去に足した関数を遡って版に割らない）。
- 機能を割る粒度（たとえば `mode` を `major-mode`・`minor-mode`・`highlight` に割る）は**後から細かくしてよい**（細かくしても、粗い名前の要求は残せる）。まず節の単位で出す。
- 機能の名前を足す・割るときは、全実装で同じ名前と版にする（`nem.features()` の鍵が実装で食い違わない）。
- js-api.md の関数の数は、機能の数と別に数える（`specVersion` と `platform` は値）。

### 4.5 `nem.features()`・`nem.specVersion`（必須）

- `nem.features(): object` — `{機能名: "大.小"}`。実装が知っている全部（§4.4 の表）。呼ぶたびに新しいオブジェクト（書き換えても実装は変わらない）。
- `nem.specVersion: string` — この実装が準拠している共通仕様の版（`大.小.改訂`、いまは `"0.1.1"`。正は `docs/spec/VERSION`）。値のプロパティで書き換えられない（代入しても変わらない・例外にもならない。`nem.platform` と同じ）。同じ仕様の版に追従した実装は同じ値を返す。

### 4.6 満たさないときの動き（必須）

- 実装は、パッケージを**評価する前に**ヘッダの `Package-Requires` を確かめる。**全部満たすときだけ読む**。
- 満たさなければ**読まず**（評価しない）、`status: "skipped"`、`reason` に理由の文。複数あれば `／` でつなぐ。文言（必須）:

| 場面 | `reason` |
|---|---|
| 機能が無い | `generate 1 が要る・この nem には無い` |
| 小版が足りない | `generate 1.2 が要る・この nem は 1.0` |
| 大版が違う | `generate 1 が要る・この nem は 2.0（大版が違う）` |
| `nem` の版が足りない | `nem 0.2 が要る・この nem は 0.1` |
| 知らない名前（他のパッケージを含む） | `foo 1 が要る・この nem には無い` |

- **パッケージ同士の依存は無い**: 読む順は名前順だけで、依存の順序を保証できないので、他のパッケージの名前は「知らない名前」として `skipped` になる（§9）。
- 起動の知らせは §2.3。`list-packages` では状態が `skipped`、`describe-package` に理由が全文で出る。
- **ヘッダ無しのパッケージは確かめない**（有るものと同じに読む）。実行時に確かめる書き方（`typeof`）は引き続き使える。

## 5. 無効化: `-q` と `package-load-list`

### 5.1 Emacs の事実

- `-q`（`--no-init-file`）は「init ファイルも default ライブラリも読まない」。
- `-q`・`-Q`・`--batch` では、**early init file の処理も、`package-activate-all` によるインストール済みパッケージの自動有効化も行われない**。
- `-Q` は `-q --no-site-file --no-splash` と同じ。

→ 「切り分けのために、利用者が足した物を全部止めて起動する」のが `-q`。nem の user package は「インストール済みパッケージ」と「利用者の init」の両方の性格を持つので、`-q` で止める。**独自の名前は作らない**。

### 5.2 `-q`・`--no-init-file`（必須）

**`-q` と `--no-init-file` を共通仕様の起動の引数とする**（同じ意味の 2 つの綴り）:

| 読む | `-q` のとき |
|---|---|
| built-in package | **読む**（同梱の機能。止めると基本のモードが使えない。Emacs も組み込みの Lisp は常に読む） |
| `custom.json` | **読まない**（Emacs の `custom-file` は init ファイルが読むので、`-q` では読まれない。設定項目の値は `custom.json` にあるので、止めないと切り分けにならない） |
| user package（`user-scripts-directory`） | **読まない**（`nem.packages()` には `status: "disabled"`・`reason: "-q で起動しているので読まない"` で出す。ファイル名だけ数え、**中身は読まない**） |
| `init.js` | **読まない** |
| `macros.json`・`history.json`・`compile-commands.json` | 読む（状態であって設定ではない。切り分けの邪魔にならない） |
| コマンドラインのファイル | 開く |

- **`-q` の起動では `custom.json` へ書かない**（`save-options`・`customize-save` は誤り `-q で起動しているので custom.json に保存しません`。文言は必須）。理由: 読まなかった `custom.json` を、既定値から作った中身で上書きしてしまうのを防ぐ。Emacs と同じ考え方: `-q`/`--no-init-file` で起動すると、customize は init ファイルへの保存を許さない（init ファイルにある他の設定を全部消してしまうため）。
- **`-q` は、すでに動いている実装へ引き渡さず、切り分け用の新しい起動として起こす**（切り分けの起動が既存の窓に吸われると意味が無い。引き渡しの有無が実装で違うなら、`-q` のときは引き渡さない）。
- コマンドラインの渡し方は**固有**（osdepend）。
- 検証用の起動（`NEM_SNAPSHOT`・台本の実行器）は、`-q` の有無によらず、利用者の状態の置き場と `user-scripts-directory` を読まない（files-state.md §1.1）。

### 5.3 `package-load-list`（必須）

Emacs の `package-load-list`（既定 `(all)`。`(foo nil)` で foo を止める）に当たる。**一部だけ止める**（`-q` は全部）。

- 設定項目 `package-load-list`（array・既定 `["all"]`）。要素は**文字列**: `"all"`（全部読む）・`"<名前>"`（その名前を読む）・`"!<名前>"`（その名前を読まない）。Emacs の `(foo nil)` を、JSON の文字列の配列に書き直した形（`!` は nem の書き方）。
- 判定: `"all"` が有れば、`"!<名前>"` に当たる物だけ除いて読む。`"all"` が無ければ、`"<名前>"` に当たる物だけ読む。`!` が両方に当たれば読まない。
- **user package にだけ効く**（built-in は常に読む。Emacs の組み込みの Lisp も常に有る）。名前はファイル名（拡張子なし）。
- 読まなかった物は `status: "disabled"`・`reason: "package-load-list に無い"`（`"all"` が無いとき）／`"package-load-list で除外されている"`（`!` のとき）。起動の知らせには出さない（§2.3）。
- **`.js.disabled` のようなファイル名の細工は採らない**。理由: 状態がファイルの名前に隠れ、`list-packages` に出ない。設定項目なら `customize` と `custom.json` で扱える。
- `custom.json` にだけ効く（§2.4）。

### 5.4 作らない物

- **`-Q`**: Emacs では `-q` に「site-start を読まない・起動の画面を出さない」が付く。nem には site-start も起動の画面も無いので、`-Q` は `-q` と同じになる。**同じ意味の名前を足さない**。
- **`--no-site-lisp`**（`-nsl`）: nem に site-lisp は無い。
- **`package-enable-at-startup`**: user package の自動の有効化を止めるのは `-q` と `package-load-list` で足りる。パッケージ管理（§8）が入るとき、入れる場所の分け方と一緒に決める。
- `--batch` など: 範囲外。

## 6. JS の API とコマンド

### 6.1 JS の API（js-api.md §3.12）

| 関数 | 戻り値 | 誤り |
|---|---|---|
| `packages()` | object[]（§3.2） | なし |
| `features()` | object（§4.5） | なし |
| `specVersion`（値） | string | – |

- 別名 `ne.*` も同じ。AD-5: **宣言と表示は JS、読み込みの記録は本体**（本体が、ファイルを読んだ結果〈`loaded`・`error` を含む〉を持ち、JS は問い合わせるだけ）。

### 6.2 `list-packages`・`describe-package`

Emacs と同名。`list-packages` と、その表示は**同梱の JS（built-in package の `packages.js`）として書く**（全実装で同じファイル。js-api.md §7.10）。ヘッダの最初の実例にもなる（`// Package-Requires: nem 0.1, package 1, mode 1.1`）。

- **`M-x list-packages`**: バッファ `*Packages*`（メジャーモード `package-menu-mode`。`special-mode` から導く＝読み取り専用）。
  - 先頭に 1 行（**必須**）: `nem <実装の版>（共通仕様 <仕様の版>）  built-in <n>・user <m>`（実装の版は `version` コマンドの答えの先頭 `nem 大.小.修正 (…)` から。取れなければ `nem`）。次の行に `user package の置き場: <user-scripts-directory を絶対パスにした物>（user-scripts-directory。無ければ作って *.js を置く）`（読むだけで、フォルダは作らない）。コアは、この置き場を返す問い合わせ `package-user-directory`（引数なし・戻り値は文字列）を持つ。
  - その後に列の見出しと、1 行 1 パッケージ。**列の順（必須）**: 名前・版（無ければ `-`）・状態（`loaded`・`skipped`・`error`・`disabled`）・由来（`built-in`・`user`）・説明（読んでいない物は `※ 理由` を足す）。**空白の数と見出しの飾りは推奨**。
  - 並びは名前の順（built-in と user を分けない。同名の 2 行は由来で見分け、両方を出す）。
  - **キー（必須。Emacs の `package-menu-mode-map` と同じ）**: `RET`・`?`（その行を `package-menu-describe-package`）・`r`（`revert-buffer`）。`g`（`revert-buffer`）・`q`（`quit-window`）は親の `special-mode` から受け継ぐ。**一覧の読み直しは `revert-buffer`** で、`package-menu-mode` が宣言する `revert`（JS の関数）が行う（下の `revert`）。`package-menu-refresh` は Emacs でも `revert-buffer` の旧名なので持たない。
  - Emacs の `i`・`d`・`x`・`U`（インストール・削除・実行・更新の印）は**予約**（§8）。コマンド `package-menu-mark-install`・`package-menu-mark-delete`・`package-menu-execute`・`package-menu-mark-upgrades` を**コアが `defineUnimplemented` で登録する**（登録簿は `implemented: false`・押すと `未実装: <コマンド名>`）。Emacs のその他のキー（`u`・`DEL`・チルダ・`w`・`b`・`h`・`H`・`(`・`/ …` の絞り込み）は、パッケージ管理と一覧の絞り込みが範囲外なので割り当てない（予約。作るときは Emacs のとおり）。
  - UI だけで中身（パッケージの管理）は無いので、UI ファーストの順で**最初に作れる**（§9 の段階 1）。
- **`revert`（モードの宣言。機能 `mode` 1.1）**: `defineMajorMode` の宣言に、JS の関数 `revert`（引数はバッファの名前。Emacs の `revert-buffer-function`）を書ける（js-api.md §3.4）。`revert-buffer` は、バッファが自分の読み直し（Dired・`*compilation*` など）を持たなければ、モードの列（子→親）の最初の `revert` を呼ぶ。`indent`・`preview` と同じ親子の引き方。互換を保つ追加なので機能 `mode` の版を 1.0 から 1.1 に上げる（§4.3）。`packages.js` は `mode 1.1` を要る（`revert` の無い古い実装では読まずに理由を出す）。
- **`M-x describe-package {name}`**（`C-h P` に当たるキーは `<f1> P`。引数 `name` は省略できず、対話では補完つきで尋ねる）。**コアが持つ**: 名前の確認・補完つきの問い・知らない名前の誤り `describe-package: 知らないパッケージ: <名前>`（文言は必須）。**表示は JS の `package-describe`**（引数 `args.name`。JS が定義したコマンドの引数は `args` 1 つだけで、対話で尋ねる道が無いため、このように分ける。AD-5: 宣言と表示は JS・名前の確認と問いはコア）。`*Help*` に、`パッケージ <名前>（<由来>・<状態>）`・版・説明・ファイル・状態・理由・要求（満たしているかを `✓`・`✗` で）・Keywords・URL・Author・注記を出す（項目と順は必須・空白と見出しの飾りは推奨）。同名が 2 つあれば両方を続けて出す。`describe-package` の外の口の許可は既定（write）。

Emacs での位置づけ: `M-x list-packages` は「パッケージメニューを開く」。メニューの状態の語は `available`・`installed`・`built-in`・`obsolete`、行で `?`・`RET` が `package-menu-describe-package`（`C-h P` の `describe-package` に似る）、`i`・`d`・`x`・`U` が印と実行。`package-menu-mode-map` の親は `tabulated-list-mode-map`（さらに親が `special-mode-map`）で、`package-menu-mode` は `revert-buffer-function` を設定する。

### 6.3 `M-x version` はいまのまま（推奨）

`M-x version` は**実装本体の版**だけを出す（features.md §22）。built-in package の数や版は出さない。理由: Emacs の `emacs-version` も本体だけで、パッケージの版は `list-packages` が出す。実装本体の版（§7）とパッケージの版を混ぜると、「JS だけ直したのに版が変わらない」ことの意味が見えなくなる。`list-packages` の先頭の 1 行が、`M-x version` の内容を含めて両方を出す。

## 7. 分離設計（必須）

**配る単位・版・更新の方法を分ける**。

### 7.1 層と、それぞれの版・更新の方法

| # | 層 | 何 | 版 | 変えたとき何をするか | 版を上げる条件 |
|---|---|---|---|---|---|
| ① | **実装本体（コア）** | ネイティブのコード。窓・描画・OS・コマンド・`nem.*` の本体 | `大.小.修正` + 準拠仕様の版 + commit + ビルド日時（features.md §22） | **作り直して配る**（配り方は**固有**） | **コアを変えたとき**だけ修正番号を上げる。JS だけの変更では上げない |
| ② | **共通仕様の版** | `大.小.改訂`（正は `docs/spec/VERSION`）。同じ番号＝同じ仕様 | `nem.specVersion`・`M-x version` の `(spec <仕様の版>, ...)`・`nem-mcp` の `serverInfo.version`・`registry.json` の `specVersion` | 仕様書と台本の変更。同期の区切りで改訂番号を上げる | 仕様を他実装へ同期する区切りで改訂番号を +1。`大.小` が上がったら改訂は 0 に戻す（README.md） |
| ③ | **機能の版** | API のまとまり（§4.4）の `大.小` | `nem.features()` | 仕様書（js-api.md）の変更とコアの変更 | §4.3 の条件（互換を保つ追加は小・壊す変更は大）。**共通仕様の一部**で、全実装で同じ番号 |
| ④ | **built-in package** | 同梱の JS。実装間で共通の物は**共通のファイルを 1 バイトも変えずに使う**。実装だけの物はその実装の資源に置く | 各ファイルの `Version:`（ヘッダ無しは「不明」） | JS を直し、**ファイルを置き換えて配る**（配り方は**固有**。再ビルドは要らない実装もあれば、署名した配布物の更新になる実装もある） | そのファイルの `Version:`（書いてあるなら）。**実装本体の版は上げない** |
| ⑤ | **user package** | `user-scripts-directory` の JS（利用者が置く・配られた物） | 各ファイルの `Version:` | **ファイルをコピーする**だけ（実装・署名・ビルドに触れない） | そのファイルの `Version:` |
| ⑥ | **設定・状態** | `init.js`・`custom.json`・状態の置き場の状態 | なし（`init.js` は利用者の物） | 利用者が書く | — |

**決まり**:

1. **JS の追加・更新だけでは、実装本体を作り直さず、実装本体の版（修正番号）も上げない。** 配るのはファイルのコピー。版を見ても「コアが変わったのか」が分かるようにする（必須）。
2. **実装本体の版を上げるのは、コアを変えたときだけ。**（必須）
3. **built-in package の版は各ファイルの `Version:`** で持つ。「どの built-in がどの版か」は `list-packages` で分かる。
4. built-in package が **機能の版（③）の機能を要求するなら、ヘッダで宣言する**（④の更新が古い実装に先に届いても、読み込まずに理由が出るだけで、壊れない）。
5. **実装間で共通の built-in は 1 つの正のファイルを持ち、各実装はそのファイルを 1 バイトも変えずに使う**（書き換え・パッチ・差し替えをしない。差が出たら直すのは実装の側）。実装だけの built-in を他の実装が採るときも、同じファイルを置く（バイトを変えない）。
6. 配る単位は**ファイル**。実装本体の中に JS を埋め込まない。

### 7.2 どの変更で何が動くか（早見表）

| 変更した物 | 再ビルド | 修正番号 | 利用者への届け方 |
|---|---|---|---|
| コア | する | **上げる** | 実装本体を置き換える |
| 実装だけの built-in の JS | しない | 上げない（そのファイルの `Version:` を上げる） | 配布物の `scripts` のファイルを写す（固有） |
| 共通の built-in の JS | しない（または配布物の更新） | 上げない | 同上 |
| user package | しない | — | `<状態の置き場>/scripts/` にコピーする |
| 機能の版（API が増えた） | する（コアが変わる） | 上げる | 機能の版も上げる（§4.3） |
| 共通仕様の版（大.小） | — | 0 に戻す（features.md §22） | 追跡表で項目を決めてから |
| 共通仕様の版（改訂） | コアが変わればする | コアが変われば上げる | `docs/spec/VERSION` を同期し、追従後に実装の準拠仕様版を揃える |

### 7.3 `M-x version` と一覧の見せ方

§6.3 のとおり。実装本体（①）の版は `M-x version`、パッケージ（④⑤）の版は `list-packages`、機能（③）の版は `nem.features()`。

## 8. パッケージ管理（範囲外・予約）

Emacs の `package.el` には次の物がある:

| Emacs の物 | 内容 |
|---|---|
| `package-archives` | 取りに行く配布元の一覧。既定は GNU ELPA と NonGNU ELPA |
| `package-install`・`package-refresh-contents` | 一覧を取り、ダウンロードして入れる（依存も） |
| `package-user-dir` | 入れる場所。既定は `elpa/<名前>-<版>/` |
| `package-check-signature` | 署名の検証（`allow-unsigned`・`t`・`all`）。「有効な署名はパッケージが悪意を持たない保証ではない」と書かれている |
| `package-upgrade`・`package-upgrade-all` | 更新（組み込みパッケージは対象外） |
| 削除 | パッケージメニューから（`package-user-dir` の物だけ） |
| 自動の有効化 | `package-activate-all`。early init の後・init の前（`package-enable-at-startup`・`package-quickstart`・`package-load-list`）。`-q` では行わない |

### 8.1 範囲外（理由）

**ダウンロードして実行する形になる**ので、信頼と署名の方針が先。nem は秘密（API キーなどの資格情報）を持ち、JS が `nem.call("shell-command")` で外へ何でも出せる（js-api.md §3.11）ので、取ってきた JS は `init.js` と同じ力を持つ。署名の仕組み（Emacs は GnuPG の分離署名。標準の部品だけに頼る原則と合わない実装がある）・配布元の信頼・版の固定を決めてから作る。

### 8.2 予約する名前と置き場

- コマンド・設定項目は **Emacs と同名**で予約する: `package-archives`・`package-install`・`package-refresh-contents`・`package-upgrade`・`package-upgrade-all`・`package-delete`・`package-check-signature`・`package-user-dir`・`package-enable-at-startup`・`package-quickstart`（宣言しない・作らない。名前を他の用途に使わない）。
- **置き場（推奨）**: 管理される物は **`<状態の置き場>/packages/<名前>-<版>/`**（`package-user-dir`）に分け、**手で置く `scripts/` と混ぜない**。理由: `package-upgrade`・`package-delete` が、利用者が手で置いたファイルに触れないため（Emacs でも delete は `package-user-dir` の物だけ）。起動の順は built-in → **`package-user-dir`** → **`user-scripts-directory`** → `init.js`（手で置いた物が管理された物を上書きできる）。
- 複数ファイルのパッケージ（`<名前>-<版>/` に複数の `.js` と `nem-pkg.json`）は、管理が入るときに足す。ヘッダは**1 ファイルの規約のまま**で互換を保つ。

## 9. 範囲外・後の段階

- 複数ファイルのパッケージ・下位のフォルダ・パッケージ同士の依存（読み込みの順の解決）・`Provides:`（user package が提供する feature）・`Package-Version`・`Homepage`（**未実装**。必要になったら足す。足すまで、ヘッダの未知の鍵は無視される）。
- `describe-package nem`（疑似パッケージの表示）は無い（`nem.features()` で足りる）。
- パッケージ管理（§8）・署名・`package-user-dir`（**未実装**。信頼の方針の後）。
- UI ファーストの段階: ① 置き場・起動の順・`-q`・`nem.packages()`（名前・ファイル・由来・状態）・`list-packages`・`describe-package`（中身が無い項目は「未実装」） → ② ヘッダの読み取り・`Package-Requires`・`nem.features()`・`nem.specVersion`・満たさないときの `skipped` と知らせ → ③ `package-load-list`・`-q` の保存の抑止・台本・`describe-package` の詳細。

## 10. 安全（必須の規則）

- **user package は `init.js` と同じ信頼の水準**（サンドボックスなし・利用者が置いた物は利用者の責任）。`nem.call("shell-command")`・`nem.generate`（`js-generate` がオンなら）が使える。js-api.md の「JS は利用者のコード」と同じ前提。
- **切り分けは `-q`（§5）**。何を読んだかは `list-packages` に出る（ファイルのパスつき）。**他人の JS・AI が書いた JS を `scripts` に置く**のは `init.js` に貼るのと同じ危険なので、置く前に中身を読む（書き手への注意）。
- **取ってくる（パッケージ管理）は、署名の方針が決まるまで作らない**（§8.1）。
- `scripts` の中のファイルは**起動のたびに自動で走る**ので、AI の `write-file`（`remote-allow-write` で許した範囲）でここに書けば、次の起動で走る。**`init.js` に書ける（すでに同じ）のと変わらない**が、AI に使わせる範囲を決める利用者への注意として js-api.md・ai.md に 1 行置く。

## 11. 他の章との分担

| 章 | この章と関わる所 |
|---|---|
| files-state.md | §1.1 の置き場の表の `scripts/`（読むだけで作らない）・§1.2 の中身の一覧の `scripts/*.js`・§1.3 の読み込みの順と知らせ（この章 §2.2・§2.3・§5.2 が完全版） |
| options-modes.md | 設定項目 `user-scripts-directory`・`package-load-list`（群 `package`。§2.4・§5.3）・`package-menu-mode` の宣言・`revert-buffer` の解決（§6.2 の `revert`） |
| js-api.md | §3.12 `packages`・`features`・`specVersion`・§3.4 `defineMajorMode` の `revert`・§4 の関数の一覧・§5 の読み込みの順・§7.10 `packages.js` |
| commands.md | §11.6 `list-packages`・`describe-package`・`package-menu-mode` と起動の引数 `-q`・`--no-init-file`（§5.2） |
| conformance.md | §2 の実行器への追加 `setup.home`・`setup.args`（§12.1）と台本 `26-packages`（§12.2） |
| features.md §22 | `version`（実装本体の版の表記。§6.3・§7） |
| README.md | 共通仕様の版（`nem.specVersion`）と変更の記録 |

重複する規範（読み込みの順・`-q`・ヘッダ・`nem.packages`・`nem.features`・`specVersion` など）は、この章が**完全版**。他の章は要点と、この章への参照を置く。食い違ったらこの章が正。

## 12. 台本で確かめる内容

台本 `26-packages`（conformance/26-packages.json）。

### 12.1 実行器への追加（conformance.md §2）

- **`setup.home`**: 値は `setup.files` と同じ形（`{"scripts/a.js": "…", "custom.json": "…", "init.js": "…"}`）。**偽の状態の置き場**を一時ディレクトリの外に作り、そこへ置く。実行器が、台本の間だけその置き場を状態の置き場として**起動時の読み込みの順（§2.2）のとおり**に読む。指定が無ければ今まで通り何も読まない（隔離）。状態の置き場を差し替える口は**固有**（osdepend）。
- **`setup.args`**: 起動の引数（`["-q"]`）。
- どちらも**台本の始まりで 1 回**。段は今のまま（`call`・`keys`・`readFile`・`remote`）。結果は `{"call": "eval-expression", "args": {"code": "JSON.stringify(nem.packages().map(p=>[p.name,p.status,p.version]))"}, "expect": …}` と `{"call": "current-message"}`（起動の知らせ）で読む。

### 12.2 台本に入れるもの

| # | 確かめること |
|---|---|
| 1 | **読み込みの順**: `setup.home` に `scripts/b.js`・`scripts/a.js`・`init.js`。各 JS が `globalThis.ORDER.push("a")` する。built-in → `a` → `b` → `init` の順。名前の順（バイトの順）で、`init.js` が最後 |
| 2 | **同名**: built-in と同じ名前の user の JS。両方走り、後（user）の定義が勝つ。`nem.packages()` に 2 行（`origin` が違う） |
| 3 | **ヘッダの読み取り**: `Version`・`Package-Requires`・`Keywords`・`URL`・続きの行・大小の違う鍵・知らない鍵・同じ鍵の 2 回目。`nem.packages()` の各鍵が表（§3.2）のとおり。ヘッダ無し・1 行目だけ・`Version` が壊れている（版 null で読む・注記）・`Package-Requires` が壊れている（読まず `skipped`・理由の文言） |
| 4 | **要求を満たさないと読まない**: `nem 99`・`generate 1`（満たす）・`generate 1.9`（足りない）・`generate 2`（大版が違う）・`nosuch 1`（知らない）。**読まない物の本文は評価されない**（`globalThis.X` が立たない）。`reason` の文言（§4.6）。起動の知らせ（§2.3。`current-message`） |
| 5 | **`nem.features()`・`nem.specVersion`**: §4.4 の表のキーを持つ。値が `"大.小"`（`specVersion` は `"大.小.改訂"`）。`specVersion` を書き換えても変わらない。呼ぶたびに別のオブジェクト |
| 6 | **`-q`**（`setup.args: ["-q"]`）: `init.js`・`custom.json`・`scripts` が走らない／読まれない（`ORDER` が built-in だけ）。`nem.packages()` に user が `disabled`・理由。`save-options` が誤り（§5.2。台本は「誤りになる」まで） |
| 7 | **`package-load-list`**（`custom.json` に `["all","!b"]` と `["a"]`）: 読む／読まない。理由の文言。built-in は影響を受けない |
| 8 | **ファイルの扱い**: 下位のフォルダの `*.js` は読まない。`.#a.js`・`#a.js`・`a.js` の末尾にチルダが付いた名前・`a.txt` は読まない。`scripts` が無いのは誤りにならない。誤りのある JS は他を止めない（`JS の読み込みで誤り: <ファイル名>: …`） |
| 9 | **`list-packages`・`describe-package`**: `*Packages*` のモード名と列の順、`describe-package` の誤りの文言（知らないパッケージ）。文言の書式（空白の数）は台本に入れない |

台本に**入れない**もの: 実際の状態の置き場・OS ごとのパスの区切り・`*Packages*` の空白の数・`-Q`（作らない）・ダウンロード（§8）。
