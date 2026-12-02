# 共通仕様（決定）: `nem.generate`（JS から LLM を 1 回呼ぶ）

> **共通仕様へ移した（2026-12-03）。** この文書の規範は、OS ニュートラルに書き直して共通仕様 `external/nem.mac/docs/spec/generate.md` に入れた。以後の正は共通仕様で、ここは nem.win の決定の経緯・実装の足がかりの記録（規範ではない）。節番号は共通仕様の章と同じではない。OS の差分は `docs/osdepend/` にある。

状態: **決定済み。nem.win は実装済み（起動版 0.1.6）。nem.mac は未反映で、Mac も同じにする**（`external/nem.mac` は書き換えていない。追跡表は S-69。実装の記録は §11）

利用者の依頼（2026-12-02）: 「nem.completeを提案してください。名前はnem.genelateの方が良いです。」
（`genelate` は `generate` のつづりの誤りと読み、`nem.generate` で書く。）

この文書は、nem.mac の担当が `docs/spec/js-api.md` の新しい節（§3.11）と `docs/spec/ai.md` の相互参照へ**そのまま取り込める**ように書いた。規範の語（必須・推奨・固有・現状・未実装・未決）は js-api.md の冒頭と同じ。コードは書いていない。

## 0. 要約

- 追加するのは JS の関数 **2 つ**: `nem.generate(request): Promise<object>`（LLM を **1 回**呼び、応答を返す）と `nem.cancelGenerate(tag): number`（取り消し）。js-api.md の「37 個」は 39 個になる。
- **ツールは実行しない。** 応答は「文章」と「モデルが呼びたいツールの一覧」までで、実行と往復のループは JS が `nem.call` で書く。これで LLM のハーネス（ツールのループ）を JS だけで作れる。
- 新しいコマンドは無い（登録簿は変わらない）。新しい設定項目は 1 つ（`js-generate`・boolean）。
- 通信・鍵・提供元ごとの形の変換はコア（AD-5）。JS は鍵を読めないまま、鍵を使った生成を頼める。
- 安全の最重要点: 送るたびに必ず利用者に見せる。ただし**境界にはならない**（§5。`nem.call("shell-command")` で JS はすでに外へ送れる）。既定は**オン**に決定（利用者 2026-12-02。J-1）。

## 1. 動機: JS だけではハーネスを書けない

直前の問い「JS で LLM を呼べるか。LLM のハーネスを JS で構築できるか」への答えは、今の仕様では**できない**。

| 今ある物 | できないこと | 根拠 |
|---|---|---|
| グローバルに `fetch`・`XMLHttpRequest` は**無い**（足さない） | JS から HTTP を送れない | [js-api §1.2](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md) |
| `nem.call("llm", {provider})` | 戻り値が無い。領域を応答で**置き換える**だけ（本文は指示 1 つ＋領域 1 つの単発。ツールは渡せない） | [ai §4.1](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md) |
| `nem.call("ai", {task})` | 戻り値は「始めたか」だけ。往復のループ・ツールの選び方・履歴は本体が持つ（組の `system`・`tools` を差し替えるだけ） | [ai §5](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md) |
| `nem.defineAIPreset` | 指示とツールの名前を決められるが、ループは変えられない | [js-api §3.9](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md) |

AD-6 は「直接 ollama などから LLM を呼ぶのは汎用性が高いが、まともに使うには JS などでハーネスを作り込む必要がある。これをまともなコーディングエージェントに育てることはしない」と決めている（`docs/architecture.md`）。「作り込むなら利用者が JS で」の**口が無い**のが穴である。足りないのは 1 つ、**LLM を 1 回呼んで応答を値として返す本体の関数**。

## 2. API

### 2.1 `nem.generate(request: object): Promise<object>`（js-api §3.11 として足す）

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
| `model` | string | | モデル名。省略（null・空）なら `llm.model.<提供元>` ＞ `llm-default-models`（ai.md §1.1 と同じ順）。決まらなければ §2.4 の誤り |
| `system` | string | | 指示。省略で無し |
| `messages` | array | ✓ | §2.2。空は誤り。**最後の発言は `assistant` にできない**（提供元が受けない・書き手の誤りを早く見つけるため） |
| `tools` | string[] | | コマンド名の配列。§2.3 |
| `maxTokens` | integer | | 応答の長さの上限（トークン）。anthropic だけ省略時 16000（ai.md §5.2 と同じ）。ほかの提供元は省略すれば送らない（提供元の既定） |
| `tag` | string | | 取り消しの目印（§2.5）。同じ tag を何件に付けてもよい |

- **別名**: `ne.generate`・`ne.cancelGenerate` も同じ関数（`ne` は `nem` と同じオブジェクト・js-api §1.2）。
- **知らない鍵は誤り**（`generate: 知らない引数 <k>`。`nem.call` の検査と同じ。js-api §3.2）。型の違いは `generate: 引数 <k> は <型> です（<値の JSON>）`、`messages` が無ければ `generate: 引数 messages が要ります`。値が `null` の鍵は「渡さない」と同じ（§3.0.1）。
- **温度（`temperature`）・`top_p`・停止語・ストリーミングは入れない**。理由: ① 数は**整数だけ**（js-api §3.0.1。温度は小数で、そもそも渡せない）② 新しいモデルは温度を拒む・無視するものがあり、提供元ごとに範囲も違う（anthropic 0〜1、openai 0〜2）③ ai.md の `llm`・`ai` も送っていない。要る人が出たら、鍵を足すだけで互換を壊さない（知らない鍵は誤りにしてあるので、足したことを古い版が黙って無視しない）。
- **数の制限の例外（必須）**: request は JSON として本体へ渡す。`messages[].toolCalls[].arguments` の中の**小数はそのまま通す**（モデルが返した引数を履歴に戻すときに、小数で失敗しないため。§3.0.1 の「整数だけ」はここでは当てない）。ほかの場所の小数は引数の誤り。`undefined` のプロパティは落とす。関数・`Date` などは引数の誤り。

### 2.2 メッセージの形（提供元に依らない 1 つの形）

```js
{role: "user",      content: "…"}
{role: "assistant", content: "…", toolCalls: [{id, name, arguments}]}   // content は ""、toolCalls は省略・[] でよい
{role: "tool",      toolCallId: "…", name: "…", content: "…", isError: false}   // isError は省略可
```

- `content` は**文字列だけ**（画像・ブロックは後回し・§8.3）。`assistant` の `toolCalls` は、応答の `r.toolCalls` をそのまま入れればよい（`{role: "assistant", content: r.text, toolCalls: r.toolCalls}`）。`tool` の `toolCallId`・`name` は**両方必須**（anthropic・openai は id、ollama は名前を使うので、JS は両方持っている）。
- 提供元の形への変換は**本体の仕事**（ai.md §5.3 を写す）。対応表:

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

