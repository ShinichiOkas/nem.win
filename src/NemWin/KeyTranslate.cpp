// NemWin: OS のキー → キー名（keys.md §1〜§2・W-15・W-20・W-22）の実装。
#include "NemWin/KeyTranslate.h"

#include "NemCore/KeyName.h"

namespace nem::win {

namespace {

bool down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

// 修飾キーそのもの（単独では何もしない）。
bool isModifierKey(WPARAM vk) {
    switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN:
    case VK_CAPITAL: case VK_NUMLOCK: case VK_SCROLL:
    case VK_KANA: case VK_KANJI: case VK_CONVERT: case VK_NONCONVERT:
        return true;
    default:
        return false;
    }
}

// W-15: OS に残す組。
bool passToOS(WPARAM vk, const Modifiers& m) {
    if (vk == VK_LWIN || vk == VK_RWIN || m.win) return true;
    if (m.alt && !m.ctrl && (vk == VK_F4 || vk == VK_SPACE)) return true;
    if (vk == VK_F10 && !m.ctrl && !m.alt && !m.shift) return true;
    return false;
}

} // namespace

// ------------------------------------------------------------
// 修飾
// ------------------------------------------------------------
Modifiers currentModifiers() {
    Modifiers m;
    m.ctrl = down(VK_CONTROL);
    m.shift = down(VK_SHIFT);
    m.win = down(VK_LWIN) || down(VK_RWIN);
    // 右 Alt は AltGr（W-20）。配列によっては Ctrl+Alt として届くので、右 Alt が押されていれば AltGr と見る。
    m.altGr = down(VK_RMENU);
    m.alt = down(VK_LMENU) || (down(VK_MENU) && !m.altGr);
    if (m.altGr && m.ctrl && !down(VK_LCONTROL)) m.ctrl = false; // AltGr の疑似 Ctrl は Ctrl と数えない
    return m;
}

// ------------------------------------------------------------
// 仮想キー → 名前・文字
// ------------------------------------------------------------
std::wstring namedBaseForVirtualKey(WPARAM vk) {
    switch (vk) {
    case VK_RETURN: return L"RET";
    case VK_TAB: return L"TAB";
    case VK_BACK: return L"DEL";
    case VK_ESCAPE: return L"ESC";
    case VK_SPACE: return L"SPC";
    case VK_LEFT: return L"<left>";
    case VK_RIGHT: return L"<right>";
    case VK_UP: return L"<up>";
    case VK_DOWN: return L"<down>";
    case VK_HOME: return L"<home>";
    case VK_END: return L"<end>";
    case VK_PRIOR: return L"<prior>";
    case VK_NEXT: return L"<next>";
    case VK_DELETE: return L"<deletechar>";
    case VK_INSERT: return L"<insert>";   // W-20
    case VK_HELP: return L"<help>";
    case VK_F1: return L"<f1>";
    case VK_F2: return L"<f2>";
    case VK_F3: return L"<f3>";
    case VK_F4: return L"<f4>";
    case VK_F5: return L"<f5>";
    case VK_F6: return L"<f6>";
    case VK_F7: return L"<f7>";
    case VK_F8: return L"<f8>";
    case VK_F9: return L"<f9>";
    case VK_F10: return L"<f10>";
    case VK_F11: return L"<f11>";
    case VK_F12: return L"<f12>";
    default: return L"";
    }
}

