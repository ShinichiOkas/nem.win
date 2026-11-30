// nem-selftest: 検索・置換・マクロ・レジスタ・ミニバッファ履歴の検査（台本 07・12・13・20・21 の中身）。
// 中核の Editor がまだ載っていないので、文字列のバッファに各ホストの口を実装した検査用の Ed で通す。
// Ed の dispatch は台本の「call」に当たる最小のコマンド表（中核が接続されたら、ここを Editor に置き換える）。
#include "NemCore/Macros.h"
#include "NemCore/MinibufferHistory.h"
#include "NemCore/QueryReplace.h"
#include "NemCore/RegexSearch.h"
#include "NemCore/Registers.h"

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace nemtest {
namespace {

using namespace nem;
using macro::ArgValue;
using macro::Invocation;
using search::GraphemeText;
using search::Range;

using CheckFn = void (*)(bool, const wchar_t*);

// 検査用のバッファと、各機能のホストの実装。
struct Ed : search::ISearchHost, replace::QueryReplaceHost, registers::RegistersHost, history::HistoryHost, macro::MacroHost {
    std::wstring buf;
    int pt = 0;
    int markPos = -1;
    bool markActive = false;
    bool readOnlyFlag = false;
    std::wstring name = L"*scratch*";
    std::vector<std::wstring> messages;
    std::vector<std::wstring> flashes;
    std::vector<Invocation> emitted;
    int beeps = 0;
    std::vector<int> markers;
    std::wstring miniText;
    std::optional<std::wstring> historyName;
    std::wstring macrosPath;
    std::wstring historyPath;
    std::set<std::wstring> macroCommands;

    search::ISearch isearch;
    replace::QueryReplace qr;
    registers::Registers regs;
    history::MinibufferHistory hist;
    macro::Macros macros;

    Ed() : isearch(*this), qr(*this), regs(*this), hist(*this), macros(*this) {}

    int count() const { return GraphemeText(buf).count(); }

    // ---- ISearchHost / QueryReplaceHost / RegistersHost / HistoryHost / MacroHost の共通 ----
    std::wstring text() override { return buf; }
    int point() override { return pt; }
    void setPoint(int p) override { pt = std::clamp(p, 0, count()); }
    void setMark(int p) override { markPos = p; markActive = true; }
    void message(const std::wstring& s) override { messages.push_back(s); }
    void beep() override { ++beeps; }
    // isearch・query-replace の結果は記録の口へ（対話で実行されたコマンドとして）。
    void emit(const Invocation& inv) override { emitted.push_back(inv); macros.record(inv); }
    std::optional<Range> activeRegion() override {
        if (!markActive || markPos < 0) return std::nullopt;
        return Range{std::min(markPos, pt), std::max(markPos, pt)};
    }
    std::optional<Range> regionRange() override {
        if (markPos < 0) return std::nullopt;
        return Range{std::min(markPos, pt), std::max(markPos, pt)};
    }
    void deactivateMark() override { markActive = false; }
    bool readOnly() override { return readOnlyFlag; }
    std::wstring bufferName() override { return name; }

    void shiftMarkers(int at, int delta) {
        for (int& m : markers) if (m > at) m = std::max(at, m + delta);
    }
    void insertAt(int p, const std::wstring& t) override {
        GraphemeText g(buf);
        buf.insert(static_cast<size_t>(g.u16Offset(p)), t);
        int n = GraphemeText(t).count();
        shiftMarkers(p, n);
        if (pt > p) pt += n;
        if (markPos > p) markPos += n;
    }
    void replaceRange(Range r, const std::wstring& t) override {
        GraphemeText g(buf);
        int b = g.u16Offset(r.begin), e = g.u16Offset(r.end);
        buf.replace(static_cast<size_t>(b), static_cast<size_t>(e - b), t);
        int n = GraphemeText(t).count();
        int delta = n - (r.end - r.begin);
        shiftMarkers(r.begin, delta);
        if (pt >= r.end) pt += delta;
        else if (pt > r.begin) pt = r.begin + n;
    }
    int makeMarker(int p) override { markers.push_back(p); return static_cast<int>(markers.size()) - 1; }
    std::optional<int> markerPosition(const std::wstring& b, int m) override {
        if (b != name || m < 0 || m >= static_cast<int>(markers.size())) return std::nullopt;
        return markers[static_cast<size_t>(m)];
    }
    bool hasBuffer(const std::wstring& n) override { return n == name; }
    void switchToBuffer(const std::wstring& n) override { name = n; }

    // ---- HistoryHost ----
    bool savehistMode() override { return true; }
    std::wstring historyFile() override { return historyPath; }
    std::optional<std::wstring> currentHistoryName() override { return historyName; }
    std::wstring minibufferText() override { return miniText; }
    void setMinibufferText(const std::wstring& s) override { miniText = s; }
    void flash(const std::wstring& t) override { flashes.push_back(t); }

    // ---- MacroHost ----
    void call(const Invocation& inv) override { dispatch(inv); }
    bool hasImplementedCommand(const std::wstring& n) override { return builtinNames().count(n) > 0 || macroCommands.count(n) > 0; }
    void defineMacroCommand(const std::wstring& n, const macro::Macro&) override { macroCommands.insert(n); }
    void removeMacroCommand(const std::wstring& n) override { macroCommands.erase(n); }
    std::wstring macrosFile() override { return macrosPath; }

    static const std::set<std::wstring>& builtinNames() {
        static const std::set<std::wstring> s = {
            L"insert", L"beginning-of-buffer", L"end-of-buffer", L"forward-char", L"backward-char", L"newline",
            L"self-insert-command", L"forward-word", L"mark-whole-buffer", L"search-forward", L"search-backward",
            L"re-search-forward", L"re-search-backward", L"query-replace", L"query-replace-regexp",
            L"point-to-register", L"jump-to-register", L"copy-to-register", L"insert-register"};
        return s;
    }

    // 構造化の呼び出し（台本の call）。誤りは search::Error・macro::Error。
    void dispatch(const Invocation& inv) {
        auto str = [&](const wchar_t* k) { const ArgValue* a = inv.arg(k); return a ? a->s : std::wstring(); };
        auto num = [&](const wchar_t* k, long long d) { const ArgValue* a = inv.arg(k); return a && a->kind == ArgValue::Kind::Int ? a->i : d; };
        const std::wstring& n = inv.name;
        if (n == L"insert") {
            std::wstring t = str(L"text");
            insertAt(pt, t);
            pt += GraphemeText(t).count();
        } else if (n == L"self-insert-command") {
            std::wstring t = str(L"text");
            for (long long i = 0; i < num(L"count", 1); ++i) { insertAt(pt, t); pt += GraphemeText(t).count(); }
        } else if (n == L"newline") {
            insertAt(pt, L"\n");
            pt += 1;
        } else if (n == L"beginning-of-buffer") {
            pt = 0;
        } else if (n == L"end-of-buffer") {
            pt = count();
        } else if (n == L"forward-char") {
            setPoint(pt + static_cast<int>(num(L"count", 1)));
        } else if (n == L"backward-char") {
            setPoint(pt - static_cast<int>(num(L"count", 1)));
        } else if (n == L"forward-word") {
            GraphemeText g(buf);
            int p = pt;
            auto alnum = [&](int i) { auto s = g.grapheme(i); return s.size() == 1 && std::iswalnum(s[0]); };
            while (p < g.count() && !alnum(p)) ++p;
            while (p < g.count() && alnum(p)) ++p;
            pt = p;
        } else if (n == L"mark-whole-buffer") {
            pt = 0;
            setMark(count());
        } else if (n == L"search-forward" || n == L"search-backward") {
            pt = search::searchString(GraphemeText(buf), pt, str(L"string"), n == L"search-forward", num(L"count", 1));
        } else if (n == L"re-search-forward" || n == L"re-search-backward") {
            pt = search::searchRegex(GraphemeText(buf), pt, str(L"regexp"), n == L"re-search-forward", num(L"count", 1));
        } else if (n == L"query-replace" || n == L"query-replace-regexp") {
            const ArgValue* a = inv.arg(L"answers");
            std::optional<std::wstring> answers;
            if (a) answers = a->s;
            qr.run(str(L"from"), str(L"to"), n == L"query-replace-regexp", answers);
        } else if (n == L"point-to-register") {
            regs.pointToRegister(str(L"register"));
        } else if (n == L"jump-to-register") {
            regs.jumpToRegister(str(L"register"));
        } else if (n == L"copy-to-register") {
            regs.copyToRegister(str(L"register"));
        } else if (n == L"insert-register") {
            regs.insertRegister(str(L"register"));
        } else {
            throw macro::Error(L"未実装: " + n);
        }
    }

    // 対話で実行したコマンド（実行して、記録の口へ流す）。
    void exec(const std::wstring& n, std::map<std::wstring, ArgValue> a = {}) {
        Invocation inv(n, std::move(a));
        dispatch(inv);
        macros.record(inv);
    }
    void typeText(const std::wstring& t) {
        for (wchar_t c : t) exec(L"self-insert-command", {{L"text", ArgValue::string(std::wstring(1, c))}});
    }
    // 検索中のキー列（空白区切り）。
    void isKeys(const std::wstring& keys) {
        size_t i = 0;
        while (i < keys.size()) {
            size_t j = keys.find(L' ', i);
            if (j == std::wstring::npos) j = keys.size();
            if (j > i) isearch.handleKey(keys.substr(i, j - i));
            i = j + 1;
        }
    }
    void reset(const std::wstring& text) {
        buf.clear();
        pt = 0;
        markPos = -1;
        markActive = false;
        messages.clear();
        dispatch(Invocation(L"insert", {{L"text", ArgValue::string(text)}}));
    }
};

// fn が Error（search・macro のどちらでも）を投げ、文言が msg に等しければ true。msg が nullptr なら投げただけで true。
bool throwsWith(const std::function<void()>& fn, const wchar_t* msg) {
    try {
        fn();
    } catch (const search::Error& e) {
        return !msg || e.message == msg;
    } catch (const macro::Error& e) {
        return !msg || e.message == msg;
    }
    return false;
}

Invocation inv(const wchar_t* n, std::map<std::wstring, ArgValue> a = {}) { return Invocation(n, std::move(a)); }
ArgValue S(const wchar_t* s) { return ArgValue::string(s); }
ArgValue I(long long v) { return ArgValue::integer(v); }

// ---- 台本 07 ----
void script07(CheckFn check) {
    Ed ed;
    ed.reset(L"foo bar foo\nbaz foo");
    check(ed.pt == 19, L"07: insert -> 19");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"search-forward", {{L"count", I(2)}, {L"string", S(L"foo")}}));
    check(ed.pt == 11, L"07: search-forward count 2 foo -> 11");
    ed.dispatch(inv(L"re-search-backward", {{L"regexp", S(L"b[a-z]r")}}));
    check(ed.pt == 4, L"07: re-search-backward b[a-z]r -> 4");
    check(throwsWith([&] { ed.dispatch(inv(L"search-forward", {{L"string", S(L"nothing")}})); }, L"Search failed: \"nothing\""),
          L"07: search-forward nothing -> error 'Search failed: \"nothing\"'");
    check(ed.pt == 4, L"07: failed search leaves point 4");

    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"query-replace", {{L"answers", S(L"yn!")}, {L"from", S(L"foo")}, {L"to", S(L"FOO")}}));
    check(ed.qr.lastCount() == 2, L"07: query-replace yn! -> 2");
    check(ed.buf == L"FOO bar foo\nbaz FOO", L"07: query-replace buffer");
    check(ed.pt == 19, L"07: query-replace point 19");
    check(ed.messages.back() == L"Replaced 2 occurrences", L"07: query-replace finish message");

    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"query-replace-regexp", {{L"from", S(L"(ba)([rz])")}, {L"to", S(L"$2$1")}}));
    check(ed.qr.lastCount() == 2, L"07: query-replace-regexp -> 2");
    check(ed.buf == L"FOO rba foo\nzba FOO", L"07: query-replace-regexp buffer");
    check(ed.pt == 15, L"07: query-replace-regexp point 15");
}

