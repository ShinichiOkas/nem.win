// 段 1 の試作 B7（IME の保留）: proto-ime.exe
//   docs/architecture-win.md「IME（keys §7.1・§7.2）」と賭けの表の B7。keys.md §7.1。
//   中核は別スレッドで、1 件の入力に CORE_DELAY_MS かかる（人工の遅れ）。UI は中核に未処理の入力がある間、
//   生の打鍵を TSF に渡さず保留し、中核の写しが追いついてから
//     - 前置き（C-x の後）なら英字配列で直して中核へ
//     - C-u の途中で数字・- なら英字配列で直して中核へ
//     - それ以外は ITfKeystrokeMgr::TestKeyDown／KeyDown で IME へ
//   渡す。打鍵の取り口は 2 層: スレッドの WH_KEYBOARD フック（IME より先・取ったら捨てる）と、
//   ITfConfigureSystemKeystrokeFeed::DisableSystemKeystrokeFeed の後のメッセージループ。`--loop-only` でフックを外す。
//   利用者の IME の設定・入力の状態は変えない（区画の書き込み・LoadKeyboardLayout・SendInput は使わない）。
//   `--selftest`（`--selftest-nohold`）: 窓を出さず、フックも KeyDown も使わず、偽の IME で保留と判定の論理だけを確かめる。
#include <windows.h>
#include <msctf.h>
#include <textstor.h>
#include <olectl.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <share.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int CORE_DELAY_MS = 1500;
constexpr UINT WM_CORE_DONE = WM_APP + 1;

// ============ 記録 ============
FILE* g_log = nullptr;
LARGE_INTEGER g_qpf{}, g_t0{};
double nowMs() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (t.QuadPart - g_t0.QuadPart) * 1000.0 / g_qpf.QuadPart; }
void logf(const wchar_t* fmt, ...) {
    if (!g_log) return;
    wchar_t buf[1024];
    va_list ap; va_start(ap, fmt); _vsnwprintf_s(buf, _TRUNCATE, fmt, ap); va_end(ap);
    fwprintf(g_log, L"%9.1f %s\n", nowMs(), buf);
    fflush(g_log);
}

// ============ 英字配列（US）の表。スキャンコード → ASCII。LoadKeyboardLayout は使わない（利用者のセッションに配列を足しうる） ============
wchar_t usAscii(UINT scan, bool shift) {
    struct Row { UINT first; const wchar_t* lo; const wchar_t* hi; };
    static const Row rows[] = {
        {0x02, L"1234567890-=", L"!@#$%^&*()_+"},
        {0x10, L"qwertyuiop[]", L"QWERTYUIOP{}"},
        {0x1E, L"asdfghjkl;'`", L"ASDFGHJKL:\"~"},
        {0x2B, L"\\zxcvbnm,./", L"|ZXCVBNM<>?"},
    };
    for (auto& r : rows) {
        size_t n = wcslen(r.lo);
        if (scan >= r.first && scan < r.first + n) return (shift ? r.hi : r.lo)[scan - r.first];
    }
    if (scan == 0x39) return L' ';
    return 0;
}

bool isModifierVk(UINT vk) {
    switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN: case VK_CAPITAL: return true;
    }
    return false;
}
// IME の切り替えのキー（半角/全角・変換・無変換・かな など）は保留も横取りもしない（利用者が窓の中で日本語入力をオンにできるように）。
bool isImeModeVk(UINT vk) {
    return vk == VK_KANJI || vk == VK_KANA || vk == VK_CONVERT || vk == VK_NONCONVERT || vk == VK_MODECHANGE ||
           (vk >= 0xF0 && vk <= 0xF6) || vk == VK_PROCESSKEY;
}

// ============ 中核（別スレッド・遅い） ============
struct CoreEvent {
    enum Kind { Key, Commit } kind = Key;
    std::wstring key;      // Key: キー名（C-x・b・4・SPC・RET）
    std::wstring text;     // Commit: 確定文字列
    std::wstring route;    // UI がどの経路で渡したか（英字で迂回・IME が食べず・Ctrl）
    bool held = false;     // その打鍵が保留を経たか
    int heldReplayed = 0;  // Commit: この確定までに IME へ行った down のうち保留した数
    int releasedReplayed = 0; // Commit: そのうち、取り出した時点でキーが離されていた数
    int imeDowns = 0;      // Commit: この確定までに IME へ行った down の数
};
struct CoreSnapshot { bool prefix = false; bool argPending = false; std::wstring argDigits; std::wstring body; };
struct CoreDone { CoreEvent ev; CoreSnapshot snap; std::wstring outcome; int argUsed = 1; };

std::mutex g_coreMu;
std::condition_variable g_coreCv;
std::deque<CoreEvent> g_coreQ;
bool g_coreQuit = false;
CoreSnapshot g_core; // 中核のスレッドだけが触る（リセットは中核が空のときに UI が触る）
HWND g_hwnd = nullptr;

void coreThread() {
    for (;;) {
        CoreEvent ev;
        {
            std::unique_lock lk(g_coreMu);
            g_coreCv.wait(lk, [] { return g_coreQuit || !g_coreQ.empty(); });
            if (g_coreQuit) return;
            ev = g_coreQ.front();
            g_coreQ.pop_front();
        }
        Sleep(CORE_DELAY_MS); // 人工の遅れ
        auto* d = new CoreDone{};
        d->ev = ev;
        CoreSnapshot& s = g_core;
        auto argCount = [&]() { int n = s.argDigits.empty() ? 4 : _wtoi(s.argDigits.c_str()); return n <= 0 ? 1 : n; };
        auto insert = [&](const std::wstring& t, int n) { for (int i = 0; i < n; ++i) s.body += t; };
        if (ev.kind == CoreEvent::Commit) {
            if (s.prefix) { d->outcome = L"C-x " + ev.text + L" は未定義"; s.prefix = false; }
            else {
                int n = s.argPending ? argCount() : 1;
                d->argUsed = n;
                insert(ev.text, n);
                s.argPending = false; s.argDigits.clear();
                d->outcome = L"確定文字列を " + std::to_wstring(n) + L" 回入れた";
            }
        } else {
            const std::wstring& k = ev.key;
            if (s.prefix) {
                s.prefix = false;
                d->outcome = (k == L"b") ? L"switch-to-buffer" : (L"C-x " + k + L" は未定義");
            } else if (k == L"C-x") { s.prefix = true; d->outcome = L"前置き C-x"; }
            else if (k == L"C-u") { s.argPending = true; s.argDigits.clear(); d->outcome = L"前置引数の開始"; }
            else if (s.argPending && k.size() == 1 && ((k[0] >= L'0' && k[0] <= L'9') || k[0] == L'-')) {
                s.argDigits += k; d->outcome = L"前置引数 " + s.argDigits;
            } else if (k.size() == 1 || k == L"SPC" || k == L"RET") {
                int n = s.argPending ? argCount() : 1;
                d->argUsed = n;
                insert(k == L"SPC" ? L" " : (k == L"RET" ? L"\n" : k), n);
                s.argPending = false; s.argDigits.clear();
                d->outcome = L"self-insert ×" + std::to_wstring(n);
            } else { d->outcome = L"未定義のキー " + k; s.argPending = false; s.argDigits.clear(); }
        }
        d->snap = s;
        if (!PostMessageW(g_hwnd, WM_CORE_DONE, 0, reinterpret_cast<LPARAM>(d))) delete d;
    }
}

// ============ TSF の文書（未確定文字列だけの ITextStoreACP2。src/NemWin/Tsf.cpp と同じ形） ============
struct TsfCallbacks {
    void (*onCommit)(const std::wstring&) = nullptr;
    void (*onComposition)(const std::wstring&) = nullptr;
};

class TextStore : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                      ITextStoreACP2, ITfContextOwnerCompositionSink> {
public:
    HWND hwnd = nullptr;
    TsfCallbacks cb;
    std::wstring text;
    LONG selStart = 0, selEnd = 0;
    bool composing = false;
    ComPtr<ITextStoreACPSink> sink;
    std::wstring lastShown;

