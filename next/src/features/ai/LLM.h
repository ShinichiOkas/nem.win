// NemAssist: 提供元（ai.md §1・§3・§5.3）。すべてネイティブ（WinHTTP）。外部 SDK は使わない。
//   提供元の名前は 6 つ（小文字）: apple ・ ollama ・ anthropic ・ openai ・ gemini ・ grok（補完の並びもこの順）。
//   設定は W-3: ~/.nem/llm.json（llm.provider・llm.model.<提供元>・llm.ollama.host。秘密は入れない）。
//   API キーは Secrets（資格情報マネージャー → 環境変数）。
#pragma once

#include "Http.h"
#include "Json.h"
#include "Secrets.h"
#include "nem/Base.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem::assist {

enum class Provider { Apple, Ollama, Anthropic, OpenAI, Gemini, Grok };

// 提供元の名前（小文字）。知らない名前は nullopt。
std::optional<Provider> providerFromName(const std::wstring& name);
std::wstring providerName(Provider p);
// 6 つの名前（仕様の順）。
const std::vector<std::wstring>& providerNames();

// 環境変数の名前（§2.1。左から）。鍵の要らない提供元は空。
std::vector<std::wstring> envKeyNames(Provider p);
inline bool needsKey(Provider p) { return !envKeyNames(p).empty(); }
// ツールコールに対応しているか（§5.1 の 4。apple・gemini は未実装）。
bool supportsToolCalls(Provider p);

// 設定（W-3）: ~/.nem/llm.json。読み書きは平らな object（"llm.provider": "anthropic" …）。
class LLMSettings {
public:
    // path が空なら nem::stateFilePath(LlmJson)（%USERPROFILE%\.nem\llm.json。NEM_HOME で差し替わる）。
    explicit LLMSettings(std::wstring path = L"");

    Provider provider() const;                     // 知らない値・無いときは apple
    void setProvider(Provider p);
    std::wstring model(Provider p) const;          // llm.model.<提供元> > 既定（無ければ空）
    // 既定モデルの引き先。コアは名前を持たない（AD-5: 同梱の ai-presets.js の設定項目 llm-default-models）
    std::function<std::wstring(Provider)> defaultModelFor;
    bool hasExplicitModel(Provider p) const;
    void setModel(Provider p, const std::wstring& m); // 空なら設定を消して既定に戻す
    std::wstring ollamaHost() const;               // llm.ollama.host > OLLAMA_HOST（http で始まらなければ http:// を前に）> http://localhost:11434

    // 読み直す・書く（書く先の親フォルダは作る）。
    void load();
    bool save() const;
    const std::wstring& path() const { return path_; }

    // 検査用: ファイルに触らず中身だけ差し替える。
    void setInMemory(const std::wstring& key, const std::wstring& value) { data_[key] = value; }

private:
    std::wstring path_;
    bool noFile_ = false; // 撮影の起動: ファイルに触らない
    std::map<std::wstring, std::wstring> data_;
};

// 表示名（§4.1）: apple → Siri、ollama → ollama:<model>（空なら ollama）、その他 → <提供元>:<model>。
std::wstring providerLabel(Provider p, const std::wstring& model);

// 文字列の変換（UTF-16 <-> UTF-8）。NemCore の Value と assist の Json の橋。
Json toJson(const nem::Value& v);
// 読めない（小数・NaN）ときは nullopt（§5.4「引数が読めません」）。
std::optional<nem::Value> toValue(const Json& j);

// ---- 単発の問い合わせ（§1.2。M-x llm が使う）と一覧（§1.3） ----

struct LLMConfig {
    Provider provider = Provider::Ollama;
    std::wstring model;                  // 空なら設定 > 既定
    std::optional<std::string> apiKey;   // 無ければ Secrets から引く
    std::wstring ollamaHost;             // 空なら設定から
};

