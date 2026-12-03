// 子プロセスを起こして出力を集める土台（W-11）。Win32 の窓・描画に依存しない。
// - 同期: run() が終わるまで待つ（タイムアウトで止める。timedOut）
// - 非同期: AsyncProcess が別スレッドで読み、メインスレッドが pump() で行ごとの通知を受ける
// - シェルは cmd.exe /d /s /c "…"。引用は " → \" ・ % → %%（W-11）
// - 出力は UTF-8 → CP932 の判定、どちらでもなければ UTF-8 として読めないバイトは U+FFFD。CR LF → LF
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace nem::proc {

// 同期実行の結果（shell-command の戻り値 {status, output, timedOut} と同じ）。
struct ProcessResult {
    int status = 0;          // 終了コード。起こせなかったときは -1
    std::wstring output;     // 標準出力と標準エラーを混ぜ、読んだ文字列（末尾の改行を含む）
    bool timedOut = false;   // タイムアウトで止めたか
    std::wstring error;      // 起こせなかったときの理由（空なら起こせた）
};

// 環境変数の追加（名前・値）。
using EnvPairs = std::vector<std::pair<std::wstring, std::wstring>>;

// W-11 の引用: cmd.exe の "…" の中に入れる形にする（" → \"、% → %%）。
std::wstring cmdQuote(const std::wstring& s);

// cmd.exe /d /s /c "<command>" のコマンドラインを組む。
std::wstring buildCmdLine(const std::wstring& command);

// 子の出力（バイト列）を読む: UTF-8 として読めれば UTF-8、無理なら CP932 として読めれば CP932、
// どちらでもなければ UTF-8 として読み、読めないバイトは置換文字。CR LF → LF。
// 戻り値の第 2 要素は使った読み方（L"utf-8"・L"cp932"・L"utf-8?"）。
std::pair<std::wstring, std::wstring> decodeProcessOutput(const std::string& bytes);

// ESC の色の列（ESC [ 数字;… 文字）を取り除く（compile の出力）。
std::wstring stripAnsiColors(const std::wstring& s);

// compile・grep・shell-command が子に足す環境（TERM=dumb・NO_COLOR=1・CLICOLOR=0）。
EnvPairs toolEnv();

// 同期実行。command を cmd.exe /d /s /c で directory で走らせ、終わるまで（timeoutSeconds 秒まで）待つ。
// stdinUtf8 を標準入力に渡す（空なら標準入力は空）。timeoutSeconds は 1 未満なら 1。
// 子のコンソールの文字コードは UTF-8（chcp 65001 相当。CreateProcess の前に SetConsoleOutputCP は使わず、
// 環境変数 PYTHONUTF8=1 は足さない。出力の読み方は decodeProcessOutput で判定する）。
ProcessResult runProcess(const std::wstring& command,
                         const std::wstring& directory,
                         const std::string& stdinUtf8,
                         int timeoutSeconds,
                         const EnvPairs& extraEnv = toolEnv());

// 非同期実行。別スレッドで読み、行がそろった分だけ溜める。メインスレッドは pump() を周期的に呼ぶ。
class AsyncProcess {
public:
    // 行ごとの通知（LF で切った 1 行。末尾の LF は含まない）。
    using LineHandler = std::function<void(const std::wstring& line)>;
    // 終わりの通知（終了コード、止めたか）。
    using ExitHandler = std::function<void(int status, bool killed)>;

    AsyncProcess();
    ~AsyncProcess();
    AsyncProcess(const AsyncProcess&) = delete;
    AsyncProcess& operator=(const AsyncProcess&) = delete;

    // 起こす。起こせなければ false を返し、error() に理由。
    bool start(const std::wstring& command, const std::wstring& directory, const EnvPairs& extraEnv = toolEnv());

    // 走っているか（起こした後、exit の通知を pump で配るまで true）。
    bool running() const;

    // 止める（TerminateProcess）。止めたら ExitHandler の killed が true。
    void kill();

    // メインスレッドで呼ぶ。溜まった行と終わりを handler に配る。配った行の数を返す。
    int pump(const LineHandler& onLine, const ExitHandler& onExit);

    // 溜まった行と終わりを全部配り終えるまで待って pump する（selftest 用。timeoutMs を超えたら kill して戻る）。
    void waitAndPump(const LineHandler& onLine, const ExitHandler& onExit, int timeoutMs);

    const std::wstring& error() const { return error_; }
    unsigned long processId() const { return pid_; }
    // 確かめの偽の子が「時間切れになった扱い」か（nem::fakeproc::Run::timedOut。同期の実行と同じ。pattern つきの grep が使う）
    bool fakeTimedOut() const { return fakeTimedOut_; }

private:
    void readerThread();

    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::thread reader_;
    std::mutex mu_;
    std::vector<std::wstring> pendingLines_;   // 読み取りスレッドが積み、pump が取り出す
    std::string carry_;                         // 行の途中のバイト
    bool exited_ = false;                       // 子が終わった（まだ配っていないかもしれない）
    bool exitDelivered_ = false;
    int status_ = 0;
    std::atomic<bool> killed_{false};
    std::atomic<bool> started_{false};
    bool fakeTimedOut_ = false;
    bool native_ = false;                       // nem 自身の grep（NativeGrep.h）で走らせている。子は起こしていない
    std::wstring error_;
    unsigned long pid_ = 0;
};

} // namespace nem::proc
