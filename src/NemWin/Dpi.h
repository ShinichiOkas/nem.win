// NemWin: DPI（Per-Monitor V2 だけ。System DPI・Per-Monitor V1 の分岐は置かない。決定 2026-11-30）。
//   - 既定の文字の大きさは「96 DPI での pt」で持ち、窓の DPI に合わせて Renderer::setFontSize／setDpi を呼ぶ。
//   - WM_DPICHANGED で OS が勧める矩形（lParam の RECT）にそのまま動かし、文字と格子を再計算する。
//
// main.cpp への配線（別の役が触るのでここに書くだけ）:
//   1. wWinMain の最初（窓を作る前）に `nem::win::enablePerMonitorV2()`（マニフェストに書くのが本筋。無ければこれで同じ結果）。
//   2. 窓を作った直後に `app.renderer.setDpi(nem::win::dpiForWindow(hwnd)); app.renderer.setFontSize(nem::win::scaledFontSize(basePt, dpi))`。
//   3. WM_DPICHANGED で `return nem::win::onDpiChanged(hwnd, wParam, lParam, app.renderer, basePt);`。
#pragma once

#include <windows.h>

namespace nem::win {

class Renderer;

constexpr float kBaseDpi = 96.0f;

// プロセスの DPI 認識を Per-Monitor V2 にする（窓を作る前に 1 回）。マニフェストで済んでいれば何もしない。
bool enablePerMonitorV2();

// 窓の DPI（GetDpiForWindow）。窓が無ければ 96。
float dpiForWindow(HWND hwnd);

// 96 DPI での文字の大きさ（DIP）を、その窓の DPI の値に直す。
// Direct2D は DIP で描き SetDpi で拡大するので、文字の大きさ自体は basePt のまま渡すのが本筋（要確認: Renderer::setDpi が
// target->SetDpi を呼ぶ作り）。ここは「文字を画素で拡大したい」場面のための補助。
float scaledFontSize(float basePtAt96, float dpi);

// WM_DPICHANGED: wParam の HIWORD が新しい DPI、lParam が OS の勧める窓の矩形。窓を動かし Renderer に DPI を伝える。
// 返り値は WndProc の返り値（0）。
LRESULT onDpiChanged(HWND hwnd, WPARAM wParam, LPARAM lParam, Renderer& renderer, float basePtAt96 = 16.0f);

} // namespace nem::win
