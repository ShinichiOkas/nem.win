# 外部操作の口と MCP（AD-3）

この章は、起動中の nem を外のプログラム（MCP クライアント・スクリプト）から操作する口を定める。
二つの部品からなる。

- **nem 本体の通信路**（以下「通信路」。同じ計算機の中だけの通信路で、種類は実装が決める）: nem が待ち受け、1 行 1 JSON でコマンドを受ける。
- **nem-mcp**: 標準入出力で MCP を話す小さな実行ファイル。MCP クライアント（Claude Code など）が起動し、nem-mcp が通信路へ取り次ぐ。

```
Claude Code ──(stdio・JSON-RPC)── nem-mcp ──(<状態の置き場>/nem.sock・1 行 1 JSON)── nem 本体
```

規範の強さ: **必須**（揃えないと互換が壊れる）／**推奨**／**固有**（OS ごとに違ってよい。意味だけを書き、具体は各実装の `docs/osdepend/remote-mcp.md`）。
**状態の置き場**は files-state.md の章の頭で定義する（利用者ごとの設定・状態を置くディレクトリ。具体の場所は実装が決める）。

---

## 1. 位置づけ — AD-6 の三つの道


nem で AI を使う道は三つあり、この章は ② を受け持つ。

| 道 | 中身 | 位置づけ |
|---|---|---|
| ① `M-x ai` | nem が LLM を直接呼び、コマンドをツールにする（ai.md） | 汎用・手軽。本格的なコーディングエージェントには育てない |
| ② 外のエージェント ＋ nem の MCP | Claude Code などが nem-mcp を通して起動中の nem を操作する | **本格的な作業はこちら**。nem は利用者が見ている編集の場 |
| ③ 端末の中の CLI エージェント | バッファの中の端末で claude などを動かす（AD-4） | いつものエージェントを nem の中で |

- **必須**: nem は MCP の**サーバー**側になる（ツールを出す）。クライアントは nem の外に置く。
- **必須**: MCP のツールは nem のコマンドそのもの（AD-1・AD-2）。ツール専用の別の API を作らない。ツールの宣言はコマンドの宣言（`schema`）から機械的に作る（§3.2）。
- 参考: nem は常駐する側なので、stdio しか話せないクライアントのために、つなぐだけの中継（nem-mcp）を別の実行ファイルとして置く。

---

## 2. 通信路（nem 本体）


### 2.1 場所・権限・開く条件

| 項目 | 値 | 強さ |
|---|---|---|
| 既定の場所 | `<状態の置き場>/nem.sock` | 必須（通信路の種類により名前の形が違ってよい。§6） |
| 場所の上書き | 環境変数 `NEM_SOCKET`（nem 本体・nem-mcp の両方が読む） | 必須 |
| 種類 | ローカルの通信路（同じ計算機の中だけ・ストリーム型・接続ごとに独立） | 固有（§6） |
| 通信路の権限 | 本人だけが読み書きできる（本人以外はつなげない） | 必須（意味として） |
| 親ディレクトリ | 無ければ、自分だけが読み書きできる権限で作る | 必須（意味として） |
| 待ち行列の長さ | 実装が決める | 参考 |

開く・閉じる手順:

1. 親ディレクトリを作る（自分だけが読み書きできる権限で）。
2. **既にある通信路に、つないでみる。** 応答があれば、別の nem が生きて受けている。この場合は奪わずに誤り「ほかの nem が <path> で受けています」とする（**必須**）。応答が無ければ前回の残骸なので消す。
3. 通信路を作り、自分だけが使える権限にして、待ち受ける。
4. パスが通信路の名前として長すぎるとき（上限は OS による）は誤り「ソケットのパスが長すぎます: <path>」。
5. 開けないときは nem は起動を続け、エコー領域に「外からの口を開けません: <理由>」と出す（**推奨**: 起動は止めない。文言は必須〈commands.md §0〉）。
6. 終了時（`stop`）: 全クライアントを閉じ、通信路の名前（残骸になるもの）を消す。

