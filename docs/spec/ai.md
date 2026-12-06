# AI（LLM の呼び出し・M-x llm・M-x ai・AI の組）

この章は、nem が LLM を**直接**呼ぶ部分（AD-6 の道 ①）を定める。外のエージェントが nem を操作する道 ② は remote-mcp.md、端末の中のエージェント（道 ③）は端末の章。

**状態の置き場**: 利用者ごとの設定・状態を置くディレクトリ。具体の場所は実装が決める（OS 差分）。

- 方針（確定）: LLM API にはネイティブ対応する（Ollama・Anthropic・OpenAI・Gemini・Grok ＋ 端末内モデル）。**外部 SDK は使わず HTTP を直接呼ぶ**。API キーは資格情報の保管庫に置く。
- AD-6: `M-x ai` は汎用・手軽なハーネスにとどめ、本格的なコーディングエージェントには育てない（計画・記憶・長い作業の管理などは足さない）。
- AD-5: プロンプトの雛形・ツールの選び方は JS（AI の組 = preset）。HTTP・秘密・往復の本体はネイティブ。

規範の強さ: **必須**／**推奨**／**固有**。コマンドの引数・戻り値の表は generated/commands.md を参照（ここでは振る舞いを書く）。

---

## 1. 提供元（provider）


**必須**: 提供元の名前は次の 6 つ（小文字）。設定・引数・資格情報の保管庫のアカウント名・表示に同じ名前を使う。

`apple` ・ `ollama` ・ `anthropic` ・ `openai` ・ `gemini` ・ `grok`

`apple` は端末内モデルの提供元の識別子である（共通仕様の語彙。設定値・引数・補完候補に現れる名前で、OS の名前を指すものではない。実際の中身は OS 差分）。

**別名（必須・2026-12-03 決定。追跡表 S-14）**: `apple` の別名として `local-os`（端末内の、OS が提供するモデル）も受け取り、同じ提供元として扱う。
- 受け取る所: 提供元の名前を読むすべての入口（引数 `provider`〈`llm`・`ai`〉・`llm-select-provider` の引数・設定ファイル `llm.json` の `provider`）。
- **入力のときだけ**の別名である。表示・補完候補・状態の置き場への書き戻し・資格情報のアカウント名・登録簿に載る値は、常に正規名 `apple`（上の 6 つが唯一の正規名）。
- 別名は `local-os` だけ。ほかの未知の名前は今までどおり誤り（例: `M-x ai` の `提供元が読めません: <名前>`。文言の名前は入力のまま）。

（補完候補の並びもこの順）

### 1.1 一覧

| 提供元 | 生成の端点 | 認証 | 既定モデル | モデル一覧 | ストリーミング | `M-x ai` |
|---|---|---|---|---|---|---|
| apple | （HTTP なし。端末内モデル） | なし | `system` | 常に `["system"]` | なし | 未実装 |
| ollama | `POST <host>/api/chat` | なし | `gemma4:31b-cloud` | `GET <host>/api/tags` | なし（`"stream": false`） | 対応 |
| anthropic | `POST https://api.anthropic.com/v1/messages` | `x-api-key: <key>`、`anthropic-version: 2026-10-21` | `claude-opus-5-5` | `GET https://api.anthropic.com/v1/models` | なし | 対応 |
| openai | `POST https://api.openai.com/v1/chat/completions` | `Authorization: Bearer <key>` | `gpt-5` | `GET https://api.openai.com/v1/models` | なし | 対応 |
| gemini | `POST https://generativelanguage.googleapis.com/v1beta/models/<model>:generateContent` | `x-goog-api-key: <key>` | `gemini-2.5-pro` | `GET https://generativelanguage.googleapis.com/v1beta/models` | なし | 未実装 |
| grok | `POST https://api.x.ai/v1/chat/completions` | `Authorization: Bearer <key>` | `grok-4` | `GET https://api.x.ai/v1/models` | なし | 対応 |

