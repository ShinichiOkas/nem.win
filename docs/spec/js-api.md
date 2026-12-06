# JavaScript の API（共通仕様）

この章は、nem の言語（JavaScript）の**実行環境**と、グローバル `nem` の**すべての関数**を定める。
目標は「ある実装で動く JS（built-in package・user package。同梱の `scripts` ディレクトリの `*.js`、利用者の `<状態の置き場>/init.js`、`load-file` で読むファイル）が、別の実装でも**同じファイルのまま**同じ意味で動く」こと。どの JS エンジンを使うかは問わない。

**状態の置き場**: 利用者ごとの設定・状態を置くディレクトリ。具体の場所は実装が決める（OS 差分）。以後は `<状態の置き場>/init.js` のように書く。
**ホームの省略記法**: パスの引数で利用者のホームを表す書き方。具体の記号は実装が決める（OS 差分）。

規範の強さ:

- **必須** — 揃えないと JS の互換が壊れる
- **推奨** — 揃えるのが望ましい
- **固有** — OS ごと・実装ごとに違ってよい（満たすべき条件は書く。具体は実装が決める。OS 差分は osdepend）
- **現状** — 現時点の振る舞い（JS エンジンの橋渡しの都合で決まっているもの）。別の実装は真似なくてよいが、JS がこれに頼っていたら壊れる点を書く
- **未実装**・**未決** — まだ無い・決まっていない

コマンドの一覧（名前・引数・戻り値）は機械出力の `docs/spec/generated/commands.md`・`registry.json`、設定項目は `generated/options.md`、モードは `generated/modes.md`、キーは `generated/keys.md` にある。ここでは表を写さず、**JS から見た振る舞い**を書く。

---

## 1. 実行環境


### 1.1 エンジンと言語の版

- 実装はネイティブの **JS エンジン**を使い、JS の実行環境を 1 つ持つ。**Node.js ではない**。`require`・`process`・`fs`・`module`・`exports`・`Buffer`（Node の）は無い。
- **必須**: エディタ全体で **JS の実行環境（realm）は 1 つ**。同梱のファイル、`init.js`、`load-file`、`eval-expression`、JS のコマンド・フック・タイマーは、すべて同じグローバルを共有する。
- **必須**: ファイルは **classic script**（ES modules ではない）として評価する。トップレベルの `function`・`var`・`const`・`let` の名前と `globalThis` に足した名前は、後から読むファイルからも見える（例: `c-family.js` は即時関数の中から `globalThis.cSyntax`・`cIndent`・`withKeywords` を出すので、`init.js` から使える）。
  - ES modules（`import`/`export`）は**未実装**（docs/architecture.md AD-5 界面 11 に予定として載っているだけ）。
- **必須（言語機能の下限）**: 同梱のファイルと例が実際に使っている機能を、そのまま評価できること。次を満たせば足りる（版の番号ではなく機能で定める）:

  | 機能 | 使っている場所 |
  |---|---|
  | `const`/`let`、アロー関数、`for…of`、テンプレート文字列（複数行） | c-family.js・markdown.js（`mdStyle`）・hanoi |
  | `async`/`await`、`Promise` | hanoi-by-gemma4.js、async のコマンドの試験 |
  | 正規表現の後読み `(?<=…)`・`(?<!…)`、名前なしの後方参照 `\1`、`m`/`g` フラグ | markdown.js（`mdInline`・`mdBlocks`） |
  | 正規表現の文字クラスの中の非 ASCII の範囲（`u` フラグなし） | markdown.js（`mdSlug`） |
  | `String.prototype.repeat/startsWith/endsWith/trim`、`Object.assign`、`Object.keys`、`Array.prototype.map/concat/slice/indexOf/join/filter`、`JSON.parse`、`Math.*`、`parseInt` | 同梱のファイル全般 |
  | `globalThis`、即時関数 | 同梱のファイル全部（読み直しに強い形・§8.4） |

  JS エンジンは、後読みを含む ES2020 以降の機能を満たすこと。後読みに対応しないエンジンは**使えない**。

### 1.2 グローバルにあるもの・無いもの

| 名前 | 有無 | 規範 |
|---|---|---|
| `nem` | ある（§3） | 必須 |
| `ne` | `nem` と**同じオブジェクト**（`nem === ne` は `true`） | 必須（当面。旧名を使う JS のため） |
| `console.log(...)`・`console.error(...)` | ある。引数を `' '` でつないで `nem.message` に出す（エコー領域。§1.4） | 必須 |
| `console.warn`・`console.info` など | **無い**（`console` は `{log, error}` だけのオブジェクトで上書きされる） | 現状 |
| `setTimeout`・`clearTimeout`・`setInterval`（グローバル） | **無い**。タイマーは `nem.setTimeout` だけ | 必須（グローバルに足さない。JS がエンジン次第の関数に頼らないように） |
| `queueMicrotask`・`require`・`process`・`fetch`・`XMLHttpRequest` | 無い | 必須（足さない） |
| `window`・`document`・`location`・`name`・`top`・`self`（Web のページの大域の名前） | 無い（`typeof` が `"undefined"`）。実装の下にあるエンジンが Web のページの大域を持っていても、nem の JS からは見せない | 必須（2026-12-03。台本 `24-js-engine` が確かめる） |

`console` はエンジン由来のものを捨て、nem が `var console = {log: …, error: …}` で置き換える。各実装は同じ形に揃える（エンジンに組み込みの `console` があっても、`log`・`error` 以外を出さない）。

### 1.3 呼び出しの単位とマイクロタスク

- JS はすべて **UI の主スレッド**で走る。nem の側から JS に入る口は次の 6 つで、どれも同期に走り切る:
  1. 起動時の読み込み（§5）
  2. `load-file`（§6）
  3. `eval-expression`（§6）
  4. JS で定義したコマンドの本体・モードの `indent`・`preview`・マイナーモードの `toggled`・フック・プロジェクトの種類の `command`・AI の組の `system`
  5. `nem.setTimeout` のコールバック
  6. `nem.generate` の完了（解決・棄却。§3.11。2026-12-02 に足した）
- **必須**: nem から JS への 1 回の呼び出しが戻る**前に、マイクロタスク（Promise の反応）をすべて流し切る**。エンジンが API の呼び出しの戻りで自動に流すならそのまま、そうでなければ埋め込み側が明示的に流す（具体は osdepend）。
  - **入れ子（必須・2026-12-03 決定）**: マイクロタスクを流すのは**一番外の入口が戻るときだけ**である。JS の中から `nem.call` で JS のコマンドを呼んだ入れ子の呼び出しは、新しい入口ではなく、内側が戻るときにはマイクロタスクを流さない。したがって内側の `async` のコマンドが**すぐ失敗しても**、内側の呼び出しは null を返し（誤りにならない）、失敗は一番外の入口が戻るときにエコーへ `JS error（async）: <理由>` と出る（§3.4 の「すでに失敗していれば誤り」は一番外の入口の話）。
  - これに頼っているもの: `async` のコマンドの失敗の検出（§3.4 `defineCommand`）、hanoi の `await new Promise(r => nem.setTimeout(r, 500))` の連鎖（タイマーで `resolve` した後の `await` の続きが、同じタイマーの呼び出しの中で走り、その後で描き直される）。
- **実行時間の上限と中断（必須・2026-12-03 決定・AD-5 界面 12・追跡表 S-28）**: JS の 1 回の評価には時間の上限（30 秒。試験用に環境変数 `NEM_JS_TIMEOUT_MS` で縮められる）を設け、上限を超えた JS や `C-g` で中断した JS を打ち切ったあと、JS の実行環境を作り直して built-in・user・`init.js` を読み直し回復する。回復の最中にも止まったら諦めて以後の JS を無効にする。

### 1.4 `console.log` の行き先

`console.log("a", 1)` は `nem.message("a 1")` と同じ（エコー領域に `a 1`）。`Array.prototype.join.call(arguments, ' ')` なので、オブジェクトは `[object Object]`、`null`/`undefined` は空文字になる（`join` の規則）。ログのファイルや `*Messages*` には残らない（**現状**。`*Messages*` は未実装）。


---

## 2. 誤りの伝わり方


### 2.1 JS から nem へ（`nem.*` の関数が誤りを出すとき）

`nem.*` の関数の誤りの出し方は 3 通りある。**関数ごとの区分は必須**（§3 の各関数の「誤り」の欄）:

- **例外** — JS の `Error` を投げる（`try/catch` で捕まえられる。捕まえれば nem の側には何も出ない）。メッセージは nem の誤りの文言そのもの（例: `forward-char: 引数 count は integer です（"x"）`）。
- **エコーだけ** — 例外にせず、エコー領域に文言を出して戻る（`findFile`・`runCommand`・`keys`・`insert`）。JS からは失敗が見えない。
- **黙って** — 何も出さない（`gotoChar` の範囲外は端に寄せる、`readFile` は `null` など）。

### 2.2 nem から JS を呼んだ結果の誤り

JS の中で捕まえられなかった例外は、入口ごとに次のように扱う。文言の**接頭辞は必須**、その後ろ（エンジンの出すメッセージ）は**固有**:

| 入口 | 扱い | 文言 |
|---|---|---|
| どの入口でも（捕まえられなかった例外のすべて） | エコー領域に出す | `JS error: <例外の文字列>` |
| `eval-expression` | 戻り値（文字列）にする。コマンドは成功 | `JS error: <例外の文字列>` |
| `load-file` | コマンドの誤りにする（AI・MCP からは誤りとして見える） | `JS error（N 行目）: <例外の文字列>`（行が取れなければ `JS error: …`）。N は 1 始まり |
| 起動時の読み込み（同梱・`init.js`） | 読み込みは次のファイルへ続け、`init.js` まで読んだ後で**1 つの文言にまとめて**エコーに出す（エコーは 1 つしか出せないので）。宣言の時点で捨てた設定の値（§3.3）と、custom.json の読めなかったものも同じ文言に `／` でつなぐ | `JS の読み込みで誤り: <ファイル名>: <文言> / …`（`init.js` の誤りも入る・2026-11-29 に直した） |
| JS のコマンドの本体（同期の例外） | **コマンドの誤り**にする（`nem.call` の呼び手には例外、MCP・AI にはツールの誤り、キー・M-x ではエコー） | `JS error: <例外の文字列>` |
| JS のコマンドが返した Promise が**戻る時点で**失敗している | コマンドの誤りにする | `JS error（async）: <reject の理由の文字列>` |
| JS のコマンドが返した Promise が**戻った後で**失敗した（`await` の後・タイマーの後） | エコーに出す（コマンドはもう null を返している） | `JS error（async）: <reject の理由の文字列>`（2026-11-29 に直した） |
| `nem.setTimeout` のコールバック | エコーに出す。タイマーは 1 回きりなので続きは無い。コールバックが Promise を返した（async function）なら、その失敗も後からエコーに出す | `JS error（setTimeout）: <例外の文字列>`／Promise の失敗は `JS error（async）: …` |
| フック | そのフックを**外し**、エコーに出す。エディタは止めない | `<フック名> のフック <id> を外しました: JS error: …` |
| マイナーモードの `toggled` | 入り切りを戻し、**コマンドの誤り**にする（options-modes §2.7） | `JS error: …` |
| モードの `indent` | 字下げをあきらめ、エコーに出す（TAB は字下げの代わりにタブを入れる） | `indent: JS error: …` |
| モードの `preview`・AI の組の `system`・プロジェクトの種類の `command` | 呼んだコマンドの誤りになる（`command` は誤りなら「この種類ではない」扱い） | `JS error: …` |

