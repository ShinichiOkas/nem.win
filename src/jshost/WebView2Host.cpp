// JsHost（WebView2。自分の STA のスレッドと、見えないメッセージ専用の窓を持つ。Shell の HWND に依存しない）。役 D。
// 頁（next/js/relay.js・取り次ぎだけ）と worker の包み（next/js/worker.js）は exe に埋め、https://nem.invalid/ から返す。
// JS から来た物は inbox に積むだけで、中核を待たない（B1）。線の中身は開かない（"<realm>\x1f<線>" の realm だけ読む）。
// 起動に失敗したら "F<理由>" の JsInbound を積む（中核が待ち続けないように）。
#include "nem/Input.h"
#include "nem/JsPort.h"
#include "nem/StartupTrace.h"

#if defined(NEM_HAVE_WEBVIEW2)

#include <windows.h>
#include <objbase.h>
#include <shlwapi.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <atomic>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>

#include "js_embed.h"

namespace nem::js {
namespace {

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

constexpr UINT WM_NEM_FLUSH = WM_APP + 1;
constexpr UINT WM_NEM_STOP = WM_APP + 2;
constexpr wchar_t kClass[] = L"NemJsHostWindow";

class WebView2Host final : public JsHost {
 public:
  ~WebView2Host() override { stop(); }

  Status start(const JsHostConfig& config, input::Inbox& inbox) override {
    if (thread_.joinable()) return Status::error(L"JsHost は起動しています");
    config_ = config;
    inbox_ = &inbox;
    if (config_.userDataFolder.empty()) config_.userDataFolder = defaultUserDataFolder();
    realm_ = 1;
    {
      std::lock_guard<std::mutex> l(m_);
      queue_.push_back(L"N1\x1f" + config_.platform);
    }
    thread_ = std::thread([this] { run(); });
    return Status::ok();
  }

  Result<std::uint64_t> newRealm() override {
    if (!thread_.joinable()) return {Status::error(L"JsHost が起動していません"), 0};
    std::uint64_t r = ++realm_;
    post(L"N" + std::to_wstring(r) + L"\x1f" + config_.platform);
    return {Status::ok(), r};
  }

  void post(std::wstring wire) override {
    HWND h = nullptr;
    {
      std::lock_guard<std::mutex> l(m_);
      queue_.push_back(std::move(wire));
      h = hwnd_;
    }
    if (h) PostMessageW(h, WM_NEM_FLUSH, 0, 0);
  }

  void stop() override {
    if (!thread_.joinable()) return;
    stopping_ = true;
    if (threadId_) PostThreadMessageW(threadId_, WM_NEM_STOP, 0, 0);
    thread_.join();
  }

 private:
  static std::wstring defaultUserDataFolder() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, ARRAYSIZE(buf));
    if (n == 0 || n >= ARRAYSIZE(buf)) n = GetTempPathW(ARRAYSIZE(buf), buf);
    return std::wstring(buf, n) + L"\\nem\\WebView2-host";
  }

  void fail(const std::wstring& why) {
    if (inbox_) inbox_->push(input::JsInbound{realm_.load(), L"F" + why});
  }
  void failHr(const wchar_t* what, HRESULT hr) {
    wchar_t b[32];
    swprintf_s(b, L" 0x%08X", static_cast<unsigned>(hr));
    fail(std::wstring(what) + b);
  }