- 名前の一覧から、**登録簿にあって実装済みで、`neverCommands` に無い**ものだけを提供元に渡す。ツール定義は js-api §3.2 `nem.commands()` と同じ形（`name`・`description`・`input_schema`）で**本体が登録簿から作る**（JS は定義を書かない）。提供元の形は ai.md §5.3（anthropic は `input_schema`、ほかは `function` 形式）。
- **無い名前・未実装・never の名前は黙って落とす**（ai.md §5.1 手順 8・§5.4 と同じ。OS ごとに在るコマンドが違っても、同じ JS の一覧が使えるように）。never の名前（`save-buffers-kill-terminal`・`llm-set-api-key`・`ui-key-event`・`ui-mouse-event`）は、一覧に書いても**モデルに見せない**。
- 省略・空配列なら `tools` を送らない。ツールが渡るのは anthropic・openai・grok・ollama だけ。
- JS が登録簿に無い関数をツールとして渡したい場合（`{name, description, input_schema}` を直に書く形）は**v1 に入れない**（§8.3・§9 の 3。`nem.defineCommand` で足りる）。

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
| `usage` | object | あれば `{inputTokens, outputTokens}`（整数）。提供元が返さなければ鍵ごと無い |

`stopReason` の元（実測していない提供元は nem.win が測って直す。ai.md §8 と同じ断り）:

| 提供元 | `"max_tokens"` | `"end"` | `"other"` |
|---|---|---|---|
| anthropic | `stop_reason: "max_tokens"` | `end_turn`・`stop_sequence` | `pause_turn` など。`refusal` は誤り（下） |
| openai・grok | `finish_reason: "length"` | `stop` | `content_filter` など |
| ollama | `done_reason: "length"` | `stop` | — |
| gemini | `finishReason: "MAX_TOKENS"` | `STOP` | `SAFETY` など |

`usage` の元: anthropic `usage.input_tokens`・`output_tokens`／openai・grok `usage.prompt_tokens`・`completion_tokens`／ollama `prompt_eval_count`・`eval_count`／gemini `usageMetadata.promptTokenCount`・`candidatesTokenCount`。

**ollama の `id`**: ollama の応答には id が無い。本体が `call_<n>_<i>` を作る（`n` はこのエディタの `nem.generate` の応答の通し番号で 1 から、`i` はその応答の中の 0 始まりの番号。ai.md §5.3 の `call_<steps>_<i>` の `steps` を `n` に替えたもの）。履歴に戻した `id` は ollama には送らない。

**対応する提供元（必須）**:

- ollama・anthropic・openai・grok: 文章・ツールとも対応（ai.md §5.1 手順 4 と同じ）。
- gemini: **文章だけ**（`tools` なし・`tool` の発言なし・`toolCalls` 付きの `assistant` なし）。ツールが絡むと `未実装: gemini のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）`（ai.md §5.1 手順 4 の文。`<提供元>` に入れる）。gemini の `functionDeclarations`・`functionCall`・`functionResponse` は ai.md §8・W-20 の未決のまま。
- apple（端末内モデル）: `Assistant.respond(prompt, instructions)` が**単発**で、ツールを持たない。`tools`・`tool` の発言・`toolCalls` 付きの `assistant` があれば `未実装: apple のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）`（ai.md §5.1 手順 4 の文。gemini と同じ）。文章だけでも `messages` が `user` の発言 1 つでなければ `Siri: apple は 1 回きりの文章の生成だけです（messages は user の発言 1 つ）`。`llm` が使える 6 つの提供元のうち、**5 つで複数回の文章の生成が使える**（apple は 1 回きりだけ）。
- anthropic の `fallbacks`・`anthropic-beta` は付けない（**ai.md §5.2 と同じ形**。単発の `llm` だけが付ける〈ai.md §8 の未決〉。拒否のときは次の誤り）。

### 2.5 失敗と取り消し

**失敗は Promise の棄却（`reject`）だけにする**（同期の例外にしない）。引数の誤りも**呼んだ時点で棄却済みの Promise**にする。理由: ハーネスは `async` の関数の中で `try/await/catch` 1 つで全部受けたい。例外と棄却が混ざると、`.catch` の付け忘れで誤りが消える。`Error` の文言:

| 場面 | 文言（`Error` の `message`。必須） |
|---|---|
| 引数の検査 | `generate: <文>`。文は §2.5 の「検査の順」に列挙（`messages[<i>]` の中は `generate: messages[<i>] <文>`。**台本は `<文>` の全文まで比べる**） |
| 設定が切ってある | `generate: 設定 js-generate が nil です（M-x set-option js-generate t）`（§5） |
| 知らない提供元 | `<名前>: 知らない提供元`（`llm` と同じ） |
| 同時の上限 | `<表示名>: 同時に走らせられる生成は <N> 件までです`（§2.6） |
| 鍵・モデル・通信・HTTP・拒否・空 | `<表示名>: <理由>`。理由は ai.md の既存の文: `API キーが未設定です（…）`・`モデルが決まっていません: <提供元>（…）`・`Ollama にモデルがありません（ollama pull で入れる）`・`通信できません: <理由>`・`HTTP <状態>: <文>`・`応答が拒否されました <説明>`（anthropic の `refusal`。**値でなく誤り**。`ai` と `llm` が誤りにしているのと同じ）・`応答に本文がありません`（**文章もツール呼び出しも無いときだけ**。ツール呼び出しだけで文章が空なのは正常） |
| 取り消し | `<表示名>: 取り消されました`。この `Error` に **`cancelled: true`** を付ける（文言の比べ合いに頼らず、ループが見分けて止まれるように） |

**検査の順（必須。ai.md §5.1 と同じく番号の順に見て、最初に当たった誤りで棄却する）**:

1. `request` がオブジェクトでない → `generate: 引数はオブジェクトで渡す`
2. 知らない鍵 → `generate: 知らない引数 <k>`（鍵の順は JS のオブジェクトの順）
3. 型の違い → `generate: 引数 <k> は <型> です（<値の JSON>）`（型の名前は `string`・`integer`・`array`）
4. `messages` が無い → `generate: 引数 messages が要ります`。空 → `generate: messages が空です`
5. 発言の形（前置き `generate: messages[<i>] `。**以下の 5 つが全部**）: `は object です`・`role は user・assistant・tool のどれかです`・`content は文字列です`・`toolCalls は {id, name, arguments} の配列です`（`assistant` だけ）・`tool には toolCallId と name が要ります`。続けて、最後が `assistant` → `generate: messages の最後は assistant にできません`
6. `js-generate` が `nil` → `generate: 設定 js-generate が nil です（M-x set-option js-generate t）`
7. 知らない提供元 → `<名前>: 知らない提供元`
8. 提供元の制限（gemini・apple のツール・複数回など。§2.4）
9. 同時の上限 → `<表示名>: 同時に走らせられる生成は <N> 件までです`
10. 鍵が無い → `<表示名>: API キーが未設定です（…）` → モデルが空（ollama 以外）→ `<表示名>: モデルが決まっていません: <提供元>（…）`（`llm` と同じ順・ai.md §1.2）
11. 送る（エコー）。以降の失敗は上の表のとおり

