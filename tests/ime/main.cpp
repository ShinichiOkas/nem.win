// IME（TSF）の検証用の台座 nem-ime-harness（出荷しない。build.ps1 -Target nem-ime-harness）。
// 本物の nem の Ime 層（src/shell/ShellIme.cpp。変更しない）を、画面の外の隠れた窓につなぎ、同じスレッドのもう 1 つの TSF クライアントを
// 「偽の TIP」として、TSF の本物の合成（ITfContextComposition::StartComposition・ITfRange::SetText・EndComposition・
// ITfInsertAtSelection・ITfContextView::GetTextExt）を起こす。TSF の本体（msctf.dll）がテキストストア（ITextStoreACP2）へ
// RequestLock・OnLockGranted・GetText・SetText・InsertTextAtSelection・GetTextExt を呼ぶので、本物の IME が来たときの経路と同じ道を通る。
// 実入力の注入（SendInput など）は使わない。利用者の入力方式（IME の状態・既定の入力言語）は変えない（--real も KeyDown を呼ぶだけ）。
//
//   nem-ime-harness.exe            偽の TIP の確かめ（既定。regress.ps1 から）
//   nem-ime-harness.exe --real     本物の IME へ ITfKeystrokeMgr 経由で "nihongo" を渡す（スレッドに日本語の IME が有効なときだけ意味がある。
//                                  成否は判定せず、記録を出す。前後で入力の状態が変わっていないことは判定する）
#include <windows.h>

#include <msctf.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <fcntl.h>
#include <io.h>

#include <cstdarg>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../../src/shell/ShellIme.h"

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

namespace {

int failures = 0;
std::vector<std::wstring> events;  // 中核へ出た知らせ（commit:…・composition:…）の順
RECT caretBox{300, 400, 310, 420};  // 候補窓を出す所（窓の caretRect の答え）

// UTF-8 で標準出力へ（wprintf の _O_U8TEXT は、出力を取り込む起こし方で落ちる）
void out(const wchar_t* fmt, ...) {
  wchar_t w[4096];
  va_list ap;
  va_start(ap, fmt);
  _vsnwprintf_s(w, _TRUNCATE, fmt, ap);
  va_end(ap);
  char u8[16384];
  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, u8, sizeof(u8), nullptr, nullptr);
  if (n > 1) fwrite(u8, 1, static_cast<size_t>(n - 1), stdout);
  fflush(stdout);
}
void check(bool ok, const wchar_t* what) {
  if (!ok) ++failures;
  out(L"%s %s\n", ok ? L"PASS" : L"FAIL", what);
}

void pump(int ms) {
  const DWORD until = GetTickCount() + ms;
  while (GetTickCount() < until) {
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
    Sleep(5);
  }
}

class CompSink final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ITfCompositionSink> {
 public:
  IFACEMETHODIMP OnCompositionTerminated(TfEditCookie, ITfComposition*) override { return S_OK; }
};

class EditSession final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ITfEditSession> {
 public:
  explicit EditSession(std::function<HRESULT(TfEditCookie)> f) : f_(std::move(f)) {}
  IFACEMETHODIMP DoEditSession(TfEditCookie ec) override { return f_(ec); }

 private:
  std::function<HRESULT(TfEditCookie)> f_;
};

// 偽の TIP の編集の作法（同期・読み書き）
HRESULT edit(ITfContext* ctx, TfClientId cid, std::function<HRESULT(TfEditCookie)> f, DWORD flags = TF_ES_SYNC | TF_ES_READWRITE) {
  auto s = Make<EditSession>(std::move(f));
  HRESULT inner = E_FAIL;
  const HRESULT hr = ctx->RequestEditSession(cid, s.Get(), flags, &inner);
  return FAILED(hr) ? hr : inner;
}

std::wstring join(const std::vector<std::wstring>& v) {
  std::wstring s;
  for (const auto& e : v) s += (s.empty() ? L"" : L" | ") + e;
  return s;
}

bool has(const std::wstring& e) {
  for (const auto& x : events)
    if (x == e) return true;
  return false;
}

