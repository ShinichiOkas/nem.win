// AssistTests.cpp: NemAssist（LLM の仕組み・ai.md）の検査。実際の API は呼ばない（Http::transport で応答を差し替える）。
//   資格情報は対象名の前置きを app.nem.win.test/ にして書き、必ず消す。Ollama の往復は localhost:11434 に繋がるときだけ。
#include "NemAssist/Agent.h"
#include "NemAssist/Http.h"
#include "NemAssist/LLM.h"
#include "NemAssist/Secrets.h"
#include "NemCore/Editor.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace nemtest {

namespace {

using namespace nem::assist;

std::wstring u2w(const std::string& s) { return nem::utf8ToWide(s); }

// メインスレッドの代わり（Http の完了・タイマーをここへ集めて、テストのスレッドで回す）。
struct Pump {
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::function<void()>> q;
    void post(std::function<void()> f) {
        { std::lock_guard<std::mutex> g(m); q.push_back(std::move(f)); }
        cv.notify_one();
    }
    // pred が真になるまで（最大 ms）回す。
    bool until(const std::function<bool()>& pred, int ms = 8000) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (!pred()) {
            std::function<void()> f;
            {
                std::unique_lock<std::mutex> lk(m);
                if (q.empty()) cv.wait_until(lk, std::min(deadline, std::chrono::steady_clock::now() + std::chrono::milliseconds(20)));
                if (!q.empty()) { f = std::move(q.front()); q.pop_front(); }
            }
            if (f) f();
            if (std::chrono::steady_clock::now() >= deadline) return pred();
        }
        return true;
    }
};

HttpResult okJson(const std::string& body) {
    HttpResult r;
    r.ok = true;
    r.response.status = 200;
    r.response.body = body;
    return r;
}

bool contains(const std::wstring& s, const std::wstring& sub) { return s.find(sub) != std::wstring::npos; }

void clearKeyEnvironment() {
    for (const wchar_t* n : {L"ANTHROPIC_API_KEY", L"OPENAI_API_KEY", L"GEMINI_API_KEY", L"GOOGLE_API_KEY", L"XAI_API_KEY"})
        _wputenv_s(n, L"");
}

std::wstring errorOfStart(Assistant& a, const std::wstring& task, const std::optional<std::wstring>& provider = std::nullopt,
                          const std::optional<std::wstring>& model = std::nullopt, const std::optional<std::wstring>& preset = std::nullopt) {
    try { a.startAgent(task, provider, model, preset); return L""; }
    catch (const nem::NemError& e) { return e.message; }
}

} // namespace

