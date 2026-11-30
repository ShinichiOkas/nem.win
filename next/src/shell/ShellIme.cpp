// TSF の実装。テキストストアは proto/ime.cpp（実機で変換・確定が通った形）から。
#include "ShellIme.h"

#include <msctf.h>
#include <olectl.h>
#include <textstor.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>

namespace nem::shell {

using Microsoft::WRL::ComPtr;

namespace {

class TextStore : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                      ITextStoreACP2, ITfContextOwnerCompositionSink> {
 public:
  Ime::Callbacks cb;
  std::wstring text;
  LONG selStart = 0, selEnd = 0;
  bool composing = false;
  ComPtr<ITextStoreACPSink> sink;
  std::wstring lastShown;
  int lastCaret = -1;

  bool locked() const { return lockFlags != 0; }

  void finalizeAfterLock() {
    if (!composing && !text.empty()) {
      std::wstring committed = std::move(text);
      const LONG oldEnd = static_cast<LONG>(committed.size());
      text.clear();
      selStart = selEnd = 0;
      notifyComposition();
      if (cb.commit) cb.commit(committed);
      if (sink) {
        TS_TEXTCHANGE ch{0, oldEnd, 0};
        sink->OnTextChange(0, &ch);
        sink->OnSelectionChange();
      }
      return;
    }
    notifyComposition();
  }
  void notifyComposition() {
    const std::wstring shown = composing ? text : std::wstring();
    const int caret = composing ? static_cast<int>(selEnd) : 0;
    if (shown == lastShown && caret == lastCaret) return;
    lastShown = shown;
    lastCaret = caret;
    if (cb.composition) cb.composition(shown, caret);
  }
  // 中から（確定・中止）文書を空にして IME に知らせる
  void reset() {
    const LONG oldEnd = len();
    text.clear();
    selStart = selEnd = 0;
    composing = false;
    if (sink && oldEnd > 0) {
      TS_TEXTCHANGE ch{0, oldEnd, 0};
      sink->OnTextChange(0, &ch);
      sink->OnSelectionChange();
    }
    notifyComposition();
  }

