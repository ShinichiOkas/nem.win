# generate（`nem.generate`）の Windows 差分

共通の規則は nem.mac の `docs/spec/generate.md`（`external/nem.mac/docs/spec/generate.md`）。ここには Windows 実装の差分だけを書く。決定の本体は `docs/spec-generate.md`（実装の記録は §11）。

## 端末内モデルの提供元（固有）

Windows には端末内モデルが無い。`messages` が `user` の発言 1 つのときも `Siri: Apple Intelligence が使えません（…）`（`llm` の同じ場合の文と同じ）で棄却する。

## 作りの差分

- **資格情報の保管庫**: API キーは資格情報マネージャー（`CredWrite`／`CredRead`）。JS には出さない（ai.md §2.4）。
- **JS の口**（`js/worker.js`・`src/core/JsPort.cpp`）: JS は WebView2 の worker で走り、`nem.*` は同期の往復（`Atomics.wait`）で中核を呼ぶ。`nem.generate` は**待たない**作りにする: worker 側で `new Promise` を作り、`inv("generate", [request, fnTag(完了のコールバック)])` で中核に登録だけして即座に戻る（`setTimeout` と同じ形）。引数の誤りは中核の答えを受けてその場で `reject`。応答は中核が `JsPort::enter` の入口（タイマーの `runDueTimers` と並ぶ完了の入口）で `[ok, payload]` を渡して worker の関数を呼び、`resolve`/`reject` する。`hop`（MessageChannel の 1 手）でマイクロタスクを流し切った後に返る。
- **時間の上限**: 1 回の入口の返事待ちは 30 秒（`kReplyTimeout`）。生成の待ち（`Http::sendAsync` の非同期）は数えない。
- **WebView2 の作り直し**: realm を作り直したとき（`JsPort::resetRealm`・WebView2 が落ちたとき）は、走っている生成の HTTP を止めて完了を捨てる（関数の番号が古い realm の物で、棄却もできない）。
- **取り消し**: 1 件ごとに `ai::Http` を 1 つ持つ（`cancelAll()` がその 1 件だけを止める。`M-x ai` の `agentHttp_` とは別）。`C-g` は `AiCommands.cpp` の `keyboard-quit` の包み、`load-file` は「全タイマーを止める」所から取り消す。
- **`sleep-for`**: 本体が完了の列も空にする（待つあいだに完了を届ける）。
- **検査 1〜5**: JS の値が見える包みの JS（`js/worker.js`）で行い、6 以降をコアが見る。結果の文言・順は共通仕様のとおり。
- **確かめ**: `scripts/generate-test.ps1`（偽の提供元 `tests/generate/fake/fake_provider.py`＋台本 `tests/generate/25-js-generate.json`・`25b-js-generate-nokey.json`＋要求の形の検査 `check_requests.py`）。偽の提供元は別プロセスで、環境変数 `NEM_TEST_AI_ENDPOINT`（127.0.0.1 だけ）で差し込む。台本の実行器には `setup.llmKeys`（試験の形のときだけ、メモリ上の鍵を入れる）を足してある。`Http::transport`（検査用に実際には送らず関数で応答を作る）を実行器が差し込む形でも足りる。
- **記録**: `Editor::message`（エコー）と、読み取り専用の `*Generate*` への追記。設定項目 `js-generate` の宣言はコア（`Registry.cpp` の既定の一覧）。
