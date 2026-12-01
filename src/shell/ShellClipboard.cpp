// クリップボードと警告音（OS の葉）。クリップボードの読み書きは main の src/NemWin/Clipboard.cpp から。
// NEM_NO_CLIPBOARD=1（と試験の形）なら OS のクリップボードに触れず、プロセスの中だけで持つ（試験で利用者の物を壊さない）。
#include <windows.h>

#include <cstring>
#include <mutex>

#include "Shell.h"

namespace nem::shell {

namespace {

std::mutex g_localMutex;
std::optional<std::wstring> g_local;

bool envIsOne(const wchar_t* name) {
  wchar_t buf[8];
  const DWORD n = GetEnvironmentVariableW(name, buf, ARRAYSIZE(buf));
  return n == 1 && buf[0] == L'1';
}

// 持ち主の窓は UI のスレッドの起こし用の窓（そのスレッドはメッセージを回すので、ほかのアプリを待たせない）
HWND ownerWindow() {
  HWND h = nullptr;
  while ((h = FindWindowExW(HWND_MESSAGE, h, L"NemShellWake", nullptr)) != nullptr) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return h;
  }
  return nullptr;
}

bool openRetry(HWND owner) {
  for (int i = 0; i < 5; ++i) {
    if (OpenClipboard(owner)) return true;
    Sleep(5);
  }
  return false;
}

}  // namespace

std::optional<std::wstring> Shell::readClipboard() {
  if (testMode() || envIsOne(L"NEM_NO_CLIPBOARD")) {
    std::lock_guard<std::mutex> lock(g_localMutex);
    return g_local;
  }
  if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !openRetry(ownerWindow())) return std::nullopt;
  std::optional<std::wstring> result;
  if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
    if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h))) {
      const size_t max = GlobalSize(h) / sizeof(wchar_t);
      std::wstring text;
      for (size_t i = 0; i < max && p[i] != L'\0'; ++i) {
        if (p[i] == L'\r' && i + 1 < max && p[i + 1] == L'\n') continue;
        text += p[i];
      }
      result = std::move(text);
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  return result;
}

void Shell::writeClipboard(const std::wstring& text) {
  if (testMode() || envIsOne(L"NEM_NO_CLIPBOARD")) {
    std::lock_guard<std::mutex> lock(g_localMutex);
    g_local = text;
    return;
  }
  std::wstring crlf;
  crlf.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == L'\n' && (i == 0 || text[i - 1] != L'\r')) crlf += L'\r';
    crlf += text[i];
  }
  const size_t bytes = (crlf.size() + 1) * sizeof(wchar_t);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (!mem) return;
  if (void* p = GlobalLock(mem)) {
    std::memcpy(p, crlf.c_str(), bytes);
    GlobalUnlock(mem);
    const HWND owner = ownerWindow();
    if (owner && openRetry(owner)) {
      if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem)) mem = nullptr;  // 持ち主はクリップボードに移る
      CloseClipboard();
    }
  }
  if (mem) GlobalFree(mem);
}

void Shell::beep() {
  if (!testMode()) MessageBeep(MB_OK);
}

}  // namespace nem::shell