// ---- 台本 21 ----
void script21(CheckFn check) {
    Ed ed;
    ed.reset(L"Foo foo FOO x-y");
    check(ed.pt == 15, L"21: insert -> 15");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"search-forward", {{L"count", I(3)}, {L"string", S(L"foo")}}));
    check(ed.pt == 11, L"21: lowercase query ignores case -> 11");
    ed.dispatch(inv(L"beginning-of-buffer"));
    check(throwsWith([&] { ed.dispatch(inv(L"search-forward", {{L"count", I(2)}, {L"string", S(L"Foo")}})); }, nullptr),
          L"21: uppercase query is case-sensitive -> error");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"re-search-forward", {{L"count", I(3)}, {L"regexp", S(L"f\\S+")}}));
    check(ed.pt == 11, L"21: f\\S+ ignores case (\\S is not uppercase) -> 11");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"re-search-forward", {{L"regexp", S(L"x\\Wy")}}));
    check(ed.pt == 15, L"21: x\\Wy -> 15");
    check(!search::regexHasUppercase(L"\\p{Lu}\\x{41}\\S"), L"21: regexHasUppercase ignores escapes");
    check(search::regexHasUppercase(L"\\Qab\\E[A-Z]") && search::regexHasUppercase(L"a\\Q\\E\\QB\\E"), L"21: regexHasUppercase counts \\Q..\\E and classes");
    // 文字列検索では `a\S` はそのままの文字列で S を含む（大文字あり）。escape を無視するのは正規表現の側だけ（features.md §11・§12）
    check(search::stringHasUppercase(L"a\\S") && !search::regexHasUppercase(L"a\\S") && search::stringHasUppercase(L"aB") && !search::stringHasUppercase(L"ab"),
          L"21: stringHasUppercase counts a literal S; regexHasUppercase ignores the escape");
}

