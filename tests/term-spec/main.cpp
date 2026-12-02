// 端末の仕様（docs/spec/terminal.md）の必須の単体の確かめ。
// 解析器・キーの表・セッション（startDetached / injectOutput / injectExit / pump）にバイト列を直接渡すだけで、
// プロセス・シェル・ConPTY は 1 つも起こさない。念のため main の最初に偽の実行を入れ、ConPTY の起動を手前で止める。
//   powershell -File build.ps1 -Target nem-term-spec; build\nem-term-spec.exe
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/features/terminal/TerminalEmulator.h"
#include "../../src/features/terminal/TerminalKeys.h"
#include "../../src/features/terminal/TerminalSession.h"
#include "nem/Cells.h"
#include "nem/FakeProcess.h"

using nem::TermColor;
using nem::TerminalEmulator;
using nem::TermMouseEvent;

namespace {

int failed = 0, passed = 0;

void check(const char* name, bool ok, const std::string& detail = {}) {
  if (ok) {
    ++passed;
  } else {
    ++failed;
    std::printf("FAIL %s %s\n", name, detail.c_str());
  }
}

std::string hex(const std::string& s) {
  static const char* d = "0123456789ABCDEF";
  std::string r;
  for (const unsigned char c : s) {
    r += d[c >> 4];
    r += d[c & 15];
    r += ' ';
  }
  return r;
}

void bytes(const char* name, const std::string& got, const std::string& want) { check(name, got == want, "got " + hex(got) + " want " + hex(want)); }

std::string narrow(const std::wstring& s) {
  std::string r;
  for (const wchar_t c : s) {
    if (c >= 0x20 && c < 0x7F) {
      r += static_cast<char>(c);
    } else {
      char b[8];
      std::snprintf(b, sizeof b, "\\u%04X", static_cast<unsigned>(c));
      r += b;
    }
  }
  return r;
}

// 画面の行を | でつないだ物（末尾の空の行は落とす）
std::wstring screenOf(const TerminalEmulator& e) {
  std::vector<std::wstring> lines = e.screenLines();
  while (!lines.empty() && lines.back().empty()) lines.pop_back();
  std::wstring r;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (i) r += L'|';
    r += lines[i];
  }
  return r;
}

void screen(const char* name, const std::string& input, const std::wstring& want, int cols = 10, int rows = 4) {
  TerminalEmulator e(cols, rows);
  e.feed(input);
  check(name, screenOf(e) == want, "got [" + narrow(screenOf(e)) + "] want [" + narrow(want) + "]");
}

void cursor(const char* name, const std::string& input, int row, int col, int cols = 10, int rows = 4) {
  TerminalEmulator e(cols, rows);
  e.feed(input);
  check(name, e.cursor().row == row && e.cursor().col == col,
        "got " + std::to_string(e.cursor().row) + "," + std::to_string(e.cursor().col) + " want " + std::to_string(row) + "," + std::to_string(col));
}

nem::TermStyle styleAt(const TerminalEmulator& e, int row, int col) {
  return e.style(e.screen()[static_cast<std::size_t>(row)][static_cast<std::size_t>(col)].style);
}

const char* kFill = "AAAA\r\nBBBB\r\nCCCC\r\nDDDD";

void controls() {
  // §3.1 C0
  screen("c0-bel-del-ignored", "a\x07\x7F" "b", L"ab");
  screen("c0-bs", "abc\b\bX", L"aXc");
  cursor("c0-bs-stops", "\b\b", 0, 0);
  cursor("c0-ht", "a\t", 0, 8, 20);
  cursor("c0-ht-last", "a\t\t\t", 0, 9, 10);
  screen("c0-lf-vt-ff", "a\n\x0B\x0C" "b", L"a|||" L" b");
  screen("c0-cr", "abc\rX", L"Xbc");
  screen("c0-inside-csi", "abc\x1b[\r1CX", L"aXc");
  // §3.2 ESC
  screen("esc-dcs-pm-apc-skipped", "a\x1bPq#0\x1b\\b\x1b^x\x07" "c\x1b_y\x1b\\d\x1bXz\x1b\\e", L"abcde");
  screen("esc-charset-skipped", "\x1b(0qq\x1b)B\x1b*A\x1b+A!", L"qq!");
  screen("esc-7-8", "ab\x1b" "7\x1b[3;3Hx\x1b" "8c", L"abc||  x");
  screen("esc-D-E-M", "a\x1b" "Db\x1b" "Ec\x1bM\x1bMd", L"ad| b|c");
  screen("esc-ris", std::string(kFill) + "\x1b[?25l\x1b[2;3r\x1b" "cZ", L"Z");
  screen("esc-keypad-ignored", "a\x1b=\x1b>\x1b\\b", L"ab");
}

void csi() {
  screen("ich", "abcd\x1b[1;2H\x1b[2@", L"a  bcd");
  screen("ich-overflow", "abcdefghij\x1b[1;1H\x1b[3@", L"   abcdefg");
  cursor("cuu-cud-cuf-cub", "\x1b[3;3H\x1b[A\x1b[2C\x1b[D\x1b[B\x1b[0B", 3, 3);
  cursor("vpr-hpr", "\x1b[2e\x1b[3a", 2, 3);
  cursor("cnl", "abc\x1b[2E", 2, 0);
  cursor("cpl", "\x1b[3;4H\x1b[F", 1, 0);
  cursor("cha-hpa", "\x1b[5G", 0, 4);
  cursor("hpa", "\x1b[7`", 0, 6);
  cursor("cup-hvp", "\x1b[2;3f", 1, 2);
  cursor("cup-clamp", "\x1b[99;99H", 3, 9);
  cursor("param-cap", "\x1b[999999999999C", 0, 9);
  screen("ed0", std::string(kFill) + "\x1b[2;3H\x1b[J", L"AAAA|BB");
  screen("ed1", std::string(kFill) + "\x1b[2;3H\x1b[1J", L"|   B|CCCC|DDDD");
  screen("ed2", std::string(kFill) + "\x1b[2J", L"");
  screen("el0", "abcdef\x1b[1;3H\x1b[K", L"ab");
  screen("el1", "abcdef\x1b[1;3H\x1b[1K", L"   def");
  screen("el2", "abcdef\x1b[2K", L"");
  // 折り返し待ちの間の消去は、待ちを解く（nem.mac の eraseLine）
  screen("el-clears-pending-wrap", "0123456789\x1b[KX", L"012345678X");
  screen("ed0-clears-pending-wrap", "0123456789\x1b[JX", L"012345678X");
  screen("il", std::string(kFill) + "\x1b[2;1H\x1b[L", L"AAAA||BBBB|CCCC");
  screen("dl", std::string(kFill) + "\x1b[2;1H\x1b[M", L"AAAA|CCCC|DDDD");
  screen("il-outside-region", std::string(kFill) + "\x1b[2;3r\x1b[4;1H\x1b[L", L"AAAA|BBBB|CCCC|DDDD");
  screen("dch", "abcdef\x1b[1;2H\x1b[2P", L"adef");
  screen("su", std::string(kFill) + "\x1b[S", L"BBBB|CCCC|DDDD");
  screen("sd", std::string(kFill) + "\x1b[T", L"|AAAA|BBBB|CCCC");
  {
    TerminalEmulator e(10, 4);
    e.feed(std::string(kFill) + "\x1b[6S");
    check("su-more-than-height-pushes-n-lines", e.scrollback().size() == 6, std::to_string(e.scrollback().size()));
  }
  screen("ech", "abcdef\x1b[1;2H\x1b[3X", L"a   ef");
  cursor("vpa", "ab\x1b[3d", 2, 2);
  screen("irm", "abc\x1b[1;1H\x1b[4hXY\x1b[4lZ", L"XYZbc");
  {
    TerminalEmulator e(10, 4);
    bytes("dsr5", e.feed("\x1b[5n"), "\x1b[0n");
    bytes("dsr6", e.feed("\x1b[2;3H\x1b[6n"), "\x1b[2;3R");
    bytes("da", e.feed("\x1b[c"), "\x1b[?62;22c");
    bytes("da0", e.feed("\x1b[0c"), "\x1b[?62;22c");
    bytes("da2", e.feed("\x1b[>c"), "\x1b[>0;10;1c");
  }
  screen("decstbm-scroll", std::string(kFill) + "\x1b[2;3r\x1b[3;1H\n", L"AAAA|CCCC||DDDD");
  cursor("decstbm-homes", "\x1b[3;3H\x1b[2;3r", 0, 0);
  cursor("decstbm-bottom-zero-is-rows", "\x1b[3;3H\x1b[1;0r", 0, 0);
  cursor("decstbm-bad-ignored", "\x1b[3;3H\x1b[3;2r", 2, 2);
  screen("scosc-scorc", "ab\x1b[s\x1b[3;3Hx\x1b[uc", L"abc||  x");
  screen("window-op-and-intermediate-ignored", "a\x1b[22;0;0t\x1b[2 q\x1b[>4;2m\x1b[>1u\x1b[<ub\x1b[?2026h\x1b[?1004h\x1b[?9001h\x1b[?2026$pc", L"abc");
  // 消去で空けたセルは背景色だけ。ICH・DCH は既定
  {
    TerminalEmulator e(10, 4);
    e.feed("\x1b[1;44mabc\x1b[1;1H\x1b[2K");
    check("bce-el", styleAt(e, 0, 5).bg.kind == TermColor::Palette && styleAt(e, 0, 5).bg.value == 4 && styleAt(e, 0, 5).attrs == 0);
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("\x1b[44m\x1b[L");
    check("bce-il-without-prior-erase", styleAt(e, 0, 3).bg.kind == TermColor::Palette && styleAt(e, 0, 3).bg.value == 4);
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("\x1b[45m\x1b[M");
    check("bce-dl-without-prior-erase", styleAt(e, 3, 3).bg.kind == TermColor::Palette && styleAt(e, 3, 3).bg.value == 5);
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("[1;31;46m[L");
    check("bce-il-with-attrs", styleAt(e, 0, 3).bg.kind == TermColor::Palette && styleAt(e, 0, 3).bg.value == 6 && styleAt(e, 0, 3).attrs == 0);
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("ab\x1b[44m\x1b[1;1H\x1b[@\x1b[2;1Hab\x1b[2;1H\x1b[P");
    check("ich-dch-default", styleAt(e, 0, 0).bg.kind == TermColor::Default && styleAt(e, 1, 9).bg.kind == TermColor::Default);
  }
}

void modesAndSgr() {
  {
    TerminalEmulator e(10, 4);
    e.feed("\x1b[?1h\x1b[?25l\x1b[?2004h\x1b[?1002h\x1b[?1006h\x1b[?1007h");
    const auto& m = e.modes();
    check("decset", m.appCursor && !e.cursor().visible && m.bracketedPaste && m.mouseTracking == 1002 && m.mouseSgr && m.alternateScroll);
    e.feed("\x1b[?1000l");
    check("mouse-off-other-number-keeps", e.modes().mouseTracking == 1002);
    e.feed("\x1b[?1003h\x1b[?1003l\x1b[?1l\x1b[?25h\x1b[?2004l\x1b[?1006l");
    check("decrst", e.modes().mouseTracking == 0 && !e.modes().appCursor && e.cursor().visible && !e.modes().bracketedPaste && !e.modes().mouseSgr);
  }
  screen("decawm-off", "\x1b[?7l0123456789ABC", L"012345678C");
  screen("decawm-on-wraps", "0123456789AB", L"0123456789|AB");
  cursor("pending-wrap-col", "0123456789", 0, 9);
  screen("alt-47", "main\x1b[?47halt\x1b[?47l", L"main");
  screen("alt-1047", "main\x1b[?1047h\x1b[Halt\x1b[?1047l", L"main");
  screen("alt-is-empty-on-entry", "main\x1b[?1049h\x1b[Hx\x1b[?1049l\x1b[?1049h", L"");
  cursor("alt-1049-restores-cursor", "ab\x1b[?1049h\x1b[3;5Hzz\x1b[?1049l", 0, 2);
  {
    TerminalEmulator e(10, 3);
    e.feed("\x1b[?1049h1\r\n2\r\n3\r\n4\r\n5");
    check("alt-no-history", e.scrollback().empty());
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("\x1b[1;2;3;4;7;9mA\x1b[22mB\x1b[23;24;27;29mC");
    check("sgr-attrs", styleAt(e, 0, 0).attrs == (nem::TermBold | nem::TermDim | nem::TermItalic | nem::TermUnderline | nem::TermInverse | nem::TermStrike));
    check("sgr-22", styleAt(e, 0, 1).attrs == (nem::TermItalic | nem::TermUnderline | nem::TermInverse | nem::TermStrike));
    check("sgr-resets", styleAt(e, 0, 2).attrs == 0);
  }
  {
    TerminalEmulator e(20, 4);
    e.feed("\x1b[31;42mA\x1b[97;103mB\x1b[39;49mC\x1b[38;5;196;48;5;240mD\x1b[38;2;1;2;3mE\x1b[48:2::4:5:6mF\x1b[mG\x1b[38:5:33mH\x1b[0;5;8;21;53mI\x1b[38:2:7:8:9mJ");
    auto is = [&](int col, bool fg, TermColor::Kind kind, std::uint32_t v) {
      const auto s = styleAt(e, 0, col);
      const auto c = fg ? s.fg : s.bg;
      return c.kind == kind && (kind == TermColor::Default || c.value == v);
    };
    check("sgr-16", is(0, true, TermColor::Palette, 1) && is(0, false, TermColor::Palette, 2));
    check("sgr-bright", is(1, true, TermColor::Palette, 15) && is(1, false, TermColor::Palette, 11));
    check("sgr-39-49", is(2, true, TermColor::Default, 0) && is(2, false, TermColor::Default, 0));
    check("sgr-256", is(3, true, TermColor::Palette, 196) && is(3, false, TermColor::Palette, 240));
    check("sgr-rgb", is(4, true, TermColor::Rgb, 0x010203));
    check("sgr-rgb-colon-empty-space", is(5, false, TermColor::Rgb, 0x040506));
    check("sgr-m-empty", is(6, true, TermColor::Default, 0) && styleAt(e, 0, 6).attrs == 0);
    check("sgr-256-colon", is(7, true, TermColor::Palette, 33));
    check("sgr-unsupported-ignored", styleAt(e, 0, 8) == nem::TermStyle{});
    check("sgr-rgb-colon-no-space", is(9, true, TermColor::Rgb, 0x070809));
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("\x1b[4:3mA");
    check("sgr-colon-reads-as-semicolon", styleAt(e, 0, 0).attrs == (nem::TermUnderline | nem::TermItalic));
  }
}

void osc() {
  TerminalEmulator e(40, 4);
  e.feed("\x1b]0;title zero\x07");
  check("osc0", e.title() == L"title zero");
  e.feed("\x1b]2;\xE9\xA1\x8C\x1b\\");
  check("osc2-st", e.title() == L"\x984C");
  e.feed("\x1b]0\x07");
  check("osc-without-semicolon-ignored", e.title() == L"\x984C");
  e.feed("\x1b]7;file://h/C:/a%20b\x07");
  check("osc7", e.workingDirectoryUri() == "file://h/C:/a%20b");
  e.setDefaultColors(0x000000, 0xFFFFFF);
  bytes("osc11-bel", e.feed("\x1b]11;?\x07"), "\x1b]11;rgb:ffff/ffff/ffff\x07");
  bytes("osc10-st", e.feed("\x1b]10;?\x1b\\"), "\x1b]10;rgb:0000/0000/0000\x1b\\");
  e.feed("\x1b]8;;http://x\x07link\x1b]8;;\x07\x1b]52;c;QUJD\x07\x1b]133;A\x07");
  check("osc-unsupported-silent", screenOf(e) == L"link");
  e.feed("\r\x1b]0;" + std::string(10000, 'x') + "\x07ok");
  check("osc-long-capped", screenOf(e) == L"okk\x6B" || screenOf(e) == L"oknk", "got " + narrow(screenOf(e)));
  check("osc-title-4096", e.title().size() <= 4096);
}

void textAndScroll() {
  screen("invalid-utf8", "a\xFF" "b\xC3" "c", L"a\xFFFD" L"b\xFFFD" L"c");
  {
    TerminalEmulator e(10, 3);
    e.feed("1\r\n2\r\n3\r\n4\r\n5");
    check("history-push", e.scrollback().size() == 2 && e.rowText(e.scrollback()[0]) == L"1");
    e.feed("\x1b[3J");
    check("ed3-clears-screen-and-history", e.scrollback().empty() && screenOf(e).empty() && e.scrollbackClearCount() == 1);
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("top\x1b[2;4r\x1b[4;1H1\r\n2\r\n3\r\n4\r\n5");
    check("region-not-from-top-no-history", e.scrollback().empty());
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("\x1b[1;3r\x1b[3;1H1\r\n2\r\n3");
    check("region-from-top-pushes-history", e.scrollback().size() == 2);
  }
  {
    TerminalEmulator e(10, 3);
    std::string s;
    for (int i = 0; i < 6000; ++i) s += std::to_string(i) + "\r\n";
    e.feed(s);
    check("history-5000", e.scrollback().size() == 5000 && e.scrollbackDropped() == 6000 - 2 - 5000,
          std::to_string(e.scrollback().size()) + " " + std::to_string(e.scrollbackDropped()));
  }
  // §3.9
  {
    TerminalEmulator e(10, 6);
    e.feed("1\r\n2");
    e.resize(10, 3);
    check("shrink-drops-blank-bottom", screenOf(e) == L"1|2" && e.scrollback().empty());
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("1\r\n2\r\n3\r\n4");
    e.resize(10, 2);
    check("shrink-pushes-top", screenOf(e) == L"3|4" && e.scrollback().size() == 2 && e.cursor().row == 1);
    e.resize(10, 4);
    check("grow-adds-bottom", screenOf(e) == L"3|4" && e.cursor().row == 1 && e.screen().size() == 4);
  }
  {
    TerminalEmulator e(10, 4);
    e.feed("abcdefgh");
    e.resize(5, 4);
    e.resize(10, 4);
    check("no-reflow-truncate", screenOf(e) == L"abcde");
  }
  // 代替画面の間に縮めても、本画面の下の行（直前の出力と入力の行）を失わない（nem.mac は suffix で下を残す）
  {
    TerminalEmulator e(10, 6);
    e.feed("1\r\n2\r\n3\r\n4\r\n5\r\nprompt\x1b[?1049h");
    e.resize(10, 3);
    e.feed("\x1b[?1049l");
    check("alt-shrink-keeps-bottom-of-main", screenOf(e) == L"4|5|prompt", narrow(screenOf(e)));
    check("alt-shrink-keeps-cursor-on-prompt", e.cursor().row == 2 && e.cursor().col == 6, std::to_string(e.cursor().row));
    check("alt-shrink-lines-go-to-history", e.scrollback().size() == 3 && e.rowText(e.scrollback()[0]) == L"1",
          std::to_string(e.scrollback().size()));
  }
  {
    TerminalEmulator e(10, 6);
    e.feed("top\x1b[?1049h");
    e.resize(10, 3);
    e.feed("\x1b[?1049l");
    check("alt-shrink-drops-blank-bottom-first", screenOf(e) == L"top" && e.scrollback().empty(), narrow(screenOf(e)));
  }
}

void mouse() {
  auto ev = [](TermMouseEvent::Type t, int col, int row, int button = 0, bool control = false) {
    TermMouseEvent m;
    m.type = t;
    m.col = col;
    m.row = row;
    m.button = button;
    m.control = control;
    return m;
  };
  auto get = [](const TerminalEmulator& e, const TermMouseEvent& m) { return e.mouseBytes(m).value_or("(none)"); };
  TerminalEmulator e(80, 24);
  check("mouse-off", !e.mouseBytes(ev(TermMouseEvent::Press, 0, 0)));
  e.feed("\x1b[?1000h\x1b[?1006h");
  bytes("mouse-sgr-press", get(e, ev(TermMouseEvent::Press, 4, 2)), "\x1b[<0;5;3M");
  bytes("mouse-sgr-release", get(e, ev(TermMouseEvent::Release, 4, 2)), "\x1b[<0;5;3m");
  bytes("mouse-wheel-ctrl", get(e, ev(TermMouseEvent::WheelUp, 0, 0, 0, true)), "\x1b[<80;1;1M");
  check("mouse-drag-needs-1002", !e.mouseBytes(ev(TermMouseEvent::Drag, 1, 1)));
  e.feed("\x1b[?1002h");
  bytes("mouse-drag-right", get(e, ev(TermMouseEvent::Drag, 1, 1, 2)), "\x1b[<34;2;2M");
  check("mouse-move-needs-1003", !e.mouseBytes(ev(TermMouseEvent::Move, 1, 1)));
  e.feed("\x1b[?1003h");
  bytes("mouse-move", get(e, ev(TermMouseEvent::Move, 1, 1)), "\x1b[<35;2;2M");
  bytes("mouse-outside-clamped", get(e, ev(TermMouseEvent::Press, 999, 999)), "\x1b[<0;80;24M");
  bytes("mouse-button-clamped", get(e, ev(TermMouseEvent::Press, 0, 0, 9)), "\x1b[<2;1;1M");
  TerminalEmulator x(80, 24);
  x.feed("\x1b[?1000h");
  bytes("mouse-x10", get(x, ev(TermMouseEvent::Press, 9, 4)), std::string("\x1b[M\x20\x2A\x25"));
  bytes("mouse-x10-release", get(x, ev(TermMouseEvent::Release, 0, 0, 2)), std::string("\x1b[M\x23\x21\x21"));
  TerminalEmulator wide(300, 24);
  wide.feed("\x1b[?1000h");
  check("mouse-x10-224", !wide.mouseBytes(ev(TermMouseEvent::Press, 223, 0)));
}

void keys() {
  auto key = [](const wchar_t* k, bool app = false) { return nem::terminalKeyBytes(k, app).value_or("(none)"); };
  struct Row { const wchar_t* key; const char* want; };
  static const Row table[] = {
      {L"RET", "\r"}, {L"S-RET", "\x1b\r"}, {L"TAB", "\t"}, {L"<backtab>", "\x1b[Z"}, {L"DEL", "\x7F"},
      {L"ESC", "\x1b"}, {L"C-[", "\x1b"}, {L"SPC", " "},
      {L"<up>", "\x1b[A"}, {L"<down>", "\x1b[B"}, {L"<right>", "\x1b[C"}, {L"<left>", "\x1b[D"},
      {L"<home>", "\x1b[H"}, {L"<end>", "\x1b[F"},
      {L"<f1>", "\x1bOP"}, {L"<f2>", "\x1bOQ"}, {L"<f3>", "\x1bOR"}, {L"<f4>", "\x1bOS"},
      {L"<insert>", "\x1b[2~"}, {L"<deletechar>", "\x1b[3~"}, {L"<prior>", "\x1b[5~"}, {L"<next>", "\x1b[6~"},
      {L"<f5>", "\x1b[15~"}, {L"<f6>", "\x1b[17~"}, {L"<f7>", "\x1b[18~"}, {L"<f8>", "\x1b[19~"}, {L"<f9>", "\x1b[20~"},
      {L"<f10>", "\x1b[21~"}, {L"<f11>", "\x1b[23~"}, {L"<f12>", "\x1b[24~"},
      {L"S-<up>", "\x1b[1;2A"}, {L"M-<left>", "\x1b[1;3D"}, {L"C-<right>", "\x1b[1;5C"}, {L"C-M-<up>", "\x1b[1;7A"},
      {L"S-<f1>", "\x1b[1;2P"}, {L"C-<f5>", "\x1b[15;5~"}, {L"M-<deletechar>", "\x1b[3;3~"}, {L"C-M-S-<end>", "\x1b[1;8F"},
      {L"C-a", "\x01"}, {L"C-c", "\x03"}, {L"C-g", "\x07"}, {L"C-z", "\x1A"}, {L"C-A", "\x01"},
      {L"C-\\", "\x1C"}, {L"C-]", "\x1D"}, {L"C-^", "\x1E"}, {L"C-_", "\x1F"}, {L"C-/", "\x1F"},
      {L"a", "a"}, {L"hello", "hello"}, {L"\x3042", "\xE3\x81\x82"}, {L"<", "<"}, {L"<>", "<>"},
      {L"M-f", "\x1b" "f"}, {L"M-RET", "\x1b\r"}, {L"M-DEL", "\x1b\x7F"}, {L"C-M-a", "\x1b\x01"}, {L"M-<", "\x1b<"},
  };
  for (const Row& r : table) {
    const std::string name = "key " + narrow(r.key);
    bytes(name.c_str(), key(r.key), r.want);
  }
  bytes("key-C-SPC", key(L"C-SPC"), std::string(1, '\0'));
  bytes("key-C-@", key(L"C-@"), std::string(1, '\0'));
  bytes("key-app-up", key(L"<up>", true), "\x1bOA");
  bytes("key-app-home", key(L"<home>", true), "\x1bOH");
  bytes("key-app-modified", key(L"S-<up>", true), "\x1b[1;2A");
  for (const wchar_t* k : {L"<help>", L"<f13>", L"S-<backtab>", L"C-1", L"C-;", L"<kp-0>", L"C-M-<"}) {
    const std::string name = "key-unsendable " + narrow(k);
    check(name.c_str(), !nem::terminalKeyBytes(k, false));
  }
  bytes("paste-bracketed", nem::terminalPasteBytes(L"a\nb", true), "\x1b[200~a\rb\x1b[201~");
  bytes("paste-plain", nem::terminalPasteBytes(L"a\r\nb\nc", false), "a\rb\rc");
  // S-60: 2004 が on のとき、本文の ESC [ 201 ~ は取り除く（取り除いた跡でまた現れても残らない）。off のときは変えない
  bytes("paste-strip-end", nem::terminalPasteBytes(L"a\x1b[201~rm\nb", true), "\x1b[200~arm\rb\x1b[201~");
  bytes("paste-strip-nested", nem::terminalPasteBytes(L"x\x1b[2\x1b[201~01~y", true), "\x1b[200~xy\x1b[201~");
  bytes("paste-strip-multi", nem::terminalPasteBytes(L"\x1b[201~\x1b[201~z\x1b[201~", true), "\x1b[200~z\x1b[201~");
  bytes("paste-keep-other-esc", nem::terminalPasteBytes(L"a\x1b[200~b\x1b[31mc", true), "\x1b[200~a\x1b[200~b\x1b[31mc\x1b[201~");
  bytes("paste-plain-keeps-end", nem::terminalPasteBytes(L"a\x1b[201~b", false), "a\x1b[201~b");
  bytes("send-string", nem::terminalStringBytes(L"ls\r"), "ls\r");
  check("login-shell-nologo", nem::loginShellCommandLine(L"C:\\Program Files\\PowerShell\\7\\pwsh.exe") ==
                                  L"\"C:\\Program Files\\PowerShell\\7\\pwsh.exe\" -NoLogo");
  check("command-line-passed-as-is", nem::shellCommandLine(L"C:\\ps\\pwsh.exe", L"claude --resume") == L"C:\\ps\\pwsh.exe -NoLogo -Command \"claude --resume\"");
  check("login-shell-cmd", nem::loginShellCommandLine(L"C:\\Windows\\system32\\cmd.exe") == L"C:\\Windows\\system32\\cmd.exe");
}

struct Feed {
  std::unique_ptr<nem::TerminalSession> s;
  std::vector<std::wstring> history;
  nem::TerminalScreenSnapshot screen;
  std::string written;
  std::uint32_t exit = 0xFFFFFFFF;
  std::vector<std::string> order;
  Feed(int cols, int rows) : s(nem::TerminalSession::create(cols, rows)) {
    nem::TerminalSessionCallbacks cb;
    cb.onScreen = [this](const std::vector<nem::TerminalLine>& news, const nem::TerminalScreenSnapshot& snap) {
      if (snap.scrollbackClearCount != screen.scrollbackClearCount) history.clear();
      for (const auto& l : news) history.push_back(l.text);
      screen = snap;
      order.push_back("screen");
    };
    cb.onExit = [this](std::uint32_t code) {
      exit = code;
      order.push_back("exit");
    };
    s->startDetached(std::move(cb), [this](std::string_view b) { written += std::string(b); });
  }
};

void session() {
  {
    Feed f(10, 4);
    f.s->injectOutput("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" "abc");
    f.s->pump();
    check("proj-line", f.screen.lines[0].text == L"\x65E5\x672C\x8A9E" L"abc" && f.screen.lines.size() == 4);
    check("proj-cursor", f.screen.cursorCol == 9 && f.screen.cursorTextOffset == 6);
    f.s->injectOutput("\r\x1b[1;2H");
    f.s->pump();
    check("proj-cursor-inside-wide-is-that-char", f.screen.cursorCol == 1 && f.screen.cursorTextOffset == 0, std::to_string(f.screen.cursorTextOffset));
    f.s->injectOutput("\x1b[2;6H");
    f.s->pump();
    check("proj-cursor-row-keeps-blanks", f.screen.lines[1].text == L"     " && f.screen.cursorTextOffset == 5);
    check("screen-lines-drop-trailing", f.s->screenLines()[1].empty());
  }
  {
    Feed f(10, 4);
    f.s->injectOutput("\x1b[44m  \x1b[0m|\x1b[7m \x1b[0m\x1b[4m \x1b[0m\r\n x   ");
    f.s->pump();
    check("proj-used-cells", f.screen.lines[0].text == L"  |  " && f.screen.lines[1].text == L" x   ", narrow(f.screen.lines[1].text));
  }
  {
    Feed f(100, 40);  // §11: 40 行 × 100 桁
    std::string all;
    for (int i = 1; i <= 50000; ++i) all += std::to_string(i) + "\r\n";
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t at = 0; at < all.size(); at += 4096) {
      f.s->injectOutput(std::string_view(all).substr(at, 4096));
      f.s->pump();
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    f.s->injectExit(0);
    f.s->pump();
    check("seq-50000-last", f.screen.lines[38].text == L"50000" && f.exit == 0);
    check("seq-50000-under-15s", ms < 15000);
    std::printf("info: 50000 行を解析器とセッションに流す %lld ms（バッファへの写し・描画・子は含まない）\n", static_cast<long long>(ms));
    check("history-delta", f.history.size() >= 5000 && f.history.back() == L"49961", narrow(f.history.empty() ? L"" : f.history.back()));
  }
  {
    Feed f(10, 3);
    f.s->injectOutput("1\r\n2\r\n3\r\n4\r\n5");
    f.s->pump();
    f.s->injectOutput("\x1b[3J\x1b[Ha\r\nb\r\nc\r\nd\r\ne\r\nf\r\ng\r\nh");
    f.s->pump();
    check("ed3-resend-all-history", f.history.size() == 5 && f.history[0] == L"a" && f.history[4] == L"e", std::to_string(f.history.size()));
  }
  {
    Feed f(10, 3);
    f.s->injectOutput("last");
    f.s->injectExit(3);
    f.s->pump();
    check("exit-after-last-screen", f.order.size() == 2 && f.order[0] == "screen" && f.order[1] == "exit" && f.screen.lines[0].text == L"last");
    f.s->sendString(L"x");
    f.s->interrupt();
    f.s->paste(L"y");
    check("send-after-exit-silent", f.s->sendKey(L"RET") && f.s->sendKey(L"<help>") && f.written.empty() && !f.s->running());
    check("exit-text", nem::terminalExitText(3) == L"\n\n[Process exited 3]\n");
  }
  {
    Feed f(10, 3);
    f.s->injectOutput("\x1b[6n");
    check("reply-goes-to-child", f.written == "\x1b[1;1R");
    f.written.clear();
    f.s->injectOutput("\x1b[?2004h\x1b[?1h");
    f.s->paste(L"a\nb");
    f.s->sendKey(L"<up>");
    f.s->interrupt();
    bytes("send-order", f.written, "\x1b[200~a\rb\x1b[201~\x1bOA\x03");
    check("send-unsendable", !f.s->sendKey(L"<help>"));
    f.s->resize(3, 1);
    check("resize-min", f.s->cols() == 10 && f.s->rows() == 2);
  }
  {
    auto dir = [](const char* uri) { return nem::terminalDirectoryFromUri(uri).value_or(L"(none)"); };
    check("osc7-drive", dir("file://host/C:/Users/a") == L"C:\\Users\\a", narrow(dir("file://host/C:/Users/a")));
    check("osc7-empty-host", dir("file:///c:/a%20b/") == L"C:\\a b");
    check("osc7-drive-root", dir("file:///C:/") == L"C:\\");
    check("osc7-not-file", dir("http://x/y") == L"(none)");
  }
}

}  // namespace

int main() {
  // 偽の実行を入れる（これで ConPTY は CreateProcess の手前で止まる。この検査は start() を呼ばない）
  nem::fakeproc::handler() = [](const std::wstring&, const std::wstring&, const std::string&) {
    nem::fakeproc::Run r;
    r.error = L"偽の実行の間は子を起こしません";
    return r;
  };
  controls();
  csi();
  modesAndSgr();
  osc();
  textAndScroll();
  mouse();
  keys();
  session();
  // 画面とマウスの桁は、エミュレータが使ったマスの数と同じ（書記素にまとまる字でも）
  for (const char* s : {"a", "\xE6\x97\xA5", "e\xCC\x81", "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD", "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9",
                        "\xF0\x9F\x87\xAF\xF0\x9F\x87\xB5", "\xE0\xA4\x95\xE0\xA5\x8D\xE0\xA4\xB7", "\xE2\x98\x80\xEF\xB8\x8F"}) {
    TerminalEmulator e(40, 2);
    e.feed(s);
    const int cells = nem::core::gridCells(e.screenLines()[0]);
    check("grid-cells", cells == e.cursor().col, std::to_string(cells) + " vs " + std::to_string(e.cursor().col));
  }
  std::printf("%d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
