# `nem.generate`（JS から LLM を 1 回呼ぶ）

この章は、JS から LLM を **1 回**呼んで応答を値として受け取る関数 `nem.generate` と、その取り消し `nem.cancelGenerate` を定める。JS の実行環境と `nem` の関数の全体は js-api.md、LLM の提供元・鍵・`M-x llm`・`M-x ai` は ai.md、設定項目の宣言は options-modes.md、外のエージェントの口は remote-mcp.md、台本の実行器は conformance.md にある。この章は、それらの規則を使い回して `nem.generate` の完全な規則を一箇所に置く。

規範の強さ: **必須**／**推奨**／**固有**（js-api.md の冒頭と同じ）。コードは書かない（例は §6）。

## 0. 要約

- 追加する JS の関数は **2 つ**: `nem.generate(request): Promise<object>`（LLM を **1 回**呼び、応答を返す）と `nem.cancelGenerate(tag): number`（取り消し）。別名 `ne.generate`・`ne.cancelGenerate` も同じ関数（`ne` は `nem` と同じオブジェクト・js-api.md §1.2）。
- **ツールは実行しない。** 応答は「文章」と「モデルが呼びたいツールの一覧」までで、ツールの実行と往復のループは JS が `nem.call` で書く。LLM のハーネス（ツールのループ）を JS だけで作れる。
- 新しいコマンドは無い（登録簿は変わらない）。新しい設定項目は 1 つ（`js-generate`・boolean・既定 `t`）。
- 通信・鍵・提供元ごとの形の変換はコア（AD-5）。JS は鍵を読めないまま、鍵を使った生成を頼める。
- 安全: 送るたびに必ず利用者に見せる（§5）。ただし `js-generate` は**守りの境界ではない**（JS 自身が入れ直せる。`shell-command` でも JS は外へ送れる）。

## 1. 位置づけ: なぜ要るか

JS から LLM を呼ぶ口は、この関数が足されるまで無かった。

| 今ある物 | できないこと |
|---|---|
| グローバルの `fetch`・`XMLHttpRequest`（**無い**。足さない。js-api.md §1.2） | JS から HTTP を送れない |
| `nem.call("llm", {provider})` | 戻り値が無い。領域を応答で**置き換える**だけ（本文は指示 1 つ＋領域 1 つの単発。ツールは渡せない。ai.md §4.1） |
| `nem.call("ai", {task})` | 戻り値は「始めたか」だけ。往復のループ・ツールの選び方・履歴は本体が持つ（組の `system`・`tools` を差し替えるだけ。ai.md §5） |
| `nem.defineAIPreset` | 指示とツールの名前を決められるが、ループは変えられない（js-api.md §3.9） |

AD-6 は「LLM を直接呼ぶ道（① `M-x ai`）は汎用・手軽にとどめ、本格的なコーディングエージェントには育てない。作り込むなら利用者が JS で」と決めている。その「JS で」の口が `nem.generate` である。足りなかったのは 1 つ、**LLM を 1 回呼んで応答を値として返す本体の関数**。

- **AD-5 との整合**: 通信・鍵・提供元の形はコア（`nem.generate` はその口を 1 つ増やすだけ）。プロンプトの組み立てとツールの選び方・往復のループは「たまにしか走らない変化の多い処理」＝ JS。往復は 1 回が数秒で、JS に置ける。
- **AD-6 との整合**: `nem.generate` は①の道の「JS で」の口であり、`ai` に計画・記憶・長い作業の管理を足すことではない。② 外のエージェント＋MCP・③ 端末の CLI エージェントの位置づけは変わらない。
- `llm`（領域を置き換える。マーカー・取り消しの区切りを持つ）と `ai`（`*AI*` の書式・`ai-stop`・画面なしのエージェント実行）は**そのまま**。置き換えは JS から再現できない（JS にマーカーが無い・js-api.md §3.1）。
- 将来 `ai` を `nem.generate` の上の JS で書き直せるかは、この API が足りているかの試金石になる（この章には含めない）。要るもの: 往復（`nem.generate`・`nem.call`）・`*AI*` の描き直し（`nem.setBufferText`）・止める（`nem.cancelGenerate`・`C-g`）・待ち（`nem.setTimeout`）。

## 2. API

### 2.1 `nem.generate(request: object): Promise<object>`

```js
const r = await nem.generate({
  provider: "anthropic",            // 省略可。省くと選んでいる提供元（llm.provider）
  model: "claude-opus-5-5",         // 省略可
  system: "You are …",              // 省略可
  messages: [{role: "user", content: "pwd を教えて"}],   // 必須
  tools: ["pwd", "grep"],           // 省略可。コマンド名の配列
  maxTokens: 4000,                  // 省略可。整数
  tag: "my-agent",                  // 省略可。取り消しの目印（§2.5）
});
// r = {text, toolCalls, stopReason, provider, model, usage?}
```

#### request（必須: 鍵の名前と意味）

| 鍵 | 型 | 必須 | 意味 |
|---|---|---|---|
| `provider` | string | | 6 つの名前（ai.md §1）のどれか。省略（null）で `llm.provider`。選んでいる提供元は**変えない**（`llm {provider}` と同じ） |
| `model` | string | | モデル名。省略（null・空）なら `llm.model.<提供元>` ＞ `llm-default-models`（ai.md §1.1 と同じ順）。ollama で決まらなければ `llm` と同じく問い合わせた最初のモデル（`/api/tags`）。それでも決まらなければ §2.5 の誤り |
| `system` | string | | 指示。省略で無し |
| `messages` | array | ✓ | §2.2。空は誤り。**最後の発言は `assistant` にできない**（提供元が受けない・書き手の誤りを早く見つけるため） |
| `tools` | string[] | | コマンド名の配列（§2.3） |
| `maxTokens` | integer | | 応答の長さの上限（トークン）。anthropic だけ省略時 16000（ai.md §5.2 と同じ）。ほかの提供元は省略すれば送らない（提供元の既定） |
| `tag` | string | | 取り消しの目印（§2.5）。同じ tag を何件に付けてもよい |