- `<表示名>` は ai.md §4.1 の推奨（apple → `Siri`、ollama → `ollama:<model>`〈モデルが空なら `ollama`〉、ほか `<提供元>:<model>`）。
- **JS から API キーは読めない。鍵・認証のヘッダは、応答・`Error` の文・エコー・記録のどこにも出さない**（ai.md §2.4・js-api §3.9）。HTTP の誤りの本体は ai.md §1.2 の規則（`error.message` ＞ `error` ＞ 先頭 300 バイト）で切り、要求のヘッダは含めない。
- 誰も受けない棄却は、**どこにも出ない**（js-api §2.2 の「返していない Promise の失敗」と同じ・**現状**）。コマンドが返した Promise の連なりなら `JS error（async）: Error: <文>`（§2.2 の既存の行。`String(e)` なので `Error: ` が付く）。送信の記録（§5）には失敗も残る。

**取り消し（推奨する形）**: `request.tag`（文字列）と `nem.cancelGenerate(tag: string): number`。tag の付いた、走っている（送信中の）生成をすべて取り消し、その**件数**を返す。取り消された Promise は上の `取り消されました` で棄却される。tag が文字列でなければ例外 `cancelGenerate: tag が要ります`（**tag の省略で「全部」にはしない**。変数が `undefined` のまま全部を止める事故を避ける）。

| 案 | 内容 | 比べ |
|---|---|---|
| A（**推奨**）tag ＋ `nem.cancelGenerate(tag)` | 書き手が自分で決めた名前で止める | 非同期をまたいで id を運ばなくてよい。`await` で Promise の持ち物（メソッド）が消える問題が無い。エンジンに依らない（`AbortController` は JavaScriptCore に無く、js-api §1.2 でグローバルに足さない決め） |
| B Promise に `.cancel()` を付ける | `const p = nem.generate(…); p.cancel()` | `await` や `.then` の連なり・`async` の関数の中では手元の Promise が無く使えない |
| C `request.signal`（AbortSignal） | Web の標準の形 | JavaScriptCore に `AbortController` が無い。足せば §1.2 の「足さない」を破る |

- **`C-g`（`keyboard-quit`）は、走っている `nem.generate` をすべて取り消す**（`ai-stop` と同じ向き。ai.md §5.1）。**`load-file` も**（タイマーを全部止める §3.8 と同じ理由: 読み直した定義に古い往復が混ざらない）。`eval-expression` は止めない。
- 限界（**現状として書く**）: `C-g` が**生成の最中でないとき**（ハーネスがツールを実行している最中・次の生成を始める前）に押されても、何も止まらない。ツールの実行は同期で短いのがふつうで、待つ物は `nem.setTimeout` だけのはず。ハーネスの書き手が `nem.cancelGenerate` を自分の停止コマンドに結ぶのが基本（例 1）。
- **送信中に取り消すと**、本体は要求を打ち切り、後から届いた応答は捨てる。取り消す前に応答が届いて Promise が解決済みなら、何もしない（件数に数えない）。
- 時間切れ: 1 回の要求の待ちは ai.md §1.1 と同じ 600 秒（推奨）。もっと短くしたいハーネスは `nem.setTimeout` と `nem.cancelGenerate` で書く（例 2）。設定項目は足さない。

### 2.6 非同期・マイクロタスク・上限

