// FeaturesTests.cpp: 機能群（features.md）の検査。ProcessRunner（W-11）・compile のエラー行の解析・grep の書式（W-5）・
// Dired の一覧の書式（41 桁目・W-19）・describe-command の文法（commands.md §11.4）・customize の値の表記。
// 子プロセスは cmd.exe だけを使う（外部の道具に依存しない）。
#include "NemCore/Compile.h"
#include "NemCore/Customize.h"
#include "NemCore/Dired.h"
#include "NemCore/Grep.h"
#include "NemCore/Help.h"
#include "NemCore/ProcessRunner.h"
#include "NemCore/ShellCommand.h"

#include <optional>
#include <windows.h>

#include <chrono>
#include <string>
#include <vector>

namespace nemtest {

namespace {

bool startsWith(const std::wstring& s, const std::wstring& p) { return s.size() >= p.size() && s.compare(0, p.size(), p) == 0; }
bool contains(const std::wstring& s, const std::wstring& p) { return s.find(p) != std::wstring::npos; }

void testProcessRunner(void (*check)(bool, const wchar_t*)) {
    // W-11 の引用
    check(nem::cmdQuote(L"a \"b\" 100%") == L"\"a \\\"b\\\" 100%%\"", L"cmdQuote wraps in quotes and escapes \" and %");
    check(startsWith(nem::buildCmdLine(L"echo hi"), L"cmd.exe /d /s /c \""), L"buildCmdLine uses cmd.exe /d /s /c");

    // 出力の読み方: UTF-8 → CP932 → 置換
    auto u8 = nem::decodeProcessOutput("\xe3\x81\x82\r\n");
    check(u8.first == L"\u3042\n" && u8.second == L"utf-8", L"decodeProcessOutput: UTF-8 and CR LF -> LF");
    auto sj = nem::decodeProcessOutput("\x82\xa0\n");
    check(sj.first == L"\u3042\n" && sj.second == L"cp932", L"decodeProcessOutput: CP932 fallback");
    check(nem::stripAnsiColors(L"\x1b[31merror\x1b[0m: x") == L"error: x", L"stripAnsiColors removes ESC [ ... m");

    // 同期実行: echo hi -> hi
    nem::ProcessResult r = nem::runProcess(L"echo hi", L"", "", 10);
    check(r.error.empty() && r.status == 0 && !r.timedOut && r.output == L"hi\n", L"runProcess(echo hi) -> hi");

    // 終了コードが伝わる
    nem::ProcessResult e = nem::runProcess(L"exit 3", L"", "", 10);
    check(e.error.empty() && e.status == 3, L"runProcess(exit 3) -> status 3");

    // 標準入力が渡る
    nem::ProcessResult in = nem::runProcess(L"findstr x", L"", "x1\ny2\nx3\n", 10);
    check(in.status == 0 && contains(in.output, L"x1") && contains(in.output, L"x3") && !contains(in.output, L"y2"), L"runProcess passes stdin");

    // タイムアウトで止める（timedOut）
    // 孫（ping）が出力の端を握り続けても、時間切れで戻る（ジョブごと止める）
    const auto before = std::chrono::steady_clock::now();
    nem::ProcessResult t = nem::runProcess(L"ping -n 30 127.0.0.1 >nul", L"", "", 1);
    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - before).count();
    check(t.timedOut, L"runProcess sets timedOut");
    check(took < 8000, L"runProcess returns soon after the timeout even when a grandchild holds the pipe");

    // 非同期: 行ごとに届く
    nem::AsyncProcess ap;
    bool started = ap.start(L"echo one& echo two", L"");
    std::vector<std::wstring> lines;
    int status = -99;
    bool killed = true;
    if (started) ap.waitAndPump([&](const std::wstring& l) { lines.push_back(l); }, [&](int s, bool k) { status = s; killed = k; }, 10000);
    check(started && lines.size() == 2 && lines[0] == L"one" && lines[1] == L"two" && status == 0 && !killed, L"AsyncProcess delivers lines and exit");

