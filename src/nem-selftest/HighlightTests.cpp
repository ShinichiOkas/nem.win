// 色付けの処理本体（Highlight）・顔の登録簿（Faces）・AI の組（AIPresets）の検査。
// JS は使わない: c-family.js の規則と同じ内容を C++ のデータで組み、処理本体だけを検べる（AD-5）。
#include "NemCore/AIPresets.h"
#include "NemCore/Buffer.h"
#include "NemCore/Faces.h"
#include "NemCore/Highlight.h"

#include <string>

namespace nemtest {

using nem::StyleId;
using nem::Value;

namespace {

Value strList(std::initializer_list<const wchar_t*> l) {
    std::vector<Value> v;
    for (auto s : l) v.push_back(Value::string(s));
    return Value::array(std::move(v));
}

// c-family.js の cSyntax と同じ宣言
Value cDecl() {
    Value o = Value::obj();
    o.set(L"lineComment", Value::string(L"//"));
    o.set(L"blockComment", strList({L"/*", L"*/"}));
    o.set(L"strings", Value::string(L"\"'"));
    o.set(L"escape", Value::string(L"\\"));
    Value kw = Value::obj();
    kw.set(L"keyword", strList({L"if", L"else", L"for", L"while", L"do", L"switch", L"case", L"default", L"break", L"continue",
                                L"return", L"goto", L"sizeof", L"typedef", L"struct", L"union", L"enum", L"static", L"extern",
                                L"const", L"volatile", L"inline", L"register", L"auto", L"restrict"}));
    kw.set(L"type", strList({L"void", L"char", L"short", L"int", L"long", L"float", L"double", L"signed", L"unsigned", L"bool",
                             L"_Bool", L"size_t", L"ssize_t", L"int8_t", L"int16_t", L"int32_t", L"int64_t", L"uint8_t",
                             L"uint16_t", L"uint32_t", L"uint64_t", L"FILE"}));
    kw.set(L"constant", strList({L"NULL", L"true", L"false", L"EOF"}));
    o.set(L"keywords", kw);
    Value p1 = Value::obj();
    p1.set(L"match", Value::string(L"^\\s*#\\s*[a-z]+"));
    p1.set(L"face", Value::string(L"preprocessor"));
    Value p2 = Value::obj();
    p2.set(L"match", Value::string(L"\\b([A-Za-z_][A-Za-z0-9_]*)\\s*\\("));
    p2.set(L"group", Value::integer(1));
    p2.set(L"face", Value::string(L"function-name"));
    o.set(L"patterns", Value::array({p1, p2}));
    return o;
}

Value markdownDecl() {
    Value o = Value::obj();
    Value cb = Value::obj();
    cb.set(L"begin", Value::string(L"^\\s*```\\s*([A-Za-z0-9_+-]*)"));
    cb.set(L"end", Value::string(L"^\\s*```\\s*$"));
    cb.set(L"languageGroup", Value::integer(1));
    o.set(L"codeBlock", cb);
    o.set(L"numbers", Value::boolean(false));
    return o;
}

std::wstring errorOf(const Value& decl) {
    try {
        nem::SyntaxRules::fromValue(decl);
    } catch (const nem::NemError& e) {
        return e.message;
    }
    return L"";
}

} // namespace

void runHighlightTests(void (*check)(bool, const wchar_t*)) {
    nem::Faces faces;
    nem::Highlighter hl(faces);
    const nem::SyntaxRules c = nem::SyntaxRules::fromValue(cDecl());
    const nem::SyntaxRules md = nem::SyntaxRules::fromValue(markdownDecl());
    hl.setSyntaxResolver([&](const std::wstring& mode) -> const nem::SyntaxRules* {
        if (mode == L"c-mode") return &c;
        if (mode == L"markdown-mode") return &md;
        return nullptr;
    });
    hl.setModeForFileName([](const std::wstring& f) -> std::wstring { return f == L"x.c" ? L"c-mode" : L""; });
    hl.setHasMode([](const std::wstring& m) { return m == L"c-mode" || m == L"markdown-mode"; });

    const StyleId kw = faces.id(L"keyword"), type = faces.id(L"type"), str = faces.id(L"string"),
                  cmt = faces.id(L"comment"), fn = faces.id(L"function-name"), pre = faces.id(L"preprocessor");

    // 1 行: `int main() { /* c */ "s" }` の文字ごとの顔
    {
        auto [ids, st] = hl.line(L"int main() { /* c */ \"s\" }", 0, c);
        check(ids.size() == 26, L"highlight: line has one style per character"); // `int main() { /* c */ "s" }` は 26 文字（} は 25 番目）
        check(ids[0] == type && ids[2] == type, L"highlight: `int` is type");
        check(ids[3] == 0, L"highlight: space is plain");
        check(ids[4] == fn && ids[7] == fn, L"highlight: `main(` is function-name (group 1)");
        check(ids[8] == 0, L"highlight: `(` is plain");
        check(ids[13] == cmt && ids[19] == cmt, L"highlight: /* c */ is comment");
        check(ids[21] == str && ids[23] == str, L"highlight: \"s\" is string");
        check(ids[24] == 0 && st == 0, L"highlight: `}` plain, state back to 0");
    }
    // 行をまたぐブロックコメント
    {
        auto [a, s1] = hl.line(L"int x; /* a", 0, c);
        check(s1 == 1 && a[7] == cmt, L"highlight: unclosed /* leaves state 1");
        auto [b, s2] = hl.line(L" b */ int y;", s1, c);
        check(b[0] == cmt && b[4] == cmt && b[6] == type && s2 == 0, L"highlight: state 1 line closes the comment");
    }
    // エスケープ・数・語の境界
    {
        auto [ids, st] = hl.line(L"x1 = 42; s = \"q\\\"if\";", 0, c);
        check(ids[0] == 0 && ids[1] == 0, L"highlight: identifier x1 is not a number");
        check(ids[5] == faces.id(L"number") && ids[6] == faces.id(L"number"), L"highlight: 42 is number");
        check(ids[14] == str && ids[17] == str && ids[18] == str, L"highlight: escape keeps string going");
        (void)st;
    }
    // 絵文字（サロゲートペア）の後でも位置が書記素ごとに合う
    {
        auto [ids, st] = hl.line(L"😀 return f(1);", 0, c);
        check(ids.size() == 14, L"highlight: emoji counts as one grapheme"); // 😀・空白・return(6)・空白・f(1)・(・1・)・; の 14
        check(ids[2] == kw && ids[7] == kw, L"highlight: keyword after emoji maps UTF-16 to grapheme");
        check(ids[9] == fn, L"highlight: function-name after emoji");
        (void)st;
    }
    // 前処理
    {
        auto [ids, st] = hl.line(L"#include <stdio.h>", 0, c);
        check(ids[0] == pre && ids[7] == pre, L"highlight: #include is preprocessor");
        (void)st;
    }

    // jit-lock: バッファに対して、見える行まで
    nem::Buffer b;
    b.majorMode = L"c-mode";
    b.setText(L"#include <stdio.h>\n/* a\n b */ int x = 42;\nchar *s = \"q\\\"if\"; // c\n😀 return f(1);\n");
    const long long done = hl.fontify(b, 4);
    check(done == 5, L"jit-lock: fontify to the last visible line colors 5 lines");
    check(hl.styleAt(b, b.lineStartOfLine(1)) == pre, L"jit-lock: line 1 col 0 preprocessor");
    check(hl.styleAt(b, b.lineStartOfLine(2)) == cmt && hl.styleAt(b, b.lineStartOfLine(3) + 1) == cmt,
          L"jit-lock: comment spans lines 2-3");
    check(hl.styleAt(b, b.lineStartOfLine(3) + 6) == type, L"jit-lock: `int` after */ is type");
    check(hl.styleAt(b, b.lineStartOfLine(3) + 14) == faces.id(L"number"), L"jit-lock: 42 is number");
    check(hl.styleAt(b, b.lineStartOfLine(4) + 10) == str && hl.styleAt(b, b.lineStartOfLine(4) + 20) == cmt,
          L"jit-lock: string and // comment on line 4");
    check(hl.styleAt(b, b.lineStartOfLine(5) + 2) == kw && hl.styleAt(b, b.lineStartOfLine(5) + 9) == fn,
          L"jit-lock: keyword and function-name after emoji on line 5");
    check(hl.fontify(b, 4) == 0, L"jit-lock: second fontify does no work");

    // 変更: 2 行目の /* を消すと後ろの行が付け直される（その行から）
    {
        const long long p = b.lineStartOfLine(2);
        b.deleteRange(p, p + 2); // "/*" を消す → コメントが開かなくなる
        hl.noteChange(b, p);
        hl.fontify(b, 4);
        check(hl.styleAt(b, b.lineStartOfLine(3) + 6) == type, L"jit-lock: re-fontify after edit keeps later lines valid");
        check(hl.styleAt(b, b.lineStartOfLine(3) + 1) != cmt, L"jit-lock: ` b */` is no longer comment after removing /*");
        const long long p2 = b.lineStartOfLine(2);
        b.insert(p2, L"/*");
        hl.noteChange(b, p2);
        hl.fontify(b, 4);
        check(hl.styleAt(b, b.lineStartOfLine(3) + 1) == cmt, L"jit-lock: re-opening /* makes the next line comment again");
    }
    // 顔を変えると付け直される（同じ見た目の顔は番号で比べる）
    {
        Value spec = Value::obj();
        spec.set(L"fg", Value::string(L"#ff0000"));
        spec.set(L"bold", Value::boolean(true));
        faces.setFromValue(L"keyword", spec);
        hl.fontify(b, 4);
        nem::FaceStyle fs = faces.styles().style(hl.styleAt(b, b.lineStartOfLine(5) + 2));
        check(fs.fg.kind == nem::Color::Kind::Rgb && fs.fg.r == 0xff && fs.bold, L"faces: setFace is reflected after re-fontify");
    }
    // 規則の無いモード
    {
        nem::Buffer plain;
        plain.setText(L"int x;");
        check(hl.fontify(plain, 0) == 0 && hl.styleAt(plain, 0) == 0, L"jit-lock: no rules -> no styles");
    }
    // 行数が多くても見える範囲だけ（先頭 60 行）
    {
        nem::Buffer big;
        big.majorMode = L"c-mode";
        std::wstring t;
        for (int i = 0; i < 10000; ++i) t += L"int f" + std::to_wstring(i) + L"(void) { return 0; } // x\n";
        big.setText(t);
        check(hl.fontify(big, 59) == 60, L"jit-lock: 10000-line buffer colors only the 60 visible lines");
    }

    // 定義時の誤り（文言は仕様と同じ）
    {
        Value bad = Value::obj();
        Value p = Value::obj();
        p.set(L"match", Value::string(L"("));
        p.set(L"face", Value::string(L"keyword"));
        bad.set(L"patterns", Value::array({p}));
        check(errorOf(bad) == L"正規表現が読めません: (", L"highlight: bad regex rejected at definition with the spec text");

        Value noMatch = Value::obj();
        Value q = Value::obj();
        q.set(L"face", Value::string(L"keyword"));
        noMatch.set(L"patterns", Value::array({q}));
        check(errorOf(noMatch) == L"patterns の各項目には match が要ります", L"highlight: pattern without match rejected");

        Value noFace = Value::obj();
        Value r = Value::obj();
        r.set(L"match", Value::string(L"a"));
        noFace.set(L"patterns", Value::array({r}));
        check(errorOf(noFace) == L"patterns の各項目には face か faces が要ります: a", L"highlight: pattern without face rejected");

        Value badBlock = Value::obj();
        badBlock.set(L"blockComment", strList({L"/*"}));
        check(errorOf(badBlock) == L"blockComment は [開き, 閉じ] の 2 つ", L"highlight: blockComment needs two strings");

        Value badCb = Value::obj();
        Value cb = Value::obj();
        cb.set(L"begin", Value::string(L"^```"));
        badCb.set(L"codeBlock", cb);
        check(errorOf(badCb) == L"codeBlock には begin と end が要ります", L"highlight: codeBlock needs begin and end");
    }
    // faces（組ごとの顔）
    {
        Value d = Value::obj();
        Value p = Value::obj();
        p.set(L"match", Value::string(L"(a)(b)"));
        Value fm = Value::obj();
        fm.set(L"1", Value::string(L"keyword"));
        fm.set(L"2", Value::string(L"string"));
        p.set(L"faces", fm);
        d.set(L"patterns", Value::array({p}));
        const nem::SyntaxRules r = nem::SyntaxRules::fromValue(d);
        auto [ids, st] = hl.line(L"ab", 0, r);
        // 前の検査（setFromValue）で keyword の見た目を変えているので、先頭で取った kw は古い。取り直して比べる
        check(ids[0] == faces.id(L"keyword") && ids[1] == str, L"highlight: faces maps each group to its own face");
        (void)st;
        Value bad = Value::obj();
        Value p2 = Value::obj();
        p2.set(L"match", Value::string(L"a"));
        Value fm2 = Value::obj();
        fm2.set(L"x", Value::string(L"keyword"));
        p2.set(L"faces", fm2);
        bad.set(L"patterns", Value::array({p2}));
        check(errorOf(bad) == L"faces の鍵は組の番号: x", L"highlight: faces key must be a group number");
    }

    // codeBlock（Markdown の囲み。中は言語の規則で色付けし、背景に code-block を重ねる）
    {
        nem::Buffer m;
        m.majorMode = L"markdown-mode";
        m.setText(L"text\n```c\nint x;\n```\nafter\n");
        hl.fontify(m, 4);
        const StyleId fenceId = hl.styleAt(m, m.lineStartOfLine(2));
        const nem::FaceStyle fenceStyle = faces.styles().style(fenceId);
        check(fenceStyle.bg.kind == nem::Color::Kind::Named && fenceStyle.bg.name == L"code-bg", L"codeBlock: fence line has code-bg background");
        const nem::FaceStyle inner = faces.styles().style(hl.styleAt(m, m.lineStartOfLine(3)));
        check(inner.bg.kind == nem::Color::Kind::Named && inner.bg.name == L"code-bg" && inner.fg.kind == nem::Color::Kind::Indexed,
              L"codeBlock: code line keeps the type color on code-bg");
        check(hl.styleAt(m, m.lineStartOfLine(5)) == 0, L"codeBlock: line after the closing fence is plain");
        nem::Buffer open;
        open.majorMode = L"markdown-mode";
        open.setText(L"```c\nint x;\nmore\n");
        hl.fontify(open, 2);
        const nem::FaceStyle more = faces.styles().style(hl.styleAt(open, open.lineStartOfLine(3)));
        check(more.bg.kind == nem::Color::Kind::Named && more.bg.name == L"code-bg", L"codeBlock: unclosed fence continues to the end");
    }

    // nem.highlight(code, lang)
    {
        const std::wstring html = hl.highlightHTML(L"int x; /* a\nb */ int y;", L"c");
        check(html.find(L"<span class=\"f-comment\">b */</span>") != std::wstring::npos, L"highlightHTML: multi-line comment is f-comment");
        // type と builtin は同じ見た目（indexed 6）。見た目が同じ顔は名前の順で最初の物（nem.mac の Highlight.swift と同じ）なので f-builtin
        check(html.find(L"<span class=\"f-builtin\">int</span>") != std::wstring::npos, L"highlightHTML: type span (same look as builtin -> first by name)");
        check(hl.highlightHTML(L"a < b && c > d", L"nonesuch") == L"a &lt; b &amp;&amp; c &gt; d", L"highlightHTML: unknown language is escaped text only");
        check(hl.highlightHTML(L"x < 1", L"c").find(L"&lt;") != std::wstring::npos, L"highlightHTML: < is escaped inside a colored line");
    }

    // 顔の登録簿
    {
        nem::Faces f;
        check(f.has(L"keyword") && f.has(L"code-block") && f.names().size() == 31, L"faces: 31 built-in faces");
        Value bad = Value::obj();
        bad.set(L"fg", Value::integer(256));
        std::wstring msg;
        try { f.setFromValue(L"keyword", bad); } catch (const nem::NemError& e) { msg = e.message; }
        check(msg == L"setFace: fg は 0〜255 の整数・\"#rrggbb\"・\"@名前\" のどれか（256）", L"faces: out-of-range color rejected with the spec text");
        check(f.style(L"keyword") == nem::Faces::builtin().at(L"keyword"), L"faces: face unchanged after an error");
        Value named = Value::obj();
        named.set(L"fg", Value::string(L"@green"));
        f.setFromValue(L"keyword", named);
        check(f.style(L"keyword").fg.kind == nem::Color::Kind::Named, L"faces: @name is a named color");
        check(f.toCustomValue().object.count(L"keyword") == 1 && f.toCustomValue().object.size() == 1, L"faces: custom value holds only differences");
        Value digit = Value::obj();
        digit.set(L"fg", Value::string(L"5"));
        std::wstring m2;
        try { f.setFromValue(L"string", digit); } catch (const nem::NemError& e) { m2 = e.message; }
        check(!m2.empty(), L"faces: digit string rejected at setFace");
        Value custom = Value::obj();
        Value cs = Value::obj();
        cs.set(L"fg", Value::string(L"5"));
        custom.set(L"string", cs);
        check(f.loadCustomValue(custom).empty() && f.style(L"string").fg.kind == nem::Color::Kind::Indexed, L"faces: digit string accepted from custom.json");
    }

    // AI の組
    {
        nem::AIPresets ps;
        Value spec = Value::obj();
        spec.set(L"name", Value::string(L"review"));
        spec.set(L"tools", strList({L"buffer-lines", L"save-buffers-kill-terminal", L"no-such"}));
        spec.set(L"system", Value::string(L"You review."));
        ps.define(spec);
        check(ps.has(L"review") && ps.get(L"review").resolveSystem({L"C:\\w", L"b"}) == L"You review.", L"ai-preset: define and resolve a string system");

        Value fnSpec = Value::obj();
        fnSpec.set(L"name", Value::string(L"cwd"));
        fnSpec.set(L"tools", strList({L"insert"}));
        ps.define(fnSpec, [](const nem::AIPresetContext& c) -> std::optional<std::wstring> { return L"in " + c.cwd; });
        check(ps.get(L"cwd").resolveSystem({L"C:\\w", L"b"}) == L"in C:\\w", L"ai-preset: system function receives ctx.cwd");

        std::wstring e1;
        try { ps.define(Value::obj()); } catch (const nem::NemError& e) { e1 = e.message; }
        check(e1 == L"defineAIPreset: name と tools が要ります", L"ai-preset: name and tools are required");
        std::wstring e2;
        Value noSys = Value::obj();
        noSys.set(L"name", Value::string(L"x"));
        noSys.set(L"tools", strList({L"insert"}));
        try { ps.define(noSys); } catch (const nem::NemError& e) { e2 = e.message; }
        check(e2 == L"defineAIPreset: system は文字列か関数", L"ai-preset: system must be string or function");

        std::wstring e3;
        try { ps.get(L"zzz"); } catch (const nem::NemError& e) { e3 = e.message; }
        check(e3 == L"AI の組がありません: zzz（cwd・review）", L"ai-preset: unknown name lists the existing presets");

        const nem::AIPreset d = ps.get(L"");
        check(d.name == L"default" && d.tools.size() == 11, L"ai-preset: `default` falls back to the built-in preset");
        check(d.resolveSystem({L"C:\\w", L""}).find(L"Current directory: C:\\w.") != std::wstring::npos, L"ai-preset: fallback system mentions cwd");
        check(ps.get(L"", L"review").name == L"review", L"ai-preset: ai-preset option selects the preset");

        nem::AIPreset bad;
        bad.name = L"bad";
        bad.tools = {L"insert"};
        bad.systemFunction = [](const nem::AIPresetContext&) -> std::optional<std::wstring> { return std::nullopt; };
        ps.define(bad);
        std::wstring e4;
        try { ps.get(L"bad").resolveSystem({L"", L""}); } catch (const nem::NemError& e) { e4 = e.message; }
        check(e4 == L"bad: system は文字列を返す", L"ai-preset: system function must return a string at start time");

        const auto usable = nem::AIPresets::usableTools(ps.get(L"review").tools, [](const std::wstring& n) { return n == L"buffer-lines"; });
        check(usable.size() == 1 && usable[0] == L"buffer-lines", L"ai-preset: never-callable and unknown tools are dropped");
    }
}

} // namespace nemtest
