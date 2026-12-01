// OS の打鍵 → nem のキー名（keys.md §1.2・§2.3）。Win32 だけを見る。
#pragma once
#include <windows.h>

#include <string>

#include "nem/Input.h"

namespace nem::shell {

bool isModifierKeyVk(UINT vk);
// IME の切り替えのキー（半角/全角・変換・無変換・かな など）と、IME・OS が合成する打鍵。横取りしない。
bool isImeModeKeyVk(UINT vk);
// OS に残す打鍵（W-15: Alt+F4・Alt+Space・F10・Windows キー）
bool isOsReservedKey(const input::RawKey& k, bool winKeyDown);

// いまの修飾の状態（GetKeyState）を付けた生の打鍵
input::RawKey makeRawKey(UINT vk, LPARAM lp);

// 中核へ回すと決めた打鍵（routeRawKey が KeyToCore）のキー名。作れなければ空。
std::wstring keyNameFor(const input::RawKey& k, const input::ImeView& view);

// IME が食べなかった打鍵の文字（いまの配列・いまのキーボードの状態）。文字でなければ空。死にキーは配列の状態に残る。
std::wstring typedText(UINT vk, UINT scanCode);

}  // namespace nem::shell