- **エディタを止めない。** 待つあいだも操作・タイマー・描画は動く。**要求は `nem.generate` の呼び出しの中で送り口へ渡す**（必須。ollama でモデルが空のときの `/api/tags` の先行の問い合わせだけは例外。§5.4 の送信のエコーはこの時点＝呼び出しの中で出す）。応答を待つのは非同期。
- **解決・棄却は新しい JS の入口**（js-api §1.3 の入口の 7 つめ）。必須: ① 入口が戻る前にマイクロタスクを流し切る（`await` の続きが同じ入口の中で走る）② 走った後で画面を描き直す（`nem.setTimeout` と同じ。§3.8）③ 入口の中の同期の誤りは、その続きの Promise の連なりの失敗として扱う（§2.2 の既存の行。`nem.generate` 自体に新しい行は要らない）。**`sleep-for` の待ちの間も、`nem.setTimeout` のコールバックと同じく届く**（js-api §3.8 の「`sleep-for` の間もタイマーは走る」と同じ扱い。generate だけ違える理由が無い。入口の外〈台本の `call`・M-x〉から呼んだ `sleep-for` でも、JS の中から `nem.call` した `sleep-for` でも同じ。後者は入れ子で続きが走るので書き手は避ける・§5.5）。
- **JS の時間の上限との関係（nem.win の不具合 [#17](https://github.com/ShinichiOkas/nem.win/issues/17)・AD-5 界面 12）**: 上限は「1 回の入口の返事待ち」に当たる（nem.win は 1 回の入口を 30 秒で打ち切る）。`await nem.generate(…)` の待ちは JS が走っていない時間なので、**上限に数えない**（必須）。入口ごとの続き（応答を受けて次の `nem.generate` を撃つまで）だけが数えられる。したがって 600 秒かかる生成も、上限の設計（AD-5 界面 12）と衝突しない。
- **同時に走らせる数は少数**（推奨 4・エディタ全体）。超える `nem.generate` は待たせず、すぐ棄却する（待ち行列を作らない: JS の暴走で件数が無限にたまり、課金と通信が止まらなくなるのを避ける）。**`M-x ai` の「同時に 1 つ」とは独立**（`ai` を走らせたまま `nem.generate` を撃てる。数え方も別）。

## 3. 他の仕様との関係

### 3.1 `llm`・`ai` は残す。AD-5・AD-6 に沿う

- `llm`（領域を置き換える。マーカー・取り消しの区切りを持つ）と `ai`（`*AI*` の書式・`ai-stop`・`nem-agent`）は**そのまま**。置き換えは JS から再現できない（JS にマーカーが無い・js-api §3.1）。
- **AD-5 との整合**: 通信・鍵・提供元の形はコア（`nem.generate` はその口を 1 つ増やすだけ）、プロンプトの組み立てとツールの選び方・往復のループは「たまにしか走らない変化の多い処理」＝ JS。AD-5 は `M-x ai` の往復の仕組みをコアに置いたが、その基準（「何度も走るか」）で見ると、往復は 1 回が数秒で、JS に置ける。
- **AD-6 との整合**: ① の道は「汎用・手軽。本格的なコーディングエージェントには育てない。作り込むなら利用者が JS で」。`nem.generate` はその「JS で」の口であり、`ai` に計画・記憶・長い作業の管理を足すことではない。② 外のエージェント＋MCP ・③ 端末の CLI エージェントの位置づけは変わらない。
- 将来 `ai` を `nem.generate` の上の JS で書き直せるか、は**この API が足りているかの試金石**になる（この仕様には含めない）。要るもの: 往復（`nem.generate`・`nem.call`）・`*AI*` の描き直し（`nem.setBufferText`）・止める（`nem.cancelGenerate`・`C-g`）・待ち（`nem.setTimeout`）。足りない物は、ツールの結果の規則の補助（§9 の 4）と、`ai-status` の `running` の与え方。

### 3.2 ほかの章への影響

| 章 | 変更 |
|---|---|
| js-api.md | §3.11 に `generate`・`cancelGenerate` を足す（この文書の §2）。§1.3 の入口に 7 つめ。§4 の表に 2 行（`generate(request)` ＝ Promise・誤りは**棄却**／`cancelGenerate(tag)` ＝ number・例外）。「37 個」（§3.0・§4・§7.7）を 39 個に。§1.2 の「`fetch` は無い」は**そのまま**（足さない） |
| ai.md | §4 の前か §5 の後に「`nem.generate`（JS から 1 回呼ぶ）」の節を足し、js-api §3.11 へ相互参照。提供元ごとの形は §5.3 の表を使い回すと書く。§2.4 に「鍵は JS に出ない。`nem.generate` を通しても」と 1 行 |
| options-modes.md・generated/options.md | 設定項目 `js-generate`（§5）を 1 つ（機械出力が変わる） |
| remote-mcp.md | 変更なし（`nem.generate` は関数でコマンドではない。readCommands・neverCommands は変わらない。§5 の ④） |
| commands.md・generated/registry.json | 変更なし |
| conformance.md | §2 の「実行器が守ること」に偽の提供元の差し替え（§7）。台本は `25-js-generate`（§7） |

## 4. 提供元ごとの要求の例（本体が作る物）

統一の形の `messages` を 2 往復分（`user` → `assistant`＋`toolCalls` → `tool` → 次の要求）で書いたとき、本体が提供元へ送る形（`tools` は `pwd` 1 つ）:

```json
// ollama: POST <host>/api/chat
{"model":"…","stream":false,"messages":[
  {"role":"system","content":"…"},
  {"role":"user","content":"pwd を教えて"},
  {"role":"assistant","content":"","tool_calls":[{"function":{"name":"pwd","arguments":{}}}]},
  {"role":"tool","content":"/Users/you/work","tool_name":"pwd"}],
 "tools":[{"type":"function","function":{"name":"pwd","description":"…","parameters":{"type":"object","properties":{}}}}]}

// anthropic: POST /v1/messages（x-api-key・anthropic-version。anthropic-beta・fallbacks は付けない）
{"model":"…","max_tokens":16000,"system":"…","messages":[
  {"role":"user","content":"pwd を教えて"},
  {"role":"assistant","content":[{"type":"tool_use","id":"toolu_1","name":"pwd","input":{}}]},
  {"role":"user","content":[{"type":"tool_result","tool_use_id":"toolu_1","content":"/Users/you/work","is_error":false}]}],
 "tools":[{"name":"pwd","description":"…","input_schema":{"type":"object","properties":{}}}]}
```

openai・grok は ai.md §5.3 の形（`tool_calls[].function.arguments` は JSON の**文字列**、結果は `{"role":"tool","tool_call_id","content"}`）。

## 5. 安全・プライバシー（利用者の判断は J-1 で決定済み）

### 5.1 何が新しく増えるのか（今の基線）

JS（パッケージ）は**すでに** `nem.call("shell-command", {…})` で外へ何でも送れる（`curl` など。同梱の AI の組も `shell-command` を持つ）。`nem.call("llm")`・`nem.call("ai")` で、選んでいる提供元へ領域・作業を送ることもできる。したがって `nem.generate` が増やす物は**新しい持ち出しの道ではなく**、次の 3 つである:

1. **保管してある API キーを JS が「使える」ようになる**（読めないままで）。他人が書いたパッケージ・AI が書いた JS が、利用者の課金で勝手に回せる。
2. **静かに・何度でも・構造化して**送れる（`llm` は領域が要り、`ai` は `*AI*` に経過が出る。`nem.generate` は何も出さずに送れる）。
3. **ローカルだけで動かしているつもりの AI（ollama の gemma4 など）から、JS を通してクラウドの提供元へ送れる**（`eval-expression`・`load-file` が `ai` の既定の組のツールにあるため）。

### 5.2 経路ごとの整理

| 経路 | `nem.generate` を撃てるのは | 既定で |
|---|---|---|
| 利用者の `init.js`・`load-file`・同梱の JS | 利用者が書いた・読んだ物 | 届く（利用者自身のパッケージ） |
| `M-x ai` の AI（組のツールの `eval-expression`・`load-file`） | モデルが書いた JS | 届く。ただし `shell-command` も持つので、新しい道ではない |
| 外のエージェント（MCP・ソケット） | `eval-expression`・`load-file`・JS のコマンドの `call-command` | **既定では届かない**: readCommands の 26 個（remote-mcp.md §2.4）にこれらは無く、`remote-allow-write` が `t` のときだけ届く。許せば `shell-command` も届くので、同じ |
| `nem-agent`（画面なし） | `ai` を走らせるので、組のツールの `eval-expression`・`load-file` 経由で届く（`init.js` は読まない・同梱の JS に `nem.generate` を呼ぶ物は無い） | 届く（`M-x ai` の行と同じ扱い） |

### 5.3 対策案の比べ

| 案 | 効き | 手間・害 |
|---|---|---|
| ① 送るたびに必ず利用者に見せる | 静かさ（2）を消す。気づける | 小さい。エコーは 1 つで上書きされるので**記録も要る** |
| ② 設定項目 `js-generate`（boolean） | 行儀のよいパッケージには効く（切れる・課金を止められる）。**JS 自身も AI も `nem.setOption`・`set-option` で入れ直せる**（js-api §3.3 に守られた項目は無い）ので、**悪意のある JS・AI への守りにはならない** | 既定オフにすると、依頼の目的（JS でハーネス）が既定で動かない。`shell-command` でも同じ送信ができるので、いずれにしても境界ではない |
| ③ 鍵を設定した提供元だけ | 自然に満たされる（鍵が要る提供元は鍵が無ければ誤り。ollama・apple は鍵が要らない） | 追加の仕組みは不要 |
| ④ リモートの経路を別に切る | 既に切れている（上の表）。`remote-allow-write` の一括の許可に従う | 追加は不要 |
| ⑤ ツールの結果の中身 | LLM に返す内容の責任は**ハーネスの書き手**にある（プロンプトに混ざった指示〈間接の命令〉で、モデルが別のツールを呼ばせようとしても、**実行するかを決めるのは JS**） | 書き手向けの注意として書く（§5.5） |

### 5.4 推奨（必須にしたい規則）

1. **送るたびに、エコー領域に出す（必須）**: `generate: <表示名> に送信（<N> 文字）`。`<N>` は、`system` と全メッセージの `content` の **Unicode のコードポイントの数の合計**（ツール定義・`arguments` は数えない。両版で同じ数になるように）。ollama でモデルを補うときは、補った後の表示名で、本体の送信の直前に出す。エコーは 1 つしか出ないので、台本・利用者には「最後に送ったもの」しか見えない。
2. **記録（推奨）**: 読み取り専用のバッファ `*Generate*` に 1 件 1 行で追記する。形（案）: `HH:mm:ss <表示名> 送信 <N> 文字 [tag=<tag>]` の行と、終わりの行 `HH:mm:ss <表示名> 完了 in=<入力トークン> out=<出力トークン>`／`失敗: <文言>`／`取り消し`。作るのは最初の送信のとき（`*Messages*` が無い・§1.4 の現状の穴を、この件だけ埋める）。画面に出す必須の書式は決めない（`*AI*` の見出しと終わりの行のような台本の比べ合いは要らない）。
3. **設定項目 `js-generate`**（boolean・組 `ai`・**既定 `t`**）。`nil` なら `nem.generate` はすべて棄却（§2.5）。`M-x customize`・`init.js`・`set-option` で変えられる。**宣言はコア**（AD-5 界面 1。同梱の JS が宣言すると、`init.js` が読まれる前の同梱の JS が撃つ瞬間に無い）。
4. **鍵の保管・探す順・見せないことは ai.md §2 のまま**（ai.md §2.4 へ 1 行）。ollama の接続先が `localhost` 以外（`llm.ollama.host` が別のホスト）なら、表示名は同じでも送信先は外になる。記録に接続先のホスト名だけ（利用者名・合言葉・`?` 以降は伏せる）を足す（推奨）。
5. ツールの `tools` に渡す名前の `neverCommands` は外す（§2.3）。ただし**JS が `nem.call` で何を実行するかは JS の責任**（`nem.call` は `neverCommands` に当たらない現状のまま。remote-mcp.md §2.4 は外の口の規則）。

### 5.5 書き手への注意（js-api.md に 1 段落）

- モデルは**渡していない名前**のツールも返す。`nem.call` する前に、**許した名前の一覧に入っているか**を必ず確かめる（例 1）。ai.md §5.4 が本体のエージェントでやっていること（never・組に無い名前を `ERROR:` で返す・結果の 8000 文字の切り詰め・`null` は `ok`・真偽は `true`/`false`）は、JS では**書き手が書く**。
- ファイル・シェルの出力・Web の文などを `tool` の `content` に入れて返すと、その中の文がモデルへの指示として働く（間接の命令）。書き換え・シェルのコマンドをツールに渡す場合は、実行の前に確かめを入れる（今の JS にミニバッファで尋ねる関数が無い〈js-api §4 の「まだ無いもの」〉ので、`nem.runCommand` で利用者に尋ねる・読み取りのコマンドだけに限る、などを書き手が選ぶ）。
- `nem.call("sleep-for")` は JS を**止めて**主ループを回す（登録簿の本体は同期。remote-mcp.md §2.5）。ハーネスの待ちは `await new Promise(r => nem.setTimeout(r, ms))`。

### 5.6 利用者の判断（J-1。決定済み）

**J-1: `js-generate` の既定を「オン」にするか「オフ」にするか。決定: 「オン」＋送信の表示（5.4 の 1・2）（利用者 2026-12-02）。** この設定は**行儀のよいパッケージにだけ効く切り口**で、守りの境界ではない（JS・AI が自分で入れ直せる）。
- オンの理由: ① `shell-command` で同じ送信がすでにできるので、オフにしても境界にならない ② 利用者の目的（JS でハーネス）が既定で動く ③ 鍵を設定していない提供元は動かない（鍵が無ければ誤り）④ 外のエージェントは `remote-allow-write` の一括の許可で別に守られている。
- オフにする場合の費用と得: 使う人が 1 度 `M-x set-option js-generate t`（か `init.js` の 1 行）を足す。誤りの文がその方法を言う。得られるのは、行儀のよいパッケージによる「課金の不意打ち」と「ローカルだけのつもりのモデルからの持ち出し」の抑えだけ（JS・AI が `set-option` で入れ直せるので、守りにはならない）。**守りにするなら、JS・AI から変えられない項目の仕組み（宣言で `protected` にして `nem.setOption`・`set-option` の呼び元が JS・AI のときは拒む、など）が要る**。今は無く、この仕様の外（§9 の 13）。
- **将来 `shell-command` の JS からの呼び出しに許可の仕組みが入るなら、`nem.generate` も同じ許可に入れる**（今の基線が動いたとき、この規則を見直す）。

## 6. 使い方の例（仕様の API だけで書ける。実行は未確認・読んで整合を確かめた）

使っている物: `nem.generate`・`nem.cancelGenerate`（新規）／`nem.call`・`nem.defineCommand`・`nem.setBufferText`・`nem.setTimeout`・`nem.clearTimeout`・`nem.message`（既存）／`async`/`await`・`Promise`・`for…of`・`const`/`let`（js-api §1.1 の下限の表にある）。全体を即時関数で包んである（`load-file` で読み直しても `SyntaxError` にならない・§8.4）。

### 例 1: ツールのループのハーネス（手数の上限・取り消し・ツールの誤りの返し方）

```js
(function () {
  const TAG = "my-agent";
  const TOOLS = ["pwd", "buffer-list", "buffer-lines", "search-lines", "grep"];   // 読むだけに絞る
  const SYSTEM = "You are an agent inside the nem editor. Look with the tools, then answer in one short paragraph.";
  let running = false;

  function resultText(v) {                       // ai.md §5.4 と同じ規則（nem-mcp の text）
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

- 呼び方: `M-x my-agent`、または `nem.call("my-agent", {args: {task: "…"}})`（js-api §3.2 の `args` で包む形）。止め方: `M-x my-agent-stop`・`C-g`。
- 読んで確かめた対応: `await nem.generate` の続きは入口の中でマイクロタスクとして走る（§2.6）／`nem.call` の例外は `e.message` に文言がある（js-api §3.2・`Error` の `message`）／`tool` の `name`・`toolCallId` は `r.toolCalls` の要素から取る（§2.2）／棄却は `e.cancelled`（§2.5）。コマンドは Promise を返すので待たずに null を返し、失敗は `.then` の 2 つ目で受けている（受けなければ `JS error（async）: …`）。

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
- `nem.setTimeout` は返した番号（js-api §3.8）。`load-file` は生成もタイマーも止める（§2.5）。

## 7. 確かめ方（台本 `25-js-generate` の案）

**番号**: nem.mac の `docs/spec/conformance/` は 01〜23 まで（72bc637）。24 は追跡表 S-20 の `24-js-engine` の案が使うので、**`25-js-generate`**（S-20 が採られなくても欠番のまま。番号を詰めない）。

### 7.1 台本が要るもの（実行器への追加・conformance.md §2 に書く）

今の台本の段は同期で、`eval-expression` は Promise を `[object Promise]` と返すので、そのままでは通信を伴う動きを確かめられない。次の 2 点を足す案:

1. **偽の提供元の差し込み**（`setup` に鍵 `"llm"` があるときだけ）: 実行器が LLM の送り口を**差し替え**、本物の通信・鍵の保管庫・環境変数に**触れない**。台本が `replies`（提供元ごとの応答の本文〈提供元の形の JSON〉の列）を渡す。送り口は、受けた要求（URL のパスと本体）を覚え、台本の段 `{"llm-request": <番号>}` で JSON として読める（`expect` はキー順を問わず比べる。conformance.md §2 の規則）。鍵の要る提供元は、差し替え中は「`test-key` が設定済み」とみなす。`{"hold": true}` の応答は**返さない**（取り消し・上限の確かめ用）。
   - nem.win は `NEM_TEST_AI_ENDPOINT` と `docs/spec-audit/ck/fake_ollama.py`（127.0.0.1 で台本の返事を順に返す偽の ollama）を持つ。これは**別のプロセスと環境変数**に頼るので、共通の台本にはしない（実行器の隔離の規則〈環境変数を消す〉とも合わない）。nem.mac は同じ目的で `AIAgent.transport`（HTTP の代わりの送り口）を持つ。これを `LLMClient` 側にも置けば足りる、という選択肢。
2. **待つ手段**: 新しい段は足さず、**既存の `{"call": "sleep-for", "args": {"seconds": 1}}`** を使う。必須の追加: 登録簿の本体の `sleep-for`（js-api §3.2 の後・remote-mcp.md §2.5 の参考の段）は、待つあいだに**生成の完了も主ループで届ける**（Mac は `RunLoop.main.run` が届ける。Win は `sleep-for` の本体が今タイマーしか回さないので足す）。

### 7.2 台本に入れるもの（データだけ）

- **送る前の検査**（偽の提供元なし。棄却はマイクロタスクで済むので、`eval-expression` の戻りで次の段から見える）: `{"call":"eval-expression","args":{"code":"globalThis.g1='';nem.generate({}).catch(function(e){g1=e.message});'started'"},"expect":"started"}` の次に `g1` を読む段。文言は §2.5 の「検査の順」の列挙どおり: `generate: 引数 messages が要ります`・`generate: 知らない引数 foo`・`generate: 引数 maxTokens は integer です（"x"）`・`generate: messages が空です`・`generate: messages[0] role は user・assistant・tool のどれかです`・`generate: messages の最後は assistant にできません`・`nope: 知らない提供元`・`js-generate` を `nil` にしたときの文・`cancelGenerate: tag が要ります`（`nem.cancelGenerate()` と `ne.cancelGenerate()` の例外。別名も同じ）。`toolCalls[].arguments` の小数 `1.5` を含む `assistant` は引数の誤りにならない（§2.1 の例外）。
  - `generate: 引数 messages が要ります`・`generate: 知らない引数 foo`・`generate: 引数 maxTokens は integer です（"x"）`・`generate: messages が空です`・`generate: messages の最後は assistant にできません`・`知らない提供元`（`nope: 知らない提供元`）・`js-generate` を `nil` にしたときの文・`cancelGenerate: tag が要ります`（`nem.cancelGenerate()` の例外）。
  - `toolCalls[].arguments` の小数 `1.5` を含む `assistant` を入れても引数の誤りにならない（§2.1 の例外）。
- **偽の ollama**（1 台本の中で。要求の番号は偽の送り口が受けた順の 0 始まり、`call_<n>_<i>` の `n` は応答の通し番号）: ① **ツール呼び出しの応答**（要求 0・`tools` に `pwd`）→ `toolCalls[0].id` が `call_1_0`・`stopReason: "tool_use"`・`text` が空でも解決する。② それを `tool` の発言で戻した 2 回目（要求 1）が §4 の ollama の形（`tool_name`・`tool_calls[].function.arguments` がオブジェクト・id を送らない）で、応答は文章だけ → `text`・`toolCalls: []`・`stopReason: "end"`・`provider`・`model`・`usage` の型。③ `tools: ["pwd", "llm-set-api-key", "no-such"]`（要求 2）の `tools` に **`pwd` だけ**が入る（never と無い名前が落ちる）。④ **送信のエコー**: JS のコマンド（`defineCommand` で `nem.generate` を撃って Promise を返すだけ）を `{"call":"call-command",…}` で呼び、直後の `current-message` が `generate: ollama:<モデル> に送信（<N> 文字）`（`<N>` を手で数えて一致。`eval-expression` は自分の結果をエコーに出して上書きするので使わない。呼び出しの中でエコーが出る必須〈§2.6〉に頼る）。
- **偽の anthropic**: 連続する 2 つの `tool` が **1 つの** `user` 発言（`tool_result` が 2 つ）にまとまる／`max_tokens` が 16000（省略時）／`anthropic-beta`・`fallbacks` が無い／`stop_reason: "max_tokens"` → `"max_tokens"`／`stop_reason: "refusal"` → `応答が拒否されました …` で棄却。
- **偽の openai**: 応答の `arguments` の JSON の文字列が `arguments` のオブジェクトになる（読めない文字列は `{}`）／要求の `tool_calls[].function.arguments` が**文字列**。
- **取り消し・上限**: `{"hold": true}` を 4 件走らせ、5 件目が `同時に走らせられる生成は 4 件までです`（上限の**数そのものは推奨**なので、台本は「上限を超えた件が棄却される」まで。数を入れるなら 4 を必須にする必要がある〈未決 §9 の 1〉）。`nem.cancelGenerate("t")` の戻り値が走っている件数・棄却の `e.cancelled === true`・同じ tag をもう一度止めると 0。`load-file` が走っている生成を止める。
- **鍵の非漏洩**: 偽の鍵 `test-key` が、棄却した `Error` の文・`current-message`・応答のどれにも含まれない。

台本に**入れない**もの: 本物の鍵・本物の通信、`*Generate*` の書式（推奨で台本の対象にしない）、`usage` の値（偽の応答次第なので `usage` の**型**だけ）、ストリーミング。

## 8. 実装の足がかり（読んだだけ・足しどころ）

### 8.1 nem.mac（Swift）— 大きさ: **中**

- **要求の組み立てと応答の読み取りを、状態を持たない形にして使い回す。** `Sources/NemAssist/Agent.swift` の `AIAgent.request()`・`toolSchemas()`・`handle()`・`runCalls()` は、提供元ごとのツールの形（ai.md §5.3）を会話の履歴ごと `AIAgent` の中に持っている。これを `LLMClient`（`LLM.swift`）の側へ「統一の `messages` → 提供元の `URLRequest`」と「提供元の JSON → `{text, toolCalls, stopReason, usage}`」に切り出し、`AIAgent` も同じ関数を呼ぶようにする（動きは変えない。`nem-selftest` が守りになる（台本の 17・18 は外の口と JS の API の台本で、`AIAgent` の要求の形は見ていない））。`LLMClient.complete` は単発の `system`＋`prompt` 専用なので、**拡張するより別の入口（`generate`）を足す**ほうが安全。
- **JS の口**: `Sources/NemScript/Scripting.swift` の `fn("setTimeout", …)`（l.425 付近）と同じ形で `fn("generate", …)`・`fn("cancelGenerate", …)` を足す。Promise は `JSValue(newPromiseIn: context, fromExecutor:)`（`JavaScriptCore` の Promise を作る API。**この呼び出しの名前と使える版は nem.mac で確かめる**）で作り、`resolve`・`reject` を `JSManagedValue` で持つ。完了は main キューで `resolve.call(withArguments:)`。JavaScriptCore は API の呼び出しが戻るときにマイクロタスクを流す（js-api §1.3 の実測）ので、§2.6 の ① は自然に満たされる。解決の後に `editor.redisplayHandler?()`（`setTimeout` のコールバックと同じ描き直し）。
- 取り消しは `URLSessionDataTask.cancel()`（`LLMClient.send` が task を返すようにする。今は `.resume()` して捨てている）。キャンセルの誤り（`NSURLErrorCancelled`）は `取り消されました` に読み替える。tag → 走っている生成の表と、同時の数。`C-g`（`keyboard-quit`）と `load-file`（`loadFileHandler` でタイマーを止める所）から全部を取り消す。
- 設定項目 `js-generate` を `Options.swift` の既定の登録に足す。`nem-spec` の出力（`generated/options.md`・`registry.json`）が 1 件増える。
- apple は `Assistant.respond`（単発）をそのまま使う。

### 8.2 nem.win（C++）— 大きさ: **中**

- **すでにある物**: `src/features/ai/LLM.cpp`・`LLM.h` に、提供元ごとの `buildAgentBody`・`parseAgentResponse`・`toolDefinition`・`toolResultMessage`・`anthropicToolResultsMessage`（ai.md §5.3）と非同期の `LLMClient::agentRequest`・`Http::sendAsync`（完了は主スレッド）がある。ただしこれらは**提供元の形のままの履歴**を持つ前提なので、**統一の `messages` → 提供元の形**と**応答 → `{text, toolCalls, stopReason, usage}`** の変換層を足す（この文書の §2.2・§2.4 の表）。取り消しのために **1 件ごとに `ai::Http` を 1 つ持つ**（`cancelAll()` が「その 1 件だけ」を止める。`M-x ai` の `agentHttp_` と別。`Http::Impl` は mutex と handle の表だけで軽い）。
- **JS の口**（`js/worker.js`・`src/core/JsPort.cpp`）: JS は WebView2 の worker で走り、`nem.*` は**同期の往復**（`Atomics.wait`。worker が止まって中核の答えを待つ）で中核を呼ぶ。`nem.generate` は**待たない**作りにする: worker の `nem.generate` は `new Promise` を作り、`inv("generate", [request, fnTag(完了のコールバック)])` で中核に**登録だけ**して即座に戻る（`setTimeout` が `inv("setTimeout", [fnTag(fn), ms])` で登録するのと同じ形）。引数の誤りは中核の答え `E` を受けてその場で `reject`。応答は中核が `JsPort::enter`（タイマーの `runDueTimers` が入口を呼ぶ形。`EntryCall`・`Entry::Timer` の隣に完了の入口を足す）で `[ok, payload]` を渡して worker の関数を呼び、`resolve`/`reject` する。`hop`（MessageChannel の 1 手）でマイクロタスクを流し切った後に `T` を返す既存の流れが §2.6 の ① を満たす。
  - **30 秒の上限**（`kReplyTimeout`・`JsPort.cpp` l.22）は「入口 1 回の worker の返事待ち」で、生成の待ち（`Http::sendAsync` の非同期）は数えない。したがって §2.6 の「数えない」が自然に成り立つ。**realm を作り直したとき**（#17 の直しで呼ぶ `JsPort::resetRealm`・WebView2 が落ちたとき）は、走っている生成の HTTP を止めて**完了を捨てる**（関数の番号が古い realm の物。棄却もできない。**固有**）。
  - 結果の JSON は worker で `JSON.parse` するので、`arguments` の小数は自然にそのまま通る（Win は §2.1 の例外が自然に満たされる。Mac は `Value`〈整数だけ〉を通さず JSON から直に JS の値を作る）。
- **取り消し**: `C-g` は `AiCommands.cpp` の `keyboard-quit` の包み（`kq->body`）に生成の取り消しを足す。`load-file` の「全タイマーを止める」所に同じく。
- **記録・エコー**: `Editor::message`（エコー）と、読み取り専用のバッファ `*Generate*` への追記。設定項目 `js-generate` の宣言はコア（`Registry.cpp` の既定の一覧）。
- **確かめ**: 台本の偽の提供元は `Http::transport`（「検査用: 実際には送らず、この関数で応答を作る」）を `Conformance.cpp` が差し込めば足りる（別プロセス・環境変数が要らない）。

### 8.3 最初の版（v1）で入れる範囲／後回し

| v1 に入れる | 後回し（互換を壊さず足せる） |
|---|---|
| 統一の `messages`（文字列の `content` だけ）・`tools`（コマンド名）・`maxTokens`・`tag` | ストリーミング（`onText` のようなコールバック。nem.win の `LLMClient::complete` には差分の経路があるが、Mac は全体を受けるだけ・ai.md §1.1） |
| ollama・anthropic・openai・grok（ツールも）、gemini（文章だけ）、apple（1 回きり） | gemini のツール（ai.md §8 の未決） |
| 取り消し（tag・`C-g`・`load-file`）・同時の上限・送信の表示と記録・`js-generate` | 画像・ブロックの `content`・温度などの調整・`stop` 語・`usage` の費用の換算 |
| `usage`（返れば） | 思考のブロックなど提供元固有の物を履歴に戻す口（`providerData`。v1 は思考を有効にしないので戻す物が無い） |
| | ツール定義を JS が直に書く形（`{name, description, input_schema}`）、結果の規則の補助関数 |

## 9. 判断した点（決定。J-1・J-2 は利用者、ほかは推奨のとおり）

**利用者の判断**

- **J-1** `js-generate` の既定: **オン**（＋送信の表示と記録）。理由は §5.6。**決定（利用者 2026-12-02「デフォルトONでよいです。実装してください」）。**
- **J-2**（小）取り消しの形: **tag ＋ `nem.cancelGenerate(tag)`**（§2.5 の A）。推奨を採るのに支障は無いので、覆したいときだけ。**決定: 推奨のまま（A）。**

**仕様の細部（推奨のとおり決定。nem.win に実装済み。§11）**

1. 同時の上限の数を**必須**にするか（推奨: 4 を必須にして台本に入れる。上限が違うと台本の合否が分かれるが、数を揃えるほうがパッケージの移植が楽）。この文書は §2.6 で「推奨 4」と書いた。
2. `*Generate*`（記録）を必須の書式にするか（推奨: **しない**。台本に入れる必須はエコーの文言だけ）。
3. `tools` にコマンド名でなく定義（`{name, description, input_schema}`）を渡せるか（推奨: v1 は無し。`nem.defineCommand` で足りる。必要になったら、鍵の型を文字列／オブジェクトで見分けて足す）。
4. ツールの結果の規則（ai.md §5.4 の `ERROR:`・8000 文字・`ok`）を JS の補助関数にするか（推奨: v1 は出さない。例 1 の 10 行で足りる。書き手が増えてから）。
5. `sleep-for` の最中に生成が解決してよいか（推奨: **してよい。タイマーと同じ扱い**〈§2.6〉。Mac は `RunLoop.main.run` が完了のブロックを実行し、Win は `sleep-for` の本体が生成の完了も回す〈§7.1 の 2〉）。入れ子で続きが走る点は書き手が避ける〈§5.5〉。
6. `C-g` が生成の合間に押された場合の扱い（推奨: v1 は「何もしない」で、§2.5 の限界として書く。起きて困る実例が出たら票にする）。
7. anthropic の `fallbacks`: `generate` は `ai` の形（付けない）に揃えた。単発の `llm` との差は ai.md §8 の未決のまま。
8. ollama でモデルが空のとき: `llm` の規則（`/api/tags` の最初）に従った（`ai` は始める前に誤り）。`response.model` で実際が分かる。
9. ollama の `-cloud` のモデル（`gemma4:31b-cloud` など、ローカルの ollama が外へ回す物）は「ローカル」ではないが、通信の宛先は loopback なので本体からは区別しない（利用者の ollama の選択）。表示名にモデル名が出る。
10. 要求の大きさの上限（本体の件数）: 設けない。送信の表示の `<N> 文字`で利用者が気づける。
11. 解決の続きで走る JS が 30 秒を超える問題（nem.win #17）はこの仕様の外。
13. `js-generate` を JS・AI から変えられなくする仕組み（`protected` な設定項目）を足すか（推奨: **この仕様の外**。`shell-command` の許可と同じ議論になるので、そちらが決まるときに一緒に決める。§5.6）。

## 10. 記録（根拠にした仕様と実装）

仕様（nem.mac 72bc637）: [js-api](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/js-api.md)（§1.2 グローバル・§1.3 マイクロタスク・§2.2 誤りの伝わり方・§3.0.1 値の変換・§3.2 `nem.call`・§3.8 タイマー・§3.9 AI の組・§4 一覧・§8.4 読み直し）・[ai](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md)（§1 提供元・§1.2 要求・§2.4 秘密・§4.1 `llm`・§5 `ai`・§5.3 提供元ごとの形・§5.4 ツールの実行・§8 未決）・[remote-mcp](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/remote-mcp.md)（§2.4 許可・§2.5 `sleep-for`）・[conformance](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/conformance.md)（§2 台本）・[architecture](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/architecture.md)（AD-5・AD-6）。
実装を読んだ場所: nem.mac の `Sources/NemAssist/LLM.swift`・`Agent.swift`・`Assistant.swift`、`Sources/NemScript/Scripting.swift`、`Sources/NemCore/PartialEdit.swift`（`sleep-for`）。nem.win の `src/features/ai/LLM.{h,cpp}`・`Http.h`・`AiCommands.cpp`、`js/worker.js`・`js/relay.js`、`src/core/JsPort.cpp`。

## 11. 実装の記録（nem.win 0.1.6・2026-12-02）

**作った範囲**: v1（§8.3 の「入れる」）全部。ストリーミング・画像・温度・gemini のツール・ツール定義を JS が直に書く形は作っていない。確かめは `scripts/generate-test.ps1`（偽の提供元 `tests/generate/fake/fake_provider.py`＋台本 `tests/generate/25-js-generate.json`・`25b-js-generate-nokey.json`＋要求の形の検査 `check_requests.py`）と、画面の外の窓の撮影（`tests/generate/capture.ps1`）。本物のモデル（ollama の `gemma4:31b-cloud`）では §6 の例の形のハーネス（許可リストは `buffer-lines`・`insert`・`replace-text`・`switch-to-buffer`）で 3 往復し、読んでから置き換えるところまで動いた。**鍵の要る提供元（anthropic・openai・grok・gemini）は偽の応答でだけ確かめた**（本物は未確認。`maxTokens` の欄の名前も本物では未確認）。

**§9 の推奨のとおり決めた物**（決定。仕様の版に入れるときの出発点）:

- 1（上限の数）: 4 を実装。台本は「5 件目が棄却される」と、その文言まで見ている（数を必須にするかは nem.mac と相談）。
- 2: `*Generate*` の書式は必須にしない。実装の形は `HH:mm:ss <表示名> 送信 <N> 文字 [tag=…]`／`完了 in=<n> out=<n>`／`失敗: <文言>`／`取り消し`。外へ出る ollama（`llm.ollama.host` が localhost 以外）だけ送信の行に ` 宛先=<ホスト名>` を足す。
- 3・4: v1 は無し（推奨どおり）。
- 5: `sleep-for` の最中にも完了が届く（`sleep-for` の本体が完了の列を空にする。台本で、同じ `sleep-for` の間に切れる `nem.setTimeout` のコールバックの時点で既に届いていることを確かめた）。
- 6: `C-g` が生成の合間に押されたときは何もしない（限界として §2.5 のとおり）。
- 7・8・9・10・11・13: 推奨どおり。

**この文書に書いていなかったので、実装のときに決めた物**（nem.mac で実装するときは同じにする）:

- **`maxTokens` の欄**: ollama は `options.num_predict`、openai は `max_completion_tokens`、grok は `max_tokens`、gemini は `generationConfig.maxOutputTokens`、anthropic は `max_tokens`（省略時 16000）。
- **検査 1〜5 の置き場**: nem.win は JS の値（鍵の順・`undefined`・`Date` など）が見える包みの JS（`js/worker.js`）で済ませ、6 以降をコアが見る。見える結果（文言・順）は §2.5 のとおり。
- **鍵の扱い**: 値が `null` の鍵は、知らない鍵でも「渡さない」と同じ（誤りにしない）。
- **文言を足した所**: `tools` の要素が文字列でない → `generate: 引数 tools は string の array です（<JSON>）`（`tools` 自体が配列でないときは §2.5 の型の文言）。`toolCalls[].arguments` に JSON にできない値（関数・`Date`・非有限の数）→ `generate: messages[<i>].toolCalls[].arguments に JSON にできない値があります（<typeof>）`（数なら `…に JSON にできない数があります`）。`tool` の `toolCallId`・`name` は空文字も「要ります」の誤り。
- **表示名**: モデルが決まっていない（ollama の `/api/tags` の前・モデルが決まっていない誤り）ときは `<提供元>`（`anthropic:` のようにしない）。
- **apple**: Windows には端末内モデルが無いので、`messages` が user 1 つのときも `Siri: Apple Intelligence が使えません（…）`（`llm` の文と同じ）で棄却する。
- **取り消された Promise の `Error`**: `message` は `<表示名>: 取り消されました`・`cancelled === true`。棄却は入口の中でなく、完了の列を通して後で届く（`cancelGenerate` が入口の中から呼ばれても、その場で続きが走らない）。
- **応答の通し番号**（ollama の `call_<n>_<i>` の `n`）は、応答を読んだ回ごとに 1 つ進む（失敗した応答も数える）。
- **`usage`**: 提供元が入力・出力のどちらかを返したときだけ付ける（片方が無ければ 0）。
- **JS の個数**: `nem` の関数は 39 個（`scripts/spec-tests/jsapi.js` も 39 に直した）。

**現実のコードと合わなかった所**: §7.1 の `{"llm-request": n}` の段・偽の提供元の差し込み（`Http::transport`）は使わず、nem.win の既存の `NEM_TEST_AI_ENDPOINT`（127.0.0.1 だけ）と別プロセスの偽の提供元で通した（共通の台本にはしない、という §7.1 の注の側）。台本の実行器には nem.win だけの追加として `setup.llmKeys`（試験の形のときだけ、メモリ上の鍵を入れる）を足した。

