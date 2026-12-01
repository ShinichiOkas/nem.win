// プレビューの別の窓。バッファごとに 1 つの Win32 の窓に WebView2 を置く（main の src/NemWin/main.cpp のプレビューの窓を載せ替えた物）。
//
// 文書は https://nem-preview.invalid/<バッファのディレクトリ>/__nem_preview__.html として、要求を横取りしてメモリから返す。
// こうすると相対の画像・CSS（../ も）がバッファのディレクトリから解け、見出しへの #リンクは頁の中で移る（features.md §18 の baseURL）。
// この中の名前は外へ出ない（.invalid は解けない名前で、要求はすべてここで答える）。返すファイルは画像と CSS だけ。
//
// 環境変数（試験・撮影。名前は Mac の版と同じ）:
//   NEM_PREVIEW_SNAPSHOT=<path.png>  読み込みのたびに頁の絵を書く。<path.png>.json に頁の中の表の様子を書く
//   NEM_PREVIEW_CLICK=<CSS の選び方>  撮る前に当たった要素を 1 回押す（nem.mac と同じ名前）。.json の scrollY と、
//     cancelled（頁の中で移らず打ち消した移動の先）で確かめる。試験の形ではリンクは外へ開かない
//   NEM_PREVIEW_CLOAK=1  試験の形でない普通の道（置き場・窓の形・前へ出す手順）を通すが、窓は覆って見せず、リンクも開かない
#include "PreviewWindow.h"

#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlwapi.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if NEM_HAVE_WEBVIEW2
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#endif

namespace nem::preview {

#if NEM_HAVE_WEBVIEW2

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

namespace {

constexpr wchar_t kWindowClass[] = L"NemPreview";
constexpr wchar_t kWakeClass[] = L"NemPreviewWake";
constexpr wchar_t kMainClass[] = L"NemFrame";  // Shell の窓（置き場を決めるために位置だけを見る）
constexpr wchar_t kOrigin[] = L"https://nem-preview.invalid/";
constexpr wchar_t kDocName[] = L"__nem_preview__.html";
constexpr UINT WM_NEM_PREVIEWS = WM_APP + 1;
constexpr UINT WM_NEM_PREVIEW_STOP = WM_APP + 2;
constexpr UINT_PTR kShotTimer = 1;

std::wstring envValue(const wchar_t* name) {
  wchar_t buf[2048];
  const DWORD n = GetEnvironmentVariableW(name, buf, ARRAYSIZE(buf));
  return (n > 0 && n < ARRAYSIZE(buf)) ? std::wstring(buf, n) : std::wstring();
}

// JsHost と同じ利用者データのフォルダ・同じ既定の options（ブラウザのプロセスを共有する）
std::wstring userDataFolder() {
  const std::wstring local = envValue(L"LOCALAPPDATA");
  return local.empty() ? std::wstring() : local + L"\\nem\\WebView2-host";
}

std::string toUtf8(const std::wstring& s) {
  if (s.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  std::string r(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), r.data(), n, nullptr, nullptr);
  return r;
}

std::wstring fromUtf8(const std::string& s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring r(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), r.data(), n);
  return r;
}

// ディレクトリ → URL の道（区切りは /。UTF-8 の % 符号）。UNC は __unc__/ を頭に付ける
std::wstring directoryUrl(const std::wstring& dir) {
  std::wstring d = dir;
  std::wstring url = kOrigin;
  if (d.rfind(L"\\\\", 0) == 0) {
    url += L"__unc__/";
    d.erase(0, 2);
  }
  const std::string u8 = toUtf8(d);
  for (unsigned char c : u8) {
    if (c == '\\' || c == '/') url += L'/';
    else if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == ':') url += static_cast<wchar_t>(c);
    else {
      wchar_t hex[4];
      swprintf_s(hex, L"%%%02X", c);
      url += hex;
    }
  }
  if (url.back() != L'/') url += L'/';
  return url;
}

