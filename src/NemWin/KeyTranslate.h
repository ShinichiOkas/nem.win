// NemWin: OS のキー（WM_KEYDOWN / WM_SYSKEYDOWN / WM_CHAR）→ キー名（keys.md §1〜§2）への変換。
// Win32 のメッセージだけを見る（窓・描画には触れない）。中核（NemCore）はこのファイルを知らない。
//
// 決定（docs/decisions.md）:
//   W-15 Alt+F4・Alt+Space・F10 は OS に残す（キー名にしない。OS 側で DefWindowProc に流す）
//   W-20 AltGr（右 Alt）で文字が出る組み合わせは文字入力（WM_CHAR）に任せ、M- のキーにしない。Insert は <insert>
//   W-22 Ctrl+Shift+文字 は Shift を落として C-a として扱う（端末の char モードは呼び出し側が別に扱う）
//   Alt = Meta。Windows キー（VK_LWIN / VK_RWIN）は OS のまま（キー名にしない）
//
// main.cpp への配線の手順（3 行。配線は窓の役が行う。ここでは触らない）:
//   1. WM_KEYDOWN / WM_SYSKEYDOWN で `auto r = nem::win::translateKeyDown(wParam, lParam, dispatcher.pending());`
//      r.kind == Key なら dispatcher.feed(r.keyName, stack) に渡し、Text ならそのまま文字入力に、PassToOS なら DefWindowProc に流す。
//   2. WM_CHAR で `auto r = nem::win::translateChar(wParam, lParam, dispatcher.pending());` （上で Key を返した打鍵の WM_CHAR は捨てる: r.kind == Ignore）
//   3. 前置きの途中（dispatcher.pending() が真）は IME を迂回し、次の 1 打を英語配列で読む（translateKeyDown の afterPrefix に真を渡す）。
#pragma once

#include <Windows.h>

#include <string>

namespace nem::win {

struct KeyTranslation {
    enum class Kind {
        Key,       // keyName にキー名（"C-x"・"M-x"・"<f1>"・"RET" など）
        Text,      // 文字入力に任せる（修飾の無い文字・AltGr の文字）。WM_CHAR の文字を text に（translateChar のとき）
        PassToOS,  // OS に残すキー（Alt+F4・Alt+Space・F10・Windows キー）
        Ignore,    // 修飾キー単独（Shift・Ctrl・Alt そのもの）・WM_CHAR で既にキー名にした打鍵の重複 など
    };
    Kind kind = Kind::Ignore;
    std::wstring keyName;
    std::wstring text;
};

// いまの修飾キーの状態（GetKeyState から読む）。試験から与えられるよう構造体にしてある。
struct Modifiers {
    bool ctrl = false;
    bool alt = false;      // 左 Alt（Meta）
    bool altGr = false;    // 右 Alt（AltGr。配列によっては Ctrl+Alt として届く）
    bool shift = false;
    bool win = false;
};

// GetKeyState で Modifiers を読む。
Modifiers currentModifiers();

// WM_KEYDOWN / WM_SYSKEYDOWN。vk は wParam、lParam はそのまま。afterPrefix は前置きの途中か（真なら英語配列で読む）。
KeyTranslation translateKeyDown(WPARAM vk, LPARAM lParam, bool afterPrefix);
// 修飾の状態を外から与える版（試験・再現用）。
KeyTranslation translateKeyDown(WPARAM vk, LPARAM lParam, bool afterPrefix, const Modifiers& mods);

// WM_CHAR。文字をそのまま文字入力（Text）にする。制御文字（Ctrl の組で届く 0x01〜0x1F）と、
// 直前の WM_KEYDOWN で既にキー名にした打鍵は Ignore。afterPrefix が真なら 1 文字キーとして Key にする（前置きの次の 1 打）。
KeyTranslation translateChar(WPARAM ch, LPARAM lParam, bool afterPrefix);

// 仮想キー → 名前キー（"<left>"・"RET"・"<f1>" …）。名前キーでなければ空。
std::wstring namedBaseForVirtualKey(WPARAM vk);

// 仮想キーを英語（US）配列で文字にする（いまの配列で字が出ないときの代わり）。文字でなければ空。shift で大小・記号を選ぶ。
std::wstring usLayoutChar(WPARAM vk, bool shift);

// 仮想キーをいまの配列で文字にする（ToUnicodeEx。無修飾・Shift だけで出る文字）。出なければ空。
std::wstring layoutChar(WPARAM vk, LPARAM lParam, bool shift);

// 前置きの次の 1 打の字（keys.md §7.1「英字配列（現在の配列が ASCII を打てなければ US 配列）」）:
//   いまの配列の字が ASCII の !〜~ ならそれ（日本語配列の Shift+8 は "("）、そうでなければ US 配列の字。
std::wstring asciiCapableChar(const std::wstring& fromCurrentLayout, const std::wstring& fromUsLayout);

// 修飾と基からキー名を組む（C- M- S- の順。基が 1 文字なら Shift は文字に畳む: S- は名前キーにだけ付ける）。
std::wstring composeKeyName(bool ctrl, bool meta, bool shift, const std::wstring& base);

} // namespace nem::win
