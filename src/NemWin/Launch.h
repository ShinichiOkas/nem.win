// NemWin: 起動の口（files-state.md §4・W-23・W-25・W-27）。
//   `nem.exe [+行] ファイル ...` と `nemac://open?path=…&line=…&column=…` を OpenRequest に直し、
//   起動中の nem があれば（名前付きミューテックス）そこへ渡して自分は終わる。渡す道は
//   ① 外部操作の口（RemoteServer.h の AF_UNIX・1 行 1 JSON）で {"command":"find-file","args":{…}}
//   ② 口が無ければ WM_COPYDATA（窓クラス NemWinMain を探す。ペイロードは UTF-8・1 行 1 JSON）
//
// main.cpp への配線（3 行）:
//   1. wWinMain の先頭で `nem::launch::SingleInstance inst; auto reqs = nem::launch::parseCommandLine(GetCommandLineW());`
//      `if (!inst.isFirst()) { nem::launch::sendToRunningInstance(reqs); return 0; }`
//   2. WndProc に `case WM_COPYDATA: return nem::launch::onCopyData(lParam, [&](const nem::launch::OpenRequest& r){ /* registry.call(L"find-file", r.toArgs()) */ });`
//   3. 窓を出した後（起動の最後）で `for (auto& r : reqs) registry.call(L"find-file", r.toArgs());`（§4.1: 起動前の要求は貯めて最後に開く）
#pragma once

#include "NemCore/Value.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace nem::launch {

// 開く要求（files-state.md §4.1）。path は絶対パス（OS の表記・W-10）。
struct OpenRequest {
    std::wstring path;
    std::optional<long long> line;
    std::optional<long long> column;

    // find-file の args: {"path": …, "line"?: …, "column"?: …}（無いものは鍵を出さない）
    Value toArgs() const;
    // 口へ送る 1 行: {"command":"find-file","args":{…}}（id は付けない。応答の id は null で返る）
    Value toRemoteRequest() const;

    bool operator==(const OpenRequest& o) const { return path == o.path && line == o.line && column == o.column; }
};

// ---- 引数の解釈（§4.2） ----

// argv（argv[0] を除いたもの）を OpenRequest の列にする。
//   `+N` は直後の 1 つのファイルの行（次へは引き継がない）。末尾の `+N` だけなら捨てる。
//   相対パスは cwd から絶対に。`~` は %USERPROFILE%。UNC（`\\wsl$\…`）はそのまま（W-27）。
//   `nemac:` で始まる引数は URL として読む（読めなければ捨てる）。
//   `-` で始まる引数は OS のフラグとして飛ばす（§4.2 の mac と同じ。独自の `--…` は作らない・W-25）。
//   ファイルが 1 つも無ければ空（起動する／前に出すだけ）。
std::vector<OpenRequest> parseArguments(const std::vector<std::wstring>& args, const std::wstring& cwd);

// GetCommandLineW() の文字列から（CommandLineToArgvW で割り、argv[0] を落として parseArguments）。
std::vector<OpenRequest> parseCommandLine(const wchar_t* commandLine);

// ---- URL（§4.3） ----

// `nemac://open?path=<符号化した絶対パス>&line=N&column=M`。
//   スキーム・ホストは大小を区別しない。ホストが open 以外・path が無い・絶対パスでない（ドライブ文字か UNC）なら nullopt。
//   line・column は 10 進の整数。読めなければ無いものとして扱う。`file://` も受け、path だけの要求にする。
std::optional<OpenRequest> parseNemacUrl(const std::wstring& url);

// パーセント符号化を解く（UTF-8 のバイト単位。`+` は空白にしない）。
std::wstring percentDecode(const std::wstring& s);
// 符号化する（英数字と `. / ~ _ -` 以外の各バイトを `%XX`〈大文字〉に。W-10: `\` も符号化される）。
std::wstring percentEncode(const std::wstring& s);

// ---- 単一インスタンス ----

// 名前付きミューテックス `Local\nem.win.instance`（同じセッション・同じユーザー）。最初に取れたものが本体。
class SingleInstance {
public:
    SingleInstance();
    ~SingleInstance();
    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;
    // 自分が最初の nem か（偽なら起動中の nem がいる）
    bool isFirst() const { return first_; }
    static const wchar_t* mutexName();
private:
    void* handle_ = nullptr; // HANDLE（windows.h をヘッダに入れない）
    bool first_ = false;
};

// ---- 起動中の nem へ渡す ----

// 起動中の nem へ要求を送る。順に試す:
//   1. 外部操作の口（RemoteServer::resolveSocketPath() で受けていれば）。1 件ずつ {"command":"find-file",…}
//   2. WM_COPYDATA（FindWindowW(L"NemWinMain") の窓へ encodeCopyData のペイロード。SendMessage なので同期）
//   どちらも届かなければ false。要求が空なら窓を前に出すだけ（口は使わず WM_COPYDATA の空ペイロード）。
// 留意: find-file は readCommands に無いので、口経由は remote-allow-write が t のときだけ通る（応答 ok:false）。
//   その場合は WM_COPYDATA に落ちる（W-23 の測定の手掛かり）。
bool sendToRunningInstance(const std::vector<OpenRequest>& requests);

// 主窓のクラス名（main.cpp はこの名前で窓を作る）。起動の口の名前（ミューテックスと同じ接尾辞）。
const wchar_t* mainWindowClassName();

// 状態の置き場から起動の口の接尾辞を作る。置き場が既定（%USERPROFILE%\.nem）なら空。違えば "." と 16 桁の 16 進。
//   NEM_HOME で置き場を分けた nem（撮影・検査）は、利用者の nem とは別の口で独立に起き、利用者の窓へ要求を渡さない。
std::wstring instanceSuffix(const std::wstring& stateDirectory, const std::wstring& defaultDirectory);

// WM_COPYDATA のペイロード。dwData は kCopyDataMagic、lpData は UTF-8・LF 区切り・1 行 1 JSON（toRemoteRequest の形）。
constexpr std::uintptr_t kCopyDataMagic = 0x6E656D31; // 'nem1'
std::string encodeCopyData(const std::vector<OpenRequest>& requests);
// 読む。読めない行は捨てる（空のペイロードは空の列）。
std::vector<OpenRequest> decodeCopyData(const std::string& payloadUtf8);

// 受け側。WndProc の WM_COPYDATA の lParam（COPYDATASTRUCT*）を受け、要求ごとに open を呼ぶ。
//   dwData が kCopyDataMagic でなければ 0 を返して何もしない。処理したら 1（LRESULT）。
//   要求が空なら窓を前に出すだけ（open は呼ばない）。前に出すのは呼び手が hwnd を知っているので raise で受ける。
std::intptr_t onCopyData(std::intptr_t lParam, const std::function<void(const OpenRequest&)>& open,
                         const std::function<void()>& raise = nullptr);

} // namespace nem::launch