// ---- 検索の細部 ----
void searchDetails(CheckFn check) {
    Ed ed;
    ed.reset(L"abc abc abc");
    ed.dispatch(inv(L"beginning-of-buffer"));
    check(throwsWith([&] { ed.dispatch(inv(L"search-forward", {{L"string", S(L"")}})); }, L"検索する文字列が空です"), L"search: empty string error");
    check(throwsWith([&] { ed.dispatch(inv(L"re-search-forward", {{L"regexp", S(L"(")}})); }, L"正規表現が読めません: ("), L"search: bad regexp error");
    ed.dispatch(inv(L"end-of-buffer"));
    ed.dispatch(inv(L"search-backward", {{L"string", S(L"abc")}}));
    check(ed.pt == 8, L"search: search-backward -> match start 8");
    ed.dispatch(inv(L"search-backward", {{L"string", S(L"abc")}, {L"count", I(-1)}}));
    check(ed.pt == 11, L"search: negative count reverses (forward) -> 11");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"search-forward", {{L"string", S(L"abc")}, {L"count", I(0)}}));
    check(ed.pt == 0, L"search: count 0 stays");

    // 後ろ向きの文字列検索は、ポイント以前に終わる一致だけ（重なる一致の規則）
    ed.reset(L"aaaa");
    ed.dispatch(inv(L"search-backward", {{L"string", S(L"aa")}}));
    check(ed.pt == 2, L"search: backward overlap rule aaaa -> 2");

    // 正規表現: 空の一致がポイントにあれば 1 進む
    ed.reset(L"xyz");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"re-search-forward", {{L"regexp", S(L"x*")}}));
    check(ed.pt == 1, L"search: x* at 0 matches x -> 1");
    ed.dispatch(inv(L"re-search-forward", {{L"regexp", S(L"q*")}}));
    check(ed.pt == 2, L"search: empty match at point advances 1");

    // ^ は検索の開始位置では一致しない（行頭だけ）
    ed.reset(L"ab\nab");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"forward-char"));
    ed.dispatch(inv(L"re-search-forward", {{L"regexp", S(L"^a")}}));
    check(ed.pt == 4, L"search: ^ matches only at line starts, not at search start -> 4");

    // 書記素: 絵文字（サロゲート対）と結合文字は 1 つ
    ed.reset(L"a\U0001F600b éf");
    check(ed.pt == 6, L"search: grapheme count (emoji and combining mark are single) -> 6");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"search-forward", {{L"string", S(L"b")}}));
    check(ed.pt == 3, L"search: position after emoji counted in graphemes -> 3");
}

