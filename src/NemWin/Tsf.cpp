// NemWin: TSF の実装。Tsf.h を参照。
//   ITextStoreACP2 は「未確定文字列だけ」の最小の文書。確定は onCommit で呼ぶ側へ渡し、文書は空に戻す。
//   ビルド・実機は未確認（この PC に Build Tools が無い）。「要確認」の印は実機で確かめる点。
#include "Tsf.h"

#include <ctffunc.h>
#include <textstor.h>
#include <wrl/implements.h>

#include <algorithm>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace nem::win {

namespace {

// 英字配列（US 配列）。IME が有効でも ASCII を打てる配列で物理キーを読むため（keys.md §7.1）。
HKL usLayout() {
    static HKL hkl = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
    return hkl;
}

} // namespace

// ============ 文書（ITextStoreACP2 ＋ 変換の開始・終了の受け口） ============

class TextStore : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                      ITextStoreACP2, ITfContextOwnerCompositionSink> {
public:
    HWND hwnd = nullptr;
    TsfCallbacks cb;
    std::wstring text;                 // 文書の全体（未確定文字列だけが入る）
    LONG selStart = 0, selEnd = 0;     // 選択（キャレット）
    bool composing = false;
    bool discard = false;              // 次に終わる変換の文字列を捨てる（cancelComposition）

    // ---- 確定・未確定の取り回し（ロックが済んだ後に呼ぶ） ----
    void finalizeAfterLock() {
        // 変換が終わっていて文字が残っていれば確定（変換を通さない直接の挿入も同じ口）。
        if (!composing && !text.empty()) {
            std::wstring committed = std::move(text);
            LONG oldEnd = static_cast<LONG>(committed.size());
            text.clear();
            selStart = selEnd = 0;
            if (discard) { discard = false; }
            else if (cb.onCommit) cb.onCommit(committed);
            if (sink) {
                TS_TEXTCHANGE ch{ 0, oldEnd, 0 };
                sink->OnTextChange(0, &ch);
                sink->OnSelectionChange();
            }
        }
        notifyComposition();
    }

    void notifyComposition() {
        std::wstring shown = composing ? text : std::wstring();
        if (shown == lastShown) return;
        lastShown = shown;
        if (cb.onCompositionChanged) cb.onCompositionChanged(shown, static_cast<size_t>(std::max<LONG>(0, selEnd)));
    }

    ComPtr<ITextStoreACP2Sink> sink;
    std::wstring lastShown;

    // ---- ITextStoreACP2 ----
    IFACEMETHODIMP AdviseSink(REFIID riid, IUnknown* punk, DWORD) override {
        if (!punk) return E_INVALIDARG;
        if (!IsEqualIID(riid, IID_ITextStoreACP2Sink)) return E_INVALIDARG;
        if (sink) return CONNECT_E_ADVISELIMIT;
        return punk->QueryInterface(IID_ITextStoreACP2Sink, reinterpret_cast<void**>(sink.ReleaseAndGetAddressOf()));
    }
    IFACEMETHODIMP UnadviseSink(IUnknown*) override { sink.Reset(); return S_OK; }

    IFACEMETHODIMP RequestLock(DWORD flags, HRESULT* phrSession) override {
        if (!phrSession) return E_INVALIDARG;
        if (!sink) { *phrSession = E_FAIL; return E_UNEXPECTED; }
        if (lockFlags != 0) {
            // すでにロック中。同期なら断り、非同期なら終わった後に与える。
            if (flags & TS_LF_SYNC) { *phrSession = TS_E_SYNCHRONOUS; return S_OK; }
            pendingFlags |= flags;
            *phrSession = TS_S_ASYNC;
            return S_OK;
        }
        grant(flags, phrSession);
        // ロック中に積まれた非同期の依頼を順に与える。
        while (pendingFlags != 0) {
            DWORD f = pendingFlags;
            pendingFlags = 0;
            HRESULT ignored = S_OK;
            grant(f, &ignored);
        }
        return S_OK;
    }