開く条件（起動時に 1 回だけ判定）:

- `NEM_SOCKET` が与えられていれば、**`remote-enabled` に関係なく**その場所で開く。
- 与えられていなければ、設定項目 `remote-enabled` が `t`（既定 `t`）のときだけ既定の場所（`<状態の置き場>/nem.sock`）で開く。
- 撮影（スナップショット）モードでは、`NEM_SOCKET` を与えたときだけ開く。
- 読み込み順: 既定値 → `<状態の置き場>/custom.json` → 同梱モード（JS）→ `<状態の置き場>/init.js` → **通信路を開く**。したがって `init.js` で `remote-enabled` を `nil` にすれば開かない。
- **必須**: `remote-enabled` を後から変えても、開いている・閉じている状態は変わらない（doc: 「変えたら nem を起動し直す」）。

### 2.2 枠（フレーミング）

- **必須**: 1 行 1 JSON オブジェクト。区切りは LF（`0x0A`）。要求・応答とも UTF-8。
- **必須**: 一つの接続で複数の要求を順に送ってよい。各行に 1 つの応答行を返す。
- **必須**: 応答の順序は要求の順と同じとは限らない（`sleep-for` は後から返る。§2.5）。クライアントは `id` で対応づける。
- **必須**: 複数のクライアントが同時につないでよい。各接続は独立。処理はすべて nem の主スレッド（描画と同じ 1 本の実行の流れ）で 1 件ずつ行う（コマンドの実行は直列）。
- 行の長さ: 上限は設けない（受けた分を溜め、LF が来るまで待つ）。応答も 1 行で、長さの上限は無い。**推奨**: 各実装とも上限を設けない。設けるなら 16 MiB 以上にし、超えたら `{"ok":false,"error":...}` を返して接続を切る（未決）。
- 相手が閉じたら、その接続を片付ける。

### 2.3 要求と応答

要求は 2 種類。

**コマンドを呼ぶ**

```json
→ {"id": 1, "command": "buffer-lines", "args": {"start": 1, "count": 20}}
← {"id": 1, "ok": true, "result": "1| first line\n2| ..."}
```

**呼べるコマンドの宣言を得る**

```json
→ {"id": 2, "method": "tools"}
← {"id": 2, "ok": true, "write": false, "result": [
     {"name": "buffer-info", "description": "…\n戻り値: …",
      "input_schema": {"type": "object", "properties": {…}, "required": […]}},
     …
   ]}
```

規則（すべて**必須**）:

- `id` は任意の JSON 値。そのまま応答に写す。無ければ応答の `id` は `null`。
- `method: "tools"` があれば、`command` より優先してツールの一覧を返す。
  - `result` は、**今この時点で外から呼べる**（§2.4 の `allowed`）コマンドの宣言を**名前の昇順**に並べた配列。
  - `write` は `remote-allow-write` の今の値（真偽）。
- 宣言の形はコマンド登録簿の `schema`（commands.md 参照）と同じ:
  - `name`: コマンド名
  - `description`: コマンドの doc。戻り値の説明があれば `"\n戻り値: " + returns` を足す
  - `input_schema`: `{"type":"object","properties":{引数名: {"description", "type"?, "default"?}}, "required":[既定値の無い引数]}`
    - `type` は `integer`・`string`・`boolean`・`array`・`object`。型が `any` の引数は `type` を出さない。
    - `default` は既定値が `null` 以外のときだけ出す。既定値が `null` の引数は省略可能（`required` に入らない）。
- `args` はオブジェクト。省略・`null` は `{}`。
- 応答は成功なら `{"id", "ok": true, "result": <戻り値>}`、失敗なら `{"id", "ok": false, "error": "<文>"}`。戻り値が無いコマンドの `result` は `null`。
- コマンドの実行は**非対話**（ミニバッファで尋ねない。前置引数は使わない）。引数の検査は登録簿と同じ（知らない引数・型違い・必須の欠けは誤り）。
- 実行の後、画面を描き直す。
- 数は整数だけを受ける。整数の `1.0` は整数 1 として受ける。`args` がオブジェクトでない、または整数でない数（例 `1.5`）を含むときは、誤り「<name>: args が読めません（オブジェクトで、数は整数だけ）」を返す（**必須**。黙って `{}` にしない）。
- `call-command` を呼ばれたときは、中の `name` のコマンドにも同じ許可（§2.4）を当てる。許されないものは誤り「<name> は外からは呼べません」（**必須**。`call-command` で包んで never のコマンドを通さない）。

