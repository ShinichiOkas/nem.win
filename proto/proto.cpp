// nem.win 段 1 の試作: 中核を専用スレッドの 1 つのアクターにし、UI スレッドは内側のメッセージの輪を持たない。
// JS の答えは中核が OS の待ちで待ち、入れ子は折り返し（"C" の答え）で解く。エンジンは WebView2 の V8。
// 使い方: proto.exe <test.js> [--args "<browser args>"] [--timeout 秒]
//   test.js は起動時に classic script として読み、nem.__inv で中核の試験の手順（later）を積む。
// 安全: 窓は表示しない（前面・キー入力を取らない）。ユーザーデータは %TEMP% の自分のフォルダ。Job で子を必ず終わらせる。
#include <windows.h>
#include <objbase.h>
#include <oaidl.h>
#include <oleauto.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <d2d1_1.h>
#include <mmsystem.h>
#include <shlwapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::ClassicCom;

// ------------------------------------------------------------ 時計・出力
static double g_freq = 0;
static double nowMs() {
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return double(c.QuadPart) * 1000.0 / g_freq;
}
static double g_t0 = 0;   // プロセスの作成の時刻（QPC の目盛り）

static std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
static std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
static std::mutex g_outM;
static void out(const std::wstring& line) {
    std::lock_guard<std::mutex> l(g_outM);
    std::string s = utf8(line) + "\n";
    fwrite(s.data(), 1, s.size(), stdout);
    fflush(stdout);
}

// ------------------------------------------------------------ 中核の事象の列
struct Slot {
    std::wstring op, a, b;
    std::wstring resp;
    HANDLE evt = nullptr;
};
enum EvKind { EvJs, EvKey, EvReady, EvExecDone };
struct Ev { EvKind k; Slot* slot = nullptr; std::wstring s; long long n = 0; };

static std::mutex g_qm;
static std::deque<Ev> g_q;
static HANDLE g_qevt;
static void push(Ev e) {
    { std::lock_guard<std::mutex> l(g_qm); g_q.push_back(std::move(e)); }
    SetEvent(g_qevt);
}
static bool pop(Ev& e, DWORD timeout) {
    for (;;) {
        { std::lock_guard<std::mutex> l(g_qm);
          if (!g_q.empty()) { e = std::move(g_q.front()); g_q.pop_front(); return true; } }
        if (timeout == 0) return false;
        if (WaitForSingleObject(g_qevt, timeout) == WAIT_TIMEOUT) {
            std::lock_guard<std::mutex> l(g_qm);
            if (!g_q.empty()) { e = std::move(g_q.front()); g_q.pop_front(); return true; }
            return false;
        }
    }
}

// ------------------------------------------------------------ UI スレッド
enum : UINT { WM_APP_SCRIPT = WM_APP + 1, WM_APP_ENTRY, WM_APP_KEY, WM_APP_PING, WM_APP_QUIT };
static HWND g_hwnd;
static ComPtr<ICoreWebView2Environment> g_env;
static ComPtr<ICoreWebView2Controller> g_ctl;
static ComPtr<ICoreWebView2> g_wv;
static ComPtr<ICoreWebView2_21> g_wv21;
static std::atomic<long long> g_gapMaxUs{0};
static std::atomic<long long> g_uiBlockedMaxUs{0};
static int g_navCount = 0;
static std::wstring g_browserArgs;
static std::wstring g_udf;
static std::atomic<bool> g_pingRun{true};

static std::wstring jsonStr(const std::wstring& s) {
    std::wstring o = L"\"";
    for (wchar_t c : s) {
        if (c == L'"') o += L"\\\""; else if (c == L'\\') o += L"\\\\";
        else if (c == L'\n') o += L"\\n"; else if (c == L'\r') o += L"\\r"; else if (c == L'\t') o += L"\\t";
        else if (c < 0x20) { wchar_t b[8]; swprintf(b, 8, L"\\u%04x", c); o += b; }
        else o += c;
    }
    return o + L"\"";
}

// JS → ホストの口: chrome.webview.hostObjects.sync.nem.invoke(op, a, b) -> string
class Bridge : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IDispatch> {
public:
    STDMETHODIMP GetTypeInfoCount(UINT* n) override { if (n) *n = 0; return S_OK; }
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo** t) override { if (t) *t = nullptr; return E_NOTIMPL; }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR* names, UINT count, LCID, DISPID* ids) override {
        HRESULT hr = S_OK;
        for (UINT i = 0; i < count; ++i) {
            if (_wcsicmp(names[i], L"invoke") == 0) ids[i] = 1; else { ids[i] = DISPID_UNKNOWN; hr = DISP_E_UNKNOWNNAME; }
        }
        return hr;
    }
    STDMETHODIMP Invoke(DISPID id, REFIID, LCID, WORD flags, DISPPARAMS* p, VARIANT* res, EXCEPINFO*, UINT*) override {
        if (id != 1 || !(flags & DISPATCH_METHOD)) return DISP_E_MEMBERNOTFOUND;
        if (!p || p->cArgs != 3) return DISP_E_BADPARAMCOUNT;
        auto arg = [&](UINT i) -> std::wstring {
            VARIANTARG& a = p->rgvarg[p->cArgs - 1 - i];
            VARIANT t; VariantInit(&t); std::wstring s;
            if (SUCCEEDED(VariantChangeType(&t, &a, 0, VT_BSTR)) && t.bstrVal) s.assign(t.bstrVal, SysStringLen(t.bstrVal));
            VariantClear(&t); return s;
        };
        static thread_local HANDLE evt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        Slot s; s.op = arg(0); s.a = arg(1); s.b = arg(2); s.evt = evt;
        double t0 = nowMs();
        Ev e; e.k = EvJs; e.slot = &s; push(std::move(e));
        WaitForSingleObject(evt, INFINITE);   // OS の待ち（COM の modal の輪ではない）
        long long us = (long long)((nowMs() - t0) * 1000);
        long long m = g_uiBlockedMaxUs.load(); while (us > m && !g_uiBlockedMaxUs.compare_exchange_weak(m, us)) {}
        if (res) { res->vt = VT_BSTR; res->bstrVal = SysAllocStringLen(s.resp.data(), (UINT)s.resp.size()); }
        return S_OK;
    }
};