// ---- isearch ----
void isearchDetails(CheckFn check) {
    Ed ed;
    ed.reset(L"one two two two end");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.isearch.start(true);
    ed.isKeys(L"t w o");
    check(ed.pt == 7, L"isearch: incremental two -> 7");
    ed.isKeys(L"C-s");
    check(ed.pt == 11, L"isearch: C-s next -> 11");
    ed.isKeys(L"DEL");
    check(ed.pt == 7 || ed.pt == 6, L"isearch: DEL shortens the query and searches again");
    ed.isKeys(L"RET");
    check(!ed.isearch.active(), L"isearch: RET leaves search");
    check(ed.markActive && ed.markPos == 0, L"isearch: mark set where search started");

    // 失敗: Failing 表示と C-g で失敗部分を捨てる
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.isearch.start(true);
    ed.isKeys(L"t w o q");
    check(ed.isearch.state() && ed.isearch.state()->failing, L"isearch: failing when no match");
    check(ed.messages.back().rfind(L"Failing I-search: twoq", 0) == 0, L"isearch: 'Failing I-search: twoq' prompt");
    ed.isKeys(L"C-g");
    check(ed.isearch.active() && ed.isearch.state()->query == L"two", L"isearch: C-g drops the failing part only");
    ed.isKeys(L"C-g");
    check(!ed.isearch.active() && ed.pt == 0 && ed.messages.back() == L"Quit", L"isearch: second C-g quits and returns the point");

    // 正規表現の isearch: 読めない途中は [incomplete input]
    ed.isearch.start(true, true);
    ed.isKeys(L"( ");
    check(ed.isearch.state() && ed.isearch.state()->incomplete, L"isearch: regexp incomplete input");
    check(ed.messages.back().find(L" [incomplete input]") != std::wstring::npos, L"isearch: incomplete input prompt");
    ed.isKeys(L"C-g C-g");
    check(!ed.isearch.active(), L"isearch: quit after incomplete");
}

