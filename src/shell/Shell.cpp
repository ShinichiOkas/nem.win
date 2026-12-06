// UI の薄い窓の層。描くのは中核が出す描画の写し（nem/Snapshot.h）だけ、出すのは入力の列（nem/Input.h）だけ。中核を待たない。
// 内側のメッセージの輪は回さない（GetMessage の輪は 1 つ。メニューと窓の移動の OS の輪を除く）。
//
// 打鍵と IME（実機で通った組・docs/proto-logs/b7-real-ime-1.log）:
//   スレッドの WH_KEYBOARD フック ＋ DisableSystemKeystrokeFeed ＋ ITfKeystrokeMgr。届いた順にすぐ渡す（保留・再生はしない）。
//   英字で中核へ回すか IME へ渡すかは routeRawKey（src/boundary/ShellRules.cpp）の 1 つの関数だけで決める。
//   down を TSF に渡していないキーは up も渡さない。
//
// 環境変数（試験・撮影）:
//   NEM_SHELL_OFFSCREEN=1・NEM_NO_ACTIVATE=1・NEM_SNAPSHOT のどれかで「試験の形」: 窓は画面の外で前面もキー入力も取らない
//   （非アクティブ・タスクバーに出ない・クリックでも前に出ない・メニューを開かない・警告音なし・IME の開閉とクリップボードに触れない）
//   NEM_SNAPSHOT=<path>    描くたびに絵を BMP で書く
//   NEM_TEST_DROP=<UTF-8 の文字のファイル>・NEM_TEST_DROP_FILES=<UTF-8 の 1 行 1 パスのファイル>  起動の 4 秒後（NEM_TEST_DROP_MS=<ミリ秒> で変える）に、受け口へ直接落とす（テキスト・ファイル。DoDragDrop は使わない）
//   NEM_TEST_COMPOSITION   IME の未確定の文字の代わりに見せる文字（testComposition）
//   NEM_SHELL_THEME=dark|light  OS の設定に関わらず、この明暗で描く
//   NEM_TEST_SCALE=<百分率>  試験の形だけ: この拡大率で描く（窓の枠とメニューは OS の実の拡大率のまま）
//   NEM_SHELL_LOG=<path>   打鍵の振り分けと IME の出来事を書く（打った字が残るので、調べる時だけ）
#include "Shell.h"
#include "nem_version.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

#include "ShellDrop.h"
#include "InputMethods.h"
#include "ShellIme.h"
#include "ShellKeys.h"
#include "ShellLaunch.h"
#include "ShellMenuDark.h"
#include "ShellPerf.h"
#include "ShellPlacement.h"
#include "ShellRender.h"
#include "ShellWinRt.h"

namespace nem::shell {

namespace {

constexpr wchar_t kFrameClass[] = L"NemFrame";
constexpr wchar_t kWakeClass[] = L"NemShellWake";
constexpr UINT WM_NEM_SNAPSHOT = WM_APP + 1;
constexpr UINT WM_NEM_TASK = WM_APP + 3;
constexpr UINT WM_NEM_LAUNCH = WM_APP + 4;  // 起動の口（LaunchServer）が受けた要求の列を、UI のスレッドで開く（ShellLaunch.h）
constexpr UINT_PTR kUncloakTimer = 1;
constexpr UINT_PTR kTestDropTimer = 2;
constexpr UINT_PTR kTestCompositionTimer = 3;
constexpr wchar_t kToastAppId[] = L"nem.win";  // ShellIntegration の AppUserModelID と同じ

std::wstring envValue(const wchar_t* name) {
  wchar_t buf[2048];
  const DWORD n = GetEnvironmentVariableW(name, buf, ARRAYSIZE(buf));
  return (n > 0 && n < ARRAYSIZE(buf)) ? std::wstring(buf, n) : std::wstring();
}

bool systemUsesDarkTheme() {
  // 撮影で明暗を選ぶ口（利用者の Windows の設定に触れずに両方の見た目を確かめる）
  const std::wstring forced = envValue(L"NEM_SHELL_THEME");
  if (forced == L"dark") return true;
  if (forced == L"light") return false;
  DWORD value = 1, size = sizeof(value);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                   L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
    return false;
  return value == 0;
}

// メニューは同じコマンドを名前で呼ぶ項目（アクセラレータは付けない・keys §3。右の列は Emacs のキーの表示）
struct MenuEntry {
  const wchar_t* title;  // nullptr は区切り
  const wchar_t* command;
};
struct MenuGroup {
  const wchar_t* title;
  std::vector<MenuEntry> items;
};
// コマンドでない項目（OS の物。mac の「しまう」「nem について」に当たる）
constexpr wchar_t kMenuMinimize[] = L":minimize";
constexpr wchar_t kMenuAbout[] = L":about";
constexpr wchar_t kMenuShare[] = L":share";  // Windows の共有（nem.mac のメニューには無い OS 連携の項目）
const std::vector<MenuGroup>& menuGroups() {
  static const std::vector<MenuGroup> groups = {
      {L"ファイル(&F)",
       {{L"開く…\tC-x C-f", L"find-file"},
        {L"保存\tC-x C-s", L"save-buffer"},
        {L"別名で保存…\tC-x C-w", L"write-file"},
        {L"選択範囲を共有…", kMenuShare},
        {nullptr, nullptr},
        {L"バッファを閉じる\tC-x k", L"kill-buffer"},
        {nullptr, nullptr},
        {L"設定…", L"customize"},
        {nullptr, nullptr},
        {L"nem を終了\tC-x C-c", L"save-buffers-kill-terminal"}}},
      {L"編集(&E)",
       {{L"取り消す\tC-/", L"undo"},
        {nullptr, nullptr},
        {L"カット\tC-w", L"kill-region"},
        {L"コピー\tM-w", L"kill-ring-save"},
        {L"ペースト\tC-y", L"yank"},
        {L"すべてを選択\tC-x h", L"mark-whole-buffer"},
        {nullptr, nullptr},
        {L"検索\tC-s", L"isearch-forward"}}},
      {L"ウインドウ(&W)",
       {{L"上下に分割\tC-x 2", L"split-window-below"},
        {L"左右に分割\tC-x 3", L"split-window-right"},
        {L"次の窓\tC-x o", L"other-window"},
        {L"この窓を閉じる\tC-x 0", L"delete-window"},
        {L"他の窓を閉じる\tC-x 1", L"delete-other-windows"},
        {nullptr, nullptr},
        {L"最小化", kMenuMinimize}}},
      {L"ヘルプ(&H)",
       {{L"nem について", kMenuAbout}}},
  };
  return groups;
}
constexpr UINT kMenuBase = 100;

HMENU buildMenu() {
  HMENU bar = CreateMenu();
  UINT id = kMenuBase;
  for (const auto& g : menuGroups()) {
    HMENU m = CreatePopupMenu();
    for (const auto& e : g.items) {
      if (!e.title) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
      else AppendMenuW(m, MF_STRING, id++, e.title);
    }
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m), g.title);
  }
  return bar;
}

const wchar_t* menuCommand(UINT id) {
  UINT i = kMenuBase;
  for (const auto& g : menuGroups())
    for (const auto& e : g.items)
      if (e.title && i++ == id) return e.command;
  return nullptr;
}

}  // namespace