    IFACEMETHODIMP GetStatus(TS_STATUS* pdcs) override {
        if (!pdcs) return E_INVALIDARG;
        pdcs->dwDynamicFlags = 0;
        pdcs->dwStaticFlags = TS_SS_NOHIDDENTEXT;
        return S_OK;
    }

    IFACEMETHODIMP QueryInsert(LONG start, LONG end, ULONG, LONG* rs, LONG* re) override {
        if (!rs || !re) return E_INVALIDARG;
        LONG n = length();
        *rs = std::clamp<LONG>(start, 0, n);
        *re = std::clamp<LONG>(end, *rs, n);
        return S_OK;
    }

    IFACEMETHODIMP GetSelection(ULONG index, ULONG count, TS_SELECTION_ACP* sel, ULONG* fetched) override {
        if (!sel || !fetched) return E_INVALIDARG;
        if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
        *fetched = 0;
        if (index != TF_DEFAULT_SELECTION && index != 0) return TS_E_NOSELECTION;
        if (count < 1) return S_OK;
        sel[0].acpStart = selStart;
        sel[0].acpEnd = selEnd;
        sel[0].style.ase = TS_AE_END;
        sel[0].style.fInterimChar = FALSE;
        *fetched = 1;
        return S_OK;
    }

    IFACEMETHODIMP SetSelection(ULONG count, const TS_SELECTION_ACP* sel) override {
        if (!(lockFlags & TS_LF_READWRITE)) return TS_E_NOLOCK;
        if (count < 1 || !sel) return E_INVALIDARG;
        LONG n = length();
        selStart = std::clamp<LONG>(sel[0].acpStart, 0, n);
        selEnd = std::clamp<LONG>(sel[0].acpEnd, selStart, n);
        return S_OK;
    }

    IFACEMETHODIMP GetText(LONG start, LONG end, WCHAR* plain, ULONG cchReq, ULONG* cchRet,
                           TS_RUNINFO* runs, ULONG runReq, ULONG* runRet, LONG* next) override {
        if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
        if (!cchRet || !runRet || !next) return E_INVALIDARG;
        LONG n = length();
        if (end == -1) end = n;
        start = std::clamp<LONG>(start, 0, n);
        end = std::clamp<LONG>(end, start, n);
        ULONG avail = static_cast<ULONG>(end - start);
        ULONG take = plain ? std::min(avail, cchReq) : 0;
        if (plain && take > 0) std::copy_n(text.begin() + start, take, plain);
        *cchRet = take;
        *runRet = 0;
        if (runs && runReq > 0 && take > 0) {
            runs[0].uCount = take;
            runs[0].type = TS_RT_PLAIN;
            *runRet = 1;
        }
        *next = start + static_cast<LONG>(take);
        return S_OK;
    }

