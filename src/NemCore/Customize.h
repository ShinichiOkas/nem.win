// NemCore: customize（*Customize* バッファ）。features.md §17・options-modes.md §1.6/§1.7。Win32 の窓・描画に依存しない。
// 設定項目と顔を並べて変え、custom.json へ保存する。状態は [既定]／[変更（未保存）]／[保存済み]。
// 設定項目の宣言と全体の値は Editor の OptionRegistry（Options.h）を正として読む・書く。保存・読み込みも OptionRegistry の口を呼ぶ。
// 顔は Editor の Faces（Faces.h。組み込みの顔と JS の setFace が入る登録簿）を正として読む・書く。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/Faces.h"
#include "NemCore/Options.h"
#include "NemCore/ShellCommand.h"
#include "NemCore/Value.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem {

class ExternalTools; // ExternalTools.h（外部ツールの状態の画面が読む）

// 顔の見た目（文字表記 `fg=<色> bg=<色> bold italic underline strike`。何も無ければ `default`）。
struct FaceSpec {
    std::optional<std::wstring> fg;  // `0`〜`255`・`#rrggbb`・`@名前`
    std::optional<std::wstring> bg;
    bool bold = false, italic = false, underline = false, strike = false;

    std::wstring text() const;
    bool operator==(const FaceSpec& o) const {
        return fg == o.fg && bg == o.bg && bold == o.bold && italic == o.italic && underline == o.underline && strike == o.strike;
    }
    // 文字表記を読む（`fg=` を省いた色も前景色）。読めない色は誤り「色が読めません: <語>（0〜255・#rrggbb・@link などのシステムの色）」。
    static FaceSpec parse(const std::wstring& text);
    // 色の語が読めるか。
    static bool colorOk(const std::wstring& word);
};

// 値の表示（項目の行）: 文字列は JSON の引用付き、ほかは t／nil／数／JSON。
std::wstring customizeValueText(const Value& v);

// 型に合わせて読む（integer は整数、boolean は t/true/yes/on/1 か nil/false/no/off/0、string はそのまま、ほかは JSON）。
// 読めなければ誤り。
Value parseOptionInput(const std::wstring& type, const std::wstring& input);

// 文字列の表示幅（全角は 2）。状態の列を 48 桁あたりにそろえるのに使う。
long long displayWidth(const std::wstring& s);

enum class CustomizeStatus { Default, Saved, Modified };
std::wstring customizeStatusText(CustomizeStatus s); // [既定]・[保存済み]・[変更（未保存）]

// 項目の行の 1 つ分（画面と項目の対応）。
struct CustomizeItem {
    bool isFace = false;
    std::wstring name;
    long long line = 0; // 項目の行（1 始まり）。説明の行は line+1
    bool isTool = false; // 外部ツールの状態の画面の行。name は設定の行なら項目の名前、見出しの行なら空
    long long wrapped = 0; // 外部ツールの状態の画面で、折り返した続きの行の数（続きも同じ項目）
};

// 外部ツールの状態の画面の折り返しの幅（桁。全角は 2）。nem は長い行を折り返さないので、直し方が右で切れないように本文の側で折る。
constexpr long long kToolsWrapColumns = 92;
// text を幅 columns で折る。2 行目以降は頭に indent を足す。切れ目は空白・句読点・括弧・区切り（\ ・）の所を選び、無ければ文字の境目。
std::vector<std::wstring> wrapColumns(const std::wstring& text, long long columns, const std::wstring& indent);

class CustomizeEngine {
public:
    // options は Editor の OptionRegistry（宣言と全体の値の正）、faces は Editor の顔の登録簿。どちらも CustomizeEngine より長生きであること。
    CustomizeEngine(EditorHost& host, OptionRegistry& options, Faces& faces);

    // ---- 項目・顔の表 ----
    // 設定項目の宣言は OptionRegistry のもの（define は OptionRegistry へ）。
    const OptionRegistry& options() const { return opts_; }
    const OptionDecl* findOption(const std::wstring& name) const { return opts_.find(name); }

    // 全体の値（無ければ既定値）。読む・書く・消すは OptionRegistry へ取り次ぐ（バッファごとの値は扱わない）。
    Value optionValue(const std::wstring& name) const;
    void setOptionValue(const std::wstring& name, const Value& v);
    void resetOption(const std::wstring& name);
    FaceSpec faceValue(const std::wstring& name) const;
    void setFaceValue(const std::wstring& name, const FaceSpec& f);
    void resetFace(const std::wstring& name);