struct Shell::Impl {
  struct FrameWindow {
    Impl* owner = nullptr;
    HWND hwnd = nullptr;
    FrameId id{};  // 0 は最初の写しが来る前の窓
    Surface surface;
    std::wstring title;
    D2D1_RECT_F caret{4, 4, 6, 20};
    int rows = 0, cols = 0;
    int buttonDown = -1;
    POINT pressPoint{};   // 押した所（これより動くまでドラッグにしない）
    bool dragging = false;
    WindowId pressWindow{};  // 押した窓（ドラッグはこの中に寄せる）
    bool regionPress = false;  // 領域の中を押した（引けば外へのドラッグ、そのまま離せば普通のクリック）
    LPARAM regionPressAt = 0;
    WPARAM regionPressKeys = 0;
    int wheelRemainder = 0;  // 1 刻みに満たないホイールの残り（タッチパッド）
    int hwheelRemainder = 0;
    bool primary = false;    // 最初の窓（位置と大きさを覚える）
    bool cloaked = false;
    wchar_t highSurrogate = 0;
  };

  explicit Impl(input::Inbox& in) : inbox(in) {}

  input::Inbox& inbox;
  Renderer renderer;
  Ime ime;
  Composition composition;
  std::vector<std::unique_ptr<FrameWindow>> frames;
  FrameWindow* focused = nullptr;
  FrameId currentFrame{};

  std::mutex mutex;
  view::SnapshotPtr pending;  // mutex の下
  bool wakePosted = false;    // mutex の下
  std::atomic<HWND> wake{nullptr};
  view::SnapshotPtr current;  // UI のスレッドだけ

  std::thread deviceThread;
  std::atomic<bool> deviceReady{false};
  HHOOK hook = nullptr;
  bool inMenu = false;  // メニューか窓の移動の OS の輪の中（打鍵を取らない）
  bool f10Pressed = false;
  bool draggingOut = false;  // 自分から外へドラッグしている間（自分の窓に落ちた物は入れない）
  bool downSwallowed[256] = {};
  bool downToIme[256] = {};
  input::Seq seq = 0;
  input::Seq lastPushed = 0;
  bool offscreen = false;
  std::vector<std::function<void()>> tasks;  // mutex の下（ほかのスレッドから UI で行う事）
  std::wstring osDumpPath;                   // NEM_OS_DUMP
  bool rememberPlacement = false;  // 試験の形では読み書きしない（確かめる時は NEM_TEST_WINDOW_STATE=1 と LOCALAPPDATA を分ける）
  bool dark = false;
  bool exiting = false;
  std::wstring launchName;  // 起こし用の窓の題（2 つ目の起動が探す名前。空なら受けない）
  std::function<void(const std::string&)> launchHandler;
  std::unique_ptr<LaunchServer> launchServer;  // 本人だけが開けるパイプの受け口（cli.md §7 の 4）
  std::mutex launchMutex;
  std::string launchSlot;  // 受け口のスレッドから UI のスレッドへ渡す 1 通（launchMutex の下）
  bool launchHas = false;
  std::wstring capturePath;
  FILE* log = nullptr;
  ShellPerf perf;  // 速さの測定の口（NEM_PERF_LOG・試験の形だけ）

  static Impl* instance;

  void trace(const wchar_t* fmt, ...) {
    if (!log) return;
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    fwprintf(log, L"%10llu %s\n", GetTickCount64(), buf);
    fflush(log);
  }

  input::Seq nextSeq() { return lastPushed = ++seq; }

  FrameWindow* find(HWND hwnd) {
    for (auto& f : frames)
      if (f->hwnd == hwnd) return f.get();
    return nullptr;
  }

  const view::FrameView* viewOf(const FrameWindow& f) const {
    if (!current) return nullptr;
    for (const auto& v : current->frames)
      if (v.id == f.id) return &v;
    return nullptr;
  }

  void waitDevice() {
    if (deviceThread.joinable()) deviceThread.join();
    if (!renderer.hasDevice()) renderer.createDevice();
  }

  // ---- 描画
  void render(FrameWindow& f) {
    if (exiting || IsIconic(f.hwnd)) return;
    // 最初の写しが来る前は装置を待たない（起動で中核を並べて立ち上げられるように。窓は隠してある）
    if (!current && !deviceReady.load() && f.cloaked) return;
    waitDevice();
    const view::FrameView* v = viewOf(f);
    D2D1_RECT_F caret = f.caret;
    const Composition empty;
    const Composition& comp = (&f == focused || frames.size() == 1) ? composition : empty;
    const wchar_t* capture = (!capturePath.empty() && v) ? capturePath.c_str() : nullptr;
    const unsigned long long drawBegin = perf.on() ? ShellPerf::now() : 0;
    if (!renderer.draw(f.surface, f.hwnd, v, comp, &caret, capture)) {
      // 装置を失った: 作り直して 1 回だけ描き直す
      for (auto& w : frames) w->surface = Surface{};
      renderer.releaseDevice();
      if (!renderer.createDevice()) return;
      renderer.draw(f.surface, f.hwnd, v, comp, &caret, capture);
    }
    if (perf.on() && v) perf.drawn(current->input.processedSeq, drawBegin, f.title);
    const bool moved = caret.left != f.caret.left || caret.top != f.caret.top;
    f.caret = caret;
    if (moved && ime.composing()) ime.layoutChanged();
    if (v) uncloak(f);
  }
  void renderAll() {
    for (auto& f : frames) render(*f);
  }
  void uncloak(FrameWindow& f) {
    if (!f.cloaked) return;
    BOOL off = FALSE;
    DwmSetWindowAttribute(f.hwnd, DWMWA_CLOAK, &off, sizeof(off));
    f.cloaked = false;
  }

  // ---- 大きさ（行と 'M' の幅の桁。最後の 1 行はミニバッファ／エコー）
  void sendResize(FrameWindow& f, bool always) {
    if (IsIconic(f.hwnd)) return;
    RECT rc{};
    GetClientRect(f.hwnd, &rc);
    const float scale = 96.0f / static_cast<float>(windowDpi(f.hwnd));
    const Metrics& m = renderer.metrics();
    const float width = rc.right * scale, height = rc.bottom * scale;
    const float area = height - m.minibufferHeight();
    const int rows = std::max(2, static_cast<int>(std::floor((area - (m.modeHeight() - m.lineHeight)) / m.lineHeight)) + 1);
    const int cols = std::max(10, static_cast<int>(std::floor((width - 8) / m.charWidth)));
    if (!always && rows == f.rows && cols == f.cols) return;
    f.rows = rows;
    f.cols = cols;
    inbox.push(input::ResizeEvent{nextSeq(), f.id, rows, cols});
  }

