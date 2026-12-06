// 起動の口（ShellLaunch.h）。
#include "ShellLaunch.h"

#include <windows.h>
#include <sddl.h>

#include <atomic>
#include <cwctype>
#include <memory>
#include <thread>
#include <vector>

namespace nem::shell {

std::wstring instanceName() {
  wchar_t home[2048];
  const DWORD n = GetEnvironmentVariableW(L"NEM_HOME", home, ARRAYSIZE(home));
  std::wstring name = L"nem";
  if (n == 0 || n >= ARRAYSIZE(home)) return name;
  unsigned long long hash = 14695981039346656037ULL;  // FNV-1a
  for (DWORD i = 0; i < n; ++i) {
    const wchar_t c = home[i] == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(home[i]));
    hash ^= static_cast<unsigned long long>(c);
    hash *= 1099511628211ULL;
  }
  name += L".";
  for (int shift = 60; shift >= 0; shift -= 4) name += L"0123456789abcdef"[(hash >> shift) & 0xF];
  return name;
}

InstanceClaim::InstanceClaim(const std::wstring& name) {
  handle_ = CreateMutexW(nullptr, FALSE, (L"Local\\" + name + L".instance").c_str());
  first_ = !handle_ || GetLastError() != ERROR_ALREADY_EXISTS;
}

InstanceClaim::~InstanceClaim() {
  if (handle_) CloseHandle(handle_);
}

namespace {

constexpr char kHello[] = "NEM1\n";  // 先頭の 5 バイト。これが無い送り手は捨てる

// パイプの名前。ログオンのセッションごとに分ける（ミューテックスが Local\ なので、別のセッションの nem へ渡さない）
std::wstring pipeName(const std::wstring& name) {
  DWORD session = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session);
  return L"\\\\.\\pipe\\" + name + L".s" + std::to_wstring(session) + L".launch";
}

struct HandleCloser {
  void operator()(HANDLE h) const {
    if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
};
using Handle = std::unique_ptr<void, HandleCloser>;

// プロセスの利用者の SID（バイト列）。取れなければ空
std::vector<unsigned char> userSid(HANDLE process) {
  HANDLE raw = nullptr;
  if (!OpenProcessToken(process, TOKEN_QUERY, &raw)) return {};
  Handle token(raw);
  DWORD need = 0;
  GetTokenInformation(token.get(), TokenUser, nullptr, 0, &need);
  if (need == 0) return {};
  std::vector<unsigned char> buf(need);
  if (!GetTokenInformation(token.get(), TokenUser, buf.data(), need, &need)) return {};
  const PSID sid = reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid;
  const DWORD len = GetLengthSid(sid);
  return std::vector<unsigned char>(static_cast<unsigned char*>(sid), static_cast<unsigned char*>(sid) + len);
}

// 本人だけに開く DACL（SYSTEM・管理者にも与えない。本人のアカウントが打った起動だけを受ける）
bool buildSecurity(SECURITY_ATTRIBUTES& sa, PSECURITY_DESCRIPTOR& descriptor) {
  const std::vector<unsigned char> sid = userSid(GetCurrentProcess());
  if (sid.empty()) return false;
  LPWSTR sidText = nullptr;
  if (!ConvertSidToStringSidW(const_cast<PSID>(static_cast<const void*>(sid.data())), &sidText)) return false;
  const std::wstring sddl = L"D:P(A;;GRGW;;;" + std::wstring(sidText) + L")";
  LocalFree(sidText);
  if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) return false;
  sa = {sizeof(sa), descriptor, FALSE};
  return true;
}

// 重ね合わせ I/O の完了を待つ。stop が立てば取り消して false。timeout は ms（INFINITE 可）。成功で bytes に転送量
bool waitIo(HANDLE pipe, OVERLAPPED& ov, HANDLE stop, DWORD timeout, DWORD& bytes, bool& cancelled) {
  HANDLE waits[2] = {ov.hEvent, stop};
  const DWORD w = WaitForMultipleObjects(stop ? 2 : 1, waits, FALSE, timeout);
  if (w == WAIT_OBJECT_0) return GetOverlappedResult(pipe, &ov, &bytes, FALSE) != 0;
  cancelled = true;
  CancelIoEx(pipe, &ov);
  GetOverlappedResult(pipe, &ov, &bytes, TRUE);
  return false;
}

}  // namespace

struct LaunchServer::Impl {
  std::wstring path;
  Deliver deliver;
  Handle stop;
  std::thread thread;
  std::atomic<bool> up{false};
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  SECURITY_ATTRIBUTES sa{};

  HANDLE createInstance(bool first) {
    return CreateNamedPipeW(path.c_str(),
                            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
                            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, PIPE_UNLIMITED_INSTANCES,
                            4096, 1 << 20, 0, &sa);
  }

