// compile と grep が共有する「走らせているバッファ」の仕組み（features.md §2・§3）。
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ProcessRunner.h"
#include "nem/core/Editor.h"

namespace nem::core::compilation {

// *compilation*・*grep* のバッファ 1 つの状態（バッファの data["compilation"]）。
struct State {
  std::wstring directory;
  std::wstring command;
  LineNo currentError = -1;  // 「いまのエラーの行」（0 始まり。-1 は先頭の前）
  std::unique_ptr<proc::AsyncProcess> process;
  unsigned long long startTick = 0;
  bool isGrep = false;
};

struct Shared {
  BufferId lastBuffer{};  // next-error の対象
  std::optional<std::pair<std::wstring, std::wstring>> lastCompile;  // {command, directory}
  bool polling = false;
};

// 行がエラー（結果）の行か。正規表現はバッファのモードで選ぶ（grep-mode とその子は grep-result-regexp）。
struct Location {
  std::wstring path;  // 実在するファイルの絶対パス
  long long line = 1;
  long long column = 1;
};
std::optional<Location> parseLine(const std::wstring& lineText, const std::wstring& regexp, const std::wstring& directory);

// name のバッファを作り直す（走っていれば止める）。モードを付け、next-error の対象にして別の窓に出す。
Buffer& prepare(Editor& ed, Shared& sh, const std::wstring& name, const std::wstring& command, const std::wstring& directory, bool isGrep);
// 末尾に足す（末尾にポイントがある窓は追う）
void append(Editor& ed, Buffer& b, const std::wstring& text);
// 裏で走らせる（見出しを書いた後に呼ぶ）
void start(Editor& ed, const std::shared_ptr<Shared>& sh, Buffer& b);
std::wstring timestamp();

}  // namespace nem::core::compilation

namespace nem::core {
// この場所の M-x compile の既定（状態の画面も同じ値を出す。役 N）
struct DefaultCompile {
  std::wstring command, directory, projectType;  // projectType は空なら目印が無い
  bool remembered = false;                        // compile-commands.json に覚えたコマンド
};
DefaultCompile describeDefaultCompile(Editor& ed, const std::wstring& directory);
// この場所で grep が使うコマンド（features/grep。状態の画面も同じ値を出す）
std::wstring grepCommandFor(Editor& ed, const std::wstring& coreDefault, const std::wstring& directory);
// 失敗の表示に足す文（features/externaltools）。道具が無ければ「<語> が見つかりません（PATH）。…」、分からなければ空
std::wstring missingToolNote(const std::wstring& commandLine, const std::wstring& directory);

// grep（features/grep）。compile と同じ仕組みで *grep* に流すので Shared を分け合う。registerCompile が呼ぶ。
void registerGrep(Editor& ed, const std::shared_ptr<compilation::Shared>& sh);
}  // namespace nem::core