// スレッドの入力の状態（利用者の入力方式が変わっていないことの番人）
std::wstring inputState() {
  wchar_t b[256];
  const HKL hkl = GetKeyboardLayout(0);
  const HWND fg = GetForegroundWindow();
  DWORD pid = 0;
  const DWORD tid = fg ? GetWindowThreadProcessId(fg, &pid) : 0;
  const HKL fgHkl = tid ? GetKeyboardLayout(tid) : nullptr;
  UINT n = GetKeyboardLayoutList(0, nullptr);
  std::vector<HKL> list(n);
  GetKeyboardLayoutList(n, list.data());
  std::wstring all;
  for (HKL h : list) {
    swprintf_s(b, L"%p,", static_cast<void*>(h));
    all += b;
  }
  swprintf_s(b, L"thread=%p fg=%p list=", static_cast<void*>(hkl), static_cast<void*>(fgHkl));
  return std::wstring(b) + all;
}

// IME の開閉・変換モード・文モードの区画（スレッドの区画と、利用者の入力方式に当たるグローバルの区画）の値。--real が操作する区画を含む。
// 前後で変わっていないこと（利用者の IME の状態を変えていないこと）の番人。値は「型:値」（未設定は vt0）
struct CompartmentSpec {
  const wchar_t* name;
  const GUID* guid;
};
const CompartmentSpec kCompartments[] = {
    {L"OPENCLOSE", &GUID_COMPARTMENT_KEYBOARD_OPENCLOSE},
    {L"CONVERSION", &GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION},
    {L"SENTENCE", &GUID_COMPARTMENT_KEYBOARD_INPUTMODE_SENTENCE},
};

std::wstring readCompartment(ITfCompartmentMgr* mgr, const GUID& g) {
  if (!mgr) return L"no-mgr";
  ComPtr<ITfCompartment> c;
  if (FAILED(mgr->GetCompartment(g, &c)) || !c) return L"no-compartment";
  VARIANT v;
  VariantInit(&v);
  const HRESULT hr = c->GetValue(&v);
  wchar_t b[64];
  if (FAILED(hr)) swprintf_s(b, L"hr%08x", static_cast<unsigned>(hr));
  else if (v.vt == VT_I4) swprintf_s(b, L"i4:%ld", v.lVal);
  else swprintf_s(b, L"vt%d", static_cast<int>(v.vt));
  VariantClear(&v);
  return b;
}

std::wstring compartmentState() {
  ComPtr<ITfThreadMgr> tm;
  if (FAILED(CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tm))) || !tm) return L"compartments: no-threadmgr";
  ComPtr<ITfCompartmentMgr> thread, global;
  tm.As(&thread);
  tm->GetGlobalCompartment(&global);
  std::wstring s;
  for (const auto& c : kCompartments) {
    s += std::wstring(L"thread-") + c.name + L"=" + readCompartment(thread.Get(), *c.guid) + L" ";
    s += std::wstring(L"global-") + c.name + L"=" + readCompartment(global.Get(), *c.guid) + L" ";
  }
  return s;
}
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

}  // namespace

