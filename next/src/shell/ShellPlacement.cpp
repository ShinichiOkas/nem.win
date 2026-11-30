// 最初の窓の位置と大きさ（ShellPlacement.h）。
#include "ShellPlacement.h"

#include <cstdio>
#include <string>

namespace nem::shell {

namespace {

std::wstring stateDirectory() {
  wchar_t buf[2048];
  const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, ARRAYSIZE(buf));
  return (n > 0 && n < ARRAYSIZE(buf)) ? std::wstring(buf, n) + L"\\nem-next" : std::wstring();
}

}  // namespace

bool loadWindowPlacement(WINDOWPLACEMENT* out, bool requireVisible) {
  const std::wstring dir = stateDirectory();
  FILE* f = nullptr;
  if (dir.empty() || _wfopen_s(&f, (dir + L"\\window.txt").c_str(), L"r") != 0 || !f) return false;
  long l = 0, t = 0, r = 0, b = 0;
  int maximized = 0;
  const int got = fwscanf_s(f, L"%ld %ld %ld %ld %d", &l, &t, &r, &b, &maximized);
  fclose(f);
  if (got != 5 || r - l < 200 || b - t < 150) return false;
  const RECT rect{l, t, r, b};
  if (requireVisible && !MonitorFromRect(&rect, MONITOR_DEFAULTTONULL)) return false;  // 画面の構成が変わって見えない位置
  *out = WINDOWPLACEMENT{sizeof(WINDOWPLACEMENT)};
  out->showCmd = maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
  out->rcNormalPosition = rect;
  return true;
}

void saveWindowPlacement(HWND hwnd) {
  const std::wstring dir = stateDirectory();
  WINDOWPLACEMENT p{sizeof(WINDOWPLACEMENT)};
  if (dir.empty() || !GetWindowPlacement(hwnd, &p)) return;
  const bool maximized = p.showCmd == SW_SHOWMAXIMIZED || (p.showCmd == SW_SHOWMINIMIZED && (p.flags & WPF_RESTORETOMAXIMIZED));
  CreateDirectoryW(dir.c_str(), nullptr);
  FILE* f = nullptr;
  if (_wfopen_s(&f, (dir + L"\\window.txt").c_str(), L"w") != 0 || !f) return;
  const RECT& r = p.rcNormalPosition;
  fwprintf(f, L"%ld %ld %ld %ld %d\n", r.left, r.top, r.right, r.bottom, maximized ? 1 : 0);
  fclose(f);
}

}  // namespace nem::shell