  // ---- 窓
  FrameWindow* createFrame(FrameId id) {
    auto f = std::make_unique<FrameWindow>();
    f->owner = this;
    f->id = id;
    FrameWindow* p = f.get();
    frames.push_back(std::move(f));
    const UINT dpi = testDpi() ? testDpi() : GetDpiForSystem();
    // 中身の大きさは nem.mac と同じ 900×700（論理画素。AppDelegate の openWindow）
    RECT rc{0, 0, MulDiv(900, dpi, 96), MulDiv(700, dpi, 96)};
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    const DWORD ex = offscreen ? (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW) : 0;
    AdjustWindowRectExForDpi(&rc, style, TRUE, ex, GetDpiForSystem());  // 枠とメニューは OS が実の拡大率で描く
    int width = rc.right - rc.left, height = rc.bottom - rc.top;
    RECT work{};
    if (!testDpi() && SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
      width = std::min<int>(width, work.right - work.left);
      height = std::min<int>(height, work.bottom - work.top);
    }
    // 最初の窓は既定の大きさとプライマリ画面の中央（docs/osdepend/files-state.md §1.9。試験で NEM_TEST_WINDOW_STATE=1 のときだけ復元）。2 つ目からは OS がずらして重ねる。
    p->primary = id.v == 0;
    int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
    WINDOWPLACEMENT saved{};
    const bool restore = p->primary && rememberPlacement && loadWindowPlacement(&saved, !offscreen);
    if (offscreen) {
      x = y = -32000;
      if (restore) {
        width = saved.rcNormalPosition.right - saved.rcNormalPosition.left;
        height = saved.rcNormalPosition.bottom - saved.rcNormalPosition.top;
      }
    } else if (p->primary && work.right > work.left) {
      x = work.left + (work.right - work.left - width) / 2;
      y = work.top + (work.bottom - work.top - height) / 2;
    }
    HWND hwnd = CreateWindowExW(ex, kFrameClass, L"nem", style, x, y, width, height, nullptr, buildMenu(),
                                GetModuleHandleW(nullptr), p);
    if (!hwnd) {
      frames.pop_back();
      return nullptr;
    }
    applyTitleBarTheme(hwnd);
    BOOL on = TRUE;
    p->cloaked = SUCCEEDED(DwmSetWindowAttribute(hwnd, DWMWA_CLOAK, &on, sizeof(on)));
    if (p->cloaked) SetTimer(hwnd, kUncloakTimer, 1500, nullptr);  // 写しが来なくても隠れたままにしない
    registerDrop(*p);
    ime.attach(hwnd);
    if (restore && !offscreen) SetWindowPlacement(hwnd, &saved);  // 最大化もここで戻る
    else ShowWindow(hwnd, offscreen ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
    return p;
  }

  void rememberFrame(const FrameWindow& f) {
    if (f.primary && rememberPlacement && f.hwnd) saveWindowPlacement(f.hwnd);
  }

  void destroyFrame(size_t index) {
    std::unique_ptr<FrameWindow> f = std::move(frames[index]);
    frames.erase(frames.begin() + static_cast<std::ptrdiff_t>(index));
    if (focused == f.get()) focused = nullptr;
    rememberFrame(*f);
    f->surface = Surface{};
    RevokeDragDrop(f->hwnd);
    SetWindowLongPtrW(f->hwnd, GWLP_USERDATA, 0);
    DestroyWindow(f->hwnd);
  }

  void applyTitleBarTheme(HWND hwnd) {
    BOOL use = (current ? current->dark : dark) ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &use, sizeof(use));
    setMenuTheme(use != FALSE);
    DrawMenuBar(hwnd);
  }

  void quit() {
    if (exiting) return;
    exiting = true;
    while (!frames.empty()) destroyFrame(frames.size() - 1);
    PostQuitMessage(0);
  }

  // ---- 写し
  void applySnapshot() {
    view::SnapshotPtr next;
    {
      std::lock_guard<std::mutex> lock(mutex);
      wakePosted = false;
      next = std::move(pending);
      pending.reset();
    }
    if (!next || exiting) return;
    const bool darkChanged = !current || current->dark != next->dark;
    current = std::move(next);
    if (current->exit) {
      quit();
      return;
    }
    // 窓を作る・壊す間に OS の輪が回ると、この関数にもう一度入って current が替わりうる。回している写しは手元で持つ
    const view::SnapshotPtr snap = current;
    const bool fontChanged = renderer.setStyle(snap->fontFamily, snap->fontSizePt, snap->faces, snap->dark);

    // 最初の窓は、最初の写しの最初のフレームを受け持つ
    bool adopted = false;
    if (!snap->frames.empty() && frames.size() == 1 && frames[0]->id.v == 0) {
      frames[0]->id = snap->frames[0].id;
      adopted = true;
    }
    for (const auto& v : snap->frames) {
      const bool have = std::any_of(frames.begin(), frames.end(), [&](const auto& f) { return f->id == v.id; });
      if (!have) {
        if (FrameWindow* f = createFrame(v.id)) sendResize(*f, true);
      }
    }
    if (!snap->frames.empty()) {
      for (size_t i = frames.size(); i-- > 0;) {
        const FrameId id = frames[i]->id;
        const bool wanted = std::any_of(snap->frames.begin(), snap->frames.end(),
                                        [&](const auto& v) { return v.id == id; });
        if (!wanted) destroyFrame(i);
      }
    }
    for (auto& f : frames) {
      if (adopted || fontChanged) sendResize(*f, true);
      if (darkChanged) applyTitleBarTheme(f->hwnd);
      if (const view::FrameView* v = viewOf(*f)) {
        const std::wstring title = v->title.empty() ? L"nem" : v->title;
        if (title != f->title) {
          f->title = title;
          SetWindowTextW(f->hwnd, title.c_str());
        }
      }
    }
    // 今のフレームが移ったら（C-x 5 o など）その窓を前へ。nem が前面の時だけ
    FrameId now{};
    for (const auto& v : current->frames)
      if (v.current) now = v.id;
    if (now.v != 0 && now != currentFrame) {
      currentFrame = now;
      const HWND front = GetForegroundWindow();
      if (!offscreen && front && find(front)) {
        for (auto& f : frames)
          if (f->id == now && f->hwnd != front) SetForegroundWindow(f->hwnd);
      }
    }
    syncAsciiOnly();
    renderAll();
  }

  // keys §7.2: 英字だけの問いの間は IME を閉じる（前面の窓だけ。試験・撮影では利用者の入力の状態に触れない）
  void syncAsciiOnly() {
    if (offscreen || !current) return;
    if (focused && GetForegroundWindow() == focused->hwnd) ime.setAsciiOnly(current->input.wantsASCIIInput);
  }

  input::ImeView imeView() const {
    input::ImeView v;
    if (current) {
      v.processedSeq = current->input.processedSeq;
      v.keySequencePending = current->input.keySequencePending;
      v.prefixArgPending = current->input.prefixArgPending;
      v.wantsASCIIInput = current->input.wantsASCIIInput;
      v.terminalCharMode = current->input.terminalCharMode;
    }
    return v;
  }

  // ---- 打鍵
  void onKeyDown(FrameWindow& f, const input::RawKey& k, LPARAM lp) {
    const input::ImeView view = imeView();
    const bool composing = ime.composing();
    const UINT vk = k.vk & 0xFF;
    downToIme[vk] = false;
    if (input::routeRawKey(k, view, lastPushed, composing) == input::Route::KeyToCore) {
      const std::wstring name = keyNameFor(k, view);
      if (!name.empty()) {
        trace(L"down vk=%02X -> 中核へキー %s", vk, name.c_str());
        inbox.push(input::KeyEvent{nextSeq(), f.id, name});
        return;
      }
    }
    downToIme[vk] = true;
    const bool eaten = ime.keyDown(k.vk, lp);
    trace(L"down vk=%02X -> IME へ eaten=%d composing=%d→%d", vk, eaten, composing, ime.composing());
    if (eaten) return;
    if (composing) return;  // 変換中の打鍵はエディタに渡さない（keys §2.1 の 1）
    const std::wstring text = typedText(k.vk, k.scanCode);
    if (!text.empty()) {
      trace(L"  IME が食べず中核へ字 %s", text.c_str());
      inbox.push(input::TextEvent{nextSeq(), f.id, text});
    }
  }

  // 字と名前のキーの打鍵 1 つ（フックと、フックを通らなかった時の輪の両方がここを通る）。取ったら true。
  bool takeKey(FrameWindow& f, UINT vk, LPARAM lp, bool down) {
    if (down) {
      const input::RawKey k = makeRawKey(vk, lp);
      const bool win = GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0;
      if (isOsReservedKey(k, win)) {
        if (vk == VK_F10) f10Pressed = true;
        downSwallowed[vk] = false;
        return false;
      }
      downSwallowed[vk] = true;
      onKeyDown(f, k, lp);
      return true;
    }
    if (!downSwallowed[vk]) return false;
    downSwallowed[vk] = false;
    if (downToIme[vk]) {  // down を TSF に渡していないキーは up も渡さない
      downToIme[vk] = false;
      ime.keyUp(vk, lp);
    }
    return true;
  }