// ---- 台本 20 ----
void script20(CheckFn check) {
    Ed ed;
    ed.reset(L"one two two two end");
    check(ed.pt == 19, L"20: insert -> 19");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.macros.startKbdMacro();
    ed.isearch.start(true);
    ed.isKeys(L"t w o");
    ed.isKeys(L"C-s C-s RET");
    ed.macros.endKbdMacro();
    macro::Macro expect1 = {inv(L"search-forward", {{L"count", I(3)}, {L"string", S(L"two")}})};
    check(ed.macros.kbdMacroContents() == expect1, L"20: isearch result recorded as search-forward {count 3, string two}");
    check(ed.pt == 15, L"20: point 15");

    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.macros.startKbdMacro();
    ed.isearch.start(true);
    ed.isKeys(L"t w");
    ed.isKeys(L"C-g");
    ed.macros.endKbdMacro();
    check(ed.macros.kbdMacroContents().empty(), L"20: C-g in isearch records nothing");

    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.macros.startKbdMacro();
    ed.isearch.start(true);
    ed.isKeys(L"t w o");
    ed.isKeys(L"C-s C-r RET");
    ed.macros.endKbdMacro();
    check(ed.pt == 8, L"20: C-s C-r RET -> point 8");
    macro::Macro expect3 = {inv(L"search-forward", {{L"count", I(2)}, {L"string", S(L"two")}}), inv(L"search-backward", {{L"string", S(L"two")}})};
    check(ed.macros.kbdMacroContents() == expect3, L"20: direction change recorded as search-forward {count 2} + search-backward");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.macros.callLastKbdMacro();
    check(ed.pt == 8, L"20: replay reaches the same point 8");
}

// ---- 台本 12 ----
void script12(CheckFn check) {
    Ed ed;
    ed.macros.startKbdMacro();
    ed.typeText(L"abc");
    ed.exec(L"backward-char");
    ed.exec(L"backward-char");
    ed.exec(L"forward-char", {{L"count", I(2)}});
    ed.exec(L"newline");
    ed.macros.endKbdMacro();
    macro::Macro expect = {inv(L"self-insert-command", {{L"text", S(L"abc")}}), inv(L"backward-char"), inv(L"backward-char"),
                           inv(L"forward-char", {{L"count", I(2)}}), inv(L"newline")};
    check(ed.macros.kbdMacroContents() == expect, L"12: macro recorded as {name,args} with typed chars merged");
    ed.macros.callLastKbdMacro(2);
    check(ed.buf == L"abc\nabc\nabc\n", L"12: call-last-kbd-macro count 2 -> buffer");
    check(ed.pt == 12, L"12: point 12");
    ed.macros.nameLastKbdMacro(L"m1");
    check(ed.macros.listKbdMacros().size() == 1 && ed.macros.listKbdMacros().at(L"m1") == expect, L"12: list-kbd-macros has m1");
    check(ed.macroCommands.count(L"m1") == 1, L"12: named macro registered as a command");
    ed.macros.deleteKbdMacro(L"m1");
    check(ed.macros.listKbdMacros().empty() && ed.macroCommands.empty(), L"12: delete-kbd-macro");
}