static std::wstring g_bootstrap; static bool g_https = false;   // 起動の包み（proto/bootstrap.js）
static bool g_worker = false;          // JS の場を専用の worker にする（頁は取り次ぎだけ・UI は中核を待たない）
static std::string g_workerJs;         // proto/worker.js（https://nem.invalid/worker.js として返す）
static double g_tKeyProbe = -1;        // B6: 起動直後に送った打鍵を中核が受けた時刻
enum : UINT { WM_APP_RESP = WM_APP + 10 };

static void startWebView();

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_APP_RESP: {   // worker の場: 中核の答えを頁へ（頁が SharedArrayBuffer に書いて worker を起こす）
        std::wstring* r = reinterpret_cast<std::wstring*>(l);
        g_wv->PostWebMessageAsString((L"A" + *r).c_str());
        delete r;
        return 0;
    }
    case WM_APP_SCRIPT: {
        std::wstring* src = reinterpret_cast<std::wstring*>(l);
        if (g_worker) { g_wv->PostWebMessageAsString((L"S" + *src).c_str()); delete src; return 0; }
        g_wv21->ExecuteScriptWithResult(src->c_str(),
            Callback<ICoreWebView2ExecuteScriptWithResultCompletedHandler>(
                [](HRESULT hr, ICoreWebView2ExecuteScriptResult* r) -> HRESULT {
                    Ev e; e.k = EvExecDone;
                    if (FAILED(hr) || !r) { e.s = L"Ehr"; push(std::move(e)); return S_OK; }
                    BOOL ok = FALSE; r->get_Succeeded(&ok);
                    if (ok) {
                        LPWSTR js = nullptr; r->get_ResultAsJson(&js);
                        e.s = L"R" + std::wstring(js ? js : L""); CoTaskMemFree(js);
                    } else {
                        ComPtr<ICoreWebView2ScriptException> ex; r->get_Exception(&ex);
                        LPWSTR msgS = nullptr, name = nullptr; UINT32 line = 0, col = 0;
                        if (ex) { ex->get_Message(&msgS); ex->get_Name(&name); ex->get_LineNumber(&line); ex->get_ColumnNumber(&col); }
                        e.s = L"E" + std::wstring(name ? name : L"") + L": " + std::wstring(msgS ? msgS : L"") +
                              L" @line " + std::to_wstring(line + 1);
                        CoTaskMemFree(msgS); CoTaskMemFree(name);
                    }
                    push(std::move(e));
                    return S_OK;
                }).Get());
        delete src;
        return 0;
    }
    case WM_APP_ENTRY: {
        std::wstring* src = reinterpret_cast<std::wstring*>(l);   // "<id>\x1f<args>"
        if (g_worker) g_wv->PostWebMessageAsString((L"E" + *src).c_str());
        else {
            size_t k = src->find(L'\x1f');
            g_wv->ExecuteScript((L"__nemEntry(" + src->substr(0, k) + L"," + src->substr(k + 1) + L")").c_str(), nullptr);
        }
        delete src;
        return 0;
    }
    case WM_APP_KEY: { Ev e; e.k = EvKey; e.n = (long long)w; push(std::move(e)); return 0; }
    case WM_APP_PING: {
        double posted = double(l) / 1000.0;
        long long us = (long long)((nowMs() - posted) * 1000);
        long long m = g_gapMaxUs.load(); while (us > m && !g_gapMaxUs.compare_exchange_weak(m, us)) {}
        return 0;
    }
    case WM_APP_QUIT:
        if (g_ctl) g_ctl->Close();
        g_wv21.Reset(); g_wv.Reset(); g_ctl.Reset(); g_env.Reset();
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

// B6: 描画の装置（D3D11・DXGI flip model・DirectComposition・D2D の device context）を作り、最初の 1 コマを出す
static ComPtr<ID3D11Device> g_d3d; static ComPtr<IDXGISwapChain1> g_sc; static ComPtr<IDCompositionDevice> g_dc;
static ComPtr<IDCompositionTarget> g_tgt; static ComPtr<IDCompositionVisual> g_vis; static ComPtr<ID2D1DeviceContext> g_ctx;
static void createRenderer(double& tDevice, double& tFirst) {
    double t0 = nowMs();
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                   nullptr, 0, D3D11_SDK_VERSION, &g_d3d, nullptr, nullptr);
    if (FAILED(hr)) { out(L"B6 d3d11 create failed"); return; }
    ComPtr<IDXGIDevice> dxgiDev; g_d3d.As(&dxgiDev);
    ComPtr<IDXGIFactory2> fac; CreateDXGIFactory2(0, IID_PPV_ARGS(&fac));
    DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = 640; d.Height = 400; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL; d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    fac->CreateSwapChainForComposition(g_d3d.Get(), &d, nullptr, &g_sc);
    DCompositionCreateDevice(dxgiDev.Get(), IID_PPV_ARGS(&g_dc));
    g_dc->CreateTargetForHwnd(g_hwnd, TRUE, &g_tgt);
    g_dc->CreateVisual(&g_vis); g_vis->SetContent(g_sc.Get()); g_tgt->SetRoot(g_vis.Get());
    ComPtr<ID2D1Factory1> d2f;
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, (void**)d2f.GetAddressOf());
    ComPtr<ID2D1Device> d2dev; d2f->CreateDevice(dxgiDev.Get(), &d2dev);
    d2dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &g_ctx);
    tDevice = nowMs() - t0;
    ComPtr<IDXGISurface> surf; g_sc->GetBuffer(0, IID_PPV_ARGS(&surf));
    D2D1_BITMAP_PROPERTIES1 bp{}; bp.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
    bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    ComPtr<ID2D1Bitmap1> bmp; g_ctx->CreateBitmapFromDxgiSurface(surf.Get(), &bp, &bmp);
    g_ctx->SetTarget(bmp.Get()); g_ctx->BeginDraw(); g_ctx->Clear(D2D1::ColorF(0.12f, 0.12f, 0.14f, 1.f)); g_ctx->EndDraw();
    g_sc->Present(0, 0); g_dc->Commit();
    tFirst = nowMs() - g_t0;
}