  static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE) {
      auto cs = reinterpret_cast<CREATESTRUCTW*>(l);
      SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto self = reinterpret_cast<WebView2Host*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (self && msg == WM_NEM_FLUSH) {
      self->flush();
      return 0;
    }
    return DefWindowProcW(h, msg, w, l);
  }

  void flush() {
    if (!pageReady_ || !wv_) return;
    for (;;) {
      std::wstring s;
      {
        std::lock_guard<std::mutex> l(m_);
        if (queue_.empty()) return;
        s = std::move(queue_.front());
        queue_.pop_front();
      }
      HRESULT hr = wv_->PostWebMessageAsString(s.c_str());
      if (FAILED(hr)) failHr(L"PostWebMessageAsString", hr);
    }
  }

  void run() {
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);   // スレッドの列を作る
    threadId_ = GetCurrentThreadId();
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) { failHr(L"CoInitializeEx", hr); return; }
    startupTrace("host.thread");
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);
    HWND h = CreateWindowExW(0, kClass, L"nem js", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, inst, this);
    if (!h) {
      failHr(L"CreateWindow", HRESULT_FROM_WIN32(GetLastError()));
      CoUninitialize();
      return;
    }
    {
      std::lock_guard<std::mutex> l(m_);
      hwnd_ = h;
    }
    if (!stopping_) {
      createWebView(h);
      while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.hwnd == nullptr && msg.message == WM_NEM_STOP) break;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
    }
    {
      std::lock_guard<std::mutex> l(m_);
      hwnd_ = nullptr;
    }
    pageReady_ = false;
    if (controller_) controller_->Close();
    wv_.Reset();
    controller_.Reset();
    env_.Reset();
    DestroyWindow(h);
    CoUninitialize();
  }

  void createWebView(HWND h) {
    auto options = Make<CoreWebView2EnvironmentOptions>();
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, config_.userDataFolder.c_str(), options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this, h](HRESULT r, ICoreWebView2Environment* env) -> HRESULT {
              if (FAILED(r) || !env) { failHr(L"WebView2 の環境を作れません", r); return S_OK; }
              env_ = env;
              startupTrace("host.environment");
              HRESULT r2 = env->CreateCoreWebView2Controller(
                  h, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                         [this](HRESULT r3, ICoreWebView2Controller* c) -> HRESULT {
                           if (FAILED(r3) || !c) { failHr(L"WebView2 の制御を作れません", r3); return S_OK; }
                           onController(c);
                           return S_OK;
                         }).Get());
              if (FAILED(r2)) failHr(L"CreateCoreWebView2Controller", r2);
              return S_OK;
            }).Get());
    if (FAILED(hr)) failHr(L"CreateCoreWebView2Environment（WebView2 ランタイム）", hr);
  }

  void respond(ICoreWebView2WebResourceRequestedEventArgs* a, const void* data, UINT size, int status,
               const wchar_t* reason, const wchar_t* headers) {
    ComPtr<IStream> st;
    if (data) st.Attach(SHCreateMemStream(static_cast<const BYTE*>(data), size));
    ComPtr<ICoreWebView2WebResourceResponse> resp;
    env_->CreateWebResourceResponse(st.Get(), status, reason, headers, &resp);
    a->put_Response(resp.Get());
  }

  void onController(ICoreWebView2Controller* c) {
    startupTrace("host.controller");
    controller_ = c;
    controller_->get_CoreWebView2(&wv_);
    ComPtr<ICoreWebView2Settings> settings;
    wv_->get_Settings(&settings);
    settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    settings->put_AreDevToolsEnabled(FALSE);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
    settings->put_IsStatusBarEnabled(FALSE);
    settings->put_IsWebMessageEnabled(TRUE);

    wv_->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
              LPWSTR m = nullptr;
              if (FAILED(a->TryGetWebMessageAsString(&m)) || !m) return S_OK;
              std::wstring s = m;
              CoTaskMemFree(m);
              size_t sep = s.find(L'\x1f');
              if (sep == std::wstring::npos) return S_OK;
              std::uint64_t realm = _wcstoui64(s.c_str(), nullptr, 10);
              if (!heard_) { heard_ = true; startupTrace("host.firstmessage"); }
              inbox_->push(input::JsInbound{realm, s.substr(sep + 1)});
              return S_OK;
            }).Get(),
        nullptr);

    wv_->add_ProcessFailed(
        Callback<ICoreWebView2ProcessFailedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* a) -> HRESULT {
              COREWEBVIEW2_PROCESS_FAILED_KIND k{};
              a->get_ProcessFailedKind(&k);
              fail(L"WebView2 のプロセスが落ちました（種類 " + std::to_wstring(static_cast<int>(k)) + L"）");
              return S_OK;
            }).Get(),
        nullptr);

    // 外へは出ない: 最初の 1 回の移動（https://nem.invalid/）の後はどこへも移らない
    wv_->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
              if (++navigations_ > 1) a->put_Cancel(TRUE);
              else startupTrace("page.starting");
              return S_OK;
            }).Get(),
        nullptr);

    ComPtr<ICoreWebView2_22> wv22;
    if (SUCCEEDED(wv_.As(&wv22))) {
      wv22->AddWebResourceRequestedFilterWithRequestSourceKinds(
          L"https://nem.invalid/*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
          COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
    } else {
      fail(L"WebView2 ランタイムが古い（ICoreWebView2_22 がありません）");
      return;
    }
    wv_->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* a) -> HRESULT {
              ComPtr<ICoreWebView2WebResourceRequest> rq;
              a->get_Request(&rq);
              LPWSTR uri = nullptr;
              rq->get_Uri(&uri);
              std::wstring u = uri ? uri : L"";
              CoTaskMemFree(uri);
              static const wchar_t kJsHeaders[] =
                  L"Content-Type: text/javascript; charset=utf-8\r\nCross-Origin-Embedder-Policy: require-corp\r\n"
                  L"Cross-Origin-Resource-Policy: same-origin";
              if (u == L"https://nem.invalid/") startupTrace("page.request.html");
              else if (u == L"https://nem.invalid/relay.js") startupTrace("page.request.relay");
              else startupTrace("page.request.other");
              if (u == L"https://nem.invalid/") {
                static const char html[] = "<!doctype html><meta charset=utf-8><title>nem</title><script src=\"/relay.js\"></script>";
                respond(a, html, sizeof(html) - 1, 200, L"OK",
                        L"Content-Type: text/html; charset=utf-8\r\nCross-Origin-Opener-Policy: same-origin\r\n"
                        L"Cross-Origin-Embedder-Policy: require-corp");
              } else if (u == L"https://nem.invalid/relay.js") {
                respond(a, kRelayJs, sizeof(kRelayJs) - 1, 200, L"OK", kJsHeaders);
              } else if (u == L"https://nem.invalid/worker.js") {
                respond(a, kWorkerJs, sizeof(kWorkerJs) - 1, 200, L"OK", kJsHeaders);
              } else {
                respond(a, nullptr, 0, 404, L"Not Found", L"");
              }
              return S_OK;
            }).Get(),
        nullptr);

    wv_->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* a) -> HRESULT {
              BOOL ok = FALSE;
              a->get_IsSuccess(&ok);
              if (!pageReady_) {
                if (!ok) { fail(L"JS の頁を開けません"); return S_OK; }
                pageReady_ = true;
                startupTrace("host.page");
                flush();
              }
              return S_OK;
            }).Get(),
        nullptr);
    wv_->Navigate(L"https://nem.invalid/");
  }

  JsHostConfig config_;
  input::Inbox* inbox_ = nullptr;
  std::thread thread_;
  std::atomic<DWORD> threadId_{0};
  std::atomic<bool> stopping_{false};
  std::atomic<std::uint64_t> realm_{0};
  std::mutex m_;
  std::deque<std::wstring> queue_;
  HWND hwnd_ = nullptr;
  // 以下は JsHost のスレッドだけが触る
  bool pageReady_ = false;
  bool heard_ = false;
  int navigations_ = 0;
  ComPtr<ICoreWebView2Environment> env_;
  ComPtr<ICoreWebView2Controller> controller_;
  ComPtr<ICoreWebView2> wv_;
};

}  // namespace

