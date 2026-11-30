// NemCore: ConPTY（CreatePseudoConsole）で子プロセスを起こす（AD-4・terminal.md §2.4・§2.5・§7.6・§12）。
#include "ConPtyProcess.h"

#include "nem/FakeProcess.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <map>

namespace nem {

namespace {

std::wstring upper(std::wstring s) {
    for (wchar_t& c : s) {
        if (c >= L'a' && c <= L'z') c = static_cast<wchar_t>(c - L'a' + L'A');
    }
    return s;
}

// 親の環境を写し、TERM・COLORTERM と指定の変数を上書きした環境ブロック（名前順・二重の NUL 終端）。
std::wstring buildEnvironment(const std::vector<std::pair<std::wstring, std::wstring>>& extra) {
    std::map<std::wstring, std::wstring> vars; // 大文字の名前 -> "NAME=VALUE"
    if (LPWCH block = GetEnvironmentStringsW()) {
        for (LPWCH p = block; *p != L'\0';) {
            std::wstring line(p);
            p += line.size() + 1;
            size_t eq = line.find(L'=', 1); // 先頭の '=' は「=C:=...」の隠し変数
            if (eq == std::wstring::npos) continue;
            vars[upper(line.substr(0, eq))] = line;
        }
        FreeEnvironmentStringsW(block);
    }
    vars.erase(L"NEM_SNAPSHOT"); // nem 自身の検査用の変数を子に漏らさない（terminal.md §2.5）
    vars.erase(L"NEM_SCRIPT");
    auto set = [&](const std::wstring& name, const std::wstring& value) {
        vars[upper(name)] = name + L"=" + value;
    };
    set(L"TERM", L"xterm-256color");
    set(L"COLORTERM", L"truecolor");
    for (const auto& kv : extra) set(kv.first, kv.second);
    std::wstring out;
    for (const auto& kv : vars) {
        out += kv.second;
        out.push_back(L'\0');
    }
    out.push_back(L'\0');
    return out;
}

std::wstring findOnPath(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = SearchPathW(nullptr, name, nullptr, static_cast<DWORD>(std::size(buf)), buf, nullptr);
    if (n == 0 || n >= std::size(buf)) return std::wstring();
    return std::wstring(buf, n);
}

std::wstring quoteIfNeeded(const std::wstring& path) {
    if (path.empty() || path.front() == L'"' || path.find(L' ') == std::wstring::npos) return path;
    return L"\"" + path + L"\"";
}

std::wstring formatWin32Error(DWORD code) {
    wchar_t* msg = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, code, 0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    std::wstring out;
    if (n != 0 && msg != nullptr) {
        out.assign(msg, n);
        while (!out.empty() && (out.back() == L'\r' || out.back() == L'\n' || out.back() == L' ')) out.pop_back();
    }
    if (msg != nullptr) LocalFree(msg);
    return out;
}

} // namespace

std::wstring defaultShellPath() {
    if (std::wstring p = findOnPath(L"pwsh.exe"); !p.empty()) return p;
    if (std::wstring p = findOnPath(L"powershell.exe"); !p.empty()) return p;
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"ComSpec", buf, static_cast<DWORD>(std::size(buf)));
    if (n != 0 && n < std::size(buf)) return std::wstring(buf, n);
    return L"cmd.exe";
}

std::wstring loginShellCommandLine(const std::wstring& shellPath) {
    std::wstring name = shellPath.substr(shellPath.find_last_of(L"\\/") + 1);
    for (wchar_t& c : name) if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    const bool powershell = name == L"pwsh.exe" || name == L"powershell.exe";
    return quoteIfNeeded(shellPath) + (powershell ? L" -NoLogo" : L"");
}

std::wstring shellCommandLine(const std::wstring& shellPath, const std::wstring& command) {
    std::wstring name = shellPath.substr(shellPath.find_last_of(L"\\/") + 1);
    for (wchar_t& c : name) if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    if (name != L"pwsh.exe" && name != L"powershell.exe") return quoteIfNeeded(shellPath) + L" /d /s /c \"" + command + L"\"";
    // Windows の引数の引用: " の前の \ は 2 倍にして " を \" に。末尾の \ も（閉じる " の前なので）2 倍にする。
    std::wstring quoted = L"\"";
    size_t slashes = 0;
    for (wchar_t c : command) {
        if (c == L'\\') { ++slashes; continue; }
        if (c == L'"') { quoted.append(slashes * 2 + 1, L'\\'); }
        else { quoted.append(slashes, L'\\'); }
        slashes = 0;
        quoted += c;
    }
    quoted.append(slashes * 2, L'\\');
    quoted += L'"';
    return quoteIfNeeded(shellPath) + L" -NoLogo -Command " + quoted;
}