誤りの文（**必須**: 文言を揃える〈commands.md §0。エージェントが読んで直す面〉。ただしクライアントは `ok` で判定し、処理の分岐を文言に依存させないこと。台本 17 が応答を丸ごと比べる）:

| 場合 | error |
|---|---|
| 行が JSON オブジェクトでない | `JSON が読めません`（`id` は付かない） |
| `command` も `method:"tools"` も無い | `command が要ります` |
| 登録簿に無い | `<name> は定義されていません` |
| 許されていない | `<name> は外からは呼べません（読むだけのコマンドに限っています。書き換えを許すなら nem で M-x set-option remote-allow-write t）` |
| コマンドが投げた | そのコマンドの誤りの文（例 `未実装: foo`、`buffer-lines: 引数 start は integer です（"a"）`） |

### 2.4 許可の仕組み


あるコマンド `name` を外から呼べるのは、次の**すべて**を満たすとき（**必須**）:

1. 登録簿にある。
2. 実装済み（「未実装」の口だけのものは不可。一覧にも出ない）。
3. `neverCommands` に入っていない。
4. `readCommands` に入っている、**または** 設定 `remote-allow-write` が `t`。

**readCommands**（既定で外から呼べる・読むだけ。**必須**: この 26 個の名前を揃える）:

```
buffer-list buffer-info buffer-lines search-lines buffer-substring buffer-name point region
window-list frame-list current-message mode-info describe-command get-option list-options
project-info dired-list kbd-macro-contents ai-status pwd terminal-screen minibuffer-history
completing-read-candidates describe-coding-system sleep-for buffer-string
```

**neverCommands**（書き換えを許しても外からは呼ばせない。**必須**）:

```
save-buffers-kill-terminal   （終了）
llm-set-api-key              （秘密）
ui-key-event ui-mouse-event  （検証用の事象の合成。本体の表示側が撮影・検証のために登録するもの）
```

registry.json の `remote.never` には、このうち**登録されたコマンドだけ**を出す（`ui-key-event`・`ui-mouse-event` は本体の表示側が登録するので、画面なしで作る登録簿には出ない）。

設定項目（**必須**。options.md にも載る）:

| 名前 | 型 | 既定 | 意味 |
|---|---|---|---|
| `remote-allow-write` | boolean | `nil` | `t` なら readCommands 以外（書き換えるコマンド）も外から呼べる。**呼ぶたびに判定**するので、変えるとすぐ効く |
| `remote-enabled` | boolean | `t` | 起動時に通信路を開くか。起動し直すまで効かない |

例: 書き換えを許す

```
M-x set-option RET remote-allow-write RET t RET
```

- 参考（AD-3 のメモ）: 「書き込み系を外から呼ばせるときの承認は nem の画面で尋ねる」案はあるが、**未実装**（今は `remote-allow-write` の一括の切り替えだけ）。

### 2.5 非同期のコマンド — sleep-for


`sleep-for {seconds}` は「タイマーやアニメーションが進むのを待ってから確かめる」ためのコマンド。通信路経由では特別に扱う（**必須**）:

- 行を読んだ時点で `command == "sleep-for"` なら、`allowed` の判定や登録簿の実行を通さず、**nem の主スレッドを止めずに** `seconds` 秒後に `{"id", "ok": true, "result": null}` を返す。待つあいだも他の接続の要求・タイマー・描画は進む。
- `seconds` は整数。`0〜10` に丸める。省略・整数でない値は `1`。
- このため同じ接続で `sleep-for` の後に送った要求の応答が、`sleep-for` の応答より先に返ることがある（§2.2）。