- **必須**: `nem.*` の関数が例外を投げて、JS がそれを `try/catch` で捕まえた場合は、エコーにも何も出さない。
- **必須**: 例外の文字列は JS の `String(e)`（`Error: msg` の形）。
- 注意（**現状**）: 捕まえられなかった例外は、上の表の扱いに**加えて**、いつもエコーに `JS error: …` を出す（JS エンジンの未捕捉の例外の通知）。続く扱いがエコーを上書きすることがある。
- **必須**: JS のコマンドの本体・`nem.setTimeout` のコールバックが**返した** Promise の失敗は、いつ起きても `JS error（async）: <理由>` でエコーに出す（nem が `catch` を付けて見張る。2026-11-29 に直した）。
- **返していない** Promise の失敗（コマンドの中で `(async function () { … })()` と走らせて捨てたもの）は**どこにも出ない**（**現状**。JS エンジンによっては未処理の reject が知らされない）。JS は失敗を見せたい Promise を `return` するか `await` する（推奨）。実装も黙ってよい。

例（JS のコマンドの誤りが AI・MCP に見える）:

```js
nem.defineCommand("js-boom", function (args) { return args.missing.x; });
nem.defineCommand("js-async-boom", async function () { throw new Error("async bad"); });
```

```json
{"command": "js-boom"}
→ 誤り: "JS error: TypeError: <エンジンのメッセージ>"
{"command": "js-async-boom"}
→ 誤り: "JS error（async）: Error: async bad"
```

（`TypeError: ` の後ろの文言はエンジンごとに違う＝固有）

---

## 3. グローバル `nem` の API

### 3.0 全体の約束


- 関数は **42 個**（§3.1〜§3.9・§3.11・§3.12。2026-12-03 に `defineKeymap` を足した）と、値のプロパティ **`platform`**（§3.10。2026-11-29 に足した）・**`specVersion`**（§3.12。2026-12-02 に足した）の 2 つ。ここに無い名前は無い。API の版は機能ごとの版（`nem.features()`・§3.12）で表す。
- **位置の単位（必須）**: `nem.point()`・`nem.gotoChar(n)`・`nem.lineStart(n)`、およびコマンドの `start`/`end`/`pos` などの位置は、**バッファの先頭からの文字の数（0 始まり）**。ここでの「文字」は Unicode の**拡張書記素クラスタ**（`é`〈e＋結合アクセント〉も 👨‍👩‍👧 も 1 文字）。UTF-16 の単位**ではない**。
  - JS の文字列の添字・`.length` は UTF-16 の単位なので、書記素クラスタが 2 単位以上になる文字（サロゲート対・結合文字・絵文字の連結）を含む行では、`nem.point() - nem.lineStart(l)` と `nem.lineText(l).length` が食い違う。どの実装も書記素クラスタで数える（OS の文字列の内部の単位に寄せない）。ASCII と BMP の普通の文字（日本語の大半）では両者は一致する。
  - **必須**: JS の文字列の長さを位置に足す・位置と比べるときは `nem.charCount(text)`（§3.1）で数える。同梱の `markdown.js` はそうしている（2026-11-29 に直した）。
- **行の番号（必須）**: 0 始まり。行の区切りは `\n`（CRLF のファイルの読み書きは文字コードの章。`\r\n` を 1 文字として持つ場合も行の区切りとして数える）。
- **「いまのバッファ」**: `insert`・`point`・`gotoChar`・`bufferString`・`bufferName` は**選ばれている窓のバッファ**（ミニバッファを使っている最中はミニバッファ）。`lineText`・`lineCount`・`currentLine`・`lineStart`・`readFile`/`fileExists` の相対パスは**作業のバッファ**（ミニバッファを使っている最中は、ミニバッファを呼んだ窓のバッファ。それ以外は選ばれている窓のバッファ）。`currentLine` はポイントも作業の窓（ミニバッファを呼んだ窓）のものを使う（2026-11-29 に直した。行とポイントを同じバッファで数える）。ミニバッファの外では両者は同じ。
- **引数の型（必須・2026-12-03。追跡表 S-90 の項目 7。「型を変換する」としていた決定を改めた。Emacs の関数は型違いの引数に `wrong-type-argument` を出し、切り捨てて続けない。台本 `24-js-engine` が確かめる）**: 型違いの引数は **`TypeError`**（変換しない・何も変えない）。型違いとは、文字列を受ける引数に文字列でない値（`undefined`・`null`・数を含む）、整数を受ける引数に整数でない値（小数・`NaN`・`Infinity`・数に読める文字列・`undefined`）、関数を受ける引数に関数でない値、オブジェクトを受ける引数にオブジェクトでない値（配列・`null` を含む）を渡すこと。文言は `nem.<関数>: 引数 <名前> は <型> です（<値の JSON>）`（commands §4 の型違いと同じ形。型の名前は `integer`・`string`・`boolean`・`function`・`object`。値が JSON にならなければ `undefined` など JS の `String(v)`。例: `nem.gotoChar: 引数 n は integer です（"x"）`・`nem.message: 引数 text は string です（undefined）`）。`undefined`・`null` で省ける引数（`call` の `args`、`bindKey` の `options`、`defineCommand` の `doc`・`options`、`setOption` の `local`）は省略と同じ。同梱のファイルは正しい型でしか呼ばない（確かめ済み）。機能の版（§3.12）は上げない（仕様の版 0.x の間の修正）。

### 3.0.1 値の変換（JS ⇔ nem の値）

nem のコマンドの引数・戻り値・設定の値は **JSON と同じ 6 種**（null・真偽・**整数**・文字列・配列・オブジェクト）。JS との変換は次のとおり（`nem.call`・`defineCommand` の引数と戻り値・`setOption`/`getOption`・`defineOption` の `default`・モードの `options`）:

| JS → nem | 結果 | 規範 |
|---|---|---|
| `null` | null | 必須 |
| `undefined`（値そのもの） | null（`nem.call` の第 2 引数・`setOption` の値では「渡さない」と同じ） | 必須 |
| オブジェクトの中の `undefined` のプロパティ | **落とす**（無いのと同じ） | 必須 |
| `true`/`false` | 真偽 | 必須 |
| 整数の値の数（`3`、`3.0`、`2**40`） | 整数（64 ビット） | 必須 |
| 小数の数（`1.5`）・`NaN`・`Infinity` | **変換できない**。それを含む値**全体**が変換できない（下記） | 必須（小数は無い） |
| 文字列 | 文字列 | 必須 |
| 配列 | 配列（穴は null） | 必須 |
| 普通のオブジェクト | オブジェクト（キーは文字列） | 必須 |
| 関数 | 空のオブジェクト `{}` | 現状（頼らない） |
| `Date`・その他のホストのオブジェクト | 変換できない | 現状 |

変換できないときの扱いは関数ごとに違う（**現状**）: `nem.call` は悪い値の場所を言う例外 `"<名前>: 引数 <鍵> の <値>（数は整数だけ）"`（入れ子は `a.b[0]` の形。小数・`NaN`・`Infinity`。2026-11-29 に直した）、`setOption` は null として型の検査に回る（ふつう型の誤りの例外）、`defineCommand` の戻り値は null、`defineOption` の `default` は null。

| nem → JS | 結果 |
|---|---|
| null | `null` |
| 真偽・整数・文字列 | `boolean`・`number`・`string` |
| 配列・オブジェクト | 新しい配列・オブジェクト（写し。書き換えても nem には返らない） |

真偽の扱い（**必須**）: nem の真偽は JSON の `true`/`false`。Emacs 流の `t`/`nil` の表記は、`M-x set-option` の文字列入力と describe 系の表示のためだけのもので、JS には出ない。

---

### 3.1 バッファとポイント


#### `nem.message(text: string): void`
エコー領域に `text` を出す（前の文言を置き換える）。誤り: なし。中身はコマンド `message {text}`（非対話。ad1-commands §8.1）。
文言は `message` の履歴として `*Messages*` に残る（concepts §10。2026-12-03 に決定。S-88）。

#### `nem.insert(text: string): void`
**打った文字と同じ経路**で `text` を挿入する（**必須**: 次の性質を揃える）。中身は `self-insert-command {text}` を**対話の経路**で走らせる:
- ポイントの位置に挿入し、ポイントを挿入した後ろへ動かす。
- `auto-fill-mode` が入っていれば折り返す。`text` が 1 文字でモードの `electric` の文字なら行を字下げし直す（例: c-mode で `nem.insert("}")`）。
- `text` が 1 文字で、キーの前置き（`C-x` の後など）や前置引数（`C-u`）の途中・インクリメンタル検索の途中・端末の文字モードなどでは、文字の入力として扱われる（その状態の処理に渡る）。
- 連続する `nem.insert` は 1 つの取り消しの単位にまとまることがある（`self-insert-command` の連続）。
- 誤り: 読み取り専用のバッファでは挿入せず、エコーに `Buffer is read-only: <名前>` を出す（**例外にならない**。外で書き換わっていても読み取り専用が先: Emacs は `barf-if-buffer-read-only` が `prepare_to_modify_buffer` の外の書き換えの確かめより先）。読み取り専用でなく、外で書き換わったファイルのバッファ（files-state §3.3）へは、問いを出さず（JS は答えを待てず、問いを残して先へ進むと後の `y` で遅れて挿入されるため）、エコーに `<ファイル名> changed on disk; edit not confirmed` を出して何も挿入しない（同じく**例外にならない**。`nem.call("insert", …)` は例外）。戻り値なし。
- 推奨: 単に文字列を入れたいだけなら `nem.call("insert", {text})` を使う（こちらは electric・auto-fill を通らず、新しいポイントを返し、誤りは例外）。

#### `nem.point(): number`
いまのバッファのポイント（§3.0 の文字の単位・0 始まり）。

#### `nem.gotoChar(n: number): void`
ポイントを `n` へ動かす。範囲の外は `0`〜`バッファの長さ` に寄せる（**黙って**）。中身はコマンド `goto-char {position: n}`（非対話。「いまのバッファ」〔§3.0〕を対象にする）。

#### `nem.bufferString(): string`
いまのバッファの全文（改行は `\n`）。大きなファイルでも全文を返す。

#### `nem.bufferName(): string`
いまのバッファの名前（`*scratch*`、`foo.c`、`foo.c<2>` など）。

#### `nem.lineText(line: number): string`
作業のバッファの `line` 行目（0 始まり）の文字列。改行を含まない。範囲の外は端の行に寄せる（負なら 0 行目、大きすぎれば最後の行）。

#### `nem.lineCount(): number`
作業のバッファの行の数。空のバッファは 1、末尾が改行で終わるバッファは最後に空の行を 1 つ数える（`"a\n"` は 2 行）。

#### `nem.currentLine(): number`
作業の窓のポイントのある行の番号（0 始まり）。作業のバッファで数える（§3.0）。

#### `nem.charCount(text: string): number`
`text` を**位置の単位（書記素クラスタ）**で数えた長さ（**必須**。2026-11-29 に足した）。`nem.charCount("a😀é👨‍👩‍👧")` は 4（`.length` は 12。é が合成済みの 1 字のとき）。JS の文字列から位置を求めるときに使う（`nem.lineStart(l) + nem.charCount(prefix)`）。誤り: なし。どの実装も同じ数え方（Unicode の拡張書記素クラスタ）で数える。

#### `nem.lineStart(line: number): number`
`line` 行目の先頭の位置。範囲の外は端の行に寄せる。

#### `nem.setBufferText(name: string, text: string): void`
名前 `name` のバッファの中身を `text` で**丸ごと置き換える**。無ければ作る（新しいバッファのディレクトリは作業のバッファのものを受け継ぐ）。中身はコマンド `set-buffer-text {name, text}`（非対話。ad1-commands §8.1）。**必須**の性質:
- いまのバッファ・窓・ポイントの選択を**変えない**（タイマーで描き直すアニメーションが、利用者が別のバッファに居ても他のバッファを壊さないため。AI の組の指示もこれを前提にしている）。
- 読み取り専用のバッファでも書ける（読み取り専用の印は元に戻す）。
- 書いた後の変更の印（追跡表 S-48。Emacs の `insert`・`erase-buffer` は `MODIFF` を進める）: **ファイルを訪れているバッファは「変更あり」**（`modified = true`。`insert` と同じ。保存で下ろす）。**ファイルの無い特殊なバッファ**（`*Hanoi*`・`*Tick*` など描画に使う物）は「変更なし」（`modified = false`。Emacs のモードラインの `*` とは違うが、描画用の書き換えという本 API の定め）。印は `set-buffer-modified-p {flag}` で変えられる。
- 誤り: なし。
- 取り消しの記録に残るか: 未決（現状は通常の削除・挿入として記録される）。