- **必須**: 端点・認証の方式を揃える。
- **必須**（AD-5: モデルの使い分けは JS。2026-11-30）: 既定モデルはコアに書かない。同梱の `ai-presets.js` が設定項目 `llm-default-models`（object: 提供元の名前 → モデル名。組 `ai`）で宣言し、コアはそこから引く。上の表の「既定モデル」はその宣言の中身。利用者のモデルの指定（`llm.model.<提供元>`）が無いときに使う。載っていない提供元（利用者が値を差し替えて外した・同梱の JS を読んでいない）は空で、空のときの扱いは今の規則のまま（ollama は一覧の最初のモデル）。既知の問題: openai・gemini・grok の既定モデルは API キーで実測していない。
- **必須**: すべて非ストリーミング（応答の全体を受けてから使う）。ストリーミングは未実装。
- すべての要求に `Content-Type: application/json`、メソッドは生成が `POST`・一覧が `GET`。
- 要求の待ち時間: 600 秒（**推奨**）。
- gemini の `<model>` は URL のパスとして百分率符号化する。
- ollama の `<host>`: 設定 `llm.ollama.host` ＞ 環境変数 `OLLAMA_HOST`（`http` で始まらなければ `http://` を前に付ける）＞ `http://localhost:11434`（**必須**: この順）。

### 1.2 単発の問い合わせ（M-x llm が使う）の要求本体

system（指示）と user（本文）の 2 つを送る。

```json
// anthropic（ヘッダに加えて anthropic-beta: server-side-fallback-2026-07-01）
{"model": "claude-opus-5-5", "max_tokens": 16000, "system": "<指示>",
 "messages": [{"role": "user", "content": "<本文>"}], "fallbacks": "default"}

// openai・grok
{"model": "gpt-5", "messages": [{"role": "system", "content": "<指示>"}, {"role": "user", "content": "<本文>"}]}

// gemini
{"systemInstruction": {"parts": [{"text": "<指示>"}]},
 "contents": [{"role": "user", "parts": [{"text": "<本文>"}]}]}

// ollama
{"model": "gemma4:31b-cloud", "stream": false,
 "messages": [{"role": "system", "content": "<指示>"}, {"role": "user", "content": "<本文>"}]}
```

- anthropic だけ、拒否（`stop_reason: "refusal"`）のときサーバー側で別のモデルへ回す指定（`anthropic-beta: server-side-fallback-2026-07-01` と `"fallbacks": "default"`）を付ける（**推奨**）。それでも `stop_reason` が `refusal` なら誤り「応答が拒否されました <stop_details.explanation>」。

応答から本文を取る規則（**必須**）:

| 提供元 | 本文 |
|---|---|
| anthropic | `content[]` のうち `type == "text"` の `text` をつなげたもの |
| openai・grok | `choices[0].message.content` |
| gemini | `candidates[0].content.parts[]` の `text` をつなげたもの |
| ollama | `message.content` |

- 本文が無い・空なら誤り「応答に本文がありません」。本文は前後の空白・改行を取り除いて返す。

HTTP の誤り（**必須**: 文言を揃える。誤りの文言は commands.md §0）:

- 通信できない: `通信できません: <理由>`
- 状態が 2xx でない、または本体が JSON オブジェクトでない: `HTTP <状態>: <文>`。`<文>` は `error.message` ＞ `error`（文字列）＞ 本体の先頭 300 バイト。

その他の前処理（**必須**）:

- **必須**: ollama と apple 以外でモデル名が空（利用者の指定が無く、`llm-default-models` にも無い）なら、HTTP を送らずに誤り `モデルが決まっていません: <提供元>（M-x llm-set-model、または設定項目 llm-default-models）`（鍵の検査の後）。`M-x ai` は提供元を問わず、モデル名が空なら始める前に同じ誤り。
- 鍵の要る提供元（anthropic・openai・gemini・grok）で鍵が無ければ、HTTP を送らずに誤り `API キーが未設定です（M-x llm-set-api-key、または環境変数 <変数名を / でつないだもの>）`。
- ollama でモデル名が空なら、`/api/tags` の最初のモデルを使う。一覧が空なら `Ollama にモデルがありません（ollama pull で入れる）`。（`M-x ai` ではこの補いはしない）

### 1.3 モデル一覧の取り方

- 応答の `data` ＞ `models` の配列を取り、各要素の `id` ＞ `name` を並べる。`models/` で始まるもの（gemini）は前置きを取る。
- ollama は `/api/tags` の `models[].name`。
- apple は問い合わせずに `["system"]`。

### 1.4 apple（端末内モデル・M-x siri が渡す先）

