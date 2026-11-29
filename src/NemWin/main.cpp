// NemWin: Win32 の窓 1 つ。DirectWrite+Direct2D で等幅の格子にテキストを出す最小の骨格。
//   下 1 行がミニバッファ。Alt+x（M-x）でコマンド名を打ち、RET で登録簿を名前で呼び、戻り値をミニバッファに出す。
//   Ctrl+g でミニバッファを抜ける。Alt+F4 は OS に残す（W-15）。それ以外のキーは何もしない。
#include "NemCore/Buffer.h"
#include "NemCore/Command.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

const wchar_t* kClassName = L"NemWinMain";
const wchar_t* kTitle = L"nem";
const float kFontSize = 16.0f;

struct App {
    nem::CommandRegistry registry;
    nem::Buffer buffer{L"*scratch*"};

    // ミニバッファの状態
    bool minibufferActive = false;   // M-x でコマンド名を打っている間 true
    std::wstring minibufferInput;    // 打っている名前
    std::wstring echo;               // 結果の表示（未実装: … など）

    // 描画
    ComPtr<ID2D1Factory> d2dFactory;
    ComPtr<IDWriteFactory> dwriteFactory;
    ComPtr<IDWriteTextFormat> textFormat;
    ComPtr<ID2D1HwndRenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> fgBrush;
    ComPtr<ID2D1SolidColorBrush> bgBrush;
    ComPtr<ID2D1SolidColorBrush> modelineBrush;
    float cellW = 8.0f;   // 等幅の格子の 1 桁の幅
    float cellH = 20.0f;  // 1 行の高さ
};

App* g_app = nullptr;

// 等幅フォントを作る。Cascadia Mono、無ければ Consolas（docs/decisions.md 固有の部品）。
bool CreateTextFormat(App& app) {
    const wchar_t* families[] = { L"Cascadia Mono", L"Consolas" };
    for (const wchar_t* family : families) {
        ComPtr<IDWriteTextFormat> fmt;
        HRESULT hr = app.dwriteFactory->CreateTextFormat(
            family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, kFontSize, L"ja-jp", &fmt);
        if (FAILED(hr)) continue;
        // フォントが実在するかはシステムの一覧で確かめる（無い名前でも CreateTextFormat は成功する）。
        ComPtr<IDWriteFontCollection> coll;
        if (SUCCEEDED(app.dwriteFactory->GetSystemFontCollection(&coll))) {
            UINT32 idx = 0; BOOL exists = FALSE;
            coll->FindFamilyName(family, &idx, &exists);
            if (!exists) continue;
        }
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        app.textFormat = fmt;

        // 格子の寸法: 「M」1 文字のレイアウトから 1 桁の幅と 1 行の高さを取る。
        ComPtr<IDWriteTextLayout> layout;
        if (SUCCEEDED(app.dwriteFactory->CreateTextLayout(L"M", 1, fmt.Get(), 1000.0f, 1000.0f, &layout))) {
            DWRITE_TEXT_METRICS m{};
            if (SUCCEEDED(layout->GetMetrics(&m))) {
                app.cellW = m.widthIncludingTrailingWhitespace;
                app.cellH = m.height;
            }
        }
        return true;
    }
    return false;
}

bool CreateDeviceIndependent(App& app) {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, app.d2dFactory.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(app.dwriteFactory.GetAddressOf())))) return false;
    return CreateTextFormat(app);
}

bool CreateDeviceResources(App& app, HWND hwnd) {
    if (app.target) return true;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(rc.right - rc.left), static_cast<UINT32>(rc.bottom - rc.top));
    HRESULT hr = app.d2dFactory->CreateHwndRenderTarget(
        D2D1::RenderTargetProperties(),
        D2D1::HwndRenderTargetProperties(hwnd, size),
        &app.target);
    if (FAILED(hr)) return false;
    app.target->CreateSolidColorBrush(D2D1::ColorF(0.90f, 0.90f, 0.90f), &app.fgBrush);
    app.target->CreateSolidColorBrush(D2D1::ColorF(0.12f, 0.12f, 0.12f), &app.bgBrush);
    app.target->CreateSolidColorBrush(D2D1::ColorF(0.25f, 0.25f, 0.30f), &app.modelineBrush);
    return true;
}

void DiscardDeviceResources(App& app) {
    app.fgBrush.Reset();
    app.bgBrush.Reset();
    app.modelineBrush.Reset();
    app.target.Reset();
}

