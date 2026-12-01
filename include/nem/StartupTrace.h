// 起動の段の時刻（scripts\perf.ps1 -Select stages）。環境変数 NEM_STARTUP_LOG がある時だけ "<段> <時刻>" を追記する。
// 時刻は GetSystemTimePreciseAsFileTime（100ns。プロセスの開始の時刻と比べられる）。無いときの費用は旗の判定 1 つ。
#pragma once
#include <windows.h>

#include <cstdio>
#include <string>

namespace nem {

inline void startupTrace(const char* stage) {
  static const std::wstring path = [] {
    wchar_t b[1024];
    const DWORD n = GetEnvironmentVariableW(L"NEM_STARTUP_LOG", b, 1024);
    return n && n < 1024 ? std::wstring(b, n) : std::wstring();
  }();
  if (path.empty()) return;
  FILETIME t;
  GetSystemTimePreciseAsFileTime(&t);
  char line[256];
  const int len = snprintf(line, sizeof(line), "%s %llu\n", stage,
                           (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime);
  if (len <= 0 || len >= static_cast<int>(sizeof(line))) return;
  const HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(f, line, static_cast<DWORD>(len), &written, nullptr);
  CloseHandle(f);
}

}  // namespace nem
