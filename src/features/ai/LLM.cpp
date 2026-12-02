// NemAssist: 提供元ごとの要求と応答の形（ai.md §1・§3・§5.3）。
#include "LLM.h"

#include "nem/core/Persist.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace nem::assist {

namespace {

std::string w2u(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring u2w(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

// URL のパス部分の百分率符号化（gemini の <model>）。英数字と -_.~ だけ残す。
std::wstring percentEncodePath(const std::wstring& w) {
    std::string u = w2u(w);
    std::wstring out;
    const char* hex = "0123456789ABCDEF";
    for (unsigned char c : u) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<wchar_t>(c));
        } else {
            out.push_back(L'%');
            out.push_back(static_cast<wchar_t>(hex[c >> 4]));
            out.push_back(static_cast<wchar_t>(hex[c & 15]));
        }
    }
    return out;
}

constexpr const wchar_t* kAnthropicVersion = L"2026-10-21";

} // namespace

// ---- 提供元 ----

const std::vector<std::wstring>& providerNames() {
    static const std::vector<std::wstring> n = {L"apple", L"ollama", L"anthropic", L"openai", L"gemini", L"grok"};
    return n;
}

std::optional<Provider> providerFromName(const std::wstring& name) {
    // S-14（W-18）: 端末内モデルの提供元の別名。引数・llm.json に書ける。表示・補完の名前は apple のまま（共通仕様の名前は apple）
    if (name == L"local-os") return Provider::Apple;
    static const Provider all[] = {Provider::Apple, Provider::Ollama, Provider::Anthropic, Provider::OpenAI, Provider::Gemini, Provider::Grok};
    const auto& names = providerNames();
    for (size_t i = 0; i < names.size(); ++i) if (names[i] == name) return all[i];
    return std::nullopt;
}

std::wstring providerName(Provider p) { return providerNames()[static_cast<size_t>(p)]; }

std::vector<std::wstring> envKeyNames(Provider p) {
    switch (p) {
    case Provider::Anthropic: return {L"ANTHROPIC_API_KEY"};
    case Provider::OpenAI: return {L"OPENAI_API_KEY"};
    case Provider::Gemini: return {L"GEMINI_API_KEY", L"GOOGLE_API_KEY"};
    case Provider::Grok: return {L"XAI_API_KEY"};
    default: return {};
    }
}

bool supportsToolCalls(Provider p) {
    return p == Provider::Ollama || p == Provider::Anthropic || p == Provider::OpenAI || p == Provider::Grok;
}

std::wstring providerLabel(Provider p, const std::wstring& model) {
    if (p == Provider::Apple) return L"Siri";
    if (p == Provider::Ollama) return model.empty() ? L"ollama" : L"ollama:" + model;
    return providerName(p) + L":" + model;
}

// ---- 設定（W-3: ~/.nem/llm.json） ----

LLMSettings::LLMSettings(std::wstring path) : path_(std::move(path)) {
    if (path_.empty()) {
        // 撮影・検証の起動（NEM_SNAPSHOT）は ~/.nem を読みも書きもしない（files-state.md §1.1）
        noFile_ = nem::core::isSnapshotLaunch();
        path_ = nem::core::stateFilePath(nem::core::StateFile::LlmJson);
    }
    load();
}

void LLMSettings::load() {
    data_.clear();
    if (noFile_) return;
    std::ifstream f(std::filesystem::path(path_), std::ios::binary);
    if (!f) return;
    std::stringstream ss;
    ss << f.rdbuf();
    std::string text = ss.str();
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) text.erase(0, 3);
    bool ok = false;
    Json j = Json::parse(text, &ok);
    if (!ok || !j.isObject()) return;
    for (const auto& [k, v] : j.object) if (v.isString()) data_[u2w(k)] = u2w(v.s);
}

