// NemCore: 子プロセスを起こして出力を集める土台（W-11）。Win32 の窓・描画には依存しない（kernel32 だけ）。
#include "nem/FakeProcess.h"
#include "ProcessRunner.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cwchar>

namespace nem {

namespace {

// ---- 文字コード ----

bool tryDecode(const std::string& bytes, UINT cp, bool strict, std::wstring& out) {
    if (bytes.empty()) { out.clear(); return true; }
    DWORD flags = strict ? MB_ERR_INVALID_CHARS : 0;
    int n = MultiByteToWideChar(cp, flags, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (n <= 0) return false;
    out.assign(static_cast<size_t>(n), L'\0');
    n = MultiByteToWideChar(cp, flags, bytes.data(), static_cast<int>(bytes.size()), out.data(), n);
    if (n <= 0) return false;
    out.resize(static_cast<size_t>(n));
    return true;
}

void crlfToLf(std::wstring& s) {
    std::wstring r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\r' && i + 1 < s.size() && s[i + 1] == L'\n') continue;
        r += s[i];
    }
    s.swap(r);
}

// ---- 環境ブロック ----

// いまの環境に extra を重ねた環境ブロック（NAME=VALUE\0 … \0\0）。
std::vector<wchar_t> buildEnvBlock(const EnvPairs& extra) {
    std::vector<std::pair<std::wstring, std::wstring>> env;
    LPWCH block = GetEnvironmentStringsW();
    if (block) {
        for (const wchar_t* p = block; *p; p += wcslen(p) + 1) {
            std::wstring entry(p);
            size_t eq = entry.find(L'=', 1); // 先頭の `=`（cmd の隠し変数 =C: など）は名前の一部
            if (eq == std::wstring::npos) continue;
            env.emplace_back(entry.substr(0, eq), entry.substr(eq + 1));
        }
        FreeEnvironmentStringsW(block);
    }
    for (const auto& kv : extra) {
        bool found = false;
        for (auto& e : env) {
            if (_wcsicmp(e.first.c_str(), kv.first.c_str()) == 0) { e.second = kv.second; found = true; break; }
        }
        if (!found) env.emplace_back(kv);
    }
    // CreateProcess の環境ブロックは名前順（大小区別なし）に並べる（cmd が探すときの約束）。
    std::sort(env.begin(), env.end(), [](const auto& a, const auto& b) { return _wcsicmp(a.first.c_str(), b.first.c_str()) < 0; });
    std::vector<wchar_t> out;
    for (const auto& e : env) {
        out.insert(out.end(), e.first.begin(), e.first.end());
        out.push_back(L'=');
        out.insert(out.end(), e.second.begin(), e.second.end());
        out.push_back(L'\0');
    }
    out.push_back(L'\0');
    return out;
}

std::wstring lastErrorMessage(DWORD code) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, code, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::wstring s = n && buf ? std::wstring(buf, n) : L"";
    if (buf) LocalFree(buf);
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    return s;
}

// ---- 子を起こす（共通） ----

struct Spawned {
    HANDLE job = nullptr;      // 子と孫をまとめて止める（閉じると残りも止まる。KILL_ON_JOB_CLOSE は付けない）
    HANDLE process = nullptr;
    HANDLE outRead = nullptr;  // 子の stdout+stderr を読む側
    HANDLE inWrite = nullptr;  // 子の stdin に書く側（要らなければ nullptr）
    DWORD pid = 0;
    std::wstring error;
};

// application が nullptr でなければ、そのファイルを直接起こす（commandLine はその引数まで含むコマンドライン）。
//   quietErrors: 起こせないとき・子が起動で失敗するときに、画面へダイアログを出さない（子はエラーモードを受け継ぐ）。
Spawned spawn(const wchar_t* application, std::wstring cmdLine, const std::wstring& directory, const EnvPairs& extraEnv, bool wantStdin,
              bool quietErrors) {
    Spawned sp;
    if (nem::fakeproc::active()) {  // 確かめの偽の実行の間は、ここから先へ進まない（子を起こさない）
        sp.error = L"偽の実行の間は子を起こしません";
        return sp;
    }
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE outRead = nullptr, outWrite = nullptr;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0)) { sp.error = L"CreatePipe: " + lastErrorMessage(GetLastError()); return sp; }
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE inRead = nullptr, inWrite = nullptr;
    if (!CreatePipe(&inRead, &inWrite, &sa, 0)) {
        CloseHandle(outRead); CloseHandle(outWrite);
        sp.error = L"CreatePipe(stdin): " + lastErrorMessage(GetLastError()); return sp;
    }
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = inRead;
    si.StartupInfo.hStdOutput = outWrite;
    si.StartupInfo.hStdError = outWrite; // 標準出力と標準エラーは混ぜる（features.md §4）

    // 子は起こした時点からジョブの中に置く（PROC_THREAD_ATTRIBUTE_JOB_LIST）。時間切れ・中止で孫まで止める
    //   （cmd.exe だけを止めると、孫が出力の端を握り続けて読みが終わらない）。
    //   継がせる口は子の 2 つだけ（PROC_THREAD_ATTRIBUTE_HANDLE_LIST。同時に起こした別の子へ端が漏れない）。
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    HANDLE inherit[2] = {inRead, outWrite};
    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 2, 0, &attrSize);
    std::vector<unsigned char> attrBuf(attrSize);
    auto attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
    const bool attrInit = job && InitializeProcThreadAttributeList(attrs, 2, 0, &attrSize);
    if (!attrInit ||
        !UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &job, sizeof(job), nullptr, nullptr) ||
        !UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), nullptr, nullptr)) {
        sp.error = L"Job: " + lastErrorMessage(GetLastError());
        if (attrInit) DeleteProcThreadAttributeList(attrs);
        if (job) CloseHandle(job);
        CloseHandle(outRead); CloseHandle(outWrite); CloseHandle(inRead); CloseHandle(inWrite);
        return sp;
    }
    si.lpAttributeList = attrs;

    std::vector<wchar_t> env = buildEnvBlock(extraEnv);
    PROCESS_INFORMATION pi{};
    const wchar_t* dir = directory.empty() ? nullptr : directory.c_str();
    BOOL ok = FALSE;
    DWORD err = 0;
    {
        // エラーモードはプロセス全体の値（子が受け継ぐ）なので、立てて起こして戻すまでを 1 つずつにする
        static std::mutex errorModeMutex;
        std::unique_lock<std::mutex> lock(errorModeMutex, std::defer_lock);
        constexpr UINT kQuiet = SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX;
        UINT previousProcess = 0;
        DWORD previousThread = 0;
        if (quietErrors) {
            lock.lock();
            previousProcess = SetErrorMode(kQuiet);
            SetErrorMode(previousProcess | kQuiet);
            SetThreadErrorMode(kQuiet, &previousThread);
        }
        ok = CreateProcessW(application, cmdLine.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT, env.data(), dir,
                            &si.StartupInfo, &pi);
        err = ok ? 0 : GetLastError();
        if (quietErrors) {
            SetThreadErrorMode(previousThread, nullptr);
            SetErrorMode(previousProcess);
        }
    }
    DeleteProcThreadAttributeList(attrs);
    // 親側は子に渡した端を閉じる（閉じないと EOF が来ない）
    CloseHandle(outWrite);
    CloseHandle(inRead);
    if (!ok) {
        CloseHandle(outRead); CloseHandle(inWrite); CloseHandle(job);
        sp.error = L"CreateProcess: " + lastErrorMessage(err);
        return sp;
    }
    CloseHandle(pi.hThread);
    sp.job = job;
    sp.process = pi.hProcess;
    sp.pid = pi.dwProcessId;
    sp.outRead = outRead;
    if (wantStdin) sp.inWrite = inWrite; else CloseHandle(inWrite);
    return sp;
}