- `maxTokens` を送る欄の名前（**必須**）: ollama は `options.num_predict`、openai は `max_completion_tokens`、grok は `max_tokens`、gemini は `generationConfig.maxOutputTokens`、anthropic は `max_tokens`。
- **知らない鍵は誤り**（`generate: 知らない引数 <k>`。`nem.call` の検査と同じ。js-api.md §3.2）。型の違いは `generate: 引数 <k> は <型> です（<値の JSON>）`、`messages` が無ければ `generate: 引数 messages が要ります`。**値が `null`（または `undefined`）の鍵は「渡さない」と同じ**（知らない鍵でも誤りにしない。js-api.md §3.0.1）。
- **温度（`temperature`）・`top_p`・停止語・ストリーミングは入れない**。理由: ① 数は**整数だけ**（js-api.md §3.0.1。温度は小数で、そもそも渡せない）② 温度を拒む・無視するモデルがあり、提供元ごとに範囲も違う（anthropic 0〜1、openai 0〜2）③ ai.md の `llm`・`ai` も送っていない。要る人が出たら鍵を足すだけで互換を壊さない（知らない鍵は誤りなので、足したことを古い版が黙って無視しない）。
- **数の制限の例外（必須）**: request は JSON として本体へ渡す。`messages[].toolCalls[].arguments` の中の**小数はそのまま通す**（モデルが返した引数を履歴に戻すときに小数で失敗しないため。js-api.md §3.0.1 の「整数だけ」はここでは当てない）。ほかの場所の小数は引数の誤り。`undefined` のプロパティは落とす。関数・`Date` などは引数の誤り。

### 2.2 メッセージの形（提供元に依らない 1 つの形）

```js
{role: "user",      content: "…"}
{role: "assistant", content: "…", toolCalls: [{id, name, arguments}]}   // content は ""、toolCalls は省略・[] でよい
{role: "tool",      toolCallId: "…", name: "…", content: "…", isError: false}   // isError は省略可
```

- `content` は**文字列だけ**（画像・ブロックは後回し・§8）。`assistant` の `toolCalls` は、応答の `r.toolCalls` をそのまま入れればよい（`{role: "assistant", content: r.text, toolCalls: r.toolCalls}`）。`tool` の `toolCallId`・`name` は**両方必須**（anthropic・openai は id、ollama は名前を使うので、JS は両方持っている。空文字も誤り）。
- 提供元の形への変換は**本体の仕事**（ai.md §5.3 の表を写す）。対応表（**必須**）:

| 統一の形 | anthropic | openai・grok | ollama | gemini（文章のみ・§2.4） |
|---|---|---|---|---|
| `system` | 本体の `system` | 先頭の `{"role":"system","content"}` | 同左 | `systemInstruction.parts[].text` |
| `user` | `{"role":"user","content":s}` | 同左 | 同左 | `{"role":"user","parts":[{"text":s}]}` |
| `assistant`（文章） | `{"role":"assistant","content":s}` | 同左 | 同左 | `{"role":"model","parts":[{"text":s}]}` |
| `assistant`＋`toolCalls` | `content` に `text`（空でなければ）と `tool_use {id, name, input}` のブロック | `{"role":"assistant","content":s,"tool_calls":[{"id","type":"function","function":{"name","arguments":"<JSON の文字列>"}}]}` | `{"role":"assistant","content":s,"tool_calls":[{"function":{"name","arguments":{…}}}]}`（`id` は送らない） | 未実装（誤り） |
| `tool` | **連続する `tool` を 1 つの** `{"role":"user","content":[{"type":"tool_result","tool_use_id","content","is_error"}, …]}` にまとめる | 1 件ずつ `{"role":"tool","tool_call_id","content"}` | 1 件ずつ `{"role":"tool","content","tool_name"}` | 未実装（誤り） |

- `isError` を明示の欄で持つのは anthropic（`is_error`）だけ。openai・grok・ollama では内容の文字列がすべて（ai.md §5.4 の `ERROR: <文>` と同じ）。本体は `content` を書き換えない。
- 変換の前に、**連続する `tool` の発言は 1 つの塊**として扱う（anthropic のまとめのため。ほかの提供元では 1 件ずつ）。`assistant` の `toolCalls` に対応する `tool` の発言が欠けている・順が違う場合は本体は検めない（提供元の誤りがそのまま `HTTP 400: …` で返る）。

### 2.3 `tools`（コマンド名の配列）

- 名前の一覧から、**登録簿にあって実装済みで、`neverCommands` に無い**ものだけを提供元に渡す。ツール定義は js-api.md §3.2 `nem.commands()` と同じ形（`name`・`description`・`input_schema`）で**本体が登録簿から作る**（JS は定義を書かない）。提供元の形は ai.md §5.3（anthropic は `input_schema`、ほかは `function` 形式）。
- **無い名前・未実装・never の名前は黙って落とす**（ai.md §5.1 手順 8・§5.4 と同じ。実装ごとに在るコマンドが違っても、同じ JS の一覧が使えるように）。never の名前（`save-buffers-kill-terminal`・`llm-set-api-key`・`ui-key-event`・`ui-mouse-event`）は、一覧に書いても**モデルに見せない**。
- 省略・空配列なら `tools` を送らない。ツールが渡るのは anthropic・openai・grok・ollama だけ。
- `tools` の要素が文字列でないときは `generate: 引数 tools は string の array です（<JSON>）`（`tools` 自体が配列でないときは §2.5 の型の文言）。
- JS が登録簿に無い関数をツールとして渡す形（`{name, description, input_schema}` を直に書く）は**入れない**（`nem.defineCommand` で足りる。§8）。

### 2.4 response（Promise の値）

```js
{text: "…", toolCalls: [{id: "…", name: "pwd", arguments: {}}], stopReason: "tool_use",
 provider: "ollama", model: "gemma4:31b-cloud", usage: {inputTokens: 123, outputTokens: 45}}
```

