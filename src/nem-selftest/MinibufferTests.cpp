// MinibufferTests.cpp: 中核のミニバッファ（Editor::useCoreMinibuffer。concepts.md §9.1）。偽の口を使わず、窓と同じ経路
//   （feedKey・insertText）で打つ。クリップボードはつながない（kill ring だけ）。
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h"
#include "NemWin/ViewModel.h"

#include <string>
#include <vector>

namespace nemtest {

namespace {

using Check = void (*)(bool, const wchar_t*);
using nem::Value;

bool has(const std::wstring& s, const std::wstring& sub) { return s.find(sub) != std::wstring::npos; }

struct Mini {
    nem::Editor ed;
    std::vector<std::wstring> clipboard; // 書き込みがあれば記録（つながないことの確かめ用ではなく、伏せ字の扱いを見る）
    Mini() { ed.useCoreMinibuffer(); }
    bool open() const { return ed.minibufferOpen(); }
    std::wstring input() { return ed.minibufferBuffer().text(); }
    long long point() { return ed.minibufferBuffer().point(); }
    std::wstring note() { return open() ? ed.minibufferState()->note : std::wstring(); }
    std::wstring prompt() { return open() ? ed.minibufferState()->prompt : std::wstring(); }
    void keys(const wchar_t* k) { ed.feedKeys(k); }
    void type(const wchar_t* s) { for (const wchar_t* p = s; *p; ++p) ed.insertText(std::wstring(1, *p)); }
    std::wstring kill0() { return ed.killRingEntry(0).value_or(L"<none>"); }
    // 別のバッファの本文を用意していまのバッファにする
    nem::Buffer& main(const wchar_t* name, const wchar_t* text) {
        nem::Buffer& b = ed.getOrCreateBuffer(name);
        b.setText(text);
        b.setPoint(0);
        ed.switchToBuffer(name);
        return b;
    }
};

// ---- C-a・C-e・C-b・C-f・矢印・C-d・DEL ----
void testMotionAndDelete(Check check) {
    Mini m;
    nem::Buffer& b = m.main(L"main", L"hello\nworld\n");
    m.keys(L"M-x");
    check(m.open() && m.ed.minibufferSelected() && m.ed.currentBuffer().name() == L" *Minibuf*" && m.prompt() == L"M-x ",
          L"minibuffer: M-x opens the core minibuffer and selects its window");
    check(m.ed.workingBuffer().name() == L"main", L"minibuffer: the working buffer stays the one that opened it");
    m.type(L"abc");
    m.keys(L"C-a");
    m.type(L"X");
    check(m.input() == L"Xabc" && m.point() == 1, L"minibuffer: C-a goes to the head of the input");
    m.keys(L"C-e");
    m.type(L"Y");
    check(m.input() == L"XabcY" && m.point() == 5, L"minibuffer: C-e goes to the end of the input");
    m.keys(L"C-b C-b");
    m.type(L"-");
    check(m.input() == L"Xab-cY", L"minibuffer: C-b moves left");
    m.keys(L"C-a C-f C-f");
    m.type(L"+");
    check(m.input() == L"Xa+b-cY", L"minibuffer: C-f moves right");
    m.keys(L"<left>");
    m.type(L"<");
    check(m.input() == L"Xa<+b-cY", L"minibuffer: <left> moves left");
    m.keys(L"<right>");
    m.type(L">");
    check(m.input() == L"Xa<+>b-cY", L"minibuffer: <right> moves right");
    m.keys(L"<home> C-d");
    check(m.input() == L"a<+>b-cY", L"minibuffer: <home> and C-d delete the character at point");
    m.keys(L"<end> DEL");
    check(m.input() == L"a<+>b-c", L"minibuffer: <end> and DEL delete backward");
    m.keys(L"C-a <deletechar> C-h");
    check(m.input() == L"<+>b-c" && has(m.note(), L"["), L"minibuffer: <deletechar> deletes; C-h at the head only flashes the error");
    m.type(L"z");
    check(m.note().empty(), L"minibuffer: the flashed message is cleared by the next key and never enters the input");
    check(b.text() == L"hello\nworld\n" && b.point() == 0, L"minibuffer: editing keys leave the window's buffer and point alone");
    m.keys(L"C-g");
    check(!m.open() && m.ed.currentBuffer().name() == L"main" && m.ed.currentMessage() == L"Quit",
          L"minibuffer: C-g aborts and returns to the window (echo Quit)");
}

// ---- C-k・C-y・M-y・C-SPC・C-w・M-w（kill ring だけ） ----
void testKillAndYank(Check check) {
    Mini m;
    m.main(L"main", L"first line\n");
    m.keys(L"C-k");
    check(m.kill0() == L"first line", L"minibuffer: (setup) C-k in the buffer");
    m.keys(L"C-x b");
    m.type(L"alpha beta");
    m.keys(L"C-a C-f C-f C-f C-f C-f C-k");
    check(m.input() == L"alpha" && m.kill0() == L" beta", L"minibuffer: C-k kills to the end of the input as a new kill (not appended)");
    check(m.ed.killRingEntry(1).value_or(L"") == L"first line", L"minibuffer: the earlier kill is intact");
    m.keys(L"C-y C-y");
    check(m.input() == L"alpha beta beta", L"minibuffer: C-y yanks into the input");
    m.keys(L"M-y");
    check(m.input() == L"alpha betafirst line", L"minibuffer: M-y replaces the last yank with the previous kill");
    m.keys(L"C-a C-SPC C-f C-f C-f C-f C-f C-w");
    check(m.input() == L" betafirst line" && m.kill0() == L"alpha", L"minibuffer: C-SPC and C-w cut the region");
    m.keys(L"C-e C-y");
    check(m.input() == L" betafirst linealpha", L"minibuffer: C-y pastes what C-w cut");
    m.keys(L"C-a C-SPC C-e M-w C-y");
    check(m.input() == L" betafirst linealpha betafirst linealpha", L"minibuffer: M-w copies the region");
    m.keys(L"C-g C-y");
    check(m.ed.currentBuffer().text() == L" betafirst linealpha\n", L"minibuffer: a kill made in the minibuffer yanks into the buffer");
}

// ---- M-f・M-b・M-d・M-DEL・取り消し・前置引数 ----
void testWordsAndUndo(Check check) {
    Mini m;
    m.main(L"main", L"");
    m.keys(L"C-x b");
    m.type(L"alpha beta gamma");
    m.keys(L"C-a M-f");
    check(m.point() == 5, L"minibuffer: M-f moves over a word");
    m.keys(L"M-f M-b");
    check(m.point() == 6, L"minibuffer: M-b moves back over a word");
    m.keys(L"M-d");
    check(m.input() == L"alpha  gamma" && m.kill0() == L"beta", L"minibuffer: M-d kills the word after point");
    m.keys(L"C-e M-DEL");
    check(m.input() == L"alpha  " && m.kill0() == L"gamma", L"minibuffer: M-DEL kills the word before point");
    m.keys(L"C-_");
    check(m.input() == L"alpha  gamma", L"minibuffer: C-_ undoes");
    m.keys(L"C-/");
    check(m.input() == L"alpha beta gamma", L"minibuffer: C-/ undoes further");
    m.keys(L"C-a C-k C-x u");
    check(m.input() == L"alpha beta gamma", L"minibuffer: C-x u undoes");
    m.keys(L"M-<");
    const long long head = m.point();
    m.keys(L"M->");
    check(head == 0 && m.point() == 16, L"minibuffer: M-< and M-> move to both ends");
    m.keys(L"C-a C-u 3 C-f");
    check(m.point() == 3, L"minibuffer: the prefix argument works");
    m.keys(L"C-g");
    check(!m.open(), L"minibuffer: (end)");
}

// ---- 確定（RET・C-j・C-m）・SPC と TAB の補完・履歴 ----
void testConfirmCompletionHistory(Check check) {
    Mini m;
    nem::Buffer& b = m.main(L"main", L"abcdef");
    m.keys(L"M-x");
    m.type(L"forward-ch");
    m.keys(L"TAB");
    check(m.input() == L"forward-char" && m.point() == 12, L"minibuffer: TAB completes and leaves point at the end");
    m.keys(L"RET");
    check(!m.open() && b.point() == 1 && m.ed.currentBuffer().name() == L"main", L"minibuffer: RET runs the command in the window that opened it");
    m.keys(L"M-x");
    m.type(L"zz");
    m.keys(L"M-p");
    check(m.input() == L"forward-char" && m.point() == 12, L"minibuffer: M-p brings back the history (point at the end)");
    m.keys(L"M-n");
    check(m.input() == L"zz", L"minibuffer: M-n returns to what was being typed");
    m.keys(L"<up> C-j");
    check(!m.open() && b.point() == 2, L"minibuffer: <up> and C-j confirm");
    m.keys(L"M-x");
    m.type(L"forward-char");
    m.keys(L"C-m");
    check(!m.open() && b.point() == 3, L"minibuffer: C-m confirms");
    m.keys(L"M-x");
    m.type(L"nonexistent-command-zzz");
    m.keys(L"RET");
    check(m.open() && has(m.note(), L"No match"), L"minibuffer: RET on a required match without candidates flashes [No match]");
    m.keys(L"C-a C-k");
    m.type(L"find");
    m.type(L" ");
    check(m.input() == L"find-", L"minibuffer: SPC completes a word of a command name (typed text path)");
    m.keys(L"C-a C-k");
    m.type(L"find");
    m.keys(L"SPC");
    check(m.input() == L"find-", L"minibuffer: SPC completes a word of a command name (key path)");
    m.type(L"?");
    check(m.input() == L"find-" && m.ed.findBuffer(L"*Completions*") != nullptr, L"minibuffer: ? lists the candidates");
    m.keys(L"C-g");
    check(m.ed.findBuffer(L"*Completions*") == nullptr && m.ed.frames().current().windows().size() == 1,
          L"minibuffer: closing removes *Completions* and its window");
    // 補完の無いところの SPC は、ポイントに空白を入れる（末尾ではない）
    m.keys(L"C-x b");
    m.type(L"abc");
    m.keys(L"C-a C-f SPC");
    check(m.input() == L"a bc" && m.point() == 2, L"minibuffer: SPC inserts at point where there is no word completion");
    m.type(L"?");
    check(m.input() == L"a ?bc", L"minibuffer: ? is an ordinary character where SPC does not complete");
    m.keys(L"C-g");
    // goto-line は数を尋ねる口（askNumber）
    nem::Buffer& lines = m.main(L"lines", L"1\n2\n3\n4\n");
    m.keys(L"M-g g");
    m.type(L"34");
    m.keys(L"C-b DEL RET");
    check(!m.open() && lines.lineOf(lines.point()) == 4, L"minibuffer: a number question is edited with the same keys");
}

// ---- *Completions* を読む: C-x o で行って C-v・M-v、C-x o で戻る ----
void testCompletionsWindow(Check check) {
    Mini m;
    m.main(L"main", L"text");
    nem::Window& origin = m.ed.frames().selectedWindow();
    origin.visibleLines = 20;
    m.keys(L"M-x TAB");
    nem::Buffer* list = m.ed.findBuffer(L"*Completions*");
    check(list && m.ed.frames().current().windows().size() == 2 && m.ed.minibufferSelected(),
          L"completions: M-x TAB shows *Completions* and stays in the minibuffer");
    if (!list) return;
    m.keys(L"C-x o");
    check(!m.ed.minibufferSelected() && m.ed.currentBuffer().name() == L"main" && m.open(),
          L"completions: C-x o leaves the minibuffer (it stays open)");
    m.keys(L"C-x o");
    check(m.ed.currentBuffer().name() == L"*Completions*", L"completions: the next C-x o reaches *Completions*");
    nem::Window& w = m.ed.frames().selectedWindow();
    w.visibleLines = 10;
    const long long first = w.startLine();
    m.keys(L"C-v");
    const long long second = w.startLine();
    check(first == 1 && second == 9, L"completions: C-v scrolls the list by a page");
    m.keys(L"C-v M-v");
    check(w.startLine() == second, L"completions: M-v scrolls back");
    m.ed.insertText(L" ");
    check(w.startLine() == second + 8, L"completions: SPC scrolls (completion-list-mode derives from special-mode)");
    check(!m.ed.wantsAsciiInput(), L"completions: outside the minibuffer the IME is not held closed");
    m.keys(L"C-g");
    check(m.open() && m.ed.currentMessage() == L"Quit", L"completions: C-g outside the minibuffer does not close it");
    m.keys(L"C-x o");
    check(m.ed.minibufferSelected() && m.input().empty(), L"completions: C-x o from the last window returns to the minibuffer");
    m.type(L"forward-char");
    m.keys(L"RET");
    check(!m.open() && m.ed.frames().current().windows().size() == 1 && m.ed.currentBuffer().name() == L"main" &&
              m.ed.currentBuffer().point() == 1,
          L"completions: after reading, RET runs in the original window and the list is gone");
    // 他の窓に居る間に別の問いは開けない
    m.keys(L"M-x C-x o M-x");
    check(m.open() && m.prompt() == L"M-x " && !m.ed.minibufferSelected(), L"completions: no second minibuffer from another window");
    m.keys(L"C-x o C-g");
    check(!m.open(), L"completions: (end)");
}

// ---- 入れ子・窓のコマンド・一覧に出ない・作業の窓・フレーム ----
void testNestingAndWindows(Check check) {
    Mini m;
    nem::Buffer& b = m.main(L"main", L"keep");
    m.keys(L"M-x");
    m.type(L"abc");
    m.keys(L"C-x C-f");
    check(m.open() && m.prompt() == L"M-x " && m.input() == L"abc" &&
              has(m.note(), L"Command attempted to use minibuffer while in minibuffer"),
          L"nesting: C-x C-f in the minibuffer is refused and the first question survives");
    m.keys(L"M-x");
    check(m.prompt() == L"M-x " && m.input() == L"abc" && has(m.note(), L"while in minibuffer"), L"nesting: M-x in the minibuffer is refused");
    m.keys(L"C-a C-k");
    m.type(L"forward-ch");
    m.keys(L"TAB");
    check(m.open() && m.input() == L"forward-char" && m.ed.wantsAsciiInput(),
          L"nesting: completion and the ASCII-only flag still belong to the first question");
    m.keys(L"C-a C-k");
    m.type(L"abc");
    m.keys(L"C-x 2 C-x 3");
    check(m.ed.frames().current().windows().size() <= 2 && m.ed.minibufferSelected(), L"windows: C-x 2 / C-x 3 do nothing in the minibuffer");
    const size_t before = m.ed.frames().current().windows().size();
    m.keys(L"C-x 0");
    check(m.ed.frames().current().windows().size() == before && m.ed.minibufferSelected() && has(m.note(), L"Attempt to delete"),
          L"windows: C-x 0 cannot delete the minibuffer window");
    m.keys(L"C-x 1");
    check(m.ed.frames().current().windows().size() == 1 && m.ed.minibufferSelected() && m.ed.workingBuffer().name() == L"main",
          L"windows: C-x 1 keeps the window that opened the minibuffer");
    bool listed = false;
    for (nem::Buffer* x : m.ed.buffers()) if (x->name() == L" *Minibuf*") listed = true;
    check(!listed && !m.ed.findBuffer(L" *Minibuf*"), L"buffers: *Minibuf* is not in the buffer list");
    // 打鍵でない仕事（外の口・AI・タイマー）は作業の窓に効く
    const std::wstring typed = m.input();
    m.ed.withWorkingWindow([&] { m.ed.registry.call(L"insert", Value::obj({{L"text", Value::string(L"[ai]")}})); });
    check(m.input() == typed && b.text() == L"[ai]keep" && m.ed.minibufferSelected(),
          L"async: work from outside edits the working buffer, not what is being typed");
    // バッファを出すコマンドはミニバッファの窓を使わない
    m.ed.withWorkingWindow([&] { m.ed.getOrCreateBuffer(L"other"); m.ed.switchToBuffer(L"other"); });
    check(m.ed.minibufferSelected() && m.ed.currentBuffer().name() == L" *Minibuf*" && m.ed.workingBuffer().name() == L"other" &&
              m.input() == typed,
          L"async: switching buffers from outside changes the working window only");
    m.ed.switchToBuffer(L"main");
    check(m.open() && !m.ed.minibufferSelected() && m.ed.currentBuffer().name() == L"main" && m.input() == typed,
          L"buffers: switch-to-buffer never puts a buffer into the minibuffer window");
    m.keys(L"C-x o");
    m.ed.registry.run(L"make-frame");
    check(!m.open() && m.ed.frames().count() == 2 && m.ed.currentBuffer().name() != L" *Minibuf*",
          L"frames: making a frame aborts the minibuffer");
}

// ---- マクロ・keyboard-quit と領域・伏せ字・描く形 ----
void testMacroRegionSecret(Check check) {
    Mini m;
    nem::Buffer& b = m.main(L"main", L"abcdef");
    m.keys(L"<f3> M-x");
    m.type(L"xx");
    m.keys(L"C-a C-k");
    m.type(L"forward-char");
    m.keys(L"RET <f4>");
    check(b.point() == 1, L"macro: (record) the command ran");
    const std::wstring contents = m.ed.registry.call(L"kbd-macro-contents").jsonString();
    check(has(contents, L"forward-char") && !has(contents, L"kill-line") && !has(contents, L"self-insert-command"),
          L"macro: editing inside the minibuffer is not recorded");

    // 領域は C-g で抜けても残る（外すのはミニバッファの中の領域）
    m.keys(L"C-SPC C-f M-x C-g");
    check(b.markActive, L"keyboard-quit: leaving the minibuffer keeps the buffer's region");
    m.keys(L"C-g");
    check(!b.markActive, L"keyboard-quit: C-g in the buffer drops the region");

    std::wstring got;
    bool cancelled = false;
    m.ed.clipboardWrite = [&m](const std::wstring& s) { m.clipboard.push_back(s); };
    m.ed.readString(L"API key: ", L"", [&got](const std::wstring& s) { got = s; }, {}, true, [&cancelled] { cancelled = true; });
    m.type(L"sk-123");
    m.keys(L"C-a C-f C-f C-f");
    m.type(L"x");
    check(m.input() == L"sk-x123", L"secret: editing keys work in a secret read");
    m.keys(L"M-p");
    check(has(m.note(), L"No history") && m.input() == L"sk-x123", L"secret: M-p says [No history]");
    check(nem::win::minibufferDisplay(m.input(), true) == L"*******", L"secret: the display hides every character");
    m.keys(L"RET");
    check(got == L"sk-x123" && !cancelled && !m.open() && m.ed.minibufferBuffer().text().empty(),
          L"secret: RET delivers the text and leaves nothing in the minibuffer buffer");
    m.ed.readString(L"API key: ", L"", [&got](const std::wstring& s) { got = L"confirmed " + s; }, {}, true, [&cancelled] { cancelled = true; });
    m.keys(L"C-g");
    check(cancelled && got == L"sk-x123", L"secret: C-g calls cancel, not done");

    check(nem::win::minibufferDisplay(L"a\nb", false) == L"a↵b", L"display: a newline shows as one character");
    // カーソルが入力の途中でも見える（横送り）
    const nem::win::MinibufferLine line = nem::win::fitMinibuffer(L"Find file: ", std::wstring(100, L'a') + L"Z" + std::wstring(100, L'b'),
                                                                  100, L"", L"", 60);
    check(line.cursor < line.text.size() && line.text[line.cursor] == L'Z', L"display: the cursor stays visible in the middle of a long input");
    const nem::win::MinibufferLine head = nem::win::fitMinibuffer(L"Find file: ", std::wstring(200, L'a'), 0, L"", L"", 60);
    check(head.cursor == 11 && head.text.size() == 60, L"display: at the head of a long input nothing is scrolled away");
}

} // namespace

void runMinibufferTests(Check check) {
    testMotionAndDelete(check);
    testKillAndYank(check);
    testWordsAndUndo(check);
    testConfirmCompletionHistory(check);
    testCompletionsWindow(check);
    testNestingAndWindows(check);
    testMacroRegionSecret(check);
}

} // namespace nemtest
