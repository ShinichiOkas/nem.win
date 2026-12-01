// OS の打鍵 → キー名（keys §1.2・§2.3・§7.1）・IME へ回すかの判断（§2.1）・端末へ送るバイト列（keys §6.3・terminal §7.2）の確かめ。
// 純粋な関数だけを呼ぶ（打鍵は合成しない・OS の入力には触れない）。keys-os.ps1 が組んで走らせる。
#include <windows.h>

#include <cstdio>
#include <string>

#include "../../../next/src/features/terminal/TerminalKeys.h"
#include "../../../next/src/shell/ShellKeys.h"

using namespace nem;

static int failed = 0, passed = 0;
static void check(const char* what, const std::wstring& got, const std::wstring& want) {
  if (got == want) ++passed;
  else {
    ++failed;
    std::printf("FAIL %s: want \"%ls\" got \"%ls\"\n", what, want.c_str(), got.c_str());
  }
}
static void checkBytes(const wchar_t* key, bool app, const char* want) {
  const auto b = terminalKeyBytes(key, app);
  std::string got = b ? *b : std::string("(error)");
  if (got == want) ++passed;
  else {
    ++failed;
    std::printf("FAIL bytes %ls: want ", key);
    for (const char* p = want; *p; ++p) std::printf("%02X ", static_cast<unsigned char>(*p));
    std::printf("got ");
    for (char c : got) std::printf("%02X ", static_cast<unsigned char>(c));
    std::printf("\n");
  }
}

static input::RawKey raw(UINT vk, bool c = false, bool m = false, bool s = false) {
  input::RawKey k;
  k.vk = vk;
  k.scanCode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
  k.control = c;
  k.alt = m;
  k.shift = s;
  return k;
}