std::wstring usLayoutChar(WPARAM vk, bool shift) {
    if (vk >= 'A' && vk <= 'Z') {
        wchar_t c = static_cast<wchar_t>(shift ? vk : (vk - 'A' + 'a'));
        return std::wstring(1, c);
    }
    if (vk >= '0' && vk <= '9') {
        static const wchar_t* const shifted = L")!@#$%^&*(";
        return std::wstring(1, shift ? shifted[vk - '0'] : static_cast<wchar_t>(vk));
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return std::wstring(1, static_cast<wchar_t>('0' + (vk - VK_NUMPAD0)));
    switch (vk) {
    case VK_OEM_1: return shift ? L":" : L";";
    case VK_OEM_PLUS: return shift ? L"+" : L"=";
    case VK_OEM_COMMA: return shift ? L"<" : L",";
    case VK_OEM_MINUS: return shift ? L"_" : L"-";
    case VK_OEM_PERIOD: return shift ? L">" : L".";
    case VK_OEM_2: return shift ? L"?" : L"/";
    case VK_OEM_3: return shift ? L"~" : L"`";
    case VK_OEM_4: return shift ? L"{" : L"[";
    case VK_OEM_5: return shift ? L"|" : L"\\";
    case VK_OEM_6: return shift ? L"}" : L"]";
    case VK_OEM_7: return shift ? L"\"" : L"'";
    case VK_MULTIPLY: return L"*";
    case VK_ADD: return L"+";
    case VK_SUBTRACT: return L"-";
    case VK_DECIMAL: return L".";
    case VK_DIVIDE: return L"/";
    default: return L"";
    }
}

std::wstring layoutChar(WPARAM vk, LPARAM lParam, bool shift) {
    BYTE state[256] = {};
    if (shift) state[VK_SHIFT] = 0x80;
    const UINT scan = static_cast<UINT>((lParam >> 16) & 0xFF);
    wchar_t buf[8] = {};
    const HKL hkl = GetKeyboardLayout(0);
    // 2 = 配列の死にキーの状態を変えない（Windows 10 1607 以降）
    const int n = ToUnicodeEx(static_cast<UINT>(vk), scan, state, buf, 8, 2, hkl);
    if (n <= 0) return L"";
    std::wstring s(buf, static_cast<size_t>(n));
    if (s.size() == 1 && s[0] < 0x20) return L""; // 制御文字は文字でない
    return s;
}

std::wstring asciiCapableChar(const std::wstring& fromCurrentLayout, const std::wstring& fromUsLayout) {
    const bool ascii = fromCurrentLayout.size() == 1 && fromCurrentLayout[0] >= 0x21 && fromCurrentLayout[0] <= 0x7E;
    return ascii ? fromCurrentLayout : fromUsLayout;
}

std::wstring composeKeyName(bool ctrl, bool meta, bool shift, const std::wstring& base) {
    std::wstring out;
    if (ctrl) out += L"C-";
    if (meta) out += L"M-";
    if (shift && nem::key::isNamedBase(base)) out += L"S-"; // 1 文字キーは Shift を文字に畳んでいる
    out += base;
    return nem::key::normalize(out);
}

// ------------------------------------------------------------
// WM_KEYDOWN / WM_SYSKEYDOWN
// ------------------------------------------------------------
KeyTranslation translateKeyDown(WPARAM vk, LPARAM lParam, bool afterPrefix) {
    return translateKeyDown(vk, lParam, afterPrefix, currentModifiers());
}

KeyTranslation translateKeyDown(WPARAM vk, LPARAM lParam, bool afterPrefix, const Modifiers& m) {
    KeyTranslation r;
    if (isModifierKey(vk)) { r.kind = KeyTranslation::Kind::Ignore; return r; }
    if (passToOS(vk, m)) { r.kind = KeyTranslation::Kind::PassToOS; return r; }

    // 名前キー（修飾の有無を問わずキー名にする。S- は名前キーにだけ残す）
    const std::wstring named = namedBaseForVirtualKey(vk);
    if (!named.empty()) {
        // 修飾の無い TAB・RET・DEL・ESC・SPC・矢印 もキー名（WM_CHAR では受けない）
        r.kind = KeyTranslation::Kind::Key;
        r.keyName = composeKeyName(m.ctrl, m.alt, m.shift, named);
        return r;
    }

    // W-20: AltGr で文字が出る組は文字入力に任せる（WM_CHAR が届く）
    if (m.altGr && !m.alt) { r.kind = KeyTranslation::Kind::Text; return r; }

    // 修飾なし（Shift だけ）の文字: 前置きの次の 1 打は英語配列でキー名に、それ以外は WM_CHAR（IME を通る）に任せる
    if (!m.ctrl && !m.alt) {
        if (afterPrefix) {
            const std::wstring c = asciiCapableChar(layoutChar(vk, lParam, m.shift), usLayoutChar(vk, m.shift));
            if (c.empty()) { r.kind = KeyTranslation::Kind::Ignore; return r; }
            r.kind = KeyTranslation::Kind::Key;
            r.keyName = nem::key::normalize(c);
            return r;
        }
        r.kind = KeyTranslation::Kind::Text;
        return r;
    }

    // Ctrl か Alt の組: 基の文字を決める。
    //   いまの配列で引く（出なければ US 配列）。前置きの次の 1 打は ASCII の字に限る（keys.md §7.1）。
    //   Shift は文字に畳む（keys.md §1。記号は Shift 後の字: C-M-% ・C-@・C-_。Alt+Shift+文字 は M-A）。
    //   W-22: Ctrl+Shift+英字 は Shift を落とす（下で小文字にする）。
    std::wstring base;
    const bool keepShiftInChar = m.shift;
    if (afterPrefix) {
        base = asciiCapableChar(layoutChar(vk, lParam, keepShiftInChar), usLayoutChar(vk, keepShiftInChar));
    } else {
        base = layoutChar(vk, lParam, keepShiftInChar);
        if (base.empty()) base = usLayoutChar(vk, keepShiftInChar);
    }
    if (base.empty()) { r.kind = KeyTranslation::Kind::Ignore; return r; }
    if (m.ctrl && base.size() == 1 && base[0] >= L'A' && base[0] <= L'Z') base[0] = static_cast<wchar_t>(base[0] - L'A' + L'a');
    r.kind = KeyTranslation::Kind::Key;
    r.keyName = composeKeyName(m.ctrl, m.alt, false, base);
    return r;
}

// ------------------------------------------------------------
// WM_CHAR
// ------------------------------------------------------------
KeyTranslation translateChar(WPARAM ch, LPARAM /*lParam*/, bool afterPrefix) {
    KeyTranslation r;
    const wchar_t c = static_cast<wchar_t>(ch);
    // 制御文字（Ctrl の組・RET・TAB・ESC・BS）は WM_KEYDOWN で既にキー名にしている
    if (c < 0x20 || c == 0x7F) { r.kind = KeyTranslation::Kind::Ignore; return r; }
    // Alt の組（WM_SYSCHAR 相当）は WM_KEYDOWN 側で M- にしている
    if (down(VK_MENU) && !down(VK_RMENU)) { r.kind = KeyTranslation::Kind::Ignore; return r; }
    if (afterPrefix) {
        // 前置きの次の 1 打は WM_KEYDOWN で英語配列のキー名にしているので重複を捨てる
        r.kind = KeyTranslation::Kind::Ignore;
        return r;
    }
    if (c == L' ') {
        // SPC は名前キー（WM_KEYDOWN 側で "SPC" にしている）
        r.kind = KeyTranslation::Kind::Ignore;
        return r;
    }
    r.kind = KeyTranslation::Kind::Text;
    r.text = std::wstring(1, c); // サロゲートの対は呼び出し側で 2 回の WM_CHAR をつなぐ
    return r;
}

} // namespace nem::win