ConPtyProcess::ConPtyProcess() = default;

ConPtyProcess::~ConPtyProcess() {
    kill();
    if (reader_.joinable()) reader_.join();
    if (writer_.joinable()) writer_.join();
    closeHandles();
}

void ConPtyProcess::setError(const wchar_t* where, DWORD code) {
    lastError_ = std::wstring(where) + L": " + formatWin32Error(code) + L" (" + std::to_wstring(code) + L")";
}

bool ConPtyProcess::start(const ConPtyOptions& opts, OutputHandler onOutput, ExitHandler onExit) {
    if (nem::fakeproc::active()) {  // 確かめの偽の実行の間は端末の子も起こさない
        lastError_ = L"偽の実行の間は子を起こしません";
        return false;
    }
    if (running_.load() || reader_.joinable()) {
        lastError_ = L"start: already started";
        return false;
    }
    onOutput_ = std::move(onOutput);
    onExit_ = std::move(onExit);
    stopping_.store(false);
    exitReported_.store(false);
    exitCode_.store(-1);

    // 管: 親 -> 子（入力）、子 -> 親（出力）
    HANDLE inRead = nullptr;
    HANDLE outWrite = nullptr;
    if (!CreatePipe(&inRead, &inWrite_, nullptr, 0)) {
        setError(L"CreatePipe(in)", GetLastError());
        return false;
    }
    if (!CreatePipe(&outRead_, &outWrite, nullptr, 0)) {
        setError(L"CreatePipe(out)", GetLastError());
        CloseHandle(inRead);
        closeHandles();
        return false;
    }

    COORD size;
    size.X = static_cast<SHORT>(std::max(2, std::min(opts.cols, 32767)));
    size.Y = static_cast<SHORT>(std::max(1, std::min(opts.rows, 32767)));
    HRESULT hr = CreatePseudoConsole(size, inRead, outWrite, 0, &hpc_);
    // 疑似コンソール側の端は conhost に複製されるので、親の手元は閉じる。
    CloseHandle(inRead);
    CloseHandle(outWrite);
    if (FAILED(hr)) {
        hpc_ = nullptr;
        lastError_ = L"CreatePseudoConsole: HRESULT 0x";
        wchar_t hex[16];
        swprintf_s(hex, L"%08X", static_cast<unsigned>(hr));
        lastError_ += hex;
        closeHandles();
        return false;
    }

    // 起動情報（PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE）
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    // 親の標準ハンドルがリダイレクトされていると、子がそれを引き継いで疑似コンソールを通らない。
    // STARTF_USESTDHANDLES で null を指定し、子の標準ハンドルを疑似コンソールに向ける。
    si.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = nullptr;
    si.StartupInfo.hStdOutput = nullptr;
    si.StartupInfo.hStdError = nullptr;
    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    std::vector<unsigned char> attrBuf(attrSize);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
    if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &attrSize)) {
        setError(L"InitializeProcThreadAttributeList", GetLastError());
        closeHandles();
        return false;
    }
    if (!UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, hpc_, sizeof(HPCON),
                                   nullptr, nullptr)) {
        setError(L"UpdateProcThreadAttribute", GetLastError());
        DeleteProcThreadAttributeList(si.lpAttributeList);
        closeHandles();
        return false;
    }

    std::wstring cmdline = opts.command.empty() ? loginShellCommandLine(defaultShellPath()) : opts.command;
    std::wstring env = buildEnvironment(opts.env);
    std::vector<wchar_t> cmdBuf(cmdline.begin(), cmdline.end());
    cmdBuf.push_back(L'\0');

    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE,
                             EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
                             const_cast<wchar_t*>(env.c_str()), opts.cwd.empty() ? nullptr : opts.cwd.c_str(),
                             &si.StartupInfo, &pi);
    DWORD err = ok ? 0 : GetLastError();
    DeleteProcThreadAttributeList(si.lpAttributeList);
    if (!ok) {
        setError(L"CreateProcessW", err);
        closeHandles();
        return false;
    }
    process_ = pi.hProcess;
    thread_ = pi.hThread;
    pid_ = pi.dwProcessId;

    wakeWriter_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (wakeWriter_ == nullptr) {
        setError(L"CreateEventW", GetLastError());
        TerminateProcess(process_, 1);
        closeHandles();
        return false;
    }

    running_.store(true);
    reader_ = std::thread([this] { readerLoop(); });
    writer_ = std::thread([this] { writerLoop(); });
    return true;
}

