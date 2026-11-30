// 起動の口（ShellLaunch.h）。
#include "ShellLaunch.h"

#include <windows.h>

#include <cwctype>

namespace nem::shell {

std::wstring instanceName() {
  wchar_t home[2048];
  const DWORD n = GetEnvironmentVariableW(L"NEM_HOME", home, ARRAYSIZE(home));
  std::wstring name = L"nem-next";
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

bool forwardToInstance(const std::wstring& name, const std::string& payload, unsigned timeoutMs) {
  const ULONGLONG deadline = GetTickCount64() + timeoutMs;
  do {
    if (const HWND h = FindWindowExW(HWND_MESSAGE, nullptr, L"NemShellWake", name.c_str())) {
      DWORD pid = 0;
      GetWindowThreadProcessId(h, &pid);
      AllowSetForegroundWindow(pid);  // 渡した先が窓を前に出せるように
      COPYDATASTRUCT data{};
      data.dwData = static_cast<ULONG_PTR>(kLaunchMagic);
      data.cbData = static_cast<DWORD>(payload.size());
      data.lpData = payload.empty() ? nullptr : const_cast<char*>(payload.data());
      DWORD_PTR result = 0;
      if (!SendMessageTimeoutW(h, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 5000, &result))
        return false;  // 固まっている: 自分で起動する
      if (result == 1) return true;
    }
    Sleep(100);
  } while (GetTickCount64() < deadline);
  return false;
}

}  // namespace nem::shell
