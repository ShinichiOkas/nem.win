// NemCore: M-!（shell-command）・M-|（shell-command-on-region）。features.md §4。Win32 の窓・描画に依存しない。
// 中核（Editor・Options・Window）がまだ無いので、エディタ側への口は EditorHost のコールバックとして仮に切る。
// 中核が揃ったら、この構造体を埋める 1 か所だけを書き換えて接続する（この章の文言・振る舞いは変えない）。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/StyleTable.h"
#include "NemCore/Value.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// 本文に直接付ける顔の区間（*Customize* の見出しと顔の見本など。nem.mac の Buffer.styles にあたる）。
struct TextFaceSpan {
    long long line = 0;    // 行（0 始まり）
    long long column = 0;  // 行の中の書記素の位置
    long long length = 0;  // 書記素の数
    FaceStyle style;
};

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

    // ---- compile・grep・Dired・customize・help が使う口 ----
    // 名前のバッファ（無ければ作る）の本文を置き換え、モードを付ける。窓には出さない。
    std::function<void(const std::wstring& bufferName, const std::wstring& text, const std::wstring& mode)> setBufferText;
    // 名前のバッファの本文に顔を直接付ける（setBufferText の後に呼ぶ。本文が変われば消える）。
    std::function<void(const std::wstring& bufferName, const std::vector<TextFaceSpan>& spans)> setBufferFaces;
    // 名前のバッファの末尾に足す（末尾にポイントがある窓は追う）。
    std::function<void(const std::wstring& bufferName, const std::wstring& text)> appendToBuffer;
    // 名前のバッファを別の窓に出す（既に出ていれば何もしない）。
    std::function<void(const std::wstring& bufferName)> displayBufferOtherWindow;
    // ファイルを別の窓に開き、1 始まりの行・桁へポイントを置く（桁は行末を超えれば行末）。
    std::function<void(const std::wstring& path, long long line, long long column)> openFileOtherWindow;
    // 名前のバッファの、1 始まりの行へ窓を動かす（*compilation* の窓）。
    std::function<void(const std::wstring& bufferName, long long line)> moveBufferWindowToLine;
    // いまのバッファの、ポイントの行（1 始まり）。
    std::function<long long()> currentLine;
    // 名前のバッファのポイントの行（1 始まり。選んでいない窓に出ていれば、その窓のポイント）。バッファが無ければ nullopt。
    std::function<std::optional<long long>(const std::wstring& bufferName)> bufferLine;
    // いまのバッファをこの窓に切り替える（名前）。
    std::function<void(const std::wstring& bufferName)> switchToBuffer;
    // ---- Dired が使う口 ----
    // 名前のバッファがあるか。
    std::function<bool(const std::wstring& bufferName)> bufferExists;
    // 名前のバッファの default-directory を置く。
    std::function<void(const std::wstring& bufferName, const std::wstring& directory)> setBufferDirectory;
    // 名前のバッファ（とそれを出している窓）のポイントを、1 始まりの行・0 始まりの桁（行末で切る）へ。
    std::function<void(const std::wstring& bufferName, long long line, long long column)> moveBufferPoint;
    // ファイルをいまの窓に開く（開いていればそのバッファに切り替え、ポイントは変えない）。
    std::function<void(const std::wstring& path)> openFileHere;
    // 名前のバッファのモードラインの名前の後ろに足す文字列（Dired の " by date"）。
    std::function<void(const std::wstring& bufferName, const std::wstring& suffix)> setModeLineSuffix;
    // 状態の置き場（%USERPROFILE%\.nem。末尾の区切りなし）。無ければ環境変数から求める。
    std::function<std::wstring()> stateDirectory;
    // 設定項目を全体の値として変える（customize）。
    std::function<void(const std::wstring& name, const Value& v)> setOption;
    // 利用者が値を入れたか（set-option・customize・custom.json・init.js の全体の値がある）。grep の既定を場所で選ぶかの判定。
    std::function<bool(const std::wstring& name)> optionHasUserValue;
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
//   cause は失敗の原因（コマンドが無いなど）。あれば失敗の文言の後ろに足す。
void showShellOutput(EditorHost& host, const std::wstring& output, int status, const std::wstring& cause = std::wstring());

// 登録簿に shell-command・shell-command-on-region を載せる（引数の無い最小の登録簿なので、
// 構造化の呼び出しの口は shellCommand()/shellCommandOnRegion() を直接使う）。
void registerShellCommands(CommandRegistry& reg, EditorHost& host);

} // namespace nem