std::unique_ptr<JsHost> createWebView2Host() {
  // 同じ利用者データのフォルダのブラウザは、拡大率の扱いが違う 2 つ目のプロセスを受けない。窓のある nem と、窓の無い
  // nem-agent・--drive・--conformance で扱いをそろえる（そろえないと nem の起動中は JavaScript が起きない）。2 回目の呼び出しは何もしない
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  return std::make_unique<WebView2Host>();
}

std::wstring webView2RuntimeVersion() {
  LPWSTR version = nullptr;
  if (FAILED(GetAvailableCoreWebView2BrowserVersionString(nullptr, &version)) || !version) return L"";
  std::wstring out = version;
  CoTaskMemFree(version);
  return out;
}

}  // namespace nem::js

#else  // WebView2 SDK の無いビルド（install.bat の [3/5] が取る）。ほかの役のビルドを止めないための代わり

namespace nem::js {
namespace {

class MissingHost final : public JsHost {
 public:
  Status start(const JsHostConfig&, input::Inbox& inbox) override {
    const std::wstring why = L"WebView2 SDK 無しでビルドされています（external/webview2-sdk）。JavaScript は動きません";
    inbox.push(input::JsInbound{1, L"F" + why});  // 中核が答えを待ち続けないように
    return Status::error(why);
  }
  Result<std::uint64_t> newRealm() override { return Result<std::uint64_t>::unimplemented(L"JsHost::newRealm"); }
  void post(std::wstring) override {}
  void stop() override {}
};

}  // namespace

std::unique_ptr<JsHost> createWebView2Host() { return std::make_unique<MissingHost>(); }
std::wstring webView2RuntimeVersion() { return L""; }

}  // namespace nem::js

#endif
