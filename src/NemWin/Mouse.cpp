// NemWin: マウスのメッセージの実装。Mouse.h を参照。
#include "NemWin/Mouse.h"

#include "NemCore/TerminalSession.h"

#include <windowsx.h>

#include <algorithm>

namespace nem::win {

namespace {

struct Pointed {
    PointerHit hit;
    nem::Window* window = nullptr; // Text・Modeline のときだけ
};

// クライアント座標の点が指す所。格子と窓の配置は描画と同じもの。
Pointed pointAt(nem::Editor& editor, const Renderer& renderer, HWND hwnd, int x, int y) {
    nem::Frame& frame = editor.frames().current();
    const std::vector<nem::Window*> order = frame.windows();
    const auto [cellWidth, cellHeight] = renderer.cellPixels();
    Pointed p;
    p.hit = hitFrame(toLayoutNode(frame.layout(), order), renderer.gridSize(hwnd), cellWidth, cellHeight, x, y);
    if (p.hit.windowIndex >= 0 && static_cast<size_t>(p.hit.windowIndex) < order.size())
        p.window = order[static_cast<size_t>(p.hit.windowIndex)];
    return p;
}

// 窓の本文の点（端末はマス目の桁の字、ほかは近い方の字の境目）。
nem::MousePoint textPoint(nem::Editor& editor, const nem::Window& window, int windowColumns, int row, double column) {
    const bool cellGrid = editor.terminalHost().find(&window.buffer()) != nullptr;
    nem::MousePoint at;
    at.position = positionAtCell(window, windowColumns, row, column, cellGrid, tabWidthOf(editor.options, window.buffer()));
    at.row = row;
    at.column = std::max(0, static_cast<int>(column));
    return at;
}

nem::MouseModifiers modifiers(WPARAM keys) {
    nem::MouseModifiers m;
    m.shift = (keys & MK_SHIFT) != 0;
    m.control = (keys & MK_CONTROL) != 0;
    m.meta = (GetKeyState(VK_MENU) & 0x8000) != 0;
    return m;
}

} // namespace

bool MouseInput::handle(nem::Editor& editor, const Renderer& renderer, HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                        const std::wstring& composition) {
    try {
        switch (message) {
        case WM_MOUSEWHEEL: wheel(editor, renderer, hwnd, wParam, lParam); return true;
        case WM_LBUTTONDOWN: press(editor, renderer, hwnd, 0, wParam, lParam, composition); return true;
        case WM_MBUTTONDOWN: press(editor, renderer, hwnd, 1, wParam, lParam, composition); return true;
        case WM_RBUTTONDOWN: press(editor, renderer, hwnd, 2, wParam, lParam, composition); return true;
        case WM_LBUTTONUP: release(editor, renderer, hwnd, 0, wParam, lParam); return true;
        case WM_MBUTTONUP: release(editor, renderer, hwnd, 1, wParam, lParam); return true;
        case WM_RBUTTONUP: release(editor, renderer, hwnd, 2, wParam, lParam); return true;
        default: return false;
        }
    } catch (const nem::NemError& e) {
        editor.echo(e.message);
        return true;
    }
}

void MouseInput::wheel(nem::Editor& editor, const Renderer& renderer, HWND hwnd, WPARAM wParam, LPARAM lParam) {
    // WM_MOUSEWHEEL の座標は画面のもの
    POINT point{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
    if (!ScreenToClient(hwnd, &point)) return;
    // 焦点の窓には、ポインタが外にあってもホイールが届くことがある。指していない窓は送らない
    RECT client{};
    if (!GetClientRect(hwnd, &client) || !PtInRect(&client, point)) return;
    const Pointed p = pointAt(editor, renderer, hwnd, point.x, point.y);
    if (!p.window) return; // ミニバッファの行・区切り・窓の外
    UINT linesPerNotch = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &linesPerNotch, 0);
    const long long lines = wheel_.add(GET_WHEEL_DELTA_WPARAM(wParam), linesPerNotch,
                                       std::max<long long>(1, p.window->visibleLines - 1));
    if (lines == 0) return; // 端数は次の回転へ持ち越す
    editor.mouseWheel(*p.window, textPoint(editor, *p.window, p.hit.windowColumns, p.hit.row, p.hit.column), lines,
                      modifiers(GET_KEYSTATE_WPARAM(wParam)));
}

void MouseInput::press(nem::Editor& editor, const Renderer& renderer, HWND hwnd, int button, WPARAM wParam, LPARAM lParam,
                       const std::wstring& composition) {
    const Pointed p = pointAt(editor, renderer, hwnd, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
    if (p.hit.area == PointerHit::Area::Minibuffer) {
        // 開いているミニバッファの左ボタンだけ（エコー領域は何もしない）
        if (button != 0 || !editor.minibufferOpen()) return;
        const MinibufferLine line = coreMinibufferLine(editor, composition, renderer.gridSize(hwnd).cols);
        editor.mouseClickMinibuffer(minibufferInputOffsetAt(line, p.hit.column, editor.minibufferBuffer().text().size()));
        return;
    }
    if (!p.window) return;
    std::optional<nem::MousePoint> at;
    if (p.hit.area == PointerHit::Area::Text)
        at = textPoint(editor, *p.window, p.hit.windowColumns, p.hit.row, p.hit.column);
    const int id = p.window->id();
    if (editor.mousePress(*p.window, at, button, modifiers(wParam))) {
        forwardedWindow_ = id;
        forwardedButton_ = button;
        SetCapture(hwnd); // 窓の外で離しても届くように
    }
}

void MouseInput::release(nem::Editor& editor, const Renderer& renderer, HWND hwnd, int button, WPARAM wParam, LPARAM lParam) {
    if (forwardedWindow_ == 0 || button != forwardedButton_) return;
    const int id = forwardedWindow_;
    forwardedWindow_ = 0;
    if (GetCapture() == hwnd) ReleaseCapture();
    nem::Frame& frame = editor.frames().current();
    const std::vector<nem::Window*> order = frame.windows();
    const auto [cellWidth, cellHeight] = renderer.cellPixels();
    for (const WindowRect& r : layoutWindows(toLayoutNode(frame.layout(), order), renderer.gridSize(hwnd).cols,
                                             renderer.gridSize(hwnd).rows - 1)) {
        if (r.windowIndex < 0 || static_cast<size_t>(r.windowIndex) >= order.size()) continue;
        nem::Window& w = *order[static_cast<size_t>(r.windowIndex)];
        if (w.id() != id || cellWidth <= 0 || cellHeight <= 0) continue;
        // 押した窓の本文の中に丸める（窓の外で離すこともある）
        const double column = std::max(0.0, std::min(GET_X_LPARAM(lParam) / cellWidth - r.col, r.cols - 1.0));
        const int row = std::max(0, std::min(static_cast<int>(GET_Y_LPARAM(lParam) / cellHeight) - r.row, r.rows - 2));
        editor.mouseRelease(w, textPoint(editor, w, r.cols, row, column), button, modifiers(wParam));
        return;
    }
}

} // namespace nem::win