// 1 行を格子の (row) に描く。桁は等幅に任せる（全角 2 桁の揃えは次の段）。
void DrawLine(App& app, const std::wstring& text, int row, float width) {
    if (text.empty()) return;
    D2D1_RECT_F rect = D2D1::RectF(0.0f, row * app.cellH, width, (row + 1) * app.cellH);
    app.target->DrawText(text.c_str(), static_cast<UINT32>(text.size()), app.textFormat.Get(), rect,
                         app.fgBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void Paint(App& app, HWND hwnd) {
    if (!CreateDeviceResources(app, hwnd)) return;
    app.target->BeginDraw();
    app.target->Clear(D2D1::ColorF(0.12f, 0.12f, 0.12f));

    D2D1_SIZE_F size = app.target->GetSize();
    int rows = static_cast<int>(size.height / app.cellH);
    if (rows < 2) rows = 2;
    int minibufferRow = rows - 1;
    int modelineRow = rows - 2;

    // 本文: バッファの行を上から並べる。
    const std::wstring& text = app.buffer.text();
    int row = 0;
    size_t pos = 0;
    while (row < modelineRow) {
        size_t nl = text.find(L'\n', pos);
        std::wstring line = (nl == std::wstring::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        DrawLine(app, line, row, size.width);
        ++row;
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
    }

    // モードライン（下から 2 行目）。
    D2D1_RECT_F ml = D2D1::RectF(0.0f, modelineRow * app.cellH, size.width, (modelineRow + 1) * app.cellH);
    app.target->FillRectangle(ml, app.modelineBrush.Get());
    DrawLine(app, L"-UUU:----F1  " + app.buffer.name() + L"   All L1   (Fundamental)", modelineRow, size.width);

    // ミニバッファ（下 1 行）。
    std::wstring mb;
    if (app.minibufferActive) {
        mb = L"M-x " + app.minibufferInput;
    } else {
        mb = app.echo;
    }
    DrawLine(app, mb, minibufferRow, size.width);
    if (app.minibufferActive) {
        // 打っている位置のカーソル（1 桁の箱）。
        float x = static_cast<float>(mb.size()) * app.cellW;
        D2D1_RECT_F cur = D2D1::RectF(x, minibufferRow * app.cellH, x + app.cellW, (minibufferRow + 1) * app.cellH);
        app.target->FillRectangle(cur, app.fgBrush.Get());
    }

    HRESULT hr = app.target->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) DiscardDeviceResources(app);
}

// RET: 打った名前で登録簿を呼び、結果をミニバッファに出す。
void RunMinibufferCommand(App& app) {
    std::wstring name = app.minibufferInput;
    app.minibufferActive = false;
    app.minibufferInput.clear();
    if (name.empty()) { app.echo.clear(); return; }
    auto r = app.registry.call(name);
    app.echo = r ? *r : (L"コマンドがありません: " + name);
}

// 文字キーをミニバッファへ。WM_CHAR で受ける（Alt なし・Ctrl なしの文字だけ）。
void OnChar(App& app, HWND hwnd, wchar_t ch) {
    if (!app.minibufferActive) return;
    if (ch == L'\r') { RunMinibufferCommand(app); InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (ch == L'\b') { if (!app.minibufferInput.empty()) app.minibufferInput.pop_back(); InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (ch < 0x20) return; // 制御文字は捨てる（C-g は WM_KEYDOWN 側）
    app.minibufferInput.push_back(ch);
    InvalidateRect(hwnd, nullptr, FALSE);
}

// WM_KEYDOWN / WM_SYSKEYDOWN。Alt=Meta。処理したら true、OS に残すなら false。
bool OnKeyDown(App& app, HWND hwnd, WPARAM vk, bool alt) {
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (alt) {
        if (vk == VK_F4 || vk == VK_SPACE) return false; // W-15: OS に残す
        if (vk == 'X') {                                 // M-x
            app.minibufferActive = true;
            app.minibufferInput.clear();
            app.echo.clear();
            InvalidateRect(hwnd, nullptr, FALSE);
            return true;
        }
        return false;
    }
    if (ctrl && vk == 'G') {                             // C-g: ミニバッファを抜ける
        app.minibufferActive = false;
        app.minibufferInput.clear();
        app.echo = L"Quit";
        InvalidateRect(hwnd, nullptr, FALSE);
        return true;
    }
    return false; // それ以外は何もしない（文字は WM_CHAR へ）
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = g_app;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        if (app) Paint(*app, hwnd);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (app && app->target) app->target->Resize(D2D1::SizeU(LOWORD(lParam), HIWORD(lParam)));
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1; // Direct2D が全部塗る
    case WM_SYSKEYDOWN:
        if (app && OnKeyDown(*app, hwnd, wParam, true)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_KEYDOWN:
        if (app && OnKeyDown(*app, hwnd, wParam, false)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_SYSCHAR:
        // Alt+x の WM_SYSCHAR をメニューのニーモニックとして鳴らさせない。
        if (wParam == L'x' || wParam == L'X') return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_CHAR:
        if (app) OnChar(*app, hwnd, static_cast<wchar_t>(wParam));
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    App app;
    g_app = &app;
    nem::registerSurvivalCommands(app.registry);
    app.buffer.setText(L"nem.win (skeleton)\nM-x でコマンド名を打ち RET で呼ぶ。C-g でやめる。\n");
    app.echo = L"nem.win: M-x find-file を試す";

    if (!CreateDeviceIndependent(app)) {
        MessageBoxW(nullptr, L"Direct2D / DirectWrite の初期化に失敗しました", kTitle, MB_ICONERROR);
        return 1;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_IBEAM);
    wc.hbrBackground = nullptr;
    if (!RegisterClassW(&wc)) return 1;

    HWND hwnd = CreateWindowExW(0, kClassName, kTitle, WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 960, 640,
                                nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd, nCmdShow);

    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    g_app = nullptr;
    return static_cast<int>(m.wParam);
}
