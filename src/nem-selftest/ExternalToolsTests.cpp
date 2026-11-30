// ExternalToolsTests.cpp: 外部ツールの状態の画面（W-28）と、依存が足りないときの失敗の表示の検査。
//   この PC の git・ollama・環境変数の鍵・%TEMP% より上の .git に依らないように、PATH・GIT_CEILING_DIRECTORIES・HTTP を差し替える。
//   資格情報マネージャーは書かない（読むのは検査用の、誰も書かない前置きだけ）。
#include "NemAssist/Agent.h"
#include "NemAssist/ExternalAI.h"
#include "NemCore/Editor.h"
#include "NemCore/ExternalPrograms.h"
#include "NemCore/ProcessRunner.h"

#ifdef NEM_HAVE_WEBVIEW2
#include "NemScript/RuntimeStatus.h"
#endif

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace nemtest {

namespace {

using Check = void (*)(bool, const wchar_t*);
using nem::ToolState;
using nem::Value;
namespace fs = std::filesystem;

bool has(const std::wstring& s, const std::wstring& sub) { return s.find(sub) != std::wstring::npos; }

std::wstring envOf(const wchar_t* name, bool* present) {
    const DWORD need = GetEnvironmentVariableW(name, nullptr, 0);
    if (present) *present = need != 0;
    if (!need) return L"";
    std::wstring v(need, L'\0');
    v.resize(GetEnvironmentVariableW(name, v.data(), need));
    return v;
}

// 環境変数を一時的に変え、抜けるときに戻す。
struct EnvGuard {
    std::wstring name, old;
    bool had = false;
    EnvGuard(const wchar_t* n, const std::optional<std::wstring>& value) : name(n) {
        old = envOf(n, &had);
        SetEnvironmentVariableW(n, value ? value->c_str() : nullptr);
    }
    ~EnvGuard() { SetEnvironmentVariableW(name.c_str(), had ? old.c_str() : nullptr); }
};

// 自分の一時フォルダ: plain（git の外）・repo（.git のフォルダ）・tree（.git がファイル＝worktree）・bin（偽の道具）。
struct Sandbox {
    fs::path root;
    Sandbox() {
        root = fs::temp_directory_path() / (L"nem-ext-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        for (const wchar_t* d : {L"plain\\sub", L"repo\\.git", L"repo\\src", L"tree", L"bin"}) fs::create_directories(root / d);
        write(L"tree\\.git", "gitdir: elsewhere\n");
        write(L"plain\\sub\\a.txt", "one\nneedle here\n");
    }
    ~Sandbox() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    std::wstring path(const wchar_t* rel) const { return (root / rel).wstring(); }
    void write(const wchar_t* rel, const std::string& text) const {
        std::ofstream f(root / rel, std::ios::binary);
        f << text;
    }
};

std::wstring bufferTextOf(nem::Editor& ed, const wchar_t* name) {
    nem::Buffer* b = ed.findBuffer(name);
    return b ? b->text() : std::wstring();
}

// 行の本文（label: value を改行でつなぐ）。
std::wstring rowText(nem::Editor& ed, const wchar_t* id) {
    const nem::ToolEntry* e = ed.externalTools->find(id);
    std::wstring out;
    if (!e) return out;
    for (const nem::ToolLine& l : e->report.lines) out += l.label + L": " + l.value + L"\n";
    for (const std::wstring& f : e->report.fixes) out += L"直し方: " + f + L"\n";
    return out;
}

ToolState rowState(nem::Editor& ed, const wchar_t* id) {
    const nem::ToolEntry* e = ed.externalTools->find(id);
    return e ? e->report.state : ToolState::Unchecked;
}

std::wstring lineAtPointOf(nem::Buffer& b) {
    const std::wstring t = b.text();
    const long long line = b.lineOf(b.point());
    size_t start = 0;
    for (long long l = 1; l < line; ++l) start = t.find(L'\n', start) + 1;
    return t.substr(start, t.find(L'\n', start) - start);
}

bool gotoLineContaining(nem::Editor& ed, const std::wstring& needle) {
    nem::Buffer& b = ed.currentBuffer();
    const std::wstring t = b.text();
    const size_t at = t.find(needle);
    if (at == std::wstring::npos) return false;
    long long line = 1;
    for (size_t i = 0; i < at; ++i) if (t[i] == L'\n') ++line;
    b.setPoint(b.lineStartOfLine(line) + 2);
    ed.syncPointToWindow();
    return true;
}

Value args(const wchar_t* key, const std::wstring& v) {
    Value a = Value::obj();
    a.set(key, Value::string(v));
    return a;
}

std::wstring callError(nem::Editor& ed, const wchar_t* name, const Value& a) {
    try { ed.registry.call(name, a); }
    catch (const nem::NemError& e) { return e.message; }
    return L"";
}

// ---- 画面の骨格: *Customize* の 3 行目 → 状態の画面。行の並びと、設定の行の RET、g ----
void testToolsView(Check check) {
    nem::Editor ed;
    const std::vector<std::wstring> ids = {L"grep", L"shell", L"terminal", L"compile", L"webview2", L"llm", L"ollama", L"llm-keys", L"remote"};
    bool order = ed.externalTools->entries().size() == ids.size();
    for (size_t i = 0; order && i < ids.size(); ++i) order = ed.externalTools->entries()[i].id == ids[i];
    check(order, L"external-tools: 9 rows are declared in screen order");

    ed.registry.call(L"customize");
    check(gotoLineContaining(ed, L"customize-external-tools") && ed.currentBuffer().lineOf(ed.currentBuffer().point()) == 3,
          L"external-tools: line 3 of *Customize* is the link to the status view");
    ed.feedKeys(L"RET");
    check(ed.currentBuffer().name() == L"*Customize External Tools*" && ed.currentBuffer().majorMode == L"customize-mode",
          L"external-tools: RET on the link opens *Customize External Tools* (customize-mode)");
    const std::wstring text = ed.currentBuffer().text();
    size_t at = 0;
    bool all = true;
    for (const nem::ToolEntry& e : ed.externalTools->entries()) {
        at = text.find(L"\u25A0 " + e.title, at);
        if (at == std::wstring::npos) { all = false; break; }
    }
    check(all, L"external-tools: every row has a heading, in order");
    check(has(text, L"[未確認]") && rowState(ed, L"webview2") == ToolState::Unchecked,
          L"external-tools: a row without a probe says [未確認]");
    check(has(lineAtPointOf(ed.currentBuffer()), L"\u25A0 grep"), L"external-tools: point starts on the first row");
    ed.feedKeys(L"n");
    check(has(lineAtPointOf(ed.currentBuffer()), L"設定 grep-command: "), L"external-tools: n stops on the setting line");
    ed.feedKeys(L"p");
    ed.feedKeys(L"RET");
    check(ed.currentMessage() == L"設定の行で使います", L"external-tools: RET on a heading -> 設定の行で使います");
    ed.feedKeys(L"n");
    ed.feedKeys(L"r");
    check(has(ed.currentMessage(), L"RET を押すと項目の画面"), L"external-tools: r does not reset from the status view");

    // 設定項目を変えると、開いている状態の画面も作り直る（RET で項目の画面へ）
    ed.feedKeys(L"RET");
    check(ed.currentBuffer().name() == L"*Customize Option: grep-command*", L"external-tools: RET on a setting line opens customize-option");
    ed.options.setOption(L"grep-command", Value::string(L"nem-no-such-grep -n"), false, nullptr);
    ed.registry.call(L"customize-refresh");
    check(rowState(ed, L"grep") == ToolState::Missing && has(bufferTextOf(ed, L"*Customize External Tools*"), L"nem-no-such-grep が見つかりません"),
          L"external-tools: changing an option re-evaluates the open status view");
    ed.options.resetGlobal(L"grep-command");

    // g は調べ直す
    ed.registry.call(L"customize-external-tools");
    ed.options.setOption(L"shell-command-timeout", Value::integer(7), false, nullptr);
    ed.feedKeys(L"g");
    check(has(bufferTextOf(ed, L"*Customize External Tools*"), L"設定 shell-command-timeout: 7（利用者の値）"), L"external-tools: g re-checks");
    ed.feedKeys(L"q");
    check(ed.currentBuffer().name() != L"*Customize External Tools*", L"external-tools: q leaves the view");
}

// ---- 折り返し: 直し方が右で切れない。字は落ちない ----
void testWrap(Check check) {
    const std::wstring text = L"    直し方: make は Windows に入っていない。M-x compile の問いで使うコマンドを打つ（次からこの場所の既定になる）か、make を入れる "
                              L"S:\\very\\long\\directory\\name\\that\\goes\\on\\and\\on\\until\\the\\line\\is\\far\\too\\wide\\for\\a\\window\\x.exe";
    const std::vector<std::wstring> rows = nem::wrapColumns(text, 40, L"        ");
    bool fits = rows.size() > 3;
    std::wstring joined;
    for (size_t i = 0; i < rows.size(); ++i) {
        fits = fits && nem::displayWidth(rows[i]) <= 40;
        joined += i ? rows[i].substr(8) : rows[i];
    }
    auto noSpaces = [](std::wstring s) {
        std::wstring out;
        for (wchar_t c : s) if (c != L' ') out += c;
        return out;
    };
    check(fits && noSpaces(joined) == noSpaces(text), L"external-tools: long lines wrap within the width without losing characters");

    nem::Editor ed;
    ed.externalTools->setProbe(L"webview2", [](const nem::ToolContext&) {
        nem::ToolReport r;
        r.addOption(L"grep-command", std::wstring(150, L'x'));
        r.fixes.push_back(std::wstring(120, L'直'));
        return r;
    });
    ed.registry.call(L"customize-external-tools");
    bool narrow = true;
    const std::wstring screen = ed.currentBuffer().text();
    size_t start = 0;
    for (size_t i = 0; i <= screen.size(); ++i) {
        if (i == screen.size() || screen[i] == L'\n') {
            narrow = narrow && nem::displayWidth(screen.substr(start, i - start)) <= nem::kToolsWrapColumns;
            start = i + 1;
        }
    }
    check(narrow, L"external-tools: no line of the status view is wider than the wrap width");
    gotoLineContaining(ed, L"        xxxx");
    ed.feedKeys(L"RET");
    check(ed.currentBuffer().name() == L"*Customize Option: grep-command*", L"external-tools: RET on a continuation line opens that setting");
}

// ---- W-5: コアの既定のままなら、git の管理下は git grep -n、外は --no-index、git が無ければ findstr。利用者の値は変えない ----
void testGrepChoice(Check check) {
    const Sandbox box;
    const EnvGuard ceiling(L"GIT_CEILING_DIRECTORIES", box.root.wstring());
    const EnvGuard gitDir(L"GIT_DIR", std::nullopt);
    box.write(L"bin\\git.cmd", "@exit /b 1\r\n"); // 見つかることだけを見る（版の確認は .cmd を起こさない）
    {
        const EnvGuard path(L"PATH", box.path(L"bin"));
        nem::Editor ed;
        using S = nem::GrepCommandSource;
        auto pick = [&](const wchar_t* rel) { return ed.grep->chooseGrepCommand(box.path(rel)); };
        check(pick(L"repo\\src").command == L"git grep -n" && pick(L"repo\\src").source == S::AutoGit,
              L"grep W-5: inside a git work tree -> git grep -n");
        check(pick(L"tree").command == L"git grep -n", L"grep W-5: a .git file (worktree) counts as inside");
        check(pick(L"plain\\sub").command == L"git grep --no-index -n" && pick(L"plain\\sub").source == S::AutoOutsideGit,
              L"grep W-5: outside git -> git grep --no-index -n");
        check(nem::buildGrepCommandLine(pick(L"plain\\sub").command, L"beta only") == L"git grep --no-index -n \"beta only\" ." &&
                  nem::completeInteractiveGrepInput(L"git grep --no-index -n x") == L"git grep --no-index -n x .",
              L"grep W-5: --no-index keeps a pattern with spaces as one pattern and searches '.'");
        ed.currentBuffer().setDefaultDirectory(box.path(L"plain"));
        std::wstring initial;
        ed.askString = [&](const std::wstring&, const std::wstring&, nem::AskStringHook::Done, const nem::AskOptions& o) { initial = o.initial; };
        ed.registry.run(L"grep");
        check(initial == L"git grep --no-index -n ", L"grep W-5: M-x grep outside git asks with --no-index as the initial input");
        ed.options.setOption(L"grep-command", Value::string(L"git grep -n"), false, nullptr);
        check(pick(L"plain\\sub").command == L"git grep -n" && pick(L"plain\\sub").source == S::UserValue,
              L"grep W-5: a user value is never replaced");
        ed.currentBuffer().setDefaultDirectory(box.path(L"plain"));
        ed.externalTools->refresh(box.path(L"plain"));
        check(rowState(ed, L"grep") == ToolState::Partial && has(rowText(ed, L"grep"), L"git の管理外なので git grep は失敗する"),
              L"external-tools: user's git grep outside git -> 一部使えない with the fix");
        ed.options.resetGlobal(L"grep-command");
        // 同梱の grep.js と同じく、宣言の既定値を置き換える
        nem::OptionDecl d = *ed.options.find(L"grep-command");
        d.def = Value::string(L"C:/nem-tools/rg.exe -n -e");
        ed.options.define(d);
        check(pick(L"repo\\src").command == L"C:/nem-tools/rg.exe -n -e" && pick(L"repo\\src").source == S::ReplacedDefault,
              L"grep W-5: a replaced default (grep.js) is kept");
    }
    {
        const EnvGuard path(L"PATH", box.path(L"plain"));
        nem::Editor ed;
        check(ed.grep->chooseGrepCommand(box.path(L"repo")).source == nem::GrepCommandSource::AutoNoGit &&
                  ed.grep->chooseGrepCommand(box.path(L"repo")).command == L"findstr /s /n",
              L"grep W-5: no git on PATH -> findstr /s /n");
    }
    // 実物の findstr（この検査の PATH は System32 だけで git が無い）: pattern を渡す grep が結果を返す
    {
        nem::Editor ed;
        Value a = args(L"pattern", L"needle");
        a.set(L"directory", Value::string(box.path(L"plain")));
        std::wstring result;
        try { result = ed.registry.call(L"grep", a).s; }
        catch (const nem::NemError& e) { result = L"ERROR " + e.message; }
        check(has(result, L"sub\\a.txt:2:needle here") && has(result, L"（1 件）"), L"grep W-5: without git, findstr really finds an ASCII match");
        ed.externalTools->refresh(box.path(L"plain"));
        check(rowState(ed, L"grep") == ToolState::Partial && has(rowText(ed, L"grep"), L"findstr は UTF-8 の日本語を見つけられず") &&
                  has(rowText(ed, L"grep"), L"git-scm.com"),
              L"external-tools: when only findstr is left, the row says its limits and how to get git");
    }
}

// ---- 起こせないファイル（空・壊れた・別の CPU・途中で切れた exe）は、起こさずに行に出す ----
//   cmd 経由で起こすと Windows のダイアログが画面に出る（2026-11-30 の事故）。起こす予定が無いこと（deferred が無い）を
//   確かめた物にだけ runProgram を呼ぶ。
std::string fileHead(const std::wstring& path, size_t bytes) {
    std::ifstream f(std::filesystem::path(path), std::ios::binary);
    std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return all.substr(0, bytes);
}

std::wstring systemDirectory() {
    wchar_t dir[MAX_PATH] = {};
    GetSystemDirectoryW(dir, MAX_PATH);
    return dir;
}

void testBrokenPrograms(Check check) {
    const Sandbox box;
    const EnvGuard ceiling(L"GIT_CEILING_DIRECTORIES", box.root.wstring());
    const EnvGuard gitDir(L"GIT_DIR", std::nullopt);
    const std::wstring findstr = systemDirectory() + L"\\findstr.exe";
    std::string real = fileHead(findstr, static_cast<size_t>(-1));
    check(real.size() > 4096 && nem::executableProblem(findstr).empty() && nem::runnableProgram(findstr),
          L"broken exe: a real system exe passes the header check");
    // ARM64 の形に見せる: 本物の頭の machine だけを書き換える
    std::string arm = real;
    const unsigned pe = static_cast<unsigned char>(arm[0x3c]) | (static_cast<unsigned char>(arm[0x3d]) << 8);
    arm[pe + 4] = static_cast<char>(0x64);
    arm[pe + 5] = static_cast<char>(0xAA);
    struct Case {
        const wchar_t* file;
        std::string bytes;
        const wchar_t* why;
    };
    const std::vector<Case> cases = {
        {L"bin\\git.exe", std::string(), L"中身が空"},
        {L"bin\\make.exe", std::string("not an executable at all, just text that is longer than a DOS header ........"), L"MZ で始まらない"},
        {L"bin\\cargo.exe", std::string("MZ") + std::string(126, '\0'), L"PE の頭が無い"},
        {L"bin\\cmake.exe", arm, L"ARM64"},
        {L"bin\\rg.exe", real.substr(0, 2048), L"壊れている"},
    };
    std::vector<std::wstring> paths;
    for (const Case& c : cases) {
        box.write(c.file, c.bytes);
        const std::wstring path = box.path(c.file);
        const nem::ToolLine line = nem::programLine(L"道具", path);
        const bool safe = line.unusable && !line.deferred && !nem::runnableProgram(path) && has(line.value, L"壊れている／この PC で動かない") &&
                          has(line.value, c.why);
        check(safe, (std::wstring(L"broken exe: ") + c.file + L" is reported on its line and no launch is planned (" + c.why + L")").c_str());
        if (!safe) return; // 起こす恐れがある物は先へ進めない
        const nem::ProcessResult r = nem::runProgram(path, L"--version", box.path(L"plain"), 5);
        check(r.error.rfind(L"起こさない: ", 0) == 0, (std::wstring(L"broken exe: runProgram refuses ") + c.file + L" before CreateProcess").c_str());
    }
    box.write(L"bin\\go.cmd", "@echo ran> \"%~dp0ran.txt\"\r\n");
    const nem::ToolLine batch = nem::programLine(L"道具", box.path(L"bin\\go.cmd"));
    const nem::ProcessResult batchRun = nem::runProgram(box.path(L"bin\\go.cmd"), L"--version", box.path(L"plain"), 5);
    check(!batch.deferred && !batch.unusable && batchRun.error == L"起こさない: .exe ではない" && !std::filesystem::exists(box.root / L"bin" / L"ran.txt"),
          L"broken exe: a .cmd is never run to ask its version");
    // 起こす側の検査は本物のシステムの exe で（直接起こして出力を受ける）
    const nem::ProcessResult help = nem::runProgram(findstr, L"/?", box.path(L"plain"), 10);
    check(help.error.empty() && !help.timedOut && !help.output.empty(), L"broken exe: runProgram runs a real exe without a shell");

    // 状態の画面: 壊れた git は使わず findstr を選び、各行は起こさずに書く
    const EnvGuard path(L"PATH", box.path(L"bin") + L";" + systemDirectory());
    nem::Editor ed;
    const nem::GrepChoice choice = ed.grep->chooseGrepCommand(box.path(L"repo"));
    check(choice.command == L"findstr /s /n" && choice.source == nem::GrepCommandSource::AutoNoGit,
          L"broken exe: a broken git.exe is not chosen by default (cmd would show a dialog)");
    ed.externalTools->refresh(box.path(L"plain"));
    check(ed.externalTools->pending() == 0 && has(rowText(ed, L"grep"), L"PATH の git は壊れているか") &&
              has(rowText(ed, L"grep"), L"中身が空") && has(rowText(ed, L"compile"), L"道具 make: " + box.path(L"bin\\make.exe") + L"（壊れている"),
          L"broken exe: the status view shows broken tools without launching them");
    check(rowState(ed, L"compile") == ToolState::Partial && has(rowText(ed, L"compile"), L"x64 版を入れ直す"),
          L"broken exe: a broken default build tool -> 一部使えない with the fix");
    ed.options.setOption(L"grep-command", Value::string(L"git grep -n"), false, nullptr);
    ed.externalTools->refresh(box.path(L"plain"));
    check(rowState(ed, L"grep") == ToolState::Missing, L"broken exe: a user grep-command that uses a broken exe -> 使えない");
}

// ---- 失敗の表示: 原因を言う ----
void testFailureMessages(Check check) {
    const Sandbox box;
    box.write(L"bin\\fatal.bat", "@echo fatal: not a git repository (or any of the parent directories): .git\r\n@exit /b 128\r\n");
    box.write(L"bin\\nomatch.bat", "@exit /b 1\r\n");
    nem::Editor ed;
    ed.currentBuffer().setDefaultDirectory(box.path(L"plain"));
    auto runGrep = [&](const std::wstring& command) {
        Value a = args(L"command", command);
        a.set(L"directory", Value::string(box.path(L"plain")));
        ed.registry.call(L"grep", a);
        ed.compile->waitAll(20000);
        return ed.currentMessage();
    };

    std::wstring echo = runGrep(L"\"" + box.path(L"bin\\fatal.bat") + L"\" needle .");
    check(has(echo, L"Grep: 失敗しました（終了コード 128）") && has(echo, L"git の管理外") && has(echo, L"customize-external-tools") &&
              !has(echo, L"Grep: 見つかりません"),
          L"failure: grep exit 128 names the cause instead of 'Grep: 見つかりません'");
    check(has(bufferTextOf(ed, L"*grep*"), L"Grep exited abnormally with code 128"), L"failure: *grep* says exited abnormally");

    echo = runGrep(L"nem-no-such-grep needle .");
    check(has(echo, L"終了コード 1") && has(echo, L"nem-no-such-grep が見つかりません"), L"failure: a missing grep program is not '0 件'");
    check(has(bufferTextOf(ed, L"*grep*"), L"Grep exited abnormally with code 1"), L"failure: *grep* does not say 'no matches' for a missing program");

    echo = runGrep(L"\"" + box.path(L"bin\\nomatch.bat") + L"\" needle .");
    check(echo == L"Grep: 見つかりません", L"failure: exit 1 of an existing program is still 'Grep: 見つかりません'");

    ed.options.setOption(L"grep-command", Value::string(L"nem-no-such-grep -n"), false, nullptr);
    std::wstring error = callError(ed, L"grep", args(L"pattern", L"needle"));
    check(has(error, L"grep が失敗しました（終了コード 1）") && has(error, L"nem-no-such-grep が見つかりません"),
          L"failure: grep with a pattern throws the cause for a missing program");
    ed.options.setOption(L"grep-command", Value::string(L"\"" + box.path(L"bin\\fatal.bat") + L"\""), false, nullptr);
    error = callError(ed, L"grep", args(L"pattern", L"needle"));
    check(has(error, L"grep が失敗しました（終了コード 128）") && has(error, L"fatal: not a git repository"),
          L"failure: grep with a pattern keeps the head of the output on exit 128");
    ed.options.resetGlobal(L"grep-command");

    ed.registry.call(L"compile", args(L"command", L"nem-no-such-make all"));
    ed.compile->waitAll(20000);
    check(has(ed.currentMessage(), L"Compilation exited abnormally with code 1: nem-no-such-make が見つかりません"),
          L"failure: compile names the missing command");
    ed.registry.call(L"compile", args(L"command", L"exit /b 3"));
    ed.compile->waitAll(20000);
    check(ed.currentMessage() == L"Compilation exited abnormally with code 3", L"failure: compile of a builtin adds no cause");

    ed.registry.call(L"shell-command", args(L"command", L"nem-no-such-tool -x"));
    check(has(ed.currentMessage(), L"(Shell command failed with code 1) nem-no-such-tool が見つかりません"),
          L"failure: M-! names the missing command");
    ed.registry.call(L"shell-command", args(L"command", L"exit /b 2"));
    check(ed.currentMessage() == L"(Shell command failed with code 2) and no output", L"failure: M-! of a builtin keeps the shared wording");
    ed.currentBuffer().setText(L"abc\n");
    ed.currentBuffer().setPoint(0);
    ed.currentBuffer().setMark(3);
    ed.registry.call(L"shell-command-on-region", args(L"command", L"nem-no-such-filter"));
    check(has(ed.currentMessage(), L"nem-no-such-filter が見つかりません"), L"failure: M-| names the missing command");

    // 先頭の語の読み方
    check(nem::firstCommandWord(L"  \"C:\\a b\\x.exe\" -n") == L"C:\\a b\\x.exe" && nem::firstCommandWord(L"@rg>out") == L"rg",
          L"programs: first word of a command line (quotes, @, redirect)");
    check(!nem::missingProgram(L"dir/s", box.path(L"plain")) && !nem::missingProgram(L"%CC% -c x.c", box.path(L"plain")),
          L"programs: cmd builtins and %VAR% are never reported missing");
    box.write(L"plain\\gradlew.bat", "@exit /b 0\r\n");
    check(!nem::missingProgram(L"gradlew.bat build", box.path(L"plain")) && !nem::missingProgram(L"gradlew build", box.path(L"plain")),
          L"programs: a script in the run directory is found like cmd does");
}

// ---- compile・シェル・端末・外からの口の行 ----
void testCoreRows(Check check) {
    const Sandbox box;
    const EnvGuard ceiling(L"GIT_CEILING_DIRECTORIES", box.root.wstring());
    const EnvGuard path(L"PATH", box.path(L"bin"));
    nem::Editor ed;
    ed.externalTools->refresh(box.path(L"plain"));
    const std::wstring compile = rowText(ed, L"compile");
    check(rowState(ed, L"compile") == ToolState::Partial && has(compile, L"この場所の既定のコマンド: make（目印のファイルが無いので make）") &&
              has(compile, L"make が見つかりません") && has(compile, L"make は Windows に入っていない") && has(compile, L"道具 cmake: 見つかりません"),
          L"external-tools: compile row says make is missing and how to fix it");
    box.write(L"bin\\make.bat", "@exit /b 0\r\n");
    ed.externalTools->refresh(box.path(L"plain"));
    check(rowState(ed, L"compile") == ToolState::Ok && has(rowText(ed, L"compile"), box.path(L"bin\\make.bat")),
          L"external-tools: compile row shows where the tool was found");
    check(rowState(ed, L"shell") == ToolState::Ok && has(rowText(ed, L"shell"), L"cmd.exe") && has(rowText(ed, L"shell"), L"（版 "),
          L"external-tools: shell row shows cmd.exe with its version");
    check(rowState(ed, L"terminal") == ToolState::Ok && has(rowText(ed, L"terminal"), L"シェル: "), L"external-tools: terminal row shows the shell");
    const std::wstring remote = rowText(ed, L"remote");
    check(rowState(ed, L"remote") != ToolState::Ok && has(remote, L"開いていません") && has(remote, L"設定 remote-enabled") &&
              has(remote, L"設定 remote-allow-write"),
          L"external-tools: remote row shows the closed port and its options");
}

// ---- AI の行: 鍵の値はどこにも出さない。クラウドは呼ばない。接続はこの PC の ollama だけ ----
struct SeenRequests {
    std::mutex mu;
    std::vector<nem::assist::HttpRequest> all;
};

void testAiRows(Check check) {
    using namespace nem::assist;
    check(isLoopbackHost(L"localhost") && isLoopbackHost(L"127.0.0.1") && isLoopbackHost(L"127.1.2.3") && isLoopbackHost(L"::1") &&
              !isLoopbackHost(L"127.example.com") && !isLoopbackHost(L"192.168.0.2") && !isLoopbackHost(L"api.openai.com"),
          L"external-tools: only loopback hosts are probed");
    check(displayUrl(L"http://me:pw@host:1/api?key=abc") == L"http://***@host:1/api" && displayUrl(L"http://localhost:11434") == L"http://localhost:11434",
          L"external-tools: a shown URL drops user info and query");
    check(explainProviderError(Provider::Apple, L"x", L"") == L"Windows では使えません。M-x llm-select-provider で提供元を選んでください" &&
              has(explainProviderError(Provider::Ollama, L"通信できません: 接続できません", L"http://u:p@localhost:1"), L"http://***@localhost:1") &&
              explainProviderError(Provider::OpenAI, L"HTTP 401: bad", L"") == L"HTTP 401: bad",
          L"failure: provider errors say how to fix when nem knows");

    const Sandbox box;
    const EnvGuard anthropic(L"ANTHROPIC_API_KEY", std::wstring(L"sk-nemSECRETmarker-0001"));
    const EnvGuard openai(L"OPENAI_API_KEY", std::nullopt), gemini(L"GEMINI_API_KEY", std::nullopt), google(L"GOOGLE_API_KEY", std::nullopt),
        xai(L"XAI_API_KEY", std::nullopt), ollamaEnv(L"OLLAMA_HOST", std::nullopt);

    auto seen = std::make_shared<SeenRequests>();
    auto reply = std::make_shared<HttpResult>();
    nem::Editor ed;
    LLMSettings settings(box.path(L"llm.json"));
    Secrets secrets(L"app.nem.win.test/external-tools-none/"); // 誰も書かない前置き（読むだけ）
    Http http(immediateDispatcher());
    http.transport = [seen, reply](const HttpRequest& r) {
        std::lock_guard<std::mutex> g(seen->mu);
        seen->all.push_back(r);
        return *reply;
    };
    LLMClient llm(settings, secrets, http);
    Assistant assistant(ed, &ed.options, llm, AssistHost{});
    assistant.install();
    auto ok = [&](const char* body) {
        reply->ok = true;
        reply->response.status = 200;
        reply->response.body = body;
        reply->error.clear();
    };
    ok("{\"models\":[{\"name\":\"llama3:latest\"}]}");

    ed.registry.call(L"customize-external-tools");
    check(rowState(ed, L"llm") == ToolState::Missing && has(rowText(ed, L"llm"), L"提供元: apple") &&
              has(rowText(ed, L"llm"), L"M-x llm-select-provider"),
          L"external-tools: the default provider apple is 使えない with the fix");
    check(rowState(ed, L"llm-keys") == ToolState::Partial &&
              has(rowText(ed, L"llm-keys"), L"anthropic の API キー: 設定されている（環境変数 ANTHROPIC_API_KEY）") &&
              has(rowText(ed, L"llm-keys"), L"openai の API キー: 設定されていない"),
          L"external-tools: key rows show presence and place only");
    check(rowState(ed, L"ollama") == ToolState::Ok && has(rowText(ed, L"ollama"), L"つながる（http://localhost:11434・モデル 1 件）"),
          L"external-tools: a local ollama is probed");

    settings.setInMemory(L"llm.provider", L"anthropic");
    ed.feedKeys(L"g");
    std::wstring screen = bufferTextOf(ed, L"*Customize External Tools*");
    check(rowState(ed, L"llm") == ToolState::Ok && has(rowText(ed, L"llm"), L"接続: 確かめない（クラウドの API は呼ばない）"),
          L"external-tools: a cloud provider with a key is not called");
    check(!has(screen, L"nemSECRETmarker") && !has(ed.currentMessage(), L"nemSECRETmarker") && !has(rowText(ed, L"llm"), L"nemSECRETmarker") &&
              !has(rowText(ed, L"llm-keys"), L"nemSECRETmarker"),
          L"external-tools: the key value never appears on screen or in the echo");
    {
        std::lock_guard<std::mutex> g(seen->mu);
        bool onlyLocal = !seen->all.empty();
        for (const HttpRequest& r : seen->all)
            onlyLocal = onlyLocal && r.url == L"http://localhost:11434/api/tags" && r.method == L"GET" && r.body.empty() && r.headers.empty();
        check(onlyLocal, L"external-tools: the only requests are keyless GET /api/tags to this PC");
        seen->all.clear();
    }

    settings.setInMemory(L"llm.provider", L"ollama");
    settings.setInMemory(L"llm.model.ollama", L"nem-missing-model");
    ed.feedKeys(L"g");
    check(rowState(ed, L"ollama") == ToolState::Partial && has(rowText(ed, L"ollama"), L"ollama pull nem-missing-model"),
          L"external-tools: a model that is not listed -> 一部使えない with ollama pull");
    reply->ok = false;
    reply->error = "通信できません: refused";
    ed.feedKeys(L"g");
    check(rowState(ed, L"ollama") == ToolState::Missing && rowState(ed, L"llm") == ToolState::Missing &&
              has(rowText(ed, L"ollama"), L"つながらない") && has(rowText(ed, L"ollama"), L"https://ollama.com/download"),
          L"external-tools: an unreachable ollama is 使えない with the fix");

    {
        std::lock_guard<std::mutex> g(seen->mu);
        seen->all.clear();
    }
    settings.setInMemory(L"llm.ollama.host", L"http://me:pwSECRETmarker@192.0.2.1:11434");
    ed.feedKeys(L"g");
    screen = bufferTextOf(ed, L"*Customize External Tools*");
    {
        std::lock_guard<std::mutex> g(seen->mu);
        check(seen->all.empty() && has(screen, L"この PC の外の接続先なので調べない") && !has(screen, L"pwSECRETmarker"),
              L"external-tools: a remote ollama host is not contacted and its password is masked");
    }
}

// ---- 調べる間も止めない: 裏の結果は runOnMain で届き、画面が作り直る。ポイントは同じ項目に残る ----
void testAsync(Check check) {
    using namespace nem::assist;
    const Sandbox box;
    struct Queue {
        std::mutex mu;
        std::vector<std::function<void()>> items;
    };
    auto queue = std::make_shared<Queue>();
    {
        nem::Editor ed;
        ed.runOnMain = [queue](std::function<void()> f) {
            std::lock_guard<std::mutex> g(queue->mu);
            queue->items.push_back(std::move(f));
        };
        int redraws = 0;
        ed.redisplay = [&redraws]() { ++redraws; };
        // 裏の調べは、画面が開いた後に検査が合図するまで終わらない（開くのが調べを待つ作りなら [確認中] にならない）
        const std::shared_ptr<void> release(CreateEventW(nullptr, TRUE, FALSE, nullptr), CloseHandle);
        ed.externalTools->setProbe(L"webview2", [release](const nem::ToolContext&) {
            nem::ToolReport r;
            r.state = ToolState::Ok;
            nem::ToolLine& line = r.add(L"遅い調べ", L"確認中…");
            line.deferred = [release]() {
                WaitForSingleObject(release.get(), 5000);
                return nem::ToolLater{L"終わった", ToolState::Partial, {L"足した直し方"}};
            };
            return r;
        });
        ed.registry.call(L"customize-external-tools");
        check(rowState(ed, L"webview2") == ToolState::Checking && ed.externalTools->pending() >= 1 &&
                  has(ed.currentBuffer().text(), L"[確認中]"),
              L"external-tools: opening does not wait for slow checks ([確認中])");
        gotoLineContaining(ed, L"\u25A0 AI の提供元");
        SetEvent(release.get());
        for (int i = 0; i < 1000 && ed.externalTools->pending() > 0; ++i) {
            std::vector<std::function<void()>> ready;
            {
                std::lock_guard<std::mutex> g(queue->mu);
                ready.swap(queue->items);
            }
            for (auto& f : ready) f();
            Sleep(10);
        }
        check(rowState(ed, L"webview2") == ToolState::Partial && has(ed.currentBuffer().text(), L"遅い調べ: 終わった") &&
                  has(ed.currentBuffer().text(), L"直し方: 足した直し方") && redraws > 0,
              L"external-tools: late results update the view and redraw");
        check(has(lineAtPointOf(ed.currentBuffer()), L"\u25A0 AI の提供元"), L"external-tools: point stays on its row when lines are added above");
        // 走っている間に消しても、待ってから消える
        ed.registry.call(L"customize-external-tools");
    }
    check(true, L"external-tools: destroying the editor with a running check is safe");
}

#ifdef NEM_HAVE_WEBVIEW2
void testScriptRows(Check check) {
    nem::Editor ed;
    bool running = false;
    nem::registerWebView2ToolProbe(ed, [&running]() {
        nem::ScriptRuntimeStatus s;
        s.running = running;
        return s;
    });
    ed.externalTools->refresh(L"C:\\");
    check(rowState(ed, L"webview2") == ToolState::Missing && has(rowText(ed, L"webview2"), L"https://developer.microsoft.com/microsoft-edge/webview2/"),
          L"external-tools: JavaScript not running -> 使えない with the download page");
    check(!nem::webView2RuntimeVersion().empty() && has(rowText(ed, L"webview2"), L"版 " + nem::webView2RuntimeVersion()),
          L"external-tools: the WebView2 runtime version is shown");
    nem::CommandRegistry registry;
    nem::registerUnavailableScriptCommands(registry);
    std::wstring a, b;
    try { registry.call(L"eval-expression"); } catch (const nem::NemError& e) { a = e.message; }
    try { registry.call(L"load-file"); } catch (const nem::NemError& e) { b = e.message; }
    check(has(a, L"WebView2 ランタイムが使えない") && has(b, L"WebView2 ランタイムが使えない"),
          L"failure: eval-expression and load-file name WebView2 when JavaScript cannot start");
}
#endif

} // namespace

void runExternalToolsTests(Check check) {
    // 状態の画面の版の確認が、この PC の第三者の道具を起こさないように、PATH は System32 だけにする（各検査が必要な分を足す）
    const EnvGuard path(L"PATH", systemDirectory());
    testToolsView(check);
    testWrap(check);
    testGrepChoice(check);
    testBrokenPrograms(check);
    testFailureMessages(check);
    testCoreRows(check);
    testAiRows(check);
    testAsync(check);
#ifdef NEM_HAVE_WEBVIEW2
    testScriptRows(check);
#endif
}

} // namespace nemtest
