// CoreTests.cpp: 中核（Value/JSON・引数の検査の文言・Buffer の書記素の位置・kill ring・取り消し・前置引数・mark/領域・Builtins）の検査。
//   台本 01〜06 の要点を nem-spec を通さず直接叩く。Win32 の窓・描画・WebView2 は使わない。
#include "NemCore/Editor.h"
#include "NemCore/Grep.h"

#include <algorithm>
#include <string>
#include <vector>

namespace nemtest {

namespace {

// 誤りの文言を取る（投げなければ空）。
std::wstring errorOf(nem::Editor& ed, const wchar_t* name, const nem::Value& args = nem::Value::obj()) {
    try {
        ed.registry.call(name, args);
        return L"";
    } catch (const nem::NemError& e) {
        return e.message;
    }
}

} // namespace

void runCoreTests(void (*check)(bool, const wchar_t*)) {
    using nem::Value;

    // ---- Value / JSON（commands.md §3.3 正規形） ----
    {
        Value v = Value::parseJson(L"{\"b\": 1, \"a\": \"x/y日\", \"c\": [true, null]}");
        check(v.jsonString() == L"{\"a\":\"x/y日\",\"b\":1,\"c\":[true,null]}", L"Value: canonical JSON (sorted keys, no spaces, / and non-ASCII unescaped)");
        bool rejected = false;
        try { Value::parseJson(L"1.5"); } catch (const nem::NemError&) { rejected = true; }
        check(rejected, L"Value: non-integer number is rejected");
        check(Value::integer(3).matchesType(L"integer") && Value::null().matchesType(L"object|null") && !Value::string(L"s").matchesType(L"integer"),
              L"Value: matchesType with | joins");
    }

    // ---- 引数の検査の文言（commands.md §4・台本 06） ----
    {
        nem::Editor ed;
        Value a = Value::obj(); a.set(L"cnt", Value::integer(1));
        check(errorOf(ed, L"forward-char", a) == L"forward-char: 知らない引数 cnt", L"args: unknown argument wording");
        Value b = Value::obj(); b.set(L"position", Value::string(L"x"));
        check(errorOf(ed, L"goto-char", b) == L"goto-char: 引数 position は integer です（\"x\"）", L"args: type mismatch wording");
        check(errorOf(ed, L"goto-char") == L"goto-char: 引数 position が要ります", L"args: required missing wording");
        check(errorOf(ed, L"no-such-command-xyz") == L"no-such-command-xyz は定義されていません", L"args: undefined command wording");
        Value nested = Value::obj(); nested.set(L"name", Value::string(L"call-command"));
        check(errorOf(ed, L"call-command", nested) == L"call-command は入れ子にできません", L"call-command: nested is an error");
        const nem::Command* ff = ed.registry.find(L"find-file");
        // find-file は FileCommands.cpp で実装済み。Survival の口だけ登録のものは上書きされて implemented=true になり、引数の検査が働く
        check(ff && ff->implemented && errorOf(ed, L"find-file") == L"find-file: 引数 path が要ります", L"Editor registry: find-file is implemented (survival stub replaced)");
    }

    // ---- Buffer: 書記素の位置・行と桁（concepts.md §3・台本 01） ----
    {
        nem::Editor ed;
        ed.insertText(L"日本語\n🇯🇵x");
        nem::Buffer& b = ed.currentBuffer();
        check(b.size() == 6 && b.point() == 6, L"Buffer: grapheme size (flag = 1 grapheme) and point after insertText");
        check(b.lineOf(6) == 2 && b.columnOf(6) == 2 && b.lineCount() == 2, L"Buffer: line 1-based, column 0-based");
        Value args = Value::obj(); args.set(L"start", Value::integer(4)); args.set(L"end", Value::integer(6));
        check(ed.registry.call(L"buffer-substring", args) == Value::string(L"🇯🇵x"), L"buffer-substring by grapheme range");
        Value g = Value::obj(); g.set(L"position", Value::integer(100));
        check(ed.registry.call(L"goto-char", g) == Value::integer(6), L"goto-char clamps to size and returns position");
        Value l = Value::obj(); l.set(L"line", Value::integer(2));
        check(ed.registry.call(L"goto-line", l) == Value::integer(4), L"goto-line returns line start");
        Value info = ed.registry.call(L"buffer-info");
        const Value* modified = info.get(L"modified");
        const Value* file = info.get(L"file");
        check(modified && modified->isBool() && modified->b && file && file->isNull(), L"buffer-info: modified true, file null");
    }

    // ---- kill ring の結合と yank（concepts.md §5・台本 02） ----
    {
        nem::Editor ed;
        ed.insertText(L"one two three");
        Value z = Value::obj(); z.set(L"position", Value::integer(0));
        ed.registry.call(L"goto-char", z);
        ed.registry.run(L"kill-word");
        ed.registry.call(L"point"); // quiet な読み取りは kill の結合を切らない
        ed.registry.run(L"kill-word");
        check(ed.killRing().size() == 1 && ed.killRingEntry(0) == std::wstring(L"one two"), L"kill ring: consecutive kill-word joins (quiet read in between)");
        ed.registry.run(L"yank");
        check(ed.currentBuffer().text() == L"one two three" && ed.currentBuffer().mark() == 0 && !ed.currentBuffer().markActive,
              L"yank: inserts newest kill, mark at start, not active");
        nem::Editor empty;
        check(errorOf(empty, L"yank") == L"Kill ring is empty", L"yank: empty ring wording");
    }

    // ---- 取り消し（concepts.md §6・台本 03） ----
    {
        nem::Editor ed;
        ed.feedKeys(L"a b");
        ed.feedKeys(L"C-f"); // 連続入力を切る（誤りはエコーへ）
        ed.feedKeys(L"c");
        ed.registry.run(L"undo");
        check(ed.currentBuffer().text() == L"ab", L"undo: removes last command unit (merged self-insert run stays)");
        ed.registry.run(L"undo");
        check(ed.currentBuffer().text() == L"", L"undo: merged self-insert run undone as one unit");
        check(errorOf(ed, L"undo") == L"No further undo information", L"undo: exhausted wording");
    }

    // ---- 前置引数（concepts.md §12・台本 04） ----
    {
        nem::Editor ed;
        ed.feedKeys(L"C-u 3 x");
        check(ed.currentBuffer().text() == L"xxx" && ed.currentBuffer().point() == 3, L"prefix: C-u 3 x inserts xxx");
        ed.feedKeys(L"C-u C-b");
        check(ed.currentBuffer().point() == 0, L"prefix: C-u C-b moves to edge (error to echo)");
        Value m = Value::obj(); m.set(L"count", Value::integer(-1));
        check(errorOf(ed, L"forward-char", m) == L"Beginning of buffer" && ed.currentBuffer().point() == 0, L"forward-char count:-1 at start errors");
        ed.feedKeys(L"C-u C-u a");
        check(ed.currentBuffer().text() == L"aaaaaaaaaaaaaaaaxxx" && ed.currentBuffer().point() == 16, L"prefix: C-u C-u a inserts 16 a");
        Value neg = Value::obj(); neg.set(L"text", Value::string(L"q")); neg.set(L"count", Value::integer(-2));
        check(errorOf(ed, L"self-insert-command", neg) == L"Negative repetition argument -2", L"self-insert-command: negative count wording");
    }

    // ---- mark・領域（concepts.md §4・台本 05） ----
    {
        nem::Editor ed;
        check(errorOf(ed, L"exchange-point-and-mark") == L"No mark set in this buffer", L"exchange-point-and-mark: no mark wording");
        check(errorOf(ed, L"kill-region") == L"The mark is not set now, so there is no region", L"kill-region: no mark wording");
        check(ed.registry.call(L"region").isNull(), L"region: null without mark");
        ed.insertText(L"abcdef");
        Value z = Value::obj(); z.set(L"position", Value::integer(1));
        ed.registry.call(L"goto-char", z);
        ed.registry.run(L"set-mark-command");
        check(ed.currentMessage() == L"Mark set", L"set-mark-command echoes Mark set");
        Value c3 = Value::obj(); c3.set(L"count", Value::integer(3));
        ed.registry.run(L"forward-char", 3);
        Value r = ed.registry.call(L"region");
        check(r.get(L"start") && r.get(L"start")->i == 1 && r.get(L"end")->i == 4 && r.get(L"text")->s == L"bcd" && r.get(L"active")->b,
              L"region: {start,end,text,active}");
        ed.registry.run(L"kill-region");
        check(ed.currentBuffer().text() == L"aef" && ed.killRingEntry(0) == std::wstring(L"bcd"), L"kill-region removes region into kill ring");
        ed.registry.run(L"mark-whole-buffer");
        Value whole = ed.registry.call(L"region");
        check(whole.get(L"start")->i == 0 && whole.get(L"end")->i == 3, L"mark-whole-buffer: whole region");
    }

    // ---- mark-paragraph（M-h）・recenter-top-bottom（C-l）・grep-command の既定値（T019・T007・W-5） ----
    {
        nem::Editor ed;
        check(ed.registry.find(L"mark-paragraph") != nullptr && ed.registry.find(L"recenter-top-bottom") != nullptr,
              L"mark-paragraph and recenter-top-bottom are registered");
        ed.insertText(L"aa\nbb\n\ncc\n");
        Value z = Value::obj(); z.set(L"position", Value::integer(4));
        ed.registry.call(L"goto-char", z);
        ed.registry.run(L"mark-paragraph");
        Value r1 = ed.registry.call(L"region");
        check(ed.currentBuffer().point() == 0 && r1.get(L"start") && r1.get(L"start")->i == 0 && r1.get(L"end")->i == 6 && r1.get(L"active")->b,
              L"mark-paragraph: point at paragraph start, mark after its last newline, region active");
        z.set(L"position", Value::integer(6));   // 空行の上 -> 次の段落
        ed.registry.call(L"goto-char", z);
        ed.registry.run(L"mark-paragraph");
        Value r2 = ed.registry.call(L"region");
        check(ed.currentBuffer().point() == 7 && r2.get(L"end")->i == 10, L"mark-paragraph: on a blank line selects the next paragraph");

        nem::Editor blank;
        blank.insertText(L"\n\n");
        check(errorOf(blank, L"mark-paragraph") == L"段落がありません", L"mark-paragraph: error when there is no paragraph");

        ed.frames().selectedWindow().recenterRequested = false;
        ed.registry.run(L"recenter-top-bottom");
        check(ed.frames().selectedWindow().recenterRequested, L"recenter-top-bottom: requests re-centering of the selected window");

        Value gc = ed.options.value(L"grep-command", ed.currentBufferId());
        check(gc.isString() && gc.s == nem::defaultGrepCommand() && gc.s.find(L"grep -rnHI") == std::wstring::npos,
              L"grep-command default follows W-5 (git grep -n / findstr /s /n), not Unix grep");
    }

    // ---- 書記素の境界（W-13: OS の ICU）。濁点つきのかな・長音・記号を前の文字につながない ----
    {
        check(nem::graphemeCount(L"のです") == 3, L"grapheme: precomposed voiced kana stays separate");
        check(nem::graphemeCount(L"コーヒー") == 4, L"grapheme: prolonged sound mark is its own grapheme");
        check(nem::graphemeCount(L"a^b`c") == 5, L"grapheme: ^ and ` are their own graphemes");
        check(nem::graphemeCount(L"\x304B\x3099") == 1, L"grapheme: combining dakuten joins its base");
        check(nem::graphemeCount(L"\xD83D\xDC68\x200D\xD83D\xDC69\x200D\xD83D\xDC67") == 1, L"grapheme: emoji ZWJ sequence is one");
        check(nem::graphemeCount(L"a\r\nb") == 3, L"grapheme: CR LF is one");
        check(nem::graphemeCount(L"") == 0, L"grapheme: empty text");
    }

    // ---- 行の数（本文が変わるまで覚える）と、続けた行の頭（描画がまとめて引く）。どちらも 1 つずつ引いた値と同じ ----
    {
        auto naiveCount = [](const std::wstring& t) {
            long long n = 1;
            for (wchar_t c : t) if (c == L'\n') ++n;
            return n;
        };
        auto sameAsOneByOne = [](const nem::Buffer& b) {
            const long long count = b.lineCount();
            for (long long first = 0; first <= count + 1; ++first) {
                for (long long last = first - 1; last <= count + 2; ++last) {
                    std::vector<long long> expected;
                    const long long from = std::max<long long>(1, std::min(first, count));
                    for (long long l = from; l <= std::min(last, count); ++l) expected.push_back(b.lineStartOfLine(l));
                    if (b.lineStarts(first, last) != expected) return false;
                }
            }
            return true;
        };
        const std::wstring samples[] = {
            L"", L"a", L"\n", L"a\n", L"a\nb\nc", L"\n\n\nx\n\n", L"日本語の行\r\nと CR LF\r\n\r\n末尾",
            L"\x304B\x3099 の行\n\xD83D\xDC68\x200D\xD83D\xDC69\x200D\xD83D\xDC67\n\x0301行頭の結合文字\ne\x0301\n",
        };
        bool counts = true, starts = true, afterEdits = true;
        for (const std::wstring& s : samples) {
            nem::Buffer b(L"t");
            b.setText(s);
            counts = counts && b.lineCount() == naiveCount(b.text()) && b.lineCount() == naiveCount(b.text());
            starts = starts && sameAsOneByOne(b);
            // 覚えた行数は、挿入・削除・取り消し・全体の置き換えで数え直す
            b.insert(b.size() / 2, L"\nいろは\n");
            afterEdits = afterEdits && b.lineCount() == naiveCount(b.text()) && sameAsOneByOne(b);
            b.deleteRange(0, b.size() / 2);
            afterEdits = afterEdits && b.lineCount() == naiveCount(b.text()) && sameAsOneByOne(b);
            b.undoOnce();
            afterEdits = afterEdits && b.lineCount() == naiveCount(b.text()) && sameAsOneByOne(b);
            b.setText(L"1\n2\n3");
            afterEdits = afterEdits && b.lineCount() == 3;
        }
        check(counts, L"lines: lineCount equals the number of newlines + 1 (cached value is the same on the second call)");
        check(starts, L"lines: lineStarts(first, last) equals lineStartOfLine for every line, including clamped ranges");
        check(afterEdits, L"lines: cached line count follows insert, delete, undo and setText");
    }

    // ---- 読み取り専用（commands.md §7） ----
    {
        nem::Editor ed;
        ed.currentBuffer().setReadOnly(true);
        Value t = Value::obj(); t.set(L"text", Value::string(L"x"));
        check(errorOf(ed, L"insert", t) == L"Buffer is read-only: *scratch*", L"read-only buffer rejects modifying command before body");
        check(errorOf(ed, L"point").empty(), L"read-only buffer allows reading commands");
    }
}

} // namespace nemtest