```json
→ {"id": 7, "command": "sleep-for", "args": {"seconds": 3}}
→ {"id": 8, "command": "current-message"}
← {"id": 8, "ok": true, "result": "…"}
← {"id": 7, "ok": true, "result": null}        （3 秒後）
```

- 参考: 登録簿の `sleep-for` 本体（キー・M-x・JS から呼ぶとき）は、主ループを回しながら待つ同期の実装。通信路と `M-x ai` だけが非同期に扱う。

**値が後で届くコマンド — pattern を渡した grep**（**必須**。追跡表 S-29。features.md §3）: `grep` に `pattern` を渡した呼び出しは、`sleep-for` と同じく**主スレッドを止めずに**待ち、終わり（結果・時間切れ・失敗・`C-g` の取り消し）で `{"id", "ok", "result"|"error"}` を返す。

- 許可（§2.4）・引数の検査・誤りの文は、ほかのコマンドと同じ（検査の誤りはその場で返す）。`call-command` で包まれていても同じ。
- 待つあいだも、ほかの接続の要求・タイマー・描画・打鍵は進む（`sleep-for` と違い、応答の中身は完了まで決まらない）。
- 同時に何本あってもよい。互いに独立で、終わった順に返る。順序は §2.2（`id` で対応づける）。
- `C-g`（`keyboard-quit`）で取り消されたものは、誤り「`grep: 取り消されました`」で返る。
- `command` だけの `grep`（戻り値 `null`）は元から裏で走るので、すぐ返る。

---

## 3. nem-mcp（標準入出力の MCP サーバー）


### 3.1 手順の枠

- **必須**: 標準入力から JSON-RPC 2.0 のメッセージを 1 行 1 つ読み、標準出力に 1 行 1 つ書く（MCP の stdio トランスポート）。
- **必須**: `id` の無いメッセージ（通知。`notifications/initialized` など）には答えない。JSON として読めない行は飛ばす。
- 標準入力が閉じたら終わる。
- **必須**: 対応するメソッドは `initialize`・`ping`・`tools/list`・`tools/call` の 4 つ。それ以外は

```json
{"jsonrpc":"2.0","id":<id>,"error":{"code":-32601,"message":"Method not found: <method>"}}
```

- 状態を持たない（ツール名の対応表を除く。§3.4）。通信路へは **要求ごとに新しく接続**し、1 件送って 1 件受けて閉じる。通信路へ送る `id` は常に `1`。

### 3.2 initialize

要求の `params.protocolVersion` をそのまま返す（無ければ `"2025-06-18"`）。**必須**: 版の交渉はしない（クライアントの版をそのまま受ける）。

```json
← {"jsonrpc":"2.0","id":1,"result":{
    "protocolVersion":"2025-06-18",
    "capabilities":{"tools":{"listChanged":false}},
    "serverInfo":{"name":"nem","version":"0.1.3+spec.0.1.1"},
    "instructions":"These tools are the commands of \"nem\", an Emacs-like editor the user has open on <OS>. They act on the user's live editor state (buffers, windows). Read large buffers partially with buffer-lines {start, count, buffer} and search-lines {regexp, buffer}; buffer-list shows open buffers. Write commands appear only when the user allowed them (M-x set-option remote-allow-write t in nem)."}}
```

- **必須**: `serverInfo.name` は `"nem"`（インストーラは旧版の見分けにこの名前を使う。旧名は `"ne"`）。
- **必須**: `serverInfo.version` は `<大版>.<小版>.<修正番号>+spec.<仕様の版>`（実装の版の番号と、準拠している `docs/spec/VERSION` の版。features.md §22）。
- **推奨**: `instructions` は上の英文と同じ。`<OS>` には実装が動く OS の名前を入れる（**固有**。値は osdepend）。
- `capabilities.tools.listChanged` は `false`（§3.6）。resources・prompts は出さない。

`ping` には `{"jsonrpc":"2.0","id":<id>,"result":{}}`。