    void finalizeAfterLock() {
        if (!composing && !text.empty()) {
            std::wstring committed = std::move(text);
            LONG oldEnd = static_cast<LONG>(committed.size());
            text.clear();
            selStart = selEnd = 0;
            if (cb.onCommit) cb.onCommit(committed);
            if (sink) { TS_TEXTCHANGE ch{0, oldEnd, 0}; sink->OnTextChange(0, &ch); sink->OnSelectionChange(); }
        }
        notifyComposition();
    }
    void notifyComposition() {
        std::wstring shown = composing ? text : std::wstring();
        if (shown == lastShown) return;
        lastShown = shown;
        if (cb.onComposition) cb.onComposition(shown);
    }

    IFACEMETHODIMP AdviseSink(REFIID riid, IUnknown* punk, DWORD) override {
        if (!punk || !IsEqualIID(riid, IID_ITextStoreACPSink)) return E_INVALIDARG;
        if (sink) return CONNECT_E_ADVISELIMIT;
        return punk->QueryInterface(IID_ITextStoreACPSink, reinterpret_cast<void**>(sink.ReleaseAndGetAddressOf()));
    }
    IFACEMETHODIMP UnadviseSink(IUnknown*) override { sink.Reset(); return S_OK; }
    IFACEMETHODIMP RequestLock(DWORD flags, HRESULT* phr) override {
        if (!phr) return E_INVALIDARG;
        if (!sink) { *phr = E_FAIL; return E_UNEXPECTED; }
        if (lockFlags != 0) {
            if (flags & TS_LF_SYNC) { *phr = TS_E_SYNCHRONOUS; return S_OK; }
            pendingFlags |= flags; *phr = TS_S_ASYNC; return S_OK;
        }
        grant(flags, phr);
        while (pendingFlags != 0) { DWORD f = pendingFlags; pendingFlags = 0; HRESULT ig = S_OK; grant(f, &ig); }
        return S_OK;
    }
    IFACEMETHODIMP GetStatus(TS_STATUS* p) override { if (!p) return E_INVALIDARG; p->dwDynamicFlags = 0; p->dwStaticFlags = TS_SS_NOHIDDENTEXT; return S_OK; }
    IFACEMETHODIMP QueryInsert(LONG s, LONG e, ULONG, LONG* rs, LONG* re) override {
        if (!rs || !re) return E_INVALIDARG;
        LONG n = len(); *rs = std::clamp<LONG>(s, 0, n); *re = std::clamp<LONG>(e, *rs, n); return S_OK;
    }
    IFACEMETHODIMP GetSelection(ULONG idx, ULONG cnt, TS_SELECTION_ACP* sel, ULONG* fetched) override {
        if (!sel || !fetched) return E_INVALIDARG;
        if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
        *fetched = 0;
        if (idx != TF_DEFAULT_SELECTION && idx != 0) return TS_E_NOSELECTION;
        if (cnt < 1) return S_OK;
        sel[0].acpStart = selStart; sel[0].acpEnd = selEnd; sel[0].style.ase = TS_AE_END; sel[0].style.fInterimChar = FALSE;
        *fetched = 1; return S_OK;
    }
    IFACEMETHODIMP SetSelection(ULONG cnt, const TS_SELECTION_ACP* sel) override {
        if (!(lockFlags & TS_LF_READWRITE)) return TS_E_NOLOCK;
        if (cnt < 1 || !sel) return E_INVALIDARG;
        LONG n = len(); selStart = std::clamp<LONG>(sel[0].acpStart, 0, n); selEnd = std::clamp<LONG>(sel[0].acpEnd, selStart, n); return S_OK;
    }
    IFACEMETHODIMP GetText(LONG s, LONG e, WCHAR* plain, ULONG cchReq, ULONG* cchRet, TS_RUNINFO* runs, ULONG runReq, ULONG* runRet, LONG* next) override {
        if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
        if (!cchRet || !runRet || !next) return E_INVALIDARG;
        LONG n = len(); if (e == -1) e = n;
        s = std::clamp<LONG>(s, 0, n); e = std::clamp<LONG>(e, s, n);
        ULONG take = plain ? std::min<ULONG>(static_cast<ULONG>(e - s), cchReq) : 0;
        if (plain && take) std::copy_n(text.begin() + s, take, plain);
        *cchRet = take; *runRet = 0;
        if (runs && runReq > 0 && take > 0) { runs[0].uCount = take; runs[0].type = TS_RT_PLAIN; *runRet = 1; }
        *next = s + static_cast<LONG>(take); return S_OK;
    }
    IFACEMETHODIMP SetText(DWORD, LONG s, LONG e, const WCHAR* chars, ULONG cch, TS_TEXTCHANGE* ch) override {
        if ((lockFlags & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
        LONG n = len(); s = std::clamp<LONG>(s, 0, n); e = std::clamp<LONG>(e, s, n);
        replace(s, e, chars, cch, ch); selStart = selEnd = s + static_cast<LONG>(cch); return S_OK;
    }
    IFACEMETHODIMP GetFormattedText(LONG, LONG, IDataObject** pp) override { if (pp) *pp = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP GetEmbedded(LONG, REFGUID, REFIID, IUnknown** pp) override { if (pp) *pp = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP QueryInsertEmbedded(const GUID*, const FORMATETC*, BOOL* ins) override { if (ins) *ins = FALSE; return S_OK; }
    IFACEMETHODIMP InsertEmbedded(DWORD, LONG, LONG, IDataObject*, TS_TEXTCHANGE*) override { return E_NOTIMPL; }
    IFACEMETHODIMP InsertTextAtSelection(DWORD flags, const WCHAR* chars, ULONG cch, LONG* rs, LONG* re, TS_TEXTCHANGE* ch) override {
        if (flags & TS_IAS_QUERYONLY) {
            if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK;
            if (rs) *rs = selStart; if (re) *re = selStart + static_cast<LONG>(cch); return S_OK;
        }
        if ((lockFlags & TS_LF_READWRITE) != TS_LF_READWRITE) return TS_E_NOLOCK;
        LONG s = selStart, e = selEnd; TS_TEXTCHANGE tc{};
        replace(s, e, chars, cch, &tc); selStart = selEnd = s + static_cast<LONG>(cch);
        if (rs) *rs = s; if (re) *re = s + static_cast<LONG>(cch);
        if (ch && !(flags & TS_IAS_NOQUERY)) *ch = tc;
        return S_OK;
    }
    IFACEMETHODIMP InsertEmbeddedAtSelection(DWORD, IDataObject*, LONG*, LONG*, TS_TEXTCHANGE*) override { return E_NOTIMPL; }
    IFACEMETHODIMP RequestSupportedAttrs(DWORD, ULONG, const TS_ATTRID*) override { return S_OK; }
    IFACEMETHODIMP RequestAttrsAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return S_OK; }
    IFACEMETHODIMP RequestAttrsTransitioningAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return S_OK; }
    IFACEMETHODIMP FindNextAttrTransition(LONG, LONG, ULONG, const TS_ATTRID*, DWORD, LONG* next, BOOL* found, LONG* off) override {
        if (next) *next = 0; if (found) *found = FALSE; if (off) *off = 0; return S_OK;
    }
    IFACEMETHODIMP RetrieveRequestedAttrs(ULONG, TS_ATTRVAL*, ULONG* f) override { if (f) *f = 0; return S_OK; }
    IFACEMETHODIMP GetEndACP(LONG* acp) override { if (!acp) return E_INVALIDARG; if (!(lockFlags & TS_LF_READ)) return TS_E_NOLOCK; *acp = len(); return S_OK; }
    IFACEMETHODIMP GetActiveView(TsViewCookie* vc) override { if (vc) *vc = 0; return S_OK; }
    IFACEMETHODIMP GetACPFromPoint(TsViewCookie, const POINT*, DWORD, LONG* acp) override { if (acp) *acp = 0; return S_OK; }
    IFACEMETHODIMP GetTextExt(TsViewCookie, LONG, LONG, RECT* prc, BOOL* clipped) override {
        if (!prc || !clipped) return E_INVALIDARG;
        *clipped = FALSE;
        RECT cr{}; GetClientRect(hwnd, &cr);
        POINT o{40, cr.bottom - 120}; ClientToScreen(hwnd, &o);
        *prc = RECT{o.x, o.y, o.x + 2, o.y + 24}; return S_OK;
    }
    IFACEMETHODIMP GetScreenExt(TsViewCookie, RECT* prc) override {
        if (!prc) return E_INVALIDARG;
        RECT cr{}; GetClientRect(hwnd, &cr);
        POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom}; ClientToScreen(hwnd, &tl); ClientToScreen(hwnd, &br);
        *prc = RECT{tl.x, tl.y, br.x, br.y}; return S_OK;
    }
    IFACEMETHODIMP OnStartComposition(ITfCompositionView*, BOOL* ok) override { composing = true; if (ok) *ok = TRUE; return S_OK; }
    IFACEMETHODIMP OnUpdateComposition(ITfCompositionView*, ITfRange*) override { return S_OK; }
    IFACEMETHODIMP OnEndComposition(ITfCompositionView*) override { composing = false; return S_OK; }

private:
    LONG len() const { return static_cast<LONG>(text.size()); }
    void replace(LONG s, LONG e, const WCHAR* chars, ULONG cch, TS_TEXTCHANGE* ch) {
        text.replace(static_cast<size_t>(s), static_cast<size_t>(e - s), (chars && cch) ? std::wstring(chars, cch) : std::wstring());
        if (ch) { ch->acpStart = s; ch->acpOldEnd = e; ch->acpNewEnd = s + static_cast<LONG>(cch); }
    }
    void grant(DWORD flags, HRESULT* phr) {
        lockFlags = flags;
        HRESULT hr = sink->OnLockGranted(flags);
        lockFlags = 0;
        if (phr) *phr = hr;
        if (flags & TS_LF_READWRITE) finalizeAfterLock();
    }
    DWORD lockFlags = 0, pendingFlags = 0;
};

// ============ UI の状態 ============
// 方式（F6 で切り替え）:
//   Natural = システムの打鍵の供給を有効のまま、TSF に自然に処理させる。英字の迂回だけをフック（IME より先）で抜く
//   Feed    = DisableSystemKeystrokeFeed し、取り出した打鍵を ITfKeystrokeMgr::TestKeyDown／KeyDown で渡す
// どちらも、中核に未処理の入力がある間はキーのメッセージを取り出さずにキューに残す（保留）。
// 取り出すときのキーボードの状態はスレッドの自然な状態のまま（SetKeyboardState でかぶせない）。
bool g_selftest = false, g_noHold = false, g_smoke = false;
enum class Mode { Natural, Feed };
Mode g_mode = Mode::Natural;
bool g_feedDisabled = false;
ComPtr<ITfThreadMgr> g_tm;
ComPtr<ITfDocumentMgr> g_dm;
ComPtr<ITfContext> g_ctx;
ComPtr<ITfKeystrokeMgr> g_ksm;
ComPtr<ITfConfigureSystemKeystrokeFeed> g_feed;
TextStore* g_store = nullptr;
ComPtr<ITextStoreACP2> g_storeIface;
TfClientId g_cid = TF_CLIENTID_NULL;
HHOOK g_hook = nullptr;

// held: 中核の待ちのために取り出しを待たされた。released: 取り出した時点でそのキーはもう離されていた。
struct RawKey { UINT vk; LPARAM lp; bool down; bool ctrl, shift; double t; const wchar_t* src; bool held = false; bool released = false; };
bool g_downToTsf[256] = {};          // Feed: その仮想キーの down を TSF へ渡したか（up は down を渡したときだけ渡す）
bool g_downBypassed[256] = {};       // Natural: down をフックで抜いた（up も抜く）
bool g_fakePhys[256] = {};           // 自己検査の「物理」の押下

std::wstring downList(const BYTE* s) {
    std::wstring r;
    wchar_t b[8];
    for (int i = 1; i < 255; ++i) if (s[i] & 0x80) { swprintf_s(b, L"%s%02X", r.empty() ? L"" : L",", i); r += b; }
    return r.empty() ? L"-" : r;
}
std::wstring asyncDownList() {
    std::wstring r;
    wchar_t b[8];
    for (int i = 1; i < 255; ++i) if (GetAsyncKeyState(i) & 0x8000) { swprintf_s(b, L"%s%02X", r.empty() ? L"" : L",", i); r += b; }
    return r.empty() ? L"-" : r;
}
int g_posted = 0, g_acked = 0;       // 中核へ渡した数・中核から返った数（UI だけが触る）
CoreSnapshot g_snap;                 // UI の写し
std::wstring g_comp;                 // 未確定文字列（表示）
bool g_anyComposition = false;       // 未確定が一度でも始まったか（日本語入力がオフかの見分け）
bool g_ctrl = false, g_shift = false;
int g_imeHeld = 0, g_imeReleased = 0, g_imeDowns = 0;  // 確定ごと: IME へ行った down の数・そのうち保留・離した後に取り出し
int g_processKeyCount = 0;           // ループで VK_PROCESSKEY を見た数（IME が処理した）
int g_heldTotal = 0;                 // 取り出しを待たされた down の数
int g_cxPosted = 0;                  // UI が中核へ渡した C-x の数（1 本目は手順 ②、2 本目は ④）
bool g_resetPending = false;         // F5: 中核の待ちが 0 になったらやり直す
DWORD g_lastGateOpenTick = 0;        // 中核が追いつき、取り出しを再開した時刻（GetTickCount）
RawKey g_cur{};                      // いま取り出しているキーのメッセージの held・released（フックとループが使う）

// ============ 判定 ============
enum class Verdict { Running, Pass, Fail, Undecided, Typo };
Verdict g_verdict = Verdict::Running;
std::wstring g_verdictLine;
struct Expect { int step; std::wstring desc; };
const Expect kExpect[] = {
    {1, L"確定（日本語）"},
    {2, L"C-x"}, {2, L"b（英字で中核へ）"},
    {3, L"C-u"}, {3, L"4（英字で中核へ・前置引数）"}, {3, L"確定（日本語・4 回）"},
    {4, L"C-x"}, {4, L"b（英字で中核へ）"}, {4, L"確定（日本語・保留した nihon から）"},
};
constexpr int kExpectN = static_cast<int>(sizeof(kExpect) / sizeof(kExpect[0]));
int g_expIdx = 0;
bool g_stepHeld[5] = {};
std::wstring g_step4Note;

bool hasAsciiLetter(const std::wstring& s) { for (wchar_t c : s) if (c < 0x80 && iswalnum(c)) return true; return false; }
const wchar_t* modeName() { return g_mode == Mode::Natural ? L"自然（システムの供給・迂回だけフックで抜く）" : L"渡す（供給を止め ITfKeystrokeMgr で渡す）"; }

void setVerdict(Verdict v, const std::wstring& line) {
    if (g_verdict != Verdict::Running) return;
    g_verdict = v;
    g_verdictLine = line + L"［方式 " + (g_mode == Mode::Natural ? std::wstring(L"自然") : std::wstring(L"渡す")) + L"・保留した打鍵 " + std::to_wstring(g_heldTotal) + L"］";
    const wchar_t* n = v == Verdict::Pass ? L"PASS" : v == Verdict::Fail ? L"FAIL" : v == Verdict::Typo ? L"TYPO" : L"UNDECIDED";
    logf(L"VERDICT %s %s", n, g_verdictLine.c_str());
    if (g_selftest) PostQuitMessage(v == Verdict::Pass ? 0 : (v == Verdict::Fail ? 1 : 2));
}

std::wstring describe(const CoreEvent& e) {
    if (e.kind == CoreEvent::Commit) return L"確定「" + e.text + L"」";
    return L"キー " + e.key + L"（" + e.route + L"）";
}
std::wstring circled(int step) { return std::wstring(1, static_cast<wchar_t>(L'①' + step - 1)); }

void matchCoreEvent(const CoreDone& d) {
    if (g_verdict != Verdict::Running || g_expIdx >= kExpectN) return;
    const CoreEvent& e = d.ev;
    int idx = g_expIdx;
    const Expect& x = kExpect[idx];
    std::wstring head = L"手順 " + circled(x.step) + L": ";
    // IME へ行くはずの打鍵が IME に食べられず中核へ届いた
    if (e.kind == CoreEvent::Key && e.route == L"IME が食べず" && e.key.size() == 1 && iswalpha(e.key[0])) {
        if (!g_anyComposition) return setVerdict(Verdict::Undecided, head + L"英字 " + e.key + L" が IME を通らず届いた。日本語入力がオンか確かめて F5");
        return setVerdict(Verdict::Fail, head + L"IME 行きの打鍵 " + e.key + L" が IME に食べられず中核へ届いた" + (e.held ? L"（保留した打鍵）" : L""));
    }
    if (e.kind == CoreEvent::Commit && (e.text.empty() || hasAsciiLetter(e.text)))
        return setVerdict(Verdict::Fail, head + L"確定「" + e.text + L"」に英字が混じった（打鍵が二重に入った）");
    auto typo = [&]() { setVerdict(Verdict::Typo, head + L"打ち間違い: 期待 " + x.desc + L"、実際 " + describe(e) + L"（F5 でやり直し）"); };
    switch (idx) {
    case 0: case 5: case 8:
        if (e.kind != CoreEvent::Commit) return typo();
        if (idx == 5 && d.argUsed != 4) return setVerdict(Verdict::Fail, head + L"前置引数が " + std::to_wstring(d.argUsed) + L"（4 のはず）");
        if (idx == 8) {
            g_step4Note = L"nihon: IME へ " + std::to_wstring(e.imeDowns) + L" 打・保留 " + std::to_wstring(e.heldReplayed) +
                          L" 打・離した後に取り出し " + std::to_wstring(e.releasedReplayed) + L" 打";
            logf(L"STEP4 %s", g_step4Note.c_str());
            if (e.heldReplayed >= 2 && e.releasedReplayed >= 1) g_stepHeld[4] = true;
        }
        break;
    case 1: case 6: if (!(e.kind == CoreEvent::Key && e.key == L"C-x")) return typo(); break;
    case 3: if (!(e.kind == CoreEvent::Key && e.key == L"C-u")) return typo(); break;
    case 2: case 7:
        if (!(e.kind == CoreEvent::Key && e.key == L"b")) return typo();
        if (e.route != L"英字で迂回") return setVerdict(Verdict::Fail, head + L"C-x の後の b が英字で迂回されなかった（" + e.route + L"）");
        if (e.held) g_stepHeld[x.step] = true;
        break;
    case 4:
        if (!(e.kind == CoreEvent::Key && e.key == L"4")) return typo();
        if (e.route != L"英字で迂回") return setVerdict(Verdict::Fail, head + L"C-u の後の 4 が英字で迂回されなかった（" + e.route + L"）");
        if (e.held) g_stepHeld[3] = true;
        break;
    }
    logf(L"MATCH %d %s held=%d", idx, x.desc.c_str(), e.held ? 1 : 0);
    g_expIdx++;
    if (g_expIdx == kExpectN) {
        for (int st = 2; st <= 4; ++st) {
            if (!g_stepHeld[st]) {
                std::wstring why = st == 4 ? (L"④ の nihon が保留されなかった（" + g_step4Note + L"。要るのは保留 2 打以上・離した後 1 打以上）")
                                           : (circled(st) + L" で保留が起きなかった");
                setVerdict(Verdict::Undecided, why + L"。C-x b の直後、画面を待たずに続けて打って F5 でやり直し");
                return;
            }
        }
        setVerdict(Verdict::Pass, L"保留した打鍵が、中核が追いついた後に英字／IME へ正しく分かれ、④ の nihon は 1 つの未確定から日本語で確定した（" + g_step4Note + L"）");
    }
}

// ============ 中核へ渡す ============
void postCore(CoreEvent ev) {
    g_posted++;
    logf(L"CORE<- %s held=%d", describe(ev).c_str(), ev.held ? 1 : 0);
    std::lock_guard lk(g_coreMu);
    g_coreQ.push_back(std::move(ev));
    g_coreCv.notify_one();
}
bool corePending() { return g_posted != g_acked; }
bool gateClosed() { return !g_noHold && corePending(); }

// ============ 偽の IME（--selftest だけ） ============
std::wstring g_fakeRomaji, g_fakeConv;
bool g_fakeComposing = false;
std::wstring fakeKana(const std::wstring& r) {
    if (r == L"a") return L"あ";
    std::wstring s;
    for (wchar_t c : r) s += static_cast<wchar_t>(c >= L'!' && c <= L'~' ? c - L'!' + 0xFF01 : c);
    return s;
}
void onCompositionChanged(const std::wstring& c);
void onCommit(const std::wstring& t);
bool fakeImeKeyDown(const RawKey& k) {
    UINT scan = (k.lp >> 16) & 0xFF;
    wchar_t a = usAscii(scan, k.shift);
    if (k.ctrl) return false;
    if (k.vk == VK_RETURN) {
        if (!g_fakeComposing) return false;
        std::wstring t = g_fakeConv.empty() ? fakeKana(g_fakeRomaji) : g_fakeConv;
        g_fakeComposing = false; g_fakeRomaji.clear(); g_fakeConv.clear();
        onCompositionChanged(L""); onCommit(t); return true;
    }
    if (k.vk == VK_SPACE) {
        if (!g_fakeComposing) return false;
        g_fakeConv = g_fakeRomaji == L"nihongo" ? L"日本語" : g_fakeRomaji == L"nihon" ? L"日本" : fakeKana(g_fakeRomaji);
        onCompositionChanged(g_fakeConv); return true;
    }
    if (a > L' ' && a <= L'~') {
        g_fakeComposing = true; g_fakeRomaji += a; g_fakeConv.clear();
        onCompositionChanged(fakeKana(g_fakeRomaji)); return true;
    }
    return false;
}
bool composingNow() { return g_selftest ? g_fakeComposing : (g_store && g_store->composing); }

// ============ TSF へ渡す（Feed の方式。スレッドの自然な状態のまま） ============
bool tsfKey(const RawKey& k) {
    if (g_selftest) return k.down ? fakeImeKeyDown(k) : false;
    if (!g_ksm) return false;
    BYTE cur[256]{};
    GetKeyboardState(cur);
    logf(L"TSFSTATE %s vk=%02X lp=%08llX 押下=[%s] 物理=[%s] held=%d released=%d", k.down ? L"down" : L"up", k.vk,
         static_cast<unsigned long long>(k.lp), downList(cur).c_str(), asyncDownList().c_str(), k.held, k.released);
    BOOL eaten = FALSE, eaten2 = FALSE;
    HRESULT h1, h2 = S_FALSE;
    if (k.down) { h1 = g_ksm->TestKeyDown(k.vk, k.lp, &eaten); if (SUCCEEDED(h1) && eaten) h2 = g_ksm->KeyDown(k.vk, k.lp, &eaten2); }
    else { h1 = g_ksm->TestKeyUp(k.vk, k.lp, &eaten); if (SUCCEEDED(h1) && eaten) h2 = g_ksm->KeyUp(k.vk, k.lp, &eaten2); }
    logf(L"TSF %s vk=%02X test=0x%08X eaten=%d key=0x%08X eaten2=%d", k.down ? L"KeyDown" : L"KeyUp", k.vk, h1, eaten, h2, eaten2);
    return eaten && eaten2;
}

void redraw() { if (g_hwnd && !g_selftest) InvalidateRect(g_hwnd, nullptr, FALSE); }

void countImeDown(const RawKey& k) {
    g_imeDowns++;
    if (k.held) g_imeHeld++;
    if (k.held && k.released) g_imeReleased++;
}

// 英字で迂回するか（取り出した時点の中核の写しで決める）
bool bypassFor(const RawKey& k, wchar_t& a) {
    a = usAscii((k.lp >> 16) & 0xFF, k.shift);
    if (composingNow() || k.ctrl || !a || a == L' ') return false;
    return g_snap.prefix || (g_snap.argPending && ((a >= L'0' && a <= L'9') || a == L'-'));
}

// ============ 1 打の振り分け（取り出したキー。中核の写しは最新） ============
void dispatchKey(const RawKey& k) {
    UINT scan = (k.lp >> 16) & 0xFF;
    wchar_t a = 0;
    bool bypass = bypassFor(k, a);
    bool composing = composingNow();
    if (!k.down) {
        if (g_mode == Mode::Feed && !g_selftest) {
            if (k.vk < 256 && g_downToTsf[k.vk]) { g_downToTsf[k.vk] = false; tsfKey(k); }
            else logf(L"KeyUp vk=%02X は TSF に渡さない（down を TSF へ渡していない）", k.vk);
        }
        return;
    }
    if (k.held) g_heldTotal++;
    if (k.vk < 256) g_downToTsf[k.vk] = false;
    std::wstring name;
    if (a == L' ') name = L"SPC"; else if (k.vk == VK_RETURN) name = L"RET"; else if (a) name = std::wstring(1, a);
    if (bypass) {
        logf(L"ROUTE vk=%02X scan=%02X -> 英字で迂回 '%c'（%s）held=%d released=%d", k.vk, scan, a, g_snap.prefix ? L"前置きの途中" : L"C-u の途中", k.held, k.released);
        postCore({CoreEvent::Key, name, L"", L"英字で迂回", k.held, 0});
        return;
    }
    if (!composing && k.ctrl && a) {
        std::wstring n = L"C-"; n += static_cast<wchar_t>(towlower(a));
        logf(L"ROUTE vk=%02X scan=%02X -> Ctrl のキー %s held=%d", k.vk, scan, n.c_str(), k.held);
        if (n == L"C-x") g_cxPosted++;
        postCore({CoreEvent::Key, n, L"", L"Ctrl", k.held, 0});
        return;
    }
    bool eaten = false;
    if (g_mode == Mode::Feed || g_selftest) {
        if (k.vk < 256) g_downToTsf[k.vk] = true;
        eaten = tsfKey(k);
    }
    // Natural では、ここに来た打鍵は TSF が自然に処理して食べなかった物（食べた物は VK_PROCESSKEY で来る）
    if (eaten) {
        countImeDown(k);
        logf(L"ROUTE vk=%02X scan=%02X -> IME が食べた held=%d released=%d", k.vk, scan, k.held, k.released);
        return;
    }
    if (!name.empty()) {
        logf(L"ROUTE vk=%02X scan=%02X -> IME が食べず中核へ %s held=%d released=%d", k.vk, scan, name.c_str(), k.held, k.released);
        postCore({CoreEvent::Key, name, L"", L"IME が食べず", k.held, 0});
    } else {
        logf(L"ROUTE vk=%02X scan=%02X -> 捨てた（文字にならない）", k.vk, scan);
    }
}

void applyResetIfIdle() {
    if (!g_resetPending || corePending()) return;
    std::lock_guard lk(g_coreMu);
    g_core = CoreSnapshot{}; g_snap = CoreSnapshot{};
    g_expIdx = 0; g_verdict = Verdict::Running; g_verdictLine.clear(); g_step4Note.clear();
    for (bool& b : g_stepHeld) b = false;
    g_imeHeld = g_imeReleased = g_imeDowns = 0; g_processKeyCount = 0; g_heldTotal = 0; g_cxPosted = 0;
    g_resetPending = false;
    logf(L"やり直した");
}

void setMode(Mode m) {
    g_mode = m;
    if (g_feed) {
        HRESULT hr = S_OK;
        if (m == Mode::Feed && !g_feedDisabled) { hr = g_feed->DisableSystemKeystrokeFeed(); g_feedDisabled = SUCCEEDED(hr); }
        if (m == Mode::Natural && g_feedDisabled) { hr = g_feed->EnableSystemKeystrokeFeed(); g_feedDisabled = !SUCCEEDED(hr); }
        logf(L"MODE %s（供給 %s・0x%08X）", modeName(), g_feedDisabled ? L"止めた" : L"有効", hr);
    } else {
        logf(L"MODE %s", modeName());
    }
    for (bool& b : g_downToTsf) b = false;
    for (bool& b : g_downBypassed) b = false;
}

// F5・F6・Esc（down だけ）。扱ったら true
bool handleControlKey(UINT vk) {
    if (vk == VK_ESCAPE && !composingNow()) { logf(L"Esc で終わる"); if (g_hwnd) DestroyWindow(g_hwnd); return true; }
    if (vk == VK_F5) {
        g_resetPending = true;
        logf(L"F5 でやり直し（中核の待ち %d）", g_posted - g_acked);
        applyResetIfIdle(); redraw(); return true;
    }
    if (vk == VK_F6) {
        if (composingNow()) { logf(L"F6: 変換中は切り替えない"); return true; }
        setMode(g_mode == Mode::Natural ? Mode::Feed : Mode::Natural);
        g_resetPending = true; applyResetIfIdle(); redraw(); return true;
    }
    return false;
}

void onCompositionChanged(const std::wstring& c) {
    bool started = g_comp.empty() && !c.empty();
    g_comp = c;
    if (started) g_anyComposition = true;
    logf(L"COMPOSITION %s「%s」", c.empty() ? L"終わり" : (started ? L"始まり" : L"更新"), c.c_str());
    if (started && g_verdict == Verdict::Running) {
        wchar_t f = c[0];
        if (f == L'b' || f == L'ｂ' || f == L'B' || f == L'Ｂ')
            setVerdict(Verdict::Fail, std::wstring(L"手順 ") + (g_cxPosted >= 2 ? L"④" : L"②") + L": C-x の後の b が IME の未確定に入った（「" + c + L"」）");
        else if (f == L'4' || f == L'４')
            setVerdict(Verdict::Fail, L"手順 ③: C-u の後の 4 が IME の未確定に入った（「" + c + L"」）");
    }
    redraw();
}
void onCommit(const std::wstring& t) {
    logf(L"COMMIT「%s」 IME へ行った down %d・保留 %d・離した後に取り出し %d", t.c_str(), g_imeDowns, g_imeHeld, g_imeReleased);
    CoreEvent ev{CoreEvent::Commit, L"", t, L"IME の確定", false, g_imeHeld};
    ev.releasedReplayed = g_imeReleased; ev.imeDowns = g_imeDowns;
    postCore(ev);
    g_imeHeld = g_imeReleased = g_imeDowns = 0;
}

// ============ フック（Natural の方式で英字の迂回を IME より先に抜く） ============
bool swallowable(UINT vk, LPARAM lp) {
    if (isModifierVk(vk) || isImeModeVk(vk)) return false;
    if ((lp >> 29) & 1) return false;  // Alt つきは OS に残す（Alt+F4 など）
    return true;
}
void trackModifier(UINT vk, bool down) {
    if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) g_ctrl = down;
    if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) g_shift = down;
}
LRESULT CALLBACK keyboardHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && g_mode == Mode::Natural) {
        UINT vk = static_cast<UINT>(wp);
        bool down = ((lp >> 31) & 1) == 0;
        if (vk == VK_PROCESSKEY) logf(L"HOOK VK_PROCESSKEY scan=%02X", (UINT)((lp >> 16) & 0xFF));
        trackModifier(vk, down);
        if (vk < 256 && swallowable(vk, lp)) {
            if (down) {
                RawKey k{vk, lp, true, g_ctrl, g_shift, nowMs(), L"hook", g_cur.held, g_cur.released};
                wchar_t a = 0;
                if (bypassFor(k, a)) {
                    g_downBypassed[vk] = true;
                    dispatchKey(k);   // 英字で迂回して中核へ
                    return 1;         // 捨てる（IME にもループにも行かない）
                }
                g_downBypassed[vk] = false;
            } else if (g_downBypassed[vk]) {
                g_downBypassed[vk] = false;
                logf(L"HOOK vk=%02X の up を抜いた（down を迂回した）", vk);
                return 1;
            }
        }
    }
    return CallNextHookEx(g_hook, code, wp, lp);
}