    // ---- custom.json ----
    // OptionRegistry::customFilePath。無ければ <状態の置き場>\custom.json。
    std::wstring customJsonPath() const;
    // 撮影・検証の起動（NEM_SNAPSHOT）: custom.json を読まない・書かない（files-state.md §1.1）。
    void disablePersistence() { persist_ = false; }
    // OptionRegistry::saveOptions を呼ぶ（既定と違う全体の値＋未登録の値＋組み込みと違う顔）。戻り値は書いたパス。
    std::wstring saveOptions();
    // 読む（無ければ何もしない）。項目は OptionRegistry::loadCustomJsonText（型が合わない値は飛ばす）、@faces はここで読む。
    // 戻り値は起動のまとめに残す文言。
    std::vector<std::wstring> loadCustomJson();
    // 組み込みと違う顔（custom.json の @faces の形）。OptionRegistry::facesForSave に差す。
    Value facesCustomValue() const;
    // save-options が最後に書いた中身（[保存済み] の判定に使う）。
    const std::map<std::wstring, Value>& savedValues() const { return saved_; }

    // ---- 画面 ----
    // 本文を作る。group が空なら全部、"faces" なら顔だけ、option が非空なら 1 項目だけ。
    //   spans には本文に直接付ける顔（見出し・説明・状態と、顔の見本にはその顔そのもの）を返す。
    std::wstring render(const std::wstring& group, const std::wstring& option, std::vector<CustomizeItem>* items = nullptr,
                        std::vector<TextFaceSpan>* spans = nullptr) const;
    CustomizeStatus statusOf(const std::wstring& name) const;
    CustomizeStatus faceStatusOf(const std::wstring& name) const;

    // ---- コマンド ----
    Value customize();                              // *Customize*
    Value customizeGroup(const std::wstring& group); // *Customize Group: <群>*
    Value customizeOption(const std::wstring& name); // *Customize Option: <名前>*。無い名前は誤り
    Value customizeSet(const std::optional<std::wstring>& input); // RET。input が無ければ問いの文言を返す（真偽値は切り替え）
    Value customizeSave();
    Value customizeReset();
    Value customizeNext(long long count);
    Value customizePrevious(long long count) { return customizeNext(-count); }
    Value customizeRefresh();
    // ---- 外部ツールの状態（W-28） ----
    void setExternalTools(ExternalTools* tools) { tools_ = tools; }
    Value customizeExternalTools(); // *Customize External Tools*。開くたびに調べる
    // 画面の本文（tools が調べた結果をそのまま写す。ここでは調べない）。
    std::wstring renderExternalTools(std::vector<CustomizeItem>* items = nullptr, std::vector<TextFaceSpan>* spans = nullptr) const;
    // 裏の調べの結果が届いた: 開いている状態の画面だけを作り直す（ポイントは同じ項目に残す）。
    void refreshToolsView();

    void registerCommands(CommandRegistry& reg);

    // 開いている *Customize* 系のバッファを全部作り直す。
    void refreshAll();

private:
    struct View { std::wstring bufferName; std::wstring group; std::wstring option; std::vector<CustomizeItem> items; bool tools = false; };
    bool onToolsLink(const View& v) const; // *Customize* の「外部ツールの状態」の行か
    void rememberOrigin();                 // customize 系でないバッファから開いたら、そのディレクトリを調べる場所にする
    View* currentView();
    const CustomizeItem* itemAtPoint(View& v) const;
    void show(View& v, std::optional<long long> keepLine); // 本文を作り直し、keepLine（無ければ最初の項目）の行の頭 + 2 にポイントを置く
    Value moveToItem(long long direction);
    std::wstring stateDir() const;

    EditorHost& host_;
    ExternalTools* tools_ = nullptr;
    std::wstring origin_;                     // 外部ツールを調べるディレクトリ
    OptionRegistry& opts_;                    // 宣言と全体の値の正（Editor の options）
    Faces& faceTable_;                        // 顔の正（Editor の faces）
    bool persist_ = true;
    std::map<std::wstring, Value> saved_;     // 保存した値（既定と違うものだけ。[保存済み] の判定）
    std::map<std::wstring, FaceSpec> savedFaces_;
    std::map<std::wstring, View> views_;      // バッファ名 → 画面
};

} // namespace nem