### 3.3 tools/list

1. 通信路に `{"id":1,"method":"tools"}` を送る。
2. 返った `result` の各宣言を MCP のツールに写す:

| 通信路の宣言 | MCP のツール |
|---|---|
| `name` | `name`（§3.4 で変換） |
| `description` | `description`（無ければ `""`） |
| `input_schema` | `inputSchema`（無ければ `{"type":"object"}`） |

3. `{"tools":[…]}` を返す。ページ分け（`cursor`）はしない。

通信路につなげないときは JSON-RPC の誤りで返す（**必須**）:

```json
{"jsonrpc":"2.0","id":2,"error":{"code":-32000,"message":"nem が起動していないか、外からの口が閉じています（<つなぎ先>）"}}
```

### 3.4 ツール名の変換

MCP（とその先の LLM の API）のツール名は `[A-Za-z0-9_-]{1,64}` に限られるので、コマンド名を変換する（**必須**: 同じ規則にする）。

1文字ずつ:

- `+` → `plus`
- ASCII の英字・数字・`_`・`-` → そのまま
- それ以外（`.`・`/`・`*`・空白・非 ASCII など）→ `_`

最後に先頭 64 文字で切る。

例: `c++-mode` → `cplusplus-mode`、`buffer-lines` → `buffer-lines`

逆変換（**必須**）:

- `tools/list` のたびに「MCP の名前 → コマンド名」の表を作り直す（前の表は捨てる）。
- `tools/call` では、表にあればコマンド名に戻し、無ければ受けた名前をそのまま使う。
- 変換後の名前がぶつかった場合は、後から来た方が表を上書きする（区別の規則は無い。未決）。

### 3.5 tools/call

1. `params.name` を逆変換し、`params.arguments`（無ければ `{}`）とともに通信路へ `{"id":1,"command":<名前>,"args":<arguments>}` を送る。
2. 応答を MCP の結果に写す。**必須**: 誤りも JSON-RPC の `error` ではなく `isError: true` の結果で返す（LLM に見せるため）。

```json
← {"jsonrpc":"2.0","id":5,"result":{"content":[{"type":"text","text":"<本文>"}],"isError":false}}
```

本文（`text`）の作り方（**必須**）:

| 通信路の応答 | text | isError |
|---|---|---|
| `ok: true`, `result` が文字列 | その文字列 | false |
| `ok: true`, `result` が `null`（または無い） | `ok` | false |
| `ok: true`, `result` が配列・オブジェクト | キーを整列した JSON（`/` はエスケープしない） | false |
| `ok: true`, `result` が数・真偽 | その文字表現（数は 10 進、真偽は `true`・`false`。**必須**） | false |
| `ok: false` | `error` の文（無ければ `失敗しました`） | true |
| 通信路につなげない | `nem が起動していないか、外からの口が閉じています（<path>）` | true |
| 応答が来ない・読めない | `nem から応答がありません` | true |

- 受信の待ち時間は 60 秒。過ぎたら「応答がありません」。**推奨**: 揃える。`sleep-for` の上限 10 秒より長いこと。
- 構造化した出力（`structuredContent`）は出さない。

### 3.6 書き換えを許したときにツールの一覧が変わる扱い

- `remote-allow-write` を `t` にすると、通信路の `method:"tools"` が返す一覧が増える（`nil` にすれば減る）。
- nem-mcp は `listChanged: false` を宣言し、`notifications/tools/list_changed` を送らない。クライアントが一覧を取り直す（Claude Code ならセッションを始め直す・MCP をつなぎ直す）までは古い一覧のまま。
- 古い一覧に載っていても、呼んだ時点で許されていなければ通信路が拒み、`isError: true` で「外からは呼べません…」が返る。逆に、新しく許されたコマンドは一覧に無くても、名前を直接指定すれば呼べる（逆変換の表に無ければ名前をそのまま使うため）。
- **必須**: 許可の判定は通信路側（nem 本体）で呼ぶたびに行う。nem-mcp は判定しない。
- 未決: `listChanged: true` にして変化を通知するか。

