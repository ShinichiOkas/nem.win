# コマンドの仕組み（AD-1・AD-2）

この章は、nem の操作の唯一の面である**コマンドの登録簿**を定める。コマンドの宣言・値の型・引数の検査・二つの呼び方（call と run）・読み取り専用での拒否・未実装・キーボードマクロの記録と保存・名前の付け方・主なコマンドの戻り値の形。

規範の強さ: **必須**（揃えないと互換が壊れる）／**推奨**（揃えるのが望ましい）／**固有**（OS ごとに違ってよい）。
コマンドの一覧（名前・キー・引数・既定値・戻り値・remote・rec・int）は機械出力 [generated/commands.md](generated/commands.md) と [generated/registry.json](generated/registry.json)。この章は表に出ない**振る舞い**を書く。データモデル（位置の単位・領域・kill ring・取り消し）は [concepts.md](concepts.md)。

---

## 0. 文言の扱い

- **文言の扱い（必須／比べない）**: 台本に入る文言——コマンドの戻り値の文字列（`ok: …` など）・`buffer-lines`／`search-lines` の書式・`describe-command` の文・`*grep*`／`*compilation*`／`*AI*` の見出しと終わりの行・エコーの文言（誤りの文言を含む）——は**必須**（一字一句そろえる）。AI や外のエージェントが読む面だからである。それ以外の doc・説明・プロンプトの言い回しは比べない（揃えるのが望ましいが、互換の条件にしない）。この規則は conformance.md §2・features.md §0 と同じ。
- したがってこの章の誤りの文言（§4 の表など）は必須。doc と `returns` の説明は比べない。

---

## 1. 原則


- **必須**: エディタの操作はすべて**名前付きのコマンド**として登録簿に置く。キー・`M-x`・JS（`nem.call`）・外部の口（ローカルの通信路・MCP）・`M-x ai` のツールコール・キーボードマクロの再生は、どれも**コマンドを名前で呼ぶだけ**で、口ごとに別の実装を持たない。
- **必須**: 状態を読む操作（`point`・`buffer-info`・`region`・`window-list` など）もコマンドにする（ツールが見るため）。
- **必須**: すべてのコマンドに説明（doc）を付ける。空の doc は持たない（検査で確かめる）。doc はそのままツールの description になる。
- **必須**: コマンドは**対話なしでも呼べる**形にする。対話（ミニバッファで尋ねる）は、引数を集めるだけの薄い層として別に持つ（§6）。
- **必須**: キーボードマクロと AI のツールは同じコマンドの集合（AD-2）。マクロは `{name, args}` の列（§9）。

---

## 2. コマンドの構造


```
Command {
  name:         String         コマンド名（登録簿の鍵）
  doc:          String         説明（ツールの description）
  params:       [Param]        引数の宣言（順序つき）
  returns:      String         戻り値の説明（空なら戻り値なし＝null を返す）
  implemented:  Bool           実装済みか（false なら「未実装」と答える）
  recordable:   Bool           キーボードマクロに記録するか
  interactive:  Interactive?   対話で引数を集める処理（無ければ前置引数と既定値だけで呼ぶ）
  body:         (Editor, Args) -> Value   本体。誤りは投げる
}

Param {
  name:     String
  type:     integer | string | boolean | array | object | any
  doc:      String
  default:  Value?      無ければ必須。null を既定にすると「省略可・省略時は値なし」
}
```

- **必須**: `name`・`params`（名前・型・必須か・既定値）・戻り値の型（registry.json の `returnType`。§11.0）・`implemented`・`recordable` は registry.json と一致させる。`doc` と `returns` の文言は比べない（§0。ツールの説明として AI の振る舞いに効くので、揃えるのが望ましい）。
- **参考**: `interactive` を持つかどうか（registry.json の `interactive`）。spec-diff は比べないので、揃えるのが望ましいが互換の条件にしない。どう尋ねるか（プロンプトの文言・初期値）も比べない。
- **必須**: 引数の名前は小文字の英字と `-`（例 `count`・`position`・`regexp`・`buffer`）。よく使う引数は同じ名前・同じ意味で使う:

  | 引数 | 型 | 意味 |
  |---|---|---|
  | `count` | integer | 繰り返し回数。前置引数（C-u）が入る。多くは既定 `1`。**0 と負の扱いはコマンドごと**（下の注） |
  | `position`・`start`・`end` | integer | 0 始まりの書記素の位置（concepts.md §3） |
  | `line` | integer | 1 始まりの行番号 |
  | `path`・`directory` | string | パス（ホームを指す記法を使える・相対ならいまのディレクトリから） |
  | `name` | string | バッファ名・コマンド名・マクロ名など |
  | `buffer` | string | 対象のバッファ名。既定 `null`＝いまのバッファ |
  | `text`・`string`・`regexp` | string | 挿入する文字列・探す文字列・正規表現（ICU） |

  `count` の 0 と負（**必須**。Emacs に合わせる。2026-11-29 に直した）:

  | 扱い | コマンド |
  |---|---|
  | 負なら逆向き（共通の宣言 `Param.count`「負なら逆向き」） | `forward-char`・`backward-char`・`next-line`・`previous-line`・`forward-word`・`backward-word`・`delete-char`・`delete-backward-char`・`other-window`・`other-frame`・`yank-pop`・`kill-line`（0 以下は「行の頭〈から −count 行前〉からポイントまで」。concepts.md §5.1）・`kill-word`（負なら前の語。kill ring には前に付ける）・`backward-kill-word`（負なら後ろの語）・`search-forward`・`search-backward`・`re-search-forward`・`re-search-backward`（負なら逆向きに探す。0 なら動かずポイントを返す） |
  | 0 なら何もしない・負は誤り `Negative repetition argument <n>` | `self-insert-command`・`newline`・`open-line`（引数の説明もそう書く） |
  | 1 未満は 1（逆向きは無い） | `undo`（引数の説明もそう書く） |
  | 0 以下は「誤りが出るまで」 | `call-last-kbd-macro`・`kmacro-end-or-call-macro`・名前を付けたマクロ |

### 2.1 定義の三つの形

| 形 | 使う所 | 引数 | recordable | implemented |
|---|---|---|---|---|
| `define(name, doc, params, returns, recordable, interactive, body)` | コアのコマンド | 宣言どおり | 既定 true | true |
| `defineCommand(name, doc, run)` | 引数も戻り値も無い簡易版 | なし | true | 既定 true |
| `defineUnimplemented(name, doc)` | 口だけ（UI ファースト） | なし | **false** | **false** |

- **必須**: JS で定義したコマンド（`nem.defineCommand(name, fn, doc)`）は、引数を一つ `args: object`（既定 `null`）だけ持つ。JS の関数の第 1 引数にその object が渡る（js-api.md）。
  ```json
  {"name": "markdown-insert-link", "params": [{"name": "args", "type": "object", "required": false, "default": null}]}
  ```
- **必須**: 名前を付けたキーボードマクロは、引数 `count: integer = 1` を持つコマンドになる（§9.6）。
- **必須**: 同じ名前で定義し直すと、前の定義を黙って置き換える（JS が組み込みを置き換えることもできる。名前を付けたマクロだけは組み込みを置き換えない。§9.6）。

---

## 3. 値（Value）と型


### 3.1 値の種類と JSON の対応

- **必須**: 引数と戻り値は JSON と同じ形の値。

  | Value | 型名（`type`） | JSON | JS | 文字列にしたとき（`description`） |
  |---|---|---|---|---|
  | null | — | `null` | `null`・`undefined` | `nil` |
  | bool | `boolean` | `true`・`false` | boolean | `t`・`nil` |
  | int | `integer` | 整数 | number（整数） | `42` |
  | string | `string` | 文字列 | string | 中身のまま |
  | list | `array` | 配列 | Array | JSON |
  | object | `object` | オブジェクト | Object | JSON |
  | （どれでも） | `any` | | | |

- **必須**: 数は**整数だけ**。浮動小数は無い。
  - JSON・JS から来た数が整数と等しい値（`3`・`3.0`）なら integer として受ける。
  - 整数でない数（`1.5`・`NaN`・`Infinity`）は値に変換できない。変換できない値を含む引数のまとまりは、**どの口でもコマンドを呼ばずに誤りにする**（黙って `{}` にしない。2026-11-29 に直した）。文言は口ごとに次のとおり（必須）:

    | 口 | 文言 |
    |---|---|
    | ローカルの通信路（MCP） | `<name>: args が読めません（オブジェクトで、数は整数だけ）`（remote-mcp.md） |
    | JS の `nem.call` | `<name>: 引数 <鍵> の <値>（数は整数だけ）`（入れ子は `a.b[0]`。js-api.md §3.2）。オブジェクトでなければ `<name>: 引数はオブジェクトで渡す` |
    | `M-x ai` のツール | ツールの結果 `ERROR: 引数が読めません（数は整数だけ）: <引数>`（is_error。ai.md） |
- **必須**: boolean と integer は別の型。`true` を integer の引数に、`1` を boolean の引数に渡すと型違い（§4）。JSON の真偽値と数を区別して読む。
- **必須**: 値を JSON の文字列にするとき（正規形。マクロの表示・ツールの宣言・誤りの文言に出る）は、**オブジェクトの鍵を並べ替え**、`/` をエスケープしない。
  ```
  {"b": 1, "a": "x/y"} の正規形  →  {"a":"x/y","b":1}
  ```

