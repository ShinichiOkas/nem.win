// 外から届く「開く」（files-state.md §4）: 起動の引数 `nem [+行] ファイル…`・`nemac://open?…`・2 つ目の起動からの受け渡し。
// 解釈と符号化は純粋な関数（窓に依らない）。実際に開くのは openRequests（中核のスレッドで呼ぶ）。
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "CommandLine.h"

namespace nem::core {
class Editor;
}

namespace nem::os {

struct OpenRequest {
  std::wstring path;                // 絶対パス
  std::optional<long long> line;    // 1 始まり
  std::optional<long long> column;  // 1 始まり（文字の数）
  std::wstring refused{};           // 空でなければ開かず、この理由をエコーに出す（path には触れない）
};

// 起動の引数（CommandLine.h が解釈した物）のうち、ファイルを開く要求だけを絶対パスにする。相対パスは base（--chdir か打ったディレクトリ）から。
// `+N` の位置は LaunchAction が持っている。先頭が nemac: の起動（リンク）は parseCommandLine が先頭の 1 つだけにしている。
// 要求の列の 1 件（cli.md §7 の 2）。ファイルを開く・-l・-f・--eval を、引数に並べた順の 1 本の列で持つ
struct LaunchRequest {
  enum class Kind { Open, Load, Funcall, Eval };
  Kind kind = Kind::Open;
  OpenRequest open{};      // Open
  std::wstring text{};     // Load: 絶対パス / Funcall: コマンド名 / Eval: JS の式
};
// -l の相対パスも base から絶対にする。ファイルを開く要求の URL は parseUrl（nemac:・file:）
std::vector<LaunchRequest> resolveLaunchRequests(const std::vector<LaunchAction>& actions, const std::wstring& base);
// `nemac://open?path=…&line=…&column=…`（open だけ・絶対パスだけ）と `file://`
// nemac: のネットワーク上の場所（\\ホスト\共有 などの \\ で始まるパス）は refused に理由を入れて返す（#6。file:・コマンドライン・ドロップは開く）
std::optional<OpenRequest> parseUrl(const std::wstring& url);

// 起動中の nem へ渡す形（UTF-8・1 行 1 JSON。開く要求は {path,line,column}、それ以外は {kind: load|funcall|eval, path|command|code}）
std::string encodeRequests(const std::vector<LaunchRequest>& requests);
std::vector<LaunchRequest> decodeRequests(const std::string& payload);

// 並べた順に実行する（cli.md §7 の 3。中核のスレッドで呼ぶ）。開く → find-file、-l → load-file {path}、-f → 名前のコマンドを引数なしで call、
// --eval → eval-expression {code}（AD-1: 登録簿のコマンドを呼ぶだけ）。誤りは 1 件ごとにエコー領域へ出して残りを続ける。
// 呼べるのは打った本人の起動だけ（取り次ぎの口が本人だけ。外の口の remote-allow-write・neverCommands とは別の道）
void runRequests(core::Editor& ed, const std::vector<LaunchRequest>& requests);

// 開く（§4.1: ディレクトリは Dired・無いファイルは新しいバッファ・行と桁は丸めて行を中央へ・誤りはエコーに出して続ける）
void openRequests(core::Editor& ed, const std::vector<OpenRequest>& requests);

}  // namespace nem::os