- OS が標準で持つ**端末内の言語モデル**に、文章を渡して答えを受け取る（**固有**: 使える環境・呼び出しの方法は OS 差分）。指示（system）は端末内モデルの instructions として渡す。
- 使えないときは、使えない理由を誤り `<端末内モデルの名前> が使えません（<理由>）` で返す（文言の細部は実装が決める。**固有**）。
- コマンド `siri` は同梱の JS（§4.1）なので、どの実装にも同じ名前で在る。

---

## 2. API キーの保管


### 2.1 探す順（必須）

1. 資格情報の保管庫の、実装が決めるサービス名（名前空間）と `アカウント = 提供元の名前` の項目。
2. （実装ごとの旧名の引き継ぎ。OS 差分）
3. 環境変数:

| 提供元 | 環境変数（左から） |
|---|---|
| anthropic | `ANTHROPIC_API_KEY` |
| openai | `OPENAI_API_KEY` |
| gemini | `GEMINI_API_KEY`, `GOOGLE_API_KEY` |
| grok | `XAI_API_KEY` |
| apple・ollama | （鍵は要らない） |

空の値は無いものとみなす。

### 2.2 保存

- 種類: 汎用のパスワード項目
- サービス: 実装が決める名前（**固有**。OS 差分）
- アカウント: 提供元の名前（`anthropic` など）
- ラベル: `nem LLM API key (<提供元>)`
- 値: 鍵の UTF-8
- 保存は「同じサービス・アカウントの項目を消してから足す」。空の鍵を保存すると削除になる。

### 2.3 項目の名前（固有）

- **必須**: アカウントが提供元の名前であること・探す順（保管庫 → 環境変数）・環境変数の名前。
- **推奨**: サービス名は実装ごとに 1 つに揃える（platform.md §1・files-state.md §1.9 も同じ）。具体の名前と OS の保管庫の項目への対応は OS 差分。

### 2.4 秘密の扱い（必須）

- 鍵の値は画面・ログ・`*AI*`・メッセージに出さない。入力はミニバッファの秘密入力（伏せ字）で受ける。
- `llm-set-api-key` は外（ローカルの通信路・MCP）からも `M-x ai` のツールからも呼べない（remote-mcp.md の neverCommands。§5.4）。
- 鍵を設定項目（`custom.json`）や `llm.*` の設定に置かない。
- 鍵は JS に出ない。JS の `nem.generate`（js-api.md §3.11）を通しても、鍵を使った生成を頼めるだけで、鍵の値は応答・誤り・エコー・`*Generate*` に出ない（2026-12-02）。

---

## 3. 設定（llm.*）


LLM の選択は、エディタの設定項目（`set-option`・`custom.json`）ではなく、アプリの設定の保管（実装が決める。OS 差分）に置く。

| キー | 型 | 既定 | 意味 |
|---|---|---|---|
| `llm.provider` | 文字列 | `apple` | 選んでいる提供元。知らない値・無いときは `apple` |
| `llm.model.<提供元>` | 文字列 | 提供元の既定モデル（§1.1） | 提供元ごとのモデル。無ければ既定 |
| `llm.ollama.host` | 文字列 | （無し → §1.1 の順） | Ollama の URL |

- **必須**: キーの名前と意味。モデルは**提供元ごとに**覚える（提供元を切り替えても、それぞれのモデルが残る）。
- **固有**: 保管の場所と、旧名からの引き継ぎは実装が決める（OS 差分）。どの場所でも、キーの名前は上の表と同じにし、鍵は置かない。
- 設定項目（エディタ側。options.md にも載る）: `ai-max-steps`（integer・既定 40）・`ai-preset`（string・既定 `"default"`）。

---

## 4. コマンド


どのコマンドにも既定のキー割り当ては無い（M-x で呼ぶ）。

### 4.1 M-x llm・M-x siri — 領域を応答で置き換える


