// NemScript: WebView2（非表示）を JS エンジンとして持つ ScriptHost の実装。
#include "NemScript/ScriptHost.h"
#include "NemScript/Bootstrap.js.h"   // kBootstrapBindings（nem.* の JS 側。kBootstrap の後に連ねる）

#include "NemCore/Perf.h"

#include <objbase.h>   // CoInitializeEx（WIN32_LEAN_AND_MEAN だと windows.h が ole2.h を含まない）
#include <oaidl.h>     // IDispatch / VARIANT
#include <oleauto.h>   // VariantChangeType / SysAllocStringLen
#include <WebView2.h>
#include <wrl.h>
#include <wrl/event.h>

#include <cwchar>
#include <string>
#include <vector>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::ClassicCom;

namespace nem {

namespace {

const wchar_t* kHiddenClass = L"NemScriptHostWnd";
constexpr DISPID kDispInvoke = 1;

// UI スレッドでメッセージを回しながら done() になるのを待つ。
//   holdKeyboard が真なら、キーのメッセージは取り出さない（キューに残す）。
bool pumpUntil(const std::function<bool()>& done, DWORD timeoutMs, bool holdKeyboard) {
    ULONGLONG t0 = GetTickCount64();
    auto next = [holdKeyboard](MSG& m) {
        if (!holdKeyboard) return PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE) != FALSE;
        return PeekMessageW(&m, nullptr, 0, WM_KEYFIRST - 1, PM_REMOVE) != FALSE ||
               PeekMessageW(&m, nullptr, WM_KEYLAST + 1, 0xFFFFFFFF, PM_REMOVE) != FALSE;
    };
    while (!done()) {
        if (GetTickCount64() - t0 > timeoutMs) return false;
        MSG m;
        while (next(m)) {
            if (m.message == WM_QUIT) { PostQuitMessage(static_cast<int>(m.wParam)); return false; }
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (done()) break;
        // 残した打鍵がキューにある間は「入力がある」で待ちがすぐ返るので、そのときは新しい到着だけを待つ
        MsgWaitForMultipleObjectsEx(0, nullptr, 20, QS_ALLINPUT, holdKeyboard ? 0 : MWMO_INPUTAVAILABLE);
    }
    return true;
}

LRESULT CALLBACK HiddenWndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    return DefWindowProcW(h, msg, w, l);
}

HWND createHiddenWindow() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = HiddenWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kHiddenClass;
    RegisterClassW(&wc); // 2 回目は ERROR_CLASS_ALREADY_EXISTS。構わない
    // 表示しない（ShowWindow を呼ばない）トップレベル窓。WebView2 の親にするだけ。
    return CreateWindowExW(0, kHiddenClass, L"nem-script-host", WS_OVERLAPPED, 0, 0, 1, 1,
                           nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}

// %LOCALAPPDATA%\nem\webview2（exe の隣に作らない）。
std::wstring userDataFolder() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    std::wstring dir = std::wstring(buf) + L"\\nem";
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\webview2";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

double nowMillis() {
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * 1000.0 / static_cast<double>(freq.QuadPart);
}

// JS 側のブートストラップ。文書が作られるたびに最初に走る（nem・ne・console を置く）。
// 同期の戻り値が要るので chrome.webview.hostObjects.sync を使う（js-api.md §3 nem.call）。
const wchar_t* kBootstrap = LR"JS(
(function () {
  var H = chrome.webview.hostObjects.sync.nemhost;
  var cmds = {};
  var nem = {
    message: function (text) { H.invoke("message", String(text), ""); },
    call: function (name, args) {
      if (args === undefined || args === null) args = {};
      if (typeof args !== "object" || Array.isArray(args)) throw new Error(name + ": 引数はオブジェクトで渡す");
      if (Object.prototype.hasOwnProperty.call(cmds, name)) {
        // JS のコマンドは往復せずに呼ぶ。引数は args で包む（js-api.md §3 defineCommand）。
        var a = args.args;
        return cmds[name](a === undefined || a === null ? {} : a);
      }
      var o = JSON.parse(H.invoke("call", String(name), JSON.stringify(args)));
      if (o.error !== undefined) throw new Error(o.error);
      return o.value;
    },
    defineCommand: function (name, fn, doc) {
      cmds[String(name)] = fn;
      H.invoke("define", String(name), typeof doc === "string" ? doc : "JavaScript で定義");
    }
  };
  globalThis.nem = nem;
  globalThis.ne = nem;
  var logger = function () { nem.message(Array.prototype.join.call(arguments, " ")); };
  globalThis.console = { log: logger, error: logger };
  // 登録簿（M-x・nem.call）から JS のコマンドを走らせる入口。結果は表示用の文字列。
  Object.defineProperty(globalThis, "__nemRun", {
    value: function (name) {
      try {
        var r = cmds[name]({});
        if (r === undefined || r === null) return "";
        return typeof r === "string" ? r : (typeof r === "object" ? JSON.stringify(r) : String(r));
      } catch (e) { return "JS error: " + String(e); }
    }
  });
})();
)JS";