static double g_tEnvStart = 0, g_tReady = 0;
static void startWebView() {
    g_tEnvStart = nowMs();
    auto opts = Make<CoreWebView2EnvironmentOptions>();
    if (!g_browserArgs.empty()) opts->put_AdditionalBrowserArguments(g_browserArgs.c_str());
    CreateCoreWebView2EnvironmentWithOptions(nullptr, g_udf.c_str(), opts.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(hr) || !env) { out(L"FATAL env " + std::to_wstring(hr)); PostMessageW(g_hwnd, WM_APP_QUIT, 0, 0); return S_OK; }
                g_env = env;
                out(L"T env " + std::to_wstring(nowMs() - g_tEnvStart) + L" ms");
                env->CreateCoreWebView2Controller(g_hwnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [](HRESULT hr2, ICoreWebView2Controller* c) -> HRESULT {
                        if (FAILED(hr2) || !c) { out(L"FATAL controller " + std::to_wstring(hr2)); PostMessageW(g_hwnd, WM_APP_QUIT, 0, 0); return S_OK; }
                        g_ctl = c; c->get_CoreWebView2(&g_wv); g_wv.As(&g_wv21);
                        RECT r{0, 0, 100, 100}; c->put_Bounds(r);
                        ComPtr<ICoreWebView2Settings> st; g_wv->get_Settings(&st);
                        st->put_AreDefaultScriptDialogsEnabled(FALSE); st->put_AreDevToolsEnabled(FALSE);
                        st->put_AreDefaultContextMenusEnabled(FALSE); st->put_IsStatusBarEnabled(FALSE);
                        st->put_IsWebMessageEnabled(g_worker ? TRUE : FALSE);
                        if (g_worker) {
                            // worker の場の要求は非同期に受ける（UI は中核を待たない）。答えは WM_APP_RESP で後から返す
                            g_wv->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
                                    LPWSTR m = nullptr;
                                    if (FAILED(a->TryGetWebMessageAsString(&m)) || !m) return S_OK;
                                    std::wstring w = m; CoTaskMemFree(m);
                                    if (w.empty() || w[0] != L'Q') return S_OK;
                                    size_t i1 = w.find(L'\x1f'), i2 = w.find(L'\x1f', i1 + 1);
                                    Slot* s = new Slot();   // evt なし = 答えは非同期
                                    s->op = w.substr(1, i1 - 1); s->a = w.substr(i1 + 1, i2 - i1 - 1); s->b = w.substr(i2 + 1);
                                    Ev e; e.k = EvJs; e.slot = s; push(std::move(e));
                                    return S_OK;
                                }).Get(), nullptr);
                        }
                        auto br = Make<Bridge>();
                        VARIANT v; VariantInit(&v); v.vt = VT_DISPATCH; v.pdispVal = br.Get(); br->AddRef();
                        g_wv->AddHostObjectToScript(L"nem", &v); VariantClear(&v);
                        g_wv->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                            [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
                                if (++g_navCount > 1) {
                                    LPWSTR u = nullptr; a->get_Uri(&u);
                                    out(L"NAV-CANCELLED " + std::wstring(u ? u : L"")); CoTaskMemFree(u);
                                    a->put_Cancel(TRUE);
                                }
                                return S_OK;
                            }).Get(), nullptr);
                        g_wv->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
                            [](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* a) -> HRESULT {
                                COREWEBVIEW2_PROCESS_FAILED_KIND k; a->get_ProcessFailedKind(&k);
                                out(L"PROCESS-FAILED " + std::to_wstring((int)k));
                                return S_OK;
                            }).Get(), nullptr);
                        // B8 の別の場（専用の worker）からの同期の口: 同期の XHR を WebResourceRequested で受ける。
                        // 名前は解決しない予約の TLD（.invalid）。受け損ねても外へは出ない。
                        ComPtr<ICoreWebView2_22> wv22;
                        if (SUCCEEDED(g_wv.As(&wv22))) {
                            HRESULT fh = wv22->AddWebResourceRequestedFilterWithRequestSourceKinds(L"http://nem.invalid/*",
                                COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
                            out(L"T wrr-filter hr=" + std::to_wstring(fh));
                            wv22->AddWebResourceRequestedFilterWithRequestSourceKinds(L"https://nem.invalid/*",
                                COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
                        }
                        g_wv->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                            [](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* a) -> HRESULT {
                                ComPtr<ICoreWebView2WebResourceRequest> rq; a->get_Request(&rq);
                                LPWSTR uri = nullptr; rq->get_Uri(&uri); std::wstring u = uri ? uri : L""; CoTaskMemFree(uri);
                                if (u == L"https://nem.invalid/worker.js") {
                                    ComPtr<IStream> st = SHCreateMemStream((const BYTE*)g_workerJs.data(), (UINT)g_workerJs.size());
                                    ComPtr<ICoreWebView2WebResourceResponse> resp;
                                    g_env->CreateWebResourceResponse(st.Get(), 200, L"OK",
                                        L"Content-Type: text/javascript; charset=utf-8\r\nCross-Origin-Embedder-Policy: require-corp\r\nCross-Origin-Resource-Policy: same-origin", &resp);
                                    a->put_Response(resp.Get());
                                    return S_OK;
                                }
                                if (u == L"https://nem.invalid/") {   // 頁そのもの（cross-origin isolated にする見出しつき）
                                    std::string html = "<!doctype html><meta charset=utf-8><title>nem</title>";
                                    ComPtr<IStream> st = SHCreateMemStream((const BYTE*)html.data(), (UINT)html.size());
                                    ComPtr<ICoreWebView2WebResourceResponse> resp;
                                    g_env->CreateWebResourceResponse(st.Get(), 200, L"OK",
                                        L"Content-Type: text/html; charset=utf-8\r\nCross-Origin-Opener-Policy: same-origin\r\nCross-Origin-Embedder-Policy: require-corp", &resp);
                                    a->put_Response(resp.Get());
                                    return S_OK;
                                }
                                if (u.rfind(L"http://nem.invalid/i", 0) != 0) {   // 知らない URL（favicon など）は中核を待たずにすぐ 404
                                    ComPtr<ICoreWebView2WebResourceResponse> resp;
                                    g_env->CreateWebResourceResponse(nullptr, 404, L"Not Found", L"", &resp);
                                    a->put_Response(resp.Get());
                                    return S_OK;
                                }
                                ComPtr<IStream> body; rq->get_Content(&body);
                                std::string raw;
                                if (body) { char buf[4096]; ULONG n = 0; while (SUCCEEDED(body->Read(buf, sizeof buf, &n)) && n > 0) raw.append(buf, n); }
                                std::wstring w = wide(raw);
                                size_t i1 = w.find(L'\x1f'), i2 = i1 == std::wstring::npos ? std::wstring::npos : w.find(L'\x1f', i1 + 1);
                                static HANDLE evt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                                Slot s; s.evt = evt;
                                if (i2 != std::wstring::npos) { s.op = w.substr(0, i1); s.a = w.substr(i1 + 1, i2 - i1 - 1); s.b = w.substr(i2 + 1); }
                                else s.op = L"badreq";
                                double t0 = nowMs();
                                Ev e; e.k = EvJs; e.slot = &s; push(std::move(e));
                                WaitForSingleObject(evt, INFINITE);
                                long long us = (long long)((nowMs() - t0) * 1000);
                                long long m = g_uiBlockedMaxUs.load(); while (us > m && !g_uiBlockedMaxUs.compare_exchange_weak(m, us)) {}
                                std::string r8 = utf8(s.resp);
                                ComPtr<IStream> st = SHCreateMemStream((const BYTE*)r8.data(), (UINT)r8.size());
                                ComPtr<ICoreWebView2WebResourceResponse> resp;
                                g_env->CreateWebResourceResponse(st.Get(), 200, L"OK",
                                    L"Content-Type: text/plain; charset=utf-8\r\nAccess-Control-Allow-Origin: *", &resp);
                                a->put_Response(resp.Get());
                                return S_OK;
                            }).Get(), nullptr);
                        static bool first = true;
                        g_wv->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
                            [](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                                if (first) { first = false; g_tReady = nowMs() - g_t0; if (!g_worker) { Ev e; e.k = EvReady; push(std::move(e)); }
                                    if (g_worker) {   // 調べ: WebView2 の CreateSharedBuffer（中核と頁が共有する記憶）が JS でどの型で見えるか
                                        ComPtr<ICoreWebView2Environment12> e12; ComPtr<ICoreWebView2_17> w17;
                                        if (SUCCEEDED(g_env.As(&e12)) && SUCCEEDED(g_wv.As(&w17))) {
                                            ComPtr<ICoreWebView2SharedBuffer> sb;
                                            HRESULT h1 = e12->CreateSharedBuffer(4096, &sb);
                                            HRESULT h2 = sb ? w17->PostSharedBufferToScript(sb.Get(), COREWEBVIEW2_SHARED_BUFFER_ACCESS_READ_WRITE, nullptr) : E_FAIL;
                                            out(L"SHAREDBUF create hr=" + std::to_wstring(h1) + L" post hr=" + std::to_wstring(h2));
                                        }
                                    }
                                }
                                return S_OK;
                            }).Get(), nullptr);
                        g_wv->AddScriptToExecuteOnDocumentCreated(g_bootstrap.c_str(),
                            Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                                [](HRESULT, LPCWSTR) -> HRESULT {
                                    if (g_https) g_wv->Navigate(L"https://nem.invalid/");
                                    else g_wv->NavigateToString(L"<!doctype html><meta charset=utf-8><title>nem</title>");
                                    return S_OK;
                                }).Get());
                        return S_OK;
                    }).Get());
                return S_OK;
            }).Get());
}

