// IndentTests.cpp: ModeRegistry の indent/electric/preview の解決子（options-modes.md §2.9・§4.1、features.md §18）を
//   C++ の lambda で差して、TAB・RET・electric・preview-buffer がそれを呼ぶこと／空なら既定の振る舞いになることを確かめる。
//   Win32 の窓・描画・WebView2 は使わない。
#include "NemCore/Editor.h"

#include <string>

namespace nemtest {

namespace {

std::wstring errorOf(nem::Editor& ed, const wchar_t* name) {
    try {
        ed.registry.call(name);
        return L"";
    } catch (const nem::NemError& e) {
        return e.message;
    }
}

} // namespace

void runIndentTests(void (*check)(bool, const wchar_t*)) {
    using nem::Value;

    // ---- 解決子が空: TAB はタブ文字・RET は改行だけ・electric は無い（Emacs の既定） ----
    {
        nem::Editor ed;
        check(!ed.modes.hasIndentResolver(), L"indent: resolver is empty by default");
        ed.insertText(L"abc");
        ed.registry.run(L"indent-for-tab-command");
        check(ed.currentBuffer().text() == L"abc\t", L"indent: TAB without resolver inserts a tab");
        ed.registry.run(L"newline");
        check(ed.currentBuffer().text() == L"abc\t\n", L"indent: RET without resolver inserts newline only");
        check(!ed.modes.isElectric(ed.currentBufferId(), L"}"), L"indent: no electric without resolver");
    }

    // ---- TAB が解決子を呼び、桁どおりに頭の空白を書き換える（indent-tabs-mode 偽 → 空白） ----
    {
        nem::Editor ed;
        int calls = 0;
        std::wstring seenMode;
        long long seenLine = -1;
        ed.modes.setIndentResolver([&](const std::wstring& mode, long long line) -> std::optional<long long> {
            ++calls; seenMode = mode; seenLine = line;
            return 4;
        });
        ed.insertText(L"x\n  foo");
        ed.registry.run(L"indent-for-tab-command");
        nem::Buffer& b = ed.currentBuffer();
        check(calls == 1 && seenMode == L"fundamental-mode" && seenLine == 1, L"indent: TAB calls resolver with mode and 0-based line");
        check(b.text() == L"x\n    foo", L"indent: TAB rewrites leading whitespace to the returned column (spaces)");
        check(b.point() == b.size(), L"indent: point after indentation keeps its character");
        // ポイントが字下げの中なら字下げの直後へ
        b.setPoint(3);
        ed.registry.run(L"indent-for-tab-command");
        check(calls == 2 && b.text() == L"x\n    foo" && b.point() == 3, L"indent: same whitespace is not rewritten; point inside indentation unchanged when equal");
        ed.modes.setIndentResolver([&](const std::wstring&, long long) -> std::optional<long long> { return 2; });
        b.setPoint(3);
        ed.registry.run(L"indent-for-tab-command");
        check(b.text() == L"x\n  foo" && b.point() == 4, L"indent: point inside indentation moves to just after the new indentation");
    }

    // ---- indent-tabs-mode 真: 桁 ÷ tab-width のタブ＋余りの空白 ----
    {
        nem::Editor ed;
        ed.modes.setIndentResolver([](const std::wstring&, long long) -> std::optional<long long> { return 10; });
        ed.options.setOption(L"indent-tabs-mode", Value::boolean(true), false, nullptr);
        ed.options.setOption(L"tab-width", Value::integer(4), false, nullptr);
        ed.insertText(L"foo");
        ed.registry.run(L"indent-for-tab-command");
        check(ed.currentBuffer().text() == L"\t\t  foo", L"indent: indent-tabs-mode uses tabs plus remaining spaces");
    }

    // ---- 数以外（nullopt）を返したら TAB はタブ文字を挿入 ----
    {
        nem::Editor ed;
        ed.modes.setIndentResolver([](const std::wstring&, long long) -> std::optional<long long> { return std::nullopt; });
        ed.insertText(L"a");
        ed.registry.run(L"indent-for-tab-command");
        check(ed.currentBuffer().text() == L"a\t", L"indent: non-number from resolver falls back to tab");
    }

    // ---- 解決子の誤り（JS error）: エコーに出し、TAB はタブ文字を挿入、コマンドは止まらない ----
    {
        nem::Editor ed;
        std::wstring echoed;
        ed.echoCallback = [&](const std::wstring& m) { echoed = m; };
        ed.modes.setIndentResolver([](const std::wstring&, long long) -> std::optional<long long> {
            throw nem::NemError(L"indent: JS error: boom");
        });
        ed.insertText(L"a");
        ed.registry.run(L"indent-for-tab-command");
        check(ed.currentBuffer().text() == L"a\t" && echoed == L"indent: JS error: boom", L"indent error falls back to tab (echo 'indent: JS error: ...')");
    }

    // ---- RET: 改行の後に新しい行を字下げ ----
    {
        nem::Editor ed;
        long long seenLine = -1;
        ed.modes.setIndentResolver([&](const std::wstring&, long long line) -> std::optional<long long> { seenLine = line; return 3; });
        ed.insertText(L"foo");
        ed.registry.run(L"newline");
        nem::Buffer& b = ed.currentBuffer();
        check(seenLine == 1 && b.text() == L"foo\n   " && b.point() == b.size(), L"indent: RET indents the new line via resolver");
    }

    // ---- electric: コアが集まりを先に見て、入る 1 文字だけ字下げし直す ----
    {
        nem::Editor ed;
        int calls = 0;
        ed.modes.setElectricResolver([](const std::wstring&) { return std::wstring(L"}"); });
        ed.modes.setIndentResolver([&](const std::wstring&, long long) -> std::optional<long long> { ++calls; return 0; });
        ed.insertText(L"    foo");
        check(calls == 0, L"electric: self-insert of non-electric chars does not call indent");
        ed.insertText(L"}");
        check(calls == 1 && ed.currentBuffer().text() == L"foo}", L"electric: '}' reindents the line via resolver");
        check(ed.modes.isElectric(ed.currentBufferId(), L"}") && !ed.modes.isElectric(ed.currentBufferId(), L"a"), L"electric: isElectric checks membership");
    }

    // ---- preview-buffer: 無ければ誤り・表示側が無ければ未実装・あれば true ----
    {
        nem::Editor ed;
        check(errorOf(ed, L"preview-buffer") == L"このモードにはプレビューがありません: fundamental-mode", L"preview: no resolver -> このモードにはプレビューがありません: <mode>");
        std::wstring seenText, seenDir;
        ed.modes.setPreviewResolver([&](const std::wstring&, const std::wstring& text, const std::wstring& dir) -> std::optional<std::wstring> {
            seenText = text; seenDir = dir;
            return std::wstring(L"<html>x</html>");
        });
        ed.insertText(L"# hi");
        check(errorOf(ed, L"preview-buffer") == L"未実装: preview-buffer（表示側が無い）", L"preview: resolver but no showPreview -> 未実装: preview-buffer（表示側が無い）");
        std::wstring shown;
        ed.showPreview = [&](nem::Buffer&, const std::wstring& html) { shown = html; };
        Value r = ed.registry.call(L"preview-buffer");
        check(r == Value::boolean(true) && shown == L"<html>x</html>" && seenText == L"# hi" && seenDir == ed.currentBuffer().defaultDirectory(),
              L"preview: preview-buffer passes text/directory and shows the HTML, returns true");
        ed.modes.setPreviewResolver([](const std::wstring&, const std::wstring&, const std::wstring&) -> std::optional<std::wstring> {
            throw nem::NemError(L"JS error: bad");
        });
        check(errorOf(ed, L"preview-buffer") == L"JS error: bad", L"preview: resolver error becomes the command's error");
    }
}

} // namespace nemtest