int exitCodeOf(HANDLE process) {
    DWORD code = 0;
    if (!GetExitCodeProcess(process, &code)) return -1;
    return static_cast<int>(code);
}

} // namespace

// ---- 公開 ----

std::wstring cmdQuote(const std::wstring& s) {
    std::wstring r = L"\"";
    for (wchar_t c : s) {
        if (c == L'"') r += L"\\\"";
        else if (c == L'%') r += L"%%";
        else r += c;
    }
    r += L'"';
    return r;
}

std::wstring buildCmdLine(const std::wstring& command) {
    // /s: 最初と最後の " を外して残りをそのまま渡す（中の " はそのまま）。/d: AutoRun を読まない。
    // 子のコンソールを UTF-8 にする（chcp 65001 相当。W-11）。chcp は >nul で黙らせる。
    return L"cmd.exe /d /s /c \"chcp 65001>nul & " + command + L"\"";
}

std::pair<std::wstring, std::wstring> decodeProcessOutput(const std::string& bytes) {
    std::wstring out;
    std::wstring how;
    if (tryDecode(bytes, CP_UTF8, true, out)) how = L"utf-8";
    else if (tryDecode(bytes, 932, true, out)) how = L"cp932";
    else { tryDecode(bytes, CP_UTF8, false, out); how = L"utf-8?"; }
    crlfToLf(out);
    return {out, how};
}