  static LRESULT CALLBACK keyboardHook(int code, WPARAM wp, LPARAM lp) {
    Impl* p = instance;
    if (code == HC_ACTION && p && !p->inMenu && !p->exiting) {
      FrameWindow* f = p->find(GetFocus());
      if (!f && p->offscreen && !p->frames.empty()) f = p->frames.front().get();
      const UINT vk = static_cast<UINT>(wp) & 0xFF;
      const bool down = ((lp >> 31) & 1) == 0;
      if (f && !isModifierKeyVk(vk) && !isImeModeKeyVk(vk) && p->takeKey(*f, vk, lp, down))
        return 1;  // 捨てる（輪にも TranslateMessage にも行かない）
    }
    return CallNextHookEx(p ? p->hook : nullptr, code, wp, lp);
  }

  // ---- マウス
  void sendMouse(FrameWindow& f, input::MouseEvent::Kind kind, int button, LPARAM lp, WPARAM wp, int wheel,
                 bool horizontal = false) {
    const view::FrameView* v = viewOf(f);
    if (!v) return;
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (kind == input::MouseEvent::Kind::Wheel) ScreenToClient(f.hwnd, &pt);
    RECT rc{};
    GetClientRect(f.hwnd, &rc);
    const float scale = 96.0f / static_cast<float>(windowDpi(f.hwnd));
    float x = pt.x * scale, y = pt.y * scale;
    const float width = rc.right * scale, height = rc.bottom * scale;
    if (kind == input::MouseEvent::Kind::Drag || kind == input::MouseEvent::Kind::Up) {  // 窓の外へ引いても押した窓の端に寄せる
      D2D1_RECT_F r{};
      if (renderer.windowRect(*v, f.pressWindow, width, height, &r)) {
        x = std::clamp(x, r.left, std::max(r.left, r.right - 1.0f));
        y = std::clamp(y, r.top, std::max(r.top, r.bottom - renderer.metrics().modeHeight() - 1.0f));
      }
    }
    const Hit hit = renderer.hitTest(*v, x, y, width, height);
    if (!hit.inWindow) return;
    if (kind == input::MouseEvent::Kind::Down || kind == input::MouseEvent::Kind::DoubleClick) f.pressWindow = hit.window;
    input::MouseEvent e;
    e.seq = nextSeq();
    e.frame = f.id;
    e.window = hit.window;
    e.kind = kind;
    e.button = button;
    if (GetKeyState(VK_CONTROL) < 0) e.modifiers += L"C-";
    if (GetKeyState(VK_MENU) < 0) e.modifiers += L"M-";
    if (horizontal || (wp & MK_SHIFT) || GetKeyState(VK_SHIFT) < 0) e.modifiers += L"S-";  // 横ホイールは Shift+ホイールと同じ
    e.lineIndex = hit.lineIndex;
    e.grapheme = hit.grapheme;
    e.column = hit.column;
    e.wheelDelta = wheel;
    e.snapshotVersion = current ? current->version : 0;
    inbox.push(e);
  }

  // ---- メニュー（同じコマンドを名前で呼ぶ・AD-1）
  void onMenu(FrameWindow& f, const wchar_t* name) {
    if (wcscmp(name, kMenuMinimize) == 0) {
      if (!offscreen) ShowWindow(f.hwnd, SW_MINIMIZE);
      return;
    }
    if (wcscmp(name, kMenuAbout) == 0) {
      showAbout(f.hwnd);
      return;
    }
    // 共有もほかの項目と同じに、コマンド（share-region）を名前で呼ぶ。端末の char モードの貼り付けは yank の本体が解決する（AD-1）
    const std::wstring command = wcscmp(name, kMenuShare) == 0 ? std::wstring(L"share-region") : std::wstring(name);
    ime.commitComposition();
    Value args;
    args.kind = Value::Kind::Object;
    inbox.push(input::CommandEvent{nextSeq(), f.id, command, args, true});
  }

  void showAbout(HWND owner) {
    if (offscreen) return;
    MSGBOXPARAMSW box{sizeof(box)};
    box.hwndOwner = owner;
    box.hInstance = GetModuleHandleW(nullptr);
    box.lpszText = L"nem " NEM_VERSION L"（nem.win）\nWindows ネイティブの Emacs 系エディタ";
    box.lpszCaption = L"nem について";
    box.dwStyle = MB_OK | MB_USERICON;
    box.lpszIcon = MAKEINTRESOURCEW(1);
    inMenu = true;  // この間の打鍵は OS の物
    MessageBoxIndirectW(&box);
    inMenu = false;
  }

  // ---- Windows のシャットダウン・サインアウト・更新の再起動（W-29）
  // 保存していないファイルがあれば理由を OS に登録して FALSE（OS の「終了を妨げているアプリ」の画面に出て、利用者が選ぶ）。
  // ここでは尋ねない・窓を出さない・中核を待たない（最新の写しで答える）。取りやめて戻った利用者にはエコー領域の理由が残る。
  BOOL onQueryEndSession(FrameWindow& f) {
    view::SnapshotPtr latest;  // 届いていて未反映の写しがあればそれで答える（ここでは取り込まない: 窓が消えうる）
    {
      std::lock_guard<std::mutex> lock(mutex);
      latest = pending ? pending : current;
    }
    ShutdownBlockReasonDestroy(f.hwnd);  // 前の理由を捨てて作り直す（無ければ何もしない）
    if (!latest || latest->exit) return TRUE;  // exit は保存するか捨てると答えた後
    const std::wstring& reason = latest->sessionEndBlockReason;
    if (reason.empty()) return TRUE;
    const bool registered = ShutdownBlockReasonCreate(f.hwnd, reason.c_str()) != 0;
    inbox.push(input::NoticeEvent{nextSeq(), (registered ? L"Windows の終了を止めました。" : L"Windows に終了を止める理由を登録できません。") + reason});
    return FALSE;
  }

  // ---- 2 つ目の起動から届いた要求（起動の口）
  LRESULT onLaunch() {
    // 渡し口は 1 通ずつ（受け口のスレッドが SendMessage で待つ）。ほかのプロセスがこのメッセージを送っても、受け口が置いた 1 通が無ければ何もしない
    std::string payload;
    {
      std::lock_guard<std::mutex> lock(launchMutex);
      if (!launchHandler || exiting || !launchHas) return 0;
      payload.swap(launchSlot);
      launchHas = false;
    }
    launchHandler(payload);
    if (!offscreen && !frames.empty()) {  // 窓を前へ
      FrameWindow* front = frames.front().get();
      for (auto& f : frames)
        if (f->id == currentFrame) front = f.get();
      if (IsIconic(front->hwnd)) ShowWindow(front->hwnd, SW_RESTORE);
      SetForegroundWindow(front->hwnd);
    }
    return 1;
  }

  // ---- ドラッグ＆ドロップ（受ける。ShellDrop.h）
  // 受け口の持ち物（本物の登録と試験の差し込み NEM_TEST_DROP・NEM_TEST_DROP_FILES が同じ物を使う）
  DropCallbacks dropCallbacks(FrameWindow& f) {
    FrameWindow* fp = &f;  // RevokeDragDrop は窓を壊す前に呼ぶので、受け口より窓の記録が長く生きる
    DropCallbacks cb;
    cb.files = [this, fp](const std::vector<std::wstring>& paths) {
      for (const auto& path : paths) pushCommand(*fp, L"find-file", L"path", path);
    };
    cb.text = [this, fp](POINT screen, const std::wstring& text) { onDropText(*fp, screen, text); };
    return cb;
  }

