// NemCore: キーボードマクロ（AD-2）。キー列ではなく {コマンド名, 既定値でない引数} の列で記録する。
// 仕様: features.md §5、commands.md §9、files-state.md §1.5、台本 12・20。Win32 の窓・描画に依存しない。
// 中核の Value・Command は main にまだ無いので、ここでは小さな仮の値型（ArgValue）で切る。接続の段で nem::Value に合わせる。
#pragma once

#include <exception>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem::macro {

// マクロの誤り。文言は台本と一字一句同じ。
struct Error : std::exception {
    std::wstring message;
    std::string utf8;
    explicit Error(std::wstring m);
    const char* what() const noexcept override { return utf8.c_str(); }
};

// 引数の値（仮）。JSON の null・真偽・整数・文字列。
struct ArgValue {
    enum class Kind { Null, Bool, Int, String };
    Kind kind = Kind::Null;
    bool b = false;
    long long i = 0;
    std::wstring s;

    static ArgValue null() { return {}; }
    static ArgValue boolean(bool v) { ArgValue x; x.kind = Kind::Bool; x.b = v; return x; }
    static ArgValue integer(long long v) { ArgValue x; x.kind = Kind::Int; x.i = v; return x; }
    static ArgValue string(std::wstring v) { ArgValue x; x.kind = Kind::String; x.s = std::move(v); return x; }

    bool operator==(const ArgValue& o) const;
    bool operator!=(const ArgValue& o) const { return !(*this == o); }

    // 正規形の JSON（commands.md §3.3。`/` と非 ASCII はエスケープしない）。
    std::wstring json() const;
};

// 呼び出し {name, args}。args は std::map なので鍵の順に並ぶ（正規形）。
struct Invocation {
    std::wstring name;
    std::map<std::wstring, ArgValue> args;

    Invocation() = default;
    Invocation(std::wstring n, std::map<std::wstring, ArgValue> a = {}) : name(std::move(n)), args(std::move(a)) {}

    const ArgValue* arg(const std::wstring& key) const;
    bool operator==(const Invocation& o) const { return name == o.name && args == o.args; }

    // {"args":{...},"name":"..."}（鍵の順）。
    std::wstring json() const;
    // 表示の形: `<name>` か `<name> <args の JSON>`（commands.md §9.6 推奨）。
    std::wstring description() const;
};

using Macro = std::vector<Invocation>;

// 中核への口（仮）。再生の call・名前付きマクロの登録・保存先。
struct MacroHost {
    virtual ~MacroHost() = default;
    // 構造化の呼び出し（対話なし）。誤りは例外で返す。
    virtual void call(const Invocation& inv) = 0;
    // 実装済みのコマンドが name の名前であるか（名前付きマクロは除く）。
    virtual bool hasImplementedCommand(const std::wstring& name) = 0;
    // 名前付きマクロをコマンドとして登録簿に載せる／外す。
    virtual void defineMacroCommand(const std::wstring& name, const Macro& m) = 0;
    virtual void removeMacroCommand(const std::wstring& name) = 0;
    virtual void message(const std::wstring& s) = 0;
    // ~/.nem/macros.json のパス。空なら保存しない（検証の環境）。
    virtual std::wstring macrosFile() = 0;
};

class Macros {
public:
    explicit Macros(MacroHost& host) : host_(host) {}

    // ---- 記録の口 ----
    // 対話で実行された recordable なコマンド・isearch と query-replace の結果が流れてくる。
    // 記録中（かつ再生中でない）なら列に足す。続けて打った文字は 1 つの self-insert-command にまとめる。
    void record(const Invocation& inv);
    // 外の観測者（invocationObserver）。記録中でなくても渡す。
    std::function<void(const Invocation&)> observer;

    bool defining() const { return defining_.has_value(); }
    bool executing() const { return executing_; }
    const Macro& last() const { return last_; }

    // ---- コマンドの本体 ----
    void startKbdMacro(bool append = false);           // 「Already defining keyboard macro」
    long long endKbdMacro();                           // 「Not defining kbd macro」。戻り値は呼び出しの数
    void abortDefining();                              // C-g（最後のマクロは前のまま）
    void callLastKbdMacro(long long count = 1);        // 「No kbd macro has been defined」「Can't execute anonymous macro while defining one」
    void kmacroStartOrEnd();
    void kmacroEndOrCallMacro(long long count = 1);
    void nameLastKbdMacro(const std::wstring& name);   // 「名前に空白は使えません: <name>」「<name> は既にあるコマンドです」
    Macro kbdMacroContents(const std::optional<std::wstring>& name = std::nullopt); // 「そのマクロはありません: <name>」
    const std::map<std::wstring, Macro>& listKbdMacros() const { return named_; }
    void deleteKbdMacro(const std::wstring& name);     // 「そのマクロはありません: <name>」
    // describe-kbd-macro の本文（*Help* に出す文字列）。
    std::wstring describeKbdMacro() const;
    // list-kbd-macros の本文。
    std::wstring describeNamedMacros() const;

    // 名前付きマクロを count 回流す（登録簿に載せたコマンドの本体）。
    void runNamed(const std::wstring& name, long long count);

    // ---- 保存（~/.nem/macros.json）----
    // 読む。読めなかった名前（配列でない・既にあるコマンド）を返す（起動のまとめ「読めなかったもの」用）。
    std::vector<std::wstring> loadNamedMacros();
    void saveNamedMacros();
    // JS のコマンドが同じ名前を定義したとき（W-21: JS が勝つ）。置き換えた名前を返す。
    // 起動のまとめの文言は「マクロ <名前> を JS のコマンドが置き換えました」。
    std::optional<std::wstring> jsCommandDefined(const std::wstring& name);

    // JSON の読み書き（macros.json の形）。
    static std::wstring macrosJson(const std::map<std::wstring, Macro>& m);
    // 読めない要素は規則どおり: 配列でない名前は skipped に、name の無い要素は捨てる。
    static std::map<std::wstring, Macro> parseMacrosJson(const std::wstring& text, std::vector<std::wstring>& skipped);

private:
    void execute(const Macro& m, long long count);

    MacroHost& host_;
    std::optional<Macro> defining_;
    bool executing_ = false;
    Macro last_;
    std::map<std::wstring, Macro> named_;
};

// ---- ごく小さな JSON（macros.json・history.json の読み書き。中核の Value が main に載ったら置き換える）----
namespace json {
struct Node {
    enum class Kind { Null, Bool, Int, String, Array, Object };
    Kind kind = Kind::Null;
    bool b = false;
    long long i = 0;
    std::wstring s;
    std::vector<Node> list;
    std::map<std::wstring, Node> object;
    const Node* get(const std::wstring& key) const;
};
// 読めなければ Error。
Node parse(const std::wstring& text);
std::wstring quote(const std::wstring& s);
} // namespace json

// ファイルの読み書き（UTF-8・BOM なし）。読めなければ nullopt。
std::optional<std::wstring> readUtf8File(const std::wstring& path);
bool writeUtf8File(const std::wstring& path, const std::wstring& text);
std::wstring toUtf16(const std::string& utf8);
std::string toUtf8(const std::wstring& s);

} // namespace nem::macro