int main() {
  input::ImeView normal;
  input::ImeView term;
  term.terminalCharMode = true;
  auto name = [&](const char* what, input::RawKey k, const wchar_t* want, const input::ImeView& v) { check(what, shell::keyNameFor(k, v), want); };
  // §2.3 名前キー
  const struct { UINT vk; const wchar_t* n; } named[] = {
      {VK_RETURN, L"RET"}, {VK_TAB, L"TAB"}, {VK_BACK, L"DEL"}, {VK_DELETE, L"<deletechar>"}, {VK_ESCAPE, L"ESC"},
      {VK_LEFT, L"<left>"}, {VK_RIGHT, L"<right>"}, {VK_DOWN, L"<down>"}, {VK_UP, L"<up>"}, {VK_HOME, L"<home>"},
      {VK_END, L"<end>"}, {VK_PRIOR, L"<prior>"}, {VK_NEXT, L"<next>"}, {VK_HELP, L"<help>"}, {VK_F1, L"<f1>"}, {VK_F12, L"<f12>"}};
  for (const auto& e : named) {
    name("named", raw(e.vk), e.n, normal);
    if (e.vk != VK_ESCAPE) name("C-named", raw(e.vk, true), (std::wstring(L"C-") + e.n).c_str(), normal);
    if (e.vk != VK_ESCAPE) name("C-M-named", raw(e.vk, true, true), (std::wstring(L"C-M-") + e.n).c_str(), normal);
  }
  name("ESC mods", raw(VK_ESCAPE, true, true, true), L"ESC", normal);
  name("S-TAB", raw(VK_TAB, false, false, true), L"<backtab>", normal);
  name("S-RET", raw(VK_RETURN, false, false, true), L"S-RET", normal);
  name("C-S-RET", raw(VK_RETURN, true, false, true), L"C-RET", normal);
  name("S-up drops shift", raw(VK_UP, false, false, true), L"<up>", normal);
  name("M-left", raw(VK_LEFT, false, true), L"M-<left>", normal);
  name("M-DEL", raw(VK_BACK, false, true), L"M-DEL", normal);
  name("S-up terminal", raw(VK_UP, false, false, true), L"S-<up>", term);
  name("C-S-left terminal", raw(VK_LEFT, true, false, true), L"C-S-<left>", term);
  name("S-f5 terminal", raw(VK_F5, false, false, true), L"S-<f5>", term);
  name("Insert normal", raw(VK_INSERT), L"<help>", normal);
  name("Insert terminal", raw(VK_INSERT), L"<insert>", term);
  // §2.3 の 4: 文字 + 修飾（いまの配列に依らない字だけを調べる）
  name("C-a", raw('A', true), L"C-a", normal);
  name("C-S-a", raw('A', true, false, true), L"C-a", normal);
  name("M-x", raw('X', false, true), L"M-x", normal);
  name("M-S-f", raw('F', false, true, true), L"M-F", normal);
  name("C-M-s", raw('S', true, true), L"C-M-s", normal);
  name("C-SPC", raw(VK_SPACE, true), L"C-SPC", normal);
  name("M-SPC", raw(VK_SPACE, false, true), L"M-SPC", normal);
  name("C-2", raw('2', true), L"C-@", normal);
  name("C-x", raw('X', true), L"C-x", normal);
  name("prefix letter", raw('B'), L"b", normal);
  name("prefix shifted letter", raw('B', false, false, true), L"B", normal);
  name("prefix SPC", raw(VK_SPACE), L"SPC", normal);
  name("prefix digit", raw('4'), L"4", normal);
  // OS に残す打鍵（W-15）
  check("Alt+F4 reserved", shell::isOsReservedKey(raw(VK_F4, false, true), false) ? L"1" : L"0", L"1");
  check("Alt+Space reserved", shell::isOsReservedKey(raw(VK_SPACE, false, true), false) ? L"1" : L"0", L"1");
  check("F10 reserved", shell::isOsReservedKey(raw(VK_F10), false) ? L"1" : L"0", L"1");
  check("C-x not reserved", shell::isOsReservedKey(raw('X', true), false) ? L"1" : L"0", L"0");
  // §2.1 の順（routeRawKey）
  auto route = [](input::RawKey k, input::ImeView v, bool composing) {
    return input::routeRawKey(k, v, 0, composing) == input::Route::KeyToCore ? std::wstring(L"core") : std::wstring(L"ime");
  };
  input::ImeView prefix;
  prefix.keySequencePending = true;
  input::ImeView arg;
  arg.prefixArgPending = true;
  check("composing: C-g to IME", route(raw('G', true), normal, true), L"ime");
  check("composing: arrow to IME", route(raw(VK_LEFT), normal, true), L"ime");
  check("composing during prefix", route(raw('B'), prefix, true), L"ime");
  check("modified to core", route(raw('X', false, true), normal, false), L"core");
  check("named to core", route(raw(VK_RETURN), normal, false), L"core");
  check("plain to IME", route(raw('A'), normal, false), L"ime");
  check("space to IME", route(raw(VK_SPACE), normal, false), L"ime");
  check("prefix letter to core", route(raw('B'), prefix, false), L"core");
  check("prefix space to core", route(raw(VK_SPACE), prefix, false), L"core");
  check("C-u digit to core", route(raw('4'), arg, false), L"core");
  check("C-u minus to core", route(raw(VK_OEM_MINUS), arg, false), L"core");
  check("C-u letter to IME", route(raw('A'), arg, false), L"ime");
  // terminal §7.2
  checkBytes(L"RET", false, "\r");
  checkBytes(L"S-RET", false, "\x1b\r");
  checkBytes(L"TAB", false, "\t");
  checkBytes(L"<backtab>", false, "\x1b[Z");
  checkBytes(L"DEL", false, "\x7f");
  checkBytes(L"ESC", false, "\x1b");
  checkBytes(L"C-[", false, "\x1b");
  checkBytes(L"SPC", false, " ");
  checkBytes(L"<up>", false, "\x1b[A");
  checkBytes(L"<down>", true, "\x1bOB");
  checkBytes(L"<right>", false, "\x1b[C");
  checkBytes(L"<left>", false, "\x1b[D");
  checkBytes(L"<home>", false, "\x1b[H");
  checkBytes(L"<end>", true, "\x1bOF");
  checkBytes(L"<f1>", false, "\x1bOP");
  checkBytes(L"<f4>", false, "\x1bOS");
  checkBytes(L"<insert>", false, "\x1b[2~");
  checkBytes(L"<deletechar>", false, "\x1b[3~");
  checkBytes(L"<prior>", false, "\x1b[5~");
  checkBytes(L"<next>", false, "\x1b[6~");
  checkBytes(L"<f5>", false, "\x1b[15~");
  checkBytes(L"<f6>", false, "\x1b[17~");
  checkBytes(L"<f10>", false, "\x1b[21~");
  checkBytes(L"<f11>", false, "\x1b[23~");
  checkBytes(L"<f12>", false, "\x1b[24~");
  checkBytes(L"S-<up>", true, "\x1b[1;2A");
  checkBytes(L"M-<left>", false, "\x1b[1;3D");
  checkBytes(L"C-<right>", false, "\x1b[1;5C");
  checkBytes(L"C-M-<up>", false, "\x1b[1;7A");
  checkBytes(L"S-<f1>", false, "\x1b[1;2P");
  checkBytes(L"C-<f5>", false, "\x1b[15;5~");
  checkBytes(L"M-<deletechar>", false, "\x1b[3;3~");
  checkBytes(L"C-a", false, "\x01");
  checkBytes(L"C-c", false, "\x03");
  checkBytes(L"C-Z", false, "\x1a");
  {
    const auto b = terminalKeyBytes(L"C-SPC", false);
    check("C-SPC", b && b->size() == 1 && (*b)[0] == 0 ? L"00" : L"x", L"00");
    const auto at = terminalKeyBytes(L"C-@", false);
    check("C-@", at && at->size() == 1 && (*at)[0] == 0 ? L"00" : L"x", L"00");
  }
  checkBytes(L"C-\\", false, "\x1c");
  checkBytes(L"C-]", false, "\x1d");
  checkBytes(L"C-^", false, "\x1e");
  checkBytes(L"C-_", false, "\x1f");
  checkBytes(L"C-/", false, "\x1f");
  checkBytes(L"a", false, "a");
  checkBytes(L"hello", false, "hello");
  checkBytes(L"あ", false, "\xe3\x81\x82");
  checkBytes(L"M-f", false, "\x1b" "f");
  checkBytes(L"M-RET", false, "\x1b\r");
  checkBytes(L"M-DEL", false, "\x1b\x7f");
  checkBytes(L"C-M-a", false, "\x1b\x01");
  checkBytes(L"<", false, "<");
  checkBytes(L"M-<", false, "\x1b<");
  checkBytes(L"<help>", false, "(error)");
  checkBytes(L"<f13>", false, "(error)");
  checkBytes(L"C-1", false, "(error)");
  checkBytes(L"C-;", false, "(error)");
  checkBytes(L"S-<backtab>", false, "(error)");
  std::printf("--- keys-os: %d pass, %d fail\n", passed, failed);
  return failed ? 1 : 0;
}