// ------------------------------------------------------------ 中核（アクター）
struct Timer { double due; int id; int fn; };
struct Task { std::wstring kind, payload; };
static Slot* g_cur = nullptr;            // いま答えを待っている JS からの同期の呼び出し
static std::deque<Ev> g_deferred;        // JS を待つ間に来た打鍵・その他（JS の後で順に処理）
static std::vector<Timer> g_timers; static int g_timerSeq = 0;
static std::deque<Task> g_tasks;
static std::vector<std::wstring> g_seq;  // 呼ばれた順の記録
static std::map<std::wstring, int> g_cmds;
static bool g_quit = false;
static std::wstring g_testSrc;
static int g_depth = 0;

static void reply(Slot* s, const std::wstring& r) {
    if (s->evt) { s->resp = r; SetEvent(s->evt); return; }
    PostMessageW(g_hwnd, WM_APP_RESP, 0, (LPARAM) new std::wstring(r));   // worker の場: UI は待っていない
    delete s;
}
static std::wstring dispatch(const std::wstring& op, const std::wstring& a, const std::wstring& b);
static void handleJs(Ev& e) {
    Slot* saved = g_cur; g_cur = e.slot;
    std::wstring r = dispatch(e.slot->op, e.slot->a, e.slot->b);
    if (g_cur) reply(g_cur, r);
    g_cur = saved;
}
// JS を待つ。待つ間に処理するのは JS から来た nem.* だけ。他は g_deferred へ。
static std::wstring waitJs(bool forExec, bool nested) {
    for (;;) {
        Ev e; pop(e, INFINITE);
        if (e.k == EvExecDone) { if (forExec) return e.s; continue; }
        if (e.k == EvJs) {
            if (e.slot->op == L"ret") {
                if (forExec) { reply(e.slot, L"R"); continue; }
                std::wstring ra = e.slot->a;
                if (nested) g_cur = e.slot; else reply(e.slot, L"R");
                return ra;
            }
            if (e.slot->op == L"sret" && forExec) {   // worker の場の読み込みの終わり
                std::wstring a = e.slot->a; reply(e.slot, L"R"); return a;
            }
            if (false) {
                if (nested) g_cur = e.slot; else reply(e.slot, L"R");
                return e.slot->a;
            }
            handleJs(e);
            continue;
        }
        g_deferred.push_back(std::move(e));
    }
}
static std::wstring execScript(const std::wstring& src) {
    PostMessageW(g_hwnd, WM_APP_SCRIPT, 0, (LPARAM) new std::wstring(src));
    return waitJs(true, false);
}
// 中核 → JS の関数（入口）。JS が nem.* の中で待っていれば、その答えとして「この関数を呼べ」を返す（折り返し）。
static std::wstring callFn(int fn, const std::wstring& argsJson) {
    ++g_depth;
    std::wstring r;
    if (g_cur) {
        Slot* s = g_cur; g_cur = nullptr;
        reply(s, L"C" + std::to_wstring(fn) + L"\x1f" + argsJson);
        r = waitJs(false, true);
    } else {
        PostMessageW(g_hwnd, WM_APP_ENTRY, 0, (LPARAM) new std::wstring(std::to_wstring(fn) + L"\x1f" + argsJson));
        r = waitJs(false, false);
    }
    --g_depth;
    return r;
}

