// NemCore: ConPTY（CreatePseudoConsole）で子プロセスを起こす（AD-4・terminal.md §2・§12）。
// Win32 のプロセス・パイプ・疑似コンソールの API だけに依存する。窓・描画・Buffer には依存しない。
// 旧 Windows・winpty への分岐は置かない（W-1: 最新の Windows x64 のみ）。
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace nem {

struct ConPtyOptions {
    std::wstring command;   // 空なら既定のシェル（W-11: pwsh.exe -> powershell.exe -> %ComSpec%）
    std::wstring cwd;       // 空なら親の作業ディレクトリ
    int cols = 80;
    int rows = 24;
    // 足す環境変数（TERM=xterm-256color・COLORTERM=truecolor は常に足す）。
    std::vector<std::pair<std::wstring, std::wstring>> env;
};

// 既定のシェルの実行ファイルを PATH から探す（W-11 の順）。見つからなければ %ComSpec%、それも無ければ "cmd.exe"。
std::wstring defaultShellPath();

// コマンドを省いた端末で起こすコマンド行（PowerShell には -NoLogo。terminal.md §12.3）
std::wstring loginShellCommandLine(const std::wstring& shellPath);

// コマンド行をシェルに渡す形にする（terminal.md §12.3）: pwsh／powershell は `-NoLogo -Command "<コマンド行>"`、
//   ほか（cmd.exe）は `/d /s /c "<コマンド行>"`。コマンド行は分けずに 1 つのまま渡す。
std::wstring shellCommandLine(const std::wstring& shellPath, const std::wstring& command);

class ConPtyProcess {
public:
    // 子の出力（生のバイト列。UTF-8）。読み取りスレッドから呼ばれる。
    using OutputHandler = std::function<void(std::string_view bytes)>;
    // 子が終わった（終了コード）。読み取りスレッドから 1 回だけ呼ばれる。
    using ExitHandler = std::function<void(uint32_t exitCode)>;

    ConPtyProcess();
    ~ConPtyProcess();
    ConPtyProcess(const ConPtyProcess&) = delete;
    ConPtyProcess& operator=(const ConPtyProcess&) = delete;

    // 起動する。失敗なら false（lastError() に Win32 の誤りの文言）。
    bool start(const ConPtyOptions& opts, OutputHandler onOutput, ExitHandler onExit);

    // 子へ書く（§7.6: 捨てない・順序を保つ・呼ぶ側を止めない。書き込みスレッドの待ち行列に積む）。
    // 子が居なければ黙って何もしない。
    void write(std::string_view bytes);

    // 画面の大きさを変える（ResizePseudoConsole。§12 の子への SIGWINCH 相当）。
    bool resize(int cols, int rows);

    // Ctrl+C のバイト（03）を送る（terminal-interrupt）。
    void interrupt() { write(std::string("\x03", 1)); }

    // 子を終わらせる（TerminateProcess）。読み取りを止め、資源を返す。
    void kill();

    bool running() const { return running_.load(); }
    std::optional<uint32_t> exitCode() const;
    uint32_t processId() const { return pid_; }
    const std::wstring& lastError() const { return lastError_; }

private:
    void readerLoop();
    void writerLoop();
    void closeHandles();
    void setError(const wchar_t* where, DWORD code);

    HPCON hpc_ = nullptr;
    HANDLE inWrite_ = nullptr;   // 親 -> 子（疑似コンソールの入力）
    HANDLE outRead_ = nullptr;   // 子 -> 親（疑似コンソールの出力）
    HANDLE process_ = nullptr;
    HANDLE thread_ = nullptr;
    HANDLE wakeWriter_ = nullptr; // 書き込みスレッドを起こす事象
    uint32_t pid_ = 0;

    std::thread reader_;
    std::thread writer_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<bool> exitReported_{false};
    std::atomic<int64_t> exitCode_{-1};

    std::mutex queueMutex_;
    std::deque<std::string> queue_;

    OutputHandler onOutput_;
    ExitHandler onExit_;
    std::wstring lastError_;
};

} // namespace nem
