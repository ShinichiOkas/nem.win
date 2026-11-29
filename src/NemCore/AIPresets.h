// NemCore: AI の組（preset）の登録簿（ai.md §6）。
// 組 = 名前・doc・使えるツール（コマンド名）・system（文字列か、ctx {cwd, buffer} を受けて文字列を返す関数）。
// LLM との通信・鍵・ツールの実行はここに無い（別の役）。Win32・WebView2 に依存しない。
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "NemCore/Value.h"

namespace nem {

// system の関数に渡す文脈（ai.md §6: ctx.cwd・ctx.buffer）
struct AIPresetContext {
    std::wstring cwd;
    std::wstring buffer; // 今のバッファの名前
};

// system の関数（JS 側の関数を束ねた呼び戻し）。文字列を返せなければ nullopt（→ `<name>: system は文字列を返す`）。
using AISystemFunction = std::function<std::optional<std::wstring>(const AIPresetContext&)>;

struct AIPreset {
    std::wstring name;
    std::wstring doc;
    std::vector<std::wstring> tools;          // コマンドの名前
    std::optional<std::wstring> systemText;   // system が文字列のとき
    AISystemFunction systemFunction;          // system が関数のとき

    // system を解く。関数が文字列を返さなければ NemError `<name>: system は文字列を返す`（開始の時点）。
    std::wstring resolveSystem(const AIPresetContext& ctx) const;

    // 組み込みの fallback（`default` が定義されていないときに使う。ai.md §6）
    static AIPreset fallback();

    // {name, doc, tools} の形（describe・一覧用。system は文字列なら載せ、関数なら "(function)"）
    Value toValue() const;
};

class AIPresets {
public:
    // nem.defineAIPreset({name, doc?, tools, system}) の中身。同じ名前は置き換える。
    //   誤り: `defineAIPreset: name と tools が要ります`・`defineAIPreset: system は文字列か関数`
    // spec の system が文字列ならそのまま。関数は JS 側が systemFunction に束ねて渡す（spec に "system" が無く systemFunction が空なら誤り）。
    void define(const Value& spec, AISystemFunction systemFunction = nullptr);
    // C++ から直接登録する。
    void define(AIPreset p);

    // 名前で引く。name が空なら option `ai-preset` の値（optionValue）、それも空なら "default"。
    // "default" が未定義なら fallback。それ以外の未定義は NemError `AI の組がありません: <name>（<ある組の名前を・でつないだもの>）`。
    AIPreset get(const std::wstring& name, const std::wstring& optionValue = L"") const;

    bool has(const std::wstring& name) const { return presets_.count(name) != 0; }
    const AIPreset* find(const std::wstring& name) const;
    // 定義されている組の名前（名前の順）。
    std::vector<std::wstring> names() const;
    std::size_t size() const { return presets_.size(); }

    // ツールの一覧を実際に使える物に絞る（ai.md: 無い・未実装のコマンドは黙って落とす。AI から呼べないコマンドも落とす）。
    // callable(name) はコマンドが登録済みで実装されているかを返す。
    static std::vector<std::wstring> usableTools(const std::vector<std::wstring>& tools, const std::function<bool(const std::wstring&)>& callable);
    // AI から決して呼べないコマンド（ai.md: save-buffers-kill-terminal・llm-set-api-key・ui-key-event・ui-mouse-event）
    static bool neverCallable(const std::wstring& command);

private:
    std::map<std::wstring, AIPreset> presets_;
};

} // namespace nem