例（アニメーションの 1 コマを描く）:
```js
nem.setBufferText("*Hanoi*", "  ==     |      |   \n Peg 0  Peg 1  Peg 2\n");
```

#### `nem.findFile(path: string): void`
コマンド `find-file {path}`（非対話。ad1-commands §8.1）と同じくファイルを開いて（無ければ新しいバッファ）、選ばれている窓に出す。ホームの省略記法と、作業のバッファのディレクトリからの相対パスを解く。モードとフック（`<mode>-hook`・`find-file-hook`）は窓に出した後で走る（`find-file` と同じ順。2026-11-29 に直した）。
誤り: **エコーだけ**（例外にしない）。誤りを知りたいときは `nem.call("find-file", {path})` を使う（こちらは例外）。

---

### 3.2 コマンド


#### `nem.call(name: string, args?: object): any`
コマンド `name` を**構造化して**呼び、戻り値を返す（AD-1・AD-2。MCP・AI のツールコール・マクロの再生と同じ経路）。対話（ミニバッファでの問い）はしない。
- `args` は省略・`undefined`・`null` なら `{}`。オブジェクト以外（配列・文字列・数）は例外 `"<name>: 引数はオブジェクトで渡す"`。変換できない値（§3.0.1）を含むときは例外 `"<name>: 引数 <鍵> の <値>（数は整数だけ）"`（例: `forward-char: 引数 count の 1.5（数は整数だけ）`。2026-11-29 に直した）。
- 引数の検査（**必須**。`registry.json` の宣言に従う）:
  - 宣言に無い引数名 → 例外 `"<name>: 知らない引数 <k>"`
  - 型が違う → 例外 `"<name>: 引数 <k> は <型> です（<値の JSON>）"`（型の名前は `integer`・`string`・`boolean`・`array`・`object`。`any` は何でも受ける）
  - 必須の引数が無い → 例外 `"<name>: 引数 <k> が要ります"`
  - 値が `null` の引数は「渡さない」と同じ（既定値が入る）
- 無いコマンド → 例外 `"<name> は定義されていません"`。未実装のコマンド → 例外 `"未実装: <name>"`。読み取り専用のバッファで書き換えのコマンド → 例外 `"Buffer is read-only: <バッファ名>"`。
- 戻り値: コマンドの戻り値を §3.0.1 の規則で JS の値にしたもの。戻り値の無いコマンドは `null`。
- 入れ子に呼べる（JS のコマンドの中から `nem.call` してよい）。入れ子の呼び出しはキーボードマクロに記録されない（いちばん外側の対話の呼び出しだけが記録される）。

```js
nem.call("insert", {text: "abc"});          // → 3（新しいポイント）
nem.call("buffer-info").size;               // → 3
nem.call("switch-to-buffer", {name: "*Hanoi*"});
nem.call("forward-char", {count: "x"});     // 例外: forward-char: 引数 count は integer です（"x"）
```

#### `nem.commands(): object[]`
実装済みの全コマンドのツール定義（名前の順）。各要素は MCP・LLM のツール定義と同じ形（**必須**）:
```json
{"name": "forward-char",
 "description": "…（戻り値があれば \"\\n戻り値: …\" を足す）",
 "input_schema": {"type": "object",
                  "properties": {"count": {"description": "…", "type": "integer", "default": 1}},
                  "required": []}}
```
`type` は引数の型が `any` のとき省く。`default` は既定値が null でないときだけ。未実装のコマンドは含まない。

#### `nem.runCommand(name: string): void`
コマンドを**対話で**走らせる（`M-x name` と同じ。前置引数〈C-u〉を消費し、足りない引数はミニバッファで尋ねる。キーボードマクロに記録される）。ミニバッファで尋ねる場合は、答えを待たずに戻る。
誤り: **エコーだけ**（`"<name> は定義されていません"` など）。

#### `nem.keys(sequence: string): void`
キー列を 1 つずつ打ったものとして流す（台本・テスト用）。キー列の書き方は `generated/keys.md` とキーの章（`"C-x 2"`、`"M-x"`、`"RET"`、`"C-c C-c p"`）。文字を打つには `nem.insert` を使う（`nem.keys` に普通の文字を書いた場合も 1 文字のキーとして流れる）。
誤り: **エコーだけ**。

#### `nem.bindKey(sequence: string, command: string, options?: {keymap?: string, when?: string}): void`
キー表に割り当てる。`keymap` の省略は **`global`**（全体のキー表。モードのキー表より優先が低い。優先順位はモードの章）。前置き（`C-c`）の下の表は必要なら作る。同じキーは上書き。`command` が存在するかは**検めない**（打ったときに `"<名前> は定義されていません"`）。空のキー列は何もしない。
- `keymap`: キーマップの名前（`global`・`minibuffer`・`terminal`、**メジャーモードの名前**〔そのモードのキーマップ〕、`nem.defineKeymap` で作った名前）。無い名前は例外 `"bindKey: キーマップ <名前> がありません（nem.defineKeymap で作る）"`。
- `when`: 割り当ての条件（閉じた語彙。いまは `prefix-not-integer`＝前置引数がまだ整数でないとき）。偽のとき、その行は割り当てが無い物として引く。知らない語は例外 `"bindKey: when は prefix-not-integer だけです: <語>"`。
- 第 3 引数を省いた呼び出しは今までどおり（機能 `command` 1.1 での追加。小版）。

```js
nem.bindKey("C-c h", "hello");
nem.bindKey("C-c h", "hello", {keymap: "global"});
```

#### `nem.defineKeymap(name: string, spec: {parent?: string, keys?: object}): void`
キーマップを作り、割り当てを足す（AD-1・AD-5。キーの割り当てはコアでなく宣言）。同じ名前を後から呼ぶと足す・上書きする（`parent` は付け替わる）。`keys` は `{キー列: コマンド名}`。
- `parent`: 既にあるキーマップの名前。引きは、このキーマップに無ければ親へ続く。無い親・自分自身・輪になる親は例外。**`name` がメジャーモードの名前のときは、そのモードのキーマップ**（登録簿 `majorModes` の `keymap`）に足し、`parent` は付けられない（例外。モードの親を使う）。モードの定義（名前・親・説明・フック）は実装が持ち、キーの割り当てはこの宣言（AD-1・AD-5。ad1-commands §5.5 の 3）。モードの `defineMajorMode` を後から呼ぶとキーマップは作り直される（`keys` の指定が勝つ）
- `keys` の値が文字列でない・`name` が空・どれか 1 つでも読めないときは例外で、キーは何も足さない。
- 起動時、同梱の `bindings.js`（§7.11）が `global`・`minibuffer`・`terminal` の既定の割り当てをこれで宣言する。宣言は起動時に 1 回評価されて本体のキーマップに入り、打鍵のたびに JS は呼ばれない。利用者の `init.js` は同じ API で付け替える（宣言の後に読まれるので勝つ）。
- 機能 `command` 1.1（小版）。

#### `nem.defineCommand(name: string, fn: (args: object) => any, doc?: string, options?: {returnType?: string}): void`
JS の関数をコマンドとして登録する（M-x・キー・`nem.call`・MCP・AI のツール・キーボードマクロ、すべてから呼べる。AD-1・AD-2）。同じ名前は置き換える（組み込みのコマンドも置き換えられる）。
- `doc` を省いた（`undefined`・`null` を含む）ときの説明は `"JavaScript で定義"`。文字列でない値（数・オブジェクトなど）は §3.0 の型違いで `TypeError`（既定の説明にしない）。
- **`options.returnType`（追跡表 S-56。省略可）**: 登録簿の `returnType`（commands §11.0。型の名前 `integer`・`string`・`boolean`・`array`・`object`・`any`・`null` か、`|` でつないだもの）。**書かなければ `any`**（Lisp の関数と同じく何を返してもよい。値を返さないと分かっているコマンドだけ `"null"` と書く）。同じ名前が共通仕様の登録簿にあるとき（同梱の JS が定義するコマンド）は、書かなければ登録簿の型のまま（既存の `null` は変えない）。型でない文字列・文字列でない値は例外。
- **引数の形（必須）**: 登録されるコマンドの引数は **`args`（型 object・省略可・既定 null）の 1 つだけ**。`fn` は `args` の中身を第 1 引数で受ける。省略時は空のオブジェクト `{}`（`undefined` ではない）。
  - したがって外から引数を渡すときは **`args` で包む**:
    ```js
    nem.call("hanoi", {args: {disks: 4}});      // fn は {disks: 4} を受ける
    nem.call("hanoi");                          // fn は {} を受ける
    ```
    ```json
    MCP / call-command: {"name": "hanoi", "args": {"args": {"disks": 4}}}
    ```
  - 引数を個別に宣言する形（`defineCommand(name, {params: …, returns: …}, fn)` のような）は**未実装**（AD-5 界面 6 に予定）。どの実装も当面は上の 1 引数の形だけを持つ（**必須**: 同じ形でないと、ツール定義とマクロの記録が食い違う）。
  - 対話（M-x・キー）で呼ぶと引数を尋ねず、`{}` で呼ぶ。前置引数（C-u）は渡らない。
- **戻り値（必須）**: `fn` の戻り値を §3.0.1 で nem の値にしたものがコマンドの戻り値。`undefined`・`null`・変換できない値は null。
- **Promise を返したとき（async function を含む・必須）**: コマンドは**待たずに** null を返す。ただし、§1.3 のマイクロタスクを流した時点で Promise が**すでに失敗していれば**、コマンドの誤り `JS error（async）: <理由>` にする。後から（`await` の後・タイマーの後で）失敗したものは、そのときエコーに `JS error（async）: <理由>` と出す（2026-11-29 に直した）。
- **誤り**: `fn` が投げた例外はコマンドの誤り `JS error: …`（§2.2）。
- コマンドの本体がバッファを書き換えたら、領域の強調（transient-mark）をやめる（組み込みのコマンドと同じ）。
- 記録: キーボードマクロには `{name, args}` として記録される（引数を渡したときだけ `args` が入る）。

```js
nem.defineCommand("js-args", function (args) { return "n=" + (args.n || 3); }, "doc of js-args");
// nem.call("js-args")               → "n=3"
// nem.call("js-args", {args: {n: 5}}) → "n=5"
```

---

### 3.3 設定項目（AD-5 界面 1）


#### `nem.defineOption(spec: object): void`

| 鍵 | 型 | 必須 | 意味 |
|---|---|---|---|
| `name` | string | ✓ | 項目の名前（kebab-case） |
| `type` | string | | `integer`・`string`・`boolean`・`array`・`object`・`any` のどれか。省けば `default` の型から決める（`default` が null・省略なら `any`） |
| `default` | 値 | | 既定値（省けば null）。`type` に合わなければ例外 |
| `doc` | string | | 説明（省けば空） |
| `scope` | string | | `"buffer"` ならバッファごとに上書きできる。それ以外・省略は `"global"` |
| `group` | string | | customize の組（省けば `"user"`） |

