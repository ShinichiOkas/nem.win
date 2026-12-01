# AI の章（ai.md）の確かめ（役「AI の確かめ」2026-12-01）

窓なしの `--drive`（と `nem-agent`）で確かめた。実モデルは `gemma4:31b-cloud`（この PC の Ollama 経由）だけで、送ったのは短い固定の試験文。実モデルの `M-x ai` は、固定の文字列を返すだけの自作の道具 1 個の組で走らせた。同梱の組 default（shell-command・ファイル・eval の道具を含む）は偽の相手にだけ渡し、それらの道具は呼ばせていない。

## 実モデルで通った物

- `llm-select-provider`（問い・一覧 30 件・TAB の補完・決定）、`llm-set-model`（空の答えは「モデルは今のまま」）、`llm-list-models`（`*LLM Models*`）
- `M-x llm`: 「問い合わせ中…」→ 待つ間も別のバッファで打てる → 置き換え → `C-/` 1 回で戻る。領域が無いときの誤り
- JS: `nem.call("llm", {provider: "ollama"})`。`siri` は Apple Intelligence が使えないという誤り
- `M-x ai`: 道具の呼び出し 1 回 → 完了。二重の起動の誤り。`C-g` と `ai-stop` で「止まりました: 止めました」（その後に書き足されない）。止めた後にもう一度走る。走っていないときの `ai-stop` の誤り

`llm` は非ストリーミング（§1.1 の必須）。待っている `M-x llm` は `C-g` で止まらず、応答が届けば置き換える（nem.mac も `C-g` で止めるのは `ai` だけ）。

## 偽の相手（127.0.0.1）で通った物

- 誤り: HTTP 500・404・502・JSON でない本体・本文が空・口が閉じている（通信できません。llm・一覧・ai）・知らない提供元・読み取り専用・ai の始める前の検査・無い組・組に無い道具・`ai-max-steps`
- `nem-agent`: 組 default の道具 24 個を宣言して 2 往復で完了。指示は「for Windows」と今のディレクトリを含む
- `llm.model.ollama` を書いていない設定では、要求のモデルは `gemma4:31b-cloud`（同梱の JS の `llm-default-models`）
- 別の提供元（openai）を選び、モデルの問いで `C-g` すると、`llm.json` も次の問いの既定（ollama）も変わらない
- `ai-status`: 走る前は `{"running":false}`、走っている間と終わった後は steps・provider・model が付く
- 試験の口の拒む分岐: 口が `http://localhost:9`・`http://127.0.0.1:9/x` なら「通信できません: 試験の口…が読めません」で送らない（ollama の一覧の要求で確かめた）
- anthropic・openai・gemini・grok: `llm` の要求の端点・ヘッダ・本体、anthropic の拒否。鍵が無いときの文言。`llm-set-api-key`（伏せ字・保存・空で削除）。`llm-select-provider`・`llm-list-models`・`llm-set-model`。`ai` は anthropic と openai の道具の往復、grok は鍵が無いときの誤り、gemini は未実装の誤り（grok の `ai` の往復は未確認。要求の形は openai と同じ道）

鍵の要る提供元は、試験の形だけの口で確かめた。`NEM_HOME` と `NEM_TEST_AI_ENDPOINT=http://127.0.0.1:<ポート>` の両方があるときだけ、鍵はこのプロセスのメモリに置き（資格情報マネージャーに読み書きしない）、127.0.0.1 あてでない要求は `<口>/<元のホスト><パス>` に向く。口の形が違えば何も送らない。

## 直した物

- `ai-stop`（C-g）が、待っている `M-x llm` の応答とモデルの一覧まで黙って捨てていた。`M-x ai` の要求を別の `Http` にした（偽の相手で再現して、直りを確かめた）
- 提供元の問い（`llm-select-provider`・`llm-set-api-key`）が知らない名前でも確定していた。§4.2 と nem.mac のとおり一致必須にした（空は今の提供元）

## 未確認

- 本物の anthropic・openai・gemini・grok との通信、資格情報マネージャーの実際の読み書き
- 同梱の組 default の道具を実モデルが実際に使うこと（shell-command・grep・ファイルの道具の実行。K-AI-4）
- 窓の上の見た目と通知（`--drive` は窓を出さない）