| 鍵 | 型 | 意味 |
|---|---|---|
| `text` | string | 応答の文章。**前後の空白を取らない**（`llm` は置き換え用に取るが、履歴に戻す物は提供元の返したまま） |
| `toolCalls` | array | モデルが呼びたいツール。無ければ `[]`（いつも配列）。各要素は `{id: string, name: string, arguments: object}`。`arguments` は JSON を JS の値にしたもの（**小数もそのまま**。openai・grok の文字列は JSON として読み、読めなければ `{}`） |
| `stopReason` | string | `"end"`・`"tool_use"`・`"max_tokens"`・`"other"` の 4 つ。**`toolCalls` が 1 つでもあれば `"tool_use"`**（提供元の欄より先）。なければ提供元の「長さの上限」の印は `"max_tokens"`、ふつうの終わりは `"end"`、それ以外（内容の制限など）は `"other"` |
| `provider`・`model` | string | **実際に使った**提供元の名前とモデル（ollama でモデルが空だったときに補ったものが分かる） |
| `usage` | object | あれば `{inputTokens, outputTokens}`（整数）。提供元が入力・出力のどちらかを返したときだけ付ける（片方が無ければ 0）。何も返さなければ鍵ごと無い |

`stopReason` の元（提供元の実測で直すことがある。ai.md §8 と同じ断り）:

| 提供元 | `"max_tokens"` | `"end"` | `"other"` |
|---|---|---|---|
| anthropic | `stop_reason: "max_tokens"` | `end_turn`・`stop_sequence` | `pause_turn` など。`refusal` は誤り（§2.5） |
| openai・grok | `finish_reason: "length"` | `stop` | `content_filter` など |
| ollama | `done_reason: "length"` | `stop` | — |
| gemini | `finishReason: "MAX_TOKENS"` | `STOP` | `SAFETY` など |

`usage` の元: anthropic `usage.input_tokens`・`output_tokens`／openai・grok `usage.prompt_tokens`・`completion_tokens`／ollama `prompt_eval_count`・`eval_count`／gemini `usageMetadata.promptTokenCount`・`candidatesTokenCount`。

**ollama の `id`**: ollama の応答には id が無い。本体が `call_<n>_<i>` を作る（`n` はこのエディタの `nem.generate` の応答の通し番号で 1 から、`i` はその応答の中の 0 始まりの番号。ai.md §5.3 の `call_<steps>_<i>` の `steps` を `n` に替えたもの）。`n` は応答を読んだ回ごとに 1 つ進む（失敗した応答も数える）。履歴に戻した `id` は ollama には送らない。

**対応する提供元（必須）**:

- ollama・anthropic・openai・grok: 文章・ツールとも対応（ai.md §5.1 手順 4 と同じ）。
- gemini: **文章だけ**（`tools` なし・`tool` の発言なし・`toolCalls` 付きの `assistant` なし）。ツールが絡むと `未実装: gemini のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）`（ai.md §5.1 手順 4 の文）。gemini の `functionDeclarations`・`functionCall`・`functionResponse` は ai.md §8 の未決のまま。
- 端末内モデルの提供元（ai.md §1.1）: 単発の生成だけでツールを持たない。`tools`・`tool` の発言・`toolCalls` 付きの `assistant` があれば `未実装: <提供元> のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）`（gemini と同じ文）。文章だけでも `messages` が `user` の発言 1 つでなければ `<表示名>: <提供元> は 1 回きりの文章の生成だけです（messages は user の発言 1 つ）`。`llm` が使える 6 つの提供元のうち、**5 つで複数回の文章の生成が使える**（端末内モデルは 1 回きりだけ）。端末内モデルが使えない環境での棄却は**固有**（実装の差分）。
- anthropic の `fallbacks`・`anthropic-beta` は付けない（**ai.md §5.2 と同じ形**。単発の `llm` だけが付ける〈ai.md §8 の未決〉。拒否のときは §2.5 の誤り）。

### 2.5 失敗と取り消し

**失敗は Promise の棄却（`reject`）だけにする**（同期の例外にしない）。引数の誤りも**呼んだ時点で棄却済みの Promise**にする。理由: ハーネスは `async` の関数の中で `try/await/catch` 1 つで全部受けたい。例外と棄却が混ざると、`.catch` の付け忘れで誤りが消える。`Error` の文言（**必須**）:

| 場面 | 文言（`Error` の `message`） |
|---|---|
| 引数の検査 | `generate: <文>`。文は下の「検査の順」に列挙（`messages[<i>]` の中は `generate: messages[<i>] <文>`。**台本は `<文>` の全文まで比べる**） |
| 設定が切ってある | `generate: 設定 js-generate が nil です（M-x set-option js-generate t）`（§5） |
| 知らない提供元 | `<名前>: 知らない提供元`（`llm` と同じ） |
| 同時の上限 | `<表示名>: 同時に走らせられる生成は <N> 件までです`（§2.6） |
| 鍵・モデル・通信・HTTP・拒否・空 | `<表示名>: <理由>`。理由は ai.md の既存の文: `API キーが未設定です（…）`・`モデルが決まっていません: <提供元>（…）`・`Ollama にモデルがありません（ollama pull で入れる）`・`通信できません: <理由>`・`HTTP <状態>: <文>`・`応答が拒否されました <説明>`（anthropic の `refusal`。**値でなく誤り**。`ai` と `llm` が誤りにしているのと同じ）・`応答に本文がありません`（**文章もツール呼び出しも無いときだけ**。ツール呼び出しだけで文章が空なのは正常） |
| 取り消し | `<表示名>: 取り消されました`。この `Error` に **`cancelled: true`** を付ける（文言の比べ合いに頼らず、ループが見分けて止まれるように） |

**検査の順（必須。ai.md §5.1 と同じく番号の順に見て、最初に当たった誤りで棄却する）**:

1. `request` がオブジェクトでない → `generate: 引数はオブジェクトで渡す`
2. 知らない鍵 → `generate: 知らない引数 <k>`（鍵の順は JS のオブジェクトの順）
3. 型の違い → `generate: 引数 <k> は <型> です（<値の JSON>）`（型の名前は `string`・`integer`・`array`）。`tools` の要素の型は §2.3
4. `messages` が無い → `generate: 引数 messages が要ります`。空 → `generate: messages が空です`
5. 発言の形（前置き `generate: messages[<i>] `。**以下の 5 つ**）: `は object です`・`role は user・assistant・tool のどれかです`・`content は文字列です`・`toolCalls は {id, name, arguments} の配列です`（`assistant` だけ）・`tool には toolCallId と name が要ります`（空文字も）。`toolCalls[].arguments` に JSON にできない値があれば `generate: messages[<i>].toolCalls[].arguments<道筋> に JSON にできない値があります（<typeof>）`（数なら `…<道筋> に JSON にできない数があります`）。`<道筋>` は問題の値までの入れ子の道筋で、オブジェクトのキーは `.キー`・配列の要素は `[番号]` を外側から順に続ける（例: `…arguments.x[1].y に JSON にできない値があります（function）`）。`arguments` は必ず object なので、`<道筋>` は 1 つ以上付く。続けて、最後が `assistant` → `generate: messages の最後は assistant にできません`
6. `js-generate` が `nil` → `generate: 設定 js-generate が nil です（M-x set-option js-generate t）`
7. 知らない提供元 → `<名前>: 知らない提供元`
8. 提供元の制限（gemini・端末内モデルのツール・複数回など。§2.4）
9. 同時の上限 → `<表示名>: 同時に走らせられる生成は <N> 件までです`
10. 鍵が無い → `<表示名>: API キーが未設定です（…）` → モデルが空（ollama 以外）→ `<表示名>: モデルが決まっていません: <提供元>（…）`（`llm` と同じ順・ai.md §1.2）
11. 送る（エコー）。以降の失敗は上の表のとおり

- 1〜5 をどこで検査するかは実装が決める（JS の値の細部〈鍵の順・`undefined`・`Date`〉が見える層が要る）。外から見える結果（文言・順）が同じであること。
- `<表示名>` は ai.md §4.1 の推奨（端末内モデルは固有の表示名、ollama → `ollama:<model>`〈モデルが空なら `ollama`〉、ほか `<提供元>:<model>`）。モデルが決まっていない（ollama の `/api/tags` の前・「モデルが決まっていません」の誤り）ときは `<提供元>`（`anthropic:` のようにしない）。
- **JS から API キーは読めない。鍵・認証のヘッダは、応答・`Error` の文・エコー・記録のどこにも出さない**（ai.md §2.4・js-api.md §3.9）。HTTP の誤りの本体は ai.md §1.2 の規則（`error.message` ＞ `error` ＞ 先頭 300 バイト）で切り、要求のヘッダは含めない。
- 誰も受けない棄却は、**どこにも出ない**（js-api.md §2.2 の「返していない Promise の失敗」と同じ）。コマンドが返した Promise の連なりなら `JS error（async）: Error: <文>`（js-api.md §2.2 の既存の行）。送信の記録（§5.4 の 2）には失敗も残る。

**取り消し**: `request.tag`（文字列）と `nem.cancelGenerate(tag: string): number`。tag の付いた、走っている（送信中の）生成をすべて取り消し、その**件数**を返す。取り消された Promise は上の `取り消されました` で棄却される。棄却は後で届く（`cancelGenerate` が入口の中から呼ばれても、その場で続きは走らない）。tag が文字列でなければ例外 `cancelGenerate: tag が要ります`（**tag の省略で「全部」にはしない**。変数が `undefined` のまま全部を止める事故を避ける。別名 `ne.cancelGenerate` も同じ）。

| 案 | 内容 | 比べ |
|---|---|---|
| A（**採用**）tag ＋ `nem.cancelGenerate(tag)` | 書き手が自分で決めた名前で止める | 非同期をまたいで id を運ばなくてよい。`await` で Promise の持ち物（メソッド）が消える問題が無い。エンジンに依らない |
| B Promise に `.cancel()` を付ける | `const p = nem.generate(…); p.cancel()` | `await` や `.then` の連なり・`async` の関数の中では手元の Promise が無く使えない |
| C `request.signal`（AbortSignal） | Web の標準の形 | `AbortController` は JS エンジンの標準に無く、足せば js-api.md §1.2 の「グローバルに足さない」を破る |

- **`C-g`（`keyboard-quit`）は、走っている `nem.generate` をすべて取り消す**（`ai-stop` と同じ向き。ai.md §5.1。`M-x ai` と一緒に走っている生成も）。**`load-file` も**（タイマーを全部止める js-api.md §3.8 と同じ理由: 読み直した定義に古い往復が混ざらない）。`eval-expression` は止めない。
- 限界: `C-g` が**生成の最中でないとき**（ハーネスがツールを実行している最中・次の生成を始める前）に押されても、何も止まらない。ツールの実行は同期で短いのがふつうで、待つ物は `nem.setTimeout` だけのはず。ハーネスの書き手が `nem.cancelGenerate` を自分の停止コマンドに結ぶのが基本（例 1）。
- **送信中に取り消すと**、本体は要求を打ち切り、後から届いた応答は捨てる。取り消す前に応答が届いて Promise が解決済みなら、何もしない（件数に数えない）。
- 時間切れ: 1 回の要求の待ちは ai.md §1.1 と同じ 600 秒（推奨）。もっと短くしたいハーネスは `nem.setTimeout` と `nem.cancelGenerate` で書く（例 2）。設定項目は足さない。

### 2.6 非同期・マイクロタスク・上限

- **エディタを止めない。** 待つあいだも操作・タイマー・描画は動く。**要求は `nem.generate` の呼び出しの中で送り口へ渡す**（必須。ollama でモデルが空のときの `/api/tags` の先行の問い合わせだけは例外。§5.4 の送信のエコーはこの時点＝呼び出しの中で出す）。応答を待つのは非同期。
- **解決・棄却は新しい JS の入口**（js-api.md §1.3 の入口の一つ）。必須: ① 入口が戻る前にマイクロタスクを流し切る（`await` の続きが同じ入口の中で走る）② 走った後で画面を描き直す（`nem.setTimeout` と同じ。js-api.md §3.8）③ 入口の中の同期の誤りは、その続きの Promise の連なりの失敗として扱う（js-api.md §2.2 の既存の行。`nem.generate` 自体に新しい行は要らない）。**`sleep-for` の待ちの間も、`nem.setTimeout` のコールバックと同じく届く**（js-api.md §3.8 の「`sleep-for` の間もタイマーは走る」と同じ扱い。入口の外〈台本の `call`・M-x〉から呼んだ `sleep-for` でも、JS の中から `nem.call` した `sleep-for` でも同じ。後者は入れ子で続きが走るので書き手は避ける・§5.5）。
- **JS の時間の上限との関係**: JS の上限（architecture.md AD-5 の界面）は「1 回の入口の返事待ち」に当たる。`await nem.generate(…)` の待ちは JS が走っていない時間なので、**上限に数えない**（必須）。入口ごとの続き（応答を受けて次の `nem.generate` を撃つまで）だけが数えられる。したがって 600 秒かかる生成も、上限の設計と衝突しない。解決の続きで走る JS 自体が上限を超える問題はこの章の外。
- **同時に走らせる数は 4**（**必須**・エディタ全体）。超える `nem.generate` は待たせず、すぐ棄却する（待ち行列を作らない: JS の暴走で件数が無限にたまり、課金と通信が止まらなくなるのを避ける）。**`M-x ai` の「同時に 1 つ」とは独立**（`ai` を走らせたまま `nem.generate` を撃てる。数え方も別）。

