// 起動の引数（共通仕様 cli.md §1〜§8）。引数の列を解釈するだけの純粋な関数（Win32・窓・ファイルに依らない。tests/cli が単体で確かめる）。
// 相対パスの絶対化・URL の解釈・要求の実行は呼ぶ側（OpenRequest.h）。
#pragma once
#include <optional>
#include <string>
#include <vector>

namespace nem::os {

// 引数が起こす 1 件の要求（並べた順。cli.md §7 の「要求の列」の元）。text は打った綴りのまま（相対パスのまま）
struct LaunchAction {
  enum class Kind { Open, Load, Funcall, Eval };
  Kind kind = Kind::Open;
  std::wstring text;                // Open・Load: パス（または nemac:・file: の URL）/ Funcall: コマンド名 / Eval: JS の式
  std::optional<long long> line;    // Open だけ。1 始まり（0 以下は呼ぶ側が丸める）
  std::optional<long long> column;  // Open だけ。1 始まり
};

// 読んだ結果（cli.md §6.1: 左から読み、最初に出会ったもので決まる）
struct CommandLine {
  enum class Outcome { Run, Help, Version, Error };
  Outcome outcome = Outcome::Run;
  std::wstring message;                // Error: 標準エラーに出す 1 行（改行なし。cli.md §6.2）
  bool quick = false;                  // -q・--no-init-file
  std::optional<std::wstring> chdir;   // --chdir・--cwd（最後の物）
  std::vector<LaunchAction> actions;   // ファイルを開く・-l・-f・--eval を並べた順
};

// nem 本体の引数（argv[0] を除く）。先頭が nemac: の URL（リンクからの起動）は、その 1 つだけを読む:
// リンクの中の " で引数を足されても、コマンドラインの扱いにしない（files-state.md §4.3）
CommandLine parseCommandLine(const std::vector<std::wstring>& args);

// 付属の実行ファイル（cli.md §8）。--help・--version だけを持つ。位置の引数（オプションでない物）はそのまま返す
enum class Program { Nem, Mcp, Agent };
struct AttachedLine {
  CommandLine::Outcome outcome = CommandLine::Outcome::Run;
  std::wstring message;
  std::vector<std::wstring> positional;
};
AttachedLine parseAttachedLine(Program program, const std::vector<std::wstring>& args);

const wchar_t* programName(Program program);
// --help の本文（LF 区切り・最後の行にも LF。cli.md §4・§8）
std::wstring usageText(Program program);

}  // namespace nem::os
