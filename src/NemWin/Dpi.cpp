// NemWin: DPI の実装。Dpi.h を参照。
//   ビルド・実機は未確認（この PC に Build Tools が無い）。
#include "Dpi.h"

#include "Renderer.h"

namespace nem::win {

bool enablePerMonitorV2() {
    // マニフェストで既に Per-Monitor V2 なら SetProcessDpiAwarenessContext は ERROR_ACCESS_DENIED で失敗する。それは成功とみなす。
    if (SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return true;
    return GetLastError() == ERROR_ACCESS_DENIED;
}

float dpiForWindow(HWND hwnd) {
    if (!hwnd) return kBaseDpi;
    UINT dpi = GetDpiForWindow(hwnd);
    return dpi == 0 ? kBaseDpi : static_cast<float>(dpi);
}

float scaledFontSize(float basePtAt96, float dpi) {
    if (dpi <= 0.0f) return basePtAt96;
    return basePtAt96 * (dpi / kBaseDpi);
}

LRESULT onDpiChanged(HWND hwnd, WPARAM wParam, LPARAM lParam, Renderer& renderer) {
    float newDpi = static_cast<float>(HIWORD(wParam));
    if (newDpi <= 0.0f) newDpi = dpiForWindow(hwnd);

    // OS の勧める矩形へそのまま動かす（Per-Monitor V2 の作法）。
    const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
    if (suggested) {
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }

    // Direct2D は DIP で描くので、文字の大きさ（設定の値）はそのまま、SetDpi で拡大する。
    renderer.bind(hwnd);
    renderer.setDpi(newDpi);
    InvalidateRect(hwnd, nullptr, FALSE); // 窓が複数あるので、1 つしか無い束ねの旗は使わない
    return 0;
}

} // namespace nem::win