// 仮の Editor（本文は 1 本の文字列。B3 の c-insert-block 用）
struct Mode { int indentFn = -1; int previewFn = -1; std::wstring electric, parent; std::map<std::wstring, std::wstring> opts; };
static std::map<std::wstring, std::vector<int>> g_hooks;
static std::map<std::wstring, Mode> g_modes; static std::wstring g_mode;
static std::wstring g_text; static size_t g_pt = 0;
static std::map<std::wstring, std::wstring> g_options = {{L"tab-width", L"8"}, {L"indent-tabs-mode", L"true"}};
static std::vector<std::wstring> g_callLog;
static unsigned g_ver = 0, g_linesVer = ~0u; static std::vector<std::wstring> g_lines;
static const std::vector<std::wstring>& lines() {
    if (g_linesVer == g_ver) return g_lines;
    g_linesVer = g_ver; std::vector<std::wstring>& v = g_lines; v.clear(); size_t s = 0;
    for (;;) { size_t e = g_text.find(L'\n', s); if (e == std::wstring::npos) { v.push_back(g_text.substr(s)); break; } v.push_back(g_text.substr(s, e - s)); s = e + 1; }
    return v;
}
static int lineOf(size_t pos) { return (int)std::count(g_text.begin(), g_text.begin() + pos, L'\n'); }
static size_t lineStartPos(int line) { size_t p = 0; for (int i = 0; i < line; ++i) { p = g_text.find(L'\n', p); if (p == std::wstring::npos) return g_text.size(); ++p; } return p; }
static std::wstring optionOf(const std::wstring& n) {
    auto m = g_modes.find(g_mode);
    if (m != g_modes.end()) { auto o = m->second.opts.find(n); if (o != m->second.opts.end()) return o->second; }
    auto o = g_options.find(n); return o == g_options.end() ? L"null" : o->second;
}
static void indentLine(int line) {
    auto m = g_modes.find(g_mode); if (m == g_modes.end() || m->second.indentFn < 0) return;
    g_callLog.push_back(L"indent(" + std::to_wstring(line) + L")");
    std::wstring r = callFn(m->second.indentFn, L"[" + std::to_wstring(line) + L"]");
    if (r.empty() || r[0] != L'R') { g_callLog.push_back(L"indent-error " + r); return; }
    int col = _wtoi(r.c_str() + 1);
    size_t ls = lineStartPos(line), p = ls; while (p < g_text.size() && (g_text[p] == L' ' || g_text[p] == L'\t')) ++p;
    size_t oldLen = p - ls; size_t ptCol = g_pt >= p ? g_pt - p : 0; bool after = g_pt >= p;
    ++g_ver; g_text.replace(ls, oldLen, std::wstring(col, L' '));
    if (after && lineOf(g_pt) == line) g_pt = ls + col + ptCol; else if (g_pt >= ls && g_pt < p) g_pt = ls + col;
    else if (g_pt > ls) g_pt = g_pt - oldLen + col;
}
// モードのフック: 根 → 子 → after-change-major-mode-hook（options-modes §2.5）。中核から JS を呼ぶので入れ子は折り返しになる
static void runHook(const std::wstring& h) {
    auto it = g_hooks.find(h); if (it == g_hooks.end()) return;
    for (int fn : it->second) { g_callLog.push_back(L"hook " + h); std::wstring r = callFn(fn, L"[]"); if (!r.empty() && r[0] == L'E') g_callLog.push_back(L"hook-error " + r); }
}
static void runModeHooks(const std::wstring& mode) {
    std::vector<std::wstring> chain; std::wstring m = mode;
    while (!m.empty() && chain.size() < 10) { chain.push_back(m); auto it = g_modes.find(m); m = it == g_modes.end() ? L"" : it->second.parent; }
    for (auto i = chain.rbegin(); i != chain.rend(); ++i) runHook(*i + L"-hook");
    runHook(L"after-change-major-mode-hook");
}
static void insertText(const std::wstring& s) {
    ++g_ver; g_text.insert(g_pt, s); g_pt += s.size();
    auto m = g_modes.find(g_mode);
    if (s.size() == 1 && m != g_modes.end() && m->second.electric.find(s[0]) != std::wstring::npos) indentLine(lineOf(g_pt));
}
static std::wstring runCommand(const std::wstring& name, const std::wstring& args) {
    g_callLog.push_back(L"call " + name);
    if (name == L"newline") { ++g_ver; g_text.insert(g_pt, L"\n"); ++g_pt; indentLine(lineOf(g_pt)); return L"Rnull"; }
    if (name == L"indent-for-tab-command") {
        indentLine(lineOf(g_pt));
        size_t ls = lineStartPos(lineOf(g_pt)), p = ls; while (p < g_text.size() && g_text[p] == L' ') ++p;
        if (g_pt < p) g_pt = p;
        return L"Rnull";
    }
    if (name == L"previous-line") {
        int l = lineOf(g_pt); if (l == 0) return L"Rnull";
        size_t col = g_pt - lineStartPos(l); size_t ps = lineStartPos(l - 1); size_t pe = lineStartPos(l) - 1;
        g_pt = std::min(ps + col, pe); return L"Rnull";
    }
    if (name == L"forward-char") {
        if (args.find(L".") != std::wstring::npos) return L"Eforward-char: 引数 count の 1.5（数は整数だけ）";
        return L"Rnull";
    }
    auto c = g_cmds.find(name);
    if (c != g_cmds.end()) return callFn(c->second, L"[" + (args.empty() ? std::wstring(L"{}") : args) + L"]");
    return L"E" + name + L": そのコマンドはありません";
}