  IFACEMETHODIMP AdviseSink(REFIID riid, IUnknown* punk, DWORD) override {
    if (!punk || !IsEqualIID(riid, IID_ITextStoreACPSink)) return E_INVALIDARG;
    if (sink) return CONNECT_E_ADVISELIMIT;
    return punk->QueryInterface(IID_ITextStoreACPSink, reinterpret_cast<void**>(sink.ReleaseAndGetAddressOf()));
  }
  IFACEMETHODIMP UnadviseSink(IUnknown*) override {
    sink.Reset();
    return S_OK;
  }
  IFACEMETHODIMP RequestLock(DWORD flags, HRESULT* phr) override {
    if (!phr) return E_INVALIDARG;
    if (!sink) {
      *phr = E_FAIL;
      return E_UNEXPECTED;
    }
    if (lockFlags != 0) {
      if (flags & TS_LF_SYNC) {
        *phr = TS_E_SYNCHRONOUS;
        return S_OK;
      }
      pendingFlags |= flags;
      *phr = TS_S_ASYNC;
      return S_OK;
    }
    grant(flags, phr);
    while (pendingFlags != 0) {
      const DWORD f = pendingFlags;
      pendingFlags = 0;
      HRESULT ignored = S_OK;
      grant(f, &ignored);
    }
    return S_OK;
  }
  IFACEMETHODIMP GetStatus(TS_STATUS* p) override {
    if (!p) return E_INVALIDARG;
    p->dwDynamicFlags = 0;
    p->dwStaticFlags = TS_SS_NOHIDDENTEXT;
    return S_OK;
  }
  IFACEMETHODIMP QueryInsert(LONG s, LONG e, ULONG, LONG* rs, LONG* re) override {
    if (!rs || !re) return E_INVALIDARG;
    const LONG n = len();
    *rs = std::clamp<LONG>(s, 0, n);
    *re = std::clamp<LONG>(e, *rs, n);
    return S_OK;
  }
  IFACEMETHODIMP GetSelection(ULONG idx, ULONG cnt, TS_SELECTION_ACP* sel, ULONG* fetched) override {
    if (!sel || !fetched) return E_INVALIDARG;
    if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
    *fetched = 0;
    if (idx != TF_DEFAULT_SELECTION && idx != 0) return TS_E_NOSELECTION;
    if (cnt < 1) return S_OK;
    sel[0].acpStart = selStart;
    sel[0].acpEnd = selEnd;
    sel[0].style.ase = TS_AE_END;
    sel[0].style.fInterimChar = FALSE;
    *fetched = 1;
    return S_OK;
  }
  IFACEMETHODIMP SetSelection(ULONG cnt, const TS_SELECTION_ACP* sel) override {
    if (!(lockFlags & TS_LF_READWRITE)) return TS_E_NOLOCK;
    if (cnt < 1 || !sel) return E_INVALIDARG;
    const LONG n = len();
    selStart = std::clamp<LONG>(sel[0].acpStart, 0, n);
    selEnd = std::clamp<LONG>(sel[0].acpEnd, selStart, n);
    return S_OK;
  }
  IFACEMETHODIMP GetText(LONG s, LONG e, WCHAR* plain, ULONG cchReq, ULONG* cchRet, TS_RUNINFO* runs, ULONG runReq,
                         ULONG* runRet, LONG* next) override {
    if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
    if (!cchRet || !runRet || !next) return E_INVALIDARG;
    const LONG n = len();
    if (e == -1) e = n;
    s = std::clamp<LONG>(s, 0, n);
    e = std::clamp<LONG>(e, s, n);
    const ULONG take = plain ? std::min<ULONG>(static_cast<ULONG>(e - s), cchReq) : 0;
    if (plain && take) std::copy_n(text.begin() + s, take, plain);
    *cchRet = take;
    *runRet = 0;
    if (runs && runReq > 0 && take > 0) {
      runs[0].uCount = take;
      runs[0].type = TS_RT_PLAIN;
      *runRet = 1;
    }
    *next = s + static_cast<LONG>(take);
    return S_OK;
  }
  IFACEMETHODIMP SetText(DWORD, LONG s, LONG e, const WCHAR* chars, ULONG cch, TS_TEXTCHANGE* ch) override {
    if ((lockFlags & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
    const LONG n = len();
    s = std::clamp<LONG>(s, 0, n);
    e = std::clamp<LONG>(e, s, n);
    replace(s, e, chars, cch, ch);
    selStart = selEnd = s + static_cast<LONG>(cch);
    return S_OK;
  }
  IFACEMETHODIMP GetFormattedText(LONG, LONG, IDataObject** pp) override {
    if (pp) *pp = nullptr;
    return E_NOTIMPL;
  }
  IFACEMETHODIMP GetEmbedded(LONG, REFGUID, REFIID, IUnknown** pp) override {
    if (pp) *pp = nullptr;
    return E_NOTIMPL;
  }
  IFACEMETHODIMP QueryInsertEmbedded(const GUID*, const FORMATETC*, BOOL* ins) override {
    if (ins) *ins = FALSE;
    return S_OK;
  }
  IFACEMETHODIMP InsertEmbedded(DWORD, LONG, LONG, IDataObject*, TS_TEXTCHANGE*) override { return E_NOTIMPL; }
  IFACEMETHODIMP InsertTextAtSelection(DWORD flags, const WCHAR* chars, ULONG cch, LONG* rs, LONG* re,
                                       TS_TEXTCHANGE* ch) override {
    if (flags & TS_IAS_QUERYONLY) {
      if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
      if (rs) *rs = selStart;
      if (re) *re = selStart + static_cast<LONG>(cch);
      return S_OK;
    }
    if ((lockFlags & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
    const LONG s = selStart, e = selEnd;
    TS_TEXTCHANGE tc{};
    replace(s, e, chars, cch, &tc);
    selStart = selEnd = s + static_cast<LONG>(cch);
    if (rs) *rs = s;
    if (re) *re = s + static_cast<LONG>(cch);
    if (ch && !(flags & TS_IAS_NOQUERY)) *ch = tc;
    return S_OK;
  }
  IFACEMETHODIMP InsertEmbeddedAtSelection(DWORD, IDataObject*, LONG*, LONG*, TS_TEXTCHANGE*) override { return E_NOTIMPL; }
  IFACEMETHODIMP RequestSupportedAttrs(DWORD, ULONG, const TS_ATTRID*) override { return S_OK; }
  IFACEMETHODIMP RequestAttrsAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return S_OK; }
  IFACEMETHODIMP RequestAttrsTransitioningAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return S_OK; }
  IFACEMETHODIMP FindNextAttrTransition(LONG, LONG, ULONG, const TS_ATTRID*, DWORD, LONG* next, BOOL* found, LONG* off) override {
    if (next) *next = 0;
    if (found) *found = FALSE;
    if (off) *off = 0;
    return S_OK;
  }
  IFACEMETHODIMP RetrieveRequestedAttrs(ULONG, TS_ATTRVAL*, ULONG* f) override {
    if (f) *f = 0;
    return S_OK;
  }
  IFACEMETHODIMP GetEndACP(LONG* acp) override {
    if (!acp) return E_INVALIDARG;
    if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
    *acp = len();
    return S_OK;
  }
  IFACEMETHODIMP GetActiveView(TsViewCookie* vc) override {
    if (vc) *vc = 0;
    return S_OK;
  }
  IFACEMETHODIMP GetACPFromPoint(TsViewCookie, const POINT*, DWORD, LONG* acp) override {
    if (acp) *acp = 0;
    return S_OK;
  }
  IFACEMETHODIMP GetTextExt(TsViewCookie, LONG, LONG, RECT* prc, BOOL* clipped) override {
    if (!prc || !clipped) return E_INVALIDARG;
    *clipped = FALSE;
    *prc = cb.caretRect ? cb.caretRect() : RECT{};
    return S_OK;
  }
  IFACEMETHODIMP GetScreenExt(TsViewCookie, RECT* prc) override {
    if (!prc) return E_INVALIDARG;
    const HWND hwnd = cb.window ? cb.window() : nullptr;
    RECT cr{};
    GetClientRect(hwnd, &cr);
    POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
    ClientToScreen(hwnd, &tl);
    ClientToScreen(hwnd, &br);
    *prc = RECT{tl.x, tl.y, br.x, br.y};
    return S_OK;
  }
  IFACEMETHODIMP OnStartComposition(ITfCompositionView*, BOOL* ok) override {
    composing = true;
    if (ok) *ok = TRUE;
    return S_OK;
  }
  IFACEMETHODIMP OnUpdateComposition(ITfCompositionView*, ITfRange*) override { return S_OK; }
  IFACEMETHODIMP OnEndComposition(ITfCompositionView*) override {
    composing = false;
    return S_OK;
  }

 private:
  LONG len() const { return static_cast<LONG>(text.size()); }
  void replace(LONG s, LONG e, const WCHAR* chars, ULONG cch, TS_TEXTCHANGE* ch) {
    text.replace(static_cast<size_t>(s), static_cast<size_t>(e - s),
                 (chars && cch) ? std::wstring(chars, cch) : std::wstring());
    if (ch) {
      ch->acpStart = s;
      ch->acpOldEnd = e;
      ch->acpNewEnd = s + static_cast<LONG>(cch);
    }
  }
  void grant(DWORD flags, HRESULT* phr) {
    lockFlags = flags;
    const HRESULT hr = sink->OnLockGranted(flags);
    lockFlags = 0;
    if (phr) *phr = hr;
    if ((flags & TS_LF_READWRITE) == TS_LF_READWRITE) finalizeAfterLock();
  }
  DWORD lockFlags = 0, pendingFlags = 0;
};

}  // namespace

struct Ime::Impl {
  ComPtr<ITfThreadMgr> tm;
  ComPtr<ITfDocumentMgr> dm;
  ComPtr<ITfContext> ctx;
  ComPtr<ITfKeystrokeMgr> ksm;
  ComPtr<ITfConfigureSystemKeystrokeFeed> feed;
  ComPtr<TextStore> store;
  TfClientId cid = TF_CLIENTID_NULL;
  bool feedDisabled = false;
  bool asciiOnly = false;
  bool closedByUs = false;

