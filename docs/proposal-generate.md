# nem.mac への提案: `nem.generate`（JS から LLM を 1 回呼ぶ共通仕様）

状態: **骨子（書きかけ。このあと詰める）**。提案中。nem.win も nem.mac も実装していない。

利用者の依頼（2026-12-02）: 「nem.completeを提案してください。名前はnem.genelateの方が良いです。」（`genelate` は `generate` のつづりの誤りと読む）

## 骨子

1. 動機: JS だけでは LLM のハーネスを書けない（`fetch` が無い・`llm` は戻り値が無い・`ai` は始めたかだけ）
2. 提案の要点: `nem.generate(request): Promise<object>` と `nem.cancelGenerate(tag?)`。ツールは実行しない
3. request・response・メッセージの形（提供元ごとの対応表）
4. 失敗・取り消し・上限・非同期の入口
5. 安全・プライバシー（利用者の判断が要る）
6. `llm`・`ai`・AD-5・AD-6 との関係
7. 使い方の例 2 つ
8. 確かめ方（台本 `25-js-generate`）
9. 実装の足がかり（Mac・Win）と最初の版の範囲
10. 未決・利用者の判断が要る点
