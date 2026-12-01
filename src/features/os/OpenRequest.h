// 外から届く「開く」（files-state.md §4）: 起動の引数 `nem [+行] ファイル…`・`nemac://open?…`・2 つ目の起動からの受け渡し。
// 解釈と符号化は純粋な関数（窓に依らない）。実際に開くのは openRequests（中核のスレッドで呼ぶ）。
#pragma once
#include <optional>
#include <string>
#include <vector>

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

// argv（argv[0] を除く）。`+N` は直後の 1 つのファイルの行。`-` で始まる物は飛ばす。相対パスは cwd から。
// 先頭が nemac: の起動（リンクからの起動）は先頭の 1 つだけを読む: リンクの中の " で引数を足されても、コマンドラインの扱いにしない。
std::vector<OpenRequest> parseArguments(const std::vector<std::wstring>& args, const std::wstring& cwd);
// `nemac://open?path=…&line=…&column=…`（open だけ・絶対パスだけ）と `file://`
// nemac: のネットワーク上の場所（\\ホスト\共有 などの \\ で始まるパス）は refused に理由を入れて返す（#6。file:・コマンドライン・ドロップは開く）
std::optional<OpenRequest> parseUrl(const std::wstring& url);

// 起動中の nem へ渡す形（UTF-8・1 行 1 JSON）
std::string encodeRequests(const std::vector<OpenRequest>& requests);
std::vector<OpenRequest> decodeRequests(const std::string& payload);

// 開く（§4.1: ディレクトリは Dired・無いファイルは新しいバッファ・行と桁は丸めて行を中央へ・誤りはエコーに出して続ける）
void openRequests(core::Editor& ed, const std::vector<OpenRequest>& requests);

}  // namespace nem::os
