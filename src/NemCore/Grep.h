// NemCore: M-x grep・grep-mode（compilation-mode の子）。features.md §3。Win32 の窓・描画に依存しない。
// `command` だけ（対話を含む）は compile と同じ仕組みで裏で走らせ *grep* に流す。
// `pattern` を渡す（AI・MCP 向け）は終わるまで待って結果を返し、同じ結果を *grep* にも出す。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/Compile.h"
#include "NemCore/ShellCommand.h"
#include "NemCore/Value.h"

#include <optional>
#include <string>
#include <vector>

namespace nem {

// grep-command の既定値（W-5）: `git grep -n` があればそれ、無ければ `findstr /s /n`。
// 一度決めたら覚える（PATH を毎回引かない）。
std::wstring defaultGrepCommand();

// git.exe が PATH にあるか（W-5 の判定。測定の手掛かりとして公開）。
bool gitAvailable();

// W-11 の引用で `<grep-command> "<pattern>" .` を組む（pattern は cmdQuote）。
std::wstring buildGrepCommandLine(const std::wstring& grepCommand, const std::wstring& pattern);

// 対話の入力の整え方（§3）: ` .` で終わらず ` -- ` も含まなければ末尾に ` .` を足す。
std::wstring completeInteractiveGrepInput(const std::wstring& input);

class GrepEngine {
public:
    GrepEngine(EditorHost& host, CompileEngine& compile);

    // grep の本体。pattern も command も無ければ誤り「pattern か command が要ります」。
    // command だけ: 裏で走らせ、戻り値 null。pattern あり: 待って結果（string）を返す。
    Value grep(const std::optional<std::wstring>& pattern,
               const std::optional<std::wstring>& directory,
               const std::optional<std::wstring>& command,
               long long limit);

    // 設定項目 grep-command（host に無ければ W-5 の既定）。
    std::wstring grepCommand() const;

    // pattern を渡した呼び出しの戻り値の文字列を組む（出力の行の一覧・limit・時間切れ）。selftest から直接叩ける。
    static std::wstring formatResult(const std::vector<std::wstring>& resultLines, long long limit,
                                     bool timedOut, int timeoutSeconds);

    void registerCommands(CommandRegistry& reg);

private:
    EditorHost& host_;
    CompileEngine& compile_;
};

} // namespace nem
