// NemAssist: nem.generate の提供元ごとの形（GenerateFormat.h）。
#include "GenerateFormat.h"

namespace nem::assist {

namespace {

const std::vector<Json>& listOf(const Json* j) {
    static const std::vector<Json> none;
    return (j && j->isArray()) ? j->array : none;
}

Json argsObject(const Json* a) {
    if (a && a->isObject()) return *a;
    return Json::obj();
}

const std::vector<Json>& callsOf(const Json& m) { return listOf(m.get("toolCalls")); }

bool isTool(const Json& m) { return m.str("role") == "tool"; }

Json textMsg(const std::string& role, const std::string& content) {
    return Json::obj({{"role", Json::string(role)}, {"content", Json::string(content)}});
}

std::optional<long long> intOf(const Json* j) {
    if (!j) return std::nullopt;
    if (j->isInt()) return j->i;
    if (j->isDouble()) return static_cast<long long>(j->d);
    return std::nullopt;
}

} // namespace

Json buildGenerateBody(Provider p, const std::string& model, const std::string& system, const Json& messages,
                       const std::vector<Json>& tools, std::optional<long long> maxTokens) {
    const std::vector<Json>& ms = listOf(&messages);
    Json body = Json::obj();
    switch (p) {
    case Provider::Ollama: {
        std::vector<Json> out;
        if (!system.empty()) out.push_back(textMsg("system", system));
        for (const Json& m : ms) {
            const std::string role = m.str("role");
            if (role == "tool") {
                out.push_back(Json::obj({{"role", Json::string("tool")}, {"content", Json::string(m.str("content"))},
                                         {"tool_name", Json::string(m.str("name"))}}));
            } else if (role == "assistant" && !callsOf(m).empty()) {
                std::vector<Json> calls;
                for (const Json& c : callsOf(m))   // id は送らない（ollama の応答に id は無い）
                    calls.push_back(Json::obj({{"function", Json::obj({{"name", Json::string(c.str("name"))}, {"arguments", argsObject(c.get("arguments"))}})}}));
                out.push_back(Json::obj({{"role", Json::string("assistant")}, {"content", Json::string(m.str("content"))}, {"tool_calls", Json::arr(calls)}}));
            } else {
                out.push_back(textMsg(role, m.str("content")));
            }
        }
        body.set("model", Json::string(model));
        body.set("stream", Json::boolean(false));
        body.set("messages", Json::arr(out));
        if (!tools.empty()) body.set("tools", Json::arr(tools));
        if (maxTokens) body.set("options", Json::obj({{"num_predict", Json::integer(*maxTokens)}}));
        break;
    }
    case Provider::OpenAI:
    case Provider::Grok: {
        std::vector<Json> out;
        if (!system.empty()) out.push_back(textMsg("system", system));
        for (const Json& m : ms) {
            const std::string role = m.str("role");
            if (role == "tool") {
                out.push_back(Json::obj({{"role", Json::string("tool")}, {"tool_call_id", Json::string(m.str("toolCallId"))},
                                         {"content", Json::string(m.str("content"))}}));
            } else if (role == "assistant" && !callsOf(m).empty()) {
                std::vector<Json> calls;
                for (const Json& c : callsOf(m))   // arguments は JSON の文字列
                    calls.push_back(Json::obj({{"id", Json::string(c.str("id"))}, {"type", Json::string("function")},
                                               {"function", Json::obj({{"name", Json::string(c.str("name"))},
                                                                       {"arguments", Json::string(argsObject(c.get("arguments")).dump())}})}}));
                out.push_back(Json::obj({{"role", Json::string("assistant")}, {"content", Json::string(m.str("content"))}, {"tool_calls", Json::arr(calls)}}));
            } else {
                out.push_back(textMsg(role, m.str("content")));
            }
        }
        body.set("model", Json::string(model));
        body.set("messages", Json::arr(out));
        if (!tools.empty()) body.set("tools", Json::arr(tools));
        if (maxTokens) body.set(p == Provider::OpenAI ? "max_completion_tokens" : "max_tokens", Json::integer(*maxTokens));
        break;
    }
    case Provider::Anthropic: {
        std::vector<Json> out;
        for (size_t i = 0; i < ms.size(); ++i) {
            const Json& m = ms[i];
            const std::string role = m.str("role");
            if (role == "tool") {
                // 連続する tool は 1 つの user 発言（tool_result のブロックの列）にまとめる
                std::vector<Json> blocks;
                for (; i < ms.size() && isTool(ms[i]); ++i) {
                    Json b = Json::obj({{"type", Json::string("tool_result")}, {"tool_use_id", Json::string(ms[i].str("toolCallId"))},
                                        {"content", Json::string(ms[i].str("content"))}});
                    const Json* e = ms[i].get("isError");
                    b.set("is_error", Json::boolean(e && e->isBool() && e->b));
                    blocks.push_back(std::move(b));
                }
                --i;
                out.push_back(Json::obj({{"role", Json::string("user")}, {"content", Json::arr(blocks)}}));
            } else if (role == "assistant" && !callsOf(m).empty()) {
                std::vector<Json> blocks;
                if (!m.str("content").empty()) blocks.push_back(Json::obj({{"type", Json::string("text")}, {"text", Json::string(m.str("content"))}}));
                for (const Json& c : callsOf(m))
                    blocks.push_back(Json::obj({{"type", Json::string("tool_use")}, {"id", Json::string(c.str("id"))},
                                                {"name", Json::string(c.str("name"))}, {"input", argsObject(c.get("arguments"))}}));
                out.push_back(Json::obj({{"role", Json::string("assistant")}, {"content", Json::arr(blocks)}}));
            } else {
                out.push_back(textMsg(role, m.str("content")));
            }
        }
        body.set("model", Json::string(model));
        body.set("max_tokens", Json::integer(maxTokens.value_or(16000)));
        if (!system.empty()) body.set("system", Json::string(system));
        body.set("messages", Json::arr(out));
        if (!tools.empty()) body.set("tools", Json::arr(tools));
        break;
    }
    case Provider::Gemini: {   // 文章だけ（ai.md §8・W-20: ツールは未決）
        std::vector<Json> contents;
        for (const Json& m : ms)
            contents.push_back(Json::obj({{"role", Json::string(m.str("role") == "assistant" ? "model" : "user")},
                                          {"parts", Json::arr({Json::obj({{"text", Json::string(m.str("content"))}})})}}));
        body.set("contents", Json::arr(contents));
        if (!system.empty()) body.set("systemInstruction", Json::obj({{"parts", Json::arr({Json::obj({{"text", Json::string(system)}})})}}));
        if (maxTokens) body.set("generationConfig", Json::obj({{"maxOutputTokens", Json::integer(*maxTokens)}}));
        break;
    }
    case Provider::Apple: break;
    }
    return body;
}

GenerateResult parseGenerateResponse(Provider p, const Json& j, const std::string& model, long long serial) {
    GenerateResult r;
    std::string text;
    std::vector<Json> calls;          // {id, name, arguments}
    std::string reason;               // 提供元の終わりの印
    std::optional<long long> inTok, outTok;
    auto addCall = [&](const std::string& id, const std::string& name, Json args) {
        calls.push_back(Json::obj({{"id", Json::string(id)}, {"name", Json::string(name)}, {"arguments", std::move(args)}}));
    };
    auto parseArgs = [](const Json* a) {   // 文字列なら JSON として読む（読めなければ {}）
        if (a && a->isObject()) return *a;
        if (a && a->isString()) {
            bool ok = false;
            Json parsed = Json::parse(a->s.empty() ? "{}" : a->s, &ok);
            if (ok && parsed.isObject()) return parsed;
        }
        return Json::obj();
    };
    switch (p) {
    case Provider::Ollama: {
        if (const Json* m = j.get("message")) {
            text = m->str("content");
            int i = 0;
            for (const Json& c : listOf(m->get("tool_calls"))) {
                const Json* f = c.get("function");
                // ollama の応答に id は無い。本体が作る（call_<通し番号>_<番号>）
                addCall("call_" + std::to_string(serial) + "_" + std::to_string(i++), f ? f->str("name") : "", f ? parseArgs(f->get("arguments")) : Json::obj());
            }
        }
        reason = j.str("done_reason");
        inTok = intOf(j.get("prompt_eval_count"));
        outTok = intOf(j.get("eval_count"));
        break;
    }
    case Provider::Anthropic: {
        reason = j.str("stop_reason");
        if (reason == "refusal") {
            std::string why;
            if (const Json* d = j.get("stop_details")) why = d->str("explanation");
            r.error = "応答が拒否されました " + why;
            return r;
        }
        for (const Json& b : listOf(j.get("content"))) {
            const std::string type = b.str("type");
            if (type == "text") text += b.str("text");
            else if (type == "tool_use") addCall(b.str("id"), b.str("name"), parseArgs(b.get("input")));
        }
        if (const Json* u = j.get("usage")) {
            inTok = intOf(u->get("input_tokens"));
            outTok = intOf(u->get("output_tokens"));
        }
        break;
    }
    case Provider::OpenAI:
    case Provider::Grok: {
        const Json* ch = j.get("choices");
        if (ch && ch->isArray() && !ch->array.empty()) {
            const Json& c0 = ch->array[0];
            reason = c0.str("finish_reason");
            if (const Json* m = c0.get("message")) {
                text = m->str("content");
                for (const Json& c : listOf(m->get("tool_calls"))) {
                    const Json* f = c.get("function");
                    addCall(c.str("id"), f ? f->str("name") : "", f ? parseArgs(f->get("arguments")) : Json::obj());
                }
            }
        }
        if (const Json* u = j.get("usage")) {
            inTok = intOf(u->get("prompt_tokens"));
            outTok = intOf(u->get("completion_tokens"));
        }
        break;
    }
    case Provider::Gemini: {
        const Json* cs = j.get("candidates");
        if (cs && cs->isArray() && !cs->array.empty()) {
            reason = cs->array[0].str("finishReason");
            if (const Json* ct = cs->array[0].get("content"))
                for (const Json& x : listOf(ct->get("parts"))) text += x.str("text");
        }
        if (const Json* u = j.get("usageMetadata")) {
            inTok = intOf(u->get("promptTokenCount"));
            outTok = intOf(u->get("candidatesTokenCount"));
        }
        break;
    }
    case Provider::Apple: break;
    }
    if (text.empty() && calls.empty()) { r.error = "応答に本文がありません"; return r; }

    // toolCalls が 1 つでもあれば tool_use（提供元の欄より先）。なければ提供元の印を 3 つに寄せる
    std::string stop;
    if (!calls.empty()) stop = "tool_use";
    else {
        switch (p) {
        case Provider::Ollama: stop = reason == "length" ? "max_tokens" : "end"; break;
        case Provider::Anthropic:
            stop = reason == "max_tokens" ? "max_tokens" : (reason == "end_turn" || reason == "stop_sequence" || reason.empty()) ? "end" : "other";
            break;
        case Provider::OpenAI:
        case Provider::Grok: stop = reason == "length" ? "max_tokens" : (reason == "stop" || reason.empty()) ? "end" : "other"; break;
        case Provider::Gemini: stop = reason == "MAX_TOKENS" ? "max_tokens" : (reason == "STOP" || reason.empty()) ? "end" : "other"; break;
        case Provider::Apple: stop = "end"; break;
        }
    }
    r.ok = true;
    r.response = Json::obj({{"text", Json::string(text)}, {"toolCalls", Json::arr(calls)}, {"stopReason", Json::string(stop)},
                            {"provider", Json::string(nem::wideToUtf8(providerName(p)))}, {"model", Json::string(model)}});
    if (inTok || outTok)
        r.response.set("usage", Json::obj({{"inputTokens", Json::integer(inTok.value_or(0))}, {"outputTokens", Json::integer(outTok.value_or(0))}}));
    return r;
}

} // namespace nem::assist