## 3. 他の章との関係

| 章 | この章との関係 |
|---|---|
| js-api.md | §3.11 に `generate`・`cancelGenerate` の要約があり、規則の全体はこの章。JS の入口の一つ（§1.3）・関数の一覧（§4）に載る。§1.2 の「`fetch` は無い」は**そのまま**（足さない） |
| ai.md | 提供元・鍵・要求の形（§1・§2・§5.3）を使い回す。§5.6 に要約。鍵が JS に出ないこと（§2.4） |
| options-modes.md・generated/options.md | 設定項目 `js-generate`（§5.4 の 3）を宣言する（コア） |
| remote-mcp.md | 変更なし（`nem.generate` は関数でありコマンドではない。readCommands・neverCommands は変わらない。§5.2） |
| commands.md・generated/registry.json | 変更なし |
| conformance.md | §2 の実行器に偽の提供元の差し替え（`setup.llm`・`setup.llmKeys`・段 `sleep`）。台本は `25-js-generate`・`25b-js-generate-nokey`（§7） |

## 4. 提供元ごとの要求の例（本体が作る物）

統一の形の `messages` を 2 往復分（`user` → `assistant`＋`toolCalls` → `tool` → 次の要求）で書いたとき、本体が提供元へ送る形（`tools` は `pwd` 1 つ。**必須**の形は §2.2 の表）:

```json
// ollama: POST <host>/api/chat
{"model":"…","stream":false,"messages":[
  {"role":"system","content":"…"},
  {"role":"user","content":"pwd を教えて"},
  {"role":"assistant","content":"","tool_calls":[{"function":{"name":"pwd","arguments":{}}}]},
  {"role":"tool","content":"<作業ディレクトリのパス>","tool_name":"pwd"}],
 "tools":[{"type":"function","function":{"name":"pwd","description":"…","parameters":{"type":"object","properties":{}}}}]}

// anthropic: POST /v1/messages（x-api-key・anthropic-version。anthropic-beta・fallbacks は付けない）
{"model":"…","max_tokens":16000,"system":"…","messages":[
  {"role":"user","content":"pwd を教えて"},
  {"role":"assistant","content":[{"type":"tool_use","id":"toolu_1","name":"pwd","input":{}}]},
  {"role":"user","content":[{"type":"tool_result","tool_use_id":"toolu_1","content":"<作業ディレクトリのパス>","is_error":false}]}],
 "tools":[{"name":"pwd","description":"…","input_schema":{"type":"object","properties":{}}}]}
```

openai・grok は ai.md §5.3 の形（`tool_calls[].function.arguments` は JSON の**文字列**、結果は `{"role":"tool","tool_call_id","content"}`）。

## 5. 安全・プライバシー

### 5.1 何が新しく増えるのか

JS（パッケージ）は**すでに** `nem.call("shell-command", {…})` で外へ何でも送れる（`curl` など。同梱の AI の組も `shell-command` を持つ）。`nem.call("llm")`・`nem.call("ai")` で、選んでいる提供元へ領域・作業を送ることもできる。したがって `nem.generate` が増やす物は**新しい持ち出しの道ではなく**、次の 3 つである:

1. **保管してある API キーを JS が「使える」ようになる**（読めないままで）。他人が書いたパッケージ・AI が書いた JS が、利用者の課金で勝手に回せる。
2. **静かに・何度でも・構造化して**送れる（`llm` は領域が要り、`ai` は `*AI*` に経過が出る。`nem.generate` は何も出さずに送れる）。
3. **ローカルだけで動かしているつもりの AI（ollama の `gemma4` など）から、JS を通してクラウドの提供元へ送れる**（`eval-expression`・`load-file` が `ai` の既定の組のツールにあるため）。

### 5.2 経路ごとの整理

| 経路 | `nem.generate` を撃てるのは | 既定で |
|---|---|---|
| 利用者の `init.js`・`load-file`・同梱の JS | 利用者が書いた・読んだ物 | 届く（利用者自身のパッケージ） |
| `M-x ai` の AI（組のツールの `eval-expression`・`load-file`） | モデルが書いた JS | 届く。ただし `shell-command` も持つので、新しい道ではない |
| 外のエージェント（MCP・ローカルの通信路） | `eval-expression`・`load-file`・JS のコマンドの `call-command` | **既定では届かない**: readCommands にこれらは無く（remote-mcp.md §2.4）、`remote-allow-write` が `t` のときだけ届く。許せば `shell-command` も届くので、同じ |
| 画面なしのエージェント実行 | `ai` を走らせるので、組のツールの `eval-expression`・`load-file` 経由で届く（`init.js` は読まない・同梱の JS に `nem.generate` を呼ぶ物は無い） | 届く（`M-x ai` の行と同じ扱い） |

### 5.3 対策の比べ

| 案 | 効き | 手間・害 |
|---|---|---|
| ① 送るたびに必ず利用者に見せる | 静かさ（2）を消す。気づける | 小さい。エコーは 1 つで上書きされるので**記録も要る** |
| ② 設定項目 `js-generate`（boolean） | 行儀のよいパッケージには効く（切れる・課金を止められる）。**JS 自身も AI も `nem.setOption`・`set-option` で入れ直せる**（js-api.md §3.3 に守られた項目は無い）ので、**悪意のある JS・AI への守りにはならない** | 既定オフにすると、目的（JS でハーネス）が既定で動かない。`shell-command` でも同じ送信ができるので、いずれにしても境界ではない |
| ③ 鍵を設定した提供元だけ | 自然に満たされる（鍵が要る提供元は鍵が無ければ誤り。ollama・端末内モデルは鍵が要らない） | 追加の仕組みは不要 |
| ④ リモートの経路を別に切る | 既に切れている（§5.2）。`remote-allow-write` の一括の許可に従う | 追加は不要 |
| ⑤ ツールの結果の中身 | LLM に返す内容の責任は**ハーネスの書き手**にある（プロンプトに混ざった指示〈間接の命令〉で、モデルが別のツールを呼ばせようとしても、**実行するかを決めるのは JS**） | 書き手向けの注意として書く（§5.5） |

