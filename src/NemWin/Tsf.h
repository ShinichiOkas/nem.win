// NemWin: TSF（Text Services Framework）だけで IME を扱う。IMM32（ImmSetOpenStatus など）は使わない（決定 2026-11-30）。
//   - ITfThreadMgr を起こし、窓 1 つに ITfDocumentMgr／ITfContext を 1 組持つ。
//   - 文書は「未確定文字列だけ」の最小の ITextStoreACP2。確定した文字列は onCommit で受け、呼ぶ側が
//     `self-insert-command {text}` としてコマンドで入れる（AD-2）。未確定文字列は Renderer の FrameModel::composition に写して下線で描く。
//   - 候補窓の位置は GetTextExt で返す（Renderer::caretRect を caretRectProvider で引く）。
//   - keys.md §7.1 ①: 前置きキー直後の 1 打は IME に渡さず英字配列で読む → asciiCharForKey（US 配列 00000409 の HKL で ToUnicodeEx）。
//     呼ぶ側が WM_KEYDOWN で「前置きの途中」なら handleKeyDown を呼ばずに asciiCharForKey を使う。
//   - keys.md §7.2 ②: 英字だけのミニバッファの間は setImeOpen(false) で IME を閉じ（GUID_COMPARTMENT_KEYBOARD_OPENCLOSE を 0）、終わったら元に戻す。
//     配列（HKL）そのものは替えない。
//
// main.cpp への配線（別の役が触るのでここに書くだけ）:
//   1. wWinMain: CoInitializeEx(COINIT_APARTMENTTHREADED) の後に `app.tsf.init(hwnd, callbacks)`、終わりに `app.tsf.shutdown()`。
//   2. WM_SETFOCUS/WM_KILLFOCUS → tsf.onFocus(true/false)。WM_KEYDOWN/WM_KEYUP → 前置きの途中でなければ `if (tsf.handleKeyDown(wParam, lParam)) return 0;`（IME が食べた）。
//   3. M-x などの英字だけの読み込みに入るとき tsf.setImeOpen(false)、抜けるとき tsf.restoreImeOpen()。
#pragma once

#include <windows.h>
#include <msctf.h>
#include <wrl/client.h>

#include <functional>
#include <string>

namespace nem::win {

struct TsfCallbacks {
    // 確定文字列（1 回の確定で 1 回。空は来ない）。呼ぶ側が self-insert-command {text} にする。
    std::function<void(const std::wstring& text)> onCommit;
    // 未確定文字列が変わった（空なら変換が終わった）。描画に写す。
    std::function<void(const std::wstring& composition, size_t caret)> onCompositionChanged;
    // カーソルの画素の矩形（クライアント座標・物理画素）。候補窓の位置（GetTextExt）に使う。
    std::function<bool(RECT& out)> caretRectProvider;
};

class TextStore; // 実装の詳細（Tsf.cpp）

class TsfInput {
public:
    TsfInput();
    ~TsfInput();
    TsfInput(const TsfInput&) = delete;
    TsfInput& operator=(const TsfInput&) = delete;

    // ITfThreadMgr を起こし、窓に文書を結びつける。COM は呼ぶ側が初期化しておく（STA）。失敗なら false（IME 無しで動く）。
    bool init(HWND hwnd, TsfCallbacks callbacks);
    void shutdown();
    bool isActive() const { return threadMgr_ != nullptr; }

    void onFocus(bool focused);

    // WM_KEYDOWN / WM_KEYUP を IME（TIP）に先に見せる。食べたら true（呼ぶ側は何もしない）。
    bool handleKeyDown(WPARAM vk, LPARAM lParam);
    bool handleKeyUp(WPARAM vk, LPARAM lParam);

    // 変換中（未確定文字列がある）か。keys.md §2.1 の 1: 変換中はキーを全部 IME へ。
    bool isComposing() const;
    const std::wstring& composition() const;

    // keys.md §7.2 ②: IME を閉じる／元に戻す（GUID_COMPARTMENT_KEYBOARD_OPENCLOSE）。配列は替えない。
    void setImeOpen(bool open);
    void restoreImeOpen();
    bool imeOpen() const;

    // keys.md §7.1 ①: スキャンコードを英字配列（US 00000409）で 1 文字に直す。IME が有効だと vk は VK_PROCESSKEY になるので、
    // vk でなく lParam のスキャンコードから引く（ImmGetVirtualKey＝IMM32 は使わない）。文字にならなければ 0。
    static wchar_t asciiCharForKey(UINT vk, LPARAM keyDownLParam);

    // 変換中の文字列を捨てて終わらせる（C-g など）。
    void cancelComposition();

private:
    Microsoft::WRL::ComPtr<ITfThreadMgr> threadMgr_;
    Microsoft::WRL::ComPtr<ITfDocumentMgr> docMgr_;
    Microsoft::WRL::ComPtr<ITfContext> context_;
    Microsoft::WRL::ComPtr<ITfKeystrokeMgr> keystrokeMgr_;
    Microsoft::WRL::ComPtr<ITextStoreACP2> storeIface_; // 参照を持つ（実体は TextStore）
    TextStore* store_ = nullptr;                          // storeIface_ と同じ物（Tsf.cpp の中でだけ使う）
    TfClientId clientId_ = TF_CLIENTID_NULL;
    TfEditCookie editCookie_ = TF_INVALID_EDIT_COOKIE;
    HWND hwnd_ = nullptr;
    bool savedOpen_ = true;
    bool haveSavedOpen_ = false;
};

} // namespace nem::win
