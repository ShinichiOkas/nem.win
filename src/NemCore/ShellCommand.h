// NemCore: M-!（shell-command）・M-|（shell-command-on-region）。features.md §4。Win32 の窓・描画に依存しない。
// 中核（Editor・Options・Window）がまだ無いので、エディタ側への口は EditorHost のコールバックとして仮に切る。
// 中核が揃ったら、この構造体を埋める 1 か所だけを書き換えて接続する（この章の文言・振る舞いは変えない）。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/Value.h"

#include <functional>
#include <optional>
#include <string>

namespace nem {

// 機能群（shell-command・compile・grep・Dired・customize・help）がエディタに頼むことの口。
// 無い物（nullptr のまま）は「未接続」として扱い、機能は落ちずに最小の振る舞いをする。
struct EditorHost {
    // いまのバッファのディレクトリ（default-directory）。末尾の区切りは無くてよい。
    std::function<std::wstring()> currentDirectory;
    // エコー（ミニバッファの 1 行）。
    std::function<void(const std::wstring&)> echo;
    // 設定項目の値（無ければ nullopt）。shell-command-timeout・grep-command・delete-by-moving-to-trash など。
    std::function<std::optional<Value>(const std::wstring&)> getOption;
    // いまのバッファの名前と読み取り専用か。
    std::function<std::wstring()> currentBufferName;
    std::function<bool()> currentBufferReadOnly;
    // ポイントに文字列を入れ、マークを末尾・ポイントを頭に置く（insert: true）。
    std::function<void(const std::wstring&)> insertAtPointMarkEnd;
    // 領域（マークがあれば）。無ければ nullopt。
    std::function<std::optional<std::wstring>()> regionText;
    // 領域を消して文字列を入れる。マークは頭、ポイントは末尾、強調を外す（replace: true）。
    std::function<void(const std::wstring&)> replaceRegion;
    // 名前のバッファ（special-mode の子。無ければ作る）に text を置き、別の窓に出す。モード名を渡す。
    std::function<void(const std::wstring& bufferName, const std::wstring& text, const std::wstring& mode)> showSpecialBuffer;
    // 端末のバッファ（AD-4）で command を裏で走らせる。戻り値はバッファ名。無ければ nullopt（未接続）。
    std::function<std::optional<std::wstring>(const std::wstring& bufferName, const std::wstring& command)> startTerminal;
    // 履歴に足す（履歴の名前・値）。
    std::function<void(const std::wstring& history, const std::wstring& value)> addHistory;
};

// shell-command の本体（構造化の呼び出し）。戻り値 {status, output, timedOut} か、`&` のときは端末のバッファ名（string）。
// 誤りは NemError（文言は features.md §4 と一字一句同じ）。
Value shellCommand(EditorHost& host, const std::wstring& command, bool insert);

// shell-command-on-region の本体。戻り値 {status, output, timedOut}。
Value shellCommandOnRegion(EditorHost& host, const std::wstring& command, bool replace);

// 設定項目 shell-command-timeout（秒。既定 30、1 未満は 1）を host から読む。
int shellCommandTimeoutSeconds(EditorHost& host);

// 出力の表示の規則（§4「出力の行き先」の「どちらでもない（表示）」）: 末尾の改行を 1 つ除いた文字列を、
// エコーに出すか *Shell Command Output* に出すかを決めて行う。失敗の文言も付ける。
void showShellOutput(EditorHost& host, const std::wstring& output, int status);

// 登録簿に shell-command・shell-command-on-region を載せる（引数の無い最小の登録簿なので、
// 構造化の呼び出しの口は shellCommand()/shellCommandOnRegion() を直接使う）。
void registerShellCommands(CommandRegistry& reg, EditorHost& host);

} // namespace nem
