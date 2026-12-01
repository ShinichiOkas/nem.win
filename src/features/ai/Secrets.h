// NemAssist: API キーの保管（ai.md §2）。Windows の資格情報マネージャー（CRED_TYPE_GENERIC）。
//   TargetName = app.nem.win.llm/<提供元>・UserName = <提供元>・Comment = "nem LLM API key (<提供元>)"
//   Persist = CRED_PERSIST_LOCAL_MACHINE・CredentialBlob = 鍵の UTF-8
// 探す順（必須）: 資格情報マネージャー → 環境変数（提供元ごとの名前・左から）。空の値は無いものとみなす。
// 鍵の値は画面・ログ・*AI*・メッセージに出さない。JS は読めない（コアが差し込む）。
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace nem::assist {

// 対象名の前置き（検査では app.nem.win.test/ に差し替える）。
inline constexpr const wchar_t* kCredentialTargetPrefix = L"app.nem.win.llm/";

class Secrets {
public:
    explicit Secrets(std::wstring targetPrefix = kCredentialTargetPrefix) : prefix_(std::move(targetPrefix)) {}

    // 資格情報マネージャーから読む。無ければ nullopt（空の値も無いものとみなす）。
    std::optional<std::string> read(const std::wstring& provider) const;

    // 保存する。同じ対象名の項目は上書き。空の鍵は削除。成功で true。
    bool write(const std::wstring& provider, const std::string& keyUtf8) const;

    // 消す。無くても true（既に無い）。失敗で false。
    bool erase(const std::wstring& provider) const;

    // 探す順どおりに API キーを引く: 保管庫 → 環境変数（envNames は左から）。無ければ nullopt。
    std::optional<std::string> apiKey(const std::wstring& provider, const std::vector<std::wstring>& envNames) const;

    std::wstring targetName(const std::wstring& provider) const { return prefix_ + provider; }

private:
    std::wstring prefix_;
};

// 環境変数（UTF-16）を読む。無い・空なら nullopt。
std::optional<std::wstring> environmentVariable(const std::wstring& name);

// 試験の形だけの口（NEM_HOME と NEM_TEST_AI_ENDPOINT が両方あるときだけ値が返る）。この形では
//   Secrets は資格情報マネージャーに読み書きしない（このプロセスのメモリだけ）。
//   Http は 127.0.0.1 あてでない要求を <口>/<元のホスト><パス> に向ける。口が http://127.0.0.1:<ポート> でなければ何も送らない。
std::optional<std::wstring> testAiEndpoint();

} // namespace nem::assist