    IFACEMETHODIMP SetText(DWORD, LONG start, LONG end, const WCHAR* chars, ULONG cch, TS_TEXTCHANGE* change) override {
        if ((lockFlags & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
        LONG n = length();
        start = std::clamp<LONG>(start, 0, n);
        end = std::clamp<LONG>(end, start, n);
        replace(start, end, chars, cch, change);
        selStart = selEnd = start + static_cast<LONG>(cch);
        return S_OK;
    }

    IFACEMETHODIMP GetFormattedText(LONG, LONG, IDataObject** pp) override { if (pp) *pp = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP GetEmbedded(LONG, REFGUID, REFIID, IUnknown** pp) override { if (pp) *pp = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP QueryInsertEmbedded(const GUID*, const FORMATETC*, BOOL* ins) override { if (ins) *ins = FALSE; return S_OK; }
    IFACEMETHODIMP InsertEmbedded(DWORD, LONG, LONG, IDataObject*, TS_TEXTCHANGE*) override { return E_NOTIMPL; }

    IFACEMETHODIMP InsertTextAtSelection(DWORD flags, const WCHAR* chars, ULONG cch, LONG* rs, LONG* re, TS_TEXTCHANGE* change) override {
        if (flags & TS_IAS_QUERYONLY) {
            if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
            if (rs) *rs = selStart;
            if (re) *re = selStart + static_cast<LONG>(cch);
            return S_OK;
        }
        if ((lockFlags & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
        LONG start = selStart, end = selEnd;
        TS_TEXTCHANGE tc{};
        replace(start, end, chars, cch, &tc);
        selStart = selEnd = start + static_cast<LONG>(cch);
        if (rs) *rs = start;
        if (re) *re = start + static_cast<LONG>(cch);
        if (change && !(flags & TS_IAS_NOQUERY)) *change = tc;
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
    IFACEMETHODIMP RetrieveRequestedAttrs(ULONG, TS_ATTRVAL*, ULONG* fetched) override { if (fetched) *fetched = 0; return S_OK; }

    IFACEMETHODIMP GetEndACP(LONG* acp) override {
        if (!acp) return E_INVALIDARG;
        if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
        *acp = length();
        return S_OK;
    }
    IFACEMETHODIMP GetActiveView(TsViewCookie* vc) override { if (vc) *vc = 0; return S_OK; }
    IFACEMETHODIMP GetACPFromPoint(TsViewCookie, const POINT*, DWORD, LONG* acp) override { if (acp) *acp = 0; return S_OK; }

    // 候補窓の位置。カーソル（Renderer::caretRect）のスクリーン座標の矩形を返す。
    IFACEMETHODIMP GetTextExt(TsViewCookie, LONG, LONG, RECT* prc, BOOL* clipped) override {
        if (!prc || !clipped) return E_INVALIDARG;
        *clipped = FALSE;
        RECT r{};
        if (cb.caretRectProvider && cb.caretRectProvider(r)) {
            POINT tl{ r.left, r.top }, br{ r.right, r.bottom };
            ClientToScreen(hwnd, &tl);
            ClientToScreen(hwnd, &br);
            *prc = RECT{ tl.x, tl.y, br.x, br.y };
        } else {
            POINT o{ 0, 0 };
            ClientToScreen(hwnd, &o);
            *prc = RECT{ o.x, o.y, o.x + 1, o.y + 16 };
        }
        return S_OK;
    }
    IFACEMETHODIMP GetScreenExt(TsViewCookie, RECT* prc) override {
        if (!prc) return E_INVALIDARG;
        RECT cr{};
        GetClientRect(hwnd, &cr);
        POINT tl{ cr.left, cr.top }, br{ cr.right, cr.bottom };
        ClientToScreen(hwnd, &tl);
        ClientToScreen(hwnd, &br);
        *prc = RECT{ tl.x, tl.y, br.x, br.y };
        return S_OK;
    }
    IFACEMETHODIMP GetWnd(TsViewCookie, HWND* phwnd) override { if (phwnd) *phwnd = hwnd; return S_OK; }

    // ---- ITfContextOwnerCompositionSink ----
    IFACEMETHODIMP OnStartComposition(ITfCompositionView*, BOOL* ok) override {
        composing = true;
        if (ok) *ok = TRUE;
        return S_OK;
    }
    IFACEMETHODIMP OnUpdateComposition(ITfCompositionView*, ITfRange*) override { return S_OK; }
    IFACEMETHODIMP OnEndComposition(ITfCompositionView*) override {
        composing = false;   // 確定は、ロックが済んだ後に finalizeAfterLock が行う
        return S_OK;
    }

private:
    LONG length() const { return static_cast<LONG>(text.size()); }

    void replace(LONG start, LONG end, const WCHAR* chars, ULONG cch, TS_TEXTCHANGE* change) {
        std::wstring ins = (chars && cch) ? std::wstring(chars, cch) : std::wstring();
        text.replace(static_cast<size_t>(start), static_cast<size_t>(end - start), ins);
        if (change) { change->acpStart = start; change->acpOldEnd = end; change->acpNewEnd = start + static_cast<LONG>(cch); }
    }

    void grant(DWORD flags, HRESULT* phr) {
        lockFlags = flags;
        HRESULT hr = sink->OnLockGranted(flags);
        lockFlags = 0;
        if (phr) *phr = hr;
        if (flags & TS_LF_READWRITE) finalizeAfterLock();
    }

    DWORD lockFlags = 0;
    DWORD pendingFlags = 0;
};

// ============ TsfInput ============

TsfInput::TsfInput() = default;
TsfInput::~TsfInput() { shutdown(); }

bool TsfInput::init(HWND hwnd, TsfCallbacks callbacks) {
    if (threadMgr_) return true;
    hwnd_ = hwnd;
    ComPtr<ITfThreadMgr> tm;
    if (FAILED(CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tm)))) return false;
    if (FAILED(tm->Activate(&clientId_))) return false;

    ComPtr<TextStore> store = Microsoft::WRL::Make<TextStore>();
    store->hwnd = hwnd;
    store->cb = std::move(callbacks);

    ComPtr<ITfDocumentMgr> dm;
    if (FAILED(tm->CreateDocumentMgr(&dm))) { tm->Deactivate(); return false; }
    ComPtr<ITfContext> ctx;
    TfEditCookie cookie = TF_INVALID_EDIT_COOKIE;
    if (FAILED(dm->CreateContext(clientId_, 0, static_cast<ITextStoreACP2*>(store.Get()), &ctx, &cookie))) {
        tm->Deactivate();
        return false;
    }
    if (FAILED(dm->Push(ctx.Get()))) { tm->Deactivate(); return false; }

    ComPtr<ITfDocumentMgr> prev;
    tm->AssociateFocus(hwnd, dm.Get(), &prev);   // 窓にフォーカスが来たらこの文書が選ばれる（要確認: 実機で候補窓が出るか）

    threadMgr_ = tm;
    docMgr_ = dm;
    context_ = ctx;
    editCookie_ = cookie;
    storeIface_ = static_cast<ITextStoreACP2*>(store.Get());
    store_ = store.Get();
    tm.As(&keystrokeMgr_);
    return true;
}

void TsfInput::shutdown() {
    if (!threadMgr_) return;
    if (docMgr_) threadMgr_->SetFocus(nullptr);
    if (docMgr_) { ComPtr<ITfDocumentMgr> prev; threadMgr_->AssociateFocus(hwnd_, nullptr, &prev); docMgr_->Pop(TF_POPF_ALL); }
    keystrokeMgr_.Reset();
    context_.Reset();
    docMgr_.Reset();
    store_ = nullptr;
    storeIface_.Reset();
    threadMgr_->Deactivate();
    threadMgr_.Reset();
}

void TsfInput::onFocus(bool focused) {
    if (!threadMgr_ || !docMgr_) return;
    if (focused) threadMgr_->SetFocus(docMgr_.Get());
}

bool TsfInput::handleKeyDown(WPARAM vk, LPARAM lParam) {
    if (!keystrokeMgr_) return false;
    BOOL eaten = FALSE;
    if (SUCCEEDED(keystrokeMgr_->TestKeyDown(vk, lParam, &eaten)) && eaten) {
        BOOL eaten2 = FALSE;
        if (SUCCEEDED(keystrokeMgr_->KeyDown(vk, lParam, &eaten2))) return eaten2 != FALSE;
    }
    return false;
}

bool TsfInput::handleKeyUp(WPARAM vk, LPARAM lParam) {
    if (!keystrokeMgr_) return false;
    BOOL eaten = FALSE;
    if (SUCCEEDED(keystrokeMgr_->TestKeyUp(vk, lParam, &eaten)) && eaten) {
        BOOL eaten2 = FALSE;
        if (SUCCEEDED(keystrokeMgr_->KeyUp(vk, lParam, &eaten2))) return eaten2 != FALSE;
    }
    return false;
}

bool TsfInput::isComposing() const { return store_ && store_->composing && !store_->text.empty(); }

const std::wstring& TsfInput::composition() const {
    static const std::wstring kEmpty;
    return (store_ && store_->composing) ? store_->text : kEmpty;
}

void TsfInput::cancelComposition() {
    if (!store_ || !context_) return;
    store_->discard = true;
    ComPtr<ITfContextOwnerCompositionServices> svc;
    if (SUCCEEDED(context_.As(&svc))) svc->TerminateComposition(nullptr);   // 要確認: 非同期のロックで終わる場合の文字列の捨て方
    // 文字列は捨てる（確定させない）。
    store_->composing = false;
    store_->text.clear();
    store_->selStart = store_->selEnd = 0;
    store_->discard = false;
    store_->notifyComposition();
}

// ---- IME の開閉（GUID_COMPARTMENT_KEYBOARD_OPENCLOSE。IMM32 は使わない） ----

namespace {

bool getOpenClose(ITfThreadMgr* tm, bool& open) {
    ComPtr<ITfCompartmentMgr> mgr;
    if (FAILED(tm->QueryInterface(IID_PPV_ARGS(&mgr)))) return false;
    ComPtr<ITfCompartment> comp;
    if (FAILED(mgr->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, &comp))) return false;
    VARIANT v; VariantInit(&v);
    HRESULT hr = comp->GetValue(&v);
    if (hr == S_OK && v.vt == VT_I4) { open = v.lVal != 0; return true; }
    VariantClear(&v);
    return false;
}

bool setOpenClose(ITfThreadMgr* tm, TfClientId id, bool open) {
    ComPtr<ITfCompartmentMgr> mgr;
    if (FAILED(tm->QueryInterface(IID_PPV_ARGS(&mgr)))) return false;
    ComPtr<ITfCompartment> comp;
    if (FAILED(mgr->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, &comp))) return false;
    VARIANT v; VariantInit(&v);
    v.vt = VT_I4;
    v.lVal = open ? 1 : 0;
    return SUCCEEDED(comp->SetValue(id, &v));
}

} // namespace

bool TsfInput::imeOpen() const {
    bool open = false;
    if (threadMgr_ && getOpenClose(threadMgr_.Get(), open)) return open;
    return false;
}

void TsfInput::setImeOpen(bool open) {
    if (!threadMgr_) return;
    if (!open && !haveSavedOpen_) {
        bool cur = true;
        if (getOpenClose(threadMgr_.Get(), cur)) { savedOpen_ = cur; haveSavedOpen_ = true; }
    }
    setOpenClose(threadMgr_.Get(), clientId_, open);
}

void TsfInput::restoreImeOpen() {
    if (!threadMgr_ || !haveSavedOpen_) return;
    setOpenClose(threadMgr_.Get(), clientId_, savedOpen_);
    haveSavedOpen_ = false;
}

// ---- 英字配列での 1 文字（keys.md §7.1 ①） ----

wchar_t TsfInput::asciiCharForKey(UINT vk, LPARAM keyDownLParam) {
    HKL hkl = usLayout();
    if (!hkl) hkl = GetKeyboardLayout(0);
    UINT scan = static_cast<UINT>((keyDownLParam >> 16) & 0xFF);
    bool extended = ((keyDownLParam >> 24) & 1) != 0;
    if (extended) scan |= 0xE000;
    // IME が有効だと vk は VK_PROCESSKEY(0xE5)。スキャンコードから英字配列の仮想キーを引き直す。
    UINT useVk = vk;
    if (vk == VK_PROCESSKEY || vk == 0) {
        useVk = MapVirtualKeyExW(scan & 0xFF, MAPVK_VSC_TO_VK_EX, hkl);
        if (useVk == 0) return 0;
    }
    BYTE state[256]{};
    if (!GetKeyboardState(state)) return 0;
    wchar_t buf[8]{};
    int n = ToUnicodeEx(useVk, scan & 0xFF, state, buf, 8, 0x4 /* 配列の内部状態（デッドキー）を変えない */, hkl);
    if (n == 1) return buf[0];
    return 0;
}

} // namespace nem::win