  // 開閉の区画（スレッド・無ければ全体）。読めた区画を返す
  bool openCompartment(ComPtr<ITfCompartment>& out, long& value) {
    if (!tm) return false;
    ComPtr<ITfCompartmentMgr> mgr;
    if (FAILED(tm.As(&mgr))) return false;
    if (FAILED(mgr->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, &out))) return false;
    VARIANT v;
    VariantInit(&v);
    value = (out->GetValue(&v) == S_OK && v.vt == VT_I4) ? v.lVal : 0;
    return true;
  }
  void setOpen(ITfCompartment* c, long value) {
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_I4;
    v.lVal = value;
    c->SetValue(cid, &v);
  }
};

Ime::Ime() : impl_(std::make_unique<Impl>()) {}
Ime::~Ime() { stop(); }

bool Ime::start(Callbacks cb) {
  Impl& p = *impl_;
  if (FAILED(CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&p.tm)))) return false;
  if (FAILED(p.tm->Activate(&p.cid))) {
    p.tm.Reset();
    return false;
  }
  if (SUCCEEDED(p.tm.As(&p.feed))) p.feedDisabled = SUCCEEDED(p.feed->DisableSystemKeystrokeFeed());
  p.store = Microsoft::WRL::Make<TextStore>();
  p.store->cb = std::move(cb);
  if (FAILED(p.tm->CreateDocumentMgr(&p.dm))) return false;
  TfEditCookie ec = TF_INVALID_EDIT_COOKIE;
  if (FAILED(p.dm->CreateContext(p.cid, 0, static_cast<ITextStoreACP2*>(p.store.Get()), &p.ctx, &ec))) return false;
  if (FAILED(p.dm->Push(p.ctx.Get()))) return false;
  return SUCCEEDED(p.tm.As(&p.ksm));
}

