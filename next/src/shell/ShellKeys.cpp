// OS の打鍵 → nem のキー名（keys.md §1.2・§2.3）。表は main の src/NemWin/KeyTranslate.cpp から載せ替えた。
#include "ShellKeys.h"

namespace nem::shell {

namespace {

const wchar_t* namedBase(UINT vk) {
  switch (vk) {
    case VK_RETURN: return L"RET";
    case VK_TAB: return L"TAB";
    case VK_BACK: return L"DEL";
    case VK_ESCAPE: return L"ESC";
    case VK_LEFT: return L"<left>";
    case VK_RIGHT: return L"<right>";
    case VK_UP: return L"<up>";
    case VK_DOWN: return L"<down>";
    case VK_HOME: return L"<home>";
    case VK_END: return L"<end>";
    case VK_PRIOR: return L"<prior>";
    case VK_NEXT: return L"<next>";
    case VK_DELETE: return L"<deletechar>";
    case VK_INSERT: return L"<insert>";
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
    default: return nullptr;
  }
}

// 端末（char モード）で Shift を S- として残すキー（keys §1.2・§6）
bool shiftableInTerminal(UINT vk) {
  return (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_DELETE || vk == VK_INSERT || (vk >= VK_F1 && vk <= VK_F12);
}

// 英語（US）配列の字。いまの配列で ASCII が出ないときの代わり（LoadKeyboardLayout は使わない）。
wchar_t usChar(UINT vk, bool shift) {
  if (vk >= 'A' && vk <= 'Z') return static_cast<wchar_t>(shift ? vk : vk - 'A' + 'a');
  if (vk >= '0' && vk <= '9') return shift ? L")!@#$%^&*("[vk - '0'] : static_cast<wchar_t>(vk);
  if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return static_cast<wchar_t>(L'0' + (vk - VK_NUMPAD0));
  switch (vk) {
    case VK_OEM_1: return shift ? L':' : L';';
    case VK_OEM_PLUS: return shift ? L'+' : L'=';
    case VK_OEM_COMMA: return shift ? L'<' : L',';
    case VK_OEM_MINUS: return shift ? L'_' : L'-';
    case VK_OEM_PERIOD: return shift ? L'>' : L'.';
    case VK_OEM_2: return shift ? L'?' : L'/';
    case VK_OEM_3: return shift ? L'~' : L'`';
    case VK_OEM_4: return shift ? L'{' : L'[';
    case VK_OEM_5: return shift ? L'|' : L'\\';
    case VK_OEM_6: return shift ? L'}' : L']';
    case VK_OEM_7: return shift ? L'"' : L'\'';
    case VK_MULTIPLY: return L'*';
    case VK_ADD: return L'+';
    case VK_SUBTRACT: return L'-';
    case VK_DECIMAL: return L'.';
    case VK_DIVIDE: return L'/';
    default: return 0;
  }
}

// 修飾を無視した字（Shift だけ効かせる）。いまの配列の字が ASCII の !〜~ でなければ US 配列。
wchar_t asciiBase(UINT vk, UINT scan, bool shift) {
  BYTE state[256] = {};
  if (shift) state[VK_SHIFT] = 0x80;
  wchar_t buf[8] = {};
  // フラグ 4: 配列の死にキーの状態を変えない
  const int n = ToUnicodeEx(vk, scan, state, buf, 8, 4, GetKeyboardLayout(0));
  if (n == 1 && buf[0] >= 0x21 && buf[0] <= 0x7E) return buf[0];
  return usChar(vk, shift);
}

bool pressed(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

}  // namespace

bool isModifierKeyVk(UINT vk) {
  switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN: case VK_CAPITAL:
    case VK_NUMLOCK: case VK_SCROLL:
      return true;
    default:
      return false;
  }
}

bool isImeModeKeyVk(UINT vk) {
  return vk == VK_KANJI || vk == VK_KANA || vk == VK_CONVERT || vk == VK_NONCONVERT || vk == VK_MODECHANGE ||
         (vk >= 0xF0 && vk <= 0xF6) || vk == VK_PROCESSKEY || vk == VK_PACKET;
}

bool isOsReservedKey(const input::RawKey& k, bool winKeyDown) {
  if (winKeyDown) return true;
  // ブラウザ・音量・再生・起動のキー（0xA6〜0xB7）と PrintScreen・スリープはエディタのキーでない
  if ((k.vk >= VK_BROWSER_BACK && k.vk <= VK_LAUNCH_APP2) || k.vk == VK_SNAPSHOT || k.vk == VK_SLEEP) return true;
  if (k.alt && !k.control && (k.vk == VK_F4 || k.vk == VK_SPACE)) return true;
  if (k.vk == VK_F10 && !k.control && !k.alt && !k.shift) return true;
  return false;
}

input::RawKey makeRawKey(UINT vk, LPARAM lp) {
  input::RawKey k;
  k.vk = vk;
  k.scanCode = static_cast<std::uint32_t>((lp >> 16) & 0xFF);
  k.extended = ((lp >> 24) & 1) != 0;
  k.shift = pressed(VK_SHIFT);
  k.control = pressed(VK_CONTROL);
  k.alt = pressed(VK_MENU);
  // AltGr（右 Alt で字が出る配列・keys §2.2）: 字が出る組は修飾でなく文字入力として扱う
  if (k.control && pressed(VK_RMENU)) {
    BYTE state[256] = {};
    GetKeyboardState(state);
    wchar_t buf[8] = {};
    const int n = ToUnicodeEx(vk, k.scanCode, state, buf, 8, 4, GetKeyboardLayout(0));
    if (n >= 1 && buf[0] >= 0x20) k.control = k.alt = false;
  }
  return k;
}

std::wstring keyNameFor(const input::RawKey& k, const input::ImeView& view) {
  const bool ctrl = k.control, meta = k.alt;
  std::wstring prefix;
  if (ctrl) prefix += L"C-";
  if (meta) prefix += L"M-";

  if (const wchar_t* named = namedBase(k.vk)) {
    std::wstring base = named;
    if (k.vk == VK_ESCAPE) return L"ESC";
    if (view.terminalCharMode) {
      if (k.shift && shiftableInTerminal(k.vk)) return prefix + L"S-" + base;
    } else if (k.vk == VK_INSERT) {
      base = L"<help>";  // nem.mac の PC 配列の Insert は <help>（keys §2.3）
    }
    if (k.vk == VK_TAB && k.shift && !ctrl && !meta) return L"<backtab>";
    if (k.vk == VK_RETURN && k.shift && !ctrl && !meta) return L"S-RET";
    return prefix + base;
  }
  if (k.vk == VK_SPACE) return prefix + L"SPC";

  const wchar_t c = asciiBase(k.vk, k.scanCode, k.shift);
  if (c == 0) return L"";
  if (!ctrl && !meta) return std::wstring(1, c);  // 前置きの後・C-u の後の 1 打（§7.1。Shift だけが効く）
  wchar_t base = c;
  if (ctrl && base >= L'A' && base <= L'Z') base = static_cast<wchar_t>(base - L'A' + L'a');  // W-22
  if (ctrl && !meta && k.vk == '2') base = L'@';                                              // C-2 は C-@
  return prefix + std::wstring(1, base);
}

std::wstring typedText(UINT vk, UINT scanCode) {
  BYTE state[256] = {};
  if (!GetKeyboardState(state)) return L"";
  wchar_t buf[8] = {};
  const int n = ToUnicodeEx(vk, scanCode, state, buf, 8, 0, GetKeyboardLayout(0));
  if (n <= 0) return L"";
  std::wstring s(buf, static_cast<size_t>(n));
  for (wchar_t c : s)
    if (c < 0x20 || c == 0x7F) return L"";
  return s;
}

}  // namespace nem::shell