static void startKeys(int n) {
    std::thread([n] { for (int i = 0; i < n; ++i) { PostMessageW(g_hwnd, WM_APP_KEY, (WPARAM)i, 0); Sleep(1); } }).detach();
}

static std::wstring dispatch(const std::wstring& op, const std::wstring& a, const std::wstring& b) {
    if (op == L"echo") return L"R" + a;
    if (op == L"ready") { Ev e; e.k = EvReady; push(std::move(e)); return L"R"; }
    if (op == L"message" || op == L"log") { out(L"JS " + a); return L"R"; }
    if (op == L"seq") { g_seq.push_back(a); return L"R"; }
    if (op == L"sleep") { Sleep(_wtoi(a.c_str())); return L"R"; }
    if (op == L"keys") { startKeys(_wtoi(a.c_str())); return L"R"; }
    if (op == L"gap") {
        long long g = g_gapMaxUs.exchange(0), u = g_uiBlockedMaxUs.exchange(0);
        return L"R" + std::to_wstring(g) + L"," + std::to_wstring(u);
    }
    if (op == L"timer") { int id = ++g_timerSeq; g_timers.push_back({nowMs() + _wtof(a.c_str()), id, _wtoi(b.c_str())}); return L"R" + std::to_wstring(id); }
    if (op == L"later") { g_tasks.push_back({a, b}); return L"R"; }
    if (op == L"seqdump") { std::wstring s; for (auto& x : g_seq) { if (!s.empty()) s += L","; s += x; } g_seq.clear(); return L"R" + s; }
    if (op == L"quit") { g_quit = true; return L"R"; }
    if (op == L"depth") return L"R" + std::to_wstring(g_depth);
    // 仮の Editor
    if (op == L"defineCommand") { g_cmds[a] = _wtoi(b.c_str()); return L"R"; }
    if (op == L"defineOption") { if (!g_options.count(a)) g_options[a] = b; return L"R"; }
    if (op == L"getOption") { g_callLog.push_back(L"getOption " + a); return L"R" + optionOf(a); }
    if (op == L"lineText") { g_callLog.push_back(L"lineText " + a); const auto& v = lines(); int i = _wtoi(a.c_str()); return L"R" + (i >= 0 && i < (int)v.size() ? v[i] : L""); }
    if (op == L"lineCount") return L"R" + std::to_wstring(lines().size());
    if (op == L"point") return L"R" + std::to_wstring(g_pt);
    if (op == L"insert") { g_callLog.push_back(L"insert " + a); insertText(a); return L"R"; }
    if (op == L"defineMajorMode") {   // a = name, b = "indentFn|electric|tab-width|indent-tabs-mode|c-basic-offset"
        Mode m; std::wstringstream ss(b); std::wstring f; std::vector<std::wstring> v; while (std::getline(ss, f, L'|')) v.push_back(f);
        m.indentFn = v.size() > 0 && !v[0].empty() ? _wtoi(v[0].c_str()) : -1; if (v.size() > 1) m.electric = v[1];
        if (v.size() > 2 && !v[2].empty()) m.opts[L"tab-width"] = v[2];
        if (v.size() > 3 && !v[3].empty()) m.opts[L"indent-tabs-mode"] = v[3];
        if (v.size() > 4) m.parent = v[4];
        if (v.size() > 5 && !v[5].empty()) m.previewFn = _wtoi(v[5].c_str());
        bool again = g_modes.count(a) > 0;
        g_modes[a] = m;
        if (again && g_mode == a) { g_callLog.push_back(L"reapply " + a); runModeHooks(a); }   // 定義し直すとそのモードのバッファに当て直す（options-modes §2.1）
        return L"R";
    }
    if (op == L"setBuffer") { ++g_ver; g_text = a; g_pt = _wtoi(b.c_str()); g_callLog.clear(); return L"R"; }
    if (op == L"setMode") { g_mode = a; return L"R"; }
    if (op == L"addHook") { g_hooks[a].push_back(_wtoi(b.c_str())); return L"R"; }
    if (op == L"findFile") {   // 試作: ディスクは読まず、決まった本文で開く。拡張子でモード → フック → find-file-hook
        g_callLog.push_back(L"findFile " + a); ++g_ver; g_text = L"int main()\n"; g_pt = 0;
        g_mode = (a.size() > 2 && a.substr(a.size() - 2) == L".c") ? L"c-mode" : L"fundamental-mode";
        runModeHooks(g_mode); runHook(L"find-file-hook");
        return L"R";
    }
    if (op == L"highlight") {
        g_callLog.push_back(L"highlight " + b);
        std::wstring o; for (wchar_t c : a) { if (c == L'&') o += L"&amp;"; else if (c == L'<') o += L"&lt;"; else if (c == L'>') o += L"&gt;"; else o += c; }
        return L"R" + o;
    }
    if (op == L"bufferString") return L"R" + g_text;
    if (op == L"callLog") { std::wstring s; for (auto& x : g_callLog) { s += x; s += L"\n"; } return L"R" + s; }
    if (op == L"call") return runCommand(a, b);
    return L"E" + op + L": 未実装";
}