### 3.7 nem が起動していないとき

- nem-mcp 自体は起動し、`initialize`・`ping` には普通に答える（通信路につながなくても答えられるため）。
- `tools/list` は JSON-RPC の誤り（`-32000`）、`tools/call` は `isError: true`。文はどちらも「nem が起動していないか、外からの口が閉じています（<path>）」。
- nem を後から起動すれば、次の要求から使える（要求ごとに接続し直すため）。

---

## 4. Claude Code への登録


インストーラが nem-mcp を `-InstallDir` ＞ `$AGENT_INSTALL_DIR` ＞ 既定の置き先（files-state.md §5.1）に置く。

```sh
claude mcp add nem -- <nem-mcp の絶対パス>
```

- **推奨**: MCP のサーバー名は `nem`（クライアントから見たツールは `mcp__nem__buffer-lines` などになる）。
- 置き方（参考）: 実行ファイルは上書きせず、消してから置く（理由と実例は osdepend）。
- 旧名 `ne-mcp` の片付け: `initialize` を送り、`"name":"ne"` が返るか、答えないときだけ消す。登録も `claude mcp remove ne; claude mcp add nem -- …` で替える。
- 通信路の場所を変えて使う（検証など）:

```sh
claude mcp add nem-test -e NEM_SOCKET=<別のつなぎ先> -- <nem-mcp の絶対パス>
```

---

## 5. 例: 素の通信路で試す

通信路に 1 行を送って 1 行を受ける（つなぎ方の道具は OS による。osdepend に例）:

```
# 読むだけ
→ {"id":1,"command":"buffer-list"}
# 一覧
→ {"id":2,"method":"tools"}
```

nem-mcp を直接動かす（標準入力に 1 行ずつ渡す）:

```
→ {"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}
→ {"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"pwd","arguments":{}}}
```

---

## 6. 通信路の種類（固有）

OS ごとに、ローカルの通信路の種類（ファイルとして見える名前を持つもの・名前だけを持つもの）と、その守り方・名前の形が違ってよい（OS 差分は osdepend）。

### 6.1 選べる口

（OS 差分は osdepend）

### 6.2 既定の口

（OS 差分は osdepend）

### 6.3 つなぎ先の決め方（必須として揃える）

nem 本体（待ち受け）と nem-mcp（接続）は、次の同じ規則でつなぎ先を決める。

1. 環境変数 `NEM_SOCKET` があれば、それを使う。値の書き方（通信路の種類の見分け方を含む）は実装が決める。
2. 無ければ既定: `<状態の置き場>/nem.sock` に当たるもの（実装が決める）。

規則:

- 本体は `NEM_SOCKET` を与えられたら `remote-enabled` に関係なく開く（§2.1 と同じ）。
- 既定の通信路が複数ある実装では、nem-mcp は既定のものにつなげなければ別の通信路を試す順で探す（推奨）。名前は固定する。
- 枠・要求・応答・許可・`sleep-for` の扱い（§2.2〜2.5）は通信路の種類によらず同じ（**必須**）。

### 6.4 そのほか OS ごとに揃えること

- `instructions` の `<OS>`（§3.2）。
- 登録: `claude mcp add nem -- <nem-mcp の絶対パス>`（置き先の決め方は全プロジェクト共通の規則: `-InstallDir` ＞ `AGENT_INSTALL_DIR` ＞ 既定）。
- `ui-key-event`・`ui-mouse-event` に当たる検証用のコマンドを作るなら、同じ名前にして neverCommands に入れる。

---

## 7. 未決・既知の問題

- **`sleep-for` の秒数**: 通信路の特別扱いは `seconds` を整数としてだけ読む（`1.5` は `1` 秒）。
- 二つ目の nem は、外からの口を開けずに起動を続ける（エコー領域に理由を出す）。二つ目の口をどうするか（別の名前で開くか）は未決。
- 直した履歴は実装メモ（`docs/impl/remote-mcp.md`）。
