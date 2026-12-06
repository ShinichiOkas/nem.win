// 標準出力・標準エラー（StdOutput.h）。
#include "StdOutput.h"

#include <windows.h>

#include <algorithm>
#include <mutex>

#include "nem/Base.h"

namespace nem::os {

namespace {

bool usable(HANDLE h) { return h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN; }

// 窓のアプリは標準の入出力が空のことがある（コマンドプロンプトから起こしても、リダイレクトが無ければ付かない）。
// 出力先が無ければ親のコンソールへつなぎ、CONOUT$ を開く（つなぐのはこの 1 回だけ。出して終わる経路でしか呼ばない）
HANDLE consoleOutput() {
  static std::once_flag once;
  static HANDLE console = INVALID_HANDLE_VALUE;
  std::call_once(once, [] {
    if (!AttachConsole(ATTACH_PARENT_PROCESS) && GetLastError() != ERROR_ACCESS_DENIED) return;  // ACCESS_DENIED = 既に付いている
    console = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  });
  return console;
}

}  // namespace

void writeStd(StdStream stream, const std::wstring& text) {
  if (text.empty()) return;
  HANDLE h = GetStdHandle(stream == StdStream::Out ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
  if (!usable(h)) h = consoleOutput();
  if (!usable(h)) return;
  DWORD mode = 0;
  if (GetConsoleMode(h, &mode)) {  // 端末: コードページに依らず文字を出す
    std::size_t at = 0;
    while (at < text.size()) {
      const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(text.size() - at, 8192));
      DWORD written = 0;
      if (!WriteConsoleW(h, text.data() + at, chunk, &written, nullptr) || written == 0) return;
      at += written;
    }
    return;
  }
  const std::string bytes = wideToUtf8(text);  // リダイレクト・パイプ: UTF-8 のバイト列
  std::size_t at = 0;
  while (at < bytes.size()) {
    DWORD written = 0;
    if (!WriteFile(h, bytes.data() + at, static_cast<DWORD>(bytes.size() - at), &written, nullptr) || written == 0) return;
    at += written;
  }
}

}  // namespace nem::os