// ---- マクロの細部 ----
void macroDetails(CheckFn check) {
    Ed ed;
    check(throwsWith([&] { ed.macros.endKbdMacro(); }, L"Not defining kbd macro"), L"macro: end without start");
    check(throwsWith([&] { ed.macros.callLastKbdMacro(); }, L"No kbd macro has been defined"), L"macro: call with none");
    ed.macros.startKbdMacro();
    check(throwsWith([&] { ed.macros.startKbdMacro(); }, L"Already defining keyboard macro"), L"macro: start twice");
    check(throwsWith([&] { ed.macros.callLastKbdMacro(); }, L"Can't execute anonymous macro while defining one"), L"macro: call while defining");
    ed.exec(L"insert", {{L"text", S(L"x")}});
    ed.macros.endKbdMacro();
    check(throwsWith([&] { ed.macros.nameLastKbdMacro(L"a b"); }, L"名前に空白は使えません: a b"), L"macro: name with space");
    check(throwsWith([&] { ed.macros.nameLastKbdMacro(L"forward-char"); }, L"forward-char は既にあるコマンドです"), L"macro: name clashes with command");
    check(throwsWith([&] { ed.macros.deleteKbdMacro(L"nope"); }, L"そのマクロはありません: nope"), L"macro: delete unknown");
    check(throwsWith([&] { ed.macros.kbdMacroContents(std::wstring(L"nope")); }, L"そのマクロはありません: nope"), L"macro: contents unknown");

    // 数が 0 以下: 誤りが出るまで繰り返し、誤りは表に出さない
    ed.reset(L"a a a ");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.macros.startKbdMacro();
    ed.exec(L"search-forward", {{L"string", S(L"a")}});
    ed.macros.endKbdMacro();
    ed.macros.callLastKbdMacro(0);
    check(ed.pt == 5, L"macro: count 0 runs until the search fails (and swallows the error)");

    // 再生中は記録しない・記録中の再生の結果は記録されない
    check(!ed.macros.defining() && !ed.macros.executing(), L"macro: not defining/executing afterwards");

    // JSON の往復（macros.json）
    macro::Macro m = {inv(L"self-insert-command", {{L"text", S(L"日本語 \"q\" /")}}), inv(L"forward-char", {{L"count", I(2)}})};
    std::map<std::wstring, macro::Macro> all = {{L"m1", m}};
    std::wstring json = macro::Macros::macrosJson(all);
    std::vector<std::wstring> skipped;
    auto back = macro::Macros::parseMacrosJson(json, skipped);
    check(back == all && skipped.empty(), L"macro: macros.json round trip");
    check(json.find(L"\\/") == std::wstring::npos && json.find(L"日本語") != std::wstring::npos, L"macro: canonical JSON keeps '/' and non-ASCII unescaped");
    check(json.find(L"{\"args\":{") != std::wstring::npos && json.find(L"\"name\":\"forward-char\"") != std::wstring::npos, L"macro: canonical JSON {args,name} key order");

    // ファイル（~/.nem/macros.json）への保存と読み込み
    std::filesystem::path dir = std::filesystem::temp_directory_path() / L"nem-selftest-macros";
    std::filesystem::create_directories(dir);
    std::wstring path = (dir / L"macros.json").wstring();
    {
        Ed a;
        a.macrosPath = path;
        a.reset(L"");
        a.macros.startKbdMacro();
        a.exec(L"insert", {{L"text", S(L"hi")}});
        a.macros.endKbdMacro();
        a.macros.nameLastKbdMacro(L"greet");
        Ed b;
        b.macrosPath = path;
        std::vector<std::wstring> sk = b.macros.loadNamedMacros();
        check(sk.empty() && b.macros.listKbdMacros().count(L"greet") == 1, L"macro: saved macro is loaded by another instance");
        check(b.macroCommands.count(L"greet") == 1, L"macro: loaded macro registered as a command");
        // W-21: JS のコマンドが同じ名前を定義したら JS が勝つ
        auto replaced = b.macros.jsCommandDefined(L"greet");
        check(replaced && *replaced == L"greet" && b.macros.listKbdMacros().empty(), L"macro: JS command wins over a named macro (W-21)");
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// ---- 台本 13 ----
void script13(CheckFn check) {
    Ed ed;
    ed.reset(L"hello world");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"point-to-register", {{L"register", S(L"a")}}));
    check(ed.messages.back() == L"Saved position in register a", L"13: point-to-register message");
    ed.dispatch(inv(L"end-of-buffer"));
    ed.dispatch(inv(L"jump-to-register", {{L"register", S(L"a")}}));
    check(ed.pt == 0, L"13: jump-to-register -> 0");
    ed.dispatch(inv(L"forward-word"));
    check(ed.pt == 5, L"13: forward-word -> 5");
    ed.dispatch(inv(L"mark-whole-buffer"));
    ed.dispatch(inv(L"copy-to-register", {{L"register", S(L"b")}}));
    check(ed.messages.back() == L"Copied to register b", L"13: copy-to-register message");
    ed.dispatch(inv(L"end-of-buffer"));
    ed.dispatch(inv(L"insert-register", {{L"register", S(L"b")}}));
    check(ed.buf == L"hello worldhello world", L"13: insert-register buffer");
    check(ed.pt == 11, L"13: insert-register leaves the point at the start (11)");
    check(ed.markActive && ed.markPos == 22, L"13: insert-register puts the mark at the end");

    // レジスタの誤り
    check(throwsWith([&] { ed.regs.insertRegister(L"zz"); }, L"Register does not contain text"), L"13: insert-register on empty register");
    check(throwsWith([&] { ed.regs.jumpToRegister(L"b"); }, L"Register doesn't contain a buffer position"), L"13: jump-to-register on a text register");
    ed.markPos = -1;
    check(throwsWith([&] { ed.regs.copyToRegister(L"c"); }, L"The mark is not set now, so there is no region"), L"13: copy-to-register without a mark");
    // 位置のレジスタは挿入で動く（目印）
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.dispatch(inv(L"forward-char", {{L"count", I(3)}}));
    ed.dispatch(inv(L"point-to-register", {{L"register", S(L"p")}}));
    ed.insertAt(0, L"XY");
    ed.dispatch(inv(L"jump-to-register", {{L"register", S(L"p")}}));
    check(ed.pt == 5, L"13: position register follows insertions (marker)");
    check(registers::Registers::isSingleChar(L"a") && !registers::Registers::isSingleChar(L"ab"), L"13: register names are single graphemes interactively");
}