bool LLMSettings::save() const {
    if (noFile_) return true; // 撮影の起動は書かない（メモリ上の値だけ生きる）
    try { nem::core::ensureNemDirectory(); } catch (const nem::NemError&) { /* 下の書き込みの失敗で分かる */ }
    Json o = Json::obj();
    for (const auto& [k, v] : data_) o.set(w2u(k), Json::string(w2u(v)));
    std::error_code ec;
    std::filesystem::path p(path_);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << o.dump() << "\n";
    return static_cast<bool>(f);
}

Provider LLMSettings::provider() const {
    auto it = data_.find(L"llm.provider");
    if (it != data_.end()) if (auto p = providerFromName(it->second)) return *p;
    return Provider::Apple;
}

void LLMSettings::setProvider(Provider p) { data_[L"llm.provider"] = providerName(p); }

bool LLMSettings::hasExplicitModel(Provider p) const { return data_.count(L"llm.model." + providerName(p)) > 0; }

std::wstring LLMSettings::model(Provider p) const {
    auto it = data_.find(L"llm.model." + providerName(p));
    if (it != data_.end()) return it->second;
    return defaultModelFor ? defaultModelFor(p) : std::wstring();
}

void LLMSettings::setModel(Provider p, const std::wstring& m) {
    const std::wstring key = L"llm.model." + providerName(p);
    if (m.empty()) data_.erase(key); else data_[key] = m;
}

std::wstring LLMSettings::ollamaHost() const {
    auto it = data_.find(L"llm.ollama.host");
    if (it != data_.end() && !it->second.empty()) return it->second;
    if (auto e = environmentVariable(L"OLLAMA_HOST")) {
        return e->rfind(L"http", 0) == 0 ? *e : L"http://" + *e;
    }
    return L"http://localhost:11434";
}

// ---- Value <-> Json ----

Json toJson(const nem::Value& v) {
    switch (v.kind) {
    case nem::Value::Kind::Null: return Json::null();
    case nem::Value::Kind::Bool: return Json::boolean(v.b);
    case nem::Value::Kind::Int: return Json::integer(v.i);
    case nem::Value::Kind::String: return Json::string(w2u(v.s));
    case nem::Value::Kind::List: {
        Json a = Json::arr();
        for (const auto& x : v.list) a.array.push_back(toJson(x));
        return a;
    }
    case nem::Value::Kind::Object: {
        Json o = Json::obj();
        for (const auto& [k, x] : v.object) o.object[w2u(k)] = toJson(x);
        return o;
    }
    case nem::Value::Kind::Function: break;  // 関数は JSON に出ない
    }
    return Json::null();
}

std::optional<nem::Value> toValue(const Json& j) {
    switch (j.kind) {
    case Json::Kind::Null: return nem::Value::null();
    case Json::Kind::Bool: return nem::Value::boolean(j.b);
    case Json::Kind::Int: return nem::Value::integer(j.i);
    case Json::Kind::Double: return std::nullopt; // 数は整数だけ
    case Json::Kind::String: return nem::Value::string(u2w(j.s));
    case Json::Kind::Array: {
        std::vector<nem::Value> a;
        for (const auto& x : j.array) { auto v = toValue(x); if (!v) return std::nullopt; a.push_back(std::move(*v)); }
        return nem::Value::array(std::move(a));
    }
    case Json::Kind::Object: {
        nem::Value o = nem::Value::obj();
        for (const auto& [k, x] : j.object) { auto v = toValue(x); if (!v) return std::nullopt; o.set(u2w(k), std::move(*v)); }
        return o;
    }
    }
    return std::nullopt;
}

// ---- 要求の組み立て ----

namespace {

std::wstring openaiBase(Provider p) { return p == Provider::OpenAI ? L"https://api.openai.com/v1" : L"https://api.x.ai/v1"; }

std::string keyOf(const LLMConfig& c) { return c.apiKey ? *c.apiKey : std::string(); }

void setAuth(HttpRequest& r, const LLMConfig& c) {
    std::wstring key = u2w(keyOf(c));
    switch (c.provider) {
    case Provider::Anthropic:
        r.headers[L"x-api-key"] = key;
        r.headers[L"anthropic-version"] = kAnthropicVersion;
        break;
    case Provider::OpenAI:
    case Provider::Grok:
        r.headers[L"Authorization"] = L"Bearer " + key;
        break;
    case Provider::Gemini:
        r.headers[L"x-goog-api-key"] = key;
        break;
    default: break;
    }
}

Json textMessage(const char* role, const std::wstring& content) {
    return Json::obj({{"role", Json::string(role)}, {"content", Json::string(w2u(content))}});
}

} // namespace