- 同じ名前は**宣言を置き換え、設定済みの値は残す**（`load-file` で読み直しても利用者の値が消えない）。
- `<状態の置き場>/custom.json` に、まだ宣言されていない項目の値が書いてあっても、起動時に値として保持しておき、後で JS が宣言した時点で効く（**必須**。JS で宣言する項目〈`c-basic-offset` など〉も customize で保存できるため）。**宣言した時点で型を検め**、合わなければその値を捨て（保存の対象からも外れる）、エコーに `型の合わない設定の値を捨てました: <name>（<JSON> は <型> ではない）` と出す。起動中に捨てたものは §2.2 の起動のまとめの文言にも入る（**必須**。2026-11-29 に直した）。同じ名前を別の型で宣言し直したときも同じ。
- 宣言を置き換えて**既定値だけ**を変えるのは、利用者の値を変えない方法として使える（全体の値は custom.json に保存されるが、既定値は保存されない）。同梱の `grep.js` はこれで `grep-command` の既定を rg にする（§7.3）。
- 誤り（例外）: `"defineOption: name が要ります"`、`"defineOption: type は integer・string・boolean・array・object・any のどれか: <値>"`、`"<name>: 既定値 <JSON> は <型> ではありません"`。

```js
nem.defineOption({name: "c-basic-offset", type: "integer", default: 4, scope: "buffer", group: "c",
                  doc: "C 系のモードの字下げの幅（桁数）"});
```

#### `nem.setOption(name: string, value: any, local?: boolean): void`
値を設定する。`local` が真なら作業のバッファにだけ効かせる（`scope: "buffer"` の項目だけ）。値は §3.0.1 で変換。
誤り（例外）: `"設定項目がありません: <name>"`、`"<name> は <型> です（<JSON>）"`、`"<name> はバッファごとに設定できません"`。
設定すると表示を更新する（`font-size` などは即座に効く）。`custom.json` には書かない（保存は `M-x save-options`・customize）。

#### `nem.getOption(name: string): any`
値を返す。解決の順は **作業のバッファのバッファごとの値 → 全体の値 → 既定値**（バッファごとの値は `scope: "buffer"` の項目だけ）。
誤り（例外）: `"設定項目がありません: <name>"`。

---

### 3.4 モード（AD-5 界面 2・3）


モードの仕組み（キーの優先順位・親子・フックの順・ファイル名からの選択・バッファごとの値の消し方）はモードの章と `generated/modes.md`。ここでは JS の宣言の形を書く。

#### `nem.defineMajorMode(spec: object): void`

| 鍵 | 型 | 意味 |
|---|---|---|
| `name` | string（必須） | モードの名前（`c-mode` など）。**同じ名前のコマンド**も定義される（`M-x c-mode`・説明は `"<lighter> モードにする。<doc>"`） |
| `lighter` | string | モードラインの名前（省けば `name`） |
| `doc` | string | 説明 |
| `parent` | string | 親のモード。省けば `fundamental-mode`。登録されていない親は例外 `"<name>: 親のモードがありません: <親>"` |
| `extensions` | string[] | 拡張子（`"c"` か `".c"`）。`\.c$` の正規表現に直して `filePatterns` に足す |
| `filePatterns` | string[] | ファイル名（パスを除いた名前）に当てる**正規表現（ICU の書き方・大文字小文字を区別しない）**。読めない正規表現は例外 |
| `options` | object | モードに入ったときのバッファごとの値（`{"tab-width": 4}`）。宣言されていない項目の名前は無視する |
| `keys` | object | モードのキー表（`{"C-c C-b": "c-insert-block"}`）。値はコマンド名の文字列 |
| `electric` | string | 打つと行を字下げし直す文字の集まり（`"}"`） |
| `electricWhen` | object | 1 文字 → 正規表現（ICU）。打った後の行が合うときだけ字下げし直す（2026-12-02。options-modes.md §2.9・§4.1） |
| `indent` | function(line) → number | 行 `line`（0 始まり）の字下げの**桁**を返す。TAB・RET・electric のときだけ呼ぶ。数以外を返せば字下げを変えない。空白の書き換え（`tab-width`・`indent-tabs-mode` に従う）は nem がする |
| `syntax` | object | 色付けの規則（下記）。読めない正規表現などは例外 `"<name>: <文言>"`（そのときモードは登録しない） |
| `preview` | function(text, directory) → string | プレビュー（`M-x preview-buffer`）の HTML を返す。`text` はバッファの全文、`directory` はバッファのディレクトリ。文字列以外を返せば誤り `"<name>: preview は文字列（HTML）を返す"` |
| `revert` | function(buffer) → void | `revert-buffer` が呼ぶ読み直し（引数はバッファの名前。Emacs の `revert-buffer-function`）。バッファが自分の読み直し（Dired・`*compilation*` など）を持たなければ、モードの列（子→親）の最初の `revert` を呼ぶ（packages.md §6.2。機能 `mode` 1.1） |

- 親子で受け継ぐもの（**必須**）: キー表（子が先に引かれる）、`options`（親から順に入れ、子が上書き）、フック（`<親>-hook` → `<子>-hook` の順に走る）、`indent`・`syntax`・`preview`・`revert`（子から親へたどって最初にあるもの）。
- 同じ名前で定義し直すと、そのモードのバッファに新しい定義を当て直す（`options` の入れ直し・フックも走る）。ファイル名の表は、そのモードの古い項目を消して新しい項目を足す。
- ファイル名からモードを選ぶとき、**後から登録した表の項目が先**に当たる（**必須**: `init.js` で同じ拡張子を別のモードに向けられる）。
- `keys` の値に文字列でないものがあれば例外 `"<name>: keys の値はコマンド名（文字列）: <キー> = <JSON>"`、`keys` がオブジェクトでなければ例外 `"<name>: keys はオブジェクト（キー → コマンド名）"`。どちらもモードを登録しない（**必須**。2026-11-29 に直した。以前は `keys` 全体を黙って無視した）。`defineMinorMode` の `keys` も同じ。
- 黙って起きること（**現状**）: `options` の値が変換できない（小数など）と null になる。`indent`・`preview` に関数でないオブジェクトを渡すと、呼んだときに誤りになる。

**`syntax` の形（必須。宣言だけで、行に当てる処理は nem の本体）**:

| 鍵 | 型 | 意味 |
|---|---|---|
| `lineComment` | string か string[] | 行コメントの始まり（`"//"`） |
| `blockComment` | [開き, 閉じ] | ブロックコメント（2 つでなければ例外） |
| `strings` | string | 文字列の区切りの文字の集まり（`"\"'"`） |
| `escape` | string | エスケープの文字（先頭の 1 文字。既定 `\`） |
| `numbers` | boolean | 数を `number` の顔で塗るか（既定 true） |
| `wordChars` | string | 語に使える記号（`_` のほか。JS の `"$"`） |
| `keywords` | {顔の名前: 語の配列} | 語 → 顔（`{keyword: ["if", …], type: [...]}`）。配列でない値・文字列でない語は例外 `"<name>: keywords の値は語（文字列）の配列: <顔>"`・`"<name>: keywords の語は文字列: <顔> の <語>"`（2026-11-29 に直した。以前は全体を黙って無視した） |
| `patterns` | 配列 | `{match, face, group?}` か `{match, faces: {"1": 顔, "2": 顔}}`。`match` は **ICU の正規表現で、`^`・`$` は行ごと**（anchorsMatchLines）。コメント・文字列・キーワードの付いていない所にだけ当たる |
| `exclusive` | boolean | 先に当たった `patterns` を優先する（後の規則は塗られた所を塗らない） |
| `codeBlock` | object | `{begin, end, languageGroup, face, fenceFace, aliases}`。`begin`・`end` は ICU の正規表現（**フラグなし**）。中を言語のモードの規則で色付けする（Markdown の ``` ）。言語の名前 → モードは `aliases` → `x.<言語>` のファイル名で選ばれるモード → `<言語>-mode` の順 |

- **正規表現は 2 種類ある（必須）**: モードの関数の中で JS が使う正規表現は**JS の RegExp**。`syntax.patterns[].match`・`codeBlock.begin/end`・`filePatterns` は**文字列として nem に渡し、ICU の正規表現**として解く（エンジンの外）。実装は後者を ICU か、ICU と同じ書き方を受ける正規表現で解く。markdown.js はこの中で後読み `(?<=\S)`・`(?<![*\w])`・先読み・後方参照 `\1`・`\s`・`\w` を使う。
- `faces` の鍵は組の番号の**文字列**（0 以上の整数）、値は顔の名前の文字列。当てる順は**組の番号の数の順**（`"2"` は `"10"` より先。**必須**。2026-11-29 に直した）。番号でない鍵・文字列でない値は例外。
- 顔の名前は `setFace` の顔（§3.6）。

#### `nem.defineMinorMode(spec: object): void`

| 鍵 | 型 | 意味 |
|---|---|---|
| `name` | string（必須） | 名前。同じ名前のコマンドができる（引数 `arg`: integer・省略可。1 以上で入れる、0 以下で切る、省略で反転。入り切りの後でエコーに `"<name> enabled"`/`"<name> disabled"`） |
| `lighter` | string | モードラインの名前（省けば空＝出さない） |
| `doc` | string | 説明 |
| `keys` | object | キー表（メジャーモードより優先） |
| `global` | boolean | 真なら全部のバッファで一緒に入り切りする |
| `toggled` | function(on: boolean) | 入れた・切ったときに呼ぶ |

入り切りの後で `<name>-hook` を走らせる。誤り（例外）: `"defineMinorMode: name が要ります"`。

#### `nem.highlight(code: string, lang: string): string`
`code` を言語 `lang` のモードの `syntax` で色付けした **HTML の断片**を返す（プレビュー用）。
- 言語の名前 → モード: `x.<lang>` のファイル名で選ばれるモード → `<lang>-mode`（小文字にして引く）。見つからなければエスケープだけした文字列。
- 形（**必須**）: 色の付いた区間を `<span class="f-<顔の名前>">…</span>` で包む。`&`・`<`・`>` をエスケープする（`"` はしない）。改行はそのまま `\n`。色の無い区間は包まない。
- 例: `nem.highlight("int x;", "c")` → `<span class="f-builtin">int</span> x;`（見た目が同じ顔は名前の順で最初の名前になる。options-modes §3.5）

---

### 3.5 フック（AD-5 界面 4）


#### `nem.addHook(hook: string, id: string, fn: (bufferName: string) => void): void`
フック `hook` に関数を足す。**同じ `hook` と `id` のものは置き換える**（`load-file` で読み直しても重ならない・**必須**）。足した順に走る。`fn` は対象のバッファの名前を受ける。

#### `nem.removeHook(hook: string, id: string): void`
外す。無ければ何もしない。

いま nem が走らせるフック（**必須**）:

| フック | いつ |
|---|---|
| `find-file-hook` | ファイルを開いてバッファを作った後 |
| `after-save-hook` | バッファを保存した後 |
| `<メジャーモード名>-hook` | バッファのメジャーモードを決めた後。親 → 子の順（c-mode のバッファでは `fundamental-mode-hook` → `prog-mode-hook` → `c-mode-hook`） |
| `after-change-major-mode-hook` | 上の後に、どのモードでも |
| `<マイナーモード名>-hook` | 入り切りした後（入れたときも切ったときも） |

JS が `nem.defineMajorMode`・`nem.defineMinorMode` で定義したモードの `<mode>-hook` も、組み込みのモードと同じく走り、登録簿（`generated/registry.json`）の `hooks` に載る（**必須**。例: `doctor-mode-hook`・`package-menu-mode-hook`・`tetris-mode-hook`）。

誤りを投げたフックは**その場で外す**（§2.2）。コマンドの前後・変更の前後・アイドルのフックは**未実装**（AD-5 界面 4 に予定）。

```js
nem.addHook("c-mode-hook", "my-c", function (name) { nem.setOption("c-basic-offset", 2, true); });
```

---

### 3.6 見た目（AD-5 界面 9）


#### `nem.setFace(name: string, spec: object): void`
顔 `name` の見た目を**丸ごと**置き換える（省いた鍵は既定に戻らず「なし」になる）。色付け済みのバッファは塗り直す。**同梱の JS（built-in package）の評価の中で呼ぶと、その値は顔の「既定」の宣言になる**（customize の `[既定]`・`r`〔既定に戻す〕・保存する `@faces` の比べる相手。利用者の変更ではない）。user package・`init.js`・実行中の呼び出しは変更になる。`custom.json` の `@faces` は同梱の `faces.js` の評価の直後に当たるので、既定の宣言より後に勝つ（機能 `face` 1.1・§5）。

