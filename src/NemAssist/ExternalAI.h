// NemAssist: 外部ツールの状態の画面（W-28）の AI の 3 行（選んでいる提供元・ollama・クラウドの API キー）と、
//   失敗の文言に足す直し方。鍵の値は画面・ログ・エコーのどこにも出さない（有無と置き場の名前だけ）。
//   クラウドの API は呼ばない（鍵の有無だけを見る）。接続を確かめるのは、この PC（ループバック）の ollama だけ。
#pragma once

#include "NemAssist/LLM.h"
#include "NemCore/Editor.h"

#include <memory>
#include <string>

namespace nem::assist {

// この PC を指すホスト名か（localhost・127.x.x.x・::1・0.0.0.0）。
bool isLoopbackHost(const std::wstring& host);

// 画面に出してよい形の URL: 利用者名と合言葉（user:pass@）・問い合わせ（?…）を落とす。
std::wstring displayUrl(const std::wstring& url);

// 提供元の誤りの文言に、分かるときは直し方を足す（ollama は元の文言を前にそのまま残す。apple は言い替える）。
std::wstring explainProviderError(Provider p, const std::wstring& error, const std::wstring& ollamaHost);

// llm・ollama・llm-keys の行の調べ方を差す。alive が偽になった後は何も調べない。
void registerAssistantToolProbes(nem::Editor& ed, LLMClient& llm, std::weak_ptr<bool> alive);

} // namespace nem::assist
