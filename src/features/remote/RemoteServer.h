// NemCore: 外部操作の口（AD-3・remote-mcp.md §2・§6）。
// AF_UNIX（Winsock2 afunix.h）の %USERPROFILE%\.nem\nem.sock（NEM_SOCKET で上書き）で待ち受け、
// 1 行 1 JSON（LF 区切り・UTF-8）の要求を受けて 1 行の応答を返す:
//   → {"id": 1, "command": "buffer-lines", "args": {"start": 1}}   ← {"id": 1, "ok": true, "result": ...}
//   → {"id": 2, "method": "tools"}                                 ← {"id": 2, "ok": true, "write": false, "result": [宣言]}
// 既定は読むだけ（readCommands）。書き換えるコマンドは remote-allow-write が t のときだけ。
// Win32 の窓・描画・WebView2 には依存しない。登録簿の呼び出しはホストが渡すコールバック（RemoteHost）で行い、
// 反映は runOnMain でメインスレッドへ渡す（accept・読み込みは別スレッド）。
#pragma once

#include "nem/Base.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace nem {

// 口が登録簿へ出る窓口。Command.* に触らずに済ますため、必要な操作だけを関数で受ける。
struct RemoteHost {
    // 登録簿にその名前があるか
    std::function<bool(const std::wstring& name)> exists;
    // 実装済みか（defineUnimplemented の口だけのものは false。一覧にも出ない）
    std::function<bool(const std::wstring& name)> implemented;
    // 登録された名前（順は問わない。口が昇順に並べる）
    std::function<std::vector<std::wstring>()> names;
    // コマンドの宣言（commands.md の schema と同じ形: name・description・input_schema）
    std::function<Value(const std::wstring& name)> schema;
    // 非対話で呼ぶ（Editor.call 相当）。誤りは NemError を投げる。戻り値が無ければ null
    std::function<Value(const std::wstring& name, const Value& args)> call;
    // 非同期に呼ぶ（無くてよい。S-29）。そのコマンド・引数が非同期の本体を持つ（値が後で届く。pattern つきの grep）なら始めて true を返し、
    // done を主スレッドで 1 回だけ後で呼ぶ（待つあいだも主スレッドは止まらない）。false なら call で呼ぶ。引数の誤りは NemError
    std::function<bool(const std::wstring& name, const Value& args, std::function<void(bool ok, Value result, std::wstring error)> done)> callAsync;
    // 設定 remote-allow-write の今の値（呼ぶたびに判定する）
    std::function<bool()> allowWrite;
    // 実行の後の描き直し（無くてよい）
    std::function<void()> redisplay;
    // 1 件の処理をメインスレッドで行うための渡し口。渡した関数を主スレッドで実行して返す。
    // 無ければ受けたスレッドでそのまま処理する（selftest など）
    std::function<void(std::function<void()>)> runOnMain;
};

// nem 本体の口（待ち受け側）。
class RemoteServer {
public:
    // 整数でない数（1.5）を目印の文字列に置き換えた JSON（Value は整数だけ）。口は許可の後に「args が読めません」と答える。
    //   台本の実行器も、そういう要求を書いた台本をこれで読む（目印は handle へそのまま通る）。
    static std::wstring neutralizeNonIntegerNumbers(const std::wstring& json);
    // 応答の JSON の "id" に残った目印を、元の数の書き方に戻す（id は neutralize の後に読んだ値）
    static std::wstring restoreId(const std::wstring& json, const Value& id);

    // 既定で外から呼べる（読むだけの）コマンド（remote-mcp.md §2.4 の 26 個）
    static const std::set<std::wstring>& readCommands();
    // 書き換えを許しても外からは呼ばせないもの（終了・秘密・検証用の事象の合成）
    static const std::set<std::wstring>& neverCommands();

    // つなぎ先の決め方（§6.3。本体と nem-mcp が同じ規則で決める）:
    //   NEM_SOCKET があればそれ、無ければ %USERPROFILE%\.nem\nem.sock
    static std::wstring defaultSocketPath();
    static std::wstring resolveSocketPath();
    // NEM_SOCKET が与えられているか（与えられていれば remote-enabled に関係なく開く）
    static bool socketPathFromEnvironment(std::wstring& out);

    // そのパスのソケットで、いま受けている相手がいるか（つないでみる）
    static bool isListening(const std::wstring& path);

    RemoteServer(RemoteHost host, std::wstring path);
    ~RemoteServer();
    RemoteServer(const RemoteServer&) = delete;
    RemoteServer& operator=(const RemoteServer&) = delete;

    const std::wstring& path() const { return path_; }
    bool running() const { return running_.load(); }

    // 外から呼んでよいか（§2.4: 登録簿にある・実装済み・never でない・read か allow-write）
    bool allowed(const std::wstring& name) const;

    // 開く（§2.1 の手順）。誤りは NemError（文言は仕様どおり）:
    //   「ほかの nem が <path> で受けています」「ソケットのパスが長すぎます: <path>」「ソケットを開けません: <path>（<理由>）」
    void start();
    // 閉じる: 全クライアントを閉じ、ソケットのファイルを消す
    void stop();

    // 1 行の要求（UTF-8・LF なし）を処理して 1 行の応答（UTF-8・LF なし）を返す。
    // sleep-for の特別扱い（§2.5）は読み込み側で行うので、ここには来ない。同期（値が出るまで主スレッドで待つ）。
    std::string handle(const std::string& lineUtf8) const;

private:
    struct Client;
    void acceptLoop();
    void acceptPipeLoop();                  // NEM_SOCKET が \\.\pipe\ のとき
    void serve(std::shared_ptr<Client> c);  // つないだ相手のスレッドを起こす
    void clientLoop(std::shared_ptr<Client> c);
    void process(std::shared_ptr<Client> c, const std::string& line);
    Value toolsList() const;

    RemoteHost host_;
    std::wstring path_;
    std::uintptr_t listenSocket_ = ~static_cast<std::uintptr_t>(0); // INVALID_SOCKET
    void* pipeStop_ = nullptr;  // 名前付きパイプの口を閉じる合図（手で戻すイベント）
    std::atomic<bool> running_{false};
    std::thread acceptThread_;
    std::mutex clientsMutex_;
    std::vector<std::shared_ptr<Client>> clients_;
};

// つなぐ側（nem-mcp・selftest）。要求ごとに新しくつなぎ、1 行送って 1 行受けて閉じる（§3.1）。
namespace remote_client {

// 1 行（UTF-8・LF なし）を送り、応答の 1 行（UTF-8・LF なし）を返す。
// つなげないときは NemError「nem が起動していないか、外からの口が閉じています（<path>）」、
// 応答が来ない・読めないときは NemError「nem から応答がありません」。受信の待ち時間は timeoutSeconds（既定 60 秒）。
std::string ask(const std::wstring& path, const std::string& lineUtf8, int timeoutSeconds = 60);

// Value で送って Value で受ける（上の ask の上）。
Value ask(const std::wstring& path, const Value& request, int timeoutSeconds = 60);

} // namespace remote_client

// nem-mcp と M-x ai の「ツールの結果の文字列」の規則（§3.5）:
// 文字列はそのまま・null は ok・真偽は true／false・数は 10 進・配列とオブジェクトは鍵を整列した JSON。
std::wstring remoteResultText(const Value& v);

// MCP のツール名への変換（§3.4）: `+`→plus、ASCII の英数と `_`・`-` はそのまま、ほかは `_`。先頭 64 文字。
std::wstring mcpToolName(const std::wstring& commandName);

} // namespace nem