| 鍵 | 型 | 意味 |
|---|---|---|
| `fg` | 0〜255 の整数・`"#rrggbb"`・`"@名前"` | 文字の色。0〜15 は外観（明暗）に合わせた 16 色、16〜255 は xterm の 256 色。`"@名前"` はシステムの色（`@link`・`@secondary`・`@code-bg` など。名前の一覧と実装での対応は見た目の章）。数字の文字列（`"12"`）は受けない |
| `bg` | 同上 | 背景の色 |
| `bold`・`italic`・`underline`・`strike`・`dim`・`inverse` | boolean | 省けば false。`strike` は打ち消し線（2026-11-29 に足した）。`dim` は薄く（淡い文字）、`inverse` は前景と背景の入れ替え（端末の画面の SGR 2・7 と同じ。conformance.md の `faces.style` にも載る） |

- 誤り（例外・**必須**）: `fg`・`bg` が上のどれでもない（`null`・省略は「なし」） → `'setFace: <fg|bg> は 0〜255 の整数・"#rrggbb"・"@名前" のどれか（<JSON>）'`。例外のときは顔を変えない（2026-11-29 に直した。以前は `bg` の誤りを黙って無視した）。
- 顔の名前の一覧（組み込み）: `comment`・`string`・`keyword`・`type`・`constant`・`number`・`function-name`・`preprocessor`・`builtin`・`variable`・`error`・`warning`・`error-location`・`bold`・`italic`・`strike`・`markup`・`code`・`code-block`・`link`・`url`・`heading-1`〜`heading-4`・`quote`・`list-marker`・`checkbox`・`checkbox-done`・`table`・`hr`。知らない名前を `setFace` すると新しい顔になる（`syntax` で使える）。

```js
nem.setFace("keyword", {fg: "#ff0000", bold: true});
```

#### `nem.setModeSyntax(mode: string, syntax: object): void`
（2026-11-30 に追加）

在るメジャーモード（コアが宣言したモードを含む）の**色付けの規則だけ**を丸ごと置き換える。キー・親・フック・設定の既定は変えない。色付け済みのバッファは塗り直す。`syntax` の形は `defineMajorMode` の `syntax`（§3.4）と同じ。同梱の `project-types.js`（compilation-mode）と `grep.js`（grep-mode）が使う。

- 誤り（例外・**必須**）。どれも何も変えない: モードが無い → `setModeSyntax: <モード>: モードがありません: <モード>`／`syntax` がオブジェクトでない → `setModeSyntax: <モード>: syntax はオブジェクト`／中身の誤り → `setModeSyntax: <モード>: <defineMajorMode の syntax の誤りの文言>`。

#### `nem.setSurvivalCard(card: object): void`
（2026-11-30 に追加）

操作一覧（`help-with-tutorial`・`<f1> t`）の中身を丸ごと置き換える。形: `{title?: string, intro?: string, sections: [{title: string, items: [[コマンド名, 説明], …]}], preferredKeys?: {コマンド名: [キー, …]}}`。`title` を省くと `nem Survival Card`、`intro` を省くと 2 行目を出さない。コマンドが登録されていなくても受ける（一覧では `（なし）` になる）。

- 誤り（例外・**必須**）。どれも前の一覧を変えない: `title は文字列`・`intro は文字列`・`sections は [{title, items}] の配列`・`区分には title（文字列）が要ります`・`<区分>: items の各項目は [コマンド, 説明]（文字列 2 つ）`・`preferredKeys はオブジェクト（コマンド → キーの配列）`・`preferredKeys の値はキー（文字列）の配列: <コマンド>`（それぞれ前に `setSurvivalCard: ` が付く）。

---

### 3.7 プロジェクト・ファイル（AD-5 界面 8）


#### `nem.defineProjectType(spec: {name, markers, command}): void`
`M-x compile` の既定のコマンドを決める「プロジェクトの種類」を足す。
- `name`（string）・`markers`（空でない string[]）は必須。無ければ例外 `"defineProjectType: name と markers が要ります"`。
- `markers` はディレクトリの中の**ファイル名**。`*` を 1 つだけ含められる（前と後ろの一致。`"*.mytool"`）。
- `command` は文字列か、根のディレクトリ（string）を受けて文字列を返す関数。関数が `null`（文字列以外）を返すか誤りを投げれば「この種類ではない」。どちらでもなければ例外 `"defineProjectType: command は文字列か関数"`。
- 探し方（**必須**）: 作業のバッファのディレクトリから**上へ**たどり、各ディレクトリで**登録の順に**種類を当てる。最初に当たったディレクトリが根。
- 同じ `name` は**同じ位置で**置き換える（探す優先を変えない）。新しい `name` は最後に足す（**必須**。2026-11-29 に直した）。

#### `nem.fileExists(path: string): boolean`
ファイルかディレクトリがあるか。ホームの省略記法を展開し、相対パスは作業のバッファのディレクトリから解く。

#### `nem.readFile(path: string): string | null`
ファイルを **UTF-8** として読んだ全文。無い・読めない・UTF-8 でなければ `null`（**黙って**）。パスの解き方は `fileExists` と同じ。

- 書き込みの関数は無い（`nem.call("create-file", {path, text})`・`write-file` を使う）。
- パス（**固有**）: 区切りの文字とホームの省略記法の具体は実装が決める（OS 差分）。ただし、JS が `root + "/package.json"` のように `/` でつないだパスを、どの実装も受ける（**必須**。同梱の project-types.js が使う）。

---

### 3.8 タイマー


#### `nem.setTimeout(fn: function, ms: number): number`
`ms` ミリ秒の後に `fn()` を**1 回**呼ぶ。負の `ms` は 0。戻り値はタイマーの番号（1 から増える整数。読み直しても戻らない）。
- コールバックは主スレッドで走り、走った**後で画面を描き直す**（**必須**: アニメーションはこれに頼る）。
- コールバックの誤りはエコーに `JS error（setTimeout）: …`（§2.2）。
- 追加の引数（`setTimeout(fn, ms, a, b)`）は渡らない。`fn` に文字列を渡す形は無い。
- `setInterval` は無い。繰り返しはコールバックの中で次の `nem.setTimeout` を呼ぶ。
- nem が `sleep-for`（MCP・AI のツール）で待っている間も、タイマーは走り続ける（**必須**）。

#### `nem.clearTimeout(id: number): void`
まだ走っていないタイマーを止める。知らない番号・走り終えた番号は何もしない。

#### `nem.clearAllTimers(): void`
予約しているタイマーをすべて止める。

#### 読み直しとタイマー（必須）
- `load-file` は、ファイルを評価する**前に、すべてのタイマーを止める**（そのファイルのものだけでなく全部。古いアニメーションが新しい定義と混ざらないように）。
- 起動時の読み込み（同梱・`init.js`）と `eval-expression` はタイマーを止めない。

例（アニメーション）:
```js
var n = 0;
function tick() {
  n++;
  nem.setBufferText("*Tick*", "tick " + n);
  if (n < 5) nem.setTimeout(tick, 100);
}
nem.setTimeout(tick, 100);
```

---

### 3.9 AI の組（AD-5 界面 5・AD-6 の①）


#### `nem.defineAIPreset(spec: {name, doc?, tools, system}): void`
`M-x ai` が使う「組」（指示とツール）を定義する。同じ `name` は置き換え。使う組は設定項目 `ai-preset`（既定 `"default"`）で選ぶ。
- `name`（string）・`tools`（コマンド名の string[]）は必須。無ければ例外 `"defineAIPreset: name と tools が要ります"`。`tools` の名前が存在するかは定義の時点では検めない。
- `system` は文字列か、`ctx` を受けて文字列を返す関数。`ctx` は `{cwd: 作業のバッファのディレクトリ, buffer: 作業のバッファの名前}`（**必須**: この 2 つの鍵）。関数は `M-x ai` を始めるたびに呼ぶ。文字列以外を返すと誤り `"<name>: system は文字列を返す"`。どちらでもなければ例外 `"defineAIPreset: system は文字列か関数"`。
- 組が見つからないとき: `"default"` なら nem の本体に組み込みの最小限の組を使う。それ以外は誤り `"AI の組がありません: <名前>（<ある組の名前を・でつなぐ>）"`。
- JS から API キーは読めない（**必須**。キーはコアが差し込む・AD-5 界面 5）。

```js
nem.defineAIPreset({name: "tiny", tools: ["pwd"], system: function (c) { return "cwd=" + c.cwd; }});
```

---

### 3.10 実行環境の情報（2026-11-29 に足した）


#### `nem.platform: string`
OS の種類を表す短い文字列（**必須**）。値は実装ごとに決まる（OS 差分）。値のプロパティで、書き換えられない（代入しても変わらない）。同梱のファイルと user package は、OS ごとに違う中身（ツールのパス・ビルドのコマンド・フォント・AI への文言）をこれで分ける。分けた枝のどちらも、同じファイルの中に置く（実装ごとの別ファイルを作らない）。

```js
if (nem.platform === "<OS を表す値>") nem.defineProjectType({name: "my-tool", markers: ["*.mytool"], command: "my-tool build"});
```

---

### 3.11 LLM を 1 回呼ぶ（`nem.generate`。2026-12-02 に足した・S-69）

完全版（要求・応答の形・提供元ごとの変換・安全・台本）は [generate.md](generate.md)。ここは要約で、食い違えば generate.md が正。

JS から LLM を **1 回**呼び、応答を値として返す。**ツールは実行しない**: 応答は「文章」と「モデルが呼びたいツールの一覧」までで、実行と往復のループは JS が `nem.call` で書く（AD-6 の ①「作り込むなら利用者が JS で」の口）。通信・鍵・提供元ごとの形は本体（AD-5）。JS は鍵を読めないまま、鍵を使った生成を頼める。

#### `nem.generate(request: object): Promise<object>`

```js
const r = await nem.generate({provider: "anthropic", model: "claude-opus-5-5", system: "You are …",
                              messages: [{role: "user", content: "pwd を教えて"}], tools: ["pwd", "grep"], maxTokens: 4000, tag: "my-agent"});
// r = {text, toolCalls, stopReason, provider, model, usage?}
```

| request の鍵 | 型 | 必須 | 意味 |
|---|---|---|---|
| `provider` | string | | 提供元（ai.md §1 の 6 つ）。省略で選んでいる提供元（変えない） |
| `model` | string | | 省略（null・空）なら `llm.model.<提供元>` ＞ `llm-default-models`（ai.md §1.1）。ollama で決まらなければ `/api/tags` の最初のモデル |
| `system` | string | | 指示 |
| `messages` | array | ✓ | 下の形。空は誤り。最後の発言は `assistant` にできない |
| `tools` | string[] | | コマンド名。登録簿にあって実装済みで never でない物だけを渡し、ほかは**黙って落とす**。定義（name・description・input_schema）は本体が登録簿から作る |
| `maxTokens` | integer | | 応答の上限。anthropic は省略時 16000。欄の名前は ollama `options.num_predict`・openai `max_completion_tokens`・grok `max_tokens`・gemini `generationConfig.maxOutputTokens`・anthropic `max_tokens` |
| `tag` | string | | 取り消しの目印（同じ tag を何件に付けてもよい） |