// ============ TSF の立ち上げ ============
void initTsf(HWND hwnd) {
    HRESULT hr = CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_tm));
    logf(L"TSF CoCreateInstance(ThreadMgr) 0x%08X", hr);
    if (FAILED(hr)) return;
    hr = g_tm->Activate(&g_cid); logf(L"TSF Activate 0x%08X", hr);
    if (FAILED(hr)) { g_tm.Reset(); return; }
    hr = g_tm.As(&g_feed); logf(L"TSF QI ITfConfigureSystemKeystrokeFeed 0x%08X", hr);
    // 供給を止めるかは方式で決める（setMode。既定は自然）
    ComPtr<TextStore> store = Microsoft::WRL::Make<TextStore>();
    store->hwnd = hwnd; store->cb.onCommit = onCommit; store->cb.onComposition = onCompositionChanged;
    hr = g_tm->CreateDocumentMgr(&g_dm); logf(L"TSF CreateDocumentMgr 0x%08X", hr);
    if (FAILED(hr)) return;
    TfEditCookie ec = TF_INVALID_EDIT_COOKIE;
    hr = g_dm->CreateContext(g_cid, 0, static_cast<ITextStoreACP2*>(store.Get()), &g_ctx, &ec); logf(L"TSF CreateContext 0x%08X", hr);
    if (FAILED(hr)) return;
    hr = g_dm->Push(g_ctx.Get()); logf(L"TSF Push 0x%08X", hr);
    ComPtr<ITfDocumentMgr> prev;
    hr = g_tm->AssociateFocus(hwnd, g_dm.Get(), &prev); logf(L"TSF AssociateFocus 0x%08X", hr);
    g_storeIface = static_cast<ITextStoreACP2*>(store.Get());
    g_store = store.Get();
    hr = g_tm.As(&g_ksm); logf(L"TSF QI ITfKeystrokeMgr 0x%08X", hr);
    // 読むだけ: IME の開閉の区画（書かない）
}
bool imeOpenNow(bool& known) {
    known = false;
    if (!g_tm) return false;
    // 読むだけ（書かない）。スレッドの区画、無ければ全体の区画。
    ComPtr<ITfCompartmentMgr> mgrs[2];
    g_tm.As(&mgrs[0]);
    g_tm->GetGlobalCompartment(&mgrs[1]);
    for (auto& mgr : mgrs) {
        if (!mgr) continue;
        ComPtr<ITfCompartment> comp; if (FAILED(mgr->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, &comp))) continue;
        VARIANT v; VariantInit(&v);
        if (comp->GetValue(&v) == S_OK && v.vt == VT_I4) { known = true; return v.lVal != 0; }
        VariantClear(&v);
    }
    return false;
}
void shutdownTsf() {
    if (!g_tm) return;
    if (g_feed && g_feedDisabled) { g_feed->EnableSystemKeystrokeFeed(); g_feedDisabled = false; }
    if (g_dm) { ComPtr<ITfDocumentMgr> prev; g_tm->AssociateFocus(g_hwnd, nullptr, &prev); g_dm->Pop(TF_POPF_ALL); }
    g_ksm.Reset(); g_ctx.Reset(); g_dm.Reset(); g_feed.Reset(); g_store = nullptr; g_storeIface.Reset();
    g_tm->Deactivate(); g_tm.Reset();
}