// JS → ホストの口。chrome.webview.hostObjects.sync.nemhost.invoke(kind, a, b) -> string
// IDispatch を手で実装する（型ライブラリは持たない）。要確認: 型情報なしで WebView2 が受けるか（実機で確かめる）。
class HostBridge : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IDispatch> {
public:
    explicit HostBridge(ScriptHost* host) : host_(host) {}

    STDMETHODIMP GetTypeInfoCount(UINT* n) override { if (n) *n = 0; return S_OK; }
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo** t) override { if (t) *t = nullptr; return E_NOTIMPL; }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR* names, UINT count, LCID, DISPID* ids) override {
        HRESULT hr = S_OK;
        for (UINT i = 0; i < count; ++i) {
            if (_wcsicmp(names[i], L"invoke") == 0) ids[i] = kDispInvoke;
            else { ids[i] = DISPID_UNKNOWN; hr = DISP_E_UNKNOWNNAME; }
        }
        return hr;
    }
    STDMETHODIMP Invoke(DISPID id, REFIID, LCID, WORD flags, DISPPARAMS* p, VARIANT* res,
                        EXCEPINFO*, UINT*) override {
        if (id != kDispInvoke || !(flags & DISPATCH_METHOD)) return DISP_E_MEMBERNOTFOUND;
        if (!p || p->cArgs != 3) return DISP_E_BADPARAMCOUNT;
        // rgvarg は逆順（最後の引数が先頭）。
        auto arg = [&](UINT i) -> std::wstring {
            VARIANTARG& a = p->rgvarg[p->cArgs - 1 - i];
            VARIANT t; VariantInit(&t);
            std::wstring s;
            if (SUCCEEDED(VariantChangeType(&t, &a, 0, VT_BSTR)) && t.bstrVal) s.assign(t.bstrVal, SysStringLen(t.bstrVal));
            VariantClear(&t);
            return s;
        };
        std::wstring out = host_->onInvoke(arg(0), arg(1), arg(2));
        if (res) {
            res->vt = VT_BSTR;
            res->bstrVal = SysAllocStringLen(out.data(), static_cast<UINT>(out.size()));
        }
        return S_OK;
    }

private:
    ScriptHost* host_;
};

} // namespace

// ---------------------------------------------------------------- ScriptHost

ScriptHost::ScriptHost(CommandRegistry& registry, std::function<void(const std::wstring&)> onMessage)
    : registry_(registry), onMessage_(std::move(onMessage)) {}

ScriptHost::~ScriptHost() {
    if (controller_) controller_->Close();
    webview_.Reset();
    controller_.Reset();
    env_.Reset();
    bridge_.Reset();
    if (ownsWindow_ && hiddenWindow_) DestroyWindow(hiddenWindow_);
    if (comInited_) CoUninitialize();
}