### 5.4 規則（必須）

1. **送るたびに、エコー領域に出す（必須）**: `generate: <表示名> に送信（<N> 文字）`。`<N>` は、`system` と全メッセージの `content` の **Unicode のコードポイントの数の合計**（ツール定義・`arguments` は数えない。どの実装でも同じ数になるように）。ollama でモデルを補うときは、補った後の表示名で、本体の送信の直前に出す。エコーは 1 つしか出ないので、台本・利用者には「最後に送ったもの」しか見えない。
2. **記録（推奨）**: 読み取り専用のバッファ `*Generate*` に 1 件 1 行で追記する。形（推奨）: `HH:mm:ss <表示名> 送信 <N> 文字 [tag=<tag>]` の行と、終わりの行 `HH:mm:ss <表示名> 完了 in=<入力トークン> out=<出力トークン>`／`失敗: <文言>`／`取り消し`。作るのは最初の送信のとき。画面に出す必須の書式は決めない（`*AI*` の見出しと終わりの行のような台本の比べ合いは要らない）。
3. **設定項目 `js-generate`**（boolean・組 `ai`・**既定 `t`**）。`nil` なら `nem.generate` はすべて棄却（§2.5）。`M-x customize`・`init.js`・`set-option` で変えられる。**宣言はコア**（AD-5 の界面。同梱の JS が宣言すると、`init.js` が読まれる前の同梱の JS が撃つ瞬間に無い）。
4. **鍵の保管・探す順・見せないことは ai.md §2 のまま**（ai.md §2.4 に 1 行）。ollama の接続先が同じ計算機以外（`llm.ollama.host` が別のホスト）なら、表示名は同じでも送信先は外になる。記録に接続先のホスト名だけ（利用者名・合言葉・`?` 以降は伏せる）を足す（推奨。書式は ` 宛先=<ホスト名>`）。
5. ツールの `tools` に渡す名前の `neverCommands` は外す（§2.3）。ただし**JS が `nem.call` で何を実行するかは JS の責任**（`nem.call` は `neverCommands` に当たらない。remote-mcp.md §2.4 は外の口の規則）。
6. 将来 `shell-command` の JS からの呼び出しに許可の仕組みが入るなら、`nem.generate` も同じ許可に入れる（今の基線が動いたとき、この章を見直す）。

既定を「オン」にする理由: ① `shell-command` で同じ送信がすでにできるので、オフにしても境界にならない ② 目的（JS でハーネス）が既定で動く ③ 鍵を設定していない提供元は動かない（鍵が無ければ誤り）④ 外のエージェントは `remote-allow-write` の一括の許可で別に守られている。オフにした場合の費用は、使う人が 1 度 `M-x set-option js-generate t`（か `init.js` の 1 行）を足すこと（誤りの文がその方法を言う）。得られるのは行儀のよいパッケージによる「課金の不意打ち」と「ローカルだけのつもりのモデルからの持ち出し」の抑えだけで、守りにはならない。守りにするなら、JS・AI から変えられない項目の仕組み（宣言で `protected` にして、`nem.setOption`・`set-option` の呼び元が JS・AI のときは拒む、など）が要る。今は無く、この章の外（§8）。

### 5.5 書き手への注意（js-api.md に 1 段落）

- モデルは**渡していない名前**のツールも返す。`nem.call` する前に、**許した名前の一覧に入っているか**を必ず確かめる（例 1）。ai.md §5.4 が本体のエージェントでやっていること（never・組に無い名前を `ERROR:` で返す・結果の 8000 文字の切り詰め・`null` は `ok`・真偽は `true`/`false`）は、JS では**書き手が書く**。
- ファイル・シェルの出力・Web の文などを `tool` の `content` に入れて返すと、その中の文がモデルへの指示として働く（間接の命令）。書き換え・シェルのコマンドをツールに渡す場合は、実行の前に確かめを入れる（JS にミニバッファで尋ねる関数が無い〈js-api.md §4 の「まだ無いもの」〉ので、`nem.runCommand` で利用者に尋ねる・読み取りのコマンドだけに限る、などを書き手が選ぶ）。
- `nem.call("sleep-for")` は JS を**止めて**主ループを回す（登録簿の本体は同期。remote-mcp.md §2.5）。ハーネスの待ちは `await new Promise(r => nem.setTimeout(r, ms))`。

## 6. 使い方の例

使っている物: `nem.generate`・`nem.cancelGenerate`／`nem.call`・`nem.defineCommand`・`nem.setBufferText`・`nem.setTimeout`・`nem.clearTimeout`・`nem.message`（既存）／`async`/`await`・`Promise`・`for…of`・`const`/`let`（js-api.md §1.1 の下限の表にある）。全体を即時関数で包んである（`load-file` で読み直しても `SyntaxError` にならない・js-api.md §8.4）。

### 例 1: ツールのループのハーネス（手数の上限・取り消し・ツールの誤りの返し方）

