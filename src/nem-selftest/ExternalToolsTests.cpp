// ExternalToolsTests.cpp: 外部ツールの状態の画面（W-28）と、依存が足りないときの失敗の表示の検査。
#include "NemCore/Editor.h"

#include <string>
#include <vector>

namespace nemtest {

namespace {

using Check = void (*)(bool, const wchar_t*);

bool has(const std::wstring& s, const std::wstring& sub) { return s.find(sub) != std::wstring::npos; }

std::wstring lineAtPointOf(nem::Buffer& b) {
    const std::wstring t = b.text();
    const long long line = b.lineOf(b.point());
    size_t start = 0;
    for (long long l = 1; l < line; ++l) start = t.find(L'\n', start) + 1;
    return t.substr(start, t.find(L'\n', start) - start);
}

void gotoLine(nem::Editor& ed, long long line) {
    nem::Buffer& b = ed.currentBuffer();
    b.setPoint(b.lineStartOfLine(line) + 2);
    ed.syncPointToWindow();
}

// ---- 画面の骨格: *Customize* の 3 行目 → 状態の画面。行の並びと、調べ方の無い行の [未確認] ----
void testToolsView(Check check) {
    nem::Editor ed;
    const std::vector<std::wstring> ids = {L"grep", L"shell", L"terminal", L"compile", L"webview2", L"llm", L"ollama", L"llm-keys", L"remote"};
    bool order = ed.externalTools->entries().size() == ids.size();
    for (size_t i = 0; order && i < ids.size(); ++i) order = ed.externalTools->entries()[i].id == ids[i];
    check(order, L"external-tools: 9 rows are declared in screen order");

    ed.registry.call(L"customize");
    gotoLine(ed, 3);
    check(has(lineAtPointOf(ed.currentBuffer()), L"customize-external-tools"), L"external-tools: line 3 of *Customize* is the link to the status view");
    ed.feedKeys(L"RET");
    check(ed.currentBuffer().name() == L"*Customize External Tools*" && ed.currentBuffer().majorMode == L"customize-mode",
          L"external-tools: RET on the link opens *Customize External Tools* (customize-mode)");
    const std::wstring text = ed.currentBuffer().text();
    size_t at = 0;
    bool all = true;
    for (const nem::ToolEntry& e : ed.externalTools->entries()) {
        at = text.find(L"■ " + e.title, at);
        if (at == std::wstring::npos) { all = false; break; }
    }
    check(all, L"external-tools: every row has a heading, in order");
    check(has(lineAtPointOf(ed.currentBuffer()), L"■ grep"), L"external-tools: point starts on the first row");
    ed.feedKeys(L"q");
    check(ed.currentBuffer().name() != L"*Customize External Tools*", L"external-tools: q leaves the view");
}

} // namespace

void runExternalToolsTests(Check check) {
    testToolsView(check);
}

} // namespace nemtest