bool ScriptHost::start(HWND parent) {
    // WebView2 は STA が要る。すでに MTA で初期化済み（RPC_E_CHANGED_MODE）なら使えないので失敗にする。
    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (hrCom != S_OK && hrCom != S_FALSE) return false;
    comInited_ = true;

    if (parent) {
        hiddenWindow_ = parent;
    } else {
        hiddenWindow_ = createHiddenWindow();
        ownsWindow_ = true;
    }
    if (!hiddenWindow_) return false;

    bridge_ = Make<HostBridge>(this);
    startMillis_ = nowMillis();

    std::wstring udf = userDataFolder();
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, udf.empty() ? nullptr : udf.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this](HRESULT hrEnv, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(hrEnv) || !env) { failed_ = true; return S_OK; }
                perf::mark("webview2.environment");
                env_ = env;
                HRESULT h = env_->CreateCoreWebView2Controller(
                    hiddenWindow_,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [this](HRESULT hrCtl, ICoreWebView2Controller* ctl) -> HRESULT {
                            if (FAILED(hrCtl) || !ctl) { failed_ = true; return S_OK; }
                            onControllerCreated(ctl);
                            return S_OK;
                        }).Get());
                if (FAILED(h)) failed_ = true;
                return S_OK;
            }).Get());
    if (FAILED(hr)) { failed_ = true; return false; }
    return true;
}

