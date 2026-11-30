// NemCore: M-x compile・recompile・kill-compilation・next-error・previous-error・compile-goto-error・
// compilation-next-error／compilation-previous-error・project-info・compilation-mode（special の子）。features.md §2。
// Win32 の窓・描画に依存しない。エディタへの口は EditorHost（ShellCommand.h）。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/ProcessRunner.h"
#include "NemCore/ShellCommand.h"
#include "NemCore/Value.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// プロジェクトの種類（同梱の project-types.js が nem.defineProjectType で宣言し、コアは登録の口を持つ）。
struct ProjectType {
    std::wstring name;
    std::vector<std::wstring> markers;                   // `*` は 1 か所だけの前方一致＋後方一致
    std::function<std::optional<std::wstring>(const std::wstring& root)> command; // nullopt なら「この種類ではない」
};

// 目印が名前に合うか（`*.xcodeproj` は「.xcodeproj で終わる名前」。ほかの記号は字のまま）。
bool markerMatches(const std::wstring& marker, const std::wstring& name);

// 誤りの行の解析の結果。
struct ErrorLocation {
    std::wstring file;   // 群 1（そのまま。相対なら directory から解く）
    long long line = 1;  // 群 2
    long long column = 1; // 群 3（無ければ 1）
};

// features.md §2「エラーの行の解析」の正規表現を 1 行に当てる（ファイルの実在は見ない。W-12 の拡張はしない）。
// ^(?:\s*-->\s*)?([^\s:][^:\n]*?):(\d+)(?::(\d+))?(?::|\s|$)
std::optional<ErrorLocation> parseErrorLine(const std::wstring& line);

// 相対パスを directory から解き、実在してディレクトリでないときだけ絶対パスを返す。
std::optional<std::wstring> resolveErrorFile(const std::wstring& directory, const std::wstring& file);

// `yyyy-MM-dd HH:mm:ss`（地方時）。
std::wstring compileTimestamp();

// compile・grep が共有する「走らせているバッファ」の状態。
struct CompilationState {
    std::wstring bufferName;          // *compilation* か *grep*
    std::wstring directory;           // 走らせた場所（誤りの行の相対パスを解く）
    std::wstring command;
    std::vector<std::wstring> lines;  // バッファの本文（行ごと。見出しを含む）
    long long currentError = 0;       // 「いまのエラーの行」（1 始まり。0 は先頭の前）
    std::unique_ptr<AsyncProcess> process;
    long long startTick = 0;          // 始めた時刻（ms）
    bool isGrep = false;
};

class CompileEngine {
public:
    explicit CompileEngine(EditorHost& host);
    ~CompileEngine();

    // ---- プロジェクトの種類の登録（nem.defineProjectType の口） ----
    // 同じ name は同じ位置で置き換える。新しい name は末尾に足す。
    void defineProjectType(const std::wstring& name, std::vector<std::wstring> markers,
                           std::function<std::optional<std::wstring>(const std::wstring&)> command);
    void defineProjectType(const std::wstring& name, std::vector<std::wstring> markers, const std::wstring& command);
    const std::vector<ProjectType>& projectTypes() const { return types_; }

    // ---- 既定のコマンドの決め方（§2）----
    struct ProjectInfo { std::wstring root; std::wstring type; std::wstring command; };
    // directory から上へたどって根と種類を見つける。無ければ nullopt。
    std::optional<ProjectInfo> findProject(const std::wstring& directory) const;
    // project-info の戻り値（{root, type, command} か null）。
    Value projectInfo() const;
    // compile の既定（コマンドと場所）。覚えているコマンド（compile-commands.json）＞ 種類の command ＞ make。
    std::pair<std::wstring, std::wstring> defaultCompileCommand(const std::wstring& directory) const;

    // ---- compile-commands.json（~/.nem）----
    std::wstring compileCommandsPath() const;
    std::optional<std::wstring> rememberedCommand(const std::wstring& directory) const;
    void rememberCommand(const std::wstring& directory, const std::wstring& command);

    // ---- コマンドの本体 ----
    // compile。command・directory は省略可（空）。戻り値 {command, directory}。
    Value compile(const std::wstring& command, const std::wstring& directory);
    // recompile。まだなら誤り「まだ M-x compile を走らせていません」。
    Value recompile();
    // kill-compilation。走っていなければ誤り「No compilation is running」。
    Value killCompilation();
    // next-error（count 回。負なら前へ）。
    Value nextError(long long count);
    Value previousError(long long count) { return nextError(-count); }
    // compile-goto-error（ポイントの行）。
    Value compileGotoError();
    // compilation-next-error／compilation-previous-error（バッファの中で移るだけ）。
    Value compilationNextError(long long count);
    Value compilationPreviousError(long long count) { return compilationNextError(-count); }

    // ---- grep が使う共通の仕組み ----
    // name のバッファで command を裏で走らせ、見出しを書く。見出しの種類（compilation／grep）で文言を変える。
    CompilationState& startInBuffer(const std::wstring& bufferName, const std::wstring& command,
                                    const std::wstring& directory, bool isGrep);
    // 走らせずに結果の行をそのまま置く（pattern を渡した grep。走っているものがあれば止める）。next-error の対象にする。
    CompilationState& setStaticResult(const std::wstring& bufferName, const std::wstring& command,
                                      const std::wstring& directory, const std::vector<std::wstring>& lines, bool isGrep);
    // 「最後に走らせた」バッファ名（next-error の対象）。
    void setLastBuffer(const std::wstring& bufferName) { lastBuffer_ = bufferName; }
    CompilationState* stateOf(const std::wstring& bufferName);
    // ある行がエラーの行か（ファイルの実在まで見る）。
    std::optional<std::pair<std::wstring, ErrorLocation>> errorAt(const CompilationState& st, long long line1) const;
    // エラーの行の数。
    long long countErrors(const CompilationState& st) const;

    // メインスレッドで周期的に呼ぶ。出力の行をバッファに足し、終わりの行とエコーを出す。バッファが変わったら true。
    bool pump();
    // 走っているもの（終わりをまだ配っていないもの）があるか。表示側はこの間だけ pump を周期的に呼ぶ。
    bool running() const;
    // 全部終わるまで pump（selftest 用。timeoutMs で止める）。
    void waitAll(int timeoutMs);

    // 登録簿に載せる（引数なしの最小の登録簿なので、引数つきの呼び出しは本体の関数を直接使う）。
    void registerCommands(CommandRegistry& reg);

    // ホームの `~` への縮め（見出しの directory に使う。`~/work/x`）。
    static std::wstring abbreviateHome(const std::wstring& path);

private:
    void appendLine(CompilationState& st, const std::wstring& line);
    void finished(CompilationState& st, int status, bool killed);
    std::wstring stateDir() const;

    EditorHost& host_;
    std::vector<ProjectType> types_;
    std::map<std::wstring, std::unique_ptr<CompilationState>> states_; // バッファ名 → 状態
    std::wstring lastBuffer_;
    std::optional<std::pair<std::wstring, std::wstring>> lastCompile_; // {command, directory}
};

} // namespace nem