- メッセージ: `{role: "user", content}`・`{role: "assistant", content, toolCalls?: [{id, name, arguments}]}`・`{role: "tool", toolCallId, name, content, isError?}`。`content` は文字列だけ。`toolCalls[].arguments` の中の**小数はそのまま通す**（ほかの場所の数の規則〈§3.0.1 の整数だけ〉の例外）。
- 値が `null`・`undefined` の鍵は「渡さない」と同じ（知らない鍵でも誤りにしない）。温度・停止語・ストリーミングは無い（足すときは鍵を足すだけ。知らない鍵は誤りなので、古い版が黙って無視しない）。
- 提供元の形への変換は本体（連続する `tool` は anthropic では 1 つの `user` 発言の `tool_result` の列、openai・grok では `arguments` を JSON の文字列、ollama では `id` を送らず `tool_name`）。anthropic の `anthropic-beta`・`fallbacks` は付けない（ai.md §5.2 の `ai` と同じ形）。
- 応答: `text`（前後の空白を取らない）・`toolCalls`（いつも配列。ollama の id は本体が `call_<n>_<i>` を作る。`n` は応答の通し番号で 1 から）・`stopReason`（`"end"`・`"tool_use"`・`"max_tokens"`・`"other"`。toolCalls があれば `"tool_use"`）・`provider`・`model`（実際に使った物）・`usage`（返ったときだけ `{inputTokens, outputTokens}`）。
- 対応: ollama・anthropic・openai・grok は文章とツール。gemini は文章だけ。apple（端末内モデル）は `user` の発言 1 つの文章だけ（実装が端末内モデルを使えなければ、理由つきで棄却する・**固有**。文言は osdepend）。

**失敗は Promise の棄却だけ**（引数の誤りも、呼んだ時点で棄却済みの Promise）。検査の順と文言（**必須**。最初に当たった物で棄却）:

1. `generate: 引数はオブジェクトで渡す`
2. `generate: 知らない引数 <k>`
3. `generate: 引数 <k> は <string|integer|array> です（<値の JSON>）`・`generate: 引数 tools は string の array です（<JSON>）`
4. `generate: 引数 messages が要ります`・`generate: messages が空です`
5. `generate: messages[<i>] ` に続けて `は object です`・`role は user・assistant・tool のどれかです`・`content は文字列です`・`toolCalls は {id, name, arguments} の配列です`・`tool には toolCallId と name が要ります`（空文字も）。`arguments` に JSON にできない値は `generate: messages[<i>].toolCalls[].arguments<道筋> に JSON にできない値があります（<typeof>）`（数は `…<道筋> に JSON にできない数があります`）。`<道筋>` は問題の値までの入れ子の道筋（オブジェクトのキーは `.キー`・配列の要素は `[番号]`。1 つ以上付く。例: `.x[1].y`）。最後が assistant → `generate: messages の最後は assistant にできません`
6. `generate: 設定 js-generate が nil です（M-x set-option js-generate t）`
7. `<名前>: 知らない提供元`
8. `未実装: <gemini|apple> のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）`・apple に複数の発言を渡したときの誤り（「1 回きりの文章の生成だけです（messages は user の発言 1 つ）」の旨。表示名つきの文言は osdepend）
9. `<表示名>: 同時に走らせられる生成は 4 件までです`（エディタ全体で 4。`M-x ai` とは別に数える。待たせない）
10. `<表示名>: API キーが未設定です（M-x llm-set-api-key、または環境変数 …）` → `<表示名>: モデルが決まっていません: <提供元>（…）`
11. 送った後: `<表示名>: 通信できません: …`・`HTTP <状態>: <文>`・`応答が拒否されました <説明>`・`応答に本文がありません`（文章もツール呼び出しも無いときだけ）・`Ollama にモデルがありません（ollama pull で入れる）`

`<表示名>` は apple → 端末内モデルの表示名（ai.md §4.1・osdepend）、モデルが決まっていない → `<提供元>`、ほか `<提供元>:<モデル>`。鍵・認証のヘッダは応答・`Error`・エコー・記録のどこにも出さない。

- **送るたびに**エコー `generate: <表示名> に送信（<N> 文字）`（**必須**。`N` は system と全 content の Unicode のコードポイントの数。呼び出しの中で出す）と、読み取り専用のバッファ `*Generate*` に 1 行（`HH:mm:ss <表示名> 送信 <N> 文字 [tag=<tag>]`・`完了 in=<n> out=<n>`・`失敗: <文言>`・`取り消し`。外の ollama は ` 宛先=<ホスト>`。書式は推奨）。
- 設定項目 **`js-generate`**（boolean・既定 `t`・組 `ai`・宣言はコア）。`nil` なら全部棄却。守りの境界ではない（JS 自身が入れ直せる。`shell-command` でも外へ送れる）。
- 解決・棄却は**新しい JS の入口**（§1.3 の 6）で、待つあいだもエディタは止まらない。`sleep-for` の最中にも届く（タイマーと同じ）。

#### `nem.cancelGenerate(tag: string): number`
`tag` の付いた走っている生成をすべて取り消し、件数を返す。取り消された Promise は `<表示名>: 取り消されました` で棄却され、`Error` に **`cancelled: true`** が付く（棄却は後で届く。`cancelGenerate` の中で続きは走らない）。tag が文字列でなければ例外 `cancelGenerate: tag が要ります`（省略で「全部」にはしない）。**`C-g`（keyboard-quit）と `load-file` は走っている生成をすべて取り消す**。`eval-expression` は止めない。

- 書き手への注意: モデルは渡していない名前のツールも返す。`nem.call` の前に許した名前か確かめる。`tool` の `content` に入れたファイル・Web の文はモデルへの指示として働く（間接の命令）。ハーネスの待ちは `nem.call("sleep-for")` でなく `await new Promise(r => nem.setTimeout(r, ms))`。

---

### 3.12 パッケージと版（2026-12-02 に足した・S-71〜S-76）

完全版（用語・置き場・ヘッダ・機能の版・`-q`・`list-packages`）は [packages.md](packages.md)。ここは要約で、食い違えば packages.md が正。

**用語**: 同梱の JS（`modes` の `*.js`）を **built-in package**、利用者が `user-scripts-directory`（既定 `<状態の置き場>/scripts`）に置く JS を **user package** と呼ぶ。名前は**ファイル名**（`.js` を除く）。読み込みの順と `-q` は files-state.md §1.3。

#### パッケージのヘッダ（必須）
ファイル先頭の連続する `//` の行（BOM は外す。`//` で始まらない最初の行・空行で終わる）。

```js
// doctor --- LLM とチャットする
// Author: Claude Code
// Version: 1.0
// Package-Requires: nem 0.1, generate 1
// Keywords: ai, chat
// URL: https://example.invalid/doctor
```

- 1 行目 `// <名前> --- <説明>`（名前は飾り。ファイル名と違えば注記）。`// Key: value`（`//` と鍵の間は空白 1 つ・鍵の大小は問わない）。知っている鍵は `Version`・`Package-Requires`・`Keywords`・`URL`・`Author`・`Maintainer`（Author が無いとき）。`//` の後に空白 3 つ以上の行は直前の鍵の続き（空白 1 つでつなぐ）。同じ鍵は最初の物。知らない鍵は無視。ヘッダの無い JS も有効（版は無し・要求は無し・確かめない）。
- `Version` は数字と `.` だけ。違えば版は `null` で読み、注記 `Version の形が読めない（版は不明として読む）: <先頭 40 字>`。
- `Package-Requires` は `名前 版, 名前 版`（カンマ区切り）。形が違えば**読まない**（`skipped`・理由 `Package-Requires の形が読めない: <先頭 40 字>`）。
- **要求の判定**（評価の前に。全部満たすときだけ読む）: `nem` は共通仕様の版が**以上**。機能名は**大版が同じで小版が以上**（版の欠けた桁は 0）。満たさない理由（`／` でつなぐ。文言は**必須**）: `generate 1.2 が要る・この nem は 1.0`・`generate 2 が要る・この nem は 1.0（大版が違う）`・`nem 0.2 が要る・この nem は 0.1`・`nosuch 1 が要る・この nem には無い`（他のパッケージの名前も「無い」。パッケージ同士の依存は v1 に無い）。

#### `nem.packages(): object[]`
起動時に読んだ（読もうとした）パッケージの記録。並びは読んだ順（built-in → user、それぞれ名前の順）。呼ぶたびに今の記録の写し。`load-file` は記録を変えない。行の鍵（この順。**必須**）: `name`・`file`（絶対パス。区切りの表記は実装が決める・OS 差分）・`origin`（`"built-in"`・`"user"`）・`version`（string \| null）・`description`（string \| null）・`requires`（`[{name, version}]`。版は書かれたまま）・`keywords`（string[]）・`url`・`author`（string \| null）・`status`（`"loaded"`・`"skipped"`〈要求を満たさず読まなかった〉・`"error"`〈評価が誤り〉・`"disabled"`〈`-q`・`package-load-list`〉）・`reason`（string \| null）・`notes`（string[]。ヘッダの注記）。

#### `nem.features(): object`
本体の機能の版 `{機能名: "大.小"}`（呼ぶたびに新しいオブジェクト）。いまは全部 `"1.0"`（**必須**。どの実装も同じ鍵と版）:

| 機能 | 含む API（節） |
|---|---|
| `buffer` | 3.1 |
| `command` | 3.2 |
| `option` | 3.3 |
| `mode` | 3.4 |
| `hook` | 3.5 |
| `face` | 3.6 |
| `project` | 3.7 |
| `timer` | 3.8 |
| `ai-preset` | 3.9 |
| `platform` | 3.10 |
| `generate` | 3.11 |
| `package` | 3.12 |

- 小版を上げるのは互換を保つ追加（関数・省略できる鍵・戻り値の鍵・列挙の値を足す）、大版を上げるのは互換を壊す変更（名前・型・意味・戻り値の形を変える・関数を消す・誤りにならなかった呼び方を誤りにする）。上げたら小版は 0。

#### `nem.specVersion: string`
この実装が準拠している共通仕様の版（`大.小.改訂`、正は `docs/spec/VERSION`）。**いまは `"0.1.1"`**（同じ仕様に追従した実装は同じ値を返す）。値のプロパティで書き換えられない（代入しても変わらない・例外にもならない）。

#### 同梱の `packages.js`（§7.10）と `describe-package`
- `M-x list-packages`（`*Packages*`・`package-menu-mode`）と、`M-x describe-package {name}`（`<f1> P`。nem は C-h が DEL）。名前の確認・補完つきの問い・誤り `describe-package: 知らないパッケージ: <名前>` はコア、表示は JS の `package-describe`（JS のコマンドは引数 `name` を受けられないため）。
- 書き手への注意: user package は `init.js` と同じ信頼の水準（サンドボックスなし）。他人・AI が書いた JS を `scripts` に置く前に中身を読む。

---

## 4. 関数の一覧（42 個と `platform`・`specVersion`）