// ---- query-replace の細部 ----
void queryReplaceDetails(CheckFn check) {
    Ed ed;
    ed.reset(L"foo foo foo");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.start(L"foo", L"X", false, true);
    check(ed.messages.back() == L"Query replacing foo with X: (? for help)", L"qr: prompt text");
    ed.qr.handleKey(L"y");
    ed.qr.handleKey(L"n");
    ed.qr.handleKey(L"y");
    check(ed.buf == L"X foo X" && !ed.qr.active(), L"qr: y n y -> 'X foo X'");
    check(ed.messages.back() == L"Replaced 2 occurrences", L"qr: finish message");
    check(ed.emitted.size() == 1 && ed.emitted[0] == inv(L"query-replace", {{L"from", S(L"foo")}, {L"to", S(L"X")}, {L"answers", S(L"yny")}}),
          L"qr: interactive end emits {from,to,answers}");

    ed.reset(L"foo foo foo");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.start(L"foo", L"X", false, true);
    ed.qr.handleKey(L"C-g");
    check(!ed.qr.active() && ed.buf == L"foo foo foo" && ed.messages.back() == L"Quit", L"qr: C-g quits");

    ed.reset(L"foo foo foo");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.start(L"foo", L"X", false, true);
    ed.qr.handleKey(L"y");
    ed.qr.handleKey(L".");
    check(ed.buf == L"X X foo" && !ed.qr.active(), L"qr: '.' replaces and ends");

    ed.reset(L"foo foo");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.start(L"foo", L"X", false, true);
    ed.qr.handleKey(L"n");
    ed.qr.handleKey(L"^");
    ed.qr.handleKey(L"y");
    ed.qr.handleKey(L"q");
    check(ed.buf == L"X foo", L"qr: '^' goes back to the previous match");

    ed.reset(L"zzz");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.start(L"foo", L"X", false, true);
    check(!ed.qr.active() && ed.messages.back() == L"Replaced 0 occurrences", L"qr: no match -> 'Replaced 0 occurrences'");

    // 領域が有効ならその中だけ
    ed.reset(L"foo foo foo");
    ed.pt = 4;
    ed.setMark(7);
    ed.qr.run(L"foo", L"X", false, std::nullopt);
    check(ed.buf == L"foo X foo", L"qr: active region limits the scope");

    // 読み取り専用
    ed.reset(L"foo");
    ed.readOnlyFlag = true;
    check(throwsWith([&] { ed.qr.run(L"foo", L"X", false, std::nullopt); }, L"Buffer is read-only: *scratch*"), L"qr: read-only buffer");
    ed.readOnlyFlag = false;

    // 正規表現: 空の一致は置き換えない・$0
    ed.reset(L"abc");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.run(L"x*", L"-", true, std::nullopt);
    check(ed.buf == L"abc" && ed.qr.lastCount() == 0, L"qr: empty regexp matches are not replaced");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.run(L"b", L"[$0]", true, std::nullopt);
    check(ed.buf == L"a[b]c", L"qr: $0 in the replacement");
    ed.dispatch(inv(L"beginning-of-buffer"));
    ed.qr.run(L"a", L"\\$", true, std::nullopt);
    check(ed.buf == L"$[b]c", L"qr: \\$ is a literal dollar");
    check(throwsWith([&] { ed.qr.run(L"(", L"x", true, std::nullopt); }, L"正規表現が読めません: ("), L"qr: bad regexp error");
}