static void handleEvent(Ev& e) {
    if (e.k == EvJs) { g_seq.push_back(L"async-call:" + e.slot->op); handleJs(e); return; }
    if (e.k == EvKey && e.n == 9999) { g_tKeyProbe = nowMs() - g_t0; out(L"B6 key(probe posted after window) accepted by core at " + std::to_wstring(g_tKeyProbe) + L" ms since process start"); return; }
    if (e.k == EvKey) { g_seq.push_back(L"key" + std::to_wstring(e.n)); return; }
    if (e.k == EvReady) {
        out(L"T ready(page+bootstrap) " + std::to_wstring(g_tReady) + L" ms since process start");
        std::wstring r = execScript(g_testSrc);
        out(L"LOAD " + r.substr(0, 400));
        return;
    }
}

static std::wstring g_exeDir;
static std::wstring readFile(const std::wstring& path);
static bool fireDueTimer() {
    double now = nowMs();
    for (size_t i = 0; i < g_timers.size(); ++i) {
        if (g_timers[i].due <= now) {
            Timer t = g_timers[i]; g_timers.erase(g_timers.begin() + i);
            g_seq.push_back(L"timer" + std::to_wstring(t.id) + L"-begin");
            std::wstring r = callFn(t.fn, L"[]");
            g_seq.push_back(L"timer" + std::to_wstring(t.id) + L"-end:" + r.substr(0, 80));
            g_seq.push_back(L"redraw");
            return true;
        }
    }
    return false;
}
static void runTask(const Task& t) {
    if (t.kind == L"sleepms") {
        double until = nowMs() + _wtof(t.payload.c_str());
        while (nowMs() < until) {
            if (!g_deferred.empty()) { Ev e = std::move(g_deferred.front()); g_deferred.pop_front(); handleEvent(e); continue; }
            if (fireDueTimer()) continue;
            Ev e; if (pop(e, 5)) handleEvent(e);
        }
        return;
    }
    if (t.kind == L"file") {   // 同梱の JS を無改変で読む（payload はファイル名）
        std::wstring path = g_exeDir + L"\\..\\..\\external\\nem.mac\\Resources\\modes\\" + t.payload;
        std::wstring r = execScript(readFile(path));
        out(L"FILE " + t.payload + L" " + r.substr(0, 300));
        return;
    }
    if (t.kind == L"preview") {   // 中核 → JS の preview（markdown-mode）。中で nem.highlight が中核へ来る
        auto it = g_modes.find(L"markdown-mode");
        if (it == g_modes.end() || it->second.previewFn < 0) { out(L"PREVIEW no markdown-mode preview"); return; }
        double t0 = nowMs();
        std::wstring r = callFn(it->second.previewFn, L"[" + jsonStr(t.payload) + L"]");
        out(L"PREVIEW " + std::to_wstring(nowMs() - t0) + L" ms len=" + std::to_wstring(r.size()) + L" code=" +
            (r.find(L"<pre><code") != std::wstring::npos ? r.substr(r.find(L"<pre><code"), 120) : L"(none)"));
        return;
    }
    if (t.kind == L"cmd") {
        g_seq.push_back(L"cmd-begin");
        std::wstring r = runCommand(t.payload, L"{}");
        g_seq.push_back(L"cmd-end");
        out(L"CMD " + t.payload + L" " + r.substr(0, 300));
        return;
    }
    if (t.kind == L"script") {   // payload = tag \x1f source
        size_t k = t.payload.find(L'\x1f');
        std::wstring tag = t.payload.substr(0, k), src = t.payload.substr(k + 1);
        std::wstring r = execScript(src);
        out(L"SCRIPT " + tag + L" " + r.substr(0, 300));
        return;
    }
    if (t.kind == L"run") {   // payload = fn id
        g_seq.push_back(L"entry-begin");
        std::wstring r = callFn(_wtoi(t.payload.c_str()), L"[]");
        g_seq.push_back(L"entry-end");
        out(L"RUN " + r.substr(0, 300));
        return;
    }
    if (t.kind == L"bench") {   // payload = n,fn
        int n = _wtoi(t.payload.c_str()); int fn = _wtoi(t.payload.c_str() + t.payload.find(L',') + 1);
        std::vector<double> v; v.reserve(n);
        for (int i = 0; i < n; ++i) { double t0 = nowMs(); callFn(fn, L"[]"); v.push_back(nowMs() - t0); }
        std::sort(v.begin(), v.end());
        wchar_t buf[200]; swprintf(buf, 200, L"BENCH entry n=%d p50=%.3f p95=%.3f p99=%.3f max=%.3f ms", n, v[n / 2], v[n * 95 / 100], v[n * 99 / 100], v[n - 1]);
        out(buf);
        return;
    }
    if (t.kind == L"quit") { g_quit = true; return; }
}