HttpRequest buildCompletionRequest(const LLMConfig& c, const std::wstring& system, const std::wstring& prompt, bool stream) {
    HttpRequest r;
    r.method = L"POST";
    r.headers[L"Content-Type"] = L"application/json";
    const std::wstring model = c.model;
    Json body = Json::obj();
    switch (c.provider) {
    case Provider::Anthropic:
        r.url = L"https://api.anthropic.com/v1/messages";
        setAuth(r, c);
        // 拒否（stop_reason: refusal）のときサーバー側で別のモデルへ回す（単発だけ。§1.2）
        r.headers[L"anthropic-beta"] = L"server-side-fallback-2026-07-01";
        body = Json::obj({
            {"model", Json::string(w2u(model))},
            {"max_tokens", Json::integer(16000)},
            {"system", Json::string(w2u(system))},
            {"messages", Json::arr({textMessage("user", prompt)})},
            {"fallbacks", Json::string("default")},
        });
        if (stream) body.set("stream", Json::boolean(true));
        break;
    case Provider::OpenAI:
    case Provider::Grok:
        r.url = openaiBase(c.provider) + L"/chat/completions";
        setAuth(r, c);
        body = Json::obj({
            {"model", Json::string(w2u(model))},
            {"messages", Json::arr({textMessage("system", system), textMessage("user", prompt)})},
        });
        if (stream) body.set("stream", Json::boolean(true));
        break;
    case Provider::Gemini: {
        const std::wstring m = percentEncodePath(model);
        r.url = L"https://generativelanguage.googleapis.com/v1beta/models/" + m + (stream ? L":streamGenerateContent?alt=sse" : L":generateContent");
        setAuth(r, c);
        body = Json::obj({
            {"systemInstruction", Json::obj({{"parts", Json::arr({Json::obj({{"text", Json::string(w2u(system))}})})}})},
            {"contents", Json::arr({Json::obj({{"role", Json::string("user")},
                                               {"parts", Json::arr({Json::obj({{"text", Json::string(w2u(prompt))}})})}})})},
        });
        break;
    }
    case Provider::Ollama:
        r.url = c.ollamaHost + L"/api/chat";
        body = Json::obj({
            {"model", Json::string(w2u(model))},
            {"stream", Json::boolean(stream)},
            {"messages", Json::arr({textMessage("system", system), textMessage("user", prompt)})},
        });
        break;
    case Provider::Apple:
        r.url = L""; // apple は HTTP を使わない
        break;
    }
    r.body = body.dump();
    return r;
}

HttpRequest buildListModelsRequest(const LLMConfig& c) {
    HttpRequest r;
    r.method = L"GET";
    r.headers[L"Content-Type"] = L"application/json";
    switch (c.provider) {
    case Provider::Ollama: r.url = c.ollamaHost + L"/api/tags"; break;
    case Provider::Anthropic: r.url = L"https://api.anthropic.com/v1/models"; setAuth(r, c); break;
    case Provider::OpenAI:
    case Provider::Grok: r.url = openaiBase(c.provider) + L"/models"; setAuth(r, c); break;
    case Provider::Gemini: r.url = L"https://generativelanguage.googleapis.com/v1beta/models"; setAuth(r, c); break;
    case Provider::Apple: break;
    }
    return r;
}

// ---- 応答の読み ----

