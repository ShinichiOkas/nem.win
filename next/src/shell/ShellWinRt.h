// Windows の通知と共有（OS の葉・役 R）。WinRT（C++/WinRT は Windows SDK に同梱）。どれも UI のスレッドで呼ぶ。失敗は false。
#pragma once
#include <windows.h>

#include <string>

namespace nem::shell {

// トースト。appId は HKCU\Software\Classes\AppUserModelId に登録した物（ShellIntegration の登録の中。無ければ OS は出さない）
bool showToast(const std::wstring& appId, const std::wstring& title, const std::wstring& body);
// その窓の「共有」の画面を出して、テキストを渡す
bool showShareText(HWND window, const std::wstring& title, const std::wstring& text);

}  // namespace nem::shell
