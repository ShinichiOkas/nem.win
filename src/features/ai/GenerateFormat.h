// NemAssist: nem.generate（js-api §3.11・external/nem.mac/docs/spec/generate.md §2.2〜§2.4）の提供元ごとの形。
//   統一の messages（JS が渡した形）→ 提供元の要求の本体、提供元の応答 → {text, toolCalls, stopReason, provider, model, usage?}。
//   HTTP にも Editor にも依存しない（検査できるように分ける）。M-x ai（LLM.cpp の buildAgentBody ほか）とは別の入口で、履歴は統一の形のまま持つ。
#pragma once

#include "LLM.h"

namespace nem::assist {

// 統一の発言: {role: user|assistant|tool, content, toolCalls?: [{id, name, arguments}], toolCallId?, name?, isError?}
//   tools は提供元の形（toolDefinition の出力）。maxTokens が無ければ anthropic だけ 16000（ai.md §5.2）、ほかは送らない。
Json buildGenerateBody(Provider p, const std::string& model, const std::string& system, const Json& messages,
                       const std::vector<Json>& tools, std::optional<long long> maxTokens);

// URL と認証のヘッダ（LLM.cpp）。anthropic の fallbacks・anthropic-beta は付けない（ai.md §5.2 と同じ形）。
HttpRequest buildGenerateRequest(const LLMConfig& c, const Json& body);

struct GenerateResult {
    bool ok = false;
    std::string error;   // UTF-8。「応答が拒否されました …」「応答に本文がありません」
    Json response;       // {text, toolCalls, stopReason, provider, model, usage?}
};
// serial は ollama の id（call_<serial>_<i>）の通し番号。
GenerateResult parseGenerateResponse(Provider p, const Json& j, const std::string& model, long long serial);

} // namespace nem::assist