TextResult parseCompletion(Provider p, const Json& j) {
    TextResult out;
    std::string text;
    switch (p) {
    case Provider::Anthropic: {
        if (j.str("stop_reason") == "refusal") {
            std::string why;
            if (const Json* d = j.get("stop_details")) why = d->str("explanation");
            out.error = u2w("応答が拒否されました " + why);
            return out;
        }
        if (const Json* c = j.get("content"); c && c->isArray()) {
            for (const auto& b : c->array) if (b.str("type") == "text") text += b.str("text");
        }
        break;
    }
    case Provider::OpenAI:
    case Provider::Grok: {
        if (const Json* ch = j.get("choices"); ch && ch->isArray() && !ch->array.empty()) {
            if (const Json* m = ch->array[0].get("message")) text = m->str("content");
        }
        break;
    }
    case Provider::Gemini: {
        if (const Json* cs = j.get("candidates"); cs && cs->isArray() && !cs->array.empty()) {
            if (const Json* ct = cs->array[0].get("content")) {
                if (const Json* parts = ct->get("parts"); parts && parts->isArray()) {
                    for (const auto& x : parts->array) text += x.str("text");
                }
            }
        }
        break;
    }
    case Provider::Ollama:
        if (const Json* m = j.get("message")) text = m->str("content");
        break;
    case Provider::Apple: break;
    }
    std::wstring w = trim(u2w(text));
    if (w.empty()) { out.error = u2w("応答に本文がありません"); return out; }
    out.ok = true;
    out.text = std::move(w);
    return out;
}

std::vector<std::wstring> parseModelList(Provider p, const Json& j) {
    std::vector<std::wstring> out;
    if (p == Provider::Apple) return {L"system"};
    const Json* items = nullptr;
    if (p == Provider::Ollama) {
        items = j.get("models");
    } else {
        items = j.get("data");
        if (!items) items = j.get("models");
    }
    if (!items || !items->isArray()) return out;
    for (const auto& it : items->array) {
        std::string id;
        if (p == Provider::Ollama) {
            id = it.str("name");
        } else {
            id = it.str("id");
            if (id.empty()) id = it.str("name");
        }
        if (id.empty()) continue;
        if (id.rfind("models/", 0) == 0) id.erase(0, 7);
        out.push_back(u2w(id));
    }
    return out;
}

std::wstring streamDelta(Provider p, const Json& e) {
    std::string t;
    switch (p) {
    case Provider::Anthropic:
        if (e.str("type") == "content_block_delta") if (const Json* d = e.get("delta")) if (d->str("type") == "text_delta") t = d->str("text");
        break;
    case Provider::OpenAI:
    case Provider::Grok:
        if (const Json* ch = e.get("choices"); ch && ch->isArray() && !ch->array.empty())
            if (const Json* d = ch->array[0].get("delta")) t = d->str("content");
        break;
    case Provider::Gemini:
        if (const Json* cs = e.get("candidates"); cs && cs->isArray() && !cs->array.empty())
            if (const Json* ct = cs->array[0].get("content"))
                if (const Json* parts = ct->get("parts"); parts && parts->isArray())
                    for (const auto& x : parts->array) t += x.str("text");
        break;
    case Provider::Ollama:
        if (const Json* m = e.get("message")) t = m->str("content");
        break;
    case Provider::Apple: break;
    }
    return u2w(t);
}

// ---- LLMClient ----

LLMClient::LLMClient(LLMSettings& settings, Secrets& secrets, Http& http) : settings_(settings), secrets_(secrets), http_(http) {}

std::optional<std::string> LLMClient::apiKey(Provider p) const {
    if (!needsKey(p)) return std::nullopt;  // 鍵の要らない提供元では資格情報マネージャーを読まない
    return secrets_.apiKey(providerName(p), envKeyNames(p));
}

std::wstring LLMClient::missingKeyMessage(Provider p) {
    std::wstring envs;
    for (const auto& e : envKeyNames(p)) { if (!envs.empty()) envs += L"/"; envs += e; }
    return u2w("API キーが未設定です（M-x llm-set-api-key、または環境変数 ") + envs + u2w("）");
}