void ConPtyProcess::readerLoop() {
    std::vector<char> buf(64 * 1024);
    for (;;) {
        DWORD n = 0;
        BOOL ok = ReadFile(outRead_, buf.data(), static_cast<DWORD>(buf.size()), &n, nullptr);
        if (!ok || n == 0) break; // 管が壊れた（conhost が終わった）・取り消された
        if (onOutput_ && !stopping_.load()) onOutput_(std::string_view(buf.data(), n));
    }
    // 子の終了コードを確かめて 1 回だけ知らせる
    if (process_ != nullptr) {
        WaitForSingleObject(process_, 2000);
        DWORD code = 0;
        if (GetExitCodeProcess(process_, &code) && code != STILL_ACTIVE) exitCode_.store(static_cast<int64_t>(code));
    }
    running_.store(false);
    if (!exitReported_.exchange(true) && onExit_) {
        int64_t c = exitCode_.load();
        onExit_(c < 0 ? 0xFFFFFFFFu : static_cast<uint32_t>(c));
    }
}

void ConPtyProcess::writerLoop() {
    HANDLE waits[2] = {wakeWriter_, process_};
    for (;;) {
        // 待ち行列を書き切る（§7.6: 捨てない・順序を保つ）
        for (;;) {
            std::string item;
            {
                std::lock_guard<std::mutex> lock(queueMutex_);
                if (queue_.empty()) break;
                item = std::move(queue_.front());
                queue_.pop_front();
            }
            size_t off = 0;
            bool failed = false;
            while (off < item.size()) {
                DWORD n = 0;
                if (!WriteFile(inWrite_, item.data() + off, static_cast<DWORD>(item.size() - off), &n, nullptr)) {
                    failed = true;
                    break;
                }
                off += n;
            }
            if (failed) { // 子が居なくなった: 残りは捨てる
                std::lock_guard<std::mutex> lock(queueMutex_);
                queue_.clear();
                break;
            }
        }
        if (stopping_.load()) break;
        DWORD r = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        if (r == WAIT_OBJECT_0 + 1 || r == WAIT_FAILED) {
            // 子が終わった。終了コードを取り、conhost が残りの出力を流す間を置いてから疑似コンソールを閉じる
            //（§12: ReadFile は ClosePseudoConsole まで返らないことがある）。
            DWORD code = 0;
            if (GetExitCodeProcess(process_, &code) && code != STILL_ACTIVE) exitCode_.store(static_cast<int64_t>(code));
            running_.store(false);
            Sleep(50);
            std::lock_guard<std::mutex> lock(queueMutex_);
            if (hpc_ != nullptr) {
                ClosePseudoConsole(hpc_);
                hpc_ = nullptr;
            }
            break;
        }
    }
}

void ConPtyProcess::write(std::string_view bytes) {
    if (bytes.empty() || !running_.load()) return;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        queue_.emplace_back(bytes.data(), bytes.size());
    }
    if (wakeWriter_ != nullptr) SetEvent(wakeWriter_);
}

bool ConPtyProcess::resize(int cols, int rows) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    if (hpc_ == nullptr) return false;
    COORD size;
    size.X = static_cast<SHORT>(std::max(2, std::min(cols, 32767)));
    size.Y = static_cast<SHORT>(std::max(1, std::min(rows, 32767)));
    return SUCCEEDED(ResizePseudoConsole(hpc_, size));
}

void ConPtyProcess::kill() {
    stopping_.store(true);
    if (process_ != nullptr) {
        DWORD code = 0;
        if (GetExitCodeProcess(process_, &code) && code == STILL_ACTIVE) TerminateProcess(process_, 1);
    }
    running_.store(false);
    if (wakeWriter_ != nullptr) SetEvent(wakeWriter_);
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        queue_.clear();
        if (hpc_ != nullptr) {
            ClosePseudoConsole(hpc_);
            hpc_ = nullptr;
        }
    }
    // ReadFile で待っている読み取りを解く
    if (reader_.joinable() && reader_.get_id() != std::this_thread::get_id()) {
        CancelSynchronousIo(static_cast<HANDLE>(reader_.native_handle()));
    }
}

std::optional<uint32_t> ConPtyProcess::exitCode() const {
    int64_t c = exitCode_.load();
    if (c < 0) return std::nullopt;
    return static_cast<uint32_t>(c);
}

void ConPtyProcess::closeHandles() {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        if (hpc_ != nullptr) {
            ClosePseudoConsole(hpc_);
            hpc_ = nullptr;
        }
    }
    auto close = [](HANDLE& h) {
        if (h != nullptr) {
            CloseHandle(h);
            h = nullptr;
        }
    };
    close(inWrite_);
    close(outRead_);
    close(thread_);
    close(process_);
    close(wakeWriter_);
}

} // namespace nem
