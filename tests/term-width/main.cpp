// 端末エミュレータの文字の幅（terminal.md §3.7）の単体の確かめ。解析器にバイト列を直接渡すだけで、
// プロセス・シェル・ConPTY は起こさない。
//   powershell -File next\build.ps1 -Target nem-term-test; next\build\nem-term-test.exe
#include <icu.h>

#include <cstdio>
#include <string>
#include <vector>

#include "../../src/features/terminal/TerminalEmulator.h"
#include "nem/Cells.h"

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

std::string utf8(char32_t c) {
  std::string s;
  if (c < 0x80) {
    s += static_cast<char>(c);
  } else if (c < 0x800) {
    s += static_cast<char>(0xC0 | (c >> 6));
    s += static_cast<char>(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    s += static_cast<char>(0xE0 | (c >> 12));
    s += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    s += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    s += static_cast<char>(0xF0 | (c >> 18));
    s += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
    s += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    s += static_cast<char>(0x80 | (c & 0x3F));
  }
  return s;
}

std::string utf8(const std::u32string& s) {
  std::string r;
  for (char32_t c : s) r += utf8(c);
  return r;
}

std::string at(const nem::TerminalEmulator& e) {
  return "(row " + std::to_string(e.cursor().row) + " col " + std::to_string(e.cursor().col) + ")";
}

// text を空の画面に流した後のカーソルの桁
void advance(const char* name, const std::u32string& text, int columns) {
  nem::TerminalEmulator e(40, 4);
  e.feed(utf8(text));
  check(name, e.cursor().row == 0 && e.cursor().col == columns, at(e) + " 期待の桁 " + std::to_string(columns));
}

// §3.7 の範囲を、解析器の表とは別に書き写したもの
bool specRange(char32_t v) {
  static const char32_t r[][2] = {{0x1100, 0x115F},   {0x2E80, 0x303E},   {0x3041, 0x33FF},   {0x3400, 0x4DBF},
                                  {0x4E00, 0x9FFF},   {0xA000, 0xA4CF},   {0xA960, 0xA97F},   {0xAC00, 0xD7A3},
                                  {0xF900, 0xFAFF},   {0xFE10, 0xFE19},   {0xFE30, 0xFE6F},   {0xFF00, 0xFF60},
                                  {0xFFE0, 0xFFE6},   {0x1F300, 0x1F64F}, {0x1F900, 0x1F9FF}, {0x20000, 0x2FFFD},
                                  {0x30000, 0x3FFFD}};
  for (const auto& x : r)
    if (v >= x[0] && v <= x[1]) return true;
  return false;
}

}  // namespace

int main() {
  // ---- 桁の進み
  advance("ascii", U"abc", 3);
  advance("hiragana", U"あ", 2);
  advance("circled-digit-is-1", U"①", 1);
  advance("reference-mark-is-1", U"※", 1);
  advance("box-drawing-is-1", U"─", 1);
  advance("arrow-is-1", U"→", 1);
  advance("emoji-1F600", U"\U0001F600", 2);
  advance("emoji-presentation-231A", U"⌚", 2);
  advance("text-presentation-2600", U"☀", 1);
  advance("2600+FE0F-stays-1-in-terminal", U"☀️", 1);  // display.md §1.1 の FE0F → 2 は端末に無い
  advance("halfwidth-FF61", U"｡", 1);
  advance("halfwidth-katakana", U"ｱ", 1);
  advance("fullwidth-A", U"Ａ", 2);
  advance("fullwidth-FFE6", U"￦", 2);
  advance("combining-acute", U"é", 1);
  advance("combining-dakuten", U"が", 2);
  advance("skin-tone", U"\U0001F44D\U0001F3FD", 2);
  advance("zwj-two-people", U"\U0001F468‍\U0001F469", 4);

  // ---- terminal.md §9 の例: 日本語abc の後ろの col は 9、行の文字は 6
  {
    nem::TerminalEmulator e(40, 4);
    e.feed(utf8(U"日本語abc"));
    check("spec9-col", e.cursor().col == 9, at(e));
    check("spec9-line", e.screenLines()[0] == L"日本語abc");
    const auto& row = e.screen()[0];
    check("wide-cells", row[0].width == 2 && row[1].width == 0 && row[0].ch == U'日' && row[6].width == 1 && row[6].ch == U'a');
  }
  // ---- 結合文字は直前のセルにつなぐ
  {
    nem::TerminalEmulator e(40, 4);
    e.feed(utf8(U"がx"));
    check("combining-joins-cell", e.screenLines()[0] == L"\x304B\x3099x" && e.screen()[0][2].ch == U'x');
  }
  // ---- UTF-8 が 2 回の feed に分かれても同じ
  {
    nem::TerminalEmulator e(40, 4);
    const std::string s = utf8(U"あ");
    e.feed(s.substr(0, 1));
    e.feed(s.substr(1));
    check("split-utf8", e.cursor().col == 2 && e.screenLines()[0] == L"あ", at(e));
  }
  // ---- ちょうど入る全角と、最後の桁に来た全角
  {
    nem::TerminalEmulator e(10, 4);
    e.feed("12345678" + utf8(U"あ"));
    check("wide-fits-last-two", e.screen()[0][8].width == 2 && e.screen()[0][9].width == 0 && e.cursor().row == 0, at(e));
    e.feed("z");
    check("wrap-after-full", e.screenLines()[1] == L"z", at(e));
  }
  {
    nem::TerminalEmulator e(10, 4);
    e.feed("123456789" + utf8(U"あ"));
    check("wide-at-last-column-wraps",
          e.screenLines()[0] == L"123456789" && e.screenLines()[1] == L"あ" && e.cursor().row == 1 && e.cursor().col == 2, at(e));
  }
  {
    nem::TerminalEmulator e(10, 4);
    e.feed("\x1b[?7l123456789" + utf8(U"あ"));
    check("wide-at-last-column-nowrap-dropped", e.screenLines()[0] == L"123456789" && e.screenLines()[1].empty(), at(e));
  }
  // ---- 全角の片方を上書きしたら、もう片方は空白
  {
    nem::TerminalEmulator e(10, 4);
    e.feed(utf8(U"あい") + "\x1b[1;2Hx");
    check("overwrite-right-half", e.screenLines()[0] == std::wstring(L" x") + L"い");
    e.feed("\x1b[1;3Hy");
    check("overwrite-left-half", e.screenLines()[0] == L" xy");
  }

  // ---- 全部の符号位置: 解析器の幅を、§3.7 の範囲と OS の ICU の Emoji_Presentation から作った物と比べる。
  //      OS の ICU が知らない（未割り当ての）符号位置は、表の版（Unicode 16）との違いになるので数だけ出す
  {
    int mismatch = 0, newer = 0;
    std::string first;
    for (char32_t c = 0; c <= 0x10FFFF; ++c) {
      if (c >= 0xD800 && c <= 0xDFFF) continue;
      const int got = nem::termCharWidth(c);
      const int8_t type = u_charType(static_cast<UChar32>(c));
      const bool combining = c >= 0x300 && (c == 0x200D || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0x1F3FB && c <= 0x1F3FF) ||
                                            type == U_NON_SPACING_MARK || type == U_ENCLOSING_MARK ||
                                            type == U_COMBINING_SPACING_MARK);
      const bool wide = c >= 0x1100 && (specRange(c) || u_hasBinaryProperty(static_cast<UChar32>(c), UCHAR_EMOJI_PRESENTATION));
      const int want = combining ? 0 : wide ? 2 : 1;
      if (got == want) {
        if (got != 0 && (nem::core::wideScalar(c) ? 2 : 1) != got) ++mismatch;  // 窓の格子（wideScalar）とも同じ
        continue;
      }
      if (type == U_UNASSIGNED) {
        ++newer;
        continue;
      }
      if (++mismatch <= 20) {
        char b[48];
        std::snprintf(b, sizeof b, " U+%04X got %d want %d;", static_cast<unsigned>(c), got, want);
        first += b;
      }
    }
    check("all-code-points", mismatch == 0, std::to_string(mismatch) + " 件の違い:" + first);
    std::printf("info: OS の ICU で未割り当てで幅が違う符号位置 %d 件\n", newer);
  }

  std::printf("%d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