  void registerDrop(FrameWindow& f) {
    if (IDropTarget* target = createDropTarget(dropCallbacks(f))) {
      RegisterDragDrop(f.hwnd, target);
      target->Release();
    }
  }
  void pushCommand(FrameWindow& f, const wchar_t* name, const wchar_t* key, const std::wstring& text) {
    Value value;
    value.kind = Value::Kind::String;
    value.s = text;
    Value args;
    args.kind = Value::Kind::Object;
    args.object.emplace_back(key, value);
    inbox.push(input::CommandEvent{nextSeq(), f.id, name, args, true});
  }

  // 落とした所へポイントを置いて（押して離すのと同じ）、insert で入れる。1 字でもキーとして扱わせない
  void onDropText(FrameWindow& f, POINT screen, const std::wstring& text) {
    // 範囲の上の押しが少し動いただけで本文が増えないように、自分から出した文字は自分に入れない
    if (draggingOut) return;
    if (current && current->input.terminalCharMode) {
      inbox.push(input::NoticeEvent{nextSeq(), L"端末へのテキストのドロップは未実装"});
      return;
    }
    ime.commitComposition();
    POINT pt = screen;
    ScreenToClient(f.hwnd, &pt);
    const LPARAM at = MAKELPARAM(pt.x, pt.y);
    sendMouse(f, input::MouseEvent::Kind::Down, 0, at, 0, 0);
    sendMouse(f, input::MouseEvent::Kind::Up, 0, at, 0, 0);
    pushCommand(f, L"insert", L"text", text);
  }

  // 押した所が領域（選んでいる範囲）の字の上か
  bool onRegion(const FrameWindow& f, LPARAM lp) {
    const view::FrameView* v = viewOf(f);
    if (!v) return false;
    RECT rc{};
    GetClientRect(f.hwnd, &rc);
    const float scale = 96.0f / static_cast<float>(windowDpi(f.hwnd));
    const Hit hit = renderer.hitTest(*v, GET_X_LPARAM(lp) * scale, GET_Y_LPARAM(lp) * scale, rc.right * scale, rc.bottom * scale);
    if (!hit.inWindow || hit.lineIndex < 0) return false;
    for (const auto& w : v->windows) {
      if (w.id != hit.window || w.layout == view::Layout::Cells) continue;
      if (hit.lineIndex >= static_cast<int>(w.lines.size())) return false;
      const view::Line& line = *w.lines[static_cast<size_t>(hit.lineIndex)];
      const Pos length = static_cast<Pos>(line.graphemeU16.empty() ? 0 : line.graphemeU16.size() - 1);
      for (const auto& o : line.overlays)
        if (o.kind == view::Overlay::Kind::Region && hit.grapheme >= o.start && hit.grapheme < std::min<Pos>(o.end, length))
          return true;
    }
    return false;
  }

  // ---- ほかのスレッドから UI で行う事
  void post(std::function<void()> task) {
    const HWND w = wake.load();
    if (!w) return;
    {
      std::lock_guard<std::mutex> lock(mutex);
      tasks.push_back(std::move(task));
    }
    PostMessageW(w, WM_NEM_TASK, 0, 0);
  }
  void runTasks() {
    std::vector<std::function<void()>> now;
    {
      std::lock_guard<std::mutex> lock(mutex);
      now.swap(tasks);
    }
    for (auto& t : now)
      if (!exiting) t();
  }

  // 出すはずの中身を書き出すだけにする口（試験。真なら OS には何も出さない）
  bool dumpOs(const std::wstring& line) {
    if (osDumpPath.empty()) return false;
    FILE* out = nullptr;
    if (_wfopen_s(&out, osDumpPath.c_str(), L"a, ccs=UTF-8") == 0 && out) {
      fwprintf(out, L"%s\n", line.c_str());
      fclose(out);
    }
    return true;
  }

  FrameWindow* frameFor(FrameId id) {
    for (auto& f : frames)
      if (f->id == id) return f.get();
    return frames.empty() ? nullptr : frames.front().get();
  }

  // 通知: nem が前面なら出さない（エコーで分かる）。タスクバーを点滅させ、登録があればトースト
  void doNotify(const std::wstring& title, const std::wstring& body) {
    if (dumpOs(L"notify\t" + title + L"\t" + body) || offscreen || frames.empty()) return;
    const HWND front = GetForegroundWindow();
    if (front && find(front)) return;
    FLASHWINFO flash{sizeof(flash), frames.front()->hwnd, FLASHW_TRAY | FLASHW_TIMERNOFG, 3, 0};
    FlashWindowEx(&flash);
    showToast(kToastAppId, title, body);
  }
  void doShare(FrameId id, const std::wstring& title, const std::wstring& text) {
    if (dumpOs(L"share\t" + title + L"\t" + text) || offscreen) return;
    FrameWindow* f = frameFor(id);
    if (f && !showShareText(f->hwnd, title, text)) inbox.push(input::NoticeEvent{nextSeq(), L"Windows の共有の画面を出せません"});
  }
  void doDrag(const std::wstring& text) {
    if (dumpOs(L"drag\t" + text) || offscreen) return;
    if (GetKeyState(VK_LBUTTON) >= 0) return;  // もう離していた
    inMenu = true;  // OS のドラッグの輪の間の打鍵（ESC の取りやめ）は OS の物
    ReleaseCapture();
    draggingOut = true;
    dragTextOut(text);
    draggingOut = false;
    inMenu = false;
  }

  // 試験の形だけ: NEM_TEST_COMPOSITION=<文字> を、IME の未確定の文字として表示の口に渡す（IME には触れない。撮影で見え方を確かめる）。
  // NEM_TEST_COMPOSITION_CARET は未確定の中のカーソル（UTF-16・省けば末尾）、NEM_TEST_COMPOSITION_TARGET=<始め>,<終わり> は
  // 変換中の文節（UTF-16・省けば無し）、NEM_TEST_COMPOSITION_MS は渡すまでの時間（省けば 5000）
  void testComposition(FrameWindow& f) {
    const std::wstring text = envValue(L"NEM_TEST_COMPOSITION");
    const std::wstring caret = envValue(L"NEM_TEST_COMPOSITION_CARET");
    composition = {text, caret.empty() ? static_cast<int>(text.size()) : _wtoi(caret.c_str())};
    const std::wstring target = envValue(L"NEM_TEST_COMPOSITION_TARGET");
    int from = 0, to = 0;
    if (swscanf_s(target.c_str(), L"%d,%d", &from, &to) == 2) {
      composition.targetStart = from;
      composition.targetEnd = to;
    }
    render(f);
  }