// ---- ミニバッファ履歴 ----
void historyDetails(CheckFn check) {
    Ed ed;
    ed.historyName = L"command";
    for (const wchar_t* s : {L"a", L"b", L"c", L"b", L""}) ed.hist.add(L"command", s);
    auto h = ed.hist.history(L"command");
    check(h == std::vector<std::wstring>{L"a", L"c", L"b"}, L"history: dedup moves to the end, empty is not added");

    ed.miniText = L"draft";
    ed.hist.move(-1);
    check(ed.miniText == L"b", L"history: M-p -> newest");
    ed.hist.move(-1);
    ed.hist.move(-1);
    check(ed.miniText == L"a", L"history: M-p M-p -> oldest");
    ed.hist.move(-1);
    check(ed.flashes.size() == 1 && ed.flashes[0] == L"Beginning of history; no preceding item", L"history: beginning of history");
    ed.hist.move(1);
    ed.hist.move(1);
    ed.hist.move(1);
    check(ed.miniText == L"draft", L"history: M-n back to the draft");
    ed.hist.move(1);
    check(ed.flashes.back() == L"End of history; no default available", L"history: end of history");
    ed.historyName.reset();
    ed.hist.move(-1);
    check(ed.flashes.back() == L"No history", L"history: not reading anything");
    ed.historyName = L"command";

    for (int i = 0; i < 105; ++i) ed.hist.add(L"file", L"h" + std::to_wstring(i));
    auto f = ed.hist.history(L"file");
    check(f.size() == 100 && f.front() == L"h5" && f.back() == L"h104", L"history: limit 100 drops the oldest");

    // JSON と保存
    std::filesystem::path dir = std::filesystem::temp_directory_path() / L"nem-selftest-history";
    std::filesystem::create_directories(dir);
    std::wstring path = (dir / L"history.json").wstring();
    {
        Ed a;
        a.historyPath = path;
        a.hist.add(L"command", L"find-file");
        a.hist.add(L"command", L"日本語\"x\"");
        a.hist.add(L"replace", L"foo");
        Ed b;
        b.historyPath = path;
        check(b.hist.load(), L"history: load succeeds");
        check(b.hist.history(L"command") == std::vector<std::wstring>{L"find-file", L"日本語\"x\""} && b.hist.history(L"replace").size() == 1,
              L"history: saved history is loaded");
        b.hist.clear(std::wstring(L"replace"));
        check(b.messages.back() == L"履歴 replace を消しました" && b.hist.history(L"replace").empty(), L"history: clear one name");
        b.hist.clear(std::nullopt);
        check(b.messages.back() == L"履歴をすべて消しました" && b.hist.all().empty() && !std::filesystem::exists(path), L"history: clear all removes the file");
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    check(throwsWith([&] { history::MinibufferHistory::parseHistoriesJson(L"[1]"); }, nullptr), L"history: non-object JSON is an error");
    auto parsed = history::MinibufferHistory::parseHistoriesJson(L"{\"a\":[\"x\",1,\"y\"],\"b\":3}");
    check(parsed.size() == 1 && parsed[L"a"] == std::vector<std::wstring>{L"x", L"y"}, L"history: non-array values and non-string items are dropped");
}

} // namespace

void runSearchMacroTests(CheckFn check) {
    script07(check);
    script21(check);
    searchDetails(check);
    isearchDetails(check);
    script20(check);
    script12(check);
    macroDetails(check);
    script13(check);
    queryReplaceDetails(check);
    historyDetails(check);
}

} // namespace nemtest