std::wstring stripAnsiColors(const std::wstring& s) {
    std::wstring r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == 0x1b && i + 1 < s.size() && s[i + 1] == L'[') {
            size_t j = i + 2;
            while (j < s.size() && !(s[j] >= 0x40 && s[j] <= 0x7e)) ++j; // 数字・; を飛ばして終端の文字まで
            i = j; // 終端の文字も捨てる
            continue;
        }
        r += s[i];
    }
    return r;
}

EnvPairs toolEnv() {
    return {{L"TERM", L"dumb"}, {L"NO_COLOR", L"1"}, {L"CLICOLOR", L"0"}};
}

namespace {

// 起こした子の標準入力を書き、出力を読み切って（timeoutSeconds まで）片付ける。
ProcessResult collect(Spawned sp, const std::string& stdinUtf8, int timeoutSeconds) {
    ProcessResult res;
    if (timeoutSeconds < 1) timeoutSeconds = 1;
    if (!sp.error.empty()) { res.status = -1; res.error = sp.error; return res; }

    // 標準入力は別スレッドで書く（大きいと読みと詰まり合うため）
    std::thread writer([h = sp.inWrite, data = stdinUtf8]() {
        size_t off = 0;
        while (off < data.size()) {
            DWORD w = 0;
            if (!WriteFile(h, data.data() + off, static_cast<DWORD>(data.size() - off), &w, nullptr)) break;
            off += w;
        }
        CloseHandle(h);
    });

    std::string bytes;
    std::thread reader([h = sp.outRead, &bytes]() {
        char buf[8192];
        DWORD n = 0;
        while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n > 0) bytes.append(buf, n);
    });

    // 待つのは「出力を読み切るまで」（nem.mac と同じ）。子（と孫）が書く端を全部閉じるまで読みは終わらないので、
    //   時間切れならジョブごと止める。
    if (WaitForSingleObject(reader.native_handle(), static_cast<DWORD>(timeoutSeconds) * 1000u) == WAIT_TIMEOUT) {
        res.timedOut = true;
        TerminateJobObject(sp.job, 1);
    }
    reader.join();
    WaitForSingleObject(sp.process, 5000);
    writer.join();
    CloseHandle(sp.outRead);
    res.status = exitCodeOf(sp.process);
    CloseHandle(sp.process);
    CloseHandle(sp.job);
    res.output = decodeProcessOutput(bytes).first;
    return res;
}

} // namespace

ProcessResult runProcess(const std::wstring& command, const std::wstring& directory, const std::string& stdinUtf8,
                         int timeoutSeconds, const EnvPairs& extraEnv) {
    if (nem::fakeproc::active()) {
        const nem::fakeproc::Run f = nem::fakeproc::handler()(command, directory, stdinUtf8);
        ProcessResult r;
        r.error = f.error;
        r.status = f.error.empty() ? f.status : -1;
        r.timedOut = f.timedOut;
        r.output = decodeProcessOutput(f.output).first;
        return r;
    }
    return collect(spawn(nullptr, buildCmdLine(command), directory, extraEnv, true, false), stdinUtf8, timeoutSeconds);
}

