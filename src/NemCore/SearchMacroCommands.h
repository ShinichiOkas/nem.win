// NemCore: 検索・置換・マクロ・レジスタ・ミニバッファ履歴を Editor（中核）に接続する口。Win32 の窓・描画に依存しない。
//   RegexSearch/QueryReplace/Macros/Registers/MinibufferHistory の各ホスト（仮の抽象）を Editor・Buffer・CommandRegistry で実装し、
//   registry.json の名前・引数・型で登録簿に載せる（台本 07・12・13・20・21）。
//   使い方: Editor を作った後に `auto extras = std::make_unique<SearchMacroExtras>(ed);`（Editor の構築には手を入れない）。
//   対話中（isearch・query-replace）のキーは、キーの処理の前に extras->handleKey(key) / handleText(text) へ渡す（true なら消費）。
#pragma once

#include "NemCore/Editor.h"
#include "NemCore/Macros.h"
#include "NemCore/MinibufferHistory.h"
#include "NemCore/QueryReplace.h"
#include "NemCore/RegexSearch.h"
#include "NemCore/Registers.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace nem {

// ---- 値の変換（中核の Value/Invocation ⇄ マクロの ArgValue/Invocation） ----
macro::ArgValue toArgValue(const Value& v);
Value toValue(const macro::ArgValue& a);
macro::Invocation toMacroInvocation(const Invocation& inv);
Invocation toCoreInvocation(const macro::Invocation& inv);
// マクロ（呼び出しの列）→ [{"args":{…},"name":"…"}, …]（kbd-macro-contents・list-kbd-macros の戻り値）
Value macroToValue(const macro::Macro& m);

class SearchMacroExtras : public search::ISearchHost, public replace::QueryReplaceHost, public registers::RegistersHost,
                          public history::HistoryHost, public macro::MacroHost {
public:
    explicit SearchMacroExtras(Editor& ed);

    Editor& editor() { return ed_; }

    search::ISearch isearch;
    replace::QueryReplace queryReplace;
    registers::Registers registers;
    history::MinibufferHistory history;
    macro::Macros macros;

    // ---- 対話中のキー・文字の取り次ぎ（Win32 側のキーの処理から呼ぶ）。処理したら true ----
    bool handleKey(const std::wstring& key);
    bool handleText(const std::wstring& text);
    // macroRepeatArmed_: C-x e（対話）の直後だけ真。次の 1 打が e ならもう一度流す（nem.mac Editor.macroRepeatArmed）。
    bool interacting() const { return isearch.active() || queryReplace.active() || macroRepeatArmed_; }

    // ---- Win32 側が差し込む口（無ければ何もしない／既定の値） ----
    std::function<void()> beepCallback;
    // 設定 savehist-mode（既定 true）
    std::function<bool()> savehistMode_;
    // ミニバッファ（履歴の M-p/M-n）。読んでいなければ currentHistoryName は nullopt を返す
    std::function<std::optional<std::wstring>()> currentHistoryName_;
    std::function<std::wstring()> minibufferText_;
    std::function<void(const std::wstring&)> setMinibufferText_;
    std::function<void(const std::wstring&)> flash_;

    // 起動時に ~/.nem/macros.json・history.json を読む。読めなかったものの文言（起動のまとめ用）を返す
    std::vector<std::wstring> loadState();

    // ---- ISearchHost / QueryReplaceHost / RegistersHost ----
    std::wstring text() override;
    int point() override;
    void setPoint(int p) override;
    void setMark(int p) override;
    void message(const std::wstring& s) override;
    void beep() override;
    void emit(const macro::Invocation& inv) override;
    std::optional<search::Range> activeRegion() override;
    void deactivateMark() override;
    bool readOnly() override;
    std::wstring bufferName() override;
    void replaceRange(search::Range r, const std::wstring& t) override;
    std::optional<search::Range> regionRange() override;
    void insertAt(int p, const std::wstring& t) override;
    int makeMarker(int p) override;
    std::optional<int> markerPosition(const std::wstring& buffer, int marker) override;
    bool hasBuffer(const std::wstring& name) override;
    void switchToBuffer(const std::wstring& name) override;

    // ---- HistoryHost ----
    bool savehistMode() override;
    std::wstring historyFile() override;
    std::optional<std::wstring> currentHistoryName() override;
    std::wstring minibufferText() override;
    void setMinibufferText(const std::wstring& s) override;
    void flash(const std::wstring& t) override;

    // ---- MacroHost ----
    void call(const macro::Invocation& inv) override;
    bool hasImplementedCommand(const std::wstring& name) override;
    void defineMacroCommand(const std::wstring& name, const macro::Macro& m) override;
    void removeMacroCommand(const std::wstring& name) override;
    std::wstring macrosFile() override;

private:
    void registerCommands();

    Editor& ed_;
    // レジスタの位置の目印（バッファの名前と目印。番号で引く）
    std::vector<std::pair<std::wstring, std::shared_ptr<Marker>>> markers_;
    std::function<void(const Invocation&)> previousObserver_;
    bool macroRepeatArmed_ = false; // C-x e（対話）の直後だけ真
};

} // namespace nem
