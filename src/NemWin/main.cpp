// NemWin: Win32 の窓 1 つ。DirectWrite+Direct2D で等幅の格子にテキストを出す最小の骨格。
//   下 1 行がミニバッファ。Alt+x（M-x）でコマンド名を打ち、RET で登録簿を名前で呼び、戻り値をミニバッファに出す。
//   Ctrl+g でミニバッファを抜ける。Alt+F4 は OS に残す（W-15）。それ以外のキーは何もしない。
#include "NemAssist/Agent.h"
#include "NemAssist/Http.h"
#include "NemAssist/LLM.h"
#include "NemAssist/Secrets.h"
#include "NemCore/Buffer.h"
#include "NemCore/Command.h"
#include "NemCore/Editor.h"
#include "NemScript/Bindings.h"
#include "NemScript/Loader.h"
#include "NemScript/ScriptHost.h"
#include "NemWin/KeyTranslate.h"
#include "NemWin/Launch.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

const wchar_t* kClassName = L"NemWinMain";
const wchar_t* kTitle = L"nem";
const float kFontSize = 16.0f;

// UI スレッドへ処理を届けるメッセージ（runOnMain・redisplay・Http の Dispatcher・端末の wake が使う）。
// wParam は new した std::function<void()>*（受け側が delete する）。
constexpr UINT WM_NEM_RUN_ON_MAIN = WM_APP + 0x52; // 'R'

struct App {
    // 中核（統合点 1）。custom.json は Editor の構築（installEditorHost）で読まれる。registry は editor.registry。
    nem::Editor editor;
    HWND hwnd = nullptr;
    nem::CommandRegistry& registry = editor.registry;

    // nem.* の受け皿・同梱 JS の読み込み（ScriptHost の後に作る）
    std::unique_ptr<nem::Bindings> bindings;

    // LLM の仕組み（NemAssist）。Http の Dispatcher は PostMessage で UI スレッドへ。
    std::unique_ptr<nem::assist::LLMSettings> llmSettings;
    std::unique_ptr<nem::assist::Secrets> secrets;
    std::unique_ptr<nem::assist::Http> http;
    std::unique_ptr<nem::assist::LLMClient> llm;
    std::unique_ptr<nem::assist::Assistant> assistant;

    // ミニバッファの状態
    bool minibufferActive = false;   // 何かを打っている間 true
    std::wstring minibufferPrompt;   // "M-x " や "Eval: "
    std::wstring minibufferInput;    // 打っている文字列
    std::function<void(const std::wstring&)> minibufferDone; // RET で呼ぶ（空なら M-x のコマンド名として扱う）
    std::wstring echo;               // 結果の表示（未実装: … など）

    // JS（W-2: 非表示の WebView2）。起こせなければ nullptr のまま（eval-expression が理由を出す）
    std::unique_ptr<nem::ScriptHost> script;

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

    // 本文: いまのバッファの行を上から並べる（Renderer の FrameModel への差し替えは統合点 3）。
    nem::Buffer& buffer = app.editor.currentBuffer();
    const std::wstring& text = buffer.text();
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
    DrawLine(app, L"-UUU:----F1  " + buffer.name() + L"   All L1   (Fundamental)", modelineRow, size.width);