bool isAppExecutionAlias(const std::wstring& path) {
    constexpr DWORD kTagAppExecLink = 0x8000001B; // IO_REPARSE_TAG_APPEXECLINK
    WIN32_FIND_DATAW data{};
    const HANDLE h = FindFirstFileExW(path.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    return (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && data.dwReserved0 == kTagAppExecLink;
}

std::wstring executableProblem(const std::wstring& path) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return L"読めない: " + lastErrorMessage(GetLastError());
    struct Closer {
        HANDLE h;
        ~Closer() { CloseHandle(h); }
    } closer{file};
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) return L"読めない: " + lastErrorMessage(GetLastError());
    const unsigned long long length = static_cast<unsigned long long>(size.QuadPart);
    // offset から bytes を読めたら true（ファイルの外は読まない）
    auto readAt = [&](unsigned long long offset, void* out, DWORD bytes) {
        if (offset > length || bytes > length - offset) return false;
        LARGE_INTEGER at{};
        at.QuadPart = static_cast<LONGLONG>(offset);
        DWORD got = 0;
        return SetFilePointerEx(file, at, nullptr, FILE_BEGIN) && ReadFile(file, out, bytes, &got, nullptr) && got == bytes;
    };

    IMAGE_DOS_HEADER dos{};
    if (!readAt(0, &dos, sizeof(dos))) return length == 0 ? L"中身が空" : L"実行ファイルではない（小さすぎる）";
    if (dos.e_magic != IMAGE_DOS_SIGNATURE) return L"実行ファイルではない（MZ で始まらない）";
    DWORD signature = 0;
    IMAGE_FILE_HEADER header{};
    const unsigned long long pe = dos.e_lfanew > 0 ? static_cast<unsigned long long>(dos.e_lfanew) : 0;
    if (pe == 0 || !readAt(pe, &signature, sizeof(signature)) || signature != IMAGE_NT_SIGNATURE ||
        !readAt(pe + sizeof(signature), &header, sizeof(header)))
        return L"実行ファイルではない（PE の頭が無い。16 ビットの形か、壊れている）";
    if (header.Machine != IMAGE_FILE_MACHINE_AMD64 && header.Machine != IMAGE_FILE_MACHINE_I386) {
        wchar_t machine[16];
        swprintf(machine, 16, L"0x%04X", header.Machine);
        return std::wstring(L"x64 の PC で動かない形式（machine ") + machine + (header.Machine == IMAGE_FILE_MACHINE_ARM64 ? L"・ARM64）" : L"）");
    }
    if (!(header.Characteristics & IMAGE_FILE_EXECUTABLE_IMAGE) || (header.Characteristics & IMAGE_FILE_DLL))
        return L"起こせる実行ファイルではない（DLL か、作りかけ）";
    WORD magic = 0;
    const unsigned long long optional = pe + sizeof(signature) + sizeof(header);
    if (!readAt(optional, &magic, sizeof(magic)) || (magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC && magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC))
        return L"壊れている（PE の任意の頭が読めない）";
    const unsigned long long sections = optional + header.SizeOfOptionalHeader;
    if (header.NumberOfSections == 0 || header.NumberOfSections > 96) return L"壊れている（節の数がおかしい）";
    for (WORD i = 0; i < header.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!readAt(sections + i * sizeof(section), &section, sizeof(section))) return L"壊れている（節の表が欠けている）";
        DWORD stored = section.SizeOfRawData;
        if (section.Misc.VirtualSize != 0 && section.Misc.VirtualSize < stored) stored = section.Misc.VirtualSize;
        if (stored != 0 && static_cast<unsigned long long>(section.PointerToRawData) + stored > length)
            return L"壊れている（ファイルが途中で切れている）";
    }
    return L"";
}

ProcessResult runProgram(const std::wstring& path, const std::wstring& arguments, const std::wstring& directory, int timeoutSeconds,
                         const EnvPairs& extraEnv) {
    ProcessResult refused;
    refused.status = -1;
    // .bat・.cmd を直接起こすと Windows が cmd を挟むので、.exe の他は起こさない
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos || _wcsicmp(path.c_str() + dot, L".exe") != 0) {
        refused.error = L"起こさない: .exe ではない";
        return refused;
    }
    if (path.find(L'"') != std::wstring::npos) {
        refused.error = L"起こさない: 名前に引用符がある";
        return refused;
    }
    const std::wstring problem = executableProblem(path);
    if (!problem.empty()) {
        refused.error = L"起こさない: " + problem;
        return refused;
    }
    std::wstring commandLine = L"\"" + path + L"\"";
    if (!arguments.empty()) commandLine += L" " + arguments;
    return collect(spawn(path.c_str(), commandLine, directory, extraEnv, false, true), std::string(), timeoutSeconds);
}

// ---- 非同期 ----

