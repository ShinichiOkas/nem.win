// NemAssist: M-x llm・siri・llm-*・ai・ai-stop・ai-status（ai.md §4〜§7）。
//   Win32 の窓・描画・WebView2 に依存しない。ミニバッファ・タイマー・窓への表示は AssistHost の差し込み口で受ける。
//   ネットワークは LLMClient（WinHTTP）。完了は Dispatcher でメインスレッドへ届く前提。
#pragma once

#include "NemAssist/LLM.h"
#include "NemCore/Editor.h"
#include "NemCore/Options.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem::assist {

// AI の組（§6）。system は始めるたびに呼ぶ（ctx: cwd・buffer）。
struct AIPreset {
    std::wstring name;
    std::wstring doc;
    std::vector<std::wstring> tools;
    std::function<std::wstring(const std::wstring& cwd, const std::wstring& buffer)> system;
};

// JS が無いときの組（§6.3）。cwd を埋める。
AIPreset fallbackPreset();

// 組の置き場への仮の口（AIPresets（JS の defineAIPreset）は別の役。main に揃ったら差し替える）。
struct AIPresetSource {
    std::function<std::optional<AIPreset>(const std::wstring& name)> find; // 無ければ nullopt
    std::function<std::vector<std::wstring>()> names;                      // ある組の名前（辞書順）
};

// ホストの差し込み口。無いものは「未実装」か黙って飛ばす（nem-agent は minibuffer を持たない）。
struct AssistHost {
    // 文字列を尋ねる。completions が空でなければ補完。requireMatch なら一致必須。答えが無い（C-g）なら nullopt。
    std::function<void(const std::wstring& prompt, std::vector<std::wstring> completions, bool requireMatch,
                       const std::wstring& history, std::function<void(std::optional<std::wstring>)> done)> readString;
    // 秘密入力（画面に出さない）。
    std::function<void(const std::wstring& prompt, std::function<void(std::optional<std::wstring>)> done)> readSecret;
    // いま別のミニバッファが開いているか（§4.3「一覧を待つあいだに別のミニバッファが開いていたら尋ねない」）。
    std::function<bool()> minibufferBusy;
    // ms 後にメインスレッドで呼ぶ（sleep-for を止めずに待つ）。無ければその場で呼ぶ。
    std::function<void(unsigned ms, std::function<void()> f)> setTimer;
    // バッファをどこかの窓に出す（*AI*・*LLM Models*）。無ければ何もしない。
    std::function<void(const std::wstring& bufferName)> displayBuffer;
    // HH:mm:ss（検査では固定の値に差し替える）。無ければ今の時刻。
    std::function<std::wstring()> clock;
};

// ツールの結果の文字列（§5.4）: 文字列はそのまま・null は ok・一番外の真偽は true／false・ほかは正規形の JSON。
std::wstring toolResultText(const nem::Value& v);
// 8000 文字を超えたら先頭 8000 文字＋「…（<全体> 文字のうち 8000 文字）」。
std::wstring truncateToolResult(const std::wstring& s, size_t limit = 8000);
// 外の口の never（remote-mcp.md）。call-command の中の name にも当てる。
bool isNeverCommand(const std::wstring& name);

// *AI* の書式（§5.5）。検査できるように関数で出す。
std::wstring aiHeading(const std::wstring& label, const std::wstring& preset, size_t toolCount, const std::wstring& hhmmss, const std::wstring& task);
std::wstring aiToolCallBlock(int index, const std::wstring& name, const std::wstring& argsJson);
std::wstring aiToolResultBlock(bool ok, const std::wstring& result);
std::wstring aiEnding(bool completed, int toolCalls, const std::wstring& reason);

class Assistant {
public:
    Assistant(nem::Editor& ed, nem::OptionRegistry* opts, LLMClient& llm, AssistHost host);
    ~Assistant();

    // 登録簿に llm・siri（未実装）・llm-select-provider・llm-set-model・llm-list-models・llm-set-api-key・ai・ai-stop・ai-status を載せる。
    //   keyboard-quit が登録済みなら本体を包み、走っている ai を止める（§5.1 の C-g）。
    void install();

    AIPresetSource presets; // 無ければ fallback（default だけ）

    // ---- ai ----
    // 始める（§5.1 の検査。誤りは NemError）。task 以外は省略可。
    void startAgent(const std::wstring& task, const std::optional<std::wstring>& provider,
                    const std::optional<std::wstring>& model, const std::optional<std::wstring>& preset);
    void stopAgent();                    // 走っていなければ NemError「走っている AI はありません」
    bool stopIfRunning();                // C-g から。走っていて止めたら true
    bool agentRunning() const;
    nem::Value agentStatus() const;      // {"running": false} または {running, steps, provider, model}
    int agentSteps() const;              // nem-agent の「<往復の回数> 往復」
    // 終わったとき（完了・失敗・止めた）に呼ぶ（nem-agent が主ループを抜けるため）。
    std::function<void()> onAgentFinished;

    // ---- llm（§4.1） ----
    void replaceRegionWithLLM(Provider p);

    // ---- 設定の操作（§4.2〜§4.5） ----
    std::wstring selectProvider(const std::wstring& provider, const std::optional<std::wstring>& model);
    std::wstring setModel(const std::wstring& model);
    void listModelsToBuffer();

    LLMClient& llm() { return llm_; }

private:
    struct Run;
    void appendToAILog(const std::wstring& text);
    void stepAgent(const std::shared_ptr<Run>& run);
    void executeTools(const std::shared_ptr<Run>& run, size_t index);
    void finishAgent(const std::shared_ptr<Run>& run, bool completed, const std::wstring& reason);
    std::optional<AIPreset> findPreset(const std::wstring& name, std::wstring* error) const;
    long long maxSteps() const;
    std::wstring presetOption() const;
    std::wstring now() const;
    // 提供元を尋ねる（空なら今のもの）。C-g・ミニバッファ無しは何もしない。
    void askProvider(const std::wstring& prompt, const std::function<void(Provider)>& done);
    // モデルを尋ねる（§4.3）。done(nullopt) は C-g など・done("") は空の答え（今のまま）。
    void askModelThenProceed(Provider p, const std::function<void(std::optional<std::wstring>)>& done);
    std::wstring warnNoKey(Provider p) const;

    nem::Editor& ed_;
    nem::OptionRegistry* opts_;
    LLMClient& llm_;
    AssistHost host_;
    std::shared_ptr<Run> run_;     // 走っているもの（終わっても最後のものを残す）
    unsigned generation_ = 0;      // 止めたあとの応答を捨てる
    unsigned llmGeneration_ = 0;   // M-x llm の中断用
    std::shared_ptr<bool> alive_;  // 破棄のあとに届くコールバック（タイマー・HTTP）を捨てる印
};

} // namespace nem::assist