  // 試験の形だけ: NEM_TEST_DROP=<UTF-8 の文字のファイル>（テキスト）・NEM_TEST_DROP_FILES=<UTF-8 の 1 行 1 パスのファイル>（ファイル・フォルダ）を、
  // 受け口（本物の登録と同じ持ち物）へ直接落とす（本物のドラッグ＆ドロップの輪 DoDragDrop は起こさない）
  static std::wstring readUtf8File(const std::wstring& path) {
    FILE* in = nullptr;
    std::wstring text;
    if (_wfopen_s(&in, path.c_str(), L"r, ccs=UTF-8") != 0 || !in) return text;
    wchar_t buf[512];
    while (fgetws(buf, ARRAYSIZE(buf), in)) text += buf;
    fclose(in);
    return text;
  }
  void dropOnto(FrameWindow& f, IDataObject* data) {
    IDropTarget* target = createDropTarget(dropCallbacks(f));
    if (target && data) {
      POINT pt{40, 12};
      ClientToScreen(f.hwnd, &pt);
      DWORD effect = DROPEFFECT_COPY;
      target->DragEnter(data, 0, POINTL{pt.x, pt.y}, &effect);
      effect = DROPEFFECT_COPY;
      target->Drop(data, 0, POINTL{pt.x, pt.y}, &effect);
    }
    if (data) data->Release();
    if (target) target->Release();
  }
  void testDrop(FrameWindow& f) {
    if (!offscreen) return;
    const std::wstring textPath = envValue(L"NEM_TEST_DROP");
    if (!textPath.empty()) dropOnto(f, createTextData(readUtf8File(textPath)));
    const std::wstring filesPath = envValue(L"NEM_TEST_DROP_FILES");
    if (!filesPath.empty()) {
      std::vector<std::wstring> paths;
      const std::wstring all = readUtf8File(filesPath);
      for (size_t i = 0; i < all.size();) {
        size_t j = all.find_first_of(L"\r\n", i);
        if (j == std::wstring::npos) j = all.size();
        if (j > i) paths.push_back(all.substr(i, j - i));
        i = j + 1;
      }
      dropOnto(f, createFilesData(paths));
    }
  }
  LRESULT frameProc(FrameWindow& f, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT painted = 0;  // 暗い表示のメニューの帯
    if (paintDarkMenuBar(hwnd, msg, wp, lp, current ? current->dark : dark, &painted)) return painted;
    switch (msg) {
      case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        render(f);
        return 0;
      }
      case WM_ERASEBKGND:
        return 1;
      case WM_MOUSEACTIVATE:
        if (offscreen) return MA_NOACTIVATE;
        break;
      case WM_SIZE:
        if (wp != SIZE_MINIMIZED && f.hwnd) {
          sendResize(f, false);
          render(f);
        }
        return 0;
      case WM_DPICHANGED: {
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
      }
      case WM_TIMER:
        if (wp == kTestCompositionTimer) {
          KillTimer(hwnd, kTestCompositionTimer);
          testComposition(f);
          return 0;
        }
        if (wp == kTestDropTimer) {
          KillTimer(hwnd, kTestDropTimer);
          testDrop(f);
          return 0;
        }
        if (wp == kUncloakTimer) {
          KillTimer(hwnd, kUncloakTimer);
          uncloak(f);
          render(f);
          return 0;
        }
        break;
      case WM_ACTIVATE:
        inbox.push(input::FocusEvent{nextSeq(), f.id, LOWORD(wp) != WA_INACTIVE});
        break;
      case WM_SETFOCUS:
        focused = &f;
        ime.focus();
        syncAsciiOnly();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
      case WM_KILLFOCUS:
        ime.setAsciiOnly(false);  // ほかのアプリには利用者の入力の状態を返す
        for (bool& b : downSwallowed) b = false;
        for (bool& b : downToIme) b = false;
        return 0;
      case WM_CHAR: {
        // フックを通らない字（VK_PACKET・ほかのプロセスの合成の入力）
        const wchar_t c = static_cast<wchar_t>(wp);
        if (c >= 0xD800 && c <= 0xDBFF) {
          f.highSurrogate = c;
          return 0;
        }
        std::wstring text;
        if (c >= 0xDC00 && c <= 0xDFFF && f.highSurrogate) text = {f.highSurrogate, c};
        else if (c >= 0x20 && c != 0x7F) text = {c};
        f.highSurrogate = 0;
        if (!text.empty()) {
          const input::Seq n = nextSeq();
          perf.pushed(n);
          inbox.push(input::TextEvent{n, f.id, text});
        }
        return 0;
      }
      case WM_COPYDATA: {  // 速さの測定の差し込み（測定の口が開いている時だけ・ShellPerf.h）
        const auto* c = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (!perf.on() || !c || (c->dwData != ShellPerf::kKey && c->dwData != ShellPerf::kText)) break;
        const std::wstring text(static_cast<const wchar_t*>(c->lpData), c->cbData / sizeof(wchar_t));
        const input::Seq n = nextSeq();
        perf.pushed(n);
        if (c->dwData == ShellPerf::kKey) inbox.push(input::KeyEvent{n, f.id, text});
        else inbox.push(input::TextEvent{n, f.id, text});
        return TRUE;
      }
      case WM_SYSCHAR:
        if (wp == L' ') break;  // Alt+Space は OS
        return 0;
      case WM_SYSCOMMAND:
        // 試験の形ではメニューを開かない（開くとキー入力を取る）
        if (offscreen && ((wp & 0xFFF0) == SC_KEYMENU || (wp & 0xFFF0) == SC_MOUSEMENU)) return 0;
        // Alt を単独で押して離してもメニューへ移らない。F10 はメニュー（W-15）
        if ((wp & 0xFFF0) == SC_KEYMENU && lp == 0 && !f10Pressed) return 0;
        f10Pressed = false;
        break;
      case WM_ENTERSIZEMOVE:  // 窓の移動・大きさ変え（Alt+Space から矢印と ESC で動かす）の間の打鍵は OS のもの
      case WM_ENTERMENULOOP:
        inMenu = true;
        break;
      case WM_EXITSIZEMOVE:
        inMenu = false;
        rememberFrame(f);
        break;
      case WM_QUERYENDSESSION:
        return onQueryEndSession(f);
      case WM_ENDSESSION:
        if (wp) rememberFrame(f);
        else ShutdownBlockReasonDestroy(hwnd);  // 終了は取りやめ
        return 0;
      case WM_EXITMENULOOP:
        inMenu = false;
        f10Pressed = false;
        break;
      case WM_COMMAND:
        if (HIWORD(wp) == 0) {
          if (const wchar_t* name = menuCommand(LOWORD(wp))) {
            onMenu(f, name);
            return 0;
          }
        }
        break;
      case WM_LBUTTONDOWN:
      case WM_RBUTTONDOWN:
      case WM_MBUTTONDOWN: {
        const int button = msg == WM_LBUTTONDOWN ? 0 : (msg == WM_RBUTTONDOWN ? 1 : 2);
        ime.commitComposition();
        f.buttonDown = button;
        f.pressPoint = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        f.dragging = false;
        if (!offscreen) SetCapture(hwnd);
        // 領域の中を左ボタンで押した時は、引くか離すかが分かるまで中核へ送らない（送ると領域が消える）
        // 別のプログラムへ引き出せるのは設定項目 mouse-drag-and-drop-region-cross-program（と mouse-drag-and-drop-region）が真のときだけ（S-33）。
        // 偽（既定）なら普通の押し（mouse-drag-region）で、範囲の中から引いても範囲を選び直す
        f.regionPress = button == 0 && !(wp & (MK_SHIFT | MK_CONTROL)) && GetKeyState(VK_MENU) >= 0 && current && current->input.dragRegionOut && onRegion(f, lp);
        if (f.regionPress) {
          f.regionPressAt = lp;
          f.regionPressKeys = wp;
          return 0;
        }
        sendMouse(f, input::MouseEvent::Kind::Down, button, lp, wp, 0);
        return 0;
      }
      case WM_LBUTTONDBLCLK:
        f.buttonDown = 0;
        f.pressPoint = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        f.dragging = false;
        if (!offscreen) SetCapture(hwnd);
        sendMouse(f, input::MouseEvent::Kind::DoubleClick, 0, lp, wp, 0);
        return 0;
      case WM_LBUTTONUP:
      case WM_RBUTTONUP:
      case WM_MBUTTONUP: {
        const int button = msg == WM_LBUTTONUP ? 0 : (msg == WM_RBUTTONUP ? 1 : 2);
        f.buttonDown = -1;
        ReleaseCapture();
        if (f.regionPress && button == 0) {  // 引かずに離した: 普通のクリック
          f.regionPress = false;
          sendMouse(f, input::MouseEvent::Kind::Down, 0, f.regionPressAt, f.regionPressKeys, 0);
        }
        sendMouse(f, input::MouseEvent::Kind::Up, button, lp, wp, 0);
        return 0;
      }
      case WM_MOUSEMOVE:
        // 押した所から少し動くまではドラッグにしない（押すと表の行は元の文字の表示に替わるので、同じ画素が別の字の位置になる）
        if (f.buttonDown == 0 && (wp & MK_LBUTTON)) {
          if (!f.dragging && (std::abs(GET_X_LPARAM(lp) - f.pressPoint.x) >= GetSystemMetrics(SM_CXDRAG) ||
                              std::abs(GET_Y_LPARAM(lp) - f.pressPoint.y) >= GetSystemMetrics(SM_CYDRAG)))
            f.dragging = true;
          if (f.dragging && f.regionPress) {  // 領域を引いた: 文字を中核にもらって外へ出す
            f.regionPress = false;
            f.dragging = false;
            f.buttonDown = -1;
            inbox.push(input::CommandEvent{nextSeq(), f.id, L"drag-region", Value::obj(), true});
            return 0;
          }
          if (f.dragging) sendMouse(f, input::MouseEvent::Kind::Drag, 0, lp, wp, 0);
        } else if (f.buttonDown == 1 && (wp & MK_RBUTTON) && current && current->input.terminalCharMode) {
          // 端末のアプリへは右ボタンのドラッグも送る（押したボタンで。terminal.md §8.3。中ボタンは nem.mac も送らない）
          if (std::abs(GET_X_LPARAM(lp) - f.pressPoint.x) >= GetSystemMetrics(SM_CXDRAG) ||
              std::abs(GET_Y_LPARAM(lp) - f.pressPoint.y) >= GetSystemMetrics(SM_CYDRAG))
            f.dragging = true;
          if (f.dragging) sendMouse(f, input::MouseEvent::Kind::Drag, 1, lp, wp, 0);
        }
        return 0;
      case WM_MOUSEHWHEEL: {  // 横ホイール（右が正）→ 横の送り（W-32）
        f.hwheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
        const int steps = f.hwheelRemainder / WHEEL_DELTA;
        f.hwheelRemainder -= steps * WHEEL_DELTA;
        for (int i = 0; i < std::abs(steps); ++i)
          sendMouse(f, input::MouseEvent::Kind::Wheel, 0, lp, wp, steps > 0 ? -WHEEL_DELTA : WHEEL_DELTA, true);
        return 0;
      }
      case WM_MOUSEWHEEL: {
        // 中核はひと送り 3 行。細かい刻み（タッチパッド）は貯めて 1 刻み（120）ごとに送る
        f.wheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
        const int steps = f.wheelRemainder / WHEEL_DELTA;
        f.wheelRemainder -= steps * WHEEL_DELTA;
        for (int i = 0; i < std::abs(steps); ++i)
          sendMouse(f, input::MouseEvent::Kind::Wheel, 0, lp, wp, steps > 0 ? WHEEL_DELTA : -WHEEL_DELTA);
        return 0;
      }
      case WM_SETTINGCHANGE:
        if (lp && wcscmp(reinterpret_cast<const wchar_t*>(lp), L"ImmersiveColorSet") == 0) {
          const bool now = systemUsesDarkTheme();
          if (now != dark) {
            dark = now;
            inbox.push(input::ThemeEvent{nextSeq(), dark});
          }
        }
        break;
      case WM_CLOSE:
        // 閉じるかは中核が決める（最後のフレームなら終了の確かめ）
        inbox.push(input::FrameClosed{nextSeq(), f.id});
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

  static LRESULT CALLBACK frameWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
      auto* f = static_cast<FrameWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
      f->hwnd = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(f));
      return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (msg == WM_GETMINMAXINFO && testDpi()) {  // 試験の拡大率では画面より大きい窓も作れるようにする（窓は画面の外）
      DefWindowProcW(hwnd, msg, wp, lp);
      reinterpret_cast<MINMAXINFO*>(lp)->ptMaxTrackSize = {8000, 8000};
      return 0;
    }
    auto* f = reinterpret_cast<FrameWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!f) return DefWindowProcW(hwnd, msg, wp, lp);
    return f->owner->frameProc(*f, hwnd, msg, wp, lp);
  }

  static LRESULT CALLBACK wakeWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NEM_LAUNCH && instance) return instance->onLaunch();
    if (msg == WM_NEM_TASK && instance) {
      instance->runTasks();
      return 0;
    }
    if (msg == WM_NEM_SNAPSHOT && instance) {
      instance->applySnapshot();
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

  // フックが取らなかった打鍵のメッセージ。供給を止めているので、修飾・IME の切り替えのキーはここで TSF へ渡す。
  // 字や名前のキーがフックを通らずに届いたら（積まれたメッセージなど）、フックと同じ道に通す。
  bool handleKeyMessage(const MSG& m) {
    if (m.message != WM_KEYDOWN && m.message != WM_KEYUP && m.message != WM_SYSKEYDOWN && m.message != WM_SYSKEYUP)
      return false;
    FrameWindow* f = find(m.hwnd);
    if (!f || inMenu) return false;
    const UINT vk = static_cast<UINT>(m.wParam) & 0xFF;
    const bool down = m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN;
    if (vk == VK_PACKET || vk == VK_PROCESSKEY || vk == VK_LWIN || vk == VK_RWIN) return false;
    if (isModifierKeyVk(vk) || isImeModeKeyVk(vk))
      return down ? ime.keyDown(m.wParam, m.lParam) : ime.keyUp(m.wParam, m.lParam);
    return takeKey(*f, vk, m.lParam, down);
  }
};