LLMConfig LLMClient::config(Provider p, const std::wstring& model) const {
    LLMConfig c;
    c.provider = p;
    c.model = model.empty() ? settings_.model(p) : model;
    c.apiKey = apiKey(p);
    c.ollamaHost = settings_.ollamaHost();
    return c;
}

void LLMClient::listModels(Provider p, std::function<void(bool, std::vector<std::wstring>, std::wstring)> done) {
    if (p == Provider::Apple) { if (done) done(true, {L"system"}, L""); return; }
    LLMConfig c = config(p, L"");
    HttpRequest req = buildListModelsRequest(c);
    http_.sendAsync(req, [p, done](HttpResult r) {
        JsonResult jr = toJsonResult(r);
        if (!jr.ok) { if (done) done(false, {}, u2w(jr.error)); return; }
        if (done) done(true, parseModelList(p, jr.value), L"");
    });
}

void LLMClient::agentRequest(Provider p, const std::wstring& model, const Json& body, std::function<void(JsonResult)> done) {
    LLMConfig c = config(p, model);
    HttpRequest req = buildAgentRequest(c, body);
    http_.sendAsync(req, [done](HttpResult r) {
        if (done) done(toJsonResult(r));
    });
}

void LLMClient::complete(Provider p, const std::wstring& model, const std::wstring& system, const std::wstring& prompt,
                         std::function<void(TextResult)> done, std::function<void(const std::wstring&)> onDelta) {
    auto fail = [done](std::wstring msg) {
        TextResult r; r.error = std::move(msg);
        if (done) done(std::move(r));
    };
    if (p == Provider::Apple) { fail(u2w("Apple Intelligence が使えません（Windows には端末内モデルの口がありません。M-x llm-select-provider で提供元を選んでください）")); return; }
    if (needsKey(p) && !apiKey(p)) { fail(missingKeyMessage(p)); return; }

    std::wstring m = model.empty() ? settings_.model(p) : model;
    // ollama でモデル名が空なら /api/tags の最初のモデルを使う
    if (p == Provider::Ollama && m.empty()) {
        listModels(p, [this, p, system, prompt, done, onDelta, fail](bool ok, std::vector<std::wstring> ms, std::wstring err) {
            if (!ok) { fail(err); return; }
            if (ms.empty()) { fail(u2w("Ollama にモデルがありません（ollama pull で入れる）")); return; }
            complete(p, ms[0], system, prompt, done, onDelta);
        });
        return;
    }

    if (m.empty()) {
        fail(u2w("モデルが決まっていません: ") + providerName(p) + u2w("（M-x llm-set-model、または設定項目 llm-default-models）"));
        return;
    }

    LLMConfig c = config(p, m);
    const bool stream = static_cast<bool>(onDelta);
    HttpRequest req = buildCompletionRequest(c, system, prompt, stream);
    if (!stream) {
        http_.sendAsync(req, [p, done, fail](HttpResult r) {
            JsonResult jr = toJsonResult(r);
            if (!jr.ok) { fail(u2w(jr.error)); return; }
            TextResult t = parseCompletion(p, jr.value);
            if (done) done(std::move(t));
        });
        return;
    }
    // ストリーミング: 塊を行に切り、事象ごとに差分を渡す。全文は最後にまとめる。
    struct State { SseParser sse; std::string ndjson; std::wstring all; };
    auto st = std::make_shared<State>();
    auto onEvent = [st, p, onDelta](const std::string& data) {
        if (data.empty() || data == "[DONE]") return;
        bool ok = false;
        Json j = Json::parse(data, &ok);
        if (!ok) return;
        std::wstring d = streamDelta(p, j);
        if (d.empty()) return;
        st->all += d;
        if (onDelta) onDelta(d);
    };
    http_.sendStreaming(req,
        [st, p, onEvent](std::string chunk) {
            if (p == Provider::Ollama) {
                // NDJSON: 1 行 1 事象
                st->ndjson += chunk;
                size_t start = 0;
                for (;;) {
                    size_t nl = st->ndjson.find('\n', start);
                    if (nl == std::string::npos) break;
                    onEvent(st->ndjson.substr(start, nl - start));
                    start = nl + 1;
                }
                st->ndjson.erase(0, start);
            } else {
                for (const auto& d : st->sse.feed(chunk)) onEvent(d);
            }
        },
        [st, p, onEvent, done, fail](HttpResult r) {
            if (p == Provider::Ollama) { if (!st->ndjson.empty()) onEvent(st->ndjson); }
            else for (const auto& d : st->sse.finish()) onEvent(d);
            if (!r.ok) { fail(u2w(r.error)); return; }
            std::wstring text = trim(st->all);
            TextResult t;
            if (text.empty()) { t.error = u2w("応答に本文がありません"); }
            else { t.ok = true; t.text = std::move(text); }
            if (done) done(std::move(t));
        });
}