- **必須**（AD-5: 汎用の呼び出しはコア、派生は JS。2026-11-29 師匠「M-x siri のようなLLM呼び出しについて M-x ai のような一般呼び出しをコアで用意して、モデル派生をJSする」）:
  - コアのコマンドは `llm {provider?: string}` の 1 つだけ。`provider` を省く（null）と選んでいる提供元（`llm.provider`）に渡す。文字列なら、その名前の提供元に渡す（選んでいる提供元は変えない）。
  - `siri` は**同梱の JS**（`ai-presets.js`）が `nem.defineCommand("siri", …)` で定義する派生で、中身は `nem.call("llm", {provider: "apple"})` だけ。コアに `siri` を書かない（2026-11-30 にコアから JS へ移した）。利用者も同じ形で `nem.call("llm", {provider: "anthropic"})` のような派生を init.js に書ける。
  - 知らない提供元の名前: 手順 4 の後に誤り `<名前>: 知らない提供元`（バッファは変えない）。
- 手順（**必須**）:
  1. 領域が無い・空なら誤り `The mark is not set now, so there is no region`。
  2. 読み取り専用のバッファでは誤り `Buffer is read-only: <name>`（`llm` は書き換えるコマンドとして扱う。`siri` は中の `llm` で拒まれる）。
  3. 領域の文字列を本文、設定項目 `llm-instructions` の値を system として送る（**必須**: AD-5。指示はコアに書かず、同梱の `ai-presets.js` がこの設定項目〈string・組 `ai`〉を宣言する。利用者は customize・init.js で差し替えられる。apple には端末内モデルの instructions として渡す）。宣言の既定値:

     ```
     あなたはテキストエディタに組み込まれたアシスタントです。利用者が渡したテキストに応答してください。
     応答は、エディタ上でそのテキストと置き換えられます。前置き・説明・引用符を付けず、置き換える本文だけを返してください。
     ```

  4. 領域の両端を**目印（マーカー）**で持つ（待つあいだに編集されても追従する。終わりの目印は挿入で進む）。マークの活性を外し、`<表示名> に問い合わせ中…` と出す。**非同期**: 待つあいだもエディタは操作できる。
  5. 成功: 取り消しの区切り → 目印の範囲を消して応答を入れる → 取り消しの区切り（**必須**: 置き換えは 1 回の `undo` で戻る）。範囲の中にあったポイントは応答の末尾へ。`<表示名>: 置き換えました（C-/ で元に戻す）`。
  6. 失敗: 誤り `<表示名>: <理由>` を出す。バッファは変えない。
- 表示名（**推奨**）: apple → 端末内モデルの表示名（実装が決める）、ollama → `ollama:<model>`（モデルが空なら `ollama`）、その他 → `<提供元>:<model>`（例 `anthropic:claude-opus-5-5`）。
- LLM の口が組み込まれていない（コアだけで動かしている）ときは `未実装: llm`（`siri` から呼んでも同じ文言）。

### 4.2 M-x llm-select-provider

- 引数: `provider`（必須）・`model`（省略可）。戻り値: 表示名（文字列）。
- 対話: `LLM provider (default <今の提供元>): `（6 つの名前で補完・一致必須・履歴 `llm-provider`。空なら今のもの）→ 続けてモデルを尋ねる（§4.3 の尋ね方）。**モデルまで選び終えたときだけ切り替える**（途中の C-g では変えない）。
- 実行: `llm.provider` を変え、`llm.model.<provider>` に `model`（省略なら今のそのモデル）を書く。`LLM: <表示名>` と出す。鍵の要る提供元で鍵が無ければ `（API キー未設定: M-x llm-set-api-key）` を添える。
- 知らない提供元は誤り `知らない提供元: <name>`。

### 4.3 M-x llm-set-model

- 引数: `model`（必須）。戻り値: 表示名。
- 今の提供元のモデルを変える。前後の空白を取る。**空なら設定を消して既定モデルに戻す**。
- 対話: `<提供元> のモデルの一覧を取得中…` と出して一覧（§1.3）を取りに行き、`Model for <提供元>・<n> 件から TAB で (default <今のモデル>): ` で尋ねる（一覧で補完・一致は必須でない・履歴 `llm-model`）。空の答えは今のモデル。一覧を取れなければ `一覧を取れません（<理由>）。名前を打ってください` と出して、補完なしで尋ねる。一覧を待つあいだに別のミニバッファが開いていたら尋ねない。

### 4.4 M-x llm-list-models