| 関数 | 戻り値 | 誤りの出し方 | 節 |
|---|---|---|---|
| `message(text)` | – | なし | 3.1 |
| `insert(text)` | – | エコーだけ | 3.1 |
| `point()` | number | なし | 3.1 |
| `gotoChar(n)` | – | 黙って（端に寄せる） | 3.1 |
| `bufferString()` | string | なし | 3.1 |
| `bufferName()` | string | なし | 3.1 |
| `lineText(line)` | string | 黙って（端に寄せる） | 3.1 |
| `lineCount()` | number | なし | 3.1 |
| `currentLine()` | number | なし | 3.1 |
| `charCount(text)` | number | なし | 3.1 |
| `lineStart(line)` | number | 黙って（端に寄せる） | 3.1 |
| `setBufferText(name, text)` | – | なし | 3.1 |
| `findFile(path)` | – | エコーだけ | 3.1 |
| `call(name, args?)` | any | 例外 | 3.2 |
| `commands()` | object[] | なし | 3.2 |
| `runCommand(name)` | – | エコーだけ | 3.2 |
| `keys(sequence)` | – | エコーだけ | 3.2 |
| `bindKey(sequence, command, options?)` | – | 例外（知らない `keymap`・`when`）。空のキー列は何もしない | 3.2 |
| `defineKeymap(name, spec)` | – | 例外 | 3.2 |
| `defineCommand(name, fn, doc?, options?)` | – | `options.returnType` が型でなければ例外。なし（本体の誤りはコマンドの誤り） | 3.2 |
| `defineOption(spec)` | – | 例外 | 3.3 |
| `setOption(name, value, local?)` | – | 例外 | 3.3 |
| `getOption(name)` | any | 例外 | 3.3 |
| `defineMajorMode(spec)` | – | 例外 | 3.4 |
| `defineMinorMode(spec)` | – | 例外 | 3.4 |
| `highlight(code, lang)` | string | なし | 3.4 |
| `addHook(hook, id, fn)` | – | なし | 3.5 |
| `removeHook(hook, id)` | – | なし | 3.5 |
| `setFace(name, spec)` | – | 例外 | 3.6 |
| `setModeSyntax(mode, syntax)` | – | 例外 | 3.6 |
| `setSurvivalCard(card)` | – | 例外 | 3.6 |
| `defineProjectType(spec)` | – | 例外 | 3.7 |
| `fileExists(path)` | boolean | なし | 3.7 |
| `readFile(path)` | string \| null | 黙って（null） | 3.7 |
| `setTimeout(fn, ms)` | number | なし | 3.8 |
| `clearTimeout(id)` | – | なし | 3.8 |
| `clearAllTimers()` | – | なし | 3.8 |
| `defineAIPreset(spec)` | – | 例外 | 3.9 |
| `platform`（値） | string | – | 3.10 |
| `generate(request)` | Promise | 棄却 | 3.11 |
| `cancelGenerate(tag)` | number | 例外 | 3.11 |
| `packages()` | object[] | なし | 3.12 |
| `features()` | object | なし | 3.12 |
| `specVersion`（値） | string | – | 3.12 |

まだ無いもの（**未実装**。JS はこれらに頼れない）: 補完の表（`completingRead`・界面 7）、モードライン・メニューの差し込み（界面 10）、ES modules（界面 11）、時間の上限（界面 12。API の版は §3.12 の機能の版）、引数を宣言する `defineCommand`（界面 6）、ミニバッファで文字列を尋ねる関数、プロセスの口（JS からは `nem.call("shell-command", …)` を使う）。

---

## 5. 読み込みの順と場所


起動時の順（**必須**）:

1. （初回だけ）旧い版の状態の置き場からの引き継ぎ（実装が持つ場合だけ・**固有**。具体は osdepend）
2. コアの設定項目の既定値
3. `<状態の置き場>/custom.json`（customize が書く。宣言前の項目の値も保持・§3.3。**`@faces`〔顔〕は同梱の `faces.js` を読んだ直後に当てる**〔顔の既定の宣言が先・利用者の保存値が後。§3.6・§7.12〕。読めない顔の知らせは今の順のまま）
4. **built-in package（同梱の JS）**: 同梱の `scripts` ディレクトリの `*.js` を、**`bindings.js`・`faces.js` の順に最初に**、続けて**ファイル名の順**（バイトの順）に 1 つずつ評価する。いまは
   `bindings.js` → `faces.js` → `ai-presets.js` → `c-family.js` → `doctor.js` → `grep.js` → `markdown.js` → `occur.js` → `packages.js` → `project-types.js` → `survival-card.js` → `tetris.js`
   - 1 つのファイルの誤りで後のファイルを止めない。誤りは `init.js` の後でまとめてエコーに出す（§2.2）。
   - どの JS もヘッダの要求を評価の前に確かめ、読んだ結果を記録する（§3.12）。
5. **user package**（2026-12-02）: `user-scripts-directory`（既定 `<状態の置き場>/scripts`）の直下の `*.js` を名前の順。`package-load-list` で選ぶ（files-state.md §1.3）。`-q` では読まない。
6. **`<状態の置き場>/init.js`**（利用者の手書き。無ければ何もしない）。同梱の定義の後なので、同じ名前のモード・コマンド・組・種類・キーを上書きできる。
7. その後で外からの口（ローカルの通信路）を開き、コマンドラインのファイルを開く（init.js の `find-file-hook` が効く）。

- **built-in package（同梱のファイル）の置き場所（固有）**: 実装が決める（実行ファイルに付属する `scripts` ディレクトリ）。どの実装にも**同じファイル**を置く（具体は osdepend）。
- **`init.js` の場所（固有）**: `<状態の置き場>/init.js`。状態の置き場の具体は実装が決める（OS 差分）。
- 文字コード: すべて UTF-8 で読む（BOM の扱いは未決）。読めなければ黙って飛ばす。
- 検証用の撮影モードを持つ実装は、そのモードでは custom.json と init.js を読まない（**固有**。具体は osdepend）。
- `init.js` の誤り: 同梱の誤りと同じまとめの文言に入る（`JS の読み込みで誤り: …init.js: <文言>`。**必須**。2026-11-29 に直した）。

**旧い版の状態の置き場からの引き継ぎ**（**固有**）: 旧い版の状態の置き場が残っている実装は、新しい置き場へ写してよい。具体（名前・写す物・権限・エコーの文言）は osdepend。

---

## 6. JS を外から評価するコマンド


### `load-file {path}`
- `path` はホームの省略記法と作業のバッファのディレクトリからの相対を解く。無ければ誤り `"ファイルがありません: <パス>"`。
- 評価の前に**すべてのタイマーを止める**（§3.8）。
- 誤りがあればコマンドの誤り `JS error（N 行目）: …`（§2.2）。成功ならエコーに `Loaded <ホームを省略記法で縮めたパス>`、戻り値 `"ok"`。
- **同じファイルを 2 度読むとき（必須の注意）**: classic script を同じ realm で評価し直すため、トップレベルの `const`/`let`/`class` の宣言は 2 度目に `SyntaxError`（文言はエンジンごとに違う＝固有）になり、**ファイル全体が評価されない**。読み直す前提のファイルは、全体を即時関数 `(function () { … })()` で包む（同梱の 6 つのファイルの書き方・§8.4）か、トップレベルで `var`・`function` だけを使うか、`nem.defineCommand(…)` の呼び出しだけにする（hanoi の書き方）。どのエンジンでも同じ意味になる。
- **必須**: 同梱のファイルは `load-file` で何度読み直しても誤りにならない（2026-11-29 に直した）。

### `eval-expression {code}`
- `code` を評価し、結果を**文字列で**返す（エコーにも出す）。`undefined` は `"undefined"`、それ以外は `String(結果)`（オブジェクトは `[object Object]`、Promise は `[object Promise]`）。
- 誤りはコマンドの誤りにせず、戻り値の文字列 `"JS error: …"`（§2.2）。
- タイマーは止めない。

```json
{"command": "eval-expression", "args": {"code": "nem.call('buffer-info').size"}}
→ "3"
```

---

## 7. 同梱の JS ファイル


どの実装も**ここにあるファイルを書き換えずに読み込める**（**必須**）。§7.8 以降は後から足した物で、どの実装も**同じバイトのまま**取り込む（2026-12-02。直すときは JS でなくコアを直す）。どのファイルも全体を即時関数で包み、OS ごとに違う中身は `nem.platform`（§3.10）で分けている。

### 7.1 `ai-presets.js`
- `nem.defineAIPreset({name: "default", …})` — `M-x ai` の既定の組。ツール 24 個: `create-file`・`find-file`・`save-buffer`・`write-file`・`switch-to-buffer`・`buffer-info`・`buffer-list`・`buffer-lines`・`search-lines`・`grep`・`apply-patch`・`replace-text`・`insert`・`erase-buffer`・`goto-line`・`shell-command`・`cd`・`pwd`・`load-file`・`eval-expression`・`sleep-for`・`describe-command`・`call-command`・`current-message`。
- 設定項目 `llm-instructions`（string・組 `ai`。`M-x llm` の system）と `llm-default-models`（object・組 `ai`。提供元 → 既定モデル）を `nem.defineOption` で宣言する（2026-11-30。ai.md §1.1・§4.1）。
- `system` は関数で、`ctx.cwd` を埋め込んだ英語の指示（JS の API の説明・`setBufferText` で描くこと・`apply-patch` の書き方・確かめ方）を返す。
- OS の名前と JS エンジンの記述は `nem.platform` で出し分ける（2026-11-29 に直した。具体の文言は osdepend）。
- コマンド `siri`（AD-5 の派生）: `nem.call("llm", {provider: "apple"})` を返すだけ。doc は、領域を端末内の AI に渡し応答で置き換える旨（`llm {provider: "apple"}` と同じ。具体の文言は osdepend）。引数は JS のコマンドの決まりどおり `args:object=null`（2026-11-30 に移した）。

### 7.2 `c-family.js`
- 設定項目 `c-basic-offset`（integer・既定 4・buffer・組 `c`）
- グローバルに出すもの（`globalThis` に代入）: `cIndent`・`withKeywords`・`cSyntax`（init.js で C 系のモードを作るため）。ほかの `c*` は即時関数の中だけ（2026-11-29 から）。`cIndent(line, lang?)` は言語の違いを省けば C（字下げの規則は options-modes.md §4.2）
- コマンド `c-insert-block`（`{`・改行 2 つ・`}` を入れて字下げ）
- メジャーモード: `c-mode`（親 `prog-mode`・`.c` `.h`・`tab-width` 4・`indent-tabs-mode` false・`C-c C-b`・electric `}`・`electricWhen` の `{`・`:`・`*`・字下げ `cIndent`）、`c++-mode`・`java-mode`・`js-mode`（`c-basic-offset` 2）・`swift-mode`（いずれも親 `c-mode`。拡張子と語は `generated/modes.md`）
- 使う API: `defineOption`・`getOption`（`tab-width`・`c-basic-offset`・`indent-tabs-mode`）・`bufferString`（字下げは全文を 1 回で受ける）・`defineCommand`・`insert`・`call`（`newline`・`indent-for-tab-command`・`previous-line`）・`defineMajorMode`

### 7.3 `grep.js`
- 即時関数の中だけで動く。`list-options` で `grep-command` の宣言を読み、`nem.platform` ごとの rg の場所（具体は osdepend）を `nem.fileExists` で順に探し、見つかれば同じ型・doc・組で `grep-command` を**宣言し直して既定値を** `"<rg> -n --no-heading --color=never -e"` にする（2026-11-29 に直した）。
- 利用者の値（custom.json・`set-option`・init.js）は全体の値なので、既定値より勝つ。既定値は custom.json に保存されないので、`save-options`・customize で OS ごとのパスが custom.json に書かれず、状態の置き場を OS をまたいで共有できる。
- 実装の条件: `list-options` が `{name, type, value, default, doc, scope, group}` を返すこと。

- ファイルの後半の別の即時関数で、設定項目 `grep-result-regexp` の宣言と `nem.setModeSyntax("grep-mode", …)`（features.md の grep の節。2026-11-30）。

### 7.4 `markdown.js`
- グローバルに出すもの: `mdToHtml`（Markdown → HTML の本文）だけ。ほかの関数・定数（`mdSyntax`・`mdInline`・`mdPage` など）は即時関数の中だけ（2026-11-29 から）
- コマンド: `markdown-enter`・`markdown-toggle-checkbox`・`markdown-insert-bold`・`markdown-insert-italic`・`markdown-insert-code`・`markdown-insert-strike`・`markdown-insert-link`・`markdown-next-heading`・`markdown-previous-heading`
- メジャーモード `markdown-mode`（親 `text-mode`・`.md` `.markdown` `.mdown` `.mkd` `.mdx`・キー 10 個・`syntax`〈`exclusive`・`codeBlock`・組ごとの顔〉・`preview`〈GitHub 風の CSS を含む完全な HTML〉）
- 使う API: `defineCommand`・`defineMajorMode`・`highlight`・`call`（`newline`・`delete-region`・`region`）・`insert`・`gotoChar`・`point`・`currentLine`・`lineText`・`lineStart`・`lineCount`・`charCount`・`message`・`platform`
- 位置の計算（`markdown-enter`・`markdown-toggle-checkbox`・印で囲むコマンド）は、JS の文字列の長さを `nem.charCount` で書記素に直してから位置と比べる・足す（2026-11-29 に直した）。
- 頼っている性質: `nem.call("region", {})` がマークの無いとき `null`、あるとき `{active, start, end, text}` を返すこと（region コマンドの戻り値の形・コマンドの章）。ICU の正規表現の後読み（§3.4）。`nem.highlight` の `<span class="f-…">` の形と、CSS のクラス名 `f-keyword` などの一致。
- CSS のフォントは `nem.platform` で分ける（**固有**。2026-11-29 に直した。具体のフォントは osdepend）。