```js
(function () {
  const TAG = "my-agent";
  const TOOLS = ["pwd", "buffer-list", "buffer-lines", "search-lines", "grep"];   // 読むだけに絞る
  const SYSTEM = "You are an agent inside the nem editor. Look with the tools, then answer in one short paragraph.";
  let running = false;

  function resultText(v) {                       // ai.md §5.4 と同じ規則
    const s = v === null || v === undefined ? "ok"
            : typeof v === "string" ? v
            : typeof v === "boolean" ? String(v)
            : JSON.stringify(v);
    return s.length > 8000 ? s.slice(0, 8000) + "…（" + s.length + " 文字のうち 8000 文字）" : s;
  }

  async function loop(task, maxSteps) {
    const messages = [{role: "user", content: task}];
    let log = "> " + task + "\n\n";
    for (let step = 1; step <= maxSteps; step++) {
      const r = await nem.generate({tag: TAG, system: SYSTEM, messages: messages, tools: TOOLS, maxTokens: 4000});
      messages.push({role: "assistant", content: r.text, toolCalls: r.toolCalls});
      if (r.text) log += r.text + "\n\n";
      if (r.toolCalls.length === 0) return log + "---\n完了（" + step + " 回）";
      for (const c of r.toolCalls) {
        let out, bad = false;
        if (TOOLS.indexOf(c.name) < 0) { out = "ERROR: " + c.name + " はツールにありません"; bad = true; }
        else {
          try { out = resultText(nem.call(c.name, c.arguments)); }
          catch (e) { out = "ERROR: " + e.message; bad = true; }
        }
        messages.push({role: "tool", toolCallId: c.id, name: c.name, content: out, isError: bad});
        log += "- " + c.name + (bad ? "（失敗）" : "") + "\n";
      }
      nem.setBufferText("*My Agent*", log);
    }
    return log + "---\n手数の上限（" + maxSteps + "）に達しました";
  }

  nem.defineCommand("my-agent", function (args) {
    if (running) throw new Error("my-agent: 走っています（M-x my-agent-stop）");
    running = true;
    nem.setBufferText("*My Agent*", "…");
    nem.call("switch-to-buffer", {name: "*My Agent*"});
    return loop((args && args.task) || "pwd を教えて", 10).then(
      function (t) { nem.setBufferText("*My Agent*", t); running = false; },
      function (e) { nem.setBufferText("*My Agent*", (e.cancelled ? "止めました" : "失敗: " + e.message) + "\n"); running = false; });
  }, "ツールを使って答える小さなエージェント");
  nem.defineCommand("my-agent-stop", function () { return nem.cancelGenerate(TAG); }, "my-agent を止める");
})();
```

- 呼び方: `M-x my-agent`、または `nem.call("my-agent", {args: {task: "…"}})`（js-api.md §3.2 の `args` で包む形）。止め方: `M-x my-agent-stop`・`C-g`。
- 対応: `await nem.generate` の続きは入口の中でマイクロタスクとして走る（§2.6）／`nem.call` の例外は `e.message` に文言がある（js-api.md §3.2）／`tool` の `name`・`toolCallId` は `r.toolCalls` の要素から取る（§2.2）／棄却は `e.cancelled`（§2.5）。コマンドは Promise を返すので待たずに null を返し、失敗は `.then` の 2 つ目で受けている（受けなければ `JS error（async）: …`）。

### 例 2: 1 回きりの生成（`llm` 相当を Promise で）と、自分で決める時間切れ

```js
(function () {
  function withTimeout(req, ms) {                // tag が必須（cancelGenerate は tag で止める）
    const timer = nem.setTimeout(function () { nem.cancelGenerate(req.tag); }, ms);
    return nem.generate(req).then(
      function (r) { nem.clearTimeout(timer); return r; },
      function (e) { nem.clearTimeout(timer); throw e; });
  }
  nem.defineCommand("my-summarize", function () {
    const r = nem.call("region", {});
    if (!r) throw new Error("my-summarize: 領域がありません");
    nem.message("要約中…");
    return withTimeout({tag: "my-summarize", system: "Summarize the text in Japanese, three bullet points.",
                        messages: [{role: "user", content: r.text}], maxTokens: 800}, 60000)
      .then(function (g) {
        nem.setBufferText("*Summary*", g.text.trim() + "\n");
        nem.call("switch-to-buffer", {name: "*Summary*"});
        nem.message("要約しました（" + g.provider + ":" + g.model + "）");
      });
  }, "領域を要約して *Summary* に出す");
})();
```

- `llm` と違い、領域をその場で置き換えない（待つあいだにポイントが動く。JS にマーカーが無い）ので、結果は別のバッファへ出す。`g.text` は空白を取っていないので `trim()` を書き手が選ぶ。
- `nem.setTimeout` は返した番号（js-api.md §3.8）。`load-file` は生成もタイマーも止める（§2.5）。

## 7. 確かめ方（台本 `25-js-generate`・`25b-js-generate-nokey`）

台本の番号と一覧は conformance.md。24 は別の案のために空けてある（番号を詰めない）。

### 7.1 台本が要るもの（実行器・conformance.md §2）

今の台本の段は同期で、`eval-expression` は Promise を `[object Promise]` と返すので、そのままでは通信を伴う動きを確かめられない。実行器が次の 2 点を持つ（**必須**）:

1. **偽の提供元の差し込み**: 実行器が LLM の送り口を**差し替え**、本物の通信・鍵の保管庫・環境変数・利用者の設定に**触れない**。台本が `setup.llm`（提供元ごとの応答の本文〈提供元の形の JSON〉の列）を渡す。送り口は受けた要求（URL のパスと本体）を覚え、台本から JSON として読める（`expect` はキー順を問わず比べる）。鍵の要る提供元は、差し替え中は「`test-key` が設定済み」とみなす（`setup.llmKeys`）。`{"hold": true}` の応答は**返さない**（取り消し・上限の確かめ用）。
2. **待つ手段**: 段 `{"sleep": ミリ秒}`、または既存の `{"call": "sleep-for", "args": {"seconds": 1}}`。必須: 登録簿の本体の `sleep-for` は、待つあいだに**生成の完了も主ループで届ける**（§2.6）。

### 7.2 台本に入れるもの（データだけ）