- 今の提供元の一覧を取り、バッファ `*LLM Models*` に出して表示する。中身:

  ```
  # anthropic のモデル（M-x llm-set-model で選ぶ）
  claude-opus-5-5
  …
  ```

  バッファは未変更の扱い。`<n> 件` と出す。失敗は誤り `<提供元>: <理由>`。

### 4.5 M-x llm-set-api-key

- 対話専用（引数の宣言なし）。`API key for (default <今>): ` で提供元 → `API key for <提供元>（空で削除）: `（**秘密入力**）。鍵の要らない提供元なら `<提供元> に API キーは要りません`。
- 結果: `<提供元> の API キーを<保管庫の名前>に保存しました`／`…削除しました`／`<保管庫の名前>に保存できませんでした`（保管庫の呼び名は実装が決める。OS 差分）。

---

## 5. M-x ai — コマンドをツールにするエージェント


### 5.1 コマンド

| コマンド | 振る舞い |
|---|---|
| `ai {task, provider?, model?, preset?}` | エージェントを始める。戻り値 `true`。対話では `AI task: `（履歴 `ai`）で task だけ尋ねる |
| `ai-stop` | 走っているものを止める。無ければ誤り `走っている AI はありません` |
| `ai-status` | `{"running": false}`、または `{"running": <bool>, "steps": <int>, "provider": "<名前>", "model": "<名前>"}`（最後に始めたもの） |
| `C-g`（`keyboard-quit`） | 走っていれば止める（`ai-stop` と同じ） |

始めるときの検査（**必須**。この順）:

1. すでに走っていれば誤り `AI が走っています（M-x ai-stop で止める）`（同時に一つだけ）。
2. task が空白だけなら `やってほしいことが空です`。
3. `provider` が読めなければ `提供元が読めません: <name>`。省略なら `llm.provider`。
4. apple・gemini は `未実装: <提供元> のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）`。
5. 鍵の要る提供元で鍵が無ければ `API キーが未設定です（M-x llm-set-api-key）`。
6. モデル: `model` ＞ `llm.model.<提供元>` ＞ 既定。
7. 組（preset）: `preset` ＞ 設定 `ai-preset` ＞ `default`（§6）。
8. ツール: 組の `tools` の名前のうち、**登録簿にあって実装済みのものだけ**（無いもの・未実装は黙って落とす）。
9. 指示: 組の `system(ctx)`。

始めると `*AI*` に見出しを書き、`AI: <提供元>:<モデル> で始めました（C-g で止める）` と出す。

### 5.2 往復の手順（必須）

```
messages = 初期（§5.3）
loop:
  if 止められた or 終わった: 抜ける
  if steps >= ai-max-steps: 失敗「手数の上限（ai-max-steps = N）に達しました」
  steps += 1
  要求を送る（非同期）
  応答から text と tool calls を取り、assistant の発言を messages に足す
  text が空白でなければ経過に出す
  tool calls が無ければ → 完了（done）
  tool calls を順に実行し、結果を messages に足す（§5.4）
  （anthropic は全部の結果を 1 つの user 発言にまとめて足す）
```

- `steps` は LLM への要求の回数（ツールの呼び出し回数ではない）。
- 通信の失敗・HTTP の誤りは、その場で失敗（`failed`）として終わる。再試行はしない。
- 止める: 止めた時点で「止めました」で終わる。届いた応答・残りのツールは捨てる。
- 待ち時間・本体の上限は §1.1 と同じ。要求ごとに `max_tokens` は anthropic だけ 16000。
- 単発の問い合わせと違い、anthropic の拒否の回し先（`fallbacks`）は付けない。拒否なら `応答が拒否されました` で失敗。

### 5.3 提供元ごとの形

初期の messages:

- ollama・openai・grok: `[{"role":"system","content":<指示>}, {"role":"user","content":<task>}]`
- anthropic: `[{"role":"user","content":<task>}]`（指示は本体の `system`）

要求本体:

```json
// ollama: POST <host>/api/chat
{"model": "...", "stream": false, "messages": [...], "tools": [<function 形式>]}
// anthropic: POST /v1/messages（x-api-key・anthropic-version: 2026-10-21）
{"model": "...", "max_tokens": 16000, "system": "<指示>", "messages": [...], "tools": [<anthropic 形式>]}
// openai・grok: POST /v1/chat/completions
{"model": "...", "messages": [...], "tools": [<function 形式>]}
```