  // 1 人の送り手の 1 通を読む（相手が黙っても 5 秒で切る）。答えは 1 バイト（1 = 受け取った・0 = まだ受けられない）
  void serve(HANDLE pipe) {
    Handle ev(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    std::string data;
    bool complete = false, cancelled = false;
    for (;;) {
      char chunk[8192];
      OVERLAPPED ov{};
      ov.hEvent = ev.get();
      ResetEvent(ev.get());
      DWORD got = 0;
      DWORD err = ReadFile(pipe, chunk, sizeof(chunk), &got, &ov) ? ERROR_SUCCESS : GetLastError();
      if (err == ERROR_IO_PENDING) {
        if (waitIo(pipe, ov, stop.get(), 5000, got, cancelled)) err = ERROR_SUCCESS;
        else if (cancelled) return;
        else err = GetLastError();  // GetOverlappedResult の失敗（ERROR_MORE_DATA は続きがある）
      }
      if (err != ERROR_SUCCESS && err != ERROR_MORE_DATA) break;
      data.append(chunk, got);
      if (data.size() > (64u << 20)) break;
      if (err == ERROR_SUCCESS) {
        complete = true;
        break;
      }
    }
    char reply = 0;
    if (complete && data.rfind(kHello, 0) == 0 && deliver(data.substr(sizeof(kHello) - 1))) reply = 1;
    OVERLAPPED ov{};
    ov.hEvent = ev.get();
    ResetEvent(ev.get());
    DWORD wrote = 0;
    if (!WriteFile(pipe, &reply, 1, &wrote, &ov) && GetLastError() == ERROR_IO_PENDING) waitIo(pipe, ov, stop.get(), 5000, wrote, cancelled);
    FlushFileBuffers(pipe);
  }

  void run() {
    Handle ev(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    bool first = true;
    for (;;) {
      Handle pipe(createInstance(first));
      if (pipe.get() == INVALID_HANDLE_VALUE) {
        if (first) return;  // 先に作った物がある（同じ名前を取られている）: 受け口なし
        Sleep(100);
        if (WaitForSingleObject(stop.get(), 0) == WAIT_OBJECT_0) return;
        continue;
      }
      if (first) {
        first = false;
        up = true;
      }
      OVERLAPPED ov{};
      ov.hEvent = ev.get();
      ResetEvent(ev.get());
      const BOOL connected = ConnectNamedPipe(pipe.get(), &ov);
      DWORD err = connected ? ERROR_SUCCESS : GetLastError();
      bool cancelled = false;
      if (!connected && err == ERROR_IO_PENDING) {
        DWORD bytes = 0;
        if (!waitIo(pipe.get(), ov, stop.get(), INFINITE, bytes, cancelled)) {
          if (cancelled) return;
          continue;
        }
      } else if (!connected && err != ERROR_PIPE_CONNECTED) {
        continue;
      }
      serve(pipe.get());
      DisconnectNamedPipe(pipe.get());
    }
  }
};

LaunchServer::LaunchServer(const std::wstring& name, Deliver deliver) : impl_(std::make_unique<Impl>()) {
  impl_->path = pipeName(name);
  impl_->deliver = std::move(deliver);
  impl_->stop.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
  if (!buildSecurity(impl_->sa, impl_->descriptor)) return;  // 本人だけの DACL を作れなければ受けない（誰にでも開く口は作らない）
  // 最初のインスタンスを作れたか（同じ名前を先に取られていないか）を確かめてから返す
  impl_->thread = std::thread([p = impl_.get()] { p->run(); });
  for (int i = 0; i < 100 && !impl_->up && impl_->thread.joinable(); ++i) {
    Sleep(5);
    if (impl_->up) break;
  }
}

LaunchServer::~LaunchServer() {
  if (!impl_) return;
  if (impl_->stop) SetEvent(impl_->stop.get());
  if (impl_->thread.joinable()) impl_->thread.join();
  if (impl_->descriptor) LocalFree(impl_->descriptor);
}

bool LaunchServer::ok() const { return impl_ && impl_->up; }

bool forwardToInstance(const std::wstring& name, const std::string& payload, unsigned timeoutMs) {
  const ULONGLONG deadline = GetTickCount64() + timeoutMs;
  const std::wstring path = pipeName(name);
  const std::vector<unsigned char> mine = userSid(GetCurrentProcess());
  const std::string message = std::string(kHello) + payload;
  do {
    Handle pipe(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
    if (pipe.get() != INVALID_HANDLE_VALUE) {
      // 受け口が本人のプロセスの物か（同じ名前を別の利用者に取られていたら、要求を渡さない）
      ULONG serverPid = 0;
      bool sameUser = false;
      if (GetNamedPipeServerProcessId(pipe.get(), &serverPid) && !mine.empty()) {
        if (Handle proc{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, serverPid)}) sameUser = userSid(proc.get()) == mine;
      }
      if (!sameUser) return false;
      DWORD mode = PIPE_READMODE_MESSAGE;
      SetNamedPipeHandleState(pipe.get(), &mode, nullptr, nullptr);
      DWORD wrote = 0;
      char reply = 0;
      DWORD got = 0;
      if (WriteFile(pipe.get(), message.data(), static_cast<DWORD>(message.size()), &wrote, nullptr) && wrote == message.size() &&
          ReadFile(pipe.get(), &reply, 1, &got, nullptr) && got == 1 && reply == 1)
        return true;
      // 「まだ受けられない」（相手の起動の途中）か途中で切れた: 待って繰り返す。固まった相手へは待ち続けない
    } else {
      const DWORD err = GetLastError();
      if (err == ERROR_PIPE_BUSY) WaitNamedPipeW(path.c_str(), 200);
      else if (err == ERROR_ACCESS_DENIED) return false;  // 本人でない物が名前を持っている: 自分で起動する
    }
    Sleep(100);
  } while (GetTickCount64() < deadline);
  return false;
}

}  // namespace nem::shell
