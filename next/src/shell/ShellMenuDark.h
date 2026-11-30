// 暗い表示のメニュー（帯と開いたメニュー）。nem.mac のメニューは OS の明暗に従うので、同じにする（K-SH-4）。
// Win32 には暗いメニューの公開の口が無いので、OS の非公開の口を使う: 帯は uxtheme が窓へ送る WM_UAHDRAWMENU(0x91)・
// WM_UAHDRAWMENUITEM(0x92) を受けて描き、開いたメニューは uxtheme の序数 135（SetPreferredAppMode）・136（FlushMenuThemes）。
// どちらも使えなくなれば、メニューが明るいままになるだけ（打鍵・項目の動きは OS の標準のメニューのまま）。
#pragma once
#include <windows.h>

namespace nem::shell {

// 開いたメニューの明暗（プロセス全体）。nem の明暗に合わせる
void setMenuTheme(bool dark);

// 暗い表示の帯を描く。この関数が済ませたメッセージなら true（result が返り値）。明るい表示では何もしない
bool paintDarkMenuBar(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool dark, LRESULT* result);

}  // namespace nem::shell