ツールの宣言（コマンドの宣言 `schema` から作る。remote-mcp.md §2.3 と同じ `name`・`description`・`input_schema`）:

```json
// anthropic（tool_use）
{"name": "buffer-lines", "description": "…", "input_schema": {"type": "object", "properties": {…}, "required": […]}}
// ollama・openai・grok（function calling）
{"type": "function", "function": {"name": "buffer-lines", "description": "…", "parameters": {"type": "object", …}}}
```

応答の読み方:

| 提供元 | text | tool calls | messages に足す assistant の発言 |
|---|---|---|---|
| ollama | `message.content` | `message.tool_calls[].function.{name, arguments}`。`arguments` はオブジェクト（文字列なら JSON として読む）。`id` が無ければ `call_<steps>_<i>` | `message` をそのまま（空なら `{"role":"assistant","content":text}`） |
| anthropic | `content[]` の `text` ブロックをつなげる | `content[]` の `tool_use` ブロックの `{id, name, input}` | `{"role":"assistant","content":<content のブロック全部>}` |
| openai・grok | `choices[0].message.content` | `choices[0].message.tool_calls[]` の `{id, function.name, function.arguments}`（`arguments` は JSON 文字列。読めなければ `{}`） | `choices[0].message` をそのまま |

ツールの結果を返す形:

| 提供元 | 形 |
|---|---|
| anthropic | 全部の結果を `{"role":"user","content":[{"type":"tool_result","tool_use_id":<id>,"content":<結果>,"is_error":<bool>}, …]}` にまとめる |
| ollama | 1 件ごとに `{"role":"tool","content":<結果>,"tool_name":<名前>}` |
| openai・grok | 1 件ごとに `{"role":"tool","tool_call_id":<id>,"content":<結果>}` |

- gemini（`functionDeclarations`・`functionCall`／`functionResponse`）は**未実装**。作るなら、同じ往復・同じ結果の文字列の規則で作る（未決）。

### 5.4 ツールの実行（必須）

- 呼ばれた名前が never（remote-mcp.md の neverCommands: `save-buffers-kill-terminal`・`llm-set-api-key`・`ui-key-event`・`ui-mouse-event`）なら、呼ばずに結果 `ERROR: <名前> は AI のツールからは呼べません`（is_error）。`call-command` で包んだときは中の `name` に当てる（外の口と同じく包んで通さない）。組のツールに never の名前を書いても、ツールの一覧から外す（2026-11-30 に直した）。
- 呼ばれた名前が組のツールに無ければ、結果 `ERROR: <名前> はツールにありません（call-command で名前を指定して呼べます）`（is_error）。
- `sleep-for` は**エディタを止めずに** `seconds` 秒（整数・0〜10 に丸める・省略 1）待ってから結果 `ok` を返し、次のツールへ進む（待つあいだもタイマー・アニメーションが動く）。
- それ以外は非対話で実行する（引数の検査は登録簿と同じ）。
  - 戻り値が文字列 → そのまま。`null` → `ok`。一番外の真偽 → `true`／`false`。その他 → JSON（キーを整列）。nem-mcp のツールの結果の text と同じ規則（commands.md §3.3。2026-11-30 に直した。以前は一番外の真偽を `t`／`nil` と書いた）。
  - 誤り → `ERROR: <誤りの文>`（is_error）。
- 結果が 8000 文字を超えたら先頭 8000 文字＋`…（<全体> 文字のうち 8000 文字）`。
- 引数のオブジェクトが値に変換できない（整数でない数を含むなど）ときは、そのツールを呼ばずに、結果 `ERROR: 引数が読めません（数は整数だけ）: <引数>`（is_error）を返す（**必須**。黙って `{}` にしない。モデルが言い直せるように）。
- ツール名の変換はしない（MCP と違い、組に書いた名前をそのまま送る）。組には `[A-Za-z0-9_-]` だけの名前を入れること（**推奨**。`c++-mode` などを入れると提供元が拒む）。

### 5.5 *AI* バッファの書式（見出しの行と終わりの行は必須〈commands.md §0〉、そのほかの見た目は推奨）

バッファ名 `*AI*`（**必須**）。markdown-mode（あれば）・読み取り専用・未変更扱い。どの窓にも出ていなければ他の窓に出す。走るたびに末尾へ足していく（前の走りは消さない）。末尾を見ている窓は末尾に追従する。