    // kill は孫まで止める（M-x kill-compilation）
    {
        nem::AsyncProcess k;
        const bool ok = k.start(L"ping -n 30 127.0.0.1 >nul", L"");
        const auto from = std::chrono::steady_clock::now();
        bool wasKilled = false;
        if (ok) {
            Sleep(500);
            k.kill();
            k.waitAndPump([](const std::wstring&) {}, [&](int, bool kd) { wasKilled = kd; }, 10000);
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count();
        check(ok && wasKilled && ms < 8000, L"AsyncProcess::kill stops grandchildren too");
    }

    // 子の環境（TERM=dumb・NO_COLOR=1・CLICOLOR=0）
    nem::ProcessResult env = nem::runProcess(L"echo %TERM%/%NO_COLOR%/%CLICOLOR%", L"", "", 10);
    check(env.output == L"dumb/1/0\n", L"toolEnv sets TERM/NO_COLOR/CLICOLOR");
}

void testCompile(void (*check)(bool, const wchar_t*)) {
    auto a = nem::parseErrorLine(L"Sources/NemCore/Dired.swift:41:9: error: cannot find 'x'");
    check(a && a->file == L"Sources/NemCore/Dired.swift" && a->line == 41 && a->column == 9, L"parseErrorLine file:line:col");
    auto b = nem::parseErrorLine(L"src/main.c:12: warning: unused");
    check(b && b->file == L"src/main.c" && b->line == 12 && b->column == 1, L"parseErrorLine file:line (column defaults to 1)");
    auto c = nem::parseErrorLine(L"  --> src/lib.rs:7:3");
    check(c && c->file == L"src/lib.rs" && c->line == 7 && c->column == 3, L"parseErrorLine rustc --> prefix");
    // 見出し行は正規表現には一致する（features.md §2 の式そのまま）。除外は「ファイルが実在するときだけ」の規則で行う
    auto hdr = nem::parseErrorLine(L"Compilation started at 2026-11-30 03:00:00");
    check(!hdr || !nem::resolveErrorFile(L".", hdr->file), L"header line never resolves to an existing file (features.md §2)");
    check(!nem::parseErrorLine(L"make: *** [all] Error 1"), L"parseErrorLine ignores make summary");

    check(nem::markerMatches(L"*.xcodeproj", L"nem.xcodeproj"), L"markerMatches *.xcodeproj");
    check(!nem::markerMatches(L"*.xcodeproj", L"nem.xcodeproj.bak"), L"markerMatches rejects non-suffix");
    check(nem::markerMatches(L"Makefile", L"Makefile") && !nem::markerMatches(L"Makefile", L"makefile.txt"), L"markerMatches literal");

    std::wstring ts = nem::compileTimestamp();
    check(ts.size() == 19 && ts[4] == L'-' && ts[10] == L' ' && ts[13] == L':', L"compileTimestamp yyyy-MM-dd HH:mm:ss");

    // compile -> *compilation* の見出しと終わりの行（EditorHost は最小の口）
    nem::EditorHost host;
    std::wstring echoed;
    std::wstring compilationText;
    host.echo = [&](const std::wstring& s) { echoed = s; };
    host.currentDirectory = []() { return std::wstring(L"."); };
    host.setBufferText = [&](const std::wstring& name, const std::wstring& text, const std::wstring&) { if (name == L"*compilation*") compilationText = text; };
    host.appendToBuffer = [&](const std::wstring& name, const std::wstring& text) { if (name == L"*compilation*") compilationText += text; };
    nem::CompileEngine ce(host);
    nem::Value rv = ce.compile(L"echo built", L".");
    ce.waitAll(10000);
    check(contains(compilationText, L"-*- compilation; directory:") && contains(compilationText, L"Compilation started at "),
          L"compile writes header lines");
    check(contains(compilationText, L"built") && contains(compilationText, L"Compilation finished at "), L"compile writes output and finished line");
    check(rv.isObject() && rv.get(L"command") && rv.get(L"command")->isString() && rv.get(L"command")->s == L"echo built", L"compile returns {command, directory}");

    nem::CompileEngine idle(host);
    bool threw = false;
    try { idle.recompile(); } catch (const nem::NemError& err) { threw = err.message == L"まだ M-x compile を走らせていません"; }
    check(threw, L"recompile without compile -> error text");
    threw = false;
    try { idle.killCompilation(); } catch (const nem::NemError& err) { threw = err.message == L"No compilation is running"; }
    check(threw, L"kill-compilation idle -> No compilation is running");
}

void testGrep(void (*check)(bool, const wchar_t*)) {
    std::wstring def = nem::defaultGrepCommand();
    check(def == L"git grep -n" || def == L"findstr /s /n", L"defaultGrepCommand is git grep -n or findstr /s /n (W-5)");
    check(nem::gitAvailable() == (def == L"git grep -n"), L"defaultGrepCommand follows gitAvailable");

    std::wstring gl = nem::buildGrepCommandLine(L"git grep -n", L"a\"b");
    check(gl == L"git grep -n \"a\\\"b\" .", L"buildGrepCommandLine quotes pattern (git grep)");
    std::wstring fl = nem::buildGrepCommandLine(L"findstr /s /n", L"abc");
    check(fl == L"findstr /s /n \"abc\" *", L"buildGrepCommandLine uses * for findstr");

    check(nem::completeInteractiveGrepInput(L"git grep -n foo") == L"git grep -n foo .", L"completeInteractiveGrepInput appends ' .'");
    check(nem::completeInteractiveGrepInput(L"git grep -n foo .") == L"git grep -n foo .", L"completeInteractiveGrepInput keeps ' .'");
    check(nem::completeInteractiveGrepInput(L"git grep -n foo -- src") == L"git grep -n foo -- src", L"completeInteractiveGrepInput keeps ' -- '");

    check(nem::GrepEngine::formatResult({}, 100, false, 30) == L"（見つかりません）", L"formatResult empty");
    std::vector<std::wstring> three = {L"a.c:1:x", L"b.c:2:x", L"c.c:3:x"};
    check(nem::GrepEngine::formatResult(three, 100, false, 30) == L"a.c:1:x\nb.c:2:x\nc.c:3:x\n（3 件）", L"formatResult lists all with count");
    check(nem::GrepEngine::formatResult(three, 2, false, 30) == L"a.c:1:x\nb.c:2:x\n…ほか 1 件\n（3 件）", L"formatResult honors limit");
    std::wstring to = nem::GrepEngine::formatResult(three, 100, true, 30);
    check(contains(to, L"（時間切れ: 30 秒で止めました"), L"formatResult timeout suffix");
}

void testDired(void (*check)(bool, const wchar_t*)) {
    nem::DiredEntry f;
    f.name = L"main.cpp";
    f.size = 1234;
    f.modifiedUnix = 0;
    std::wstring line = nem::formatDiredLine(f);
    check(line.size() > static_cast<size_t>(nem::kDiredNameColumn) && line.substr(static_cast<size_t>(nem::kDiredNameColumn)) == L"main.cpp",
          L"formatDiredLine puts name at column 41");
    check(line.size() >= 2 && line[0] == L' ' && line[2] == L'-' && line.substr(3, 9) == L"rwxrwxrwx", L"formatDiredLine file: -rwxrwxrwx (W-19)");

    nem::DiredEntry ro = f;
    ro.readOnly = true;
    ro.flagged = true;
    std::wstring rl = nem::formatDiredLine(ro);
    check(rl[0] == L'D' && rl.substr(3, 9) == L"r-xr-xr-x", L"formatDiredLine read-only: D flag and r-xr-xr-x (W-19)");

    nem::DiredEntry d;
    d.name = L"src";
    d.dir = true;
    std::wstring dl = nem::formatDiredLine(d);
    check(dl[2] == L'd' && dl.substr(static_cast<size_t>(nem::kDiredNameColumn)) == L"src/", L"formatDiredLine dir: d and trailing /");

    check(nem::formatDiredSize(512) == L"512" && nem::formatDiredSize(2048) == L"2.0K" && nem::formatDiredSize(1536ull * 1024) == L"1.5M",
          L"formatDiredSize");
    check(nem::formatIso8601Utc(0) == L"1970-01-01T00:00:00Z", L"formatIso8601Utc epoch");
    check(nem::formatDiredTime(0).size() == 16, L"formatDiredTime yyyy-MM-dd HH:mm");

    check(nem::naturalCompare(L"file2", L"file10") < 0, L"naturalCompare numeric order (W-19)");
    check(nem::naturalCompare(L"ABC", L"abc") == 0, L"naturalCompare case-insensitive (W-19)");

    std::vector<nem::DiredEntry> es;
    nem::DiredEntry up; up.name = L".."; up.dir = true;
    nem::DiredEntry z; z.name = L"z.txt"; z.modifiedUnix = 100;
    nem::DiredEntry a; a.name = L"a.txt"; a.modifiedUnix = 200;
    es.push_back(z); es.push_back(a); es.push_back(up);
    nem::sortDiredEntries(es, false);
    check(es[0].name == L".." && es[1].name == L"a.txt" && es[2].name == L"z.txt", L"sortDiredEntries by name, .. first");
    nem::sortDiredEntries(es, true);
    check(es[0].name == L".." && es[1].name == L"a.txt" && es[2].name == L"z.txt", L"sortDiredEntries by date (newest first), .. first");

    std::wstring hdr = nem::formatDiredHeader(L"C:\\work\\x");
    check(startsWith(hdr, L"  ") && hdr.back() == L':', L"formatDiredHeader two spaces and colon");

    // 実在するディレクトリを読む（. は含まず .. を含む）
    std::vector<nem::DiredEntry> real = nem::readDirectory(L".");
    bool hasUp = false, hasDot = false;
    for (const auto& e : real) { if (e.name == L"..") hasUp = true; if (e.name == L".") hasDot = true; }
    check(hasUp && !hasDot, L"readDirectory includes .. and not .");

    nem::EditorHost host;
    nem::DiredEngine de(host);
    bool threw = false;
    try { de.dired(L"C:\\no-such-dir-nem-selftest"); } catch (const nem::NemError& err) { threw = startsWith(err.message, L"ディレクトリではありません: "); }
    check(threw, L"dired on missing dir -> error text");
}

void testHelp(void (*check)(bool, const wchar_t*)) {
    nem::CommandDecl d;
    d.name = L"forward-char";
    d.doc = L"ポイントを右へ。";
    d.params.push_back(nem::Param::count());
    d.returns = L"null";
    std::wstring t = nem::describeCommandText(d, std::wstring(L"C-f"));
    check(startsWith(t, L"forward-char\n\nポイントを右へ。\n"), L"describeCommandText name and doc");
    check(contains(t, L"\nキー: C-f\n"), L"describeCommandText キー:");
    check(contains(t, L"\n引数:\n  count (integer, 省略可 既定 1) — "), L"describeCommandText 引数: with default");
    check(contains(t, L"\n戻り値: null\n"), L"describeCommandText 戻り値:");
    check(contains(t, L"\nマクロに記録: する\n"), L"describeCommandText マクロに記録:");
    check(contains(t, L"\nツール定義:\n{\"description\":"), L"describeCommandText ツール定義: canonical JSON");
    check(t.back() == L'\n', L"describeCommandText ends with one newline");

    nem::Value schema = nem::toolSchema(d);
    std::wstring js = schema.jsonString();
    check(contains(js, L"\"required\":[]"), L"toolSchema required always present");
    check(contains(js, L"\"name\":\"forward-char\"") && contains(js, L"\"type\":\"object\""), L"toolSchema name and object type");

    nem::CommandDecl u;
    u.name = L"frob";
    u.doc = L"x";
    u.implemented = false;
    u.recordable = false;
    std::wstring ut = nem::describeCommandText(u, std::nullopt);
    check(startsWith(ut, L"frob（未実装）\n") && !contains(ut, L"キー:") && !contains(ut, L"引数:") && contains(ut, L"マクロに記録: しない"),
          L"describeCommandText unimplemented, no key, no params");

    check(!nem::regexHasUppercase(L"forward"), L"regexHasUppercase lower only");
    check(nem::regexHasUppercase(L"Forward"), L"regexHasUppercase upper");
    check(!nem::regexHasUppercase(L"\\S+\\d"), L"regexHasUppercase ignores escapes");
    check(!nem::regexHasUppercase(L"\\p{Lu}"), L"regexHasUppercase ignores \\p{...}");

    nem::EditorHost host;
    nem::HelpEngine he(host);
    he.declareCommand(d);
    bool threw = false;
    try { he.describeCommand(L"no-such", false); } catch (const nem::NemError& err) { threw = err.message == L"no-such は定義されていません"; }
    check(threw, L"describe-command unknown -> error text");
    nem::Value ap = he.aproposCommand(L"forward");
    check(ap.isList() && ap.list.size() == 1 && ap.list[0].s == L"forward-char", L"apropos-command finds by name");
}

void testCustomize(void (*check)(bool, const wchar_t*)) {
    check(nem::customizeValueText(nem::Value::integer(4)) == L"4", L"customizeValueText integer");
    check(nem::customizeValueText(nem::Value::boolean(true)) == L"t" && nem::customizeValueText(nem::Value::boolean(false)) == L"nil", L"customizeValueText boolean");
    check(nem::customizeValueText(nem::Value::string(L"a")) == L"\"a\"", L"customizeValueText string quoted");
    check(nem::parseOptionInput(L"integer", L"42").i == 42, L"parseOptionInput integer");
    check(nem::parseOptionInput(L"boolean", L"yes").b && !nem::parseOptionInput(L"boolean", L"nil").b, L"parseOptionInput boolean");
    bool threw = false;
    try { nem::parseOptionInput(L"integer", L"abc"); } catch (const nem::NemError&) { threw = true; }
    check(threw, L"parseOptionInput rejects bad integer");
    check(nem::displayWidth(L"abあ") == 4, L"displayWidth fullwidth = 2");
    check(nem::customizeStatusText(nem::CustomizeStatus::Default) == L"[既定]" && nem::customizeStatusText(nem::CustomizeStatus::Saved) == L"[保存済み]" &&
          nem::customizeStatusText(nem::CustomizeStatus::Modified) == L"[変更（未保存）]", L"customizeStatusText");

    nem::FaceSpec fs = nem::FaceSpec::parse(L"fg=#ff0000 bg=12 bold underline");
    check(fs.fg && *fs.fg == L"#ff0000" && fs.bg && *fs.bg == L"12" && fs.bold && fs.underline && !fs.italic, L"FaceSpec::parse");
    check(nem::FaceSpec::parse(fs.text()) == fs, L"FaceSpec text/parse round trip");
    check(nem::FaceSpec::parse(L"default").text() == L"default", L"FaceSpec default");
}

void testShellCommand(void (*check)(bool, const wchar_t*)) {
    nem::EditorHost host;
    std::wstring echoed;
    std::wstring inserted;
    host.echo = [&](const std::wstring& s) { echoed = s; };
    host.currentDirectory = []() { return std::wstring(L"."); };
    host.insertAtPointMarkEnd = [&](const std::wstring& s) { inserted += s; };
    host.getOption = [](const std::wstring&) -> std::optional<nem::Value> { return std::nullopt; };

    nem::Value r = nem::shellCommand(host, L"echo hi", false);
    check(r.isObject() && r.get(L"output") && r.get(L"output")->s == L"hi\n" && r.get(L"status") && r.get(L"status")->i == 0, L"shell-command echo hi -> {status 0, output hi}");
    check(echoed == L"hi", L"shell-command short output goes to echo (1 line)");

    nem::shellCommand(host, L"echo ins", true);
    check(inserted == L"ins\n", L"shell-command insert=true inserts at point");

    nem::shellCommand(host, L"exit 2", false);
    check(echoed == L"(Shell command failed with code 2) and no output", L"shell-command failure with no output echo (features.md)");

    nem::shellCommand(host, L"cd .", false);
    check(echoed == L"(Shell command succeeded with no output)", L"shell-command no output echo");

    bool threw = false;
    try { nem::shellCommand(host, L"", false); } catch (const nem::NemError& err) { threw = err.message == L"コマンドが空です"; }
    check(threw, L"shell-command empty -> コマンドが空です");
}

} // namespace

void runFeaturesTests(void (*check)(bool, const wchar_t*)) {
    testProcessRunner(check);
    testShellCommand(check);
    testCompile(check);
    testGrep(check);
    testDired(check);
    testCustomize(check);
    testHelp(check);
}

} // namespace nemtest