### 3.2 ツールの宣言（schema）


- **必須**: コマンドの宣言から、LLM のツール定義・MCP のツールの宣言をそのまま作る。形は次のとおり。

  ```json
  {
    "name": "forward-char",
    "description": "ポイントを count 文字進める",
    "input_schema": {
      "type": "object",
      "properties": {
        "count": {"type": "integer", "default": 1, "description": "繰り返し回数。負なら逆向き（C-u の前置引数）"}
      },
      "required": []
    }
  }
  ```
  - `description` は doc。`returns` が空でなければ、後ろに改行と `戻り値: <returns>` を足す。
    ```
    "description": "いまのバッファの状態を返す\n戻り値: {name, file, modified, size, point, mark, line, column, lines}"
    ```
  - 引数ごとに `description`。型が `any` でなければ `type`。既定値が null でなければ `default`。
  - `required` は既定値の無い引数の名前（宣言の順）。
- **必須**: 一覧は名前の順に並べ、**未実装のコマンドは既定で含めない**。
- MCP でのツール名の読み替え（`c++-mode` → `cplusplus-mode`）と、外から呼べるコマンドの絞り込み（remote）は remote-mcp.md。

### 3.3 JSON の正規形 — 書き方の定義（この仕様の 1 か所）


ほかの章は JSON の並べ方をここで指す。**比べるときはいつも JSON の値として比べる**（鍵の順・空白は問わない）。並べ方が文字列として外に出る所（describe-command の文・マクロの表示・誤りの文言の中の値・ツールの結果の文字列）だけは、文言として必須（§0）になる。

| 形 | 空白 | 鍵の順 | `/` | 非 ASCII | 使う所 | 強さ |
|---|---|---|---|---|---|---|
| **正規形** | なし（1 行に詰める） | 鍵の文字（Unicode のスカラー値）の順 | エスケープしない | エスケープしない（そのまま UTF-8） | describe-command の「ツール定義」・マクロの表示・誤りの文言の中の値・`M-x ai` のツールの結果・custom.json などの状態の置き場の JSON | 文字列として外に出る所は**必須**、ファイルは**参考**（読む側は形に依存しない） |
| 通信路・MCP サーバーの 1 行 | なし | 決めない（実装は順を決めずに出してよい） | エスケープしない | エスケープしない | remote-mcp.md の応答 | 値が同じなら可（**必須**は値だけ） |
| registry.json | 整形（2 字の字下げ・`"鍵" : 値`） | 鍵の文字の順 | `\/` にエスケープする | エスケープしない | `generated/registry.json` | 参考（spec-diff は値で比べる） |