- **送る前の検査**（偽の提供元なし。棄却はマイクロタスクで済むので、`eval-expression` の戻りで次の段から見える）: `{"call":"eval-expression","args":{"code":"globalThis.g1='';nem.generate({}).catch(function(e){g1=e.message});'started'"},"expect":"started"}` の次に `g1` を読む段。文言は §2.5 の「検査の順」の列挙どおり: `generate: 引数 messages が要ります`・`generate: 知らない引数 foo`・`generate: 引数 maxTokens は integer です（"x"）`・`generate: messages が空です`・`generate: messages[0] role は user・assistant・tool のどれかです`・`generate: messages の最後は assistant にできません`・`nope: 知らない提供元`・`js-generate` を `nil` にしたときの文・`cancelGenerate: tag が要ります`（`nem.cancelGenerate()` と `ne.cancelGenerate()` の例外。別名も同じ）。`toolCalls[].arguments` の小数 `1.5` を含む `assistant` は引数の誤りにならない（§2.1 の例外）。
- **偽の ollama**（1 台本の中で。要求の番号は偽の送り口が受けた順の 0 始まり、`call_<n>_<i>` の `n` は応答の通し番号）: ① **ツール呼び出しの応答**（要求 0・`tools` に `pwd`）→ `toolCalls[0].id` が `call_1_0`・`stopReason: "tool_use"`・`text` が空でも解決する。② それを `tool` の発言で戻した 2 回目（要求 1）が §4 の ollama の形（`tool_name`・`tool_calls[].function.arguments` がオブジェクト・id を送らない）で、応答は文章だけ → `text`・`toolCalls: []`・`stopReason: "end"`・`provider`・`model`・`usage` の型。③ `tools: ["pwd", "llm-set-api-key", "no-such"]`（要求 2）の `tools` に **`pwd` だけ**が入る（never と無い名前が落ちる）。④ **送信のエコー**: JS のコマンド（`defineCommand` で `nem.generate` を撃って Promise を返すだけ）を `{"call":"call-command",…}` で呼び、直後の `current-message` が `generate: ollama:<モデル> に送信（<N> 文字）`（`<N>` を手で数えて一致。`eval-expression` は自分の結果をエコーに出して上書きするので使わない。呼び出しの中でエコーが出る必須〈§2.6〉に頼る）。
- **偽の anthropic**: 連続する 2 つの `tool` が **1 つの** `user` 発言（`tool_result` が 2 つ）にまとまる／`max_tokens` が 16000（省略時）／`anthropic-beta`・`fallbacks` が無い／`stop_reason: "max_tokens"` → `"max_tokens"`／`stop_reason: "refusal"` → `応答が拒否されました …` で棄却。
- **偽の openai**: 応答の `arguments` の JSON の文字列が `arguments` のオブジェクトになる（読めない文字列は `{}`）／要求の `tool_calls[].function.arguments` が**文字列**。
- **取り消し・上限**: `{"hold": true}` を 4 件走らせ、5 件目が `同時に走らせられる生成は 4 件までです` で棄却される。`nem.cancelGenerate("t")` の戻り値が走っている件数・棄却の `e.cancelled === true`・同じ tag をもう一度止めると 0。`load-file` が走っている生成を止める。
- **`sleep-for` の間の完了**: 同じ `sleep-for` の間に切れる `nem.setTimeout` のコールバックの時点で、既に完了が届いている。
- **鍵の非漏洩**: 偽の鍵 `test-key` が、棄却した `Error` の文・`current-message`・応答のどれにも含まれない。

台本に**入れない**もの: 本物の鍵・本物の通信、`*Generate*` の書式（推奨で台本の対象にしない）、`usage` の値（偽の応答次第なので `usage` の**型**だけ）、ストリーミング。

## 8. 範囲と、決めたこと

### 8.1 最初の版で入れる範囲／後回し

| 入れる | 後回し（互換を壊さず足せる） |
|---|---|
| 統一の `messages`（文字列の `content` だけ）・`tools`（コマンド名）・`maxTokens`・`tag` | ストリーミング（`onText` のようなコールバック。ai.md §1.1 は全体を受けるだけ） |
| ollama・anthropic・openai・grok（ツールも）、gemini（文章だけ）、端末内モデル（1 回きり） | gemini のツール（ai.md §8 の未決） |
| 取り消し（tag・`C-g`・`load-file`）・同時の上限・送信の表示と記録・`js-generate` | 画像・ブロックの `content`・温度などの調整・`stop` 語・`usage` の費用の換算 |
| `usage`（返れば） | 思考のブロックなど提供元固有の物を履歴に戻す口（`providerData`。思考を有効にしないので戻す物が無い） |
| | ツール定義を JS が直に書く形（`{name, description, input_schema}`）、結果の規則の補助関数 |

### 8.2 決めたこと

- 同時の上限の数: **4 を必須**にして台本に入れる（上限が違うと台本の合否が分かれるが、数を揃えるほうがパッケージの移植が楽）。
- `*Generate*`（記録）の書式は必須にしない。台本に入れる必須はエコーの文言だけ。
- `tools` にコマンド名でなく定義を渡す形・ツールの結果の規則の補助関数は無し（`nem.defineCommand`・例 1 の 10 行で足りる。書き手が増えてから）。
- `sleep-for` の最中に生成が解決してよい（タイマーと同じ扱い。§2.6）。
- `C-g` が生成の合間に押された場合は何もしない（§2.5 の限界）。起きて困る実例が出たら課題にする。
- anthropic の `fallbacks` は付けない（`ai` の形に揃える。単発の `llm` との差は ai.md §8 の未決のまま）。
- ollama でモデルが空のときは `llm` の規則（`/api/tags` の最初）に従う（`ai` は始める前に誤り）。`response.model` で実際が分かる。
- ollama の `-cloud` のモデル（ローカルの ollama が外へ回す物）は「ローカル」ではないが、通信の宛先が同じ計算機なので本体からは区別しない。表示名にモデル名が出る。
- 要求の大きさの上限（本体の件数）は設けない。送信の表示の `<N> 文字`で利用者が気づける。
- `js-generate` を JS・AI から変えられなくする仕組み（`protected` な設定項目）は**この章の外**（`shell-command` の許可と同じ議論なので、そちらが決まるときに一緒に決める。§5.4）。

## 9. 固有（実装が決める）

- **端末内モデルの提供元**の使えるか・表示名・使えないときの棄却の文: **固有**。使えるなら `user` の発言 1 つの文章を単発で生成する。使えない環境の棄却の文は `llm` の同じ場合の文と同じにする。
- 偽の提供元の差し込みの作り（送り口の差し替え・別の試験用の応答源など）と、鍵の保管庫の扱い: **固有**。台本が見る外から見える結果は §7 のとおり。
- JS エンジンを作り直した（再起動した）とき、走っていた生成の完了を捨てる扱い: **固有**（古いエンジンの関数の番号を指す完了は届けられない）。
- 実装の足がかり・提供元ごとの OS の API（HTTP の送り口・取り消しの仕組み）: 各実装の文書（`docs/osdepend/generate.md`）。