void ScriptHost::onControllerCreated(ICoreWebView2Controller* ctl) {
    perf::mark("webview2.controller");
    controller_ = ctl;
    controller_->put_IsVisible(FALSE);
    if (FAILED(controller_->get_CoreWebView2(&webview_)) || !webview_) { failed_ = true; return; }

    VARIANT v; VariantInit(&v);
    v.vt = VT_DISPATCH;
    v.pdispVal = bridge_.Get();
    if (FAILED(webview_->AddHostObjectToScript(L"nemhost", &v))) { failed_ = true; return; }

    EventRegistrationToken tok{};
    webview_->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                if (!ready_) {
                    initMillis_ = nowMillis() - startMillis_;
                    ready_ = true;
                    perf::mark("webview2.ready");
                }
                return S_OK;
            }).Get(), &tok);

    // 文書が作られるたびに bootstrap が走る。登録が済んでから空の文書へ移る。
    webview_->AddScriptToExecuteOnDocumentCreated(
        kBootstrap,
        Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
            [this](HRESULT hrAdd, LPCWSTR) -> HRESULT {
                if (FAILED(hrAdd)) { failed_ = true; return S_OK; }
                // kBootstrap の後に nem.* の全部（Bootstrap.js.h）を連ねる（置き換えではない）。登録順に走る。
                webview_->AddScriptToExecuteOnDocumentCreated(
                    kBootstrapBindings,
                    Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                        [this](HRESULT hrAdd2, LPCWSTR) -> HRESULT {
                            if (FAILED(hrAdd2)) { failed_ = true; return S_OK; }
                            if (FAILED(webview_->NavigateToString(L"<!doctype html><html><head></head><body></body></html>")))
                                failed_ = true;
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());
}

bool ScriptHost::waitReady(DWORD timeoutMs) {
    if (ready_) return true;
    if (failed_) return false;
    pumpUntil([this] { return ready_ || failed_; }, timeoutMs, holdKeyboard_);
    return ready_;
}

std::wstring ScriptHost::eval(const std::wstring& code) {
    const perf::Span span("js.eval"); // ホスト → V8 → ホストの往復（V8 の中の時間と、待つ間に回すメッセージを含む）
    if (!waitReady()) return jsonQuote(L"JS error: WebView2 を初期化できません（ランタイムが無い・失敗）");
    bool done = false;
    HRESULT resultHr = S_OK;
    std::wstring result;
    HRESULT hr = webview_->ExecuteScript(
        code.c_str(),
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [&](HRESULT errorCode, LPCWSTR json) -> HRESULT {
                resultHr = errorCode;
                if (json) result = json;
                done = true;
                return S_OK;
            }).Get());
    if (FAILED(hr)) return jsonQuote(L"JS error: ExecuteScript を呼べません");
    if (!pumpUntil([&] { return done; }, 30000, holdKeyboard_)) return jsonQuote(L"JS error: 評価が 30 秒で終わりません");
    if (FAILED(resultHr)) {
        wchar_t b[64];
        swprintf(b, 64, L"JS error: HRESULT 0x%08X", static_cast<unsigned>(resultHr));
        return jsonQuote(b);
    }
    return result;
}

std::wstring ScriptHost::evalDisplay(const std::wstring& code) {
    std::wstring script =
        L"(function(){try{var r=(0,eval)(" + jsonQuote(code) + L");"
        L"if(r===undefined)return 'undefined';"
        L"if(typeof r==='string')return r;"
        L"if(typeof r==='object'&&r!==null)return JSON.stringify(r);"
        L"return String(r);}catch(e){return 'JS error: '+String(e);}})()";
    return displayOf(eval(script));
}

// 表示用: JSON 文字列リテラルなら中身、null なら空、それ以外は JSON のまま。
std::wstring ScriptHost::displayOf(const std::wstring& j) {
    if (j.empty() || j == L"null") return L"";
    if (j.front() != L'"' || j.size() < 2 || j.back() != L'"') return j;
    std::wstring out;
    for (size_t i = 1; i + 1 < j.size(); ++i) {
        wchar_t c = j[i];
        if (c != L'\\' || i + 2 >= j.size()) { out.push_back(c); continue; } // 末尾の \ は閉じ引用符の直前なので来ない
        wchar_t n = j[++i];
        switch (n) {
        case L'n': out.push_back(L'\n'); break;
        case L't': out.push_back(L'\t'); break;
        case L'r': out.push_back(L'\r'); break;
        case L'b': out.push_back(L'\b'); break;
        case L'f': out.push_back(L'\f'); break;
        case L'u':
            if (i + 4 < j.size()) {
                out.push_back(static_cast<wchar_t>(std::wcstoul(j.substr(i + 1, 4).c_str(), nullptr, 16)));
                i += 4;
            }
            break;
        default: out.push_back(n); break; // \" \\ \/
        }
    }
    return out;
}

std::wstring ScriptHost::jsonQuote(const std::wstring& s) {
    std::wstring o = L"\"";
    for (wchar_t c : s) {
        switch (c) {
        case L'"': o += L"\\\""; break;
        case L'\\': o += L"\\\\"; break;
        case L'\n': o += L"\\n"; break;
        case L'\r': o += L"\\r"; break;
        case L'\t': o += L"\\t"; break;
        default:
            if (c < 0x20 || c == 0x2028 || c == 0x2029) {
                wchar_t b[8];
                swprintf(b, 8, L"\\u%04x", static_cast<unsigned>(c));
                o += b;
            } else {
                o.push_back(c);
            }
        }
    }
    o.push_back(L'"');
    return o;
}

// JS → ホスト。kind: "message" | "call" | "define"。戻りは JS が受ける文字列。
std::wstring ScriptHost::onInvoke(const std::wstring& kind, const std::wstring& a, const std::wstring& b) {
    const perf::Span span("js.host"); // V8 → ホストの同期の呼び出し（nem.*）をホストで処理する時間
    if (invokeDelegate) { if (auto r = invokeDelegate(kind, a, b)) return *r; } // Bindings（nem.* の受け皿）が先に見る
    if (kind == L"message") {
        if (onMessage_) onMessage_(a);
        return L"";
    }
    if (kind == L"define") {
        defineJsCommand(a, b);
        return L"";
    }
    if (kind == L"call") {
        // 登録簿を名前で呼ぶ。NemCore の Command::run は引数を取らないので b（引数の JSON）は今は使わない。
        const Command* c = registry_.find(a);
        if (!c) return L"{\"error\":" + jsonQuote(a + L" は定義されていません") + L"}";
        if (!c->implemented) return L"{\"error\":" + jsonQuote(L"未実装: " + a) + L"}";
        // 互換の最小 API（optional<wstring>）は const 版。非 const の registry_ からだと Value 版が選ばれるので const 参照を通す
        const CommandRegistry& creg = registry_;
        auto r = creg.call(a);
        return L"{\"value\":" + (r ? jsonQuote(*r) : std::wstring(L"null")) + L"}";
    }
    return L"{\"error\":" + jsonQuote(L"不明な口: " + kind) + L"}";
}

// JS のコマンドを登録簿に載せる（AD-1）。呼ぶと JS 側の __nemRun(name) を走らせ、結果の文字列を返す。
void ScriptHost::defineJsCommand(const std::wstring& name, const std::wstring& doc) {
    registry_.define(name, doc, [this, name]() {
        return displayOf(eval(L"__nemRun(" + jsonQuote(name) + L")"));
    });
}

} // namespace nem
