// 最初の窓の位置と大きさを覚える（features.md のフレームの章・files-state §1.9「OS の作法で」）。
// 置き場は %LOCALAPPDATA%\nem-next\window.txt（1 行: 左 上 右 下 最大化。~/.nem とレジストリは使わない）。
#pragma once
#include <windows.h>

namespace nem::shell {

// 覚えが在り、今の画面のどれかに掛かれば true（requireVisible が偽なら画面の外も可・試験の形）。最小化の状態は覚えない
bool loadWindowPlacement(WINDOWPLACEMENT* out, bool requireVisible = true);
void saveWindowPlacement(HWND hwnd);

}  // namespace nem::shell
