// NemCore: 設定項目（options-modes.md §1・AD-5 界面 1）。登録簿・値の引き順・設定・custom.json・コマンド。
// Win32 の窓・描画に依存しない。バッファは「見分けるための鍵」（ポインタ）だけで扱い、Buffer の中身は見ない。
#pragma once

#include "nem/core/Command.h"
#include "nem/Base.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem::core {

// バッファを見分ける鍵は境目の nem::BufferId（v = 0 は「いまのバッファが無い」）。

enum class OptionScope { Global, Buffer };

// 項目の宣言（§1.1）。
struct OptionDecl {
    std::wstring name;
    std::wstring type;      // integer | string | boolean | array | object | any
    Value def;              // 既定値（型に合わないと登録できない）
    std::wstring doc;
    OptionScope scope = OptionScope::Global;
    std::wstring group = L"editing"; // コア側の既定は editing（JS 側は user）

    static std::wstring scopeName(OptionScope s) { return s == OptionScope::Buffer ? L"buffer" : L"global"; }
};

class OptionRegistry {
public:
    // ---- 宣言（§1.1） ----
    // 既定値が型に合わなければ NemError「<name>: 既定値 <JSON> は <type> ではありません」。
    // 同じ名前で登録し直すと宣言だけ置き換え、値（全体・バッファごと）は残す。
    // custom.json から読んで取っておいた未登録の値があれば、ここで型を検めて全体の値に入れる（合わなければ捨てて文言を残す）。
    void define(OptionDecl d);

    const OptionDecl* find(const std::wstring& name) const;
    std::vector<std::wstring> names() const; // 辞書順
    size_t size() const { return decls_.size(); }

    // ---- 引く（§1.2）: バッファごと → 全体 → 既定値。未登録は null ----
    Value value(const std::wstring& name, BufferId buffer) const;
    bool hasLocal(const std::wstring& name, BufferId buffer) const;
    std::optional<Value> globalValue(const std::wstring& name) const;

    // ---- 設定（§1.3）。誤りは NemError（§1.3 の文言） ----
    void setOption(const std::wstring& name, const Value& v, bool local, BufferId buffer);
    // get-option: 未登録なら NemError「設定項目がありません: <name>」。
    Value getOption(const std::wstring& name, BufferId buffer) const;

    // バッファごとの値を全部消す（メジャーモードを変えるとき §2.3）。バッファを閉じたときも呼ぶ。
    void clearBufferValues(BufferId buffer);
    // バッファごとの値を 1 つ消す。
    void clearLocal(const std::wstring& name, BufferId buffer);
    // 全体の値を消す（customize-reset。既定に戻る）。
    void resetGlobal(const std::wstring& name);

    // ---- 対話の入力の読み方（§1.4）。誤りは NemError ----
    Value parseInput(const OptionDecl& d, const std::wstring& input) const;

    // ---- コマンドの中身（§1.4） ----
    Value listOptions(BufferId buffer) const;                               // [{name, type, value, default, doc, scope, group, local}]
    std::wstring describeOption(const std::wstring& name, BufferId buffer) const; // *Help* の本文。未登録は NemError

    // ---- custom.json（§1.6） ----
    std::wstring customFileRefusal;                  // 空でなければ save-options はこの文言の誤り（-q・proposal-packages §6.2）
    std::optional<std::wstring> customFilePath;      // 無ければ save-options は誤り「custom ファイルの場所が決まっていません」
    // @faces の読み書きは顔の仕組み（features/customize）が差し込む。
    //   facesForSave: いまディスクにある @faces（無ければ空の object）を土台に、書く @faces を返す（知らない顔・読めない顔は残す）。
    //   loadFaces: 読んだ @faces を当てる。読めなかった物の名前（"@faces.<名前>"）を返す。
    std::function<Value(const Value& onDisk)> facesForSave;
    std::function<std::vector<std::wstring>(const Value& faces)> loadFaces;
    // 読んだ／書いた全体の値（customize の [保存済み] の判定）
    const std::map<std::wstring, Value>& savedValues() const { return saved_; }
    // 書く中身の JSON（正規形）。既定と違う全体の値＋未登録の値（＋@faces）。
    std::wstring customJsonText() const;
    // 読む。読めた/飛ばした結果の文言（起動のまとめに出す）。ファイルが無い・JSON でない・オブジェクトでなければ何もしない。
    std::vector<std::wstring> loadCustomJsonText(const std::wstring& text);
    std::vector<std::wstring> loadCustomJsonFile();  // customFilePath から読む
    // save-options: 書いてパスを返す。誤りは NemError。
    // ディスクの custom.json の知らない項目と @ の鍵は残す。起動で読めなかった・いま読めないファイルは上書きしない。
    std::wstring saveOptions();

    // 項目が変わったときの通知（§1.3）。
    std::function<void(const std::wstring& name)> onChanged;

    // 起動のまとめに残す文言（custom.json の型違いなど）。
    // 宣言の時点で捨てた値（「<名前>（<値の JSON> は <型> ではない）」）。起動のまとめに出す
    const std::vector<std::wstring>& droppedValues() const { return dropped_; }
    std::function<void(const std::wstring& note)> onDropped;

    // ---- 登録簿へ define する（set-option・get-option・list-options・save-options。describe-option は FeatureCommands.cpp が本文 describeOption を使って登録する） ----
    // currentBuffer は「いま働いているバッファ」の鍵を返す（無ければ null）。
    void registerCommands(CommandRegistry& reg, std::function<BufferId()> currentBuffer);

private:
    std::map<std::wstring, OptionDecl> decls_;
    std::map<std::wstring, Value> global_;
    std::map<BufferId, std::map<std::wstring, Value>> local_;
    std::map<std::wstring, Value> pendingCustom_; // custom.json から読んだ未登録の値
    std::vector<std::wstring> dropped_;
    std::map<std::wstring, Value> saved_;
    bool customBroken_ = false;                   // 起動で読めなかった（上書きしない）
};

// コアが宣言する設定項目（registry.json の options のうち c-basic-offset を除く 13 件）。
void registerCoreOptions(OptionRegistry& opts);
// built-in package（c-family.js）が宣言する項目（c-basic-offset）。JS が無い間はここで宣言する。
void registerBundledModeOptions(OptionRegistry& opts);

} // namespace nem::core