~~~~markdown

# AI（anthropic:claude-opus-5-5・組 default・ツール 24 個）14:03:21

> hello.js を作って動かして

まず現在のディレクトリを確かめます。

### 1. `pwd`

```json
{}
```

→ 
```
{work}
```

### 2. `find-file`
…

**失敗**: 
```
ERROR: …
```

---
**完了**（ツールの呼び出し 5 回）
~~~~

- 見出し: `# AI（<提供元>:<モデル>・組 <組の名前>・ツール <数> 個）<HH:mm:ss>`。task は各行に `> ` を付けた引用。
- text: 前後の空白を取って段落として。
- ツール呼び出し: `### <通し番号>. \`<名前>\`` と引数の JSON（キーを整列。600 文字を超えたら切って `…`）。
- 結果: 成功は `→ `、失敗は `**失敗**: ` の後にコードブロック（1200 文字を超えたら切って `…`）。
- 終わり: `---` の後に `**完了**（ツールの呼び出し <n> 回）`、または `**止まりました**: <理由>`。エコー領域にも `AI: 完了しました（*AI* に経過）`／`AI: <理由>`。

### 5.6 JS から 1 回呼ぶ（`nem.generate`。2026-12-02 に足した・S-69）

JS の `nem.generate(request)` は、提供元に 1 回だけ要求を送り、応答（文章と、モデルが呼びたいツールの一覧）を Promise で返す。ツールの実行と往復のループは JS が書く。規則（引数・検査の順・文言・取り消し・`js-generate`・送信の表示）は js-api.md §3.11。提供元ごとの形は §5.3 の表を使い回す（`anthropic-beta`・`fallbacks` は付けない）。`M-x ai` の「同時に 1 つ」とは別に、エディタ全体で同時に 4 件まで。`C-g` は `M-x ai` と一緒に走っている生成も取り消す。

---

## 6. AI の組（preset）


組は「指示（system）と、AI に直接渡すツールの名前の一覧」。JS で定義する（AD-5）。

### 6.1 JS の API（必須）

```js
nem.defineAIPreset({
  name: "reviewer",                    // 必須・文字列
  doc: "読むだけでレビューする",          // 任意
  tools: ["buffer-list", "buffer-lines", "search-lines", "grep"],  // 必須・コマンド名の配列
  system: function (ctx) {             // 必須・文字列 または ctx を受けて文字列を返す関数
    return "You review code in " + ctx.cwd + ". Current buffer: " + ctx.buffer;
  },
});
```

- `ctx`（**必須**: この 2 つ）:
  - `cwd`: 作業中のバッファの既定ディレクトリ（文字列）
  - `buffer`: 作業中のバッファの名前
- `system` は `M-x ai` を**始めるたびに**呼ぶ。
- 同じ `name` で定義し直すと置き換える。
- 誤り: `name` か `tools` が無い → `defineAIPreset: name と tools が要ります`。`system` が文字列でも関数でもない → `defineAIPreset: system は文字列か関数`。関数が文字列を返さない → 始めるとき `<name>: system は文字列を返す`。
- 選ぶ: `M-x set-option ai-preset reviewer`、または `ai {task, preset: "reviewer"}`。無い名前は誤り `AI の組がありません: <name>（<ある組の名前を・でつないだもの>）`。
- 読み込み順: 同梱の `ai-presets.js`（`default` を定義）→ `<状態の置き場>/init.js`。利用者は init.js で足す・置き換える。

### 6.2 同梱の組 default（必須: 名前とツールの集合を揃える）

ツール（24 個）:

```
create-file find-file save-buffer write-file switch-to-buffer buffer-info buffer-list
buffer-lines search-lines grep apply-patch replace-text insert erase-buffer
goto-line shell-command cd pwd load-file eval-expression sleep-for
describe-command call-command current-message
```

指示（**推奨**: 同じ趣旨。全文は同梱の `ai-presets.js`）の要点:

- 英語。「nem（Emacs 系エディタ）の中の自律エージェント。ツール（= エディタのコマンド）だけで動く。今のディレクトリは <cwd>」。
- 大きなファイルは全体を読み書きしない: `grep`／`search-lines` で探し、`buffer-lines` で部分を読み、`apply-patch`（unified diff）か `replace-text` で部分を変える。新しい・小さなファイルは `create-file`。編集したら `save-buffer`。
- JS の API の要約（`nem.defineCommand`・`nem.setBufferText`・`nem.call`・`nem.setTimeout` など）と、作る手順（`create-file` → `load-file` → `call-command` → 確かめる）。
- 確かめの規則（アニメーションは `sleep-for` ＋ `current-message` で完了を待ってから読む・確かめていないことを主張しない）。
- 終わったら日本語で短くまとめ、ツールを呼ばない。
- 指示の中の OS の名前は、同梱の JS が実行環境に応じて入れる（**固有**）。JS の API の説明は JS の章と揃える。

### 6.3 JS が無いときの組（fallback）

JS が読めず `default` が定義されていないとき、`default` を求めると次の組を使う（**推奨**）:

- ツール: `find-file save-buffer buffer-lines search-lines apply-patch replace-text insert erase-buffer shell-command load-file call-command`
- 指示: `You are an agent inside the nem editor. Act only through the tools (editor commands). Read files partially with buffer-lines/search-lines and edit with apply-patch or replace-text. Current directory: <cwd>. Reply with a short Japanese summary when done.`

---

## 7. nem-agent（画面なしで M-x ai を走らせる）


検証・自動化用の実行ファイル（**推奨**: どの実装にも同じ名前・同じ引数で置く。実行ファイルの拡張子や起動の仕方は OS 差分）。

```sh
nem-agent <作業ディレクトリ> "<やってほしいこと>" [provider] [model]
# 例
nem-agent {work}/demo "hello.js を作って load-file で読み込んで" anthropic
```

- 引数が 2 つ未満なら使い方を出して終了コード 2。
- 画面なしのエディタを作り、**built-in package（同梱の JS）だけ**を読む（状態の置き場の `custom.json`・`init.js` は読まない）。LLM の口を組み込み、`cd <作業ディレクトリ>` してから `ai` を始める。
- `provider` の既定は **`ollama`**（`llm.provider` ではない）。`model` の既定は `llm.model.<provider>` ＞ 既定モデル。組は設定 `ai-preset` の既定（`default`）。
- 終わるか 1800 秒経つまで主ループを回す。その後、`*AI*` の中身、`--- <往復の回数> 往復・<秒> 秒`、`buffers: <開いているバッファの名前, …>` を標準出力に出す（時間切れでも同じ出力・終了コード 0）。
- 始めるときの誤り（§5.1）は `error: <文>` を出して終了コード 1。
- API キーと `llm.*` の設定は本体のアプリと同じところを読む（§2・§3）。

---

## 8. 未決・気になる点

- **gemini・apple のツールコールは未実装**（`M-x ai` は誤りで断る）。`ai` の引数 `provider` の doc も「ollama・anthropic・openai・grok」。
- 2026-11-29 に直した: `llm-select-provider` でモデルを省略（対話では空の入力）すると、既定のモデルを明示の値として書き込んでいた。いまは**省略ならモデルの設定に触れない**（**必須**）。`llm-set-model` の対話で空を入れたときも変えない（引数 `model` に空の文字列を渡したときは既定に戻す）。
- **`*AI*` の結果欄**: 成功の前置き `→ ` の後に改行が入り、コードブロックが次の行から始まる（書式の現状として記した）。
- 引数の変換の失敗が黙って `{}` になっていたのは、2026-11-29 に直した（ローカルの通信路も同じ）。
- **単発（M-x llm）と ai の anthropic の要求が違う**: 単発だけ `anthropic-beta`・`fallbacks` を付ける。揃えるかは未決。
- ~~`M-x ai` は never を当てない~~ → 2026-11-30 に直した（§5.4）。`call-command` の中の名前にも当てる。ツールの結果の一番外の真偽も nem-mcp と同じ `true`／`false` にした。
- **非同期のツール**（`grep`・`shell-command` の待ちなど）が終わったときに書き込む対象のバッファを決めていない（未決）。
- `nem-agent` は時間切れでも終了コード 0。自動化で使うなら区別したい（未決）。
- 既定モデル（openai・gemini・grok）は未実測（§1.1）。