void runAssistTests(void (*check)(bool, const wchar_t*)) {
    clearKeyEnvironment();

    // ---- 提供元の名前・既定・並び（§1・§3） ----
    {
        const auto& names = providerNames();
        check(names.size() == 6 && names[0] == L"apple" && names[1] == L"ollama" && names[2] == L"anthropic" &&
              names[3] == L"openai" && names[4] == L"gemini" && names[5] == L"grok", L"assist: provider names and order (apple ollama anthropic openai gemini grok)");
        check(providerFromName(L"grok") && *providerFromName(L"grok") == Provider::Grok && !providerFromName(L"nope"), L"assist: providerFromName");
        check(defaultModel(Provider::Anthropic) == L"claude-opus-5-5", L"assist: anthropic default model");
        check(!needsKey(Provider::Ollama) && needsKey(Provider::Anthropic) && needsKey(Provider::Grok), L"assist: needsKey");
        check(supportsToolCalls(Provider::Ollama) && supportsToolCalls(Provider::Anthropic) && supportsToolCalls(Provider::OpenAI) &&
              supportsToolCalls(Provider::Grok) && !supportsToolCalls(Provider::Apple) && !supportsToolCalls(Provider::Gemini),
              L"assist: tool-call support (apple/gemini are unimplemented)");
    }

    // ---- 単発の要求の形（§1.2）: anthropic だけ anthropic-beta と fallbacks ----
    {
        LLMConfig c; c.provider = Provider::Anthropic; c.model = L"claude-opus-5-5"; c.apiKey = "sk-test";
        HttpRequest r = buildCompletionRequest(c, L"SYS", L"PROMPT", false);
        check(r.url == L"https://api.anthropic.com/v1/messages" && r.headers[L"x-api-key"] == L"sk-test" &&
              r.headers[L"anthropic-version"] == L"2026-10-21" && r.headers[L"anthropic-beta"] == L"server-side-fallback-2026-07-01",
              L"assist: anthropic single-shot URL and headers (with anthropic-beta)");
        bool ok = false; Json b = Json::parse(r.body, &ok);
        check(ok && b.str("model") == "claude-opus-5-5" && b.get("max_tokens") && b.get("max_tokens")->i == 16000 &&
              b.str("system") == "SYS" && b.str("fallbacks") == "default" && b.get("messages") && b.get("messages")->array.size() == 1,
              L"assist: anthropic single-shot body (max_tokens 16000, fallbacks default)");

        Json agentBody = buildAgentBody(Provider::Anthropic, L"claude-opus-5-5", L"SYS", initialMessages(Provider::Anthropic, L"SYS", L"T"), {});
        HttpRequest ar = buildAgentRequest(c, agentBody);
        check(ar.headers.count(L"anthropic-beta") == 0 && !agentBody.get("fallbacks") && agentBody.str("system") == "SYS" &&
              ar.headers[L"x-api-key"] == L"sk-test", L"assist: anthropic agent request has no anthropic-beta / fallbacks (§5.2)");
    }
    {
        LLMConfig c; c.provider = Provider::OpenAI; c.model = L"gpt-x"; c.apiKey = "sk-o";
        HttpRequest r = buildCompletionRequest(c, L"SYS", L"P", false);
        bool ok = false; Json b = Json::parse(r.body, &ok);
        check(r.url == L"https://api.openai.com/v1/chat/completions" && r.headers[L"Authorization"] == L"Bearer sk-o" && ok &&
              b.get("messages") && b.get("messages")->array.size() == 2 && b.get("messages")->array[0].str("role") == "system",
              L"assist: openai single-shot (Bearer, system + user)");
        LLMConfig g = c; g.provider = Provider::Grok;
        check(buildCompletionRequest(g, L"S", L"P", false).url == L"https://api.x.ai/v1/chat/completions", L"assist: grok URL");
        LLMConfig ge; ge.provider = Provider::Gemini; ge.model = L"gemini-x"; ge.apiKey = "g-key";
        HttpRequest gr = buildCompletionRequest(ge, L"S", L"P", false);
        check(contains(gr.url, L"generativelanguage.googleapis.com/v1beta/models/gemini-x:generateContent") && gr.headers[L"x-goog-api-key"] == L"g-key",
              L"assist: gemini single-shot URL and key header");
        LLMConfig o; o.provider = Provider::Ollama; o.model = L"m"; o.ollamaHost = L"http://localhost:11434";
        HttpRequest orq = buildCompletionRequest(o, L"S", L"P", false);
        check(orq.url == L"http://localhost:11434/api/chat" && orq.headers.count(L"Authorization") == 0, L"assist: ollama single-shot URL (no key)");
    }

    // ---- 応答から本文（§1.2）・一覧（§1.3） ----
    {
        bool ok = false;
        Json a = Json::parse(R"({"content":[{"type":"text","text":" 答え "}]})", &ok);
        check(parseCompletion(Provider::Anthropic, a).ok && parseCompletion(Provider::Anthropic, a).text == L"答え", L"assist: parse anthropic content text (trimmed)");
        Json ref = Json::parse(R"({"stop_reason":"refusal","stop_details":{"explanation":"because"}})", &ok);
        TextResult rr = parseCompletion(Provider::Anthropic, ref);
        check(!rr.ok && rr.error == L"応答が拒否されました because", L"assist: anthropic refusal is an error");
        Json oa = Json::parse(R"({"choices":[{"message":{"content":"hi"}}]})", &ok);
        check(parseCompletion(Provider::OpenAI, oa).text == L"hi" && parseCompletion(Provider::Grok, oa).ok, L"assist: parse openai/grok choices[0].message.content");
        Json ge = Json::parse(R"({"candidates":[{"content":{"parts":[{"text":"a"},{"text":"b"}]}}]})", &ok);
        check(parseCompletion(Provider::Gemini, ge).text == L"ab", L"assist: parse gemini parts joined");
        Json ol = Json::parse(R"({"message":{"content":"o"}})", &ok);
        check(parseCompletion(Provider::Ollama, ol).text == L"o", L"assist: parse ollama message.content");
        Json empty = Json::parse(R"({"message":{"content":"  "}})", &ok);
        check(parseCompletion(Provider::Ollama, empty).error == L"応答に本文がありません", L"assist: empty body is 応答に本文がありません");

        Json tags = Json::parse(R"({"models":[{"name":"llama3"},{"name":"qwen"}]})", &ok);
        auto m1 = parseModelList(Provider::Ollama, tags);
        check(m1.size() == 2 && m1[0] == L"llama3", L"assist: ollama model list (/api/tags)");
        Json gm = Json::parse(R"({"models":[{"name":"models/gemini-a"}]})", &ok);
        auto m2 = parseModelList(Provider::Gemini, gm);
        check(m2.size() == 1 && m2[0] == L"gemini-a", L"assist: gemini model list strips models/ prefix");
        Json om = Json::parse(R"({"data":[{"id":"gpt-a"},{"id":"gpt-b"}]})", &ok);
        check(parseModelList(Provider::OpenAI, om).size() == 2, L"assist: openai model list (data[].id)");
    }

    // ---- SSE の分割読み（§1.2 ストリーミング）とストリームの差分 ----
    {
        SseParser p;
        std::vector<std::string> got;
        for (const char* chunk : {"data: {\"a\":", "1}\n", "\ndata: [DO", "NE]\n\n"})
            for (auto& d : p.feed(chunk)) got.push_back(d);
        for (auto& d : p.finish()) got.push_back(d);
        check(got.size() == 2 && got[0] == "{\"a\":1}" && got[1] == "[DONE]", L"assist: SSE parser survives split reads");
        bool ok = false;
        Json ev = Json::parse(R"({"type":"content_block_delta","delta":{"type":"text_delta","text":"こ"}})", &ok);
        check(streamDelta(Provider::Anthropic, ev) == L"こ", L"assist: anthropic stream delta");
        Json ov = Json::parse(R"({"choices":[{"delta":{"content":"x"}}]})", &ok);
        check(streamDelta(Provider::OpenAI, ov) == L"x", L"assist: openai stream delta");
    }

    // ---- ツールの宣言と往復の形（§5.3） ----
    {
        bool ok = false;
        Json schema = Json::parse(R"({"name":"insert","description":"d","input_schema":{"type":"object","properties":{"text":{"type":"string"}}}})", &ok);
        Json an = toolDefinition(Provider::Anthropic, schema);
        check(an.str("name") == "insert" && an.get("input_schema") && !an.get("type"), L"assist: tool definition anthropic {name, description, input_schema}");
        Json op = toolDefinition(Provider::OpenAI, schema);
        check(op.str("type") == "function" && op.get("function") && op.get("function")->str("name") == "insert" &&
              op.get("function")->get("parameters"), L"assist: tool definition openai/grok/ollama {type: function, function: {...}}");

        // openai: arguments は JSON の文字列。読めなければ {}
        Json oresp = Json::parse(R"({"choices":[{"message":{"role":"assistant","content":null,"tool_calls":[{"id":"c1","type":"function","function":{"name":"insert","arguments":"{\"text\":\"hi\"}"}},{"id":"c2","type":"function","function":{"name":"save-buffer","arguments":"not json"}}]}}]})", &ok);
        AgentTurn t = parseAgentResponse(Provider::OpenAI, oresp, 1);
        check(t.calls.size() == 2 && t.calls[0].id == "c1" && t.calls[0].name == L"insert" && t.calls[0].args.str("text") == "hi" &&
              t.calls[1].args.isObject() && t.calls[1].args.object.empty(), L"assist: openai tool_calls (arguments string; unreadable -> {})");
        Json tr = toolResultMessage(Provider::OpenAI, t.calls[0], L"ok", false);
        check(tr.str("role") == "tool" && tr.str("tool_call_id") == "c1" && tr.str("content") == "ok", L"assist: openai tool result message");

        // ollama: arguments は object・id が無ければ作る
        Json lresp = Json::parse(R"({"message":{"role":"assistant","content":"","tool_calls":[{"function":{"name":"insert","arguments":{"text":"x"}}}]}})", &ok);
        AgentTurn lt = parseAgentResponse(Provider::Ollama, lresp, 3);
        check(lt.calls.size() == 1 && lt.calls[0].id == "call_3_0" && lt.calls[0].args.str("text") == "x", L"assist: ollama tool_calls (object arguments; generated id)");
        Json ltr = toolResultMessage(Provider::Ollama, lt.calls[0], L"ok", false);
        check(ltr.str("role") == "tool" && ltr.str("tool_name") == "insert", L"assist: ollama tool result message (tool_name)");

        // anthropic: tool_use・結果は 1 つの user 発言にまとめる・失敗は is_error
        Json aresp = Json::parse(R"({"stop_reason":"tool_use","content":[{"type":"text","text":"やる"},{"type":"tool_use","id":"tu1","name":"insert","input":{"text":"a"}},{"type":"tool_use","id":"tu2","name":"save-buffer","input":{}}]})", &ok);
        AgentTurn at = parseAgentResponse(Provider::Anthropic, aresp, 1);
        check(at.calls.size() == 2 && at.text == L"やる" && at.assistantMessage.str("role") == "assistant", L"assist: anthropic tool_use blocks");
        Json r1 = toolResultMessage(Provider::Anthropic, at.calls[0], L"ok", false);
        Json r2 = toolResultMessage(Provider::Anthropic, at.calls[1], L"ERROR: x", true);
        Json all = anthropicToolResultsMessage({r1, r2});
        check(all.str("role") == "user" && all.get("content") && all.get("content")->array.size() == 2 &&
              all.get("content")->array[1].get("is_error") && all.get("content")->array[1].get("is_error")->b &&
              all.get("content")->array[0].str("type") == "tool_result", L"assist: anthropic results are one user message with is_error");
        Json refused = Json::parse(R"({"stop_reason":"refusal"})", &ok);
        check(parseAgentResponse(Provider::Anthropic, refused, 1).refused, L"assist: anthropic refusal in agent turn");

        auto om = initialMessages(Provider::Ollama, L"S", L"T");
        auto am = initialMessages(Provider::Anthropic, L"S", L"T");
        check(om.size() == 2 && om[0].str("role") == "system" && am.size() == 1 && am[0].str("role") == "user", L"assist: initial messages (system only in-line for non-anthropic)");
        Json ob = buildAgentBody(Provider::Ollama, L"m", L"S", om, {});
        check(ob.get("stream") && !ob.get("stream")->b, L"assist: ollama agent body has stream:false");
    }

    // ---- 資格情報マネージャー（テスト用の前置き。必ず消す） ----
    {
        Secrets s(L"app.nem.win.test/");
        const std::wstring prov = L"anthropic";
        s.erase(prov);
        check(s.targetName(prov) == L"app.nem.win.test/anthropic", L"assist: credential target name");
        check(s.write(prov, "sk-test-かぎ"), L"assist: credential write");
        auto got = s.read(prov);
        check(got && *got == "sk-test-かぎ", L"assist: credential read round trip (UTF-8)");
        check(s.apiKey(prov, {L"NEM_TEST_NO_SUCH_ENV"}) == std::optional<std::string>("sk-test-かぎ"), L"assist: apiKey finds the credential first");
        check(s.write(prov, "") && !s.read(prov), L"assist: empty key deletes the credential");
        check(s.erase(prov) && !s.read(prov), L"assist: erase is idempotent");
        // 環境変数の次点（資格情報が無いとき）
        _wputenv_s(L"NEM_TEST_KEY_ENV", L"from-env");
        check(s.apiKey(prov, {L"NEM_TEST_NO_SUCH_ENV", L"NEM_TEST_KEY_ENV"}) == std::optional<std::string>("from-env"), L"assist: apiKey falls back to env (left to right)");
        _wputenv_s(L"NEM_TEST_KEY_ENV", L"");
        check(!s.apiKey(prov, {L"NEM_TEST_KEY_ENV"}), L"assist: empty env value counts as unset");
        s.erase(prov);
    }

    // ---- ai の部品: 結果の文字列・切り詰め・never・*AI* の書式（§5.4・§5.5） ----
    {
        using nem::Value;
        check(toolResultText(Value::string(L"s")) == L"s" && toolResultText(Value::null()) == L"ok" &&
              toolResultText(Value::boolean(true)) == L"true" && toolResultText(Value::boolean(false)) == L"false" &&
              toolResultText(Value::integer(7)) == L"7", L"assist: tool result text (string / null=ok / bool / canonical JSON)");
        Value o = Value::obj(); o.set(L"b", Value::integer(1)); o.set(L"a", Value::string(L"x"));
        check(toolResultText(o) == L"{\"a\":\"x\",\"b\":1}", L"assist: tool result object is canonical JSON");
        std::wstring big(8001, L'a');
        std::wstring cutText = truncateToolResult(big);
        check(cutText.size() > 8000 && cutText.substr(0, 8000) == std::wstring(8000, L'a') &&
              cutText.substr(8000) == L"…（8001 文字のうち 8000 文字）", L"assist: truncation to 8000 chars with total");
        check(truncateToolResult(std::wstring(8000, L'a')).size() == 8000, L"assist: 8000 chars are not truncated");
        check(isNeverCommand(L"save-buffers-kill-terminal") && isNeverCommand(L"llm-set-api-key") && isNeverCommand(L"ui-key-event") &&
              isNeverCommand(L"ui-mouse-event") && !isNeverCommand(L"insert"), L"assist: never commands");
        check(aiHeading(L"ollama:m", L"default", 11, L"12:34:56", L"a\nb") ==
              L"\n# AI（ollama:m・組 default・ツール 11 個）12:34:56\n\n> a\n> b\n\n", L"assist: *AI* heading");
        check(aiToolCallBlock(1, L"insert", L"{\"text\":\"x\"}") == L"### 1. `insert`\n\n```json\n{\"text\":\"x\"}\n```\n\n", L"assist: *AI* tool call block");
        check(aiToolResultBlock(true, L"ok") == L"→ \n```\nok\n```\n\n" && contains(aiToolResultBlock(false, L"ERROR: x"), L"**失敗**"),
              L"assist: *AI* tool result block");
        check(aiEnding(true, 3, L"") == L"---\n**完了**（ツールの呼び出し 3 回）\n" && aiEnding(false, 0, L"止めました") == L"---\n**止まりました**: 止めました\n",
              L"assist: *AI* endings");
        AIPreset fb = fallbackPreset();
        check(fb.name == L"default" && fb.tools.size() == 11 && contains(fb.system(L"C:\\w", L"b"), L"Current directory: C:\\w"), L"assist: fallback preset");
    }

    // ---- コマンド（Editor に載せる）と ai の開始の検査（§5.1） ----
    {
        nem::Editor ed;
        Pump pump;
        const std::wstring settingsPath = (std::filesystem::temp_directory_path() / L"nem-assist-test-llm.json").wstring();
        std::filesystem::remove(settingsPath);
        LLMSettings settings(settingsPath);
        settings.setProvider(Provider::Ollama);
        Secrets secrets(L"app.nem.win.test/");
        Http http([&pump](std::function<void()> f) { pump.post(std::move(f)); });
        LLMClient llm(settings, secrets, http);
        AssistHost host;
        host.clock = []() { return std::wstring(L"12:00:00"); };
        host.setTimer = [&pump](unsigned, std::function<void()> f) { pump.post(std::move(f)); };
        Assistant as(ed, &ed.options, llm, host);
        as.install();

        // registry.json との形（名前・戻り値の型・引数）
        auto cmd = [&](const wchar_t* n) { return ed.registry.find(n); };
        check(cmd(L"llm") && cmd(L"llm")->implemented && cmd(L"llm")->modifying && cmd(L"llm")->returnType == L"null", L"assist: llm registered (modifying)");
        check(cmd(L"siri") && !cmd(L"siri")->implemented && errorOfStart(as, L"x", L"apple") != L"", L"assist: siri is unimplemented (W-7)");
        check(cmd(L"ai") && cmd(L"ai")->params.size() == 4 && cmd(L"ai")->returnType == L"boolean" && !cmd(L"ai")->recordable &&
              cmd(L"ai")->params[0].name == L"task" && cmd(L"ai")->params[1].name == L"provider" &&
              cmd(L"ai")->params[2].name == L"model" && cmd(L"ai")->params[3].name == L"preset", L"assist: ai params (task provider model preset)");
        check(cmd(L"llm-select-provider") && cmd(L"llm-select-provider")->params.size() == 2 && cmd(L"llm-select-provider")->returnType == L"string",
              L"assist: llm-select-provider params");
        check(cmd(L"llm-set-model") && cmd(L"llm-set-model")->params.size() == 1, L"assist: llm-set-model params");
        check(cmd(L"llm-list-models") && cmd(L"ai-stop") && cmd(L"ai-status") && cmd(L"ai-status")->remote == L"read" && cmd(L"ai-status")->returnType == L"object",
              L"assist: llm-list-models / ai-stop / ai-status registered");
        check(cmd(L"llm-set-api-key") && cmd(L"llm-set-api-key")->remote == L"never", L"assist: llm-set-api-key is never for remote");

        // ai-status: 走っていない
        check(ed.registry.call(L"ai-status") == nem::Value::parseJson(L"{\"running\":false}"), L"assist: ai-status when idle is {running:false}");
        bool stopErr = false;
        try { ed.registry.call(L"ai-stop"); } catch (const nem::NemError& e) { stopErr = e.message == L"走っている AI はありません"; }
        check(stopErr, L"assist: ai-stop with nothing running");

        // 開始の検査（順序つき）
        check(errorOfStart(as, L"   ") == L"やってほしいことが空です", L"assist: blank task");
        check(errorOfStart(as, L"x", L"nope") == L"提供元が読めません: nope", L"assist: unknown provider");
        check(errorOfStart(as, L"x", L"apple") == L"未実装: apple のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）", L"assist: apple tool call is unimplemented");
        check(errorOfStart(as, L"x", L"gemini") == L"未実装: gemini のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）", L"assist: gemini tool call is unimplemented (W-20)");
        check(errorOfStart(as, L"x", L"anthropic") == L"API キーが未設定です（M-x llm-set-api-key）", L"assist: missing API key");
        check(errorOfStart(as, L"x", L"ollama", std::nullopt, L"nosuch") == L"AI の組がありません: nosuch（default）", L"assist: missing preset lists existing ones");

        // 設定の操作（§4.2・§4.3）
        {
            nem::Value a = nem::Value::obj(); a.set(L"provider", nem::Value::string(L"ollama")); a.set(L"model", nem::Value::string(L"qwen"));
            check(ed.registry.call(L"llm-select-provider", a) == nem::Value::string(L"ollama:qwen") && settings.model(Provider::Ollama) == L"qwen",
                  L"assist: llm-select-provider sets provider and model");
            nem::Value b = nem::Value::obj(); b.set(L"provider", nem::Value::string(L"ollama"));
            ed.registry.call(L"llm-select-provider", b);
            check(settings.model(Provider::Ollama) == L"qwen", L"assist: llm-select-provider without model leaves the model alone");
            nem::Value bad = nem::Value::obj(); bad.set(L"provider", nem::Value::string(L"zzz"));
            bool e = false;
            try { ed.registry.call(L"llm-select-provider", bad); } catch (const nem::NemError& x) { e = x.message == L"知らない提供元: zzz"; }
            check(e, L"assist: llm-select-provider unknown provider");
            nem::Value m = nem::Value::obj(); m.set(L"model", nem::Value::string(L"llama3"));
            check(ed.registry.call(L"llm-set-model", m) == nem::Value::string(L"ollama:llama3"), L"assist: llm-set-model");
            nem::Value empty = nem::Value::obj(); empty.set(L"model", nem::Value::string(L""));
            ed.registry.call(L"llm-set-model", empty);
            check(!settings.hasExplicitModel(Provider::Ollama), L"assist: llm-set-model with empty resets to the default");
        }

        // ai の往復: ollama が insert を呼び、次の往復で本文だけ返す
        std::atomic<int> calls{0};
        http.transport = [&calls](const HttpRequest& r) {
            int n = ++calls;
            if (n == 1) return okJson(R"({"message":{"role":"assistant","content":"入れます","tool_calls":[{"function":{"name":"insert","arguments":{"text":"hi"}}},{"function":{"name":"call-command","arguments":{"name":"llm-set-api-key"}}},{"function":{"name":"no-such-tool","arguments":{}}},{"function":{"name":"insert","arguments":{"text":1.5}}}]}})");
            (void)r;
            return okJson(R"({"message":{"role":"assistant","content":"できました"}})");
        };
        {
            bool finished = false;
            as.onAgentFinished = [&finished]() { finished = true; };
            nem::Buffer& scratch = ed.currentBuffer();
            scratch.setText(L"");
            check(errorOfStart(as, L"hi と入れて", L"ollama", L"m1") == L"", L"assist: ai starts");
            check(as.agentRunning(), L"assist: ai is running after start");
            check(errorOfStart(as, L"again", L"ollama") != L"", L"assist: second ai while running is an error");
            nem::Value st = ed.registry.call(L"ai-status");
            check(st.get(L"running") && st.get(L"running")->isBool() && st.get(L"running")->b, L"assist: ai-status while running has running:true");

            bool done = pump.until([&]() { return finished; });
            check(done && !as.agentRunning(), L"assist: ai finishes");
            check(calls.load() == 2, L"assist: two round trips (tool calls then final text)");
            check(scratch.text() == L"hi", L"assist: insert tool wrote into the buffer");

            // 見出しのツール数は、組の道具のうち登録簿にあって実装済み（never を除く）のもの
            size_t toolCount = 0;
            for (const auto& n : fallbackPreset().tools) {
                const nem::Command* c = ed.registry.find(n);
                if (c && c->implemented && !isNeverCommand(n)) ++toolCount;
            }
            nem::Buffer* ai = ed.findBuffer(L"*AI*");
            std::wstring t = ai ? ai->text() : L"";
            check(ai && contains(t, L"# AI（ollama:m1・組 default・ツール " + std::to_wstring(toolCount) + L" 個）12:00:00") && contains(t, L"> hi と入れて"),
                  L"assist: *AI* heading written");
            check(contains(t, L"入れます") && contains(t, L"### 1. `insert`") && contains(t, L"```json"), L"assist: *AI* shows the model text and the tool call");
            check(contains(t, L"llm-set-api-key") && contains(t, L"no-such-tool") && contains(t, L"**失敗**"), L"assist: never command / unknown tool are reported as failures");
            check(contains(t, L"できました") && contains(t, L"**完了**（ツールの呼び出し 4 回）"), L"assist: *AI* ending with the tool call count");
            // ai.md §4: 終了後は {running:false, steps, provider, model}（最後に始めたもの）。running が false であることを見る
            const nem::Value aiSt = ed.registry.call(L"ai-status");
            const nem::Value* aiRunning = aiSt.get(L"running");
            check(aiRunning && aiRunning->isBool() && !aiRunning->b, L"assist: ai-status after finish has running:false");
            check(as.agentSteps() == 2, L"assist: agentSteps counts the round trips");
        }

        // ai-stop: 走っている途中で止める（1 往復目の応答を返さない transport）
        {
            // transport は別スレッド（detached）で走るので、印はスコープを越えて生きる shared_ptr に持つ
            auto release = std::make_shared<std::atomic<bool>>(false);
            http.transport = [release](const HttpRequest&) {
                while (!release->load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                return okJson(R"({"message":{"role":"assistant","content":"遅れて"}})");
            };
            bool finished = false;
            as.onAgentFinished = [&finished]() { finished = true; };
            check(errorOfStart(as, L"止める", L"ollama") == L"", L"assist: ai starts (for stop)");
            ed.registry.call(L"ai-stop");
            *release = true;
            pump.until([&]() { return finished; }, 3000);
            check(!as.agentRunning(), L"assist: ai-stop stops the agent");
            nem::Buffer* ai = ed.findBuffer(L"*AI*");
            check(ai && contains(ai->text(), L"**止まりました**"), L"assist: *AI* records the stop");
            // 止めた後に届いた応答は捨てられる（本文を書かない）
            check(ai && !contains(ai->text(), L"遅れて"), L"assist: late response after stop is dropped");
        }

        std::filesystem::remove(settingsPath);
        http.cancelAll();
    }

    // ---- Ollama の実往復: localhost:11434 に繋がるときだけ（繋がらなければ検査しない＝未確認） ----
    {
        // Dispatcher は detached スレッドから呼ばれるので、Pump はスコープを越えて生きる shared_ptr に持つ
        auto pump = std::make_shared<Pump>();
        Http http([pump](std::function<void()> f) { pump->post(std::move(f)); });
        HttpRequest r;
        r.method = L"GET";
        r.url = L"http://localhost:11434/api/tags";
        r.timeoutSeconds = 2;
        auto got = std::make_shared<bool>(false);
        auto reachable = std::make_shared<bool>(false);
        http.sendAsync(r, [got, reachable](const HttpResult& res) { *reachable = res.ok && res.response.status == 200; *got = true; });
        pump->until([&]() { return *got; }, 2500);
        if (*got && *reachable) {
            LLMSettings settings(L"");
            settings.setInMemory(L"llm.provider", L"ollama");
            Secrets secrets(L"app.nem.win.test/");
            LLMClient llm(settings, secrets, http);
            auto listed = std::make_shared<bool>(false);
            auto listOk = std::make_shared<bool>(false);
            auto models = std::make_shared<std::vector<std::wstring>>();
            llm.listModels(Provider::Ollama, [listed, listOk, models](bool ok, std::vector<std::wstring> ms, std::wstring) {
                *listOk = ok; *models = std::move(ms); *listed = true;
            });
            pump->until([&]() { return *listed; }, 5000);
            check(*listed && *listOk, L"assist: ollama /api/tags round trip");
            // 生成の往復は、NEM_SELFTEST_LIVE_LLM=1 を明示したときだけ。モデルを空で渡すと既定の gemma4:31b-cloud が選ばれ、
            //   ローカルの ollama から外のクラウドへ中継される（検査が黙って外へ送らない・課金を起こさない）。
            if (environmentVariable(L"NEM_SELFTEST_LIVE_LLM") != std::optional<std::wstring>(L"1")) {
                std::wprintf(L"skip assist: ollama single-shot (外へ送り得るので NEM_SELFTEST_LIVE_LLM=1 のときだけ。未確認)\n");
            } else if (*listOk && !models->empty()) {
                auto done = std::make_shared<bool>(false);
                auto res = std::make_shared<TextResult>();
                // モデルは空（設定の値か既定のモデル）。短い答えを頼む
                llm.complete(Provider::Ollama, L"", L"Reply with exactly the word OK and nothing else.", L"OK",
                             [done, res](TextResult t) { *res = std::move(t); *done = true; });
                pump->until([&]() { return *done; }, 120000);
                check(*done && res->ok && !res->text.empty(), L"assist: ollama single-shot round trip (M-x llm の経路)");
            } else {
                std::wprintf(L"skip assist: ollama single-shot (モデルが無い。未確認)\n");
            }
        } else {
            std::wprintf(L"skip assist: ollama round trip (localhost:11434 に繋がらない。未確認)\n");
        }
        http.cancelAll();
    }
}

} // namespace nemtest