// ---- ツールの宣言と往復の形 ----

Json toolDefinition(Provider p, const Json& schema) {
    std::string name = schema.str("name");
    std::string desc = schema.str("description");
    const Json* input = schema.get("input_schema");
    Json params = input ? *input : Json::obj({{"type", Json::string("object")}});
    switch (p) {
    case Provider::Anthropic:
        return Json::obj({{"name", Json::string(name)}, {"description", Json::string(desc)}, {"input_schema", params}});
    case Provider::Gemini:
        return Json::obj({{"name", Json::string(name)}, {"description", Json::string(desc)}, {"parameters", params}});
    default:
        return Json::obj({{"type", Json::string("function")},
                          {"function", Json::obj({{"name", Json::string(name)}, {"description", Json::string(desc)}, {"parameters", params}})}});
    }
}

std::vector<Json> initialMessages(Provider p, const std::wstring& system, const std::wstring& task) {
    switch (p) {
    case Provider::Ollama:
    case Provider::OpenAI:
    case Provider::Grok:
        return {textMessage("system", system), textMessage("user", task)};
    default:
        return {textMessage("user", task)};
    }
}

Json buildAgentBody(Provider p, const std::wstring& model, const std::wstring& system, const std::vector<Json>& messages,
                    const std::vector<Json>& tools) {
    Json body = Json::obj();
    body.set("model", Json::string(w2u(model)));
    body.set("messages", Json::arr(messages));
    body.set("tools", Json::arr(tools));
    switch (p) {
    case Provider::Ollama: body.set("stream", Json::boolean(false)); break;
    case Provider::Anthropic:
        body.set("max_tokens", Json::integer(16000));
        body.set("system", Json::string(w2u(system)));
        // 単発と違い anthropic の fallbacks は付けない（§5.2）
        break;
    default: break;
    }
    return body;
}

HttpRequest buildAgentRequest(const LLMConfig& c, const Json& body) {
    HttpRequest r;
    r.method = L"POST";
    r.headers[L"Content-Type"] = L"application/json";
    switch (c.provider) {
    case Provider::Ollama: r.url = c.ollamaHost + L"/api/chat"; break;
    case Provider::Anthropic: r.url = L"https://api.anthropic.com/v1/messages"; setAuth(r, c); break;
    case Provider::OpenAI:
    case Provider::Grok: r.url = openaiBase(c.provider) + L"/chat/completions"; setAuth(r, c); break;
    default: break;
    }
    r.body = body.dump();
    return r;
}

// nem.generate（GenerateFormat.h）の URL と認証。gemini は generateContent（文章だけ）、ほかは M-x ai と同じ口。
HttpRequest buildGenerateRequest(const LLMConfig& c, const Json& body) {
    if (c.provider == Provider::Gemini) {
        HttpRequest r;
        r.method = L"POST";
        r.headers[L"Content-Type"] = L"application/json";
        r.url = L"https://generativelanguage.googleapis.com/v1beta/models/" + percentEncodePath(c.model) + L":generateContent";
        setAuth(r, c);
        r.body = body.dump();
        return r;
    }
    return buildAgentRequest(c, body);
}