Shell::Impl* Shell::Impl::instance = nullptr;

Shell::Shell(input::Inbox& inbox) : impl_(std::make_unique<Impl>(inbox)) {}

Shell::~Shell() {
  Impl& p = *impl_;
  if (p.hook) UnhookWindowsHookEx(p.hook);
  p.hook = nullptr;
  p.exiting = true;
  p.launchServer.reset();  // 受け口のスレッドを止める（窓を壊す前）
  while (!p.frames.empty()) p.destroyFrame(p.frames.size() - 1);
  p.ime.stop();
  if (p.deviceThread.joinable()) p.deviceThread.join();
  if (HWND w = p.wake.exchange(nullptr)) DestroyWindow(w);
  if (p.log) fclose(p.log);
  Impl::instance = nullptr;
}

Status Shell::start() {
  Impl& p = *impl_;
  Impl::instance = &p;
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  if (FAILED(OleInitialize(nullptr))) {  // ドラッグ＆ドロップは OleInitialize が要る（STA）
    // すでに初期化済みならそのまま使う
  }
  p.capturePath = envValue(L"NEM_SNAPSHOT");
  p.osDumpPath = envValue(L"NEM_OS_DUMP");
  p.offscreen = envValue(L"NEM_SHELL_OFFSCREEN") == L"1" || envValue(L"NEM_NO_ACTIVATE") == L"1" || !p.capturePath.empty();
  // Windows の既定では前のセッションの窓の位置と大きさを保存・復元しない（マルチヘッド環境での安全策。docs/osdepend/files-state.md §1.9）。
  // 試験で記憶経路を確かめる時だけ NEM_TEST_WINDOW_STATE=1 で有効にする。
  p.rememberPlacement = envValue(L"NEM_TEST_WINDOW_STATE") == L"1";
  if (p.offscreen) {  // 試験の形だけ: NEM_TEST_SCALE=<百分率> の拡大率で描く（OS の設定は変えない）
    const int percent = _wtoi(envValue(L"NEM_TEST_SCALE").c_str());
    if (percent >= 100 && percent <= 400) setTestDpi(static_cast<UINT>(MulDiv(96, percent, 100)));
  }
  p.dark = systemUsesDarkTheme();
  // 描画の装置は裏のスレッドで並べて作る（architecture-win.md「起動の最初の描画」）
  p.deviceThread = std::thread([&p] {
    p.renderer.createDevice();
    p.deviceReady.store(true);
  });

  const HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSEXW wc{sizeof(wc)};
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = Impl::frameWndProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));  // nem.rc のアプリのアイコン
  wc.lpszClassName = kFrameClass;
  if (!RegisterClassExW(&wc)) return Status::error(L"窓のクラスを登録できません");
  WNDCLASSEXW ww{sizeof(ww)};
  ww.lpfnWndProc = Impl::wakeWndProc;
  ww.hInstance = instance;
  ww.lpszClassName = kWakeClass;
  RegisterClassExW(&ww);
  const HWND wake = CreateWindowExW(0, kWakeClass, p.launchName.c_str(), 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
  if (!wake) return Status::error(L"窓を作れません");

  Ime::Callbacks cb;
  cb.commit = [&p](const std::wstring& text) {
    p.trace(L"IME 確定 %s", text.c_str());
    Impl::FrameWindow* f = p.focused ? p.focused : (p.frames.empty() ? nullptr : p.frames.front().get());
    if (f) p.inbox.push(input::TextEvent{p.nextSeq(), f->id, text});
  };
  cb.composition = [&p](const std::wstring& text, int caret, int targetStart, int targetEnd) {
    p.trace(L"IME 未確定 %s (%d) 文節 %d-%d", text.c_str(), caret, targetStart, targetEnd);
    p.composition = {text, caret, targetStart, targetEnd};
    if (p.focused) InvalidateRect(p.focused->hwnd, nullptr, FALSE);
    else if (!p.frames.empty()) InvalidateRect(p.frames.front()->hwnd, nullptr, FALSE);
  };
  cb.caretRect = [&p]() -> RECT {
    Impl::FrameWindow* f = p.focused ? p.focused : (p.frames.empty() ? nullptr : p.frames.front().get());
    if (!f) return RECT{};
    const float s = static_cast<float>(windowDpi(f->hwnd)) / 96.0f;
    POINT a{static_cast<LONG>(f->caret.left * s), static_cast<LONG>(f->caret.top * s)};
    POINT b{static_cast<LONG>(f->caret.right * s), static_cast<LONG>(f->caret.bottom * s)};
    ClientToScreen(f->hwnd, &a);
    ClientToScreen(f->hwnd, &b);
    return RECT{a.x, a.y, b.x, b.y};
  };
  cb.window = [&p]() -> HWND {
    Impl::FrameWindow* f = p.focused ? p.focused : (p.frames.empty() ? nullptr : p.frames.front().get());
    return f ? f->hwnd : nullptr;
  };
  if (p.offscreen) p.perf.open(envValue(L"NEM_PERF_LOG"));
  const std::wstring logPath = envValue(L"NEM_SHELL_LOG");
  if (!logPath.empty() && _wfopen_s(&p.log, logPath.c_str(), L"w, ccs=UTF-8") != 0) p.log = nullptr;
  const bool imeOk = p.ime.start(std::move(cb));  // 失敗しても素の字は通る
  p.trace(L"TSF の立ち上げ %s・打鍵の供給を止めた=%d", imeOk ? L"成功" : L"失敗", p.ime.feedDisabled() ? 1 : 0);

  p.renderer.setStyle(L"", 0, {}, p.dark);  // 寸法だけ先に決める
  p.inbox.push(input::ThemeEvent{p.nextSeq(), p.dark});
  Impl::FrameWindow* first = p.createFrame(FrameId{0});
  if (!first) return Status::error(L"窓を作れません");
  p.sendResize(*first, true);
  p.hook = SetWindowsHookExW(WH_KEYBOARD, Impl::keyboardHook, nullptr, GetCurrentThreadId());

  p.wake.store(wake);
  if (!p.launchName.empty()) {  // 起動の口: 2 つ目の起動の要求を、本人だけが開けるパイプで受ける
    Impl* impl = &p;
    p.launchServer = std::make_unique<LaunchServer>(p.launchName, [impl, wake](const std::string& payload) {
      {
        std::lock_guard<std::mutex> lock(impl->launchMutex);
        impl->launchSlot = payload;
        impl->launchHas = true;
      }
      DWORD_PTR result = 0;
      if (!SendMessageTimeoutW(wake, WM_NEM_LAUNCH, 0, 0, SMTO_ABORTIFHUNG, 5000, &result) || result != 1) {
        std::lock_guard<std::mutex> lock(impl->launchMutex);
        impl->launchHas = false;  // 渡せなかった 1 通は捨てる（送り手が「まだ」と答えられて、繰り返す）
        return false;
      }
      return true;
    });
  }
  if (p.offscreen && (!envValue(L"NEM_TEST_DROP").empty() || !envValue(L"NEM_TEST_DROP_FILES").empty())) SetTimer(first->hwnd, kTestDropTimer, std::max(1, _wtoi(envValue(L"NEM_TEST_DROP_MS").c_str())) == 1 ? 4000 : static_cast<UINT>(_wtoi(envValue(L"NEM_TEST_DROP_MS").c_str())), nullptr);   // 既定 4 秒。NEM_TEST_DROP_MS で遅くできる（起動が遅い負荷の高い PC の確かめ用）
  if (p.offscreen && !envValue(L"NEM_TEST_COMPOSITION").empty()) {
    const int ms = _wtoi(envValue(L"NEM_TEST_COMPOSITION_MS").c_str());
    SetTimer(first->hwnd, kTestCompositionTimer, ms > 0 ? ms : 5000, nullptr);
  }
  bool post = false;
  {
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.pending && !p.wakePosted) post = p.wakePosted = true;
  }
  if (post) PostMessageW(wake, WM_NEM_SNAPSHOT, 0, 0);
  return Status::ok();
}