### 7.5 `project-types.js`
- `nem.defineProjectType` を 8〜9 回: `swift`・`xcode`（OS を限る種類。`nem.platform` で分ける）・`cargo`・`go`・`node`（関数。`package.json` を `readFile`＋`JSON.parse` し、ロックファイルの有無で `pnpm`/`yarn`/`npm run` を選び、`build` → `test` → `npm install`）・`gradle`（OS ごとに根のファイルとコマンドが違う。`nem.platform` で分ける）・`cmake`・`make`（`Makefile` `makefile` `GNUmakefile`）。OS ごとの具体は osdepend。
- 頼っている性質: `command` の関数が根のパス（`/` を足して下のファイル名をつなぐ）を受けること、`readFile` が無いファイルで `null` を返すこと（`|| "{}"`）。
- 実装の条件: `root + "/package.json"` を `readFile`・`fileExists` が受けること（§3.7）。

- 別の即時関数で、設定項目 `compilation-error-regexp` の宣言と `nem.setModeSyntax("compilation-mode", …)`（features.md の compile の節。2026-11-30）。

### 7.6 `survival-card.js`
- `nem.setSurvivalCard` を 1 回（15 区分。2026-11-30 に移した）。2 行目の修飾キーの呼び名は `nem.platform` で分ける（具体は osdepend）。

### 7.7 同じファイルを別の実装で読むための API の条件（まとめ・必須）

1. §1 の実行環境（1 つの realm・classic script・後読みを含む正規表現・async/await・マイクロタスクを呼び出しごとに流す）。
2. §3 の関数（§4 の一覧）と `nem.platform` が同じ名前・同じ引数の形・同じ誤りの出し方で在ること。`ne` が `nem` の別名であること。
3. 同梱のファイルが参照するコマンドとその引数・戻り値の形: `list-options`（`{name, type, value, default, doc, scope, group}` の配列）・`newline`・`indent-for-tab-command`・`previous-line`・`delete-region {start, end}`・`region`（→ `null` か `{active, start, end, text}`）・`preview-buffer`・`llm {provider}`（`siri` が呼ぶ）、および組の `tools` の 24 個。
4. 同梱のファイルが参照する設定項目: `tab-width`・`indent-tabs-mode`・`grep-command`・`ai-preset`（宣言はコア）。
5. モードの親 `prog-mode`・`text-mode`・`fundamental-mode` と、`nem.setModeSyntax` の相手の `compilation-mode`・`grep-mode` がコアで先に登録されていること（無いと例外になり、そのファイルの残りが読まれない）。
6. 位置は書記素クラスタ、行は 0 始まり（§3.0）。
7. `syntax` などの正規表現の文字列を ICU の書き方で解くこと（§3.4）。
8. パスに `/` とホームの省略記法を受けること（§3.7）。

### 7.8 `doctor.js`（2026-12-02・S-70）
- `M-x doctor`: LLM とチャットするバッファ `*doctor*`（メジャーモード `doctor-mode`・親 `text-mode`）。返事は `nem.generate`（§3.11）で取る。キー: `RET` 送信（`doctor-send`）・`C-j` 改行・`C-c C-c` 取り消し（`nem.cancelGenerate`）・`C-c C-k` 新しい会話・`C-c C-q` 閉じる。ほかに `doctor-new`。
- 設定項目 `doctor-system`（string。LLM への指示）・`doctor-max-history`（integer・既定 40）。顔 `doctor-prompt`・`doctor-bot`・`doctor-notice`・`doctor-header` は `M-x doctor` のときに作る。
- 画面の文言は台本 `conformance/30-doctor.json` が見る。

### 7.9 `tetris.js`（2026-12-02・S-68。ローカルの LLM が `M-x ai` で書いた）
- `M-x tetris`: `*Tetris*`（メジャーモード `tetris-mode`・親 `special-mode`）。キー: `<left>`・`<right>` 動かす・`<up>` 回す・`<down>` 下げる・`SPC` 落とす・`n` 新しく・`p` 止める・`q` 終えて前のバッファへ。`nem.setTimeout` で落ちる。顔 `tetris-I` など 7 つ（`M-x tetris` のときに作る）。
- コマンドの説明はファイルが書いていない物は `JavaScript で定義`（§3.2）。

### 7.10 `packages.js`（2026-12-02・S-74・最初のヘッダの実例）
- `// Package-Requires: nem 0.1, package 1`。`M-x list-packages`: `*Packages*`（`package-menu-mode`・親 `special-mode`・読み取り専用）。先頭の行 `nem <版>（共通仕様 <大.小>）  built-in <n>・user <m>`（版は `version` コマンドの答えから。無ければ `nem`）、列の順は 名前・版（無ければ `-`）・状態・由来・説明（読んでいない物は `※ 理由` を足す）。キー: `RET`・`?` その行を説明・`g` 読み直し・`q` 閉じる（`quit-window`）・`i`・`d`・`x`・`U` は予約（`未実装: <名前>`）。
- `package-describe`（`describe-package` の表示）: `*Help*` に `パッケージ <名前>（<由来>・<状態>）`・版・説明・ファイル・状態・理由・要求（満たすかを `✓`・`✗`）・Keywords・URL・Author・注記。同名（built-in と user）は両方。`<f1> P` を `describe-package` に割り当てる。

### 7.11 `bindings.js`（2026-12-03・S-92。標準のキーの割り当て）
- `// Package-Requires: nem 0.1`。`nem.defineKeymap` で `global`・`minibuffer`・`terminal` と、検索中などのキー状態のキーマップ、機能のモード（`special-mode`・`customize-mode`・`dired-mode`・`buffer-menu-mode`・`compilation-mode`。キーマップの名前がモードの名前のとき、そのモードのキーマップに足す。37 件）を宣言する。**最初に読む**（ほかの同梱の JS・利用者の JS より前。`nem.packages()` の先頭）。
- **`nem.defineKeymap` が無い実装（追従前）では何もしない**（`typeof nem.defineKeymap !== "function"` なら戻る）。その実装のキーの表がそのまま効く。
- 宣言が読めない（`global` が空のまま）のは起動の誤り（インストールの破損）。メニューと窓の閉じるは動く。

### 7.12 `faces.js`（2026-12-03・S-92 の 8b。顔の既定の宣言）
- `// Package-Requires: nem 0.1`。`nem.setFace` を 32 回呼び、顔の既定の見た目（`generated/modes.md`「既定の顔」・`generated/registry.json` の `faces` と同じ値・同じ名前の順）を宣言する。**`bindings.js` の次に読む**（`nem.packages()` の 2 番目。ほかの同梱の JS・利用者の JS より前）。評価の直後に `custom.json` の `@faces` が当たる（§5 の 3）。
- 色は 0〜15（16 色。外観に合わせる）・`"@名前"`（システムの色。明暗に合わせる実装の値）で書く。実装ごとに違う本物の色の値は実装が持ち（見た目の章・osdepend）、この宣言は名前だけを持つので、どの実装も同じファイルになる。
- **`nem.features().face` が `1.1` 未満の実装（追従前）では何もしない**（その実装の顔の表がそのまま効く）。
- 宣言が読めない（顔の表が空のまま）のは起動の誤り（インストールの破損）。コアに最小の顔の表は残さない。

---

## 8. 典型的な user package の書き方（例）


### 8.1 アニメーションするコマンド（hanoi）

`docs/examples/hanoi-by-gemma4.js` は、ローカルの LLM（gemma4）が `M-x ai` の中で書いて、`load-file`・`call-command`・`sleep-for`・`current-message` で確かめたもの。要点:

```js
ne.defineCommand("hanoi", function (args) {         // ne は nem の別名
  const numDisks = args && args.disks ? args.disks : 3;   // call-command {name:"hanoi", args:{args:{disks:4}}}
  const pegs = [[], [], []];
  for (let i = numDisks; i > 0; i--) pegs[0].push(i);
  const bufferName = "*Hanoi*";
  let steps = 0;

  function draw() {
    let output = "";
    /* … 柱と円盤を文字で組み立てる … */
    ne.setBufferText(bufferName, output);           // 描くのは setBufferText だけ（いまのバッファを壊さない）
  }

  async function solve(n, from, to, aux) {
    if (n === 0) return;
    await solve(n - 1, from, aux, to);
    pegs[to].push(pegs[from].pop());
    steps++;
    draw();
    await new Promise(resolve => ne.setTimeout(resolve, 500));   // 1 手ごとに 500ms 待つ
    await solve(n - 1, aux, to, from);
  }

  draw();
  ne.call("switch-to-buffer", {name: bufferName});  // 見せる窓を切り替えるのは最初の 1 回だけ
  (async function () {
    await solve(numDisks, 0, 2, 1);
    ne.message(`Hanoi finished in ${steps} steps.`); // 終わりの知らせ（確かめる側が current-message で待つ）
  })();
});
```

この例が頼っている API の性質（どの実装でも同じでないと動かない）:
- コマンドは Promise を待たずにすぐ戻る（`call-command` の結果は `ok`。§3.2）。
- `nem.setTimeout` で `resolve` した後、`await` の続き（次の `draw()`）が同じタイマーの呼び出しの中で走り、その後で描き直される（§1.3・§3.8）。
- `setBufferText` はいまのバッファを変えない（利用者が hanoi.js を編集している最中に描いても、そのバッファを壊さない）。
- 読み直し（`load-file`）で古いアニメーションのタイマーが止まる。トップレベルは `ne.defineCommand(…)` の呼び出しだけなので、何度読み直しても `SyntaxError` にならない（§6）。
- 確かめ方（ai-presets.js の指示）: 最後に `nem.message` で終わりを知らせ、外からは `sleep-for` と `current-message` を繰り返して待ってから `buffer-lines {buffer: "*Hanoi*"}` で最後の状態を読む。

（このファイルは LLM の生成物の記録で、使われない関数 `move` が残っている。仕様の例としては上の要点だけを見る。）

### 8.2 キーに割り当てるだけの小さなコマンド

```js
nem.defineCommand("hello", function () { nem.insert("hi"); }, "hi と入れる");
nem.bindKey("C-c h", "hello");
```

### 8.3 自分のメジャーモード（init.js）

```js
nem.defineMajorMode({
  name: "conf-mode", lighter: "Conf", parent: "text-mode",
  extensions: ["conf", "ini"],
  syntax: {lineComment: ["#", ";"], strings: "\"",
           patterns: [{match: "^\\s*\\[[^\\]]+\\]", face: "keyword"},
                      {match: "^\\s*([A-Za-z0-9_.-]+)\\s*=", group: 1, face: "variable"}]},
});
nem.addHook("conf-mode-hook", "my-conf", function () { nem.setOption("tab-width", 2, true); });
```

（`syntax.patterns` の `match` は ICU の正規表現の**文字列**。JS の文字列なので `\` は `\\` と書く。）

### 8.4 読み直しに強いファイルの書き方（推奨）

```js
(function () {
  const def = 4;                                  // トップレベルに const を置かない
  nem.defineOption({name: "my-width", default: def, scope: "buffer"});
  nem.addHook("after-save-hook", "my-save", function (name) { nem.message("saved " + name); });  // id で置き換わる
  function myIndent(line) { return 0; }
  globalThis.myIndent = myIndent;                 // ほかのファイルに見せたいものだけ globalThis に代入する
})();
```

---

## 9. 既知の問題

実装ごとの既知の問題・直した履歴は、各実装の実装メモに置く（共通仕様には書かない）。
