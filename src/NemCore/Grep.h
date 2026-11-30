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

// いま使う grep のコマンドと、その選ばれ方（W-5）。
enum class GrepCommandSource {
    UserValue,       // 利用者が入れた値（そのまま使う）
    ReplacedDefault, // 同梱の grep.js などが置き換えた既定値（そのまま使う）
    AutoGit,         // 既定のまま: git の管理下なので git grep -n
    AutoOutsideGit,  // 既定のまま: git の管理外なので git grep --no-index -n
    AutoNoGit        // 既定のまま: git が無い（起こせない）ので findstr
};
struct GrepChoice {
    std::wstring command;
    GrepCommandSource source = GrepCommandSource::ReplacedDefault;
};

// grep が失敗したか: 終了コードが 2 以上、または 0 でなく先頭のコマンドが無い（cmd は終了コード 1 を返し、0 件と見分けがつかない）。
bool grepFailed(const std::wstring& command, const std::wstring& directory, int status);
// 失敗の原因の文言。firstOutput は出力の最初の空でない行。
std::wstring grepFailureCause(const std::wstring& command, const std::wstring& directory, const std::wstring& firstOutput);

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

    // directory で使うコマンド（W-5）: 利用者の値・置き換えた既定値はそのまま。コアの既定のままなら、
    //   git があれば、directory が git の管理下なら git grep -n、管理外なら git grep --no-index -n。git が無ければ findstr /s /n。
    //   findstr を管理外の既定にしないのは、UTF-8 の日本語を見つけられず、空白を含む語を語ごとの OR にするため（2026-11-30 実測）。
    GrepChoice chooseGrepCommand(const std::wstring& directory) const;
    // いまのバッファのディレクトリで使うコマンド（M-x grep の問いの初期値）。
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
