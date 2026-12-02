# 共通仕様（決定）: ユーザーの JS の置き場・パッケージ・機能の版（`user-scripts-directory`）

> **共通仕様へ移した（2026-12-03）。** この文書の規範は、OS ニュートラルに書き直して共通仕様 `external/nem.mac/docs/spec/packages.md` に入れた。以後の正は共通仕様で、ここは nem.win の決定の経緯・実装の足がかりの記録（規範ではない）。節番号は共通仕様の章と同じではない。OS の差分は `docs/osdepend/` にある。

**置き場の名前（利用者の決定 2026-12-03・#52）: `modes` を撤廃し `scripts` に一本化した。** 利用者の言葉: 「同じ種類のものを入れるのにmodesとscriptsが両方あるのはおかしい」。built-in は実行ファイルの隣の `nem-resources\scripts\`（旧 `nem-resources\modes\`）、user は `~/.nem/scripts/`。nem.win は実装した（起動版 0.1.9）。**nem.mac も `Resources/modes/` を `Resources/scripts/` に改める（決定済みの必須の同期項目。[spec-sync.md S-79](spec-sync.md#s-79)）。**

状態: **決定済み。nem.win は実装済み（起動版 0.1.8・段階 1〜3。§13.4）。nem.mac は未反映（未実装）で、Mac も同じにする**。§14 の判断の点は利用者が全部「推奨のとおり」と決めた（2026-12-02）。`external/nem.mac` は書き換えていない。追跡表は S-71〜S-78（[spec-sync.md](spec-sync.md)）。課題は [#51](https://github.com/ShinichiOkas/nem.win/issues/51)。

利用者の依頼（2026-12-02）: JS を、実行ファイルとは別に配る道が無い（#51）。「GNU emacs の install 仕様がどうなっているか調べて」「実装する前に仕様を提示して」。仕様案 A〜F に利用者が答えた内容（置き場は `~/.nem/scripts/`・依存と版・用語は Emacs 文化に揃える・`-q`・分離設計を spec に書く・パッケージ管理は Emacs にあるものを調べる）を、この文書に反映した。

この文書は、nem.mac の担当が共通仕様の章（`docs/spec/files-state.md`・`options-modes.md`・`js-api.md`・`commands.md`・`conformance.md`）へ**そのまま取り込める**ように書いた。規範の語（必須・推奨・固有・現状・未実装・未決）は js-api.md の冒頭と同じ。コードは書いていない。

## 0. 要約

- 利用者の JS の置き場を **`~/.nem/scripts/`**（Windows は `%USERPROFILE%\.nem\scripts\`）に決める。設定項目 `user-scripts-directory`。`*.js` を名前順に読む。起動の順は「既定値 → `custom.json` → built-in package → **user package** → `init.js` → コマンドラインのファイル」。
- **用語を GNU Emacs に揃えて統一する**: library（読まれる JS ファイル）・package（版・依存を持つ配る単位。v1 は 1 ファイル = 1 パッケージ）・built-in package（同梱）・user package（`user-scripts-directory`）・feature（API のまとまり）。`extension`・`user-mode`の呼び名は使わない。置き場の名前も `scripts` の 1 つだけで、`modes` は無い（§2）。
- パッケージは先頭の `//` コメントに **Emacs のヘッダ**（`Version:`・`Package-Requires:`・`Keywords:`・`URL:`）を書ける。無くても有効（§4）。
- **必要な機能は版つきで宣言する**。`nem`（共通仕様の版）と**機能ごとの版**（`generate 1` のように）。`nem.features()`・`nem.specVersion` を足す。満たさないパッケージは**読まず**、`list-packages` に理由を出す（§5）。
- **無効化は Emacs の `-q`（`--no-init-file`）**。nem には今 `-q` が無いので足す。`init.js`・`custom.json`・user package を読まない。一部だけ止めるのは設定項目 `package-load-list`（§6）。
- 一覧は `M-x list-packages`、詳細は `M-x describe-package`。JS の `nem.packages()` が元（§7）。
- **分離設計（§8）**: 実行ファイル・共通仕様・機能・built-in package・user package・設定を、版と更新の方法を分けて表にする。**JS の追加・更新だけでは実行ファイルを作り直さず、実行ファイルの版（修正番号）も上げない。** [spec-versioning.md](spec-versioning.md) に書き足した。
- Emacs の package.el に当たる**パッケージ管理（`package-install`・`package-archives`・署名の検証）は v1 の範囲外**。ダウンロードして実行する形になるので、信頼と署名の方針が先（§9）。用語・名前だけ予約する。
- 大きさ: nem.win・nem.mac とも**中**。段階は §13。

## 1. 動機: JS を配る道が無い

| 今ある物 | できないこと | 根拠 |
|---|---|---|
| 同梱の JS（nem.win は `nem-resources\scripts\*.js`・Mac は `Resources/modes/`〔`Resources/scripts/` に改める。S-79〕）を名前順に読む | 利用者は足せない（Mac は署名したアプリの中。Win は配布物のフォルダへの書き込みになる） | [js-api §5](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md)・[files-state §1.3](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md) |
| `~/.nem/init.js` と `load-file` | 1 本の手書きのファイルと、手で 1 つずつ読む道だけ。配られた JS を置いて使う道が無い | 同上 |
| `typeof nem.generate` のような実行時の確かめ | 引数・戻り値の違い（版）が区別できない。読んでから分かる | `doctor.js` は実行時に確かめて、無ければ表示するだけ |
| 実行ファイルの版の修正番号 | JS を足しただけでも上げていた（0.1.5 `tetris`・0.1.7 `doctor`）。技術的な必要は無い | [spec-versioning.md](spec-versioning.md) |

足りないのは ① 利用者の JS の置き場 ② 必要な機能と版を**読む前に**確かめる宣言 ③ 一覧と理由の画面 ④ 無効化の道（切り分け）⑤ 配る単位と実行ファイルの分離の決まり。

## 2. 用語（Emacs の用語 ⇔ nem の用語）

利用者の指示（2026-12-02）: 「できるだけ用語は emacs 文化に沿いたい」「呼び方をちゃんと整理して統一」。**この表を共通仕様の用語にする**。既存の文書・追跡表・issue の「拡張」「extension」「user-mode」は、この表に直した（直した所は §15.3）。

| Emacs | nem | 意味・違い |
|---|---|---|
| library | **library** | `load` で読まれる 1 つのファイル。nem では `.js`。`load-file` で読むのも library |
| package | **package** | 版・依存・説明のヘッダを持つ、配る単位。**v1 は 1 ファイル = 1 パッケージ**（Emacs の single-file package。[elisp: Simple Packages](https://www.gnu.org/software/emacs/manual/html_node/elisp/Simple-Packages.html)）。複数ファイルのパッケージは後回し（§13） |
| built-in package | **built-in package** | 同梱の物。Emacs の `built-in`（`list-packages` の状態の語）に倣う。nem では配布先の `nem-resources\scripts\*.js`（リポジトリでは nem.win だけの物は `resources\scripts\`、nem.mac 由来の物は nem.mac の `Resources/modes/*.js`）。**ディレクトリ名は user package と同じ `scripts` に一本化する**（利用者の決定 2026-12-03。nem.mac も `Resources/scripts/` に改める。S-79。§14 の 9） |
| installed package | **user package** | `user-scripts-directory` の物。Emacs では `package-user-dir`（`~/.emacs.d/elpa/`）の物が installed。nem では**手で置いたファイル**が user package（Emacs の `user-lisp-directory` の物は厳密には library で package ではないが、nem はヘッダを読むので package と呼ぶ。**Emacs とのずれ**） |
| feature（`provide`・`featurep`） | **feature** | API のまとまり（例 `generate`）。版を持つ（§5）。Emacs では library が自分で `provide` する名前。nem では**本体が持つ**物だけ（v1。user package が feature を提供する道は無い） |
| `user-lisp-directory` | **`user-scripts-directory`** | 利用者が自分の JS を置く場所。Emacs は言語名で `user-lisp` なので `user-js` も候補だが、利用者が `scripts` と決めた（2026-12-02） |
| `load-path` | なし | nem の library は `user-scripts-directory` の 1 つだけ（検索の道を持たない。他の場所は `load-file`） |
| `package-user-dir` | （将来）`package-user-dir` | パッケージ管理が入れる場所（§9）。v1 は作らない |
| init file | `init.js`（`~/.nem/init.js`） | いまのまま |
| early init file | なし | 近い物は `custom.json` と、そこにだけ書ける設定項目 `user-scripts-directory`・`package-load-list`（§3.4） |
| `-q`・`--no-init-file` | **`-q`・`--no-init-file`** | 設定を読まずに起動する。**新しく足す**（§6） |
| `package-load-list` | **`package-load-list`** | どの user package を読むか。**新しく足す**（§6） |
| `list-packages`・`describe-package`（`C-h P`）・`package-menu-mode` | 同名 | §7 |
| `emacs`（`Package-Requires` の疑似パッケージ） | `nem` | 共通仕様の版を指す疑似の名前（§5） |
| `emacs-version` | `version`（既存・S-66） | 実行ファイルの版。パッケージの版は含めない（§8.3） |
| `package-archives`・`package-install`・`package-upgrade`・`package-delete`・`package-check-signature` | 同名（**予約**。v1 は作らない） | §9 |
| `-Q`・`--no-site-lisp` | 作らない | nem には site-lisp も起動の画面も無く、`-Q` は `-q` と同じになる（§6.4） |

## 3. 置き場と起動の順

### 3.1 置き場（必須）

- **`~/.nem/scripts/`**（Windows は `%USERPROFILE%\.nem\scripts\`）。設定項目 **`user-scripts-directory`**（string・既定 `"~/.nem/scripts"`・群 `package`）。変えたら nem を起動し直す。`~` で始まる・絶対のパスを使う。相対パスは `~/.nem` からの相対。Windows でも区切りは `/` を書けて、`\` も受ける（platform.md の W-10 と同じ扱い）。
- **ディレクトリが無ければ作らない**（読むだけ。無いのは誤りではない。files-state §1.1 の「書くとき作る」は読む側に当てない）。
- 対象は**直下の `*.js` だけ**。下位のフォルダは v1 の対象外（§13）。名前が `.`・`#`・`~` で始まるファイル（エディタの一時ファイル `.#foo.js`・`#foo.js` など）は飛ばす。
- 並べ方は built-in package と同じ**ファイル名の順（バイトの順）**。
- 文字コードは UTF-8（BOM があれば外す。js-api §5 の「BOM の扱いは未決 W-20」と同じ）。読めなければ黙って飛ばす（同梱と同じ）。
- **Emacs の根拠**: User Lisp ディレクトリ（`~/.emacs.d/user-lisp/` か `~/.config/emacs/user-lisp/`・変数 `user-lisp-directory`）。「存在すれば init より前に処理される」「パッケージのインストールより単純な仕組み」と説明されている（[User Lisp Directory](https://www.gnu.org/software/emacs/manual/html_node/emacs/User-Lisp-Directory.html)）。利用者ごとの `site-lisp` は既定に無く、自分のライブラリは init で `(add-to-list 'load-path "…")` が慣習（[Lisp Libraries](https://www.gnu.org/software/emacs/manual/html_node/emacs/Lisp-Libraries.html)）。nem の `scripts` は前者に当たる。

### 3.2 起動の順（files-state §1.3・js-api §5 の置き換え。必須）

1. （Mac のみ）旧い `~/.ne` からの引き継ぎ
2. `macros.json`・`history.json`・`compile-commands.json`
3. `custom.json`（`-q` では読まない・§6）
4. **built-in package**（同梱の `scripts`〔`nem-resources\scripts`〕の `*.js` を名前順）
5. **user package**（`user-scripts-directory` の `*.js` を名前順。`package-load-list` で選ぶ。`-q` では読まない）　← **新しい段**
6. `init.js`（`-q` では読まない）
7. 外の口（`nem.sock`）を開く
8. コマンドラインで渡されたファイルを開く

- **同名のファイルは両方を読み**、後に読んだ定義が前を上書きする（built-in の `foo.js` と user の `foo.js` があれば、built-in → user の順で両方走る。同名のモード・コマンド・組・キーは後が勝つ。js-api §5 の 5 の「同梱の定義の後なので上書きできる」と同じ）。パッケージの名前は衝突するので、`nem.packages()` には**両方が別の行**で出る（`origin` が違う）。
- **`init.js` の前に処理する理由**: Emacs の User Lisp ディレクトリも「init より前」であり、パッケージの自動有効化も init の前（[Startup Summary](https://www.gnu.org/software/emacs/manual/html_node/elisp/Startup-Summary.html) の手順 8 が手順 14 の init の前）。`init.js` が user package の定義を上書き・調整できる。逆順にすると、配られた JS が利用者の `init.js` の設定を上書きしてしまう。
- 1 つの誤りで後を止めない（files-state §1.3 の既存の規則）。誤りの文言は既存のまま **`JS の読み込みで誤り: <ファイル名>: <誤り>`**（ファイル名は `scripts` の中でも名前だけ）。

### 3.3 起動の知らせ（必須）

読み込まなかったパッケージ（§5.6）は、files-state §1.3 の知らせの 3 と 4 の間に項目を足す:

3'. `パッケージを読み込まなかった: <名前>（<理由>）, <名前>（<理由>）`

`-q` や `package-load-list` で意図して読まなかった物は知らせに出さない（`list-packages` にだけ出る）。

### 3.4 設定項目（コアの宣言・必須）

| 名前 | 型 | 既定 | 範囲 | 群 | 説明 |
|---|---|---|---|---|---|
| `user-scripts-directory` | string | `"~/.nem/scripts"` | global | package | 利用者の JS（user package）を置く場所（変えたら起動し直す） |
| `package-load-list` | array | `["all"]` | global | package | 読む user package（§6.3。変えたら起動し直す） |

**この 2 つは user package・`init.js` より前に要る**ので、実際に効くのは `custom.json`（と `-q` の有無）だけ（`init.js` や `set-option` で変えても、その起動では効かず、次の起動から効く）。Emacs の early init file が `package-load-list` を読む前に設定できる場所であるのに近い（[Startup Summary](https://www.gnu.org/software/emacs/manual/html_node/elisp/Startup-Summary.html) の手順 7）。`describe-option` の説明に「次の起動から効く」と書く。コアが読むので、コアの宣言（AD-5: 起動の読み込みはコア）。

## 4. パッケージのヘッダ

### 4.1 形（必須）

Emacs の単一ファイルのパッケージの規約（[Simple Packages](https://www.gnu.org/software/emacs/manual/html_node/elisp/Simple-Packages.html)）に倣い、**ファイル先頭の連続する `//` の行**に書く。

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
2. **1 行目** `// <名前> --- <短い説明>`（` --- ` は半角の空白に挟まれた 3 つのハイフン）。説明が `list-packages` の説明の欄になる。**名前は飾り**で、パッケージの名前は**ファイル名（拡張子を除く）**で決まる（Emacs はファイル名と合わせる規約。nem は食い違っても誤りにせず、`describe-package` に注記する）。1 行目がこの形でなければ説明は無い。
3. **`// Key: value`**（鍵の大小は区別しない・`//` と鍵の間は空白 1 つ）。知っている鍵は下の表。知らない鍵・ほかの行は無視する。
4. **続きの行**: `//` の後に空白が 3 つ以上で始まる行は、直前の鍵の値の続き（空白を 1 つに詰めてつなぐ。Emacs の `;;   ` の続きの行に倣う）。
5. ヘッダの範囲に知っている鍵が 1 つも無く、1 行目も `---` の形でなければ**ヘッダ無し**。**ヘッダ無しの JS も有効**: 名前はファイル名・版は無し（`null`）・要求は無し。

| 鍵 | 値 | 意味・Emacs との違い |
|---|---|---|
| `Version` | `1`・`1.2`・`1.2.3`（数字と `.` だけ） | パッケージの版。形が違えば版は `null` とし、`describe-package` に注記して**読み込みは続ける**。Emacs の `Package-Version` は作らない |
| `Package-Requires` | `名前 版, 名前 版`（カンマ区切り） | 必要な機能と版（§5）。Emacs は Lisp の組 `((emacs "27.1"))`。**Lisp の書き方を JS に持ち込まない**ので、カンマ区切りにした。形が違えば**そのパッケージは読まない**（要求を確かめられないまま走らせない）。理由は `Package-Requires の形が読めない: <抜粋>` |
| `Keywords` | カンマ区切りの語 | `list-packages` の絞り込みなどのため |
| `URL` | 1 つの URL | 配布元（参考。nem は取りに行かない） |
| `Author`・`Maintainer` | 文 | 表示するだけ |

- 値は文字列。**コメントだけなので、古い nem・nem.mac の古い版では無視され、動作は何も変わらない**（後方互換）。
- 同梱の `doctor.js`・`tetris.js`・nem.mac と共通の built-in の JS（nem.mac の `Resources/modes`、`scripts` に改める）は**この決定でバイトを変えない**（ヘッダ無しの JS として有効）。ヘッダを足すのは後の別の変更（足すなら nem.mac と同じファイルを 1 バイトも違えない）。`doctor.js` が `generate 1` を要求する宣言を足すのは、その後でよい。

### 4.2 `nem.packages()` に出る形（必須）

```js
nem.packages()
// → [{name: "doctor", file: "<配布先>/nem-resources/scripts/doctor.js", origin: "built-in", version: "1.0",
//     description: "LLM とチャットする", requires: [{name: "nem", version: "0.1"}, {name: "generate", version: "1"}],
//     keywords: ["ai", "chat"], url: null, author: "Claude Code", status: "loaded", reason: null}, …]
```

| 鍵 | 型 | 意味 |
|---|---|---|
| `name` | string | ファイル名（`.js` を除く） |
| `file` | string | 絶対パス（`/` 区切り） |
| `origin` | `"built-in"`・`"user"` | 同梱／`user-scripts-directory` |
| `version` | string \| null | `Version`。無ければ null（版は不明） |
| `description` | string \| null | 1 行目の説明 |
| `requires` | array | `[{name, version}]`（`version` は書かれた文字列のまま）。無ければ `[]` |
| `keywords` | string[] | 無ければ `[]` |
| `url`・`author` | string \| null | |
| `status` | string | `"loaded"`（読んだ）・`"skipped"`（要求を満たさず読まなかった）・`"error"`（読んだが評価が誤りになった）・`"disabled"`（`-q`・`package-load-list` で意図して読まなかった） |
| `reason` | string \| null | `skipped`・`error`・`disabled` の理由の文 |

並びは**読んだ順**（built-in → user。それぞれ名前順）。`reason` の文言は §5.6・§6 で定める。JS は値を読むだけ（`defineCommand` の `list-packages` が整形）。

## 5. 必要な機能と版（利用者の指摘 B）

### 5.1 なぜ版が要るか

利用者の指摘: 「`if` があっても引数が違うとかいろいろある」。`typeof nem.generate` のような有無の確かめでは、**引数の鍵・戻り値・動きの違い**が区別できない。しかも**共通仕様の版（0.1・0.2）だけでは足りない**: 仕様の版 0.2 は中身が未確定（[spec-versioning.md](spec-versioning.md)）で、nem.win は `nem.generate` を実装済みでも仕様の版は **0.1 のまま**。仕様の版だけを要求の単位にすると、`doctor.js` は読めなくなる。そこで **機能ごとの版**を持つ。

### 5.2 要求の名前は 2 種類

| 名前 | 意味 | 版 |
|---|---|---|
| `nem` | 共通仕様の版（Emacs の `emacs`。疑似パッケージ） | `大.小`（[spec-versioning.md](spec-versioning.md)。nem.mac と同じ番号＝同じ仕様）。**その版以上**で満たす |
| 機能名（例 `generate`） | その機能（API のまとまり）の版 | `大.小`。**大版が同じで、小版がその版以上**で満たす（§5.3） |

書き方: `// Package-Requires: nem 0.1, generate 1`（`generate 1` は `generate 1.0` の略。版の欠けた桁は 0 とみなす）。

### 5.3 機能の版（必須）

- **機能の版は共通仕様の一部**（`nem.features()` は nem.mac も同じ番号を返す）。js-api §4 の関数の一覧に「機能」の列を足し、機能ごとに現在の版を書く。
- **大.小の上げ方**:
  - **小版を上げる（互換を保つ追加）**: 関数を足す・省略できる鍵を足す・受け付ける値を足す・戻り値に鍵を足す・列挙の値を足す（書き手は知らない値を「その他」として扱う）。
  - **大版を上げる（互換を壊す変更）**: 鍵の名前・型・意味を変える・関数を消す・戻り値の形を変える・誤りにならなかった呼び方を誤りにする（逆も。誤りになっていた物を許すのは小版）・既定の動きを変える。上げたら小版は 0 に戻す。
- **要求の判定が「大版が同じ」である理由**: 大版が上がるのは互換の壊れる変更。`generate 1` を要求するパッケージが、`generate 2.0` の nem で走って壊れるのを防ぐ。nem（共通仕様）は Emacs の `emacs` と同じく「以上」にした: 仕様の版は 1.0 まで中身が増える方向だけで動く（1.0 の時期は利用者が決める）。**§14 の U-1（決定）**。
- **例**: `nem.generate` の `request` の鍵 `temperature` を足す → `generate 1.1`（小版。`generate 1` を要求した JS はそのまま動く）。`maxTokens` を `maxOutputTokens` に改名する・`messages[].content` を配列にする・`stopReason` の `"end"` を `"stop"` に変える → `generate 2.0`。

### 5.4 本体の機能の版の一覧（出発点・必須）

js-api.md §3 の節のまとまりを機能にする（37 個の関数＋`platform`＋決定済みの `generate`・`cancelGenerate`（nem.mac は未実装）＋この文書の 3 つ）。

| 機能 | 含む API | js-api の節 | 版（出発） |
|---|---|---|---|
| `buffer` | `message`・`insert`・`point`・`gotoChar`・`bufferString`・`bufferName`・`lineText`・`lineCount`・`currentLine`・`charCount`・`lineStart`・`setBufferText`・`findFile` | 3.1 | 1.0 |
| `command` | `call`・`commands`・`runCommand`・`keys`・`bindKey`・`defineCommand` | 3.2 | 1.0 |
| `option` | `defineOption`・`setOption`・`getOption` | 3.3 | 1.0 |
| `mode` | `defineMajorMode`・`defineMinorMode`・`highlight` | 3.4 | **1.1**（2026-12-03。`defineMajorMode` の鍵 `revert` を足した〈小版。S-91〉。`packages.js` が要る） |
| `hook` | `addHook`・`removeHook` | 3.5 | 1.0 |
| `face` | `setFace`・`setModeSyntax`・`setSurvivalCard` | 3.6 | 1.0 |
| `project` | `defineProjectType`・`fileExists`・`readFile` | 3.7 | 1.0 |
| `timer` | `setTimeout`・`clearTimeout`・`clearAllTimers` | 3.8 | 1.0 |
| `ai-preset` | `defineAIPreset` | 3.9 | 1.0 |
| `platform` | `platform`（値） | 3.10 | 1.0 |
| `generate` | `generate`・`cancelGenerate`（[spec-generate.md](spec-generate.md)。nem.mac は未実装なので、取り込むまで nem.mac の `nem.features()` に**無い**） | spec-generate §2 | 1.0 |
| `package` | `packages`・`features`・`specVersion`（この文書） | 新しい節 | 1.0 |

- **全部を 1.0 で出発する**（推奨）。過去に足した物（`setModeSyntax`・`setSurvivalCard`〈S-22・2026-11-30〉・`platform`〈2026-11-29〉・`defineMajorMode` の鍵 `electricWhen`〈S-64〉など）を遡って版にしない。**出発の時点の API をそれぞれ 1.0 とし、以降の追加と変更から版を動かす**。遍歴を遡って版を割ると、nem.mac の記録と食い違う危険があるのに得るものが無い。
- 機能を割る粒度（たとえば `mode` を `major-mode`・`minor-mode`・`highlight` に割る）は**後から細かくしてよい**（細かくしても、粗い名前の要求は残せる）。まず節の単位で出す。
- **js-api の「37 個」は、機能として**数えない（関数の数のままで、`generate` を足すと 39・`packages`・`features` を足すと 41 になる。`specVersion` と `platform` は値）。

### 5.5 `nem.features()`・`nem.specVersion`（必須）

- `nem.features(): object` — `{機能名: "大.小"}`。本体が知っている全部（§5.4 の表）。呼ぶたびに新しいオブジェクト（書き換えても本体は変わらない）。
- `nem.specVersion: string` — 共通仕様の版（`"0.1"`）。値のプロパティで書き換えられない（`nem.platform` と同じ）。nem.win は `version.txt` の大版.小版、nem.mac は `Info.plist` の同じ番号（[spec-versioning.md](spec-versioning.md)）。

### 5.6 満たさないときの動き（必須）

- 本体は、パッケージを**評価する前に**ヘッダの `Package-Requires` を確かめる。**全部満たすときだけ読む**。
- 満たさなければ**読まず**（評価しない）、`status: "skipped"`、`reason` に理由の文。複数あれば `／` でつなぐ。文言（必須）:

| 場面 | `reason` |
|---|---|
| 機能が無い | `generate 1 が要る・この nem には無い` |
| 小版が足りない | `generate 1.2 が要る・この nem は 1.0` |
| 大版が違う | `generate 1 が要る・この nem は 2.0（大版が違う）` |
| `nem` の版が足りない | `nem 0.2 が要る・この nem は 0.1` |
| 知らない名前（他のパッケージを含む。§14 の 6） | `foo 1 が要る・この nem には無い` |

- 起動の知らせは §3.3。`list-packages` では状態が `skipped`、`describe-package` に理由が全文で出る。
- **ヘッダ無しのパッケージは確かめない**（有るものと同じに読む）。`doctor.js` のように実行時に確かめる書き方（`typeof`）は引き続き使える。

## 6. 無効化: `-q` と `package-load-list`（利用者の指摘 D）

利用者の問い: 「-q に当たるなら -q じゃない理由は何なの？」。**答え: -q にする。独自の名前は作らない。**

### 6.1 Emacs の事実

- `-q`（`--no-init-file`）は「init ファイルも default ライブラリも読まない」（[Startup Summary](https://www.gnu.org/software/emacs/manual/html_node/elisp/Startup-Summary.html)）。
- `-q`・`-Q`・`--batch` では、**early init file の処理も、`package-activate-all` によるインストール済みパッケージの自動有効化も行われない**（手順 7・8。有効化は `package-enable-at-startup` が nil でも止まる）。
- `-Q` は `-q --no-site-file --no-splash` と同じ。

→ 「切り分けのために、利用者が足した物を全部止めて起動する」のが `-q`。nem の user package は「インストール済みパッケージ」と「利用者の init」の両方の性格を持つので、`-q` で止める。

### 6.2 `-q`・`--no-init-file`（必須。nem に**新しく足す**）

nem には今 `-q` が無い（コマンドラインの引数は共通仕様に無く、nem.win の `--drive`・`--conformance` などは検証用）。**`-q` と `--no-init-file` を共通仕様の起動の引数に足す**:

| 読む | `-q` のとき |
|---|---|
| built-in package | **読む**（同梱の機能。止めると基本のモードが使えない。Emacs も組み込みの Lisp は常に読む） |
| `custom.json` | **読まない**（Emacs の `custom-file` は init ファイルが読むので、`-q` では読まれない。nem の設定項目の値は custom.json にあるので、止めないと切り分けにならない） |
| user package（`user-scripts-directory`） | **読まない**（`nem.packages()` には `status: "disabled"`・`reason: "-q で起動しているので読まない"` で出す。ファイル名だけ数え、**中身は読まない**） |
| `init.js` | **読まない** |
| `macros.json`・`history.json`・`compile-commands.json` | 読む（状態であって設定ではない。Emacs の履歴などは init が読むが、nem では本体が読む。切り分けの邪魔にならない） |
| コマンドラインのファイル | 開く |

- **`-q` の起動では `custom.json` へ書かない**（`save-options`・`customize-save` は誤り「`-q で起動しているので custom.json に保存しません`」。理由: 読まなかった custom.json を、既定値から作った中身で上書きしてしまうのを防ぐ）。**Emacs と同じ考え方**: `-q`/`--no-init-file` で起動すると、customize は init ファイルへの保存を許さない。理由は「init ファイルにある他の設定を全部消してしまうから」（[Saving Customizations](https://www.gnu.org/software/emacs/manual/html_node/emacs/Saving-Customizations.html)。今回取得して確認）。Emacs の保存先は init ファイル（または init が `(load custom-file)` で読む `custom-file`）なので、nem の `custom.json` に当たるのは `custom-file`。**§14 の 3（決定）**（「`-q` で `custom.json` を読まない」自体は、`custom-file` を読むのが init ファイルであることからの**推論**。`-q` で `custom-file` が読まれるかを書いた文は確認できていない）。
- コマンドラインの渡し方は固有（nem.win は `nem -q`・`nem --no-init-file`。nem.mac は `open -a nem --args -q` や起動用のコマンド）。
- 検証用の起動（`NEM_SNAPSHOT`・台本）は、いまと同じく利用者の `~/.nem` を読まない（files-state §1.1）。`-q` の有無によらず、利用者の `user-scripts-directory` を読まない。

### 6.3 `package-load-list`（必須）

Emacs の `package-load-list`（既定 `(all)`。`(foo nil)` で foo を止める）に当たる。**一部だけ止める**（`-q` は全部）。

- 設定項目 `package-load-list`（array・既定 `["all"]`）。要素は**文字列**: `"all"`（全部読む）・`"<名前>"`（その名前を読む）・`"!<名前>"`（その名前を読まない）。Emacs の `(foo nil)` を、JSON の文字列の配列に書き直した形（`!` は nem の書き方）。
- 判定: `"all"` が有れば、`"!<名前>"` に当たる物だけ除いて読む。`"all"` が無ければ、`"<名前>"` に当たる物だけ読む。`!` が両方に当たれば読まない。
- **user package にだけ効く**（built-in は常に読む。Emacs の組み込みの Lisp も常に有る）。名前はファイル名（拡張子なし）。
- 読まなかった物は `status: "disabled"`・`reason: "package-load-list に無い"`（`"all"` が無いとき）／`"package-load-list で除外されている"`（`!` のとき）。起動の知らせには出さない（§3.3）。
- **既存の `.js.disabled` のようなファイル名の細工は採らない**（利用者の指示）。理由: 状態がファイルの名前に隠れ、`list-packages` に出ない。設定項目なら `customize` と `custom.json` で扱え、nem.mac と同じ形になる。
- `custom.json` にだけ効く（§3.4）。

### 6.4 作らない物（v1）

- **`-Q`**: Emacs では `-q` に「site-start を読まない・起動の画面を出さない」が付く。nem には site-start も起動の画面も無いので、`-Q` は `-q` と同じになる。**同じ意味の名前を足さない**。
- **`--no-site-lisp`**（`-nsl`）: nem に site-lisp は無い。
- **`package-enable-at-startup`**: v1 は作らない（user package の自動の有効化を止めるのは `-q` と `package-load-list` で足りる）。パッケージ管理（§9）が入るとき、入れる場所の分け方と一緒に決める。
- `--batch` など: 範囲外。

## 7. JS の API とコマンド

### 7.1 JS の API（js-api §3 に新しい節として足す）

| 関数 | 戻り値 | 誤り | 節 |
|---|---|---|---|
| `packages()` | object[]（§4.2） | なし | 3.12（新） |
| `features()` | object（§5.5） | なし | 3.12 |
| `specVersion`（値） | string | – | 3.12 |

- 別名 `ne.*` も同じ。AD-5: **宣言と表示は JS、読み込みの記録は本体**（本体が、ファイルを読んだ結果〈`loaded`・`error` を含む〉を持ち、JS は問い合わせるだけ）。
- `packages()` は呼ぶたびに今の状態を返す（`load-file` で読み直しても `package` の表は変わらない。`load-file` はパッケージの外の手動の読み込み）。

### 7.2 `list-packages`・`describe-package`（commands の章・同梱の JS `packages.js`）

Emacs と同名。**同梱の JS（built-in package）として書く**（nem.win・nem.mac で同じファイル。js-api §7 の「同梱の JS ファイル」に節を足す）。ヘッダの最初の実例にもなる（`// Package-Requires: nem 0.1, package 1`）。

- **`M-x list-packages`**: バッファ `*Packages*`（メジャーモード `package-menu-mode`。`special-mode` から導く＝読み取り専用）。1 行 1 パッケージで、**列の順（必須）**: 名前・版（無ければ `-`）・状態（`loaded`・`skipped`・`error`・`disabled`。Emacs の `installed`・`built-in` に当たる物は「由来」の列）・由来（`built-in`・`user`）・説明。**空白の数と見出しの飾りは参考**。先頭に 1 行: `nem <実行ファイルの版>（共通仕様 <大.小>）  built-in <n>・user <m>`。並びは名前の順（built-in と user を分けない。`name`・`origin`・`status` で引いて同じ名前の 2 行を見分ける）。
  - 同名の 2 行（built-in と user）の両方を出す。
  - **置き場の行（決定 2026-12-03・#52）**: 要約の行の次（列の見出しの前）に `user package の置き場: <user-scripts-directory を絶対パスにした物>` を 1 行出す。無ければ作って `*.js` を置く旨を添える。読むだけで、フォルダは作らない（置き場が見えない問題の解決）。コアは問い合わせの `package-user-directory`（引数なし・戻り値は文字列）を持つ。
  - **キー（必須。Emacs の `package-menu-mode-map` と同じ。§15.1 の一次資料）**: `RET`・`?`（その行を `package-menu-describe-package`）・`r`（`revert-buffer`）。`g`（`revert-buffer`）・`q`（`quit-window`）は親の `special-mode`（Emacs では `tabulated-list-mode` 経由の `special-mode-map`）から受け継ぐ。**一覧の読み直しは `revert-buffer`** で、`package-menu-mode` が宣言する `revert`（JS の関数。Emacs の `revert-buffer-function`）が行う。`package-menu-refresh` は Emacs でも `revert-buffer` の旧名（`define-obsolete-function-alias`。27.1）なので持たない。Emacs の `i`・`d`・`x`・`U`（インストール・削除・実行・更新の印）は**予約**（§9。コアが `defineUnimplemented` で登録する: 登録簿は `implemented: false`・押すと `未実装: package-menu-mark-install` など）。Emacs のその他のキー（`u`・`DEL`・`~`・`w`・`b`・`h`・`H`・`(`・`/ …` の絞り込み）は、パッケージ管理と一覧の絞り込みが v1 の範囲外なので割り当てない（予約。作るときは Emacs のとおり）。
  - ユーザーに見えるのは UI だけで、中身（パッケージの管理）は無いので、UI ファーストの順で**最初に作れる**（§13 の段階 1）。
- **`M-x describe-package {name}`**（`C-h P`。引数 `name` は省略できず、対話では補完つきで尋ねる）: `*Help*` に、名前・版・由来・状態・理由・ファイル・説明・要求（満たしているかを `✓`・`✗` で）・`Keywords`・`URL`・`Author` を出す。名前が無ければ誤り `describe-package: 知らないパッケージ: <名前>`（文言は必須）。同名が 2 つあれば両方を続けて出す。

Emacs の根拠: `M-x list-packages` は「パッケージメニューを開く」。メニューの状態の語は `available`・`installed`・`built-in`・`obsolete`、行で `?`・`RET` が `package-menu-describe-package`（`C-h P` の `describe-package` に似る）、`i`・`d`・`x`・`U` が印と実行（[Package Menu](https://www.gnu.org/software/emacs/manual/html_node/emacs/Package-Menu.html)。この節は今回の調査で取得できた）。

### 7.3 `M-x version`（S-66）はいまのまま（推奨）

`M-x version` は**実行ファイルの版**（`nem 0.1.7 (commit, 日時)`）だけを出す。built-in package の数や版は出さない。理由: Emacs の `emacs-version` も本体だけで、パッケージの版は `list-packages` が出す。実行ファイルの版（§8）とパッケージの版を混ぜると、「JS だけ直したのに版が変わらない」ことの意味が見えなくなる。`list-packages` の先頭の 1 行が、`M-x version` の内容を含めて両方を出す。（案を採らない場合の代案: `version` の末尾に `built-in <n>` を足す。**§14 の 5（決定）**）

## 8. 分離設計（利用者の指摘 E: 必ず独立の節・nem.mac と同期する項目）

利用者の指示: 「そういうところの分離設計ちゃんとして spec に書いて mac と sync する項目に書いておいて」。**配る単位・版・更新の方法を分ける**。

### 8.1 層と、それぞれの版・更新の方法（必須）

| # | 層 | 何 | 版 | 変えたとき何をするか | 版を上げる条件 |
|---|---|---|---|---|---|
| ① | **実行ファイル（コア）** | C++（nem.win）・Swift（nem.mac）。窓・描画・OS・コマンド・`nem.*` の本体 | `大.小.修正` + commit + ビルド日時（[spec-versioning.md](spec-versioning.md)） | **ビルドして配る**（nem.win は `build.ps1`、nem.mac はアプリの署名・更新） | **コアを変えたとき**だけ修正番号を上げる。JS だけの変更では上げない |
| ② | **共通仕様の版** | `大.小`。両版で同じ番号＝同じ仕様 | `nem.specVersion`・`M-x version` の `大.小` | 仕様書と台本の変更。項目ごとに追跡表で決める | 版に含める項目に両版が全部対応したとき（spec-versioning） |
| ③ | **機能の版** | API のまとまり（§5.4）の `大.小` | `nem.features()` | 仕様書（js-api）の変更とコアの変更 | §5.3 の条件（互換を保つ追加は小・壊す変更は大）。**共通仕様の一部**で、両版で同じ番号 |
| ④ | **built-in package** | 同梱の JS。nem.mac と共通の物（nem.mac の `Resources/modes`、`scripts` に改める。S-79）は**nem.mac の commit に固定して 1 バイトも変えない**。nem.win だけの物は `resources\scripts\`（`doctor.js`・`tetris.js`・`packages.js`） | 各ファイルの `Version:`（ヘッダ無しは「不明」） | JS を直し、**ファイルを置き換えて配る**。nem.win は `resources\scripts\` と nem.mac 由来の物を配布先の `nem-resources\scripts` へ写すだけ（再ビルドは要らない）。nem.mac は署名したアプリの中なので**アプリの更新**になる（固有） | そのファイルの `Version:`（書いてあるなら）。**実行ファイルの版は上げない** |
| ⑤ | **user package** | `user-scripts-directory` の JS（利用者が置く・配られた物） | 各ファイルの `Version:` | **ファイルをコピーする**だけ（`~/.nem/scripts/`。両版・署名・ビルドに触れない） | そのファイルの `Version:` |
| ⑥ | **設定・状態** | `init.js`・`custom.json`・`~/.nem` の状態 | なし（`init.js` は利用者の物） | 利用者が書く | — |

**決まり（必須）**:

1. **JS の追加・更新だけでは、実行ファイルを作り直さず、実行ファイルの版（修正番号）も上げない。** 配るのはファイルのコピー。0.1.5（`tetris`）・0.1.7（`doctor`）は JS だけの追加でも修正番号を上げていた。これは必要が無く、版を見ても「コアが変わったのか」が分からなくなる。**この決まり以降は上げない**。
2. **実行ファイルの版を上げるのは、コア（C++/Swift）を変えたときだけ。**
3. **built-in package の版は各ファイルの `Version:`** で持つ。「どの built-in がどの版か」は `list-packages` で分かる。
4. built-in package が **機能の版（③）の機能を要求するなら、ヘッダで宣言する**（④の更新が古い実行ファイルに先に届いても、読み込まずに理由が出るだけで、壊れない）。
5. **nem.mac と共通の built-in（nem.mac の `Resources/modes`。`scripts` に改める）は nem.mac が正**（nem.win は submodule で取り込み、1 バイトも変えない。CLAUDE.md の「合格の条件」）。nem.win だけの built-in（`doctor.js` など）は nem.win の `resources\scripts\` に置き、nem.mac が採るなら同じファイルを置く（バイトを変えない）。
6. 配る単位は**ファイル**（v1）。実行ファイルの中に JS を埋め込まない（nem.win の既存の「単一 exe ＋ `nem-resources\scripts`」のまま）。

### 8.2 どの変更で何が動くか（早見表）

| 変更した物 | 再ビルド | 修正番号 | 利用者への届け方 |
|---|---|---|---|
| コア（C++/Swift） | する | **上げる** | exe を置き換える |
| nem.win だけの built-in の JS | しない | 上げない（そのファイルの `Version:` を上げる） | `resources\scripts\` のファイルを写す |
| 共通の built-in の JS（nem.mac の更新を取り込む） | しない（nem.win）／アプリの更新（nem.mac） | 上げない | 同上 |
| user package | しない | — | `~/.nem/scripts/` にコピーする |
| 機能の版（API が増えた） | する（コアが変わる） | 上げる | 機能の版も上げる（§5.3） |
| 共通仕様の版 | — | 0 に戻す（spec-versioning） | 追跡表で項目を決めてから |

### 8.3 `M-x version` と一覧の見せ方

§7.3 のとおり。実行ファイル（①）の版は `M-x version`、パッケージ（④⑤）の版は `list-packages`、機能（③）の版は `nem.features()`（と、将来 `describe-package nem` の案）。

## 9. パッケージ管理（利用者の指摘 F・**将来**）

利用者の問い: 「emacs にそんなのある？」。**ある。** Emacs の `package.el`（[Package Installation](https://www.gnu.org/software/emacs/manual/html_node/emacs/Package-Installation.html)・[Package Files](https://www.gnu.org/software/emacs/manual/html_node/emacs/Package-Files.html)。この 2 ページは今回の取得が HTTP 429 で再確認できず、先の調査〈2026-12-02 の調べ〉の内容を載せる）:

| Emacs の物 | 内容 |
|---|---|
| `package-archives` | 取りに行く配布元の一覧。既定は **GNU ELPA**（https://elpa.gnu.org/）と **NonGNU ELPA**（https://elpa.nongnu.org/） |
| `package-install`・`package-refresh-contents` | 一覧を取り、ダウンロードして入れる（依存も） |
| `package-user-dir` | 入れる場所。既定は `~/.emacs.d/elpa/<名前>-<版>/` |
| `package-check-signature` | 署名の検証（`allow-unsigned`・`t`・`all`）。「有効な署名はパッケージが悪意を持たない保証ではない」（"A valid signature is not a cast-iron guarantee that a package is not malicious"）と書かれている |
| `package-upgrade`・`package-upgrade-all` | 更新（組み込みパッケージは対象外） |
| 削除 | パッケージメニューから（`package-user-dir` の物だけ） |
| 自動の有効化 | `package-activate-all`。early init の後・init の前（`package-enable-at-startup`・`package-quickstart`・`package-load-list`）。`-q` では行わない |

### 9.1 v1 の範囲外（理由）

**ダウンロードして実行する形になる**ので、信頼と署名の方針が先。nem は秘密（API キー・資格情報マネージャー）を持ち、JS が `nem.call("shell-command")` で外へ何でも出せる（[spec-generate.md](spec-generate.md) §5）ので、取ってきた JS は init.js と同じ力を持つ。署名の仕組み（Emacs は GnuPG の分離署名。Windows に標準では無く、外部依存ゼロの原則に反する）・配布元の信頼・版の固定を決めてから作る。

### 9.2 将来に予約する名前と置き場

- コマンド・設定項目は **Emacs と同名**で予約する: `package-archives`・`package-install`・`package-refresh-contents`・`package-upgrade`・`package-upgrade-all`・`package-delete`・`package-check-signature`・`package-user-dir`・`package-enable-at-startup`・`package-quickstart`（v1 では宣言しない・作らない。名前を他の用途に使わない）。
- **置き場（推奨）**: 管理される物は **`~/.nem/packages/<名前>-<版>/`**（`package-user-dir`）に分け、**手で置く `~/.nem/scripts/` と混ぜない**。理由: `package-upgrade`・`package-delete` が、利用者が手で置いたファイルに触れないため（Emacs でも delete は `package-user-dir` の物だけ）。起動の順は built-in → **`package-user-dir`** → **`user-scripts-directory`** → `init.js`（手で置いた物が管理された物を上書きできる。Emacs で `user-lisp-directory` と package の有効化の前後は**確認できていない**）。
- 複数ファイルのパッケージ（`<名前>-<版>/` に複数の `.js` と `nem-pkg.json`）は、管理が入るときに足す。v1 のヘッダは**1 ファイルの規約のまま**で互換を保つ。

## 10. 安全（必須の規則）

- **user package は `init.js` と同じ信頼の水準**（サンドボックスなし・利用者が置いた物は利用者の責任）。`nem.call("shell-command")`・`nem.generate`（js-generate がオンなら）が使える。js-api の「JS は利用者のコード」と同じ前提。
- **切り分けは `-q`（§6）**。何を読んだかは `list-packages` に出る（ファイルのパスつき）。**他人の JS・AI が書いた JS を `scripts` に置く**のは `init.js` に貼るのと同じ危険なので、置く前に中身を読む（書き手への注意として js-api に 1 段落）。
- **取ってくる（F）は、署名の方針が決まるまで作らない**（§9.1）。
- `scripts` の中のファイルは**起動のたびに自動で走る**ので、AI の `write-file`（`remote-allow-write` で許した範囲）でここに書けば、次の起動で走る。**`init.js` に書ける（すでに同じ）のと変わらない**が、AI に使わせる範囲を決める利用者への注意として js-api・ai.md に 1 行（この文書の外。nem.win の確かめでは検討しない。**§14 の 7（決定）**）。

## 11. 他の仕様への影響（取り込み先）

| 章 | 変更 |
|---|---|
| files-state.md | §1.1 の置き場の表に `scripts/`（user package）を足す（「ディレクトリが無ければ書くとき作る」は `scripts` には当てない）。§1.2 の中身の一覧に `scripts/*.js`（利用者・起動時）。§1.3 の読み込みの順を §3.2 に差し替え、知らせに 3'（§3.3）を足す |
| options-modes.md | §1 の設定項目に `user-scripts-directory`・`package-load-list`（群 `package`）。`generated/options.md`・`registry.json` が 2 件増える。`package-menu-mode`（`list-packages` の専用モード）の宣言 |
| js-api.md | §3.12（新）`packages`・`features`・`specVersion`。§4 の関数の一覧に「機能」「版」の列と、機能の版の表（§5.4）。§5 の読み込みの順を §3.2 に、同梱の置き場の説明に `scripts` を足す。§7 に `packages.js`。§7.7 の条件に「`Package-Requires` の要求は本体が確かめる」。§8 に書き手の注意（§10）。「37 個」を直す |
| commands.md | `list-packages`・`describe-package`・`package-menu-mode` のコマンド。起動の引数 `-q`・`--no-init-file`（新しい節。コマンドラインの渡し方は固有） |
| conformance.md | §2 の「実行器が守ること」に `setup.home`・`setup.args`（§12 の台本）。台本は `26-packages` |
| platform.md | §4 に W-*: `scripts` の置き場（`%USERPROFILE%\.nem\scripts\`）と `-q` の渡し方。built-in の置き場の名前を `scripts` に一本化（Mac の `Resources/modes` を改める。S-79） |
| spec-versioning.md（nem.win） | §8 の決まり。**書き足した**（2026-12-02） |
| `docs/spec/README.md` の変更の記録 | 版・用語の変更の行 |

## 12. 確かめ方（台本 `26-packages` の案）

**番号**: nem.mac の `docs/spec/conformance/` は 01〜23（72bc637）。24 は S-20 の `24-js-engine`、25 は `25-js-generate`（[spec-generate.md](spec-generate.md) §7）の案が使うので、**`26-packages`**（先の案が採られなくても欠番のまま。番号を詰めない）。

### 12.1 実行器への追加（conformance.md §2 に書く）

- **`setup.home`**: 値は `setup.files` と同じ形（`{"scripts/a.js": "…", "custom.json": "…", "init.js": "…"}`）。**偽の `~/.nem`（状態の置き場）**を一時ディレクトリの外に作り、そこへ置く。実行器が、台本の間だけその置き場を状態の置き場として**起動時の読み込みの順（§3.2）のとおり**に読む。指定が無ければ今まで通り何も読まない（隔離）。nem.win には環境変数 `NEM_HOME`（撮影の起動が既に使う）がある。nem.mac は実行器が状態の置き場を渡す口を持っている（`stateDirectory`。conformance.md §2 の「状態の置き場を与えない」の対）。
- **`setup.args`**: 起動の引数（`["-q"]`）。
- どちらも**台本の始まりで 1 回**。段は今のまま（`call`・`keys`・`readFile`・`remote`）。結果は `{"call": "eval-expression", "args": {"code": "JSON.stringify(nem.packages().map(p=>[p.name,p.status,p.version]))"}, "expect": …}` と `{"call": "current-message"}`（起動の知らせ）で読む。

### 12.2 台本に入れるもの

| # | 確かめること |
|---|---|
| 1 | **読み込みの順**: `setup.home` に `scripts/b.js`・`scripts/a.js`・`init.js`。各 JS が `globalThis.ORDER.push("a")` する。built-in → `a` → `b` → `init` の順。名前の順（バイトの順）で、`init.js` が最後 |
| 2 | **同名**: built-in と同じ名前の user の JS。両方走り、後（user）の定義が勝つ。`nem.packages()` に 2 行（`origin` が違う） |
| 3 | **ヘッダの読み取り**: `Version`・`Package-Requires`・`Keywords`・`URL`・続きの行・大小の違う鍵・知らない鍵。`nem.packages()` の各鍵が表（§4.2）のとおり。ヘッダ無し・1 行目だけ・`Version` が壊れている（版 null で読む）・`Package-Requires` が壊れている（読まず `skipped`・理由の文言） |
| 4 | **要求を満たさないと読まない**: `nem 99`・`generate 1`（満たす）・`generate 1.9`（足りない）・`generate 2`（大版が違う）・`nosuch 1`（知らない）。**読まない物の本文は評価されない**（`globalThis.X` が立たない）。`reason` の文言（§5.6）。起動の知らせ 3'（`current-message`） |
| 5 | **`nem.features()`・`nem.specVersion`**: §5.4 の表のキーを持つ（`generate` は nem.mac が取り込んでから）。値が `"大.小"`。`specVersion` を書き換えても変わらない。呼ぶたびに別のオブジェクト |
| 6 | **`-q`**（`setup.args: ["-q"]`）: `init.js`・`custom.json`・`scripts` が走らない／読まれない（`ORDER` が built-in だけ）。`nem.packages()` に user が `disabled`・理由。`save-options` が誤り（§6.2。推奨なので台本は「誤りになる」まで） |
| 7 | **`package-load-list`**（`custom.json` に `["all","!b"]` と `["a"]`）: 読む／読まない。理由の文言。built-in は影響を受けない |
| 8 | **ファイルの扱い**: 下位のフォルダの `*.js` は読まない。`.#a.js`・`#a.js`・`a.js~`・`a.txt` は読まない。`scripts` が無いのは誤りにならない。誤りのある JS は他を止めない（`JS の読み込みで誤り: <ファイル名>: …`） |
| 9 | **`list-packages`・`describe-package`**: `*Packages*` のモード名と列の順、`describe-package` の誤りの文言（知らないパッケージ）。文言の書式（空白の数）は台本に入れない |

台本に**入れない**もの: 実際の `~/.nem`・OS ごとのパスの区切り・`*Packages*` の空白の数・`-Q`（作らない）・ダウンロード（F）。

## 13. 実装の足がかり・大きさ・段階

### 13.1 nem.win（C++）— 大きさ: **中**

読んだ所: `src\core\Startup.cpp`（起動の順の組み立て。同梱の JS → `init.js` を `js->loadStartup(<built-in の置き場>, init)` で読む所と、知らせの組み立て）・`src\core\JsPort.cpp` の `loadStartup`（ディレクトリを数えて名前順に 1 つずつ入口を走らせる）・`src\app\main.cpp`（`resourceDirectory()` は `exeDirectory() + \nem-resources`・引数の検査 `--drive`・`--conformance`・`--dump-registry`・`config.loadUserFiles`）・`js\worker.js`（`nem.*` の束ね）・`src\features\externaltools\Probes.cpp`（状態を調べて表に出す前例。ファイルを書かず外へ送らない）。

- **ヘッダの読み取りと要求の確かめ**: 新しい `src\core\Packages.{h,cpp}`（Win32 に依存させない・AD-5 でコア。同じ処理を Swift でも書く）。入力はファイルの文字列、出力は `{name, file, origin, version, description, requires, keywords, url, author, status, reason}`。**同じ入力から同じ出力が出る関数**にして、`tests\` の単体の試験（ヘッダの形の表）で確かめる。
- **読み込み**: `JsPort::loadStartup` に、ディレクトリの組と状態の表を渡す形に直す（built-in → user → init）。評価の前に `Packages` の結果を見て、`skipped`・`disabled` は走らせない。評価の結果（`error`）は状態の表に書き戻す。
- **`nem.packages()`・`nem.features()`・`nem.specVersion`**: `js\worker.js` に足す。`nem.packages` は同期の往復（`inv("packages")`）でコアの状態の表を得る。`features` は静的な表（コアが持つ）。
- **`-q`**: `main.cpp` の引数の検査に `-q`・`--no-init-file`。`EditorConfig` に 1 つ足す（`config.quick`。`loadUserFiles` を偽にする検証用の起動とは別。`macros.json` などは読む）。`custom.json` の保存の抑止（`Options.cpp` の保存）。
- **設定項目 2 つ**: `Registry.cpp` の既定の宣言。`package-menu-mode` の宣言。
- **`list-packages`・`describe-package`**: `resources\scripts\packages.js`（nem.mac と同じファイル）。
- **配る側**: `build.ps1` の `copy-builtin-scripts.ps1` が `resources\scripts\*.js` と nem.mac 由来の物を `nem-resources\scripts` へ写す。**JS だけを写す道**（`-ScriptsOnly`: ビルドを走らせず、`nem-resources\scripts` を更新して終わる。修正番号は上げない）を足す（§8 の決まり。これは**スクリプトの変更**で、仕様ではない）。
- **確かめ**: 台本 `26-packages`（nem.win の実行器は `NEM_HOME` の経路で `setup.home` を足す）。

### 13.2 nem.mac（Swift）— 大きさ: **中**

- `Sources/NemScript/Scripting.swift` の `loadDirectory`・`loadStartup`・`bundledModesDirectory`（同梱の `modes` を読む所。**名前も `scripts` に改める**。S-79）に、ユーザーの `scripts` を足し、ヘッダの読み取りを `NemCore` 側の関数（Swift の同じ表の試験つき）に置く。`Sources/nem/AppDelegate.swift` の `applicationDidFinishLaunching` で `-q` を受け取る（`CommandLine.arguments`。アプリでは `open --args` と、起動用のコマンド）。`Options.swift` の既定の登録に設定項目 2 つ。`nem-spec` の出力（`generated/options.md`・`registry.json`）が増える。
- **`Resources/modes/` を `Resources/scripts/` に改める（決定済み・必須。S-79）**。`install.sh`・台本・試験・selftest・文書の `modes` の参照も追従する。
- `Resources/scripts/packages.js`（共通）を足す。nem.mac の同梱は**署名したアプリの中**なので、built-in package の更新はアプリの更新（固有）。

### 13.3 段階（UI ファースト）

| 段階 | 中身 | 見える物 |
|---|---|---|
| **1（最初に出す）** | 置き場 `user-scripts-directory`・起動の順（§3）・`-q`・`nem.packages()`（名前・ファイル・由来・状態だけ）・`list-packages`（一覧）・`describe-package`（未実装の項目は「未実装」） | `~/.nem/scripts/a.js` を置くと起動時に読まれ、`M-x list-packages` で見え、`-q` で止まる |
| 2 | ヘッダの読み取り・`Package-Requires`・`nem.features()`・`nem.specVersion`・満たさないときの `skipped` と知らせ | 版つきの宣言と理由の表示 |
| 3 | `package-load-list`・`save-options` の抑止（`-q`）・台本 `26-packages` の全部・`describe-package` の詳細 | 一部だけ止める・確かめ |
| 4（後回し） | 複数ファイルのパッケージ・下位のフォルダ・パッケージ同士の依存（読み込みの順の解決）・`Provides:`（user package が提供する feature）・`Package-Version` | 必要になったら |
| 5（将来・別に決める） | パッケージ管理（§9）・署名・`package-user-dir` | 信頼の方針の後 |

`packages.js` は**段階 1 から** nem.win の `resources\scripts\` に置いて作る。nem.mac が採るとき、同じファイルを `Resources/scripts` に置く（バイトを変えない。`doctor.js` と同じ扱い）。

### 13.4 実装の結果（nem.win 0.1.8・段階 1〜3。決定 W-36。nem.mac で実装するときの注意）

作った物: `src/core/Packages.cpp`（ヘッダの解析・要求の判定・`package-load-list`。標準ライブラリだけ・`tests/packages` の単体 57 件）・`src/core/Startup.cpp`（起動の順・読み込みの記録・知らせ）・`resources/scripts/packages.js`（`list-packages`・`package-menu-mode`・`package-describe`）・`src/features/help/PackageCommands.cpp`（`describe-package`）・`js/worker.js`（`nem.packages`・`nem.features`・`nem.specVersion`）・`scripts/packages-test.ps1`（台本 52 件）・`scripts/deploy.ps1 -ScriptsOnly`。段階 3 の台本 `26-packages` は、実行器に `setup.home`・`setup.args` を足す形では**まだ作っていない**（nem.win は `nem --drive` に隔離した `NEM_HOME` を渡す形で §12.2 の 1〜9 を確かめた）。

この文書の最初の版から変えた・足した点（実装して分かった）:

1. **`describe-package` の `name` は、JS の `defineCommand` では受けられない**（JS の定義したコマンドの引数は `args` 1 つだけで、対話で尋ねる道も無い）。そこで **`describe-package` はコア（引数 `name`・補完つきの問い・知らない名前の誤り `describe-package: 知らないパッケージ: <名前>`）、表示は JS の `package-describe`（引数 `args.name`）** に分けた。AD-5 に沿う（宣言と表示は JS・名前の確認と問いはコア）。nem.mac も同じ分け方になる（Swift 側に `describe-package` を足し、`packages.js` の `package-describe` を呼ぶ）。
2. **`C-h P` は nem.win では `<f1> P`**（nem.win は C-h が DEL でヘルプの前置きは `<f1>`。nem.mac のキーに合わせて決める）。
3. **`nem.packages()` の各行に `notes`（string[]）を足した**（§4.2 の表に無い）。ヘッダの注記（名前がファイル名と違う・`Version` の形が読めない）を `describe-package` で出すため。互換を保つ追加（`package` 機能の小版）。
4. **`nem.specVersion` は getter（setter は何もしない）**。書き換えても変わらない（`nem.platform` と同じ見え方）。nem.win は初めて読むときに本体へ 1 回聞く。
5. **`describe-package` の `remote`**: registry.json の `remote.read` は nem.mac のものと比べられる（`describe-package` を read にすると必須の食い違いが出る）ので、既定（write）のままにした。nem.mac が採るとき、registry.json に足す値を決める。
6. **`-q` は動いている nem へ引き渡さず、自分で起動する**（nem.win は単一起動の口があるため。切り分けの起動が既存の窓に吸われると意味が無い）。
7. 要求の判定で、**ヘッダの `Package-Requires` が壊れていると読まない**理由の文言は `Package-Requires の形が読めない: <先頭 40 字>`。`Version` が壊れていれば版 null で読み、`notes` に出す。
8. built-in の nem.mac 共通 6 本と `tetris.js`・`doctor.js` はヘッダ無しのまま（バイト不変。`tests/builtin-bytes` で確認）。`packages.js` は nem.win だけの built-in で、最初のヘッダの実例（`Package-Requires: nem 0.1, package 1`）。
9. 起動の知らせの 3'（`パッケージを読み込まなかった: …`）は、JS の誤りの知らせの**後**・捨てた値の知らせの前に出る。
10. **モードの宣言に `revert`（JS の関数。引数はバッファの名前）を足した**（2026-12-03・nem.win 0.1.11。js-api §3.4 の `defineMajorMode` の項。Emacs の `revert-buffer-function` に当たる）。`revert-buffer` は、バッファが自分の読み直し（Dired など）を持たなければ、モードの列（子→親）の最初の `revert` を呼ぶ。互換を保つ追加なので機能 `mode` の版を 1.0 から 1.1 に上げ（§5.3・§5.4）、`packages.js` は `Package-Requires: … mode 1.1` を要る（`revert` の無い古い nem では読まずに理由を出す）。nem.mac も同じにする（`docs/spec-sync.md`）。

nem.win の確かめ（窓なし）: 読み込みの順・同名（built-in と user の両方が走り、後が勝つ）・ヘッダ（正しい・無し・壊れた `Version`・壊れた `Package-Requires`）・要求を満たさない物は評価されない・構文の誤りは他を止めない（`JS の読み込みで誤り: e.js: …`）・`-q`/`--no-init-file`（`custom.json` も `init.js` も読まれず `save-options` が拒まれ `custom.json` が変わらない）・`package-load-list`（`!名前`・列挙）・`user-scripts-directory`（相対は `~/.nem` から・無い置き場は誤りにならない）・`.#x.js`・`#y.js`・`z.js~`・`w.txt`・下位のフォルダは読まれない・`nem.features()`・`nem.specVersion`・`describe-package`・`list-packages`。

## 14. 利用者の判断と、仕様の細部（すべて決定。推奨つきで書いた）

**利用者の指示から、書き手（Claude）が変えた・足した点**（指示どおりでない所。覆したいときだけ言えばよい）:

- **機能の版を `大.小` の文字列にし、判定を「大版が同じで小版が以上」にした**（指示は整数の版・「最初は 1」。`generate 1` は `generate 1.0` の略として**指示の書き方は残した**）。理由: 整数 1 つだと、互換を壊す変更が来たときに、古いパッケージが新しい nem で黙って壊れる（§5.3）。U-1 で覆せる。
- **`package-load-list` の `!<名前>`**: 指示は「名前を列挙」。除外の書き方は Emacs の `(foo nil)` を JSON の文字列の配列に直した nem の独自の形（細部 8）。
- **`-q` で `save-options`・`customize-save` を誤りにする**（指示に無い。Emacs が `-q` で init への保存を許さないのと同じ考え方。§6.2・細部 3）。
- **機能の名前 12 個（`buffer`・`command`・…・`package`）は nem.mac と共有する取り決めになる**（`nem.features()` の鍵が両版で同じになる）。js-api §3 の節に従った粗い単位で、細かくする余地は残した（§5.4）。取り込む前に nem.mac の担当が割り方を見直せる。
- **`describe-package` の `C-h P`・列の順**は、Emacs のパッケージメニューに倣って書き手が決めた（§7.2）。`list-packages` のキー（`RET`・`?`・`r`・`g`・`q`）は Emacs の `package-menu-mode-map` を一次資料で確かめて合わせた（§15.1。2026-12-03 に直した。以前は `g` を nem 独自の `package-menu-refresh` に割り当てていて、根拠が無かった）。

**利用者にしか決められない方針は U-1・U-2 の 2 つだけ**で、どちらも推奨のまま進めて支障は無い（覆したいときだけ言えばよい）。

- **U-1（小）要求の判定**: `nem` は「以上」、機能は「大版が同じで小版が以上」（§5.3）。**決定（2026-12-02 利用者: 推奨のとおり。実装済み）**。Emacs の `emacs` に倣う `nem` と、互換の壊れる変更を防ぐ機能で、判定を変えた。
- **U-2（小）`-q` で `custom.json` も読まない**（§6.2）。**決定（2026-12-02 利用者: 推奨のとおり。実装済み）**: 読まない（切り分けになる）。代案は「読む」（`init.js` と user package だけ止める）。

**仕様の細部（2026-12-02 に利用者が全部「推奨のとおり」と決めた。下の推奨が「決定」）**

3. `-q` の起動で `custom.json` へ書かない（`save-options`・`customize-save` は誤り）: §6.2。推奨: 抑止する（読まなかった `custom.json` を既定値から作った中身で上書きする事故を防ぐ）。誤りの文言は台本に入れない。
5. `M-x version` に built-in の数を足すか: §7.3。推奨: 足さない。
6. パッケージ同士の依存（`Package-Requires: foo 1`）: v1 は**知らない名前で `skipped`**（読む順を名前順にしか持たず、依存の順序を保証できない）。推奨: 後回し（段階 4）。
7. AI が `scripts` に書ける範囲の注意（§10 の最後）: 推奨: js-api・ai.md に 1 行の注意だけ。仕組み（`protected`・許可）は [spec-generate.md](spec-generate.md) の細部 13 と同じ議論に寄せる。
8. `package-load-list` の `!<名前>`（nem の独自の書き方。Emacs は `(foo nil)`）: 推奨: `!` のまま（JSON の文字列の配列に収まる）。
9. built-in のディレクトリ名 `modes`（Mac は `Resources/modes`）の改名: **決定（利用者 2026-12-03・#52）: 撤廃して `scripts` に一本化する**。「同じ種類のものを入れるのにmodesとscriptsが両方あるのはおかしい」。nem.win は実装済み。nem.mac も `Resources/scripts/` に改める（必須の同期項目 S-79）。nem.mac の submodule の経路が変わるので、nem.win の写しの台本（`scripts/copy-builtin-scripts.ps1` の `Resources/modes` の 2 か所と `install.bat`・`install.ps1`・`scripts/spec-test.ps1`・`scripts/survival-todo.ps1` が読む `Resources/modes`）が追従する。
10. `user-scripts-directory` を実行中に変えたとき: 推奨: 起動し直すまで効かない（`remote-enabled` と同じ）。
11. ヘッダの鍵を足すか（`Provides`・`Package-Version`・`Homepage`）: 推奨: v1 は足さない（段階 4）。
12. `describe-package nem`（疑似パッケージの表示）: 推奨: v1 は無し。`nem.features()` で足りる。

（番号 4 は欠番。3 に統合した。）

## 15. 記録（根拠と、この文書で直した用語）

### 15.1 Emacs の確認（2026-12-02。gnu.org は並列の取得に HTTP 429 を返すため、1 ページずつ直列に取得）

**確認できたこと**（この文書を書いた時点で取得した）:

- [Startup Summary（elisp）](https://www.gnu.org/software/emacs/manual/html_node/elisp/Startup-Summary.html): 手順 6 `site-start`（`-Q` で飛ばす）・手順 7 early init file（`-q`・`-Q`・`--batch` では行わない）・手順 8 `package-activate-all`（`package-enable-at-startup` が nil、または `-q`・`-Q`・`--batch` では行わない）・手順 14 init file（同じ除外）・手順 15 default library。`-q`/`--no-init-file`: 「init ファイルも default ライブラリも読まない」。`-Q`/`--quick`: `-q --no-site-file --no-splash` と同じ。**早い段の名前は "early init file"・"init file" とだけ書かれ、`early-init.el` のファイル名はこのページに無い。**
- [Package Menu（emacs）](https://www.gnu.org/software/emacs/manual/html_node/emacs/Package-Menu.html): `M-x list-packages`・`?`/`RET` が `package-menu-describe-package`（`C-h P` に似る）・`i`・`d`・`x`・`U`・状態の語 `available`・`installed`・`built-in`・`obsolete`（`dependency` は状態ではない）。

**一次資料（Emacs のソース。2026-12-03 に直接読んだ。`https://raw.githubusercontent.com/emacs-mirror/emacs/master/lisp/…` の master）**:

- `lisp/emacs-lisp/package.el` 3127-3154 `package-menu-mode-map`（親は `tabulated-list-mode-map`）: `C-m`・`?` = `package-menu-describe-package`、`r` = `revert-buffer`、`d` = `package-menu-mark-delete`、`i` = `package-menu-mark-install`、`x` = `package-menu-execute`、`U` = `package-menu-mark-upgrades`、ほか `u`・`DEL`・`~`・`w`・`b`・`h`・`H`・`(`・`/ …`。**`g` と `q` は無い**。
- `package.el` 3323-3353 `package-menu-mode`（`tabulated-list-mode` の子）: `(setq revert-buffer-function 'package-menu--refresh-contents)`。読み直しは `revert-buffer` が `revert-buffer-function` を呼ぶ。
- `package.el` 3829 `(define-obsolete-function-alias 'package-menu-refresh 'revert-buffer "27.1")`。
- `lisp/emacs-lisp/tabulated-list.el` 235-247 `tabulated-list-mode-map`（親 `special-mode-map`）: `n`・`p`・`S`・`{`・`}` ほか。`g` 無し。
- `lisp/simple.el` 580-590 `special-mode-map`: `q` = `quit-window`、`SPC`・`S-SPC`・`DEL` = スクロール、`?`・`h` = `describe-mode`、`>`・`<`、**`g` = `revert-buffer`**。

**先の調査（2026-12-02）の内容を載せたもの**（この文書を書いた時点では HTTP 429 で再取得できず）:

- [Find Init](https://www.gnu.org/software/emacs/manual/html_node/emacs/Find-Init.html)（`~/.emacs.el`・`~/.emacs`・`~/.emacs.d/init.el`・`~/.config/emacs/init.el`）・[Lisp Libraries](https://www.gnu.org/software/emacs/manual/html_node/emacs/Lisp-Libraries.html)（`load-path`・`site-lisp`）・[User Lisp Directory](https://www.gnu.org/software/emacs/manual/html_node/emacs/User-Lisp-Directory.html)（`user-lisp-directory`・init より前・「パッケージのインストールより単純な仕組み」）・[Package Installation](https://www.gnu.org/software/emacs/manual/html_node/emacs/Package-Installation.html)・[Package Files](https://www.gnu.org/software/emacs/manual/html_node/emacs/Package-Files.html)（`package-user-dir`・`package-archives`・`package-check-signature`・`package-upgrade`・`package-load-list`）・[Simple Packages（elisp）](https://www.gnu.org/software/emacs/manual/html_node/elisp/Simple-Packages.html)（ヘッダ）。

**確認できなかったこと**（本文に Emacs の事実として書いた物のうち、取得で確かめていないもの）:

- `custom-file` を init ファイルが読む（`(load custom-file)`）こと自体は [Saving Customizations](https://www.gnu.org/software/emacs/manual/html_node/emacs/Saving-Customizations.html) で確認した。`-q` で `custom-file` が読まれるかを直接書いた文は確認できていない（§6.2 は推論）。
- `package-load-list` の `(foo nil)` の書き方・既定 `(all)`（先の調査の内容。今回は取得できず）。
- Package-Requires などの**続きの行**（`;;   `）の書き方・パッケージの名前はファイル名と合わせる規約（elisp の Simple Packages の内容として先の調査の記憶。今回は再取得していない）。
- `--no-site-lisp`・`-nsl`（§6.4 で「nem に site-lisp は無い」と書いただけ。Emacs 側の名前は確かめていない）。
- パッケージの署名が GnuPG の分離署名であること（§9.1。先の調査の内容。今回は再取得していない）。
- `describe-package` が**コマンド名そのもの**であること（Package Menu のページは `C-h P` が `describe-package` に似る、としか書いていなかった。メニュー内のコマンドは `package-menu-describe-package`）。

- `provide`・`featurep`・`require` の用語の出典（[Named Features](https://www.gnu.org/software/emacs/manual/html_node/elisp/Named-Features.html) の取得が HTTP 429 だった。§2・§5 の「feature」の対応は、一般に知られた意味で書いた）。
- `package-initialize`・`<名前>-autoloads.el`・`package-quickstart` の働き（名前の言及に留めた）。
- `early-init.el` の導入された版・User Lisp ディレクトリがいつの版から有るか。
- `user-lisp-directory` の処理と package の有効化の**どちらが先か**（§9.2 の起動の順は nem の推奨）。
- `package-upgrade-all` の挙動の細部（名前だけ引いた）。
- [Package Installation](https://www.gnu.org/software/emacs/manual/html_node/emacs/Package-Installation.html) の本文の再確認（`-q` で自動有効化されない件は Startup Summary の手順 8 で確認できた）。

### 15.2 nem の仕様・実装（読んだだけ）

仕様（nem.mac 72bc637）: [files-state](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md)（§1.1 置き場・§1.2 中身・§1.3 起動の順）・[js-api](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md)（§3 全体・§3.10 `platform`・§4 一覧・§5 読み込みの順・§7 同梱の JS）・[options-modes](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/options-modes.md)（§1.6 custom.json）・[conformance](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/conformance.md)（§2 台本と実行器）。nem.win: `src\core\Startup.cpp`・`src\core\JsPort.cpp`（`loadStartup`）・`src\app\main.cpp`・`include\nem\core\Editor.h`（`loadUserFiles`・`loadStartup`）・`js\worker.js`・`build.ps1`・`modes\`。

### 15.3 この文書で直した用語

用語を §2 の表にそろえるため、次を直した（意味は変えていない）:

- [spec-sync.md](spec-sync.md): S-68・S-70 の「同梱の拡張」→「同梱のパッケージ（built-in package）」。新しい S-71〜S-78。
- [spec-generate.md](spec-generate.md): 「JS の拡張」「拡張」→「パッケージ」「JS」。**内容の決定は変えていない**。
- [spec-versioning.md](spec-versioning.md): §8 の決まり（修正番号は実行ファイルを作り直したときだけ上げる）。
- issue #51 の題と本文。