- 正規形での値の書き方: 文字列は JSON の文字列（`"`・`\`・制御文字だけをエスケープ）、整数は十進、真偽は `true`／`false`、null は `null`。
- 例外（一番外が配列・オブジェクトでない値の正規形）: 文字列は JSON の文字列（`"…"`）、整数は十進、**真偽は `t`／`nil`、null は `nil`**（§3.1 の `description` と同じ）。配列・オブジェクトの中の真偽・null は `true`／`false`／`null`。describe-command の既定値の表示（§11.4）はこの規則に従う。**ツールの結果の文字列**（MCP サーバーの text と `M-x ai` のツールの結果。同じ規則）は別で、文字列はそのまま（引用しない）、null は `ok`、一番外の真偽は `true`／`false`、ほかは詰めた JSON（remote-mcp.md・ai.md）。2026-11-30 に直した（以前は `M-x ai` だけ一番外の真偽を `t`／`nil` と書いていた）。
- **ツールの宣言（schema）**（§3.2）: `required` は**空でも必ず付ける**（`"required": []`）。既定値が null の引数は `default` を**省く**。型が `any` の引数は `type` を省く。`description` は doc（`returns` があれば `\n戻り値: <returns>` を足す）。これらは必須（ツール定義が describe-command の文と MCP の tools/list にそのまま出るため）。
- registry.json の `params[].default` は、宣言に既定値があれば null でも出す（`"default": null`＝省略可で値なし）。既定値の無い必須の引数は `default` の鍵を持たず `"required": true`。

### 3.4 機械出力の列の意味

[generated/commands.md](generated/commands.md) の列:

| 列 | 意味 |
|---|---|
| コマンド | 名前 |
| キー | 割り当てたキー。`(mode)` が付くものはそのモードのキーマップ、`(minibuffer)`・`(terminal)` はミニバッファ・端末のキーマップ |
| 引数 | **太字**は必須。`名前:型=既定値`。`=null` は省略可で省略時は値なし |
| 戻り値 | `returns` の説明（空なら null を返す） |
| remote | `read`＝外の口から既定で呼べる（読むだけ）／`write`＝`remote-allow-write` が t のときだけ／`never`＝外からは呼べない（remote-mcp.md） |
| rec | ✓＝キーボードマクロに記録する（`recordable`） |
| int | ✓＝対話で引数を集める処理を持つ（`interactive`） |
| 説明 | doc。未実装は `（未実装）` で始まる |

---

## 4. 引数の検査


- **必須**: どの口から呼んでも、本体の前に同じ検査を通す。検査で誤りなら本体を実行しない。順序は次のとおり。
  1. **知らない引数**: 宣言に無い名前が一つでもあれば誤り。
  2. 宣言の順に、各引数について:
     - 値があり、**null でない** → 型が合えば採る。合わなければ誤り。
     - 値が無い、または **null** → 既定値があれば既定値を採る（既定値が null なら、その引数は「値なし」のまま本体へ）。既定値が無ければ（必須なら）誤り。
- **必須**: null は「省略」と同じに扱う。必須の引数に null を渡すと「要ります」の誤り。
- **必須**: 型の変換はしない（`"3"` を integer に、`1` を boolean に読み替えない）。`any` は何でも受ける。
- **必須**: 本体には「値なし」を区別して渡す（既定値が null の引数は、省くと本体から見て無い）。例: `kill-line` の `count` が無ければ「行末まで」、あれば「count 行」。
- **必須**（§0）: 誤りの文言（`<name>` はコマンド名）:

  | 場合 | 文言 | 例 |
  |---|---|---|
  | 知らない引数 | `<name>: 知らない引数 <引数名>` | `forward-char: 知らない引数 cnt` |
  | 型違い | `<name>: 引数 <引数名> は <型名> です（<値の JSON>）` | `forward-char: 引数 count は integer です（"x"）` |
  | 必須が無い | `<name>: 引数 <引数名> が要ります` | `insert: 引数 text が要ります` |
  | 対話で集められない | `<name>: 引数 <引数名> が要ります（対話では集められません）` | `M-x set-mark` のとき（§6.2） |
  | 知らないコマンド | `<name> は定義されていません` | `no-such は定義されていません` |
  | 未実装 | `未実装: <name>` | `未実装: transpose-chars` |

  外のエージェントは文言を読んで直すので、文言も揃える。

---

## 5. call と run（二つの呼び方）


### 5.1 違い

| | **call**（構造化） | **run**（対話） |
|---|---|---|
| 使う口 | JS の `nem.call(name, args)`・通信路 / MCP・`M-x ai` のツール・マクロの再生・`call-command`・コマンドの中から別のコマンド | キー・`M-x`・JS の `nem.runCommand(name)`・メニュー |
| 引数 | 呼ぶ側が `args`（object）で全部渡す | 前置引数と、対話の処理（ミニバッファ）で集める |
| 前置引数（C-u） | 使わない | 使う（concepts.md §12.2） |
| ミニバッファ | 開かない（※） | 足りない引数を尋ねる |
| 誤り | 呼んだ側へ投げる（JS は例外、通信路は `{"ok": false, "error": …}`、AI にはツールの誤りとして返す） | エコー領域に文言を出し、ビープ |
| 戻り値 | 呼んだ側へ返す | 捨てる |
| マクロへの記録 | しない | する（§9.2 の条件で） |

※ 本体そのものがミニバッファを使ったり run を呼んだりするコマンドは、call でも対話になることがある（`save-buffers-kill-terminal` の確かめ・`execute-extended-command`）。前者は外の口から呼ばせない（remote の `never`）が、後者は `write` に分類されている。

### 5.2 どちらでも通る共通の手順（execute）

- **必須**: 実行は次の順。call と run で同じ。
  1. 未実装なら誤り `未実装: <name>`。
  2. いまのバッファが読み取り専用で、コマンドが「書き換えるコマンド」（§7）なら誤り `Buffer is read-only: <バッファ名>`。
  3. 取り消しの区切りを入れる（連続入力の結合を除く。concepts.md §6.1）。区切りは**入れ子の call でも入る**（いまのバッファに。ただし「対話でない・記録しない〈`recordable: false`〉・書き換えるコマンドの一覧〈§7〉に無い」の 3 つがそろう呼び出しでは入れない）。したがって、本体の中で書き換えた後に記録するコマンドを call する本体は、取り消しが 2 回に分かれる（「外側 1 回＝取り消し 1 回」は保証しない。`apply-patch`・`replace-text`・`create-file` は本体の中で前後に区切りを打つので 1 回で戻る）。直前が区切りか、記録が空なら区切りは足さない。
  4. マクロの記録の口に流す（run で、条件を満たすときだけ。§9.2）。**本体の前に**記録する。
  5. 本体を実行する。本体の間は「対話で呼ばれたか」（run とマクロの再生は真、call・外の口・JS は偽）を本体から見られる。
  5a. **読み取り専用の見張り**（2026-11-29 に直した）: 見張るのは**実行の始めのいまのバッファだけ**（`buffer` 引数で指した別のバッファは見張らない。それを書き換えるコマンド〈`apply-patch`・`replace-text`・`create-file`〉は本体で自分で拒む。§7）。本体の実行中に、そのバッファが読み取り専用のまま書き換えられたら（端末のバッファを除く）、書き換えを全部元に戻して（本文・見た目・取り消しの記録・変更の印・目印）誤り `Buffer is read-only: <バッファ名>` にする。本体が別の誤りを出したときも同じ。入れ子の内側で破ったときは内側が戻して誤りにする（外側の本体がその誤りを飲み込めば、外側は誤りにならない）。名前の一覧（§7）に無いコマンド（JS のコマンドなど）も、これで漏れない。
     - 正当な書き換え（表示のための作り直し）は見張りの外: ① 中身の作り直し（Dired・*Help*・*Customize*・*Completions* の生成）、② 書く間だけ読み取り専用を外すもの（`nem.setBufferText`・`help-with-tutorial`）、③ 読み取り専用を一時的に無視する仕組み（Emacs の `inhibit-read-only`）で包んだ書き換え（Dired の印・*compilation* と *AI* への追記）。各実装は同じ三つを用意する。
  6. いまのバッファの本文が変わっていれば領域を無効にする、など（concepts.md §4.3）。
  7. いちばん外側の実行なら「直前のコマンド」をこのコマンドの名前にする。ただし `keyboard-quit`・`universal-argument`・`universal-argument-more`・`digit-argument`・`negative-argument` は変えない。
- **必須**: 「いちばん外側」とは、別のコマンドの本体の中から呼ばれたのではないこと。コマンドの中から `call` した内側のコマンドは、「直前のコマンド」を変えない。
- **必須**: call も「直前のコマンド」を変える（外の口からの `kill-line` の後の `kill-line` は kill ring でつながる）。

### 5.3 キーから run まで

- **必須**: キーが割り当てに当たると、そのコマンドを run する。割り当てが無く、キー名が**書記素 1 つ**（修飾の無い 1 文字。`C-a`・`TAB`・`<f5>` のような名前は長さで外れる。印字できるかは検めない）なら `self-insert-command {text: その文字}` を run する。`SPC` は空白 1 文字として入れる。入力メソッドで確定した文字列も 1 回の `self-insert-command {text: 文字列}`（ミニバッファの外で 1 文字なら、先にモードのキーマップを引く。keys.md §2.4）。読み取り専用のバッファでは §5.2 の 2 で誤り `Buffer is read-only: <バッファ名>`（エコーとビープ）。
- **必須**: `C-g` は割り当てが無くても `keyboard-quit`。それ以外の割り当ての無いキーは `<キー列> is undefined` とビープ。
- キーの書き方・キーマップの引き順は keys.md。

### 5.4 外の口から来たときの文脈

- **必須**: 外の口（通信路・JS の `nem.call`・`M-x ai` のツール）からの call は、対話の状態（打ちかけのキー列・前置引数・isearch・対話の query-replace・開いているミニバッファ）に**触れない**。打ちかけのキー列と前置引数は残り、利用者の次のキーで続く。
- **必須**: 「いまのバッファ」は選んでいる窓のバッファ。ミニバッファが開いて選ばれていれば**ミニバッファ（` *Minibuf*`）**がいまのバッファになる（`buffer` 引数を持つコマンドで名前を渡せば避けられる）。パス・ディレクトリの基準（パスの展開・`pwd`・`project-info`・`grep`・端末の作業ディレクトリ）は「使っているバッファ」（ミニバッファを開いた窓のバッファ。concepts.md §2.8）。
- **必須**: 外からの call も、記録するコマンドなら「直前のコマンド」を変え、取り消しの区切りを入れ、エコーを書き換えることがある（§5.2）。

---

## 6. 対話（interactive）


### 6.1 対話の処理を持つコマンド

- **必須**: 対話の処理は「前置引数を受け取り、ミニバッファなどで引数を集め、集め終えたら続き（proceed）を呼ぶ」。ミニバッファで尋ねる場合、続きは RET のときに呼ばれる（非同期）。`C-g` で中止したら呼ばれない（コマンドは実行されず、記録もされない）。
- **必須**: 集めた引数は、call と同じ検査（§4）を通ってから本体へ渡る。
- **必須**: 例外として、対話の `query-replace`・`query-replace-regexp` は、続きを呼ばずに対話の処理の中で置換を始め、応答のキーで進める。
  - 読み取り専用のバッファでは、**尋ねる前に**誤り `Buffer is read-only: <バッファ名>`（Emacs と同じ）。
  - 置換の始まりは §5.2 の共通の手順（読み取り専用の検査・取り消しの区切り・直前のコマンド）を通る。ただし本体の前の記録はしない（記録は終えたときに応答の列ごと流す。§9.3）。
  - 応答のキー（`y`・`n`・`!` …）は手順の外で受ける。取り消しは対話の全体で 1 回（Emacs と同じ）。直前に打った文字とはまとまらない。
  - （2026-11-29 に直した。以前は始まりも共通の手順を通らず、読み取り専用の検査と取り消しの区切りが無かった）
- **推奨**: よくある型:
  - 文字列を 1 つ尋ねる。尋ねた文字列を値に変えられなければ誤り `値が読めません: <入力>`。
  - 前置引数があればそれを、無ければ数を尋ねる（`goto-line`・`goto-char`）。数でなければ誤り `数ではありません: <入力>`。
  - 引数が揃っていれば尋ねない（`save-buffer` はファイルのあるバッファでは尋ねない）。
  - 空の入力は既定を使う（`switch-to-buffer`・`kill-buffer` は `(default <名前>)` をプロンプトに出し、空なら既定の名前を渡す）。

### 6.2 対話の処理を持たないコマンド

- **必須**: 対話の処理が無いコマンドを run すると:
  1. 前置引数があり、引数 `count` を持てば `count` に入れる。
  2. `self-insert-command` なら `text` に打った文字を入れる。
  3. それでも必須の引数が欠けていれば、誤り `<name>: 引数 <引数名> が要ります（対話では集められません）`（例: `M-x set-mark`・`M-x buffer-substring`）。
  4. 残りは既定値で本体を呼ぶ。

### 6.3 M-x

- **必須**: `execute-extended-command`（`M-x`）はコマンド名をミニバッファで読み（実装済みのコマンド名を補完。一致が要る。履歴 `command`）、そのコマンドを **run** する（対話で引数を集める）。前置引数は選んだコマンドへ渡す。
- **必須**: 構造化して `execute-extended-command {command, prefix}` を呼んでも、中で run する（対話になる）。外の口からは使わず `call-command` か直接呼ぶ。

---

## 7. 読み取り専用のバッファで拒むコマンド


- **必須**: 次のコマンドは、いまのバッファ（`buffer` 引数を持つものはそのバッファ）が読み取り専用なら、何もせずに誤り `Buffer is read-only: <バッファ名>` を返す。
  - 共通の手順（§5.2 の 2）で、本体の前に拒むもの: `self-insert-command`・`insert`・`newline`・`open-line`・`indent-for-tab-command`・`delete-char`・`delete-backward-char`・`delete-region`・`kill-line`・`kill-word`・`backward-kill-word`・`kill-region`・`undo`・`llm`・`query-replace`・`query-replace-regexp`・`yank-pop`・`insert-register`・`fill-paragraph`・`comment-line`・`comment-dwim`・`dabbrev-expand`・`erase-buffer`
  - 本体で拒むもの: `yank`（端末の char モードを除く）・`erase-buffer`・`apply-patch`・`replace-text`・`create-file`・`shell-command-on-region`（`replace` が真のとき）
- **必須**: `kill-ring-save`・移動・検索・状態を読むコマンドは拒まない。
- **必須**: 上の一覧に無いコマンド（JS で定義したコマンドを含む）が読み取り専用のバッファを書き換えたら、§5.2 の 5a の見張りが書き換えを戻して同じ誤りにする。一覧は「前に拒む」（kill ring などの副作用を起こさない）ためのもので、漏れても書き換えは通らない（2026-11-29 に直した。以前は `yank-pop`・`insert-register`・`fill-paragraph`・`comment-line`・`comment-dwim`・`dabbrev-expand`・`query-replace(-regexp)`・JS のコマンドが読み取り専用のバッファを書き換えた）。

---

## 8. 未実装


- **必須**: UI ファースト（口を先に作る）。口（キー・名前）だけ先に作り、中身の無いコマンドは**登録簿に載せたまま** `implemented: false` にする。
- **必須**: 未実装のコマンドは:
  - 引数を持たない。doc は `未実装`（または与えた説明）。マクロに記録しない。
  - call では誤り `未実装: <name>` を投げる。run（キー・M-x）ではエコー領域に `未実装: <name>` を出してビープ。落ちない・黙らない。
  - `M-x` の補完の候補に出さない（一致が要るので `M-x transpose-chars RET` は ` [No match]` になり、M-x からは届かない。届くのはキー〈`C-t` など〉と call）。ツールの一覧（schema）に出さない。`call-command` で呼ぶと誤り `未実装: <name>`。
  - `describe-command` では名前の後ろに `（未実装）` を付けて説明する。
- 現在の未実装（registry.json の `implemented: false`）: `transpose-chars`（`C-t`）・`capitalize-word`（`M-c`）・`upcase-word`（`M-u`）・`downcase-word`（`M-l`）・`redo`。キーは割り当ててある。
- **必須**: 外の依存が無いときに動けないコマンドも、同じ文言で答える: `eval-expression`（JavaScript が無い）→ `未実装: eval-expression`、`load-file` → `未実装: load-file（JavaScript が無い）`、`llm`（AI の口が無い）→ `未実装: llm`（同梱の JS から呼んでも同じ）。

---

## 9. キーボードマクロ


### 9.1 形

- **必須**: マクロはキー列ではなく **呼び出し `{name, args}` の列**。AI のツールコールと同じ形で、JSON で見られ、AI が組み立てた列を流しても同じ結果になる。

  ```json
  [
    {"name": "self-insert-command", "args": {"text": "- "}},
    {"name": "move-end-of-line",    "args": {}},
    {"name": "self-insert-command", "args": {"text": "!"}},
    {"name": "next-line",           "args": {}},
    {"name": "move-beginning-of-line", "args": {}}
  ]
  ```
  （`C-x ( - SPC C-e ! C-n C-a C-x )` の記録。検査で確かめている）

### 9.2 何を記録するか（記録の口）

- **必須**: 記録するのは、次をすべて満たす実行だけ:
  1. **run**（対話）で実行された（call・マクロの再生・ツールコールは記録しない）。
  2. コマンドが `recordable`（registry.json の `recordable`、generated の rec 列）。
  3. いちばん外側の実行（記録するコマンドの本体の中から呼ばれた内側のコマンドは記録しない）。
  4. 実行の時点でミニバッファが開いていない（ミニバッファの中での文字入力・編集は記録しない）。
- **必須**: ミニバッファで集めた引数は、**解決済みの値として**記録する。ミニバッファは確定の時点で閉じてから続きを呼ぶので、`C-x C-f {tmp}/a.txt RET` は `find-file {"path": "{tmp}/a.txt"}`、`M-x goto-line RET 5 RET` は `goto-line {"line": 5}` として記録される。再生ではミニバッファを開かない。
- **必須**: `M-x` 自体（`execute-extended-command`）は記録しない。`M-x` で選んだコマンドが上の条件で記録される。`M-x` を `C-g` でやめたら何も記録しない。
- **必須**: 前置引数は引数として記録する: `C-u 3 C-f` → `forward-char {"count": 3}`。
- **必須**: **既定値と等しい引数は記録しない**（読みやすく、AI のツールコールと同じ形に）。`C-f` は `forward-char {}`（`{"count": 1}` ではない）。既定値が null の引数は、渡さなければもともと無い。
- **必須**: 続けて打った文字は 1 つにまとめる: 直前の記録も `self-insert-command` で、どちらも `count` が 1（省略）なら、`text` をつないだ 1 つの呼び出しにする。`a` `b` → `self-insert-command {"text": "ab"}`。`C-u 3 a` のように count のあるものはまとめない。
- **必須**: 記録は本体の実行の**前**に行う。ただし、対話（キー・M-x）で走らせたコマンドが**誤りで終わったら**、そのコマンドを記録から取り除き、**記録も終える**（定義中のマクロは、そこまでの記録で定義済みになり、最後のマクロになる。モードラインの ` Def` は消える。エコーの誤りの文はそのまま）。Emacs の `command-error-default-function` が呼ぶ `discard-input` が、定義中なら `cancel-kbd-macro-events`（最後のコマンドを捨てる）に続けて `end_kbd_macro`（定義を終える）を呼ぶのと同じ（src/keyboard.c・src/macros.c）。たとえば `C-x (` `a` `C-f`（末尾）の後、マクロは `a` だけで、記録は止まっている。ミニバッファの `C-g`（中断。誤りではない）では定義を終えない。読み取り専用・未実装で拒まれたコマンドも誤りなので同じ（そのコマンドは記録に無く、記録は終わる）。誤りで終わらないコマンドの記録は今までどおり。2026-12-03 に決定。
- **必須**: 記録しないもの（`recordable: false`）の主なもの:
  - マクロのコマンドそのもの（`start-kbd-macro`・`end-kbd-macro`・`call-last-kbd-macro`・`kmacro-*`・`name-last-kbd-macro` ほか）
  - 前置引数（`universal-argument`・`universal-argument-more`・`digit-argument`・`negative-argument`）・`keyboard-quit`
  - 質問の途中のコマンド（`query-replace-act`・`-skip`・`-act-and-show`・`-act-and-exit`・`-automatic`・`-backup`・`-exit`・`-quit`・`-help` と `y-or-n-p-insert-y`・`-n`・`-other`。質問の途中だけ効き、質問が無ければ誤り `<名前> is not active`。結果は終えたとき 1 つの `query-replace {from, to, answers}` で記録する）
  - ミニバッファの操作（`exit-minibuffer`・`minibuffer-complete*`・`*-history-element`）・`execute-extended-command`
  - 状態を読むだけのコマンド（`point`・`buffer-info`・`region`・`window-list`・`describe-*` ほか）
  - JS の `nem.message`・`nem.setBufferText` の本体（`message`・`set-buffer-text`。JS から名前で呼ばれる。ad1-commands §8.1）
  - インクリメンタル検索の開始（`isearch-forward` ほか入口の 4 つ）・検索中のコマンド（`isearch-repeat-forward`・`isearch-repeat-backward`・`isearch-delete-char`・`isearch-exit`・`isearch-abort`・`isearch-yank-word-or-char`・`isearch-printing-char`。検索中だけ効き、検索中でなければ誤り `isearch is not active`。features §9）と `query-replace`・`query-replace-regexp` の直接の実行（どれも下の「結果」で記録する）
  - `call-command`・未実装のコマンド
  正確な一覧は registry.json の `recordable`。
- **必須**: 記録中（定義中）でなくても、記録の口に流れた呼び出しは外の観測者（呼び出しの観測の口）にも渡す。マクロの再生中は、マクロの列には足さない。

### 9.3 モードのある操作の記録（結果として記録する）

- **必須**: **インクリメンタル検索**（`C-s`・`C-r`・`C-M-s`・`C-M-r`）は、途中経過ではなく、**抜けたときの結果**を 1 つの呼び出しとして記録する。
  - 一致していて（失敗中でなく）、文字列が空でないときだけ記録する。`C-g` でやめた・一致しないまま抜けたときは記録しない。
  - 名前: 前向き `search-forward`・後ろ向き `search-backward`。正規表現は `re-search-forward`・`re-search-backward`。
  - 記録は**検索を始めた位置から再生して、抜けた時点のポイントに着く**呼び出しにする（2026-11-30 に直した。以前は向きを替えた打鍵を数えず、`C-s foo C-s C-r RET` が `search-backward {"count": 2}` になって再生で別の所へ着いた）。次の順で決める。各「1 回」は `search-*`／`re-search-*` の本体と同じ規則（前向きは一致の後ろへ、後ろ向きは一致の頭へ。空の一致は採って動かない〔Emacs の `search_buffer_re`〕）で数える。
    1. 抜けた時点の向き d で、始めた位置から n 回探すとポイントに着くなら、`d の名前 {string, count: n}` の 1 つ（n が 1 なら `count` を省く）。
    2. 着かない（向きを替えて始めた位置の反対側の一致にいる・端で一周した）なら、逆の向きで、いまの一致の向こうの端（d が後ろ向きなら一致の後ろ、前向きなら一致の頭）まで k 回探し、そこから d で 1 回探してポイントに着くなら、`逆の向きの名前 {count: k}` と `d の名前 {}` の 2 つ。
    3. どちらでも着かなければ（正規表現の空の一致を重ねたとき。isearch は空の一致の次の探し始めで 1 文字進める〔後ろ向きは戻る。`isearch-repeat`〕が、本体の `count` は空の一致で進まない）、isearch がしたとおりに、始めた位置から並べる: 探す（本体の 1 回）を、続く空でない一致の分だけ `count` にまとめ、空の一致の次の探し始めの前に、`forward-char {}`（後ろ向きは `backward-char {}`）の呼び出しを挟む。再生すると始めた位置から同じ位置に着く（例: `ab⏎cd` の頭で `C-M-s ^ C-M-s RET` → `re-search-forward {"regexp":"^"}`・`forward-char {}`・`re-search-forward {"regexp":"^"}`。ポイントは 3）。始めた位置の空の一致（`C-M-s ^ RET`）は、本体が空の一致を採るので `re-search-forward {"regexp":"^"}` の 1 つで着く（ポイントは動かない）。重なる一致〈`aaaa` で `aa`〉は isearch も本体も 1 つの一致として次へ進む〔features §9。2026-12-03〕。
  - 2 の形を再生すると、2 つ目の検索が自分の前の位置にマークを置く（再生は対話で呼んだのと同じ扱い。§9.5）ので、マークは対話の isearch（始めた位置）と違い、一致の向こうの端になる（既知の問題。マークまで揃えるなら誤りを出したコマンドの記録・再生の中の「直前のコマンド」の問題と一緒に）。
  - 引数: 文字列は `string`（正規表現は `regexp`）。
  - 例: `C-s two RET` → `search-forward {"string": "two"}`。`C-s two C-s C-s RET` → `search-forward {"count": 3, "string": "two"}`。`C-M-s t.o RET` → `re-search-forward {"regexp": "t.o"}`。`x foo y foo z foo` の頭で `C-s foo C-s C-r RET`（ポイントは 2 つ目の foo の頭）→ `search-forward {"count": 2, "string": "foo"}`・`search-backward {"string": "foo"}`。
  - 検索を `C-a` などのコマンドのキーで抜けたときは、検索の結果を記録してから、そのコマンドを記録する。
- **必須**: **query-replace**（`M-%`・`C-M-%`）は、置換を終えたときに、**応答の列**ごと 1 つの呼び出しとして記録する。
  - `query-replace {"from": "two", "to": "2", "answers": "!"}`。`answers` は打った応答を 1 文字ずつ並べたもの: `y`（`SPC`・`y`）・`n`（`DEL`・`n`）・`!`・`.`・`,`・`^`・`q`（`RET`・`q`）に、段 7 で `u`・`U`（取り消し）・`e`（置換する文字列の編集。文字列は引数 `edits` の配列に入れた順）・`r`・`w`（再帰編集。止まった続きは `query-replace-continue {answers, edits?}`）を足した（ad1-commands §7.4）。引数 `delimited`（語の境目に挟まれた一致だけ）・`backward`（後ろ向き）もある。
  - 一致が一つも無くて始まらなかったとき・`C-g` でやめたときは記録しない。
  - 構造化して呼ぶと、`answers` の文字を順に応答として流す。省くと `!`（残りすべて）。応答を流し終えても置換が続いていれば、そこで終える。戻り値は置き換えた数。
  - 例（検査）: `C-s two RET`、`M-% two RET 2 RET !` を記録 → `[search-forward {string: "two"}, query-replace {from: "two", to: "2", answers: "!"}]`。`"one two three two"` で再生すると `"one two three 2"`。

#### 9.3.1 記録の例（表）— 必須

上の規則を例にした表。「操作」の列は左から順に打つ。**引用符つき**（`"two"`）は文字を打ち、引用符なし（`C-s`・`RET`・`M-%`・`SPC`）はキー。「点」は操作の前のポイント（先頭・末尾）。操作は `C-x (` と `C-x )` の間で行い、「記録」は `kbd-macro-contents` の戻り値（JSON。鍵の順は問わない）。実装はこの表のとおりに記録する。

| 例 | バッファ | 点 | 操作 | 記録 |
|---|---|---|---|---|
| i1 | `one two three two` | 先頭 | `C-s` `"two"` `RET` | `[{"name":"search-forward","args":{"string":"two"}}]` |
| i2 | `one two two two end` | 先頭 | `C-s` `"two"` `C-s` `C-s` `RET` | `[{"name":"search-forward","args":{"count":3,"string":"two"}}]` |
| i3 | `one two three two` | 先頭 | `C-M-s` `"t.o"` `RET` | `[{"name":"re-search-forward","args":{"regexp":"t.o"}}]` |
| i4 | `x foo y foo z foo` | 先頭 | `C-s` `"foo"` `C-s` `C-r` `RET` | `[{"name":"search-forward","args":{"count":2,"string":"foo"}},{"name":"search-backward","args":{"string":"foo"}}]` |
| i5 | `one two` | 先頭 | `C-s` `"tw"` `C-g` | `[]` |
| i6 | `one two` | 先頭 | `C-s` `"zzz"` `RET` | `[]` |
| i7 | `one two three` | 末尾 | `C-r` `"two"` `RET` | `[{"name":"search-backward","args":{"string":"two"}}]` |
| i8 | `one two three` | 末尾 | `C-M-r` `"t.o"` `RET` | `[{"name":"re-search-backward","args":{"regexp":"t.o"}}]` |
| i9 | `one two` | 先頭 | `C-s` `"two"` `C-a` | `[{"name":"search-forward","args":{"string":"two"}},{"name":"move-beginning-of-line","args":{}}]` |
| q1 | `one two three two` | 先頭 | `M-%` `"two"` `RET` `"2"` `RET` `!` | `[{"name":"query-replace","args":{"answers":"!","from":"two","to":"2"}}]` |
| q2 | `two two` | 先頭 | `M-%` `"two"` `RET` `"2"` `RET` `y` `n` | `[{"name":"query-replace","args":{"answers":"yn","from":"two","to":"2"}}]` |
| q3 | `one two two` | 先頭 | `M-%` `"two"` `RET` `"2"` `RET` `SPC` `q` | `[{"name":"query-replace","args":{"answers":"yq","from":"two","to":"2"}}]` |
| q4 | `one two` | 先頭 | `M-%` `"zzz"` `RET` `"2"` `RET` | `[]` |
| q5 | `one two` | 先頭 | `M-%` `"two"` `RET` `"2"` `RET` `C-g` | `[]` |

### 9.4 記録のコマンド

| コマンド | キー | 振る舞い |
|---|---|---|
| `start-kbd-macro {append}` | `C-x (` | 記録を始める。`append` が真（`C-u C-x (`）なら最後のマクロの後ろに足す。記録中なら誤り `Already defining keyboard macro`。`Defining kbd macro...`／`Appending to kbd macro...` |
| `end-kbd-macro` | `C-x )` | 記録を終え、最後のマクロにする。戻り値は呼び出しの数。記録中でなければ誤り `Not defining kbd macro`。`Keyboard macro defined` |
| `kmacro-start-or-end` | `<f3>` | 記録していなければ始め、記録中なら終える |
| `kmacro-end-or-call-macro {count}` | `<f4>` | 記録中なら終え、そうでなければ最後のマクロを count 回流す |
| `keyboard-quit` | `C-g` | ミニバッファの外で記録中なら記録をやめる（最後のマクロは前のまま）。`Keyboard macro aborted` |

- **必須**: 記録中はモードラインのモード名の後ろに ` Def` を出す。
- **必須**: 記録中に**対話で走らせたコマンドが誤りで終わったら**、そのコマンドを記録から捨て、**定義も終える**（最後のマクロは捨てた後の記録になる。`Keyboard macro defined` は出さない）。たとえば記録中の 2 度目の `C-x (`（`Already defining keyboard macro`）で定義は終わり、その後の打鍵は記録されない。Emacs の `command-error-default-function` は `Fdiscard_input` を呼び、`Fdiscard_input` は定義中なら `Fcancel_kbd_macro_events`（最後のコマンドを捨てる）に続けて `end_kbd_macro` を呼ぶ（src/keyboard.c・src/macros.c）。ただしミニバッファの `C-g`（`minibuffer-quit`）では定義を終えない。2026-12-03 に決定（S-90 の 5）。

### 9.5 再生

- **必須**: `call-last-kbd-macro {count}`（`C-x e`）は最後のマクロの各呼び出しを順に **call**（構造化）で実行する。これを `count` 回。
  - `count` が 0 以下（`C-u 0 C-x e`）なら誤りが出るまでくり返す（上限 100000 回）。誤りで止まっても、それ自体は誤りにしない。
  - `count` が 1 以上なら、誤りが出たらそこで止め、誤りを返す。
  - マクロが空なら誤り `No kbd macro has been defined`。記録中に呼ぶと誤り `Can't execute anonymous macro while defining one`。
  - 終えたら `(Type e to repeat macro)`（`e` は繰り返しのキー）を出し、**直後に繰り返しのキー（呼んだキー列の最後のキー。`C-x e` なら `e`・`C-c m` なら `m`。ad1-commands §5.1。2026-12-03 に直した。以前は `e` 固定）を打つと同じマクロをもう一度流す**。待ちの間の繰り返しのキーは `call-last-kbd-macro` を run するが、記録しない（`recordable: false`）。ほかのキーは待ちを解くだけで飲み込まず、そのキーとして普通に処理・記録する。待ちとエコーは**キー列（2 打以上）で対話で呼んだとき**だけ立てる（Emacs の `kmacro-call-macro` は `(> (length (this-single-command-keys)) 1)` のときだけ、かつ引数が `(or (null arg) (> arg 0))` のとき〔`C-u 0 C-x e`・負の数では作らない〕だけ繰り返しのキーを作る。エコー「`(Type e to repeat macro)`」は、エコーにすでに文言が出ていれば出さない。`M-x`・1 打の割り当て〔`F4`〕・外の口・JS・call からは立てない）。外の口・JS・call（`kmacro-end-or-call-macro` の中を含む）から呼んだときは立てないので、利用者が次に打つ `e` は普通の文字になる（2026-11-30 に直した。以前は本体が常に立て、通信路から呼んだ後に利用者の `e` でマクロが流れた）。
- **必須**: 再生の中の呼び出しは call なので、前置引数・ミニバッファを使わず、記録もしない。ただし「直前のコマンド」（`last-command`）は**1 つ 1 つの呼び出しが変える**（Emacs の `execute-kbd-macro` はマクロの 1 つ 1 つを `command_loop_1` で走らせる。src/macros.c）。したがって再生の中でも、連続 kill の結合・`yank-pop`・連続入力の取り消しの束・上下移動の桁の保持が、対話で打ったときと同じに働く。再生を終えたあとの直前のコマンドは `call-last-kbd-macro`（いちばん外側）。2026-12-03 に決定。
- **必須**: 再生の中の各呼び出しの前に取り消しの区切りが入る（呼び出しごとに 1 回）。

### 9.6 名前を付けたマクロ（保存）

- **必須**: `name-last-kbd-macro {name}` は最後のマクロに名前を付け、**その名前のコマンド**として登録する。
  - 名前は前後の空白を除き、空・空白を含むものは誤り `名前に空白は使えません: <name>`。マクロが無ければ誤り `No kbd macro has been defined`。
  - 実装済みの組み込み（または JS）のコマンドと同じ名前は誤り `<name> は既にあるコマンドです`。未実装のコマンドの名前・既にある名前付きマクロの名前は上書きできる。
  - 登録したコマンドは引数 `count: integer = 1` を持ち、マクロを count 回流す（再生の規則は §9.5）。doc は `キーボードマクロ（<n> 個のコマンド）: <名前1> → <名前2> → …`。`recordable: true`・対話の処理なし・remote は `write`（外からは `remote-allow-write` が t のときだけ）。利用者のマクロなので registry.json には出ない。
  - したがって `M-x` で呼べ、キーにも割り当てられ、AI のツール・MCP のツールにもなる。
- **必須**: 名前を付けるたびに、名前付きマクロ全体を `<状態の置き場>/macros.json` に書く（保存先が無い検証の環境では書かない）。形:

  ```json
  {
    "insert-ab": [{"args": {"text": "ab!"}, "name": "self-insert-command"}],
    "comment-line-js": [{"args": {}, "name": "comment-line"}, {"args": {}, "name": "next-line"}]
  }
  ```
  起動時に読み、各マクロをコマンドとして登録する。読むときは `args` が無い要素を `{}` とみなし、`name` の無い要素は捨てる。組み込みのコマンドと同じ名前のマクロは登録しない（読めなかったものとして報告する）。macros.json は同梱の JS・init.js より先に読むので、JS のコマンドと同じ名前のマクロはここでは弾かれず、後から JS の定義が黙って置き換える（既知の問題。未決）。読めないファイルは報告して飛ばす（files-state.md）。
- **必須**: `delete-kbd-macro {name}` は名前付きマクロを消し、コマンドも登録簿から除き、ファイルを書き直す。無い名前は誤り `そのマクロはありません: <name>`。
- **必須**: `kbd-macro-contents {name}` は中身を `[{name, args}]` で返す（`name` を省くと最後のマクロ）。`list-kbd-macros` は `{名前: [{name, args}]}` を返し、`*Help*` にも出す。`describe-kbd-macro` は最後のマクロを `*Help*` に出す。
- **推奨**: 表示の形（`describe-kbd-macro`・`list-kbd-macros`）は 1 行 1 呼び出しで `<name> <args の JSON>`（args が空なら名前だけ）。例 `self-insert-command {"text":"ab!"}`。

---

## 10. 名前の付け方の約束


- **必須**: **名前は GNU Emacs に従う**（2026-12-01 に確認）。GNU Emacs に同じ働きのコマンドがあるものは、**同じ名前**にする。設定項目（Emacs の変数）と顔の名前も同じ（`truncate-lines`・`display-line-numbers`・`line-move-visual`・`bold-italic`）。既定のキーも GNU Emacs のキーにする。まだ合っていない名前は §10.1。（例: `forward-char`・`kill-region`・`find-file`・`switch-to-buffer`・`query-replace`・`start-kbd-macro`・`describe-key` …）。引数の名前は Emacs の引数の意味を写すが、型と既定値は登録簿に従う。
- **必須**: nem 独自のコマンドは、小文字の英語の語を `-` でつなぐ（`buffer-lines`・`search-lines`・`apply-patch`・`replace-text`・`call-command`・`terminal-send-key`）。機能のまとまりは頭の語をそろえる（`terminal-*`・`dired-*`・`customize-*`・`llm-*`・`markdown-*`）。
- **必須**: モードを入り切りするコマンドはモードの名前そのもの（`c-mode`・`read-only-mode`。options-modes.md）。
- **必須**: コマンド名に使う字は、ツールの名前にそのまま使えるよう `[a-z0-9-]` を基本にする。それ以外の字（`c++-mode` の `+`）を使った名前は、MCP では読み替える（`+` → `plus`、`[A-Za-z0-9_-]` 以外 → `_`、64 字で切る。remote-mcp.md）。新しく作る名前では `+` などを使わない（**推奨**）。
- **必須**: 空白を含む名前は作らない（`name-last-kbd-macro` は拒む）。
- **推奨**: 読むだけのコマンドは名詞（`point`・`region`・`buffer-info`・`window-list`）、書き換えるコマンドは動詞で始める。

### 10.1 GNU Emacs の名前とまだ違うもの

各実装でいまはこの名前を使う（片方だけを変えない）。直すかは未決。

| nem の名前 | GNU Emacs の名前 |
|---|---|
| `set-option` | `set-variable` |
| `describe-option` | `describe-variable` |
| `redo`（未実装） | `undo-redo` |

この表は、気づいたものだけで、登録簿の全部を突き合わせた結果ではない。

---

## 11. 主なコマンドの振る舞いと戻り値


例はどれも、`*scratch*` を空にして `insert {"text": "hello world"}` をした後の状態から。JSON の鍵の順序は意味を持たない。

### 11.0 戻り値の型（returnType）— 必須

- registry.json の各コマンドは `returnType` を持つ。値は型の名前 `integer`・`string`・`boolean`・`array`・`object`・`any`・`null` のどれか、または `|` でつないだもの（例 `"string|null"`＝文字列か null、`"object|string"`＝`shell-command` の通常の実行は object・末尾 `&` は端末のバッファ名）。
- 個別に型を決めていないコマンドは、`returns`（説明）が空なら `null`、あれば `any`。
- **JS の `defineCommand` で定義したコマンド**（追跡表 S-56）は、宣言の既定が `any`（`options.returnType` で絞れる。js-api §3.4）。登録簿に同じ名前があれば（同梱の JS）その型のまま。
- 仕様の突き合わせ（`spec-diff.py`）は `returnType` を必須として比べる。台本の実行器は、どの `call` の段でも、実際の戻り値が `returnType` に合わなければ FAIL にする（conformance.md）。実装の検査も全コマンドの戻り値を照らす。
- 2026-11-29: `goto-char`・`goto-line`・`insert` などは整数を返すのに `returns` が空だったので直した（いまは `integer`）。

### 11.1 状態を読む

**point** → integer。ポイントの位置（書記素、0 始まり）。

```json
11
```

**buffer-name** → string。`"*scratch*"`

**buffer-info** → object。

```json
{"name": "*scratch*", "file": null, "modified": true, "size": 11,
 "point": 11, "mark": null, "line": 1, "column": 11, "lines": 1}
```
- `file` はファイルの絶対パスか null。`mark` はマークの位置か null（有効かどうかは `region` の `active`）。`line` は 1 始まり、`column` は 0 始まり（concepts.md §3.3）。`lines` は行の数。

**buffer-list** → array。古い順（末尾が最も最近。concepts.md §2.4）。ミニバッファは含まない。

```json
[{"name": "*scratch*", "file": null, "modified": true, "size": 11},
 {"name": "main.c", "file": "{tmp}/src/main.c", "modified": false, "size": 1834}]
```

**region** → object か null。`set-mark {"position": 0}` の後:

```json
{"start": 0, "end": 11, "text": "hello world", "active": true}
```
マークが無ければ `null`。マークがあって無効なら `active: false`（concepts.md §4）。

**window-list** → array。いまのフレームの窓を窓の順で。`C-x 2` の後:

```json
[{"index": 0, "buffer": "*scratch*", "point": 11, "selected": true, "hscroll": 0},
 {"index": 1, "buffer": "*scratch*", "point": 11, "selected": false, "hscroll": 0}]
```
`hscroll` は窓の横のずれ（桁の数。display.md §3 の `H`。折り返しの表示では常に 0）。Emacs の `window-hscroll`（src/window.c）に当たる。2026-12-03 に足した（S-63 の 4。台本 22 で `scroll-left` の結果と自動の寄せを比べる）。

**frame-list** → array。作った順。

```json
[{"id": 1, "buffer": "*scratch*", "windows": 2, "selected": true}]
```
`buffer` はそのフレームの選んでいる窓のバッファ（ミニバッファにいるときは、ミニバッファを開いた窓のバッファ）。

**buffer-string** → string。全文。**buffer-substring {start, end}** → string。範囲の外は誤り（concepts.md §3.2）。

**current-message** → string。エコー領域の文言。

**pwd** → string。いまのバッファのディレクトリ（絶対パス・末尾に区切りを付けない）。

**completing-read-candidates {kind, input}** → array。`kind` は `command`・`buffer`・`file`（それ以外は誤り）。`input`（既定 `""`）に前方一致する候補を並べ替えて返す。`file` はいまのバッファのディレクトリから。

```json
// {"kind": "command", "input": "kill-"}
["kill-buffer", "kill-compilation", "kill-line", "kill-region", "kill-ring-save", "kill-word"]
```

**minibuffer-history {name}** → array（古い順）。`{"name": "command"}` → `["forward-char", "move-end-of-line"]`

**kbd-macro-contents {name}** → `[{name, args}]`（§9.6）。**list-kbd-macros** → `{名前: [{name, args}]}`。

**buffer-lines・search-lines** → string（行番号つきの文字列。形は concepts.md §13.2）。

### 11.2 動かす・書き換える

| コマンド | 戻り値 | 要点 |
|---|---|---|
| `insert {text}` | integer: 挿入後のポイント | `{"text": "hello world"}` → `11` |
| `goto-char {position}` | integer: 移った位置 | 範囲の外は丸める |
| `goto-line {line}` | integer: 移った位置 | 1 始まり。範囲の外は丸める |
| `search-forward {string, count}` | integer: 一致の後ろ | 見つからなければ誤り `Search failed: "<string>"`。小文字だけの文字列は大小を区別しない。**対話で呼んだとき（キー・M-x・マクロの再生）だけ**動く前の位置にマーク。構造化の呼び出し（外の口・JS）では置かない（re-search-* と同じ規則。2026-11-29 に直した） |
| `search-backward {string, count}` | integer: 一致の頭 | 同上 |
| `re-search-forward {regexp, count}`・`re-search-backward` | integer | 正規表現は ICU（`^`・`$` は行の頭・終わり）。空の一致も採る（探し始めの位置の空の一致でポイントは動かない。`count` 回とも同じ位置のことがある。Emacs の `search_buffer_re`）。`re-search-backward` は一致の終わりがポイント以下のうち頭が最も後ろのもの（features §9）。マークは search-* と同じ規則（対話でだけ置く。以前は置かなかった） |
| `delete-region {start, end}` | string: 消した文字列 | kill ring に入れない。`{"start": 5, "end": 11}` → `" world"` |
| `forward-char {count}` ほか移動 | null | 端を越えると端まで動いて誤り |
| `find-file {path, line?, column?}` | string: バッファ名 | ディレクトリなら Dired のバッファ名。無いファイルは新しいバッファ（`(New file)`）。`line`（1 始まり。範囲の外は端に丸める）があればその行の `column`（1 始まり。省略で 1。行の端に丸める）へ移り、窓の中央に寄せる。**外の口（OS の「開く」の操作・コマンドラインのファイル）が呼ぶ**（ad1-commands §8.1。`line`・`column` は Emacs の `find-file` に無い**追加**の引数） |
| `find-file-other-window {path}`・`find-file-read-only-other-window {path}` | string: バッファ名 | 別の窓で開く（concepts.md §7.4）。`-read-only-` は読み取り専用にする |
| `switch-to-buffer {name}` | string: バッファ名 | 無ければ作る |
| `switch-to-buffer-other-window {name}`・`display-buffer {name}` | string: バッファ名 | 別の窓に出す（concepts.md §7.4）。`display-buffer` は選択窓を変えない |
| `dired-other-window {directory}` | string: バッファ名 | Dired を別の窓で開く（concepts.md §7.4） |
| `kill-buffer-and-window` | boolean: 閉じたか | いまのバッファと窓を閉じる。最後の 1 つなら誤り（concepts.md §7.4） |
| `message {text}` | null | エコー領域に text を出す（前の文言を置き換える）。`nem.message` の本体（AD-1。ad1-commands §8.1）。`rec: false`・`int: false`。Emacs の `message` は format 文字列を取るが、nem は文字列をそのまま出す（追加） |
| `set-buffer-text {name, text}` | null | 名前 name のバッファの中身を text で丸ごと置き換える。無ければ作る（新しいバッファのディレクトリは作業のバッファから）。いまのバッファ・窓・ポイントの選択を変えない。読み取り専用でも書く。書いた後の変更の印は、ファイルを訪れているバッファは変更あり・ファイルの無い特殊なバッファは変更なし（S-48。js-api §3.1）。`nem.setBufferText` の本体（AD-1。ad1-commands §8.1）。`rec: false`。Emacs に無い名前（追加） |
| `set-buffer-modified-p {flag}` | boolean: flag | いまのバッファの変更の印を flag（true で変更あり・false で変更なし）にする。Emacs の `set-buffer-modified-p`（S-48）。`rec: false`・`int: false` |
| `cd {directory}` | string: 新しいディレクトリ | |
| `query-replace {from, to, answers}` | integer: 置き換えた数 | §9.3 |
| `replace-text`・`apply-patch`・`create-file` | string: `ok: …` | concepts.md §13.2 |
| `end-kbd-macro` | integer: 呼び出しの数 | |
| `make-frame` | integer: フレームの数 | |
| `call-command {name, args}` | そのコマンドの戻り値 | §11.3 |
| それ以外の多く | null | registry.json の `returns` が空 |

- **必須**: 戻り値の**型と形**（registry.json の `returnType`、object の鍵の名前）は §11.0 とこの節に揃える。`ok: …` などの文字列の戻り値の文言も**必須**（§0）。

### 11.3 call-command

- **必須**: `call-command {name, args}` は、名前のコマンドを `args`（既定 `{}`）で **call** し、その戻り値を返す。ツールの一覧に出していないコマンドを AI・MCP から呼ぶための口。
  - 自分自身は呼べない（誤り `call-command は入れ子にできません`）。
  - 無い名前は誤り `<name> は定義されていません（M-x apropos-command で探す）`。未実装は `未実装: <name>`。
  - 記録しない。外の口（通信路）は `call-command` 自身の許可（`write`）に加え、**中の `name` のコマンドにも同じ許可を当てる**。`never` のもの・`remote-allow-write` が nil のときの `write` のものは誤り `<name> は外からは呼べません`（2026-11-29 に直した。remote-mcp.md §2.4）。`M-x ai` のツールとして呼んだときも、中の名前が never なら誤り（ツールの結果 `ERROR: <name> は AI のツールからは呼べません`）。2026-11-30 に直した（その前半。ai.md §5.4）。

  ```json
  {"name": "call-command", "args": {"name": "goto-line", "args": {"line": 10}}}
  ```
  → `123`（10 行目の頭の位置）

### 11.4 describe-command

- **必須**: `describe-command {name}` は説明の文（string）を返す（2026-11-29 に直した。以前は null）。対話で呼んだとき（`<f1> x`・M-x・マクロの再生）だけ、同じ文を `*Help*` にも出す。外の口・JS から呼んだときは窓を変えない（remote の `read` に分類しているため）。無い名前は誤り `<name> は定義されていません`。
- **必須**: 文の書式（§0。AI が読む面）。`\n` は改行、`[…]` は条件が合うときだけ、`「…」` は字のまま:

  ```
  文     ::= 名前 [「（未実装）」] \n \n doc \n
             [ \n 「キー: 」 キー \n ]                   … キーがあるときだけ
             [ \n 「引数:」 \n 引数行 { \n 引数行 } \n ] … 引数があるときだけ（宣言の順）
             [ \n 「戻り値: 」 returns \n ]              … returns が空でないときだけ
             \n 「マクロに記録: 」（「する」|「しない」） \n
             \n 「ツール定義:」 \n schema の正規形 \n
  引数行 ::= 「  」 引数名 「 (」 型 [ 「, 省略可」 [ 「 既定 」 既定値 ] ] 「) — 」 引数の doc
  ```
  - 「省略可」は既定値のある引数に付く。「既定 <既定値>」は既定値が null でないときだけ。既定値は §3.3 の正規形（一番外の真偽は `t`／`nil`、整数は十進、文字列は `"…"`、配列・オブジェクトは詰めた JSON）。
  - キーは §11.5 の規則で選んだ 1 つ。schema の正規形は §3.2・§3.3（`required` を常に付ける・鍵の順）。
  - 例（`forward-char`）:
    ```
    forward-char

    ポイントを count 文字進める

    キー: <right>

    引数:
      count (integer, 省略可 既定 1) — 繰り返し回数。負なら逆向き（C-u の前置引数）

    マクロに記録: する

    ツール定義:
    {"description":"ポイントを count 文字進める","input_schema":{"properties":{"count":{"default":1,"description":"繰り返し回数。負なら逆向き（C-u の前置引数）","type":"integer"}},"required":[],"type":"object"},"name":"forward-char"}
    ```
    （最後の行の後ろに改行 1 つ。doc の言い回しは比べないが、文の骨組み〈見出しの語・空行・引数行の形〉は必須）

### 11.5 where-is とキーの選び方 — 必須

- `where-is {name}` は、そのコマンドのキーを 1 つ文字列で返す（無ければ null）。エコーは `<name> is on <キー>` か `<name> is not on any key`。
- 選び方（`describe-command` の「キー:」・`describe-key` の *Help*・`apropos-command`・`list-kbd-macros` も同じ）: **いまのバッファで実際に効くキーだけ**を返す（Emacs の where-is と同じ考え。2026-11-30 に直した。以前はメジャーモードと全体だけを見て、隠された割り当ても返した）。
  1. キーを引く順（keys.md §4.2。ミニバッファにいればミニバッファ → 端末のバッファなら端末 → 入っているマイナーモード → メジャーモードの子 → 親 → 全体。ミニバッファにいるときはモードのキーマップを見ない）に、キーマップごとに、そのコマンドに割り当てた列をキー名の文字の順に深さ優先で並べる。
  2. 並べた順に、その列をいまの状態で引き直し（キー入力の処理と同じ引き方）、**同じコマンドになる最初の 1 つ**を返す。ほかのキーマップが先に取る列（隠された割り当て）は飛ばす。キー入力の処理は 1 打ごとに引くので、列の途中の各段も引き直して前置きであることを確かめる（上位のキーマップが `C-x` をコマンドに取れば `C-x C-f` も隠れる。keys.md §4.2）。端末の char モードでは、先頭のキーをキーマップ `terminal-char` が取る（割り当てか `null` の印を持つ。`bindings.js` の宣言では `C-x`・`M-x`・`C-c`・`<f10>`・`C-y`・`S-<insert>`。`nem.bindKey(…, {keymap: "terminal-char"})` で足したキーも）列だけが効く（`where-is terminal-paste` は `C-y`・端末へ送るキーだけの `forward-char` は null）。エディタが取るキーの表は実装に持たず、`terminal-char` の登録簿から導く（ad1-commands §5.1・terminal.md §6.2）。
  - `<f1> w` などで対話で呼んだときも、問いを閉じた後のいまのバッファで引く。
  - Survival Card（`<f1> t`）の表だけは参照の表なので、この検めをせず、メジャーモードの連なり → 全体の最初の 1 つ（とミニバッファのキー）を出す（features.md §16）。
  - 有効なキー状態（isearch 中など）があれば、そのキーマップを引き順の先頭（0 番。keys.md §4.2）で引く。検索中は `isearch-repeat-forward` が `C-M-s`（キー名の文字の順の先頭）、検索中でなければ null。状態の文字のコマンド（`isearch-printing-char`）は文字キー全部への暗黙の割り当てなので、範囲の 1 行 `SPC .. ~` を返す（`describe-bindings` も同じ形）。
  - 例: `forward-char` → `<right>`、`undo` → `C-/`、`set-mark-command` → `C-@`。`C-s` を取るマイナーモードが入っていれば `isearch-forward` は null。ミニバッファの外では `exit-minibuffer` は null、中では `C-j`。

### 11.6 パッケージ（list-packages・describe-package）と起動の引数 `-q`（2026-12-02・S-71〜S-76）

- `list-packages`（同梱の packages.js）・`describe-package {name}`（コア。`<f1> P`）・`package-menu-mode`。振る舞いと文言は js-api.md §3.12・§7.10。`describe-package` の誤り `describe-package: 知らないパッケージ: <名前>`（**必須**）。`describe-package` の外の口の許可は既定（write）。
- 起動の引数 **`-q`・`--no-init-file`**（共通仕様の起動の引数。Emacs と同じ名前）: custom.json・user package・init.js を読まずに起動し、custom.json に書かない（files-state.md §1.3）。コマンドラインの渡し方は**固有**（実装が決める。OS 差分）。`-Q` は作らない（nem には site-start も起動の画面も無いので `-q` と同じになる）。

---

### 11.7 窓・OS の事象が呼ぶコマンド（マウス・共有・ドラッグ出し。ad1-commands §8.1）

窓の層の事象（マウス・メニュー・OS）は、次のコマンドを名前で呼ぶ。いずれも Emacs に同じ名前がある（マウス）か、Emacs に無い**追加**（`share-region`・`drag-region`）。`remote: write`・`rec: false`・`int: false`。マウスのコマンドの引数 `window`（窓の id。0 はミニバッファの窓。省略は選んでいる窓）・`position`・`start`・`click-count`・`rows`・`columns` は、窓の層の事象の持ち物から解決して渡される（keys.md §1.3）。外の口（MCP・AI）からは明示して呼べる。

| コマンド | 戻り値 | 要点 |
|---|---|---|
| `mouse-drag-and-drop-region {window?, position}` | integer: 動かした後の領域の頭の位置・null | 設定項目 `mouse-drag-and-drop-region`（既定 `nil`。Emacs と同名）が真のとき、選んだ範囲（領域）の文字を位置 `position` へ**動かす**（挿入してから元を消す。範囲は動かした文字に移り、有効のまま）。範囲が無い・`position` が範囲の中（頭を含み末尾を含まない）なら何もしない（null）。範囲の中を左ボタンで押して引いて離すと `<drag-mouse-1>` の `mouse-set-region` が呼ぶ（押したとき `mouse-drag-region` は範囲を消さずに覚え、動いている間の `<drag-motion-mouse-1>` は何もしない。動かずに離せば `mouse-set-point` が範囲を外してポイントを置く）。この設定項目が偽（既定）のときは、範囲の中から引いても範囲を**選び直す**だけ。別のプログラムへ文字を引き出す動きは別の設定項目 `mouse-drag-and-drop-region-cross-program`（既定 `nil`）で、真のときだけ（`mouse-drag-and-drop-region` も真のとき）。`rec: false`。2026-12-03 に決定（S-33） |
| `mouse-drag-region {window?, position, click-count?}` | integer: 移った位置・null | 押した: 窓を選び（ミニバッファが開いていればそこから出る）、ポイントを置き、マークを外す。`click-count` 2 は押した所の語、3 は行（改行を含む）を領域にする（語は `forward-word` と同じ定義）。`window` が 0 ならミニバッファの入力にポイントを置いてミニバッファを選ぶ |
| `mouse-set-point {window?, position}` | integer: 移った位置・null | 動かずに離した: 窓を選び、ポイントをその位置へ。ミニバッファを選んでいる間にほかの窓を指しても何もしない（null） |
| `mouse-set-region {window?, start, position}` | integer: 移った位置・null | ドラッグ（途中の更新も離したときも同じ）: マークを `start` に置いて有効にし、ポイントを `position` へ。選んでいる窓の中だけ。`start` と `position` が同じなら何もしない（null） |
| `mouse-select-window {window?}` | null | 窓を選ぶだけ（モードラインの押下・左でないボタンの押下）。ミニバッファの窓（0）は何もしない |
| `mwheel-scroll {window?, rows?, columns?}` | null | 窓を動かす（窓は選ばない）。`columns` があれば横（桁。折り返す表示では動かない）、無ければ縦（`rows` は表示行の数。省略で 3。ポイントを窓の中へ寄せる） |
| `share-region` | null | 選んでいる窓の領域を OS の共有の画面へ送る（メニューの共有）。領域が無ければ「共有する範囲がありません」をエコーに出す |
| `drag-region` | null | 領域の文字を OS のドラッグで外へ出す（領域の中を左ボタンで押して引いたとき） |

- **必須**: メニューの項目・窓の閉じるボタン・OS から開く要求・コマンドラインのファイルは、**コマンドを名前で呼ぶだけ**（閉じる → `delete-frame {frame}`・最後の 1 つは `save-buffers-kill-terminal`、開く → `find-file {path, line?, column?}`、共有 → `share-region`、ドラッグ出し → `drag-region`）。呼び口が状態を見て名前を差し替えない（端末の char モードの貼り付けは `yank` の本体が `terminal-paste` へ渡す）。

## 12. 気になる点（ソースで見つけたもの）

1. ~~`call-command` が外の口の `never` を素通りする~~ → **2026-11-29 に直した**。通信路は中の名前にも許可を当てる（§11.3）。
2. ~~読み取り専用の検査の抜け~~ → **2026-11-29 に直した**。名前の一覧に加え、execute が本体の間の書き換えを見張り、読み取り専用を破ったら戻して誤りにする（§5.2 の 5a・§7）。
3. ~~`count` の意味がコマンドごとに違う~~ → **2026-11-29 に直した**。Emacs に合わせて `kill-word`・`backward-kill-word`・検索は負で逆向き、`self-insert-command`・`newline`・`open-line` は負を誤りに、`undo` は説明を「1 未満は 1」に直した（§2 の注）。
4. ~~整数でない数が通信路で黙って捨てられる~~ → **2026-11-29 に直した**。どの口でも誤り（§3.1）。
5. **誤りを出したコマンドもマクロに残る**（§9.2）。記録が本体の前なので、`C-f` を末尾で押して誤りになった呼び出しも記録され、再生ではそこで止まる。各実装でどちらに揃えるかは未決（それまでは現状の振る舞い〈既知の問題〉が仕様）。
6. **再生の中で「直前のコマンド」が変わらない**（§9.5）。マクロの中の `C-k C-k` は kill ring でつながらず、`C-y M-y` の `M-y` は `Previous command was not a yank` になりうる。未決。
7. ~~`describe-command` が窓を変える・`buffer-string` が `write`~~ → **2026-11-29 に直した**。`describe-command` は外の口・JS からは窓を変えずに説明の文を返す（§11.4）。`buffer-string` は `read` に入れた（remote-mcp.md）。
8. （実装メモへ移した。仕様の項目ではない）
9. ~~isearch の向き替えの記録が打鍵と合わない・外の口から呼んだ `call-last-kbd-macro` が `e` の待ちを立てる・where-is が隠された割り当てを返す・`M-x ai` が never を当てない・ツールの結果の一番外の真偽が口で違う~~ → **2026-11-30 に直した**（§9.3・§9.5・§11.5・§11.3・§3.3）。
