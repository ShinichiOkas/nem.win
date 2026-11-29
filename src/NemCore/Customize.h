// NemCore: customize（*Customize* バッファ）。features.md §17・options-modes.md §1.6/§1.7。Win32 の窓・描画に依存しない。
// 設定項目と顔を並べて変え、custom.json へ保存する。状態は [既定]／[変更（未保存）]／[保存済み]。
// 中核の Options・Faces はまだ接続していないので、項目の表（OptionDecl）は CustomizeEngine に登録して使う。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/ShellCommand.h"
#include "NemCore/Value.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// 設定項目の宣言（options-modes.md §1）。中核の Options が揃ったらそこから写す。
struct OptionDecl {
    std::wstring name;
    std::wstring type;    // integer | string | boolean | array | object | any
    std::wstring group;   // display・editing・dired・grep・shell など
    std::wstring doc;
    bool bufferLocal = false; // バッファごとに上書きできる
    Value def;            // 既定値
};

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
};

class CustomizeEngine {
public:
    explicit CustomizeEngine(EditorHost& host);

    // ---- 項目・顔の表（中核が揃うまでの口。揃ったら中核の表を写す）----
    void declareOption(const OptionDecl& d);
    void declareFace(const std::wstring& name, const FaceSpec& builtin);
    const std::vector<OptionDecl>& options() const { return options_; }

    // 全体の値（既定と違うものだけ持つ）。host の getOption/setOption があればそれも呼ぶ。
    Value optionValue(const std::wstring& name) const;
    void setOptionValue(const std::wstring& name, const Value& v);
    void resetOption(const std::wstring& name);
    FaceSpec faceValue(const std::wstring& name) const;
    void setFaceValue(const std::wstring& name, const FaceSpec& f);
    void resetFace(const std::wstring& name);

    // ---- custom.json ----
    std::wstring customJsonPath() const;
    // 全体の値のうち既定と違うもの＋組み込みと違う顔を書く。戻り値は書いたパス。
    std::wstring saveOptions();
    // 読む（無ければ何もしない）。型が合わない値は飛ばす。
    void loadCustomJson();
    // save-options が最後に書いた中身（[保存済み] の判定に使う）。
    const std::map<std::wstring, Value>& savedValues() const { return saved_; }

    // ---- 画面 ----
    // 本文を作る。group が空なら全部、"faces" なら顔だけ、option が非空なら 1 項目だけ。
    std::wstring render(const std::wstring& group, const std::wstring& option, std::vector<CustomizeItem>* items = nullptr) const;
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

    void registerCommands(CommandRegistry& reg);

    // 開いている *Customize* 系のバッファを全部作り直す。
    void refreshAll();

private:
    struct View { std::wstring bufferName; std::wstring group; std::wstring option; std::vector<CustomizeItem> items; long long pointLine = 4; };
    View* currentView();
    const CustomizeItem* itemAtPoint(View& v) const;
    void show(View& v);
    const OptionDecl* findOption(const std::wstring& name) const;
    std::wstring stateDir() const;

    EditorHost& host_;
    std::vector<OptionDecl> options_;
    std::map<std::wstring, Value> values_;    // 全体の値（既定と違うものだけ）
    std::map<std::wstring, Value> saved_;     // 保存した値
    std::map<std::wstring, FaceSpec> builtinFaces_;
    std::map<std::wstring, FaceSpec> faces_;  // いまの顔（組み込みと違うものだけ）
    std::map<std::wstring, FaceSpec> savedFaces_;
    std::map<std::wstring, View> views_;      // バッファ名 → 画面
};

} // namespace nem