bool Shell::testMode() const { return impl_->offscreen; }

void Shell::setLaunchName(std::wstring name) { impl_->launchName = std::move(name); }
void Shell::setLaunchHandler(std::function<void(const std::string&)> handler) {
  std::lock_guard<std::mutex> lock(impl_->launchMutex);  // 受け口のスレッドと UI のスレッドが読む
  impl_->launchHandler = std::move(handler);
}

void Shell::publish(view::SnapshotPtr snapshot) {
  Impl& p = *impl_;
  const HWND wake = p.wake.load();
  bool post = false;
  {
    std::lock_guard<std::mutex> lock(p.mutex);
    // 終わりの知らせは後の写しで消さない
    if (!(p.pending && p.pending->exit)) p.pending = std::move(snapshot);
    if (wake && !p.wakePosted) post = p.wakePosted = true;
  }
  if (post && !PostMessageW(wake, WM_NEM_SNAPSHOT, 0, 0)) {
    std::lock_guard<std::mutex> lock(p.mutex);
    p.wakePosted = false;
  }
}

void Shell::notify(const std::wstring& title, const std::wstring& body) {
  Impl* p = impl_.get();
  p->post([p, title, body] { p->doNotify(title, body); });
}
void Shell::shareText(FrameId frame, const std::wstring& title, const std::wstring& text) {
  Impl* p = impl_.get();
  p->post([p, frame, title, text] { p->doShare(frame, title, text); });
}
void Shell::toggleInputMethod() {
  Impl* p = impl_.get();
  p->post([p] { p->ime.toggleOpen(); });
}
std::vector<std::wstring> Shell::inputMethods() { return listInputMethods(); }
bool Shell::selectInputMethod(const std::wstring& name) { return nem::shell::selectInputMethod(name); }
void Shell::dragText(FrameId, const std::wstring& text) {
  Impl* p = impl_.get();
  p->post([p, text] { p->doDrag(text); });
}

int Shell::runMessageLoop() {
  Impl& p = *impl_;
  MSG m{};
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    if (p.handleKeyMessage(m)) continue;
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  return static_cast<int>(m.wParam);
}

}  // namespace nem::shell