    // ミニバッファ（下 1 行）。
    std::wstring mb;
    if (app.minibufferActive) {
        mb = app.minibufferPrompt + app.minibufferInput;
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

// ミニバッファで文字列を聞き始める。RET で done(入力) を呼ぶ。
void BeginMinibuffer(App& app, HWND hwnd, const std::wstring& prompt,
                     std::function<void(const std::wstring&)> done) {
    app.minibufferActive = true;
    app.minibufferPrompt = prompt;
    app.minibufferInput.clear();
    app.minibufferDone = std::move(done);
    app.echo.clear();
    InvalidateRect(hwnd, nullptr, FALSE);
}

// RET: 聞いていた続き（minibufferDone）があればそれを呼ぶ。無ければ M-x のコマンド名として登録簿を呼ぶ。
void RunMinibufferCommand(App& app, HWND hwnd) {
    std::wstring input = app.minibufferInput;
    auto done = std::move(app.minibufferDone);
    app.minibufferActive = false;
    app.minibufferInput.clear();
    app.minibufferPrompt.clear();
    app.minibufferDone = nullptr;
    if (done) { done(input); return; }
    if (input.empty()) { app.echo.clear(); return; }

    // 統合点 1: 登録簿は Editor のもの。eval-expression・load-file は Bindings が登録簿に載せる（対話は editor.askString）。
    //   Value 版の call は ExecuteHooks（対話の collect・前置引数・誤りのエコー）を通る。NemError はエコーに出して投げない。
    try {
        nem::Value r = app.registry.call(input, nem::Value::obj());
        (void)r; // 戻り値のエコーは ExecuteHooks 側（editor.echo）。ここでは重ねて出さない
    } catch (const nem::NemError& e) {
        app.editor.echo(e.message);
    }
}

// ミニバッファを抜ける（C-g）。
void QuitMinibuffer(App& app, HWND hwnd) {
    app.minibufferActive = false;
    app.minibufferInput.clear();
    app.minibufferPrompt.clear();
    app.minibufferDone = nullptr;
    app.editor.echo(L"Quit");
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 統合点 2: WM_CHAR。ミニバッファが開いていればそこへ。それ以外は KeyTranslate を通して editor.insertText／feedKey。
void OnChar(App& app, HWND hwnd, WPARAM wParam, LPARAM lParam) {
    wchar_t ch = static_cast<wchar_t>(wParam);
    if (app.minibufferActive) {
        if (ch == L'\r') { RunMinibufferCommand(app, hwnd); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (ch == L'\b') { if (!app.minibufferInput.empty()) app.minibufferInput.pop_back(); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (ch < 0x20) return; // 制御文字は捨てる（C-g は WM_KEYDOWN 側）
        app.minibufferInput.push_back(ch);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    auto r = nem::win::translateChar(wParam, lParam, app.editor.dispatcher.pending());
    using K = nem::win::KeyTranslation::Kind;
    if (r.kind == K::Text && !r.text.empty()) app.editor.insertText(r.text);
    else if (r.kind == K::Key && !r.keyName.empty()) app.editor.feedKey(r.keyName);
    else return;
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 統合点 2: WM_KEYDOWN / WM_SYSKEYDOWN。Alt=Meta。処理したら true、OS に残すなら false（Alt+F4・Alt+Space・F10・W-15）。
bool OnKeyDown(App& app, HWND hwnd, WPARAM vk, LPARAM lParam, bool alt) {
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (app.minibufferActive) {
        // ミニバッファの間の最小の処理（補完・履歴は統合点 5）。文字は WM_CHAR へ。
        if (ctrl && vk == 'G') { QuitMinibuffer(app, hwnd); return true; }
        if (alt) return (vk != VK_F4 && vk != VK_SPACE); // Alt の組は食べる（OS のメニューを鳴らさない）
        return false;
    }
    auto r = nem::win::translateKeyDown(vk, lParam, app.editor.dispatcher.pending());
    using K = nem::win::KeyTranslation::Kind;
    switch (r.kind) {
    case K::PassToOS: return false;
    case K::Ignore:   return false;
    case K::Text:     return false; // WM_CHAR に任せる
    case K::Key:
        // M-x は中核の keymap（execute-extended-command）が受ける。中核の対話は editor.askString（統合点 5）で UI に戻る。
        app.editor.feedKey(r.keyName);
        InvalidateRect(hwnd, nullptr, FALSE);
        return true;
    }
    return false;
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
        if (app && OnKeyDown(*app, hwnd, wParam, lParam, true)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_KEYDOWN:
        if (app && OnKeyDown(*app, hwnd, wParam, lParam, false)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_SYSCHAR:
        // Alt の組の WM_SYSCHAR をメニューのニーモニックとして鳴らさせない（Alt+Space は WM_SYSKEYDOWN で OS に残している）。
        return 0;
    case WM_CHAR:
        if (app) OnChar(*app, hwnd, wParam, lParam);
        return 0;
    case WM_COPYDATA:
        // 統合点 1: 2 つ目の nem（Launch::sendToRunningInstance）からの find-file。要求が空なら前に出すだけ。
        if (!app) return 0;
        return static_cast<LRESULT>(nem::launch::onCopyData(static_cast<std::intptr_t>(lParam),
            [app](const nem::launch::OpenRequest& r) {
                try { app->registry.call(L"find-file", r.toArgs()); }
                catch (const nem::NemError& e) { app->editor.echo(e.message); }
                InvalidateRect(app->hwnd, nullptr, FALSE);
            },
            [hwnd]() { SetForegroundWindow(hwnd); }));
    case WM_NEM_RUN_ON_MAIN: {
        // 統合点 4: runOnMain／redisplay／Dispatcher／端末の wake が別スレッドから PostMessage した処理を UI スレッドで走らせる。
        auto* fn = reinterpret_cast<std::function<void()>*>(wParam);
        if (fn) {
            try { (*fn)(); }
            catch (const nem::NemError& e) { if (app) app->editor.echo(e.message); }
            catch (...) {}
            delete fn;
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

// 別スレッドから UI スレッドへ処理を届ける（PostMessage）。hwnd が無ければその場で呼ぶ。
void PostToMain(HWND hwnd, std::function<void()> fn) {
    if (!hwnd) { fn(); return; }
    auto* heap = new std::function<void()>(std::move(fn));
    if (!PostMessageW(hwnd, WM_NEM_RUN_ON_MAIN, reinterpret_cast<WPARAM>(heap), 0)) delete heap;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    // 統合点 1: 起動の口（Launch）。+行・nemac: URL・単一インスタンス。2 つ目なら起動中の nem へ渡して終わる。
    nem::launch::SingleInstance inst;
    auto reqs = nem::launch::parseCommandLine(GetCommandLineW());
    if (!inst.isFirst()) { nem::launch::sendToRunningInstance(reqs); return 0; }

    // COM（TSF・WebView2・ジャンプリスト・D&D が使う。STA）
    HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool coInited = SUCCEEDED(coHr);

    App app;
    g_app = &app;
    // Editor の構築子が survival・builtins・file・frame・partial-edit・feature の登録と custom.json の読み込みを済ませる。
    app.editor.echoCallback = [&app](const std::wstring& text) {
        app.echo = text;
        if (app.hwnd) InvalidateRect(app.hwnd, nullptr, FALSE);
    };
    app.editor.currentBuffer().setText(L"nem.win\nM-x でコマンド名を打ち RET で呼ぶ。C-g でやめる。\n");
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
    app.hwnd = hwnd;
    ShowWindow(hwnd, nCmdShow);

    // 統合点 4: 主スレッドへの渡し口（別スレッドから PostMessage）。remoteHost の runOnMain は editor.runOnMain を使う。
    app.editor.runOnMain = [hwnd](std::function<void()> fn) { PostToMain(hwnd, std::move(fn)); };
    app.editor.redisplay = [hwnd]() { InvalidateRect(hwnd, nullptr, FALSE); };

    // JS エンジン（W-2）: 非表示の WebView2 を起こす。親は ScriptHost 自前の非表示窓（メイン窓のフォーカスに触らせない）。
    // 初期化は非同期。最初の eval が準備を待つ（ScriptHost::eval）。
    app.script = std::make_unique<nem::ScriptHost>(app.registry, [&app](const std::wstring& text) {
        app.editor.echo(text);
    });
    if (!app.script->start(nullptr)) {
        app.script.reset();
        app.editor.echo(L"JS error: WebView2 を起こせません（ランタイムの有無を確かめる）");
    }

    // 統合点 1: nem.* の受け皿 → 同梱の JS（Resources/modes/*.js）→ ~/.nem/init.js。
    std::wstring exeDir;
    {
        wchar_t buf[MAX_PATH * 4] = {};
        DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
        exeDir.assign(buf, n);
        size_t slash = exeDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) exeDir.erase(slash);
    }
    if (app.script) {
        app.bindings = std::make_unique<nem::Bindings>(app.editor, *app.script);
        nem::Loader loader(*app.script);
        auto r = loader.loadAll(nem::Loader::bundledModesDirectory(exeDir), nem::Loader::initJsPath());
        if (!r.summary.empty()) app.editor.echo(r.summary);
    }

    // 統合点 1・8: LLM の仕組み（NemAssist）。Dispatcher は PostMessage で UI スレッドへ（統合点 4 と同じ作法）。
    app.llmSettings = std::make_unique<nem::assist::LLMSettings>();
    app.secrets = std::make_unique<nem::assist::Secrets>();
    app.http = std::make_unique<nem::assist::Http>([hwnd](std::function<void()> fn) { PostToMain(hwnd, std::move(fn)); });
    app.llm = std::make_unique<nem::assist::LLMClient>(*app.llmSettings, *app.secrets, *app.http);
    {
        nem::assist::AssistHost host; // 未配線: AssistHost の readString／readSecret／minibufferBusy／setTimer／displayBuffer（統合点 8）
        app.assistant = std::make_unique<nem::assist::Assistant>(app.editor, &app.editor.options, *app.llm, std::move(host));
        if (app.bindings) {
            app.assistant->presets.find = app.bindings->presetFinderAs<nem::assist::AIPreset>();
            app.assistant->presets.names = app.bindings->presetNames();
        }
        app.assistant->install(); // 登録簿が揃った後に 1 回
    }

    // 統合点 4: 外部操作の口（remote-enabled が t か NEM_SOCKET があれば開く）。
    app.editor.startRemoteIfEnabled();

    // 起動時の要求（files-state.md §4.1: 起動前の要求は貯めて最後に開く）。
    for (const auto& r : reqs) {
        try { app.registry.call(L"find-file", r.toArgs()); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); }
    }
    InvalidateRect(hwnd, nullptr, FALSE);

    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    app.assistant.reset();
    app.bindings.reset();
    app.script.reset();
    g_app = nullptr;
    if (coInited) CoUninitialize();
    return static_cast<int>(m.wParam);
}