// 上の URL → ファイルの道。この中の名前でなければ空
std::wstring urlToPath(const std::wstring& url) {
  const size_t head = wcslen(kOrigin);
  if (url.compare(0, head, kOrigin) != 0) return {};
  std::wstring rest = url.substr(head);
  rest = rest.substr(0, rest.find_first_of(L"?#"));
  const std::string in = toUtf8(rest);
  std::string out;
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '%' && i + 2 < in.size() && isxdigit(static_cast<unsigned char>(in[i + 1])) &&
        isxdigit(static_cast<unsigned char>(in[i + 2]))) {
      out += static_cast<char>(std::stoi(in.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      out += in[i] == '/' ? '\\' : in[i];
    }
  }
  std::wstring path = fromUtf8(out);
  if (path.rfind(L"__unc__\\", 0) == 0) path = L"\\\\" + path.substr(8);
  return path;
}

const wchar_t* contentTypeOf(const std::wstring& path) {
  static const std::pair<const wchar_t*, const wchar_t*> types[] = {
      {L".png", L"image/png"},   {L".jpg", L"image/jpeg"}, {L".jpeg", L"image/jpeg"},    {L".gif", L"image/gif"},
      {L".svg", L"image/svg+xml"}, {L".webp", L"image/webp"}, {L".bmp", L"image/bmp"},   {L".ico", L"image/x-icon"},
      {L".avif", L"image/avif"}, {L".css", L"text/css"}};
  const wchar_t* ext = PathFindExtensionW(path.c_str());
  for (const auto& t : types)
    if (_wcsicmp(ext, t.first) == 0) return t.second;
  return nullptr;
}

}  // namespace

struct PreviewHost::Impl {
  struct Win {
    Impl* owner = nullptr;
    BufferId buffer;
    HWND hwnd = nullptr;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> web;
    std::wstring html, directory, title, url;
    std::uint64_t showSerial = 0;
    std::uint64_t loads = 0;
    double scrollY = 0;
    bool ready = false;
    bool creating = false;  // 制御を作っている最中（二重に作らない）
    bool closed = false;
  };
  using WinPtr = std::shared_ptr<Win>;

  PreviewOptions options;
  std::thread thread;
  HANDLE started = nullptr;
  std::atomic<HWND> wake{nullptr};

  std::mutex mutex;
  std::vector<view::PreviewView> pending;  // mutex の下
  bool pendingDark = false;                // mutex の下
  bool posted = false;                     // mutex の下

  std::vector<view::PreviewView> last;  // 中核のスレッドだけ（前に渡した物）

  // ---- 窓のスレッドだけ
  std::map<std::uint32_t, WinPtr> windows;
  std::map<std::uint32_t, std::uint64_t> dismissed;  // 利用者が閉じた（中核の写しから消えるまで作り直さない）
  ComPtr<ICoreWebView2Environment> env;
  bool envRequested = false;
  bool dark = false;
  std::wstring shotPath;
  std::wstring shotClick;                // NEM_PREVIEW_CLICK（1 回押したら空にする）
  std::vector<std::wstring> shotCancelled;  // 撮影の時だけ: 打ち消した移動の先
  bool cloaked = false;  // NEM_PREVIEW_CLOAK