void Ime::stop() {
  Impl& p = *impl_;
  if (!p.tm) return;
  setAsciiOnly(false);
  if (p.feed && p.feedDisabled) p.feed->EnableSystemKeystrokeFeed();
  p.feedDisabled = false;
  if (p.dm) p.dm->Pop(TF_POPF_ALL);
  p.ksm.Reset();
  p.ctx.Reset();
  p.dm.Reset();
  p.feed.Reset();
  p.store.Reset();
  p.tm->Deactivate();
  p.tm.Reset();
}

void Ime::attach(HWND hwnd) {
  Impl& p = *impl_;
  if (!p.tm || !p.dm) return;
  ComPtr<ITfDocumentMgr> prev;
  p.tm->AssociateFocus(hwnd, p.dm.Get(), &prev);
}

void Ime::focus() {
  if (impl_->tm && impl_->dm) impl_->tm->SetFocus(impl_->dm.Get());
}

bool Ime::composing() const { return impl_->store && impl_->store->composing; }

bool Ime::keyDown(WPARAM vk, LPARAM lp) {
  Impl& p = *impl_;
  if (!p.ksm) return false;
  BOOL eaten = FALSE, eaten2 = FALSE;
  if (FAILED(p.ksm->TestKeyDown(vk, lp, &eaten)) || !eaten) return false;
  return SUCCEEDED(p.ksm->KeyDown(vk, lp, &eaten2)) && eaten2;
}

bool Ime::keyUp(WPARAM vk, LPARAM lp) {
  Impl& p = *impl_;
  if (!p.ksm) return false;
  BOOL eaten = FALSE, eaten2 = FALSE;
  if (FAILED(p.ksm->TestKeyUp(vk, lp, &eaten)) || !eaten) return false;
  return SUCCEEDED(p.ksm->KeyUp(vk, lp, &eaten2)) && eaten2;
}

void Ime::commitComposition() {
  Impl& p = *impl_;
  if (!composing() || !p.ctx) return;
  ComPtr<ITfContextOwnerCompositionServices> services;
  if (SUCCEEDED(p.ctx.As(&services))) services->TerminateComposition(nullptr);
  // IME が文書を書き換えなかった場合に備えて、残った未確定はそのまま確定として出す
  if (p.store && !p.store->locked() && !p.store->text.empty()) {
    p.store->composing = false;
    p.store->finalizeAfterLock();
  }
}

void Ime::layoutChanged() {
  Impl& p = *impl_;
  if (p.store && p.store->sink && !p.store->locked()) p.store->sink->OnLayoutChange(TS_LC_CHANGE, 0);
}

void Ime::setAsciiOnly(bool asciiOnly) {
  Impl& p = *impl_;
  if (asciiOnly == p.asciiOnly) return;
  p.asciiOnly = asciiOnly;
  ComPtr<ITfCompartment> comp;
  long value = 0;
  if (!p.openCompartment(comp, value)) return;
  if (asciiOnly) {
    if (value != 0) {
      p.setOpen(comp.Get(), 0);
      p.closedByUs = true;
    }
  } else if (p.closedByUs) {
    p.setOpen(comp.Get(), 1);
    p.closedByUs = false;
  }
}

}  // namespace nem::shell