struct AsyncProcess::Impl {
    HANDLE job = nullptr;
    HANDLE process = nullptr;
    HANDLE outRead = nullptr;
};

AsyncProcess::AsyncProcess() : impl_(std::make_unique<Impl>()) {}

AsyncProcess::~AsyncProcess() {
    if (started_ && impl_->job && !exited_) {
        TerminateJobObject(impl_->job, 1);
    }
    if (reader_.joinable()) reader_.join();
    if (impl_->outRead) CloseHandle(impl_->outRead);
    if (impl_->process) CloseHandle(impl_->process);
    if (impl_->job) CloseHandle(impl_->job);
}

bool AsyncProcess::start(const std::wstring& command, const std::wstring& directory, const EnvPairs& extraEnv) {
    if (started_) { error_ = L"already started"; return false; }
    if (nem::fakeproc::active()) {
        const nem::fakeproc::Run f = nem::fakeproc::handler()(command, directory, std::string());
        if (!f.error.empty()) { error_ = f.error; return false; }
        const std::wstring text = decodeProcessOutput(f.output).first;
        std::size_t at = 0;
        while (at < text.size()) {
            std::size_t nl = text.find(L'\n', at);
            if (nl == std::wstring::npos) nl = text.size();
            pendingLines_.push_back(text.substr(at, nl - at));
            at = nl + 1;
        }
        status_ = f.status;
        exited_ = !f.hold;
        started_ = true;
        return true;
    }
    Spawned sp = spawn(nullptr, buildCmdLine(command), directory, extraEnv, false, false);
    if (!sp.error.empty()) { error_ = sp.error; return false; }
    impl_->job = sp.job;
    impl_->process = sp.process;
    impl_->outRead = sp.outRead;
    pid_ = sp.pid;
    started_ = true;
    reader_ = std::thread([this]() { readerThread(); });
    return true;
}

void AsyncProcess::readerThread() {
    char buf[8192];
    DWORD n = 0;
    while (ReadFile(impl_->outRead, buf, sizeof(buf), &n, nullptr) && n > 0) {
        std::lock_guard<std::mutex> lk(mu_);
        carry_.append(buf, n);
        // LF は UTF-8 でも CP932 でも多バイトの途中に現れないので、バイト列のまま行に切れる
        size_t pos;
        while ((pos = carry_.find('\n')) != std::string::npos) {
            std::string line = carry_.substr(0, pos);
            carry_.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            pendingLines_.push_back(decodeProcessOutput(line).first);
        }
    }
    WaitForSingleObject(impl_->process, INFINITE);
    std::lock_guard<std::mutex> lk(mu_);
    if (!carry_.empty()) {
        std::string line = carry_;
        carry_.clear();
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pendingLines_.push_back(decodeProcessOutput(line).first);
    }
    status_ = exitCodeOf(impl_->process);
    exited_ = true;
}

bool AsyncProcess::running() const {
    return started_ && !exitDelivered_;
}

void AsyncProcess::kill() {
    if (nem::fakeproc::active() && started_) {
        std::lock_guard<std::mutex> lk(mu_);
        if (!exited_) { killed_ = true; exited_ = true; status_ = 1; }
        return;
    }
    if (!started_ || !impl_->job) return;
    killed_ = true;
    TerminateJobObject(impl_->job, 1);
}

int AsyncProcess::pump(const LineHandler& onLine, const ExitHandler& onExit) {
    if (!started_ || exitDelivered_) return 0;
    std::vector<std::wstring> lines;
    bool deliverExit = false;
    int status = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        lines.swap(pendingLines_);
        if (exited_) { deliverExit = true; status = status_; }
    }
    for (const auto& l : lines) if (onLine) onLine(l);
    if (deliverExit) {
        exitDelivered_ = true;
        if (reader_.joinable()) reader_.join();
        if (onExit) onExit(status, killed_.load());
    }
    return static_cast<int>(lines.size());
}

void AsyncProcess::waitAndPump(const LineHandler& onLine, const ExitHandler& onExit, int timeoutMs) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    bool killedForTimeout = false;
    while (running()) {
        pump(onLine, onExit);
        if (!running()) break;
        if (!killedForTimeout && std::chrono::steady_clock::now() >= deadline) {
            kill();
            killedForTimeout = true;
        }
        Sleep(5);
    }
}

} // namespace nem