// ============ 描画（Direct2D／DirectWrite） ============
ComPtr<ID2D1Factory> g_d2d;
ComPtr<IDWriteFactory> g_dw;
ComPtr<ID2D1HwndRenderTarget> g_rt;
ComPtr<IDWriteTextFormat> g_fmt, g_fmtBig, g_fmtMid;

void ensureRt(HWND hwnd) {
    if (g_rt) return;
    RECT rc; GetClientRect(hwnd, &rc);
    float dpi = static_cast<float>(GetDpiForWindow(hwnd));
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi, dpi);
    g_d2d->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(rc.right, rc.bottom)), &g_rt);
}

void paint(HWND hwnd) {
    ensureRt(hwnd);
    if (!g_rt) return;
    g_rt->BeginDraw();
    g_rt->Clear(D2D1::ColorF(0xFFFFFF));
    D2D1_SIZE_F sz = g_rt->GetSize();
    ComPtr<ID2D1SolidColorBrush> ink, dim, hi, red, green, amber;
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0x1A1A1A), &ink);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0x707070), &dim);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0x0B57D0), &hi);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0xC62828), &red);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0x2E7D32), &green);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0xB26A00), &amber);
    float x = 20, y = 14, w = sz.width - 40;
    auto line = [&](const std::wstring& s, IDWriteTextFormat* f, ID2D1Brush* b, float h) {
        g_rt->DrawTextW(s.c_str(), static_cast<UINT32>(s.size()), f, D2D1::RectF(x, y, x + w, y + h), b);
        y += h;
    };
    bool known = false; bool open = imeOpenNow(known);
    line(L"B7 の試作: IME の保留（中核はわざと 1 件 " + std::to_wstring(CORE_DELAY_MS) + L" ms 遅らせてある）", g_fmtMid.Get(), ink.Get(), 30);
    line(std::wstring(L"1. 日本語入力をオンにしておく（全部の窓で共通。いま: ") + (known ? (open ? L"オン" : L"オフ ← オンにしてください") : L"読めない。タスクバーの「あ」で確かめて") + L"）",
         g_fmt.Get(), known && !open ? red.Get() : ink.Get(), 26);
    line(L"2. 下の順に打つ。反応が遅いのは正常。画面を待たずに続けて打つ（Ctrl はそのキーを押したまま）:", g_fmt.Get(), ink.Get(), 26);
    const wchar_t* steps[4] = {
        L"①  n i h o n g o  →  Space（変換）→  Enter（確定）",
        L"②  C-x  b   （Ctrl を押したまま x、Ctrl を離して b）",
        L"③  C-u  4  a  →  Enter   （a は IME へ。あ が 4 つ入る）",
        L"④  C-x  b  のすぐ後に  n i h o n  →  Space  →  Enter",
    };
    int curStep = g_expIdx < kExpectN ? kExpect[g_expIdx].step : 5;
    for (int i = 0; i < 4; ++i) {
        int st = i + 1;
        std::wstring mark = st < curStep ? L"✓ " : (st == curStep && g_verdict == Verdict::Running ? L"▶ " : L"   ");
        line(L"    " + mark + steps[i], g_fmt.Get(), st < curStep ? green.Get() : (st == curStep ? hi.Get() : ink.Get()), 26);
    }
    line(L"3. 結果が下に大きく出ます。Esc か閉じるボタンで終わり。F5 でやり直し。F6 で方式を切り替え（切り替えるとやり直し）。", g_fmt.Get(), ink.Get(), 30);

    // 状態
    std::wstring st = L"中核の待ち " + std::to_wstring(g_posted - g_acked) + L" 件（待ちの間はキーを取り出さない）／ 保留した打鍵 " + std::to_wstring(g_heldTotal) +
                      L" ／ 写し: " + (g_snap.prefix ? L"C-x の途中" : (g_snap.argPending ? L"C-u の途中 " + g_snap.argDigits : L"—"));
    line(st, g_fmt.Get(), dim.Get(), 24);
    st = std::wstring(L"方式（F6 で切り替え）: ") + modeName();
    line(st, g_fmt.Get(), dim.Get(), 26);

    // 本文と未確定
    y += 4;
    line(L"本文（中核）:", g_fmt.Get(), dim.Get(), 24);
    std::wstring body = g_snap.body;
    for (auto& c : body) if (c == L'\n') c = L'⏎';
    std::wstring all = body + g_comp;
    ComPtr<IDWriteTextLayout> lay;
    g_dw->CreateTextLayout(all.c_str(), static_cast<UINT32>(all.size()), g_fmtMid.Get(), w, 40, &lay);
    if (lay) {
        if (!g_comp.empty()) lay->SetUnderline(TRUE, DWRITE_TEXT_RANGE{static_cast<UINT32>(body.size()), static_cast<UINT32>(g_comp.size())});
        g_rt->DrawTextLayout(D2D1::Point2F(x, y), lay.Get(), ink.Get());
    }
    y += 44;

    // 判定
    std::wstring big; ID2D1Brush* b = dim.Get();
    switch (g_verdict) {
    case Verdict::Running: big = L"…"; break;
    case Verdict::Pass: big = L"PASS"; b = green.Get(); break;
    case Verdict::Fail: big = L"FAIL"; b = red.Get(); break;
    case Verdict::Undecided: big = L"未判定"; b = amber.Get(); break;
    case Verdict::Typo: big = L"打ち間違い"; b = amber.Get(); break;
    }
    line(big, g_fmtBig.Get(), b, 64);
    if (!g_verdictLine.empty()) line(g_verdictLine, g_fmt.Get(), b, 52);
    if (g_verdict != Verdict::Running) line(L"記録は %TEMP%\\nem-proto-ime.log。結果は貼らなくてよい（アシスタントが記録を読む）。", g_fmt.Get(), dim.Get(), 26);
    HRESULT ehr = g_rt->EndDraw();
    if (g_selftest || g_smoke) logf(L"PAINT EndDraw 0x%08X size %.0fx%.0f", ehr, sz.width, sz.height);
    if (ehr == D2DERR_RECREATE_TARGET) g_rt.Reset();
}

