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
std::vector<OpenRequest> resolveOpenActions(const std::vector<LaunchAction>& actions, const std::wstring& base);
// `nemac://open?path=…&line=…&column=…`（open だけ・絶対パスだけ）と `file://`
// nemac: のネットワーク上の場所（\\ホスト\共有 などの \\ で始まるパス）は refused に理由を入れて返す（#6。file:・コマンドライン・ドロップは開く）
std::optional<OpenRequest> parseUrl(const std::wstring& url);

// 起動中の nem へ渡す形（UTF-8・1 行 1 JSON）
std::string encodeRequests(const std::vector<OpenRequest>& requests);
std::vector<OpenRequest> decodeRequests(const std::string& payload);

// 開く（§4.1: ディレクトリは Dired・無いファイルは新しいバッファ・行と桁は丸めて行を中央へ・誤りはエコーに出して続ける）
void openRequests(core::Editor& ed, const std::vector<OpenRequest>& requests);

}  // namespace nem::os