int wmain(int argc, wchar_t** argv) {
  const bool real = argc > 1 && std::wstring(argv[1]) == L"--real";
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 2;

  WNDCLASSEXW wc{sizeof(wc)};
  wc.lpfnWndProc = proc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = L"NemImeHarness";
  RegisterClassExW(&wc);
  // 画面の外・前面を取らない・タスクバーに出ない
  HWND hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"nem-ime-harness", WS_OVERLAPPEDWINDOW, -32000, -32000,
                              400, 300, nullptr, nullptr, wc.hInstance, nullptr);
  if (!hwnd) return 2;
  ShowWindow(hwnd, SW_SHOWNOACTIVATE);
  const std::wstring before = inputState();
  const std::wstring compBefore = compartmentState();   // ime.start より前（--real が区画を触る前）の値

  nem::shell::Ime ime;
  nem::shell::Ime::Callbacks cb;
  cb.commit = [](const std::wstring& t) { events.push_back(L"commit:" + t); };
  cb.composition = [](const std::wstring& t, int caret, int ts, int te) {
    events.push_back(L"composition:" + t + L":" + std::to_wstring(caret) + L":" + std::to_wstring(ts) + L"-" + std::to_wstring(te));
  };
  cb.caretRect = []() { return caretBox; };
  cb.window = [hwnd]() { return hwnd; };
  const bool started = ime.start(std::move(cb));
  check(started, L"Ime::start（TSF の立ち上げ・文書・文脈・キー供給の停止）");
  ime.attach(hwnd);
  ime.focus();
  check(ime.feedDisabled(), L"システムの打鍵の供給を止められた（DisableSystemKeystrokeFeed）");

  // ---- 偽の TIP: 同じスレッドのスレッド管理者（スレッドごとに 1 つ）から、nem の文書の文脈を取る
  ComPtr<ITfThreadMgr> tm;
  CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tm));
  TfClientId tipId = TF_CLIENTID_NULL;
  if (tm) tm->Activate(&tipId);
  ComPtr<ITfContext> ctx;
  if (tm) {
    ComPtr<IEnumTfDocumentMgrs> en;
    if (SUCCEEDED(tm->EnumDocumentMgrs(&en))) {
      ComPtr<ITfDocumentMgr> dm;
      ULONG got = 0;
      while (!ctx && en->Next(1, dm.ReleaseAndGetAddressOf(), &got) == S_OK && got == 1) dm->GetTop(&ctx);
    }
  }
  check(static_cast<bool>(ctx), L"偽の TIP が nem の文書の文脈（ITfContext）を取れた");
  if (!ctx) {
    out(L"harness: 文脈が取れないので続けられない\n");
    return 1;
  }
  ComPtr<ITfComposition> comp;
  ComPtr<ITfContextComposition> cc;
  ctx.As(&cc);
  ComPtr<ITfInsertAtSelection> ias;
  ctx.As(&ias);

  auto startComposition = [&](const wchar_t* text) -> HRESULT {
    return edit(ctx.Get(), tipId, [&](TfEditCookie ec) -> HRESULT {
      ComPtr<ITfRange> at;
      HRESULT hr = ias->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &at);
      if (FAILED(hr)) { out(L"  InsertTextAtSelection(QUERYONLY) hr=%08x\n", static_cast<unsigned>(hr)); return hr; }
      ComPtr<ITfCompositionSink> csink = Make<CompSink>();
      hr = cc->StartComposition(ec, at.Get(), csink.Get(), &comp);
      if (FAILED(hr) || !comp) { out(L"  StartComposition hr=%08x\n", static_cast<unsigned>(hr)); return FAILED(hr) ? hr : E_FAIL; }
      ComPtr<ITfRange> r;
      comp->GetRange(&r);
      hr = r->SetText(ec, 0, text, static_cast<LONG>(wcslen(text)));
      if (FAILED(hr)) return hr;
      ComPtr<ITfRange> end;
      r->Clone(&end);
      end->Collapse(ec, TF_ANCHOR_END);
      TF_SELECTION sel{};
      sel.range = end.Get();
      sel.style.ase = TF_AE_END;
      return ctx->SetSelection(ec, 1, &sel);
    });
  };
  auto setComposition = [&](const wchar_t* text) -> HRESULT {
    if (!comp) return E_FAIL;
    return edit(ctx.Get(), tipId, [&](TfEditCookie ec) -> HRESULT {
      ComPtr<ITfRange> r;
      comp->GetRange(&r);
      HRESULT hr = r->SetText(ec, 0, text, static_cast<LONG>(wcslen(text)));
      if (FAILED(hr)) return hr;
      ComPtr<ITfRange> end;
      r->Clone(&end);
      end->Collapse(ec, TF_ANCHOR_END);
      TF_SELECTION sel{};
      sel.range = end.Get();
      sel.style.ase = TF_AE_END;
      return ctx->SetSelection(ec, 1, &sel);
    });
  };
  auto endComposition = [&]() -> HRESULT {
    if (!comp) return E_FAIL;
    const HRESULT hr = edit(ctx.Get(), tipId, [&](TfEditCookie ec) -> HRESULT { return comp->EndComposition(ec); });
    comp.Reset();
    return hr;
  };

  // ---- 1. 開始（か）→ 更新（かん）→ 変換（漢）→ 確定
  events.clear();
  HRESULT hr = startComposition(L"か");
  out(L"  startComposition hr=%08x\n", static_cast<unsigned>(hr));
  pump(50);
  check(SUCCEEDED(hr), L"合成の開始（StartComposition・SetText「か」）が TSF を通る");
  check(ime.composing(), L"Ime::composing() が真（OnStartComposition が届いた）");
  check(has(L"composition:か:1:0-0"), L"未確定の通知「か」（キャレット 1）が中核の側へ出る");
  hr = setComposition(L"かん");
  pump(50);
  check(SUCCEEDED(hr) && has(L"composition:かん:2:0-0"), L"未確定の更新「かん」");
  hr = setComposition(L"漢");
  pump(50);
  check(SUCCEEDED(hr) && has(L"composition:漢:1:0-0"), L"変換して「漢」に替わる");
  events.clear();
  hr = endComposition();
  pump(50);
  check(SUCCEEDED(hr), L"合成の終わり（EndComposition）が TSF を通る");
  check(!ime.composing(), L"Ime::composing() が偽（OnEndComposition が届いた）");
  check(has(L"commit:漢"), L"確定「漢」が commit の知らせで 1 回出る");
  int commits = 0;
  for (const auto& e : events)
    if (e.rfind(L"commit:", 0) == 0) ++commits;
  check(commits == 1, L"確定の知らせは 1 回だけ（二重に出ない）");
  check(has(L"composition::0:0-0"), L"確定のあと未確定が空になる知らせが出る");
  out(L"  記録: %s\n", join(events).c_str());

  // ---- 2. 候補窓の位置: 合成の最中に TIP が ITfContextView::GetTextExt を呼ぶと、テキストストアの GetTextExt（窓の caretRect）に着く
  events.clear();
  startComposition(L"にほんご");
  pump(50);
  RECT got{};
  BOOL clipped = FALSE;
  hr = edit(ctx.Get(), tipId, [&](TfEditCookie ec) -> HRESULT {
    ComPtr<ITfContextView> view;
    HRESULT h2 = ctx->GetActiveView(&view);
    if (FAILED(h2) || !view) return FAILED(h2) ? h2 : E_FAIL;
    ComPtr<ITfRange> r;
    if (!comp) return E_FAIL;
    comp->GetRange(&r);
    return view->GetTextExt(ec, r.Get(), &got, &clipped);
  });
  check(SUCCEEDED(hr), L"候補窓の位置の問い（ITfContextView::GetTextExt）が TSF を通る");
  check(got.left == caretBox.left && got.top == caretBox.top && got.right == caretBox.right && got.bottom == caretBox.bottom,
        L"GetTextExt の答えが窓の caretRect（候補窓を出す所）と一致");
  RECT screen{};
  hr = edit(ctx.Get(), tipId, [&](TfEditCookie) -> HRESULT {
    ComPtr<ITfContextView> view;
    HRESULT h2 = ctx->GetActiveView(&view);
    if (FAILED(h2) || !view) return FAILED(h2) ? h2 : E_FAIL;
    return view->GetScreenExt(&screen);
  });
  RECT win{};
  GetWindowRect(hwnd, &win);
  RECT client{};
  GetClientRect(hwnd, &client);
  POINT tl{0, 0};
  ClientToScreen(hwnd, &tl);
  check(SUCCEEDED(hr) && screen.left == tl.x && screen.top == tl.y && (screen.right - screen.left) == (client.right - client.left),
        L"GetScreenExt が窓のクライアント領域の画面の座標と一致");
  // 移動後の layoutChanged（OnLayoutChange）で落ちない
  caretBox = RECT{500, 600, 510, 620};
  ime.layoutChanged();
  pump(30);
  hr = edit(ctx.Get(), tipId, [&](TfEditCookie ec) -> HRESULT {
    ComPtr<ITfContextView> view;
    ctx->GetActiveView(&view);
    ComPtr<ITfRange> r;
    if (!comp) return E_FAIL;
    comp->GetRange(&r);
    return view->GetTextExt(ec, r.Get(), &got, &clipped);
  });
  check(SUCCEEDED(hr) && got.left == 500 && got.top == 600, L"layoutChanged の後は新しい caretRect を返す");

  // ---- 3. マウスで場所が移る時など: Ime::commitComposition（TerminateComposition）で未確定をそのまま確定する
  events.clear();
  setComposition(L"にほんご");
  pump(30);
  ime.commitComposition();
  pump(80);
  check(has(L"commit:にほんご"), L"commitComposition: 未確定「にほんご」が確定として出る");
  check(!ime.composing(), L"commitComposition の後は合成が終わっている");
  comp.Reset();

  // ---- 4. 取り消し: 文字を空にして終わらせる（Esc）。確定は出ない
  events.clear();
  const HRESULT h1 = startComposition(L"あ");
  pump(30);
  check(SUCCEEDED(h1) && has(L"composition:あ:1:0-0"), L"取り消しの前に「あ」が未確定として出る");
  const HRESULT h2 = setComposition(L"");
  const HRESULT h3 = endComposition();
  pump(50);
  check(SUCCEEDED(h2) && SUCCEEDED(h3), L"文字を空にして合成を終える編集が TSF を通る");
  bool anyCommit = false;
  for (const auto& e : events)
    if (e.rfind(L"commit:", 0) == 0) anyCommit = true;
  check(!anyCommit, L"取り消し（空にして終わり）は確定を出さない");
  check(!ime.composing(), L"取り消しのあと合成が終わっている");

  // ---- 5. 合成なしの直接の挿入（IME が確定だけ送る形・絵文字パネルなど）
  events.clear();
  hr = edit(ctx.Get(), tipId, [&](TfEditCookie ec) -> HRESULT {
    ComPtr<ITfRange> r;
    return ias->InsertTextAtSelection(ec, 0, L"ABC", 3, &r);
  });
  pump(50);
  check(SUCCEEDED(hr) && has(L"commit:ABC"), L"合成なしの直接の挿入（InsertTextAtSelection）が確定として出る");

  // ---- 6. 全角の字・結合文字・サロゲートペア（UTF-16 の列がそのまま出る）
  events.clear();
  hr = edit(ctx.Get(), tipId, [&](TfEditCookie ec) -> HRESULT {
    ComPtr<ITfRange> r;
    return ias->InsertTextAtSelection(ec, 0, L"\xD842\xDFB7野家が\x3099", 6, &r);   // 𠮷野家 + 結合の濁点
  });
  pump(50);
  check(SUCCEEDED(hr) && has(L"commit:\xD842\xDFB7野家が\x3099"), L"サロゲートペア（𠮷）・結合文字が欠けずに確定として出る");

  // ---- 7. 本物の IME（--real）: スレッドに日本語の IME が有効なときだけ。ITfKeystrokeMgr へ直接渡す（SendInput ではない）
  if (real) {
    // --real が書き換えるスレッドの区画（OPENCLOSE・CONVERSION）の元の値。終わりに必ず戻す（戻したことは最後の番人が区画の前後比較で確かめる）
    struct Saved {
      const GUID* guid;
      bool had;
      long value;
    };
    std::vector<Saved> savedComps;
    ComPtr<ITfCompartmentMgr> restoreMgr;
    // このプロセスだけに日本語の IME（Microsoft IME）を有効にする（TF_IPPMF_FORPROCESS。ほかのプロセス・利用者の入力方式は変えない。
    // 前後の入力の状態は最後の番人が見る）。成り立たなければ、理由を記録して打鍵は食べられないまま進む
    ComPtr<ITfInputProcessorProfileMgr> ppm;
    HRESULT ph = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ppm));
    out(L"  --real: InputProcessorProfileMgr hr=%08x\n", static_cast<unsigned>(ph));
    bool activated = false;
    if (ppm) {
      ComPtr<IEnumTfInputProcessorProfiles> en;
      if (SUCCEEDED(ppm->EnumProfiles(0x0411, &en)) && en) {
        TF_INPUTPROCESSORPROFILE prof{};
        ULONG n = 0;
        while (!activated && en->Next(1, &prof, &n) == S_OK && n == 1) {
          out(L"  --real: 日本語のプロファイル type=%lu enabled=%lu\n", prof.dwProfileType, static_cast<unsigned long>(prof.dwFlags & TF_IPP_FLAG_ENABLED));
          if (prof.dwProfileType != TF_PROFILETYPE_INPUTPROCESSOR || !(prof.dwFlags & TF_IPP_FLAG_ENABLED)) continue;
          const HRESULT ah = ppm->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, prof.langid, prof.clsid, prof.guidProfile, prof.hklSubstitute,
                                                  TF_IPPMF_FORPROCESS | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);
          out(L"  --real: ActivateProfile(FORPROCESS) hr=%08x\n", static_cast<unsigned>(ah));
          activated = SUCCEEDED(ah);
        }
      }
    }
    pump(300);
    if (activated && tm) {
      // IME を開き（OPENCLOSE=1）、ひらがな・全角（CONVERSION=NATIVE|FULLSHAPE）にする。スレッドの区画だけ（このプロセスの外へは効かない）
      ComPtr<ITfCompartmentMgr> cmgr;
      tm.As(&cmgr);
      restoreMgr = cmgr;
      auto setComp = [&](REFGUID g, long v, const wchar_t* name) {
        ComPtr<ITfCompartment> c;
        if (!cmgr || FAILED(cmgr->GetCompartment(g, &c))) return;
        VARIANT cur;
        VariantInit(&cur);
        c->GetValue(&cur);
        savedComps.push_back({&g, cur.vt == VT_I4, cur.vt == VT_I4 ? cur.lVal : 0});
        VARIANT nv;
        VariantInit(&nv);
        nv.vt = VT_I4;
        nv.lVal = v;
        const HRESULT sh = c->SetValue(tipId, &nv);
        out(L"  --real: 区画 %s %ld -> %ld hr=%08x\n", name, cur.vt == VT_I4 ? cur.lVal : -1, v, static_cast<unsigned>(sh));
      };
      setComp(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, 1, L"OPENCLOSE");
      setComp(GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION, 0x9, L"CONVERSION");
      pump(300);
      pump(1500);
      TF_INPUTPROCESSORPROFILE ap{};
      const HRESULT gh = ppm->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &ap);
      out(L"  --real: GetActiveProfile hr=%08x lang=%04x type=%lu clsid-data1=%08lx\n", static_cast<unsigned>(gh), ap.langid, ap.dwProfileType, ap.clsid.Data1);
      // 前面のキーボード TIP（TSF の側の前面。窓を前面にしない限り、このスレッドの TIP は前面でないので打鍵を食べない見込み）
      ComPtr<ITfKeystrokeMgr> kmgr;
      tm.As(&kmgr);
      if (kmgr) {
        CLSID fg{};
        const HRESULT gh2 = kmgr->GetForeground(&fg);
        out(L"  --real: GetForeground hr=%08x clsid-data1=%08lx\n", static_cast<unsigned>(gh2), fg.Data1);
        pump(300);
      }
      ComPtr<ITfDocumentMgr> fdm;
      tm->GetFocus(&fdm);
      out(L"  --real: スレッドの焦点の文書 %s\n", fdm ? L"あり" : L"なし（前面でないスレッドには TSF が焦点を渡さない）");
    }
    events.clear();
    const wchar_t* keys = L"NIHONGO";
    int eaten = 0;
    for (const wchar_t* k = keys; *k; ++k) {
      const UINT vk = *k;
      const LPARAM down = 1 | (MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16);
      if (ime.keyDown(vk, down)) ++eaten;
      ime.keyUp(vk, down | (1u << 30) | (1u << 31));
      pump(40);
    }
    out(L"  --real: 食べられた打鍵 %d/7・記録: %s\n", eaten, join(events).c_str());
    if (ime.composing()) {
      const LPARAM down = 1 | (MapVirtualKeyW(VK_RETURN, MAPVK_VK_TO_VSC) << 16);
      ime.keyDown(VK_RETURN, down);
      ime.keyUp(VK_RETURN, down | (1u << 30) | (1u << 31));
      pump(150);
      out(L"  --real: Enter 後の記録: %s\n", join(events).c_str());
    }
    // 書き換えた区画を元へ戻す（元が未設定だった区画は ClearCompartment。戻せたかは最後の番人が前後の値で確かめる）
    for (const auto& sv : savedComps) {
      if (!restoreMgr) break;
      HRESULT rh = S_OK;
      if (sv.had) {
        ComPtr<ITfCompartment> rc;
        rh = restoreMgr->GetCompartment(*sv.guid, &rc);
        if (SUCCEEDED(rh) && rc) {
          VARIANT nv;
          VariantInit(&nv);
          nv.vt = VT_I4;
          nv.lVal = sv.value;
          rh = rc->SetValue(tipId, &nv);
        }
      } else {
        rh = restoreMgr->ClearCompartment(tipId, *sv.guid);
      }
      out(L"  --real: 区画を元へ戻す hr=%08x\n", static_cast<unsigned>(rh));
    }
    restoreMgr.Reset();
  }

  comp.Reset();
  cc.Reset();
  ias.Reset();
  ctx.Reset();
  ime.stop();
  if (tm) tm->Deactivate();
  tm.Reset();
  const std::wstring after = inputState();
  check(before == after, L"番人: 前後で入力の状態（スレッドの入力言語・前面の窓の入力言語・入力言語の一覧）が変わっていない");
  const std::wstring compAfter = compartmentState();
  if (compBefore != compAfter) out(L"  区画 前: %s\n  区画 後: %s\n", compBefore.c_str(), compAfter.c_str());
  check(compBefore == compAfter, L"番人: 前後で IME の開閉・変換モード・文モードの区画（OPENCLOSE・CONVERSION・SENTENCE。スレッドとグローバル）が変わっていない");
  DestroyWindow(hwnd);
  CoUninitialize();
  out(L"harness: %s\n", failures ? L"失敗あり" : L"すべて通った");
  return failures ? 1 : 0;
}