// 要求の組み立て（検査できるように HTTP から分ける）。
//   stream=true のときは提供元のストリーミングの形（anthropic・openai・grok・gemini は SSE、ollama は NDJSON）。
HttpRequest buildCompletionRequest(const LLMConfig& c, const std::wstring& system, const std::wstring& prompt, bool stream);
HttpRequest buildListModelsRequest(const LLMConfig& c);

// 応答から本文を取る（§1.2 の表）。本文が無い・空なら error「応答に本文がありません」。anthropic の refusal も error。
struct TextResult { bool ok = false; std::wstring text; std::wstring error; };
TextResult parseCompletion(Provider p, const Json& j);
// 一覧（§1.3）。
std::vector<std::wstring> parseModelList(Provider p, const Json& j);

// ストリーミングの 1 事象（SSE の data、または ollama の 1 行）から本文の差分を取る。無ければ空。
std::wstring streamDelta(Provider p, const Json& event);

// LLM の口。設定と秘密を持ち、Http で送る。完了は Dispatcher（メインスレッド）で呼ぶ。
class LLMClient {
public:
    LLMClient(LLMSettings& settings, Secrets& secrets, Http& http);

    // 単発（system と prompt）。鍵が無ければ HTTP を送らずに誤り（§1.2）。ollama でモデルが空なら /api/tags の最初のモデル。
    //   onDelta を渡すとストリーミングで届くたびに差分を渡し、done は全文（つなげたもの）。
    void complete(Provider p, const std::wstring& model, const std::wstring& system, const std::wstring& prompt,
                  std::function<void(TextResult)> done, std::function<void(const std::wstring&)> onDelta = nullptr);

    void listModels(Provider p, std::function<void(bool ok, std::vector<std::wstring> models, std::wstring error)> done);

    // エージェントの 1 往復（§5.2）。body は buildAgentBody の出力。鍵・host は設定から差し込む。
    void agentRequest(Provider p, const std::wstring& model, const Json& body, std::function<void(JsonResult)> done);

    // 探す順どおりの API キー。
    std::optional<std::string> apiKey(Provider p) const;

    // 鍵が無いときの誤り（§1.2）: API キーが未設定です（M-x llm-set-api-key、または環境変数 <変数名を / でつないだもの>）
    static std::wstring missingKeyMessage(Provider p);

    LLMSettings& settings() { return settings_; }
    Secrets& secrets() { return secrets_; }
    Http& http() { return http_; }

private:
    LLMConfig config(Provider p, const std::wstring& model) const;
    LLMSettings& settings_;
    Secrets& secrets_;
    Http& http_;
};

// ---- ツールの宣言と往復の形（§5.3）。Agent が使う ----

// コマンドの宣言（commandSchemas() の 1 件: name・description・input_schema）を提供元の形へ。
//   anthropic: {name, description, input_schema}／ほか: {type: function, function: {name, description, parameters}}
//   gemini: {name, description, parameters}（functionDeclarations の 1 件。nem.mac は未実装・W-20）
Json toolDefinition(Provider p, const Json& schema);

struct ToolCall { std::string id; std::wstring name; Json args; };

// 応答から text と tool calls を読み、messages に足す assistant の発言を返す（§5.3 の表）。
struct AgentTurn { std::wstring text; std::vector<ToolCall> calls; Json assistantMessage; bool refused = false; };
AgentTurn parseAgentResponse(Provider p, const Json& j, int steps);

// エージェントの要求本体（§5.3）。
Json buildAgentBody(Provider p, const std::wstring& model, const std::wstring& system, const std::vector<Json>& messages,
                    const std::vector<Json>& tools);
HttpRequest buildAgentRequest(const LLMConfig& c, const Json& body);

// 初期の messages（§5.3）。
std::vector<Json> initialMessages(Provider p, const std::wstring& system, const std::wstring& task);

// ツールの結果（§5.3 の表）。anthropic は全部をまとめた 1 つの user 発言（呼ぶ側で collect）。
Json toolResultMessage(Provider p, const ToolCall& call, const std::wstring& result, bool isError);
Json anthropicToolResultsMessage(const std::vector<Json>& results);

} // namespace nem::assist