// ============ 自己検査（窓を出さない・フックも KeyDown も使わない） ============
std::vector<RawKey> g_script;
size_t g_scriptPos = 0;
void buildScript() {
    auto raw = [&](UINT vk, UINT scan, bool down) {
        LPARAM lp = static_cast<LPARAM>((scan & 0xFF) << 16) | 1;
        if (!down) lp |= (1LL << 30) | (1LL << 31);
        g_script.push_back({vk, lp, down, false, false, 0, L"selftest"});
    };
    auto key = [&](UINT vk, UINT scan, bool ctrl = false) {
        if (ctrl) raw(VK_CONTROL, 0x1D, true);   // Ctrl も本物と同じくメッセージで置く
        raw(vk, scan, true); raw(vk, scan, false);
        if (ctrl) raw(VK_CONTROL, 0x1D, false);
    };
    auto word = [&](const char* s) {
        for (; *s; ++s) {
            char c = *s;
            UINT scan = 0;
            for (UINT sc = 1; sc < 0x40; ++sc) if (usAscii(sc, false) == static_cast<wchar_t>(c)) { scan = sc; break; }
            key(static_cast<UINT>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c), scan);
        }
    };
    word("nihongo"); key(VK_SPACE, 0x39); key(VK_RETURN, 0x1C);
    key('X', 0x2D, true); word("b");
    key('U', 0x16, true); word("4"); word("a"); key(VK_RETURN, 0x1C);
    key('X', 0x2D, true); word("b"); word("nihon"); key(VK_SPACE, 0x39); key(VK_RETURN, 0x1C);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CORE_DONE: {
        auto* d = reinterpret_cast<CoreDone*>(lp);
        g_acked++;
        g_snap = d->snap;
        logf(L"CORE-> %s ⇒ %s（待ち %d）", describe(d->ev).c_str(), d->outcome.c_str(), g_posted - g_acked);
        if (!g_resetPending) matchCoreEvent(*d);
        applyResetIfIdle();
        delete d;
        if (!corePending()) g_lastGateOpenTick = GetTickCount();
        redraw();
        return 0;
    }
    case WM_TIMER:
        if (wp == 1 && g_selftest) {
            if (g_scriptPos < g_script.size()) {
                // 自分の窓（非表示）へキーのメッセージを置く。SendInput ではない。「物理」の押下は偽の表で持つ
                RawKey k = g_script[g_scriptPos++];
                if (k.vk < 256) g_fakePhys[k.vk] = k.down;
                PostMessageW(g_hwnd, k.down ? WM_KEYDOWN : WM_KEYUP, k.vk, k.lp);
            }
        } else if (wp == 2) { setVerdict(Verdict::Undecided, L"自己検査が時間内に終わらなかった"); }
        return 0;
    case WM_SETFOCUS:
        g_ctrl = GetKeyState(VK_CONTROL) < 0; g_shift = GetKeyState(VK_SHIFT) < 0;
        if (g_tm && g_dm) g_tm->SetFocus(g_dm.Get());
        redraw(); return 0;
    case WM_KILLFOCUS: g_ctrl = g_shift = false; redraw(); return 0;
    case WM_ACTIVATEAPP: redraw(); return 0;
    case WM_SIZE: if (g_rt) g_rt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp))); redraw(); return 0;
    case WM_DPICHANGED: { g_rt.Reset(); auto* r = reinterpret_cast<RECT*>(lp); SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(hwnd, &ps); paint(hwnd); EndPaint(hwnd, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    std::wstring args = cmd ? cmd : L"";
    g_selftest = args.find(L"--selftest") != std::wstring::npos;
    g_noHold = args.find(L"--selftest-nohold") != std::wstring::npos;
    bool startFeed = args.find(L"--feed") != std::wstring::npos || g_selftest;
    QueryPerformanceFrequency(&g_qpf); QueryPerformanceCounter(&g_t0);
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    bool smoke = args.find(L"--smoke") != std::wstring::npos;
    g_smoke = smoke;
    std::wstring logPath = std::wstring(tmp) + (g_selftest || smoke ? L"nem-proto-ime-selftest.log" : L"nem-proto-ime.log");
    // 前の記録は時刻つきの名前に退避してから新しく作る。窓を開いたままでもほかのプロセスが読めるように開く。
    if (GetFileAttributesW(logPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        SYSTEMTIME st; GetLocalTime(&st);
        wchar_t stamp[32];
        swprintf_s(stamp, L"-%04d%02d%02d-%02d%02d%02d.log", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::wstring moved = logPath.substr(0, logPath.size() - 4) + stamp;
        MoveFileExW(logPath.c_str(), moved.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    g_log = _wfsopen(logPath.c_str(), L"w, ccs=UTF-8", _SH_DENYWR);
    logf(L"proto-ime 開始 mode=%s 中核の遅れ %d ms", g_selftest ? (g_noHold ? L"selftest-nohold" : L"selftest") : L"window", CORE_DELAY_MS);

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2d.GetAddressOf());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(g_dw.GetAddressOf()));
    g_dw->CreateTextFormat(L"Yu Gothic UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"ja-jp", &g_fmt);
    g_dw->CreateTextFormat(L"Yu Gothic UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 20.0f, L"ja-jp", &g_fmtMid);
    g_dw->CreateTextFormat(L"Yu Gothic UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 52.0f, L"ja-jp", &g_fmtBig);
    if (g_fmt) g_fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = wndProc; wc.hInstance = inst; wc.hCursor = LoadCursorW(nullptr, IDC_IBEAM); wc.lpszClassName = L"NemProtoIme";
    RegisterClassExW(&wc);
    UINT dpi = GetDpiForSystem();
    int W = MulDiv(820, dpi, 96), H = MulDiv(620, dpi, 96);
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"nem proto-ime（B7: IME の保留）", WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, W, H, nullptr, nullptr, inst, nullptr);
    initTsf(g_hwnd);
    std::thread core(coreThread);

    if (args.find(L"--smoke") != std::wstring::npos) {
        // 描画の確かめ: 画面の外に、前面もキー入力も取らずに出し、PrintWindow で BMP に撮って終わる（フックは入れない）。
        SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
        SetWindowPos(g_hwnd, nullptr, -30000, -30000, W, H, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        g_snap.body = L"日本語ああああ"; g_comp = L"にほん"; g_expIdx = 6;
        g_verdict = Verdict::Fail; g_verdictLine = L"手順 ④: 期待 b（英字で中核へ）、実際 確定「ｂ」（例の表示。本当の結果ではない）";
        ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(g_hwnd);
        for (int i = 0; i < 20; ++i) {   // 合成が追いつくのを待つ（300 ms ほど）
            MSG pm; while (PeekMessageW(&pm, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&pm); DispatchMessageW(&pm); }
            Sleep(15);
        }
        InvalidateRect(g_hwnd, nullptr, FALSE); UpdateWindow(g_hwnd);
        Sleep(100);
        RECT rc2; GetClientRect(g_hwnd, &rc2);
        HDC wdc = GetDC(g_hwnd); HDC mdc = CreateCompatibleDC(wdc);
        BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = rc2.right; bi.bmiHeader.biHeight = -rc2.bottom;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr; HBITMAP bmp = CreateDIBSection(wdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ old = SelectObject(mdc, bmp);
        BOOL ok = PrintWindow(g_hwnd, mdc, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
        GdiFlush();
        std::wstring out = std::wstring(tmp) + L"nem-proto-ime-smoke.bmp";
        FILE* f = nullptr; _wfopen_s(&f, out.c_str(), L"wb");
        if (f && bits) {
            DWORD sz = rc2.right * rc2.bottom * 4;
            BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + sz), 0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
            fwrite(&fh, sizeof(fh), 1, f); fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, f); fwrite(bits, 1, sz, f); fclose(f);
        }
        logf(L"SMOKE PrintWindow=%d → %s", ok, out.c_str());
        SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); ReleaseDC(g_hwnd, wdc);
        DestroyWindow(g_hwnd);
    } else if (g_selftest) {
        // 窓は出さない。フックは入れず、方式は「渡す」で偽の IME へ。キーのメッセージは自分の窓へ置いて、同じループで取り出す。
        setMode(Mode::Feed);
        buildScript();
        SetTimer(g_hwnd, 1, 40, nullptr);
        SetTimer(g_hwnd, 2, 40000, nullptr);
    } else {
        setMode(startFeed ? Mode::Feed : Mode::Natural);
        g_hook = SetWindowsHookExW(WH_KEYBOARD, keyboardHook, nullptr, GetCurrentThreadId());
        logf(L"HOOK WH_KEYBOARD %s", g_hook ? L"OK" : L"失敗");
        ShowWindow(g_hwnd, SW_SHOWNORMAL);
        UpdateWindow(g_hwnd);
    }

    // 1 つのメッセージループ。中核の待ちの間はキーのメッセージ（WM_KEYFIRST〜WM_KEYLAST）を取り出さずにキューに残す。
    // 待つときは、待ちの間は QS_KEY を起床の条件から外す（残ったキー入力で空回りしない）。
    MSG m{};
    int rc = 0;
    for (;;) {
        bool got = false, isKey = false;
        if (PeekMessageW(&m, nullptr, 0, WM_KEYFIRST - 1, PM_REMOVE) || PeekMessageW(&m, nullptr, WM_KEYLAST + 1, 0xFFFFFFFF, PM_REMOVE)) {
            got = true;
        } else if (!gateClosed() && PeekMessageW(&m, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_NOREMOVE)) {
            // 取り出す前に、このキーが待たされたか・もう離されたかを決める（フックもこれを使う）
            UINT pvk = static_cast<UINT>(m.wParam);
            g_cur = RawKey{};
            g_cur.held = g_lastGateOpenTick != 0 && static_cast<LONG>(m.time - g_lastGateOpenTick) < 0;
            bool phys = g_selftest ? (pvk < 256 && g_fakePhys[pvk]) : ((GetAsyncKeyState(pvk) & 0x8000) != 0);
            g_cur.released = !phys;
            if (PeekMessageW(&m, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE)) { got = true; isKey = true; }
        }
        if (!got) {
            DWORD mask = gateClosed() ? (QS_ALLINPUT & ~QS_KEY) : QS_ALLINPUT;
            MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, mask, 0);
            continue;
        }
        if (m.message == WM_QUIT) { rc = static_cast<int>(m.wParam); break; }
        if (isKey && (m.message == WM_KEYDOWN || m.message == WM_KEYUP || m.message == WM_SYSKEYDOWN || m.message == WM_SYSKEYUP) && m.hwnd == g_hwnd) {
            UINT vk = static_cast<UINT>(m.wParam);
            bool down = (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN);
            if (vk == VK_PROCESSKEY) {
                // Natural: TSF が自然に処理して食べた打鍵
                logf(L"LOOP VK_PROCESSKEY %s scan=%02X held=%d released=%d", down ? L"down" : L"up", (UINT)((m.lParam >> 16) & 0xFF), g_cur.held, g_cur.released);
                if (down) {
                    g_processKeyCount++;
                    if (g_cur.held) g_heldTotal++;
                    RawKey k{vk, m.lParam, true, g_ctrl, g_shift, nowMs(), L"loop", g_cur.held, g_cur.released};
                    countImeDown(k);
                }
                redraw();
                continue;
            }
            trackModifier(vk, down);
            if (down && handleControlKey(vk)) continue;
            if (vk == VK_F5 || vk == VK_F6) continue;
            if (swallowable(vk, m.lParam)) {
                RawKey k{vk, m.lParam, down, g_ctrl, g_shift, nowMs(), L"loop", g_cur.held, g_cur.released};
                if (down) logf(L"KEY vk=%02X scan=%02X held=%d released=%d 方式=%s", vk, (UINT)((m.lParam >> 16) & 0xFF), k.held, k.released, g_mode == Mode::Natural ? L"自然" : L"渡す");
                dispatchKey(k);
                redraw();
                continue;
            }
            // 修飾・IME の切り替えのキー・Alt つき: Feed では TSF へアプリが渡す。Alt つきは OS に残す
            if (g_mode == Mode::Feed && g_ksm && !g_selftest) {
                BOOL e1 = FALSE, e2 = FALSE;
                if (down) { if (SUCCEEDED(g_ksm->TestKeyDown(m.wParam, m.lParam, &e1)) && e1) g_ksm->KeyDown(m.wParam, m.lParam, &e2); }
                else { if (SUCCEEDED(g_ksm->TestKeyUp(m.wParam, m.lParam, &e1)) && e1) g_ksm->KeyUp(m.wParam, m.lParam, &e2); }
                if (e1 && e2) { logf(L"PASS-THROUGH vk=%02X TSF が食べた", vk); redraw(); continue; }
            }
            if (m.message == WM_SYSKEYDOWN || m.message == WM_SYSKEYUP) TranslateMessage(&m);
            DispatchMessageW(&m);
            continue;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (g_hook) UnhookWindowsHookEx(g_hook);
    { std::lock_guard lk(g_coreMu); g_coreQuit = true; g_coreCv.notify_one(); }
    core.join();
    shutdownTsf();
    g_rt.Reset();
    logf(L"終わり rc=%d 判定=%s", rc, g_verdict == Verdict::Pass ? L"PASS" : g_verdict == Verdict::Fail ? L"FAIL" : g_verdict == Verdict::Undecided ? L"未判定" : g_verdict == Verdict::Typo ? L"打ち間違い" : L"途中");
    if (g_log) fclose(g_log);
    CoUninitialize();
    return rc;
}