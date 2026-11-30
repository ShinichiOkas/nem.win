// CloseTests.cpp: 窓の閉じるボタン（Editor::requestCloseFrame。concepts.md §8）と、終了の確かめが尋ねる未保存のバッファ。
//   窓は作らない。ミニバッファは中核のもの（useCoreMinibuffer）で、窓と同じ経路（feedKey・insertText）で打つ。
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace nemtest {

namespace {

using Check = void (*)(bool, const wchar_t*);
using nem::Value;

bool has(const std::wstring& s, const std::wstring& sub) { return s.find(sub) != std::wstring::npos; }

struct TempDir {
    std::filesystem::path dir;
    TempDir() {
        dir = std::filesystem::temp_directory_path() /
              (L"nem-close-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        std::filesystem::create_directories(dir);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    std::wstring file(const wchar_t* name, const char* content) const {
        const std::filesystem::path p = dir / name;
        std::ofstream(p, std::ios::binary) << content;
        return p.wstring();
    }
};

struct Closer {
    nem::Editor ed;
    int quits = 0;
    Closer() {
        ed.useCoreMinibuffer();
        ed.quitHandler = [this] { ++quits; };
    }
    bool open() const { return ed.minibufferOpen(); }
    std::wstring prompt() { return open() ? ed.minibufferState()->prompt : std::wstring(); }
    std::wstring note() { return open() ? ed.minibufferState()->note : std::wstring(); }
    std::wstring input() { return open() ? ed.minibufferBuffer().text() : std::wstring(); }
    void type(const wchar_t* s) { for (const wchar_t* p = s; *p; ++p) ed.insertText(std::wstring(1, *p)); }
    void keys(const wchar_t* k) { ed.feedKeys(k); }
    // ファイルを開き、1 文字打って未保存にする
    nem::Buffer& dirty(const std::wstring& path) {
        ed.registry.call(L"find-file", Value::obj({{L"path", Value::string(path)}}));
        type(L"x");
        return ed.currentBuffer();
    }
};

const std::wstring kAsk = L"; exit anyway? (yes or no) ";

void testNothingUnsaved(Check check, const TempDir& tmp) {
    {
        Closer c;
        c.ed.requestCloseFrame();
        check(c.quits == 1 && !c.open(), L"close: with nothing unsaved the window closes without a question");
    }
    {
        Closer c;
        c.type(L"abc"); // *scratch* はファイルを持たないので数えない
        c.ed.registry.call(L"find-file", Value::obj({{L"path", Value::string(tmp.file(L"clean.txt", "a\n"))}}));
        c.ed.requestCloseFrame();
        check(c.quits == 1 && !c.open() && c.ed.unsavedFileBuffers().empty(),
              L"close: a modified *scratch* and an unmodified file do not ask");
    }
}

void testAskAndAnswer(Check check, const TempDir& tmp) {
    Closer c;
    nem::Buffer& b = c.dirty(tmp.file(L"a.txt", "a\n"));
    check(c.ed.unsavedFileBuffers().size() == 1 && c.ed.unsavedFileBuffers()[0] == L"a.txt", L"close: (setup) a.txt is unsaved");
    c.ed.requestCloseFrame();
    check(c.quits == 0 && c.open() && c.ed.minibufferSelected() && c.prompt() == L"Modified buffers exist (a.txt)" + kAsk,
          L"close: an unsaved file asks \"Modified buffers exist (a.txt); exit anyway?\" and does not quit");
    c.type(L"no");
    c.keys(L"RET");
    check(c.quits == 0 && !c.open() && b.modified() && c.ed.currentBuffer().name() == L"a.txt",
          L"close: answering no keeps nem and the unsaved buffer");
    c.ed.requestCloseFrame();
    c.type(L"yes");
    c.keys(L"RET");
    check(c.quits == 1 && !c.open(), L"close: answering yes quits exactly once with no second question");
    c.ed.requestCloseFrame();
    c.keys(L"C-g");
    check(c.quits == 1 && !c.open(), L"close: C-g at the question keeps nem");
}

void testKeyboardQuitAsksOnce(Check check, const TempDir& tmp) {
    Closer c;
    c.dirty(tmp.file(L"b.txt", "b\n"));
    c.keys(L"C-x C-c");
    check(c.open() && has(c.prompt(), L"Modified buffers exist (b.txt)"), L"close: C-x C-c asks");
    c.type(L"yes");
    c.keys(L"RET");
    check(c.quits == 1 && !c.open(), L"close: C-x C-c then yes calls the quit handler once and leaves no question behind");
}

void testDuringAnotherQuestion(Check check, const TempDir& tmp) {
    Closer c;
    c.dirty(tmp.file(L"c.txt", "c\n"));
    c.keys(L"M-x");
    c.type(L"forw");
    c.ed.requestCloseFrame();
    check(c.quits == 0 && c.open() && c.prompt() == L"M-x " && c.input() == L"forw" &&
              has(c.note(), L"Command attempted to use minibuffer while in minibuffer"),
          L"close: during another question it says so and keeps that question and its input");
    c.keys(L"C-x o");
    check(c.open() && !c.ed.minibufferSelected(), L"close: (setup) left the minibuffer with C-x o");
    c.ed.requestCloseFrame();
    check(c.quits == 0 && c.ed.minibufferSelected() && has(c.note(), L"while in minibuffer"),
          L"close: from another window the open question is selected again so the message is visible");
    c.keys(L"C-g");
    c.ed.requestCloseFrame();
    check(c.open() && has(c.prompt(), L"Modified buffers exist"), L"close: after C-g the close button asks again");
    c.ed.requestCloseFrame();
    check(c.quits == 0 && c.open() && has(c.prompt(), L"Modified buffers exist") && has(c.note(), L"while in minibuffer"),
          L"close: pressing close again at the exit question does not quit or ask twice");
    c.type(L"yes");
    c.keys(L"RET");
    check(c.quits == 1, L"close: that question can still be answered");

    Closer clean;
    clean.keys(L"M-x");
    clean.ed.requestCloseFrame();
    check(clean.quits == 1, L"close: with nothing unsaved it quits even while a question is open");
}

void testFrames(Check check, const TempDir& tmp) {
    Closer c;
    c.dirty(tmp.file(L"d.txt", "d\n"));
    c.ed.registry.run(L"make-frame");
    check(c.ed.frames().count() == 2, L"close: (setup) two frames");
    c.ed.requestCloseFrame();
    check(c.quits == 0 && !c.open() && c.ed.frames().count() == 1,
          L"close: with two frames only the current frame is deleted, without a question");
    c.ed.requestCloseFrame();
    check(c.quits == 0 && c.open() && has(c.prompt(), L"Modified buffers exist (d.txt)"),
          L"close: the last frame asks before quitting");
}

void testDuringInteractions(Check check, const TempDir& tmp) {
    {
        Closer c;
        c.dirty(tmp.file(L"e.txt", "yes yes yes\n"));
        c.keys(L"C-s");
        c.type(L"es");
        check(c.ed.extras->isearch.active(), L"close: (setup) isearch is active");
        c.ed.requestCloseFrame();
        check(!c.ed.extras->isearch.active() && c.open() && c.ed.minibufferSelected(),
              L"close: isearch ends before the question");
        c.type(L"yes");
        c.keys(L"RET");
        check(c.quits == 1, L"close: the answer reaches the question, not the search");
    }
    {
        Closer c;
        c.dirty(tmp.file(L"f.txt", "aa aa aa\n"));
        c.keys(L"M-< M-%");
        c.type(L"aa");
        c.keys(L"RET");
        c.type(L"b");
        c.keys(L"RET");
        check(c.ed.extras->queryReplace.active(), L"close: (setup) query-replace is active");
        const std::wstring before = c.ed.currentBuffer().text();
        c.ed.requestCloseFrame();
        check(!c.ed.extras->queryReplace.active() && c.open(), L"close: query-replace ends before the question");
        c.type(L"no");
        c.keys(L"RET");
        check(c.quits == 0 && c.ed.currentBuffer().text() == before, L"close: answering does not replace anything");
    }
    {
        Closer c;
        c.dirty(tmp.file(L"g.txt", "g\n"));
        c.keys(L"C-x");
        c.ed.requestCloseFrame();
        c.type(L"yes");
        c.keys(L"RET");
        check(c.quits == 1, L"close: a pending prefix key does not swallow the answer");
    }
}

// Windows のシャットダウン・サインアウトを止める理由（W-29）。空なら止めない。
void testSessionEndReason(Check check, const TempDir& tmp) {
    {
        Closer c;
        c.type(L"abc"); // ファイルの無い *scratch* は止める理由にしない
        check(c.ed.sessionEndBlockReason().empty(), L"session: nothing unsaved gives no block reason");
    }
    {
        Closer c;
        c.dirty(tmp.file(L"h.txt", "h\n"));
        c.dirty(tmp.file(L"i.txt", "i\n"));
        const std::wstring r = c.ed.sessionEndBlockReason();
        check(has(r, L"2 件") && has(r, L"h.txt") && has(r, L"i.txt") && r.size() <= 255,
              L"session: unsaved files are counted and named in the block reason");
        check(c.quits == 0 && !c.open(), L"session: asking for the reason opens no question and does not quit");
        c.keys(L"C-x C-s");
        check(has(c.ed.sessionEndBlockReason(), L"1 件") && !has(c.ed.sessionEndBlockReason(), L"i.txt"),
              L"session: a saved file leaves the block reason");
    }
    {
        Closer c;
        for (int i = 0; i < 12; ++i) {
            const std::wstring name = L"a-rather-long-file-name-for-the-limit-" + std::to_wstring(i) + L".txt";
            c.dirty(tmp.file(name.c_str(), "x\n"));
        }
        const std::wstring r = c.ed.sessionEndBlockReason();
        check(r.size() == 255 && r.back() == L'…' && has(r, L"12 件"),
              L"session: a long list is cut to the 255 characters Windows accepts, keeping the count");
    }
}

} // namespace

void runCloseTests(void (*check)(bool, const wchar_t*)) {
    const TempDir tmp;
    testNothingUnsaved(check, tmp);
    testAskAndAnswer(check, tmp);
    testKeyboardQuitAsksOnce(check, tmp);
    testDuringAnotherQuestion(check, tmp);
    testFrames(check, tmp);
    testDuringInteractions(check, tmp);
    testSessionEndReason(check, tmp);
}

} // namespace nemtest
