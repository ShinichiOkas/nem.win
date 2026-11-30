// NemCore: ヘルプ（describe-command・describe-key・describe-option・list-commands・apropos-command・help-mode）。
// features.md §15・commands.md §11.4。Win32 の窓・描画に依存しない。
// describe-command の文（戻り値と *Help* に出すもの）は commands.md §11.4 の文法で一字一句そろえる（AI が読む面）。
// where-is はキーの役が作るので、EditorHost 側のコールバック（keysFor）を呼ぶだけ。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/Customize.h"
#include "NemCore/ShellCommand.h"
#include "NemCore/Value.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// describe-command が読むコマンドの宣言（commands.md §2。中核の Command が引数を持つようになったらそこから写す）。
struct CommandDecl {
    std::wstring name;
    std::wstring doc;
    std::vector<Param> params;   // 宣言の順
    std::wstring returns;        // 空なら「戻り値:」の行を出さない
    bool recordable = true;      // マクロに記録: する／しない
    bool implemented = true;     // 未実装なら名前の後ろに「（未実装）」
};

// ツール定義の schema の正規形（commands.md §3.2・§3.3。required を常に付ける・鍵の順）。
Value toolSchema(const CommandDecl& d);

// 既定値の表記（§3.3 の正規形。一番外の真偽は t／nil、整数は十進、文字列は "…"、配列・オブジェクトは詰めた JSON）。
std::wstring defaultValueText(const Value& v);

// describe-command の文（§11.4）。key は §11.5 で選んだ 1 つ（無ければ nullopt）。末尾は改行 1 つ。
std::wstring describeCommandText(const CommandDecl& d, const std::optional<std::wstring>& key);

// 大小の区別の規則（features.md §11）: パターンに大文字が 1 つも無ければ区別しない（正規表現のエスケープは数えない）。
bool regexHasUppercase(const std::wstring& pattern);

class HelpEngine {
public:
    HelpEngine(EditorHost& host, CustomizeEngine* customize = nullptr);

    // ---- コマンドの宣言の表（中核が揃うまでの口）----
    void declareCommand(const CommandDecl& d);
    // 宣言を引く（登録簿を結んでいれば、いまの登録簿から写す）。無ければ nullptr。戻りの指す先は次の呼び出しまで。
    const CommandDecl* findCommand(const std::wstring& name);
    const std::vector<CommandDecl>& commands() const { return commands_; }
    // 登録簿を結ぶ: 以後はいまの登録簿の宣言（引数・戻り値・recordable・implemented）を引く。
    //   写しを持つと、後から登録したコマンド（検索・マクロ・端末・JS・名前付きマクロ）が抜けるか古いままになる。
    void bindRegistry(const CommandRegistry& reg) { registry_ = &reg; }

    // ---- キーの役への口（where-is の keysFor）。無ければ nullopt ----
    std::function<std::optional<std::wstring>(const std::wstring& command)> keysFor;

    // ---- コマンドの本体 ----
    // describe-command。interactive なら *Help* にも出す。無い名前は誤り「<name> は定義されていません」。
    Value describeCommand(const std::wstring& name, bool interactive);
    // describe-key。keySequence は読み終えたキー列、command はそのキーが引けたコマンド（無ければ nullopt）。
    Value describeKey(const std::wstring& keySequence, const std::optional<std::wstring>& command, bool briefly);
    // describe-option の本文は OptionRegistry::describeOption（Options.cpp）が正。登録は FeatureCommands.cpp（*Help* に出す）。
    // list-commands: 実装済みのコマンドの名前（名前順）を *Help* に並べ、配列で返す。
    Value listCommands();
    // apropos-command: 実装済みのうち名前か説明に合うものを名前順に *Apropos* に並べ、名前の配列を返す。
    Value aproposCommand(const std::wstring& pattern);
    // where-is: keysFor を呼ぶだけ。無いコマンドは誤り「<名前> は定義されていません」。
    Value whereIs(const std::wstring& name);
    // help-for-help: <f1> の表を *Help* に。
    Value helpForHelp();

    void registerCommands(CommandRegistry& reg);

private:
    void showHelp(const std::wstring& bufferName, const std::wstring& text);
    void refreshAll();   // 結んだ登録簿の全部を commands_ に写し直す

    const CommandRegistry* registry_ = nullptr;

    EditorHost& host_;
    CustomizeEngine* customize_;
    std::vector<CommandDecl> commands_;
};

} // namespace nem