  // ---------------------------------------------------------------- 置き場: nem の窓の右隣（8 px あけて）・同じ大きさ
  struct Find {
    HWND found = nullptr;
  };
  static BOOL CALLBACK findMain(HWND h, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    wchar_t cls[64];
    if (GetClassNameW(h, cls, ARRAYSIZE(cls)) && wcscmp(cls, kMainClass) == 0) {
      reinterpret_cast<Find*>(lp)->found = h;
      return FALSE;
    }
    return TRUE;
  }
  // GetWindowRect には見えない縁（大きさを変える余白）が入るので、見えている矩形で置き場を決めて縁の分を戻す
  RECT initialRect() const {
    Find f;
    EnumWindows(findMain, reinterpret_cast<LPARAM>(&f));
    RECT outer{};
    if (!f.found || !GetWindowRect(f.found, &outer)) outer = RECT{80, 80, 80 + 800, 80 + 700};
    if (options.testMode) return RECT{-32000, -32000, -32000 + (outer.right - outer.left), -32000 + (outer.bottom - outer.top)};
    RECT m = outer;
    RECT edge{};  // 見えない縁の幅（左・上・右・下）
    RECT visible{};
    if (f.found && !IsZoomed(f.found) && !IsIconic(f.found) &&
        SUCCEEDED(DwmGetWindowAttribute(f.found, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible))) &&
        visible.right > visible.left && visible.left >= outer.left && visible.right <= outer.right) {
      edge = RECT{visible.left - outer.left, visible.top - outer.top, outer.right - visible.right, outer.bottom - visible.bottom};
      m = visible;
    }
    LONG w = m.right - m.left, h = m.bottom - m.top;
    const LONG gap = f.found ? MulDiv(8, static_cast<int>(GetDpiForWindow(f.found)), 96) : 8;
    LONG x = m.right + gap, y = m.top;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromRect(&m, MONITOR_DEFAULTTONEAREST), &mi)) {
      const RECT& wa = mi.rcWork;
      const LONG space = wa.right - x;
      if (w > space) {
        // 右に入り切らない: 空きが読める幅ならその幅、狭ければ作業領域の右半分（編集の窓の左半分は隠さない）
        const LONG half = (wa.right - wa.left) / 2;
        if (space >= MulDiv(480, static_cast<int>(f.found ? GetDpiForWindow(f.found) : 96), 96)) w = space;
        else {
          w = std::min(w, half);
          x = wa.right - w;
        }
      }
      h = std::min(h, wa.bottom - wa.top);
      y = std::max(wa.top, std::min(y, wa.bottom - h));
      x = std::max(wa.left, x);
    }
    return RECT{x - edge.left, y - edge.top, x + w + edge.right, y + h + edge.bottom};
  }

  // 焦点を移さずに前へ出す（打ち続けられる）
  void raise(Win& w) {
    if (IsIconic(w.hwnd)) ShowWindow(w.hwnd, SW_SHOWNOACTIVATE);
    if (options.testMode) return;
    // nem が前面の時だけほかの窓の上へ出す（外の操作の口や AI から呼ばれた時に、利用者が使っているアプリの上に出さない）
    DWORD front = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &front);
    if (front != GetCurrentProcessId()) return;
    constexpr UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    SetWindowPos(w.hwnd, HWND_TOPMOST, 0, 0, 0, 0, flags);
    SetWindowPos(w.hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, flags);
  }

  void applyTheme(Win& w) {
    BOOL use = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(w.hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &use, sizeof(use));
  }

  // 既定のアプリ・ブラウザで開く。http・https・mailto と、実行されない種類のローカルのファイルだけ。試験の形では何も起こさない
  void openExternally(const std::wstring& uri) {
    if (options.testMode || cloaked) return;
    std::wstring target;
    const std::wstring local = urlToPath(uri);
    if (!local.empty()) {
      const wchar_t* ext = PathFindExtensionW(local.c_str());
      if (!*ext || AssocIsDangerous(ext) || GetFileAttributesW(local.c_str()) == INVALID_FILE_ATTRIBUTES) return;
      target = local;
    } else if (_wcsnicmp(uri.c_str(), L"http://", 7) == 0 || _wcsnicmp(uri.c_str(), L"https://", 8) == 0 ||
               _wcsnicmp(uri.c_str(), L"mailto:", 7) == 0) {
      target = uri;
    } else {
      return;
    }
    ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  }

  // ---------------------------------------------------------------- WebView2
  void requestEnvironment() {
    if (envRequested) return;
    envRequested = true;
    auto envOptions = Make<CoreWebView2EnvironmentOptions>();
    const std::wstring folder = userDataFolder();
    const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, folder.empty() ? nullptr : folder.c_str(), envOptions.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this](HRESULT r, ICoreWebView2Environment* e) -> HRESULT {
              if (FAILED(r) || !e) {
                envRequested = false;
                for (auto& [id, w] : windows) fail(*w, L"WebView2 の環境を作れません", r);
                return S_OK;
              }
              env = e;
              for (auto& [id, w] : windows) createController(w);
              return S_OK;
            })
            .Get());
    if (FAILED(hr)) {
      envRequested = false;
      for (auto& [id, w] : windows) fail(*w, L"WebView2 の環境を作れません", hr);
    }
  }

  void fail(Win& w, const wchar_t* what, HRESULT hr) {
    wchar_t msg[256];
    swprintf_s(msg, L"Preview: %s (0x%08X)", what, static_cast<unsigned>(hr));
    SetWindowTextW(w.hwnd, msg);
    writeShotNote(std::wstring(L"{\"error\":\"") + msg + L"\"}");
  }

  void createController(const WinPtr& w) {
    if (!env || w->controller || w->creating || w->closed) return;
    w->creating = true;
    std::weak_ptr<Win> weak = w;
    const HRESULT hr = env->CreateCoreWebView2Controller(
        w->hwnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                     [this, weak](HRESULT r, ICoreWebView2Controller* c) -> HRESULT {
                       const WinPtr p = weak.lock();
                       if (!p || p->closed) {
                         if (c) c->Close();
                         return S_OK;
                       }
                       p->creating = false;
                       if (FAILED(r) || !c) {
                         fail(*p, L"WebView2 を起こせません", r);
                         return S_OK;
                       }
                       onController(p, c);
                       return S_OK;
                     })
                     .Get());
    if (FAILED(hr)) {
      w->creating = false;
      fail(*w, L"WebView2 を起こせません", hr);
    }
  }

  void onController(const WinPtr& w, ICoreWebView2Controller* c) {
    w->controller = c;
    c->get_CoreWebView2(&w->web);
    if (!w->web) return;
    ComPtr<ICoreWebView2Controller2> c2;
    if (SUCCEEDED(w->controller.As(&c2)) && c2) {
      COREWEBVIEW2_COLOR bg = dark ? COREWEBVIEW2_COLOR{255, 13, 17, 23} : COREWEBVIEW2_COLOR{255, 255, 255, 255};
      c2->put_DefaultBackgroundColor(bg);
    }
    RECT rc{};
    GetClientRect(w->hwnd, &rc);
    c->put_Bounds(rc);
    c->put_IsVisible(TRUE);

    ComPtr<ICoreWebView2Settings> settings;
    w->web->get_Settings(&settings);
    if (settings) {
      settings->put_AreDevToolsEnabled(FALSE);
      settings->put_IsStatusBarEnabled(FALSE);
      settings->put_IsWebMessageEnabled(FALSE);
      settings->put_AreHostObjectsAllowed(FALSE);
      settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    }

    std::weak_ptr<Win> weak = w;
    const std::wstring filter = std::wstring(kOrigin) + L"*";
    w->web->AddWebResourceRequestedFilter(filter.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    w->web->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [this, weak](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* a) -> HRESULT {
              if (const WinPtr p = weak.lock()) answer(*p, a);
              return S_OK;
            })
            .Get(),
        nullptr);

    // リンクはプレビューの中で移らず、既定のブラウザで開く
    w->web->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [this, weak](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
              const WinPtr p = weak.lock();
              if (!p) return S_OK;
              LPWSTR raw = nullptr;
              a->get_Uri(&raw);
              const std::wstring uri = raw ? raw : L"";
              CoTaskMemFree(raw);
              if (uri == p->url || uri.rfind(p->url + L"#", 0) == 0) return S_OK;
              a->put_Cancel(TRUE);
              if (!shotPath.empty()) shotCancelled.push_back(uri);
              BOOL byUser = FALSE;
              a->get_IsUserInitiated(&byUser);
              if (byUser) openExternally(uri);
              return S_OK;
            })
            .Get(),
        nullptr);
    w->web->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT {
              a->put_Handled(TRUE);
              BOOL byUser = FALSE;
              a->get_IsUserInitiated(&byUser);
              LPWSTR raw = nullptr;
              a->get_Uri(&raw);
              if (byUser && raw) openExternally(raw);
              CoTaskMemFree(raw);
              return S_OK;
            })
            .Get(),
        nullptr);

    // 作り直してもスクロールの位置を保つ
    w->web->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this, weak](ICoreWebView2* web, ICoreWebView2NavigationCompletedEventArgs* a) -> HRESULT {
              const WinPtr p = weak.lock();
              if (!p) return S_OK;
              BOOL ok = FALSE;
              a->get_IsSuccess(&ok);
              if (!ok) return S_OK;  // 打ち消したリンクの移動など
              ++p->loads;
              if (p->scrollY > 0) {
                const std::wstring js = L"window.scrollTo(0, " + std::to_wstring(p->scrollY) + L")";
                web->ExecuteScript(js.c_str(), nullptr);
              }
              if (!shotPath.empty()) SetTimer(p->hwnd, kShotTimer, 700, nullptr);
              return S_OK;
            })
            .Get(),
        nullptr);

    w->ready = true;
    navigate(w);
  }

  void answer(Win& w, ICoreWebView2WebResourceRequestedEventArgs* a) {
    ComPtr<ICoreWebView2WebResourceRequest> request;
    a->get_Request(&request);
    if (!request) return;
    LPWSTR raw = nullptr;
    request->get_Uri(&raw);
    const std::wstring uri = raw ? raw : L"";
    CoTaskMemFree(raw);

    ComPtr<IStream> stream;
    std::wstring type;
    if (uri == w.url) {
      const std::string body = toUtf8(w.html);
      stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(body.data()), static_cast<UINT>(body.size())));
      type = L"text/html; charset=utf-8";
    } else {
      const std::wstring path = urlToPath(uri);
      if (const wchar_t* t = contentTypeOf(path)) {
        if (SUCCEEDED(SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, FILE_ATTRIBUTE_NORMAL, FALSE,
                                             nullptr, &stream)))
          type = t;
      }
    }
    ComPtr<ICoreWebView2WebResourceResponse> response;
    const bool found = stream && !type.empty();
    const std::wstring headers = found ? L"Content-Type: " + type + L"\r\nCache-Control: no-store" : std::wstring();
    env->CreateWebResourceResponse(found ? stream.Get() : nullptr, found ? 200 : 404, found ? L"OK" : L"Not Found",
                                   headers.c_str(), &response);
    if (response) a->put_Response(response.Get());
  }

  void navigate(const WinPtr& w) {
    if (!w->ready || !w->web) return;
    w->url = directoryUrl(w->directory) + kDocName;
    w->web->Navigate(w->url.c_str());
  }

  // 位置を保って読み直す（先に window.scrollY を取る）
  void reload(const WinPtr& w) {
    if (!w->ready || !w->web) return;
    if (w->loads == 0) {
      navigate(w);
      return;
    }
    std::weak_ptr<Win> weak = w;
    const HRESULT hr = w->web->ExecuteScript(
        L"window.scrollY", Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                               [this, weak](HRESULT r, LPCWSTR json) -> HRESULT {
                                 const WinPtr p = weak.lock();
                                 if (!p || p->closed) return S_OK;
                                 if (SUCCEEDED(r) && json) {
                                   const double y = _wtof(json);
                                   p->scrollY = y > 0 ? y : 0;
                                 }
                                 navigate(p);
                                 return S_OK;
                               })
                               .Get());
    if (FAILED(hr)) navigate(w);
  }

  // ---------------------------------------------------------------- 検証用の撮影
  void writeShotNote(const std::wstring& json) {
    if (shotPath.empty()) return;
    const std::string u8 = toUtf8(json);
    HANDLE f = CreateFileW((shotPath + L".json").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = 0;
    WriteFile(f, u8.data(), static_cast<DWORD>(u8.size()), &n, nullptr);
    CloseHandle(f);
  }

  void takeShot(const WinPtr& w) {
    if (!w->web) return;
    if (!shotClick.empty()) {  // 先に押して、移った後で撮る
      std::wstring quoted;
      for (const wchar_t c : shotClick) {
        if (c == L'\\' || c == L'\'') quoted += L'\\';
        quoted += c;
      }
      shotClick.clear();
      const std::wstring js = L"document.querySelector('" + quoted + L"').click()";
      w->web->ExecuteScript(js.c_str(), nullptr);
      SetTimer(w->hwnd, kShotTimer, 700, nullptr);
      return;
    }
    static const wchar_t* const probe =
        L"(function(){var t=[].map.call(document.querySelectorAll('table'),function(e){return {rows:e.rows.length,"
        L"cells:[].map.call(e.rows,function(r){return [].map.call(r.cells,function(c){var b=c.getBoundingClientRect();"
        L"return {t:c.innerText,x:Math.round(b.x),w:Math.round(b.width),align:getComputedStyle(c).textAlign,"
        L"bg:getComputedStyle(c).backgroundColor,border:getComputedStyle(c).borderTopWidth};});})};});"
        L"return {tables:t,scrollY:window.scrollY,text:document.body.innerText.length,"
        L"images:[].map.call(document.images,function(i){return i.naturalWidth;})};})()";
    std::weak_ptr<Win> weak = w;
    w->web->ExecuteScript(probe, Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                                     [this, weak](HRESULT r, LPCWSTR json) -> HRESULT {
                                       const WinPtr p = weak.lock();
                                       if (p && SUCCEEDED(r) && json) {
                                         std::wstring cancelled;
                                         for (const std::wstring& u : shotCancelled) cancelled += (cancelled.empty() ? L"\"" : L",\"") + u + L"\"";
                                         writeShotNote(L"{\"loads\":" + std::to_wstring(p->loads) + L",\"cancelled\":[" + cancelled + L"],\"page\":" + json + L"}");
                                       }
                                       return S_OK;
                                     })
                                     .Get());
    ComPtr<IStream> file;
    if (FAILED(SHCreateStreamOnFileEx(shotPath.c_str(), STGM_WRITE | STGM_CREATE | STGM_SHARE_DENY_NONE,
                                      FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &file)))
      return;
    w->web->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, file.Get(),
                           Callback<ICoreWebView2CapturePreviewCompletedHandler>(
                               [file](HRESULT) -> HRESULT {
                                 file->Commit(STGC_DEFAULT);
                                 return S_OK;
                               })
                               .Get());
  }

  // ---------------------------------------------------------------- 窓
  static LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
      SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                        reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
      return DefWindowProcW(hwnd, msg, wp, lp);
    }
    auto* w = reinterpret_cast<Win*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!w) return DefWindowProcW(hwnd, msg, wp, lp);
    Impl& p = *w->owner;
    switch (msg) {
      case WM_ERASEBKGND: {  // 頁が出るまでの地の色は明暗に合わせる
        RECT rc{};
        GetClientRect(hwnd, &rc);
        HBRUSH b = CreateSolidBrush(p.dark ? RGB(13, 17, 23) : RGB(255, 255, 255));
        FillRect(reinterpret_cast<HDC>(wp), &rc, b);
        DeleteObject(b);
        return 1;
      }
      case WM_DPICHANGED: {
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
      }
      case WM_SIZE:
        if (w->controller && wp != SIZE_MINIMIZED) {
          RECT rc{};
          GetClientRect(hwnd, &rc);
          w->controller->put_Bounds(rc);
        }
        return 0;
      case WM_MOVE:
        if (w->controller) w->controller->NotifyParentWindowPositionChanged();
        return 0;
      case WM_SETFOCUS:
        if (w->controller) w->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return 0;
      case WM_MOUSEACTIVATE:
        if (p.options.testMode) return MA_NOACTIVATE;
        break;
      case WM_TIMER:
        if (wp == kShotTimer) {
          KillTimer(hwnd, kShotTimer);
          auto it = p.windows.find(w->buffer.v);
          if (it != p.windows.end()) p.takeShot(it->second);
          return 0;
        }
        break;
      case WM_CLOSE: {
        // 利用者が閉じた: 追従をやめる
        const BufferId id = w->buffer;
        p.dismissed[id.v] = w->showSerial;
        p.destroy(id.v);
        if (p.options.closedByUser) p.options.closedByUser(id);
        return 0;
      }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

  void destroy(std::uint32_t id) {
    auto it = windows.find(id);
    if (it == windows.end()) return;
    const WinPtr w = it->second;
    windows.erase(it);
    w->closed = true;
    w->ready = false;
    if (w->controller) w->controller->Close();
    w->web.Reset();
    w->controller.Reset();
    SetWindowLongPtrW(w->hwnd, GWLP_USERDATA, 0);
    DestroyWindow(w->hwnd);
  }

  void apply() {
    std::vector<view::PreviewView> next;
    bool nextDark = false;
    {
      std::lock_guard<std::mutex> lock(mutex);
      next = pending;
      nextDark = pendingDark;
      posted = false;
    }
    const bool themeChanged = nextDark != dark;
    dark = nextDark;

    // 写しから消えた窓（バッファを閉じた）は閉じる
    std::vector<std::uint32_t> gone;
    for (const auto& [id, w] : windows)
      if (std::none_of(next.begin(), next.end(), [id = id](const view::PreviewView& v) { return v.buffer.v == id; }))
        gone.push_back(id);
    for (std::uint32_t id : gone) destroy(id);
    std::erase_if(dismissed, [&](const auto& d) {
      return std::none_of(next.begin(), next.end(), [&](const view::PreviewView& v) { return v.buffer.v == d.first; });
    });

    for (const view::PreviewView& v : next) {
      if (auto d = dismissed.find(v.buffer.v); d != dismissed.end()) {
        if (d->second == v.showSerial) continue;
        dismissed.erase(d);
      }
      auto it = windows.find(v.buffer.v);
      if (it == windows.end()) {
        auto w = std::make_shared<Win>();
        w->owner = this;
        w->buffer = v.buffer;
        w->html = v.html;
        w->directory = v.baseDirectory;
        w->title = v.title;
        w->showSerial = v.showSerial;
        const RECT r = initialRect();
        const DWORD ex = options.testMode ? (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)
                                          : (cloaked ? WS_EX_TOOLWINDOW : 0);  // 覆う試験ではタスクバーにも出さない
        w->hwnd = CreateWindowExW(ex, kWindowClass, v.title.c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top,
                                  r.right - r.left, r.bottom - r.top, nullptr, nullptr, GetModuleHandleW(nullptr), w.get());
        if (!w->hwnd) continue;
        applyTheme(*w);
        if (cloaked) {
          BOOL on = TRUE;
          DwmSetWindowAttribute(w->hwnd, DWMWA_CLOAK, &on, sizeof(on));
        }
        windows[v.buffer.v] = w;
        ShowWindow(w->hwnd, SW_SHOWNOACTIVATE);
        raise(*w);
        if (env) createController(w);
        else requestEnvironment();
        continue;
      }
      const WinPtr w = it->second;
      if (themeChanged) applyTheme(*w);
      if (w->title != v.title) {
        w->title = v.title;
        SetWindowTextW(w->hwnd, v.title.c_str());
      }
      if (w->showSerial != v.showSerial) {
        w->showSerial = v.showSerial;
        raise(*w);
        if (!env) requestEnvironment();
        else if (!w->controller) createController(w);
      }
      if (w->html != v.html || w->directory != v.baseDirectory) {
        w->html = v.html;
        w->directory = v.baseDirectory;
        reload(w);
      }
    }
  }

  static LRESULT CALLBACK wakeProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* p = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (p && msg == WM_NEM_PREVIEWS) {
      p->apply();
      return 0;
    }
    if (p && msg == WM_NEM_PREVIEW_STOP) {
      PostQuitMessage(0);
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

  void run() {
    SetThreadDescription(GetCurrentThread(), L"nem-preview");
    const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = kWindowClass;
    RegisterClassExW(&wc);
    WNDCLASSEXW ww{sizeof(ww)};
    ww.lpfnWndProc = wakeProc;
    ww.hInstance = instance;
    ww.lpszClassName = kWakeClass;
    RegisterClassExW(&ww);
    const HWND h = CreateWindowExW(0, kWakeClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
    if (h) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    wake = h;
    SetEvent(started);
    MSG m{};
    while (h && GetMessageW(&m, nullptr, 0, 0) > 0) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
    while (!windows.empty()) destroy(windows.begin()->first);
    env.Reset();
    wake = nullptr;
    if (h) DestroyWindow(h);
    if (SUCCEEDED(co)) CoUninitialize();
  }

  void ensureThread() {
    if (thread.joinable()) return;
    started = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread = std::thread([this] { run(); });
    WaitForSingleObject(started, 10000);
  }
};

PreviewHost::PreviewHost(PreviewOptions options) : impl_(std::make_unique<Impl>()) {
  impl_->options = std::move(options);
  impl_->shotPath = envValue(L"NEM_PREVIEW_SNAPSHOT");
  impl_->shotClick = envValue(L"NEM_PREVIEW_CLICK");
  impl_->cloaked = envValue(L"NEM_PREVIEW_CLOAK") == L"1";
  if (impl_->cloaked) impl_->options.testMode = false;  // 普通の道を通す（窓は覆う）
}

PreviewHost::~PreviewHost() { stop(); }

void PreviewHost::publish(view::SnapshotPtr s) {
  if (!s) return;
  Impl& p = *impl_;
  const auto same = [](const view::PreviewView& a, const view::PreviewView& b) {
    return a.buffer.v == b.buffer.v && a.showSerial == b.showSerial && a.title == b.title &&
           a.baseDirectory == b.baseDirectory && a.html == b.html;
  };
  if (std::equal(p.last.begin(), p.last.end(), s->previews.begin(), s->previews.end(), same)) return;
  p.last = s->previews;
  p.ensureThread();
  const HWND wake = p.wake.load();
  if (!wake) return;
  bool post = false;
  {
    std::lock_guard<std::mutex> lock(p.mutex);
    p.pending = s->previews;
    p.pendingDark = s->dark;
    if (!p.posted) post = p.posted = true;
  }
  if (post) PostMessageW(wake, WM_NEM_PREVIEWS, 0, 0);
}

void PreviewHost::stop() {
  Impl& p = *impl_;
  if (!p.thread.joinable()) return;
  if (const HWND wake = p.wake.load()) PostMessageW(wake, WM_NEM_PREVIEW_STOP, 0, 0);
  p.thread.join();
  if (p.started) CloseHandle(p.started);
  p.started = nullptr;
}

#else  // WebView2 SDK が無いビルド（JsHost も動かないので、ここに来るのは JS 無しの時だけ）

struct PreviewHost::Impl {};
PreviewHost::PreviewHost(PreviewOptions) : impl_(std::make_unique<Impl>()) {}
PreviewHost::~PreviewHost() = default;
void PreviewHost::publish(view::SnapshotPtr) {}
void PreviewHost::stop() {}

#endif

}  // namespace nem::preview