AgentTurn parseAgentResponse(Provider p, const Json& j, int steps) {
    AgentTurn t;
    switch (p) {
    case Provider::Ollama: {
        const Json* m = j.get("message");
        Json msg = m ? *m : Json::obj();
        t.text = u2w(msg.str("content"));
        if (const Json* tc = msg.get("tool_calls"); tc && tc->isArray()) {
            int i = 0;
            for (const auto& c : tc->array) {
                const Json* f = c.get("function");
                ToolCall call;
                call.id = c.str("id");
                if (call.id.empty()) call.id = "call_" + std::to_string(steps) + "_" + std::to_string(i);
                call.args = Json::obj();
                if (f) {
                    call.name = u2w(f->str("name"));
                    if (const Json* a = f->get("arguments")) {
                        if (a->isObject()) call.args = *a;
                        else if (a->isString()) { bool ok = false; Json parsed = Json::parse(a->s, &ok); if (ok && parsed.isObject()) call.args = parsed; }
                    }
                }
                t.calls.push_back(std::move(call));
                ++i;
            }
        }
        // message をそのまま（空なら {"role":"assistant","content":text}）
        t.assistantMessage = msg.object.empty() ? textMessage("assistant", t.text) : msg;
        break;
    }
    case Provider::Anthropic: {
        if (j.str("stop_reason") == "refusal") { t.refused = true; return t; }
        Json blocks = Json::arr();
        std::string text;
        if (const Json* c = j.get("content"); c && c->isArray()) {
            blocks = *c;
            for (const auto& b : c->array) {
                const std::string type = b.str("type");
                if (type == "text") text += b.str("text");
                if (type == "tool_use") {
                    ToolCall call;
                    call.id = b.str("id");
                    call.name = u2w(b.str("name"));
                    const Json* in = b.get("input");
                    call.args = (in && in->isObject()) ? *in : Json::obj();
                    t.calls.push_back(std::move(call));
                }
            }
        }
        t.text = u2w(text);
        t.assistantMessage = Json::obj({{"role", Json::string("assistant")}, {"content", blocks}});
        break;
    }
    case Provider::OpenAI:
    case Provider::Grok: {
        Json msg = Json::obj();
        if (const Json* ch = j.get("choices"); ch && ch->isArray() && !ch->array.empty()) {
            if (const Json* m = ch->array[0].get("message")) msg = *m;
        }
        t.text = u2w(msg.str("content"));
        if (const Json* tc = msg.get("tool_calls"); tc && tc->isArray()) {
            for (const auto& c : tc->array) {
                const Json* f = c.get("function");
                ToolCall call;
                call.id = c.str("id");
                call.args = Json::obj();
                if (f) {
                    call.name = u2w(f->str("name"));
                    std::string s = f->str("arguments");
                    if (s.empty()) s = "{}";
                    bool ok = false;
                    Json parsed = Json::parse(s, &ok);
                    if (ok && parsed.isObject()) call.args = parsed; // 読めなければ {}
                }
                t.calls.push_back(std::move(call));
            }
        }
        t.assistantMessage = msg;
        break;
    }
    default: break;
    }
    return t;
}

Json toolResultMessage(Provider p, const ToolCall& call, const std::wstring& result, bool isError) {
    const std::string content = w2u(result);
    switch (p) {
    case Provider::Anthropic:
        // 全部の結果を 1 つの user 発言にまとめるので、ここでは tool_result ブロックを返す
        return Json::obj({{"type", Json::string("tool_result")}, {"tool_use_id", Json::string(call.id)},
                          {"content", Json::string(content)}, {"is_error", Json::boolean(isError)}});
    case Provider::Ollama:
        return Json::obj({{"role", Json::string("tool")}, {"content", Json::string(content)}, {"tool_name", Json::string(w2u(call.name))}});
    default:
        return Json::obj({{"role", Json::string("tool")}, {"tool_call_id", Json::string(call.id)}, {"content", Json::string(content)}});
    }
}

Json anthropicToolResultsMessage(const std::vector<Json>& results) {
    return Json::obj({{"role", Json::string("user")}, {"content", Json::arr(results)}});
}

} // namespace nem::assist