static void coreMain() {
    for (;;) {
        if (g_quit) break;
        if (!g_deferred.empty()) { Ev e = std::move(g_deferred.front()); g_deferred.pop_front(); handleEvent(e); continue; }
        // 期限の来たタイマー（入口の途中では走らない。ここは JS を待っていない時だけ通る）
        if (fireDueTimer()) continue;
        Ev e;
        if (pop(e, 0)) { handleEvent(e); continue; }
        if (!g_tasks.empty()) { Task t = g_tasks.front(); g_tasks.pop_front(); runTask(t); continue; }
        DWORD to = INFINITE;
        for (auto& t : g_timers) to = std::min<DWORD>(to, (DWORD)std::max(0.0, t.due - nowMs()) + 1);
        if (pop(e, to)) handleEvent(e);
    }
    PostMessageW(g_hwnd, WM_APP_QUIT, 0, 0);
}

static std::wstring readFile(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return wide(ss.str());
}

int wmain(int argc, wchar_t** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_freq = double(f.QuadPart);
    {   // プロセスの作成の時刻を QPC の目盛りへ
        FILETIME c, e, k, u; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
        FILETIME n; GetSystemTimePreciseAsFileTime(&n);
        ULONGLONG cc = (ULONGLONG(c.dwHighDateTime) << 32) | c.dwLowDateTime, nn = (ULONGLONG(n.dwHighDateTime) << 32) | n.dwLowDateTime;
        g_t0 = nowMs() - double(nn - cc) / 10000.0;
    }
    // 子（msedgewebview2）を必ず終わらせる
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    AssignProcessToJobObject(job, GetCurrentProcess());
    timeBeginPeriod(1);

    std::wstring testPath; int timeoutSec = 120;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--args" && i + 1 < argc) g_browserArgs = argv[++i];
        else if (a == L"--https") g_https = true;
        else if (a == L"--worker") { g_worker = true; g_https = true; }
        else if (a == L"--timeout" && i + 1 < argc) timeoutSec = _wtoi(argv[++i]);
        else testPath = a;
    }
    std::thread([timeoutSec] { Sleep(timeoutSec * 1000); out(L"WATCHDOG timeout"); ExitProcess(3); }).detach();

    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir = exe; dir = dir.substr(0, dir.find_last_of(L'\\')); g_exeDir = dir;
    g_bootstrap = readFile(dir + L"\\bootstrap.js");
    if (g_bootstrap.empty()) g_bootstrap = readFile(dir + L"\\..\\bootstrap.js");
    if (g_worker) {
        g_bootstrap = readFile(dir + L"\\..\\relay.js");
        g_workerJs = utf8(readFile(dir + L"\\..\\worker.js"));
    }
    g_testSrc = readFile(testPath);
    if (g_bootstrap.empty() || g_testSrc.empty()) { out(L"FATAL bootstrap.js or test not found"); return 2; }
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    g_udf = std::wstring(tmp) + L"nem-proto-udf-" + std::to_wstring(GetCurrentProcessId());

    g_qevt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::thread core(coreMain);   // 中核は最初に起こす（打鍵は窓ができた時から列に入る）
    WNDCLASSW wc{}; wc.hbrBackground = CreateSolidBrush(RGB(31, 31, 36)); wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NemProto";
    RegisterClassW(&wc);
    double tw0 = nowMs();
    // 表示しない。前面もキー入力も取らない（ShowWindow を呼ばない・WS_EX_NOACTIVATE）
    g_hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"NemProto", L"nem-proto",
                             WS_POPUP, 0, 0, 640, 400, nullptr, nullptr, wc.hInstance, nullptr);
    out(L"T window " + std::to_wstring(nowMs() - g_t0) + L" ms since process start (create " + std::to_wstring(nowMs() - tw0) + L" ms)");
    PostMessageW(g_hwnd, WM_APP_KEY, 9999, 0);   // B6: 起動直後の打鍵
    {   // 装置ができる前に出せる物: クラスの背景の色（GDI）。表示しない窓なので、塗る処理の時刻だけを測る
        double t = nowMs(); HDC dc = GetDC(g_hwnd); RECT rc{0, 0, 640, 400}; FillRect(dc, &rc, wc.hbrBackground); ReleaseDC(g_hwnd, dc);
        out(L"B6 gdi background painted at " + std::to_wstring(nowMs() - g_t0) + L" ms since process start (" + std::to_wstring(nowMs() - t) + L" ms)");
    }
    startWebView();   // 非同期に始める（装置の作成と並ぶ）
    std::thread dev([] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); double tDev = 0, tFirst = 0; createRenderer(tDev, tFirst);
        out(L"B6 device(d3d11+flip+dcomp+d2d, background thread) " + std::to_wstring(tDev) + L" ms; first flip frame " + std::to_wstring(tFirst) + L" ms since process start"); });
    std::thread pinger([] { while (g_pingRun) { PostMessageW(g_hwnd, WM_APP_PING, 0, (LPARAM)(nowMs() * 1000.0)); Sleep(1); } });
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_pingRun = false; pinger.join(); dev.join();
    core.join();
    g_sc.Reset(); g_ctx.Reset(); g_vis.Reset(); g_tgt.Reset(); g_dc.Reset(); g_d3d.Reset();
    CoUninitialize();
    out(L"EXIT");
    return 0;
}
