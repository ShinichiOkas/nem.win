# nem.generate の確かめ（scripts/generate-test.ps1）: 偽の提供元が受けた要求の形を調べる。
#   python -I check_requests.py <要求の記録（fake_provider.py の jsonl）>
# 台本（25-js-generate.json）は JS から見える応答を調べ、ここは本体が提供元へ送った形（external/nem.mac/docs/spec/generate.md §4・§2.2 の対応表）を調べる。
import json
import sys

reqs = [json.loads(l) for l in open(sys.argv[1], encoding="utf-8") if l.strip()]
failed = 0


def by(path, method="POST"):
    return [r for r in reqs if r["path"] == path and r["method"] == method]


def check(name, ok, detail=""):
    global failed
    if ok:
        print("PASS " + name)
    else:
        failed += 1
        print("FAIL " + name + " " + str(detail)[:600])


chat = by("/localhost/api/chat")
check("ollama: 要求の数", len(chat) >= 8, len(chat))
if len(chat) >= 8:
    o1, o2, o3, o4 = chat[0]["body"], chat[1]["body"], chat[2]["body"], chat[3]["body"]
    check("ollama O1: stream=false・model・system が先頭", o1["stream"] is False and o1["model"] == "fake-model"
          and o1["messages"][0] == {"role": "system", "content": "sys"} and o1["messages"][1]["role"] == "user", o1)
    names = [t["function"]["name"] for t in o1.get("tools", [])]
    check("ollama O1: tools は pwd だけ（never と無い名前は落ちる）", names == ["pwd"], names)
    check("ollama O1: function 形式（parameters を持つ）", o1["tools"][0]["type"] == "function" and "parameters" in o1["tools"][0]["function"], o1["tools"][0])
    check("ollama O1: maxTokens を渡さなければ options を送らない", "options" not in o1, o1)
    m = o2["messages"]
    check("ollama O2: assistant の tool_calls の arguments はオブジェクトで id を送らない",
          m[1]["role"] == "assistant" and m[1]["tool_calls"] == [{"function": {"name": "pwd", "arguments": {"x": 1.5}}}], m[1])
    check("ollama O2: tool の発言は tool_name を持つ", m[2] == {"role": "tool", "content": "C:/work", "tool_name": "pwd"}, m[2])
    check("ollama O3: モデルが空なら /api/tags の最初のモデルで送る", o3["model"] == "fake-model", o3)
    check("ollama O4: maxTokens は options.num_predict", o4.get("options") == {"num_predict": 50}, o4)
    echo = chat[6]["body"]["messages"]
    check("ollama echo: 小数の arguments が履歴にそのまま戻る", echo[2]["tool_calls"][0]["function"]["arguments"] == {"n": 1.5, "m": [0.25]}, echo[2])
check("ollama: /api/tags を 1 回だけ問い合わせた", len(by("/localhost/api/tags", "GET")) == 1, len(by("/localhost/api/tags", "GET")))

ant = by("/api.anthropic.com/v1/messages")
check("anthropic: 要求の数", len(ant) >= 4, len(ant))
if len(ant) >= 4:
    a1, a2, a3 = ant[0], ant[1], ant[2]
    check("anthropic: x-api-key あり・anthropic-beta なし・fallbacks なし",
          "x-api-key" in a1["headers"] and "anthropic-beta" not in a1["headers"] and "fallbacks" not in a1["body"], a1["headers"])
    check("anthropic: max_tokens の省略時は 16000・system は本体の system", a1["body"]["max_tokens"] == 16000 and a1["body"]["system"] == "s", a1["body"])
    check("anthropic: tools は input_schema 形式", sorted(t["name"] for t in a1["body"]["tools"]) == ["point", "pwd"]
          and all("input_schema" in t for t in a1["body"]["tools"]), a1["body"]["tools"])
    m = a2["body"]["messages"]
    check("anthropic A2: 連続する tool は 1 つの user 発言にまとまる", len(m) == 3 and m[2]["role"] == "user" and len(m[2]["content"]) == 2, m)
    check("anthropic A2: tool_result の形と is_error", m[2]["content"][0] == {"type": "tool_result", "tool_use_id": "toolu_1", "content": "p1", "is_error": False}
          and m[2]["content"][1]["is_error"] is True, m[2])
    check("anthropic A2: assistant は text と tool_use のブロック",
          [b["type"] for b in m[1]["content"]] == ["text", "tool_use", "tool_use"] and m[1]["content"][1]["input"] == {"a": 2.5}, m[1])
    check("anthropic A3: maxTokens をそのまま max_tokens に", a3["body"]["max_tokens"] == 20, a3["body"])

oa = by("/api.openai.com/v1/chat/completions")
check("openai: 要求の数", len(oa) >= 2, len(oa))
if len(oa) >= 2:
    check("openai P1: max_completion_tokens・tools は function 形式", oa[0]["body"].get("max_completion_tokens") == 30
          and oa[0]["body"]["tools"][0]["type"] == "function", oa[0]["body"])
    m = oa[1]["body"]["messages"]
    check("openai P2: tool_calls の arguments は JSON の文字列", m[1]["tool_calls"][0]["function"]["arguments"] == '{"x":1.5}'
          and m[1]["tool_calls"][0]["id"] == "call_a" and m[1]["tool_calls"][0]["type"] == "function", m[1])
    check("openai P2: tool は tool_call_id", m[2] == {"role": "tool", "tool_call_id": "call_a", "content": "r"}, m[2])
    check("openai: Authorization ヘッダあり", "authorization" in oa[0]["headers"], oa[0]["headers"])

gk = by("/api.x.ai/v1/chat/completions")
check("grok: max_tokens", len(gk) == 1 and gk[0]["body"].get("max_tokens") == 40, gk)

gm = by("/generativelanguage.googleapis.com/v1beta/models/gem-1:generateContent")
check("gemini: contents の役は user・model・user・systemInstruction・maxOutputTokens",
      len(gm) == 1 and [c["role"] for c in gm[0]["body"]["contents"]] == ["user", "model", "user"]
      and gm[0]["body"]["systemInstruction"]["parts"][0]["text"] == "sys" and gm[0]["body"]["generationConfig"] == {"maxOutputTokens": 10}
      and "x-goog-api-key" in gm[0]["headers"], gm)
leak = [r for r in reqs if "test-key" in json.dumps(r["body"])]
check("鍵は要求の本体に入らない（ヘッダだけ）", not leak)

print("--- check_requests: %d 失敗" % failed)
sys.exit(1 if failed else 0)
