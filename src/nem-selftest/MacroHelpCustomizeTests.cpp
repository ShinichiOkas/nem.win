// MacroHelpCustomizeTests.cpp: キーボードマクロ・customize・ヘルプの検査（docs/survival-todo.md の T069〜T086）。
//   本物の nem::Editor にキー列（feedKeys・insertText）を流し、対話は ed.askString に偽の口を差し込む。
//   正は external/nem.mac（Macros.swift・Persist.swift・Customize.swift・Help.swift・SurvivalCard.swift と docs/spec/features.md §5・§15〜§17）。
//   状態の置き場は NEM_HOME を一時フォルダへ向ける（利用者の ~/.nem は読まない・書かない）。窓・描画は使わない。
#include "NemCore/Editor.h"
#include "NemCore/Persist.h"
#include "NemCore/SearchMacroCommands.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace nemtest {

namespace {

using nem::Value;
using Check = void (*)(bool, const wchar_t*);

// NEM_HOME を一時フォルダへ向け、抜けるときに元へ戻す（中身は消す）。
struct TempNemHome {
    std::wstring dir;
    std::optional<std::wstring> previous;
    explicit TempNemHome(const wchar_t* tag) {
        wchar_t buf[MAX_PATH * 2] = {};
        DWORD n = GetEnvironmentVariableW(L"NEM_HOME", buf, static_cast<DWORD>(std::size(buf)));
        if (n > 0 && n < std::size(buf)) previous = std::wstring(buf, n);
        std::error_code ec;
        auto p = std::filesystem::temp_directory_path(ec) / (std::wstring(L"nem-selftest-") + tag + L"-" + std::to_wstring(GetCurrentProcessId()));
        std::filesystem::remove_all(p, ec);
        std::filesystem::create_directories(p, ec);
        dir = p.wstring();
        SetEnvironmentVariableW(L"NEM_HOME", dir.c_str());
    }
    ~TempNemHome() {
        SetEnvironmentVariableW(L"NEM_HOME", previous ? previous->c_str() : nullptr);
        std::error_code ec;
        std::filesystem::remove_all(std::filesystem::path(dir), ec);
    }
};

std::string readBytes(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// ミニバッファの偽の口。answers の順に答える（足りなければ答えない＝開いたまま）。
struct FakeAsk {
    std::vector<std::wstring> answers;
    std::vector<std::wstring> prompts;
    std::vector<std::wstring> histories;
    std::vector<nem::AskOptions> options;
    void install(nem::Editor& ed) {
        ed.askString = [this](const std::wstring& prompt, const std::wstring& history, nem::AskStringHook::Done done, const nem::AskOptions& o) {
            prompts.push_back(prompt);
            histories.push_back(history);
            options.push_back(o);
            if (answers.empty()) return;
            std::wstring a = answers.front();
            answers.erase(answers.begin());
            done(a);
        };
    }
    void reset(std::vector<std::wstring> a = {}) { answers = std::move(a); prompts.clear(); histories.clear(); options.clear(); }
};

std::wstring bufferText(nem::Editor& ed, const wchar_t* name) {
    nem::Buffer* b = ed.findBuffer(name);
    return b ? b->text() : std::wstring();
}

bool has(const std::wstring& s, const std::wstring& part) { return s.find(part) != std::wstring::npos; }

std::wstring contentsJson(nem::Editor& ed) {
    try { return ed.registry.call(L"kbd-macro-contents").jsonString(); } catch (const nem::NemError& e) { return e.message; }
}

std::wstring callError(nem::Editor& ed, const wchar_t* name, const Value& args = Value::obj()) {
    try { ed.registry.call(name, args); return L""; } catch (const nem::NemError& e) { return e.message; }
}

void typeKeys(nem::Editor& ed, const wchar_t* keys) { ed.feedKeys(keys); }

// ---- T069〜T072・T074・T075: 記録・終了・実行・追記・F3／F4 ----
void macroKeys(Check check) {
    TempNemHome home(L"macro-keys");
    nem::Editor ed;
    nem::Buffer& b = ed.currentBuffer();
    b.setText(L"");
    b.setPoint(0);

    typeKeys(ed, L"C-x (");
    check(ed.extras->macros.defining() && ed.currentMessage() == L"Defining kbd macro...", L"T069: C-x ( starts recording (Defining kbd macro...)");
    check(has(ed.modes.modeLineName(ed.currentBufferId()), L" Def"), L"T069: mode line shows Def while recording");
    ed.insertText(L"a");
    ed.insertText(L"b");
    typeKeys(ed, L"RET");
    typeKeys(ed, L"C-x )");
    check(!ed.extras->macros.defining() && ed.currentMessage() == L"Keyboard macro defined", L"T070: C-x ) ends recording (Keyboard macro defined)");
    check(!has(ed.modes.modeLineName(ed.currentBufferId()), L" Def"), L"T070: mode line drops Def after C-x )");
    check(contentsJson(ed) == L"[{\"args\":{\"text\":\"ab\"},\"name\":\"self-insert-command\"},{\"args\":{},\"name\":\"newline\"}]",
          L"T070: recorded {name,args}; typed chars merged; macro commands themselves not recorded");

    typeKeys(ed, L"C-x e");
    check(b.text() == L"ab\nab\n" && ed.currentMessage() == L"(Type e to repeat macro)", L"T071: C-x e replays once and offers e");
    typeKeys(ed, L"e");
    ed.insertText(L"e"); // 窓の普通の文字は insertText で来る
    check(b.text() == L"ab\nab\nab\nab\n", L"T071: following e (key path and text path) repeats the macro");
    typeKeys(ed, L"C-f");
    ed.insertText(L"e");
    check(b.text() == L"ab\nab\nab\nab\ne", L"T071: after another key, e is inserted as text");

    // C-u C-x ( は追記（直前のマクロの後ろに足す。直前のマクロは流さない）
    b.setText(L"");
    b.setPoint(0);
    typeKeys(ed, L"C-u C-x (");
    check(ed.extras->macros.defining() && ed.currentMessage() == L"Appending to kbd macro..." && b.text().empty(),
          L"T072: C-u C-x ( appends (Appending to kbd macro...) without running the macro");
    ed.insertText(L"c");
    typeKeys(ed, L"C-x )");
    check(contentsJson(ed) == L"[{\"args\":{\"text\":\"ab\"},\"name\":\"self-insert-command\"},{\"args\":{},\"name\":\"newline\"},{\"args\":{\"text\":\"c\"},\"name\":\"self-insert-command\"}]",
          L"T072: appended macro = old commands + new");
    b.setText(L"");
    b.setPoint(0);
    typeKeys(ed, L"C-x e");
    check(b.text() == L"ab\nc", L"T072: appended macro replays");

    // 誤り
    typeKeys(ed, L"C-f");
    typeKeys(ed, L"C-x )");
    check(ed.currentMessage() == L"Not defining kbd macro", L"T070: C-x ) when not recording -> Not defining kbd macro");
    typeKeys(ed, L"C-x (");
    typeKeys(ed, L"C-x (");
    check(ed.currentMessage() == L"Already defining keyboard macro" && ed.extras->macros.defining(), L"T069: C-x ( twice -> Already defining keyboard macro");
    typeKeys(ed, L"C-x e");
    check(ed.currentMessage() == L"Can't execute anonymous macro while defining one", L"T071: C-x e while recording -> error wording");

    // 記録中の C-g は記録をやめる（最後のマクロは前のまま。nem.mac Builtins.swift keyboard-quit）
    ed.insertText(L"z");
    typeKeys(ed, L"C-g");
    check(!ed.extras->macros.defining() && ed.currentMessage() == L"Keyboard macro aborted", L"T069: C-g while recording aborts the definition");
    check(has(contentsJson(ed), L"\"text\":\"c\"") && !has(contentsJson(ed), L"\"z\""), L"T069: abort keeps the previous last macro");
    typeKeys(ed, L"C-g");
    check(ed.currentMessage() == L"Quit", L"T069: C-g when not recording -> Quit");

    // C-u 0 C-x e は誤りが出るまで
    b.setText(L"x1\nx2\nx3\n");
    b.setPoint(0);
    typeKeys(ed, L"C-x (");
    typeKeys(ed, L"C-s x");
    typeKeys(ed, L"RET");
    ed.insertText(L"!");
    typeKeys(ed, L"C-x )");
    check(b.text() == L"x!1\nx2\nx3\n" && has(contentsJson(ed), L"\"name\":\"search-forward\""), L"T071: isearch inside a macro is recorded as search-forward");
    typeKeys(ed, L"C-u 0 C-x e");
    check(b.text() == L"x!1\nx!2\nx!3\n", L"T071: C-u 0 C-x e repeats until the search fails");

    // F3／F4
    b.setText(L"");
    b.setPoint(0);
    typeKeys(ed, L"<f3>");
    check(ed.extras->macros.defining(), L"T074: <f3> starts recording");
    ed.insertText(L"q");
    typeKeys(ed, L"<f4>");
    check(!ed.extras->macros.defining() && contentsJson(ed) == L"[{\"args\":{\"text\":\"q\"},\"name\":\"self-insert-command\"}]",
          L"T075: <f4> while recording ends recording");
    typeKeys(ed, L"<f4>");
    check(b.text() == L"qq", L"T075: <f4> when not recording runs the last macro");
    typeKeys(ed, L"C-u 3 <f4>");
    check(b.text() == L"qqqqq", L"T075: C-u 3 <f4> runs it 3 times");
    ed.insertText(L"e");
    check(b.text() == L"qqqqqe", L"T075: <f4> does not arm the e-repeat (nem.mac)");
    typeKeys(ed, L"<f3>");
    typeKeys(ed, L"<f3>");
    check(!ed.extras->macros.defining(), L"T074: <f3> while recording ends recording");
    check(callError(ed, L"call-last-kbd-macro") == L"No kbd macro has been defined", L"T071: empty macro -> No kbd macro has been defined");

    // 再生は対話で打ったのと同じに扱う（nem.mac callReplaying: 本体に calledInteractively を立てる）
    b.setText(L"");
    b.setPoint(0);
    typeKeys(ed, L"C-x (");
    FakeAsk ask;
    ask.install(ed);
    ask.reset({L"forward-char"});
    typeKeys(ed, L"<f1> x");
    typeKeys(ed, L"C-x )");
    check(contentsJson(ed) == L"[]", L"T071: describe-command is not recorded (recordable false)");
    nem::Command probe;
    probe.name = L"zz-probe-interactive";
    probe.doc = L"test";
    probe.recordable = true;
    bool seen = false;
    probe.body = [&seen](const nem::CallContext& cc) { seen = cc.calledInteractively; return Value::null(); };
    ed.registry.define(std::move(probe));
    typeKeys(ed, L"C-x (");
    ask.reset({L"zz-probe-interactive"});
    typeKeys(ed, L"M-x");
    typeKeys(ed, L"C-x )");
    check(contentsJson(ed) == L"[{\"args\":{},\"name\":\"zz-probe-interactive\"}]", L"T070: command run through M-x is recorded, M-x itself is not");
    seen = false;
    typeKeys(ed, L"C-x e");
    check(seen, L"T071: replayed commands see calledInteractively (nem.mac callReplaying)");
}

// ---- T073: name-last-kbd-macro ----
void macroNaming(Check check) {
    TempNemHome home(L"macro-name");
    FakeAsk ask;
    {
        nem::Editor ed;
        ask.install(ed);
        ed.currentBuffer().setText(L"");
        ask.reset({L"my-macro"});
        ed.feedKeys(L"C-x (");
        ed.insertText(L"hi");
        ed.feedKeys(L"C-f"); // 末尾なので誤りになるが、記録はされる（commands.md §9.2・W-16）
        ed.feedKeys(L"C-x )");
        ed.feedKeys(L"C-x (");
        ed.insertText(L"hi");
        ed.feedKeys(L"C-b");
        ed.feedKeys(L"C-x )");
        ed.registry.run(L"name-last-kbd-macro");
        check(ask.prompts.size() == 1 && ask.prompts[0] == L"Name for last kbd macro: " && ask.histories[0] == L"minibuffer" && ask.options[0].candidates.empty(),
              L"T073: name-last-kbd-macro asks 'Name for last kbd macro: ' (no completion)");
        check(ed.currentMessage() == L"Macro named my-macro（保存しました）", L"T073: echo 'Macro named <name>（保存しました）'");
        const nem::Command* c = ed.registry.find(L"my-macro");
        check(c && c->implemented && c->doc == L"キーボードマクロ（2 個のコマンド）: self-insert-command → backward-char",
              L"T073: named macro is a command with doc 'キーボードマクロ（N 個のコマンド）: a → b'");
        const std::string saved = readBytes(home.dir + L"\\macros.json");
        check(saved.find("\"my-macro\"") != std::string::npos && saved.find("backward-char") != std::string::npos,
              L"T073: saved to <NEM_HOME>/macros.json at once");
        ed.currentBuffer().setText(L"");
        ed.currentBuffer().setPoint(0);
        ask.reset({L"my-macro"});
        ed.feedKeys(L"M-x");
        check(ed.currentBuffer().text() == L"hi" && ed.currentBuffer().point() == 1, L"T073: M-x <name> runs the named macro");
        ask.reset({L"forward-char"});
        std::wstring clash;
        try { ed.registry.run(L"name-last-kbd-macro"); } catch (const nem::NemError& e) { clash = e.message; }
        check(clash == L"forward-char は既にあるコマンドです", L"T073: clash with a built-in command is refused");
    }
    {
        nem::Editor again;
        const nem::Command* c = again.registry.find(L"my-macro");
        check(c && c->implemented, L"T073: a new Editor loads the named macro from macros.json");
        again.currentBuffer().setText(L"");
        again.currentBuffer().setPoint(0);
        if (c) again.registry.call(L"my-macro");
        check(again.currentBuffer().text() == L"hi", L"T073: loaded macro runs");
    }
}

// ---- T076: customize ----
std::wstring lineAtPoint(nem::Buffer& b) {
    const std::wstring t = b.text();
    const long long line = b.lineOf(b.point());
    size_t start = 0;
    for (long long l = 1; l < line; ++l) start = t.find(L'\n', start) + 1;
    return t.substr(start, t.find(L'\n', start) - start);
}

// 項目の行（"  <name>: "）の頭 + 2 にポイントを置く
bool gotoItem(nem::Editor& ed, const std::wstring& name) {
    nem::Buffer& b = ed.currentBuffer();
    const std::wstring t = b.text();
    const size_t at = t.find(L"\n  " + name + L": ");
    if (at == std::wstring::npos) return false;
    long long line = 1;
    for (size_t i = 0; i <= at; ++i) if (t[i] == L'\n') ++line;
    b.setPoint(b.lineStartOfLine(line) + 2);
    ed.syncPointToWindow();
    return true;
}

void customizeKeys(Check check) {
    TempNemHome home(L"customize");
    {
        nem::Editor ed;
        FakeAsk ask;
        ask.install(ed);
        ask.reset({L"customize"});
        ed.feedKeys(L"M-x");
        nem::Buffer& b = ed.currentBuffer();
        check(b.name() == L"*Customize*" && b.majorMode == L"customize-mode", L"T076: M-x customize shows *Customize* (customize-mode) in the current window");
        check(has(b.text(), L"保存先: ") && has(b.text(), L"■ editing") && has(b.text(), L"  fill-column: "), L"T076: lists options by group");
        check(has(b.text(), L"■ faces") && has(b.text(), L"  keyword: サンプル Sample 123  "), L"T076: lists faces (the Editor's face registry)");
        {
            // 顔の見本はその顔で、見出しは keyword で塗る（nem.mac の customizeRender）。描画と同じく fontify の後に行の見た目を引く
            auto styleOn = [&ed, &b](const std::wstring& lineHead, long long column) -> nem::StyleId {
                const size_t at = b.text().find(L"\n" + lineHead);
                if (at == std::wstring::npos) return 0;
                long long line = 1; // 0 始まりの行番号（見つけた改行の次の行）
                line = static_cast<long long>(std::count(b.text().begin(), b.text().begin() + static_cast<std::ptrdiff_t>(at), L'\n')) + 1;
                ed.highlighter.fontify(b, line + 5);
                const std::vector<nem::StyleId>* ids = ed.highlighter.lineStyles(b, line);
                return ids && column < static_cast<long long>(ids->size()) ? (*ids)[static_cast<size_t>(column)] : 0;
            };
            const long long sampleColumn = static_cast<long long>(std::wstring(L"  keyword: ").size());
            const nem::StyleId keyword = ed.faces.id(L"keyword"), str = ed.faces.id(L"string");
            check(keyword != 0 && styleOn(L"  keyword: ", sampleColumn) == keyword &&
                      styleOn(L"  string: ", static_cast<long long>(std::wstring(L"  string: ").size())) == str &&
                      styleOn(L"  keyword: ", 2) == ed.faces.id(L"function-name") && styleOn(L"■ faces", 0) == keyword,
                  L"T076: each face sample is painted with its own face (and survives fontify)");
        }
        check(has(lineAtPoint(b), L"  ") && has(lineAtPoint(b), L"["), L"T076: point starts on the first item line");
        const std::wstring firstLine = lineAtPoint(b);
        ed.feedKeys(L"n");
        const std::wstring secondLine = lineAtPoint(ed.currentBuffer());
        check(secondLine != firstLine && has(secondLine, L"["), L"T076: n moves point to the next item");
        ed.feedKeys(L"p");
        check(lineAtPoint(ed.currentBuffer()) == firstLine, L"T076: p moves back to the previous item");
        ed.feedKeys(L"p");
        check(ed.currentMessage() == L"最初の項目です", L"T076: p on the first item -> 最初の項目です");
        ed.feedKeys(L"TAB");
        check(lineAtPoint(ed.currentBuffer()) == secondLine, L"T076: TAB = next item");
        ed.feedKeys(L"<backtab>");
        check(lineAtPoint(ed.currentBuffer()) == firstLine, L"T076: <backtab> = previous item");

        // 数の項目: RET で現在値を入れたミニバッファ、値はすぐ効く。ポイントはその項目に残る
        check(gotoItem(ed, L"fill-column"), L"T076: fill-column line found");
        ask.reset({L"72"});
        ed.feedKeys(L"RET");
        check(ask.prompts.size() == 1 && ask.prompts[0] == L"Set fill-column (integer): " && ask.options[0].initial == L"70",
              L"T076: RET asks 'Set fill-column (integer): ' with the current value");
        check(ed.options.value(L"fill-column", nullptr).i == 72 && has(lineAtPoint(ed.currentBuffer()), L"fill-column: 72") && has(lineAtPoint(ed.currentBuffer()), L"[変更（未保存）]"),
              L"T076: value takes effect, line shows [変更（未保存）], point stays on the item");
        check(ed.currentMessage() == L"fill-column = 72（C-c C-c で保存）", L"T076: echo '<name> = <value>（C-c C-c で保存）'");
        ed.feedKeys(L"C-c C-c");
        const std::string saved = readBytes(home.dir + L"\\custom.json");
        check(saved.find("fill-column") != std::string::npos && saved.find("72") != std::string::npos, L"T076: C-c C-c saves to <NEM_HOME>/custom.json");
        check(has(lineAtPoint(ed.currentBuffer()), L"[保存済み]"), L"T076: after saving the line shows [保存済み], point stays");
        check(ed.currentMessage() == L"Wrote " + home.dir + L"\\custom.json", L"T076: echo Wrote <path> (nem.mac save-options)");

        // 真偽値は切り替え
        check(gotoItem(ed, L"delete-by-moving-to-trash"), L"T076: boolean line found");
        const bool before = ed.options.value(L"delete-by-moving-to-trash", nullptr).b;
        ask.reset();
        ed.feedKeys(L"RET");
        check(ask.prompts.empty() && ed.options.value(L"delete-by-moving-to-trash", nullptr).b == !before && has(lineAtPoint(ed.currentBuffer()), L"delete-by-moving-to-trash: "),
              L"T076: RET toggles a boolean without asking; point stays");
        ed.feedKeys(L"r");
        check(ed.options.value(L"delete-by-moving-to-trash", nullptr).b == before && ed.currentMessage() == L"既定に戻しました（C-c C-c で保存）"
                  && has(lineAtPoint(ed.currentBuffer()), L"[既定]"),
              L"T076: r resets to default");

        // 顔
        check(gotoItem(ed, L"keyword"), L"T076: face line found");
        ask.reset({L"fg=#c03030 italic"});
        ed.feedKeys(L"RET");
        check(ask.prompts.size() == 1 && ask.prompts[0] == L"Face keyword (例: fg=#c03030 bold・4 italic・default): ", L"T076: face asks its text form");
        const nem::FaceStyle st = ed.faces.style(L"keyword");
        check(st.italic && !st.bold && nem::colorToValue(st.fg).jsonString() == L"\"#c03030\"", L"T076: face change reaches the Editor's face registry");
        check(has(lineAtPoint(ed.currentBuffer()), L"fg=#c03030 italic") && ed.currentMessage() == L"keyword を変えました（C-c C-c で保存）", L"T076: face line and echo updated");
        ed.feedKeys(L"s");
        check(readBytes(home.dir + L"\\custom.json").find("@faces") != std::string::npos && has(lineAtPoint(ed.currentBuffer()), L"[保存済み]"),
              L"T076: s saves faces under @faces");

        // g は作り直し
        ed.options.setOption(L"fill-column", Value::integer(66), false, nullptr);
        gotoItem(ed, L"fill-column");
        ed.feedKeys(L"g");
        check(has(lineAtPoint(ed.currentBuffer()), L"fill-column: 66"), L"T076: g refreshes the buffer");

        // 編集できない
        const std::wstring text = ed.currentBuffer().text();
        ed.insertText(L"z");
        check(ed.currentBuffer().text() == text, L"T076: *Customize* is read-only");

        // 開いている別の *Customize* 系も作り直し、いまのバッファは変わらない
        ask.reset({L"fill-column"});
        ed.registry.run(L"customize-option");
        check(ed.currentBuffer().name() == L"*Customize Option: fill-column*", L"T076: customize-option opens its own buffer");
        ask.reset({L"61"});
        gotoItem(ed, L"fill-column");
        ed.feedKeys(L"RET");
        check(ed.currentBuffer().name() == L"*Customize Option: fill-column*" && has(bufferText(ed, L"*Customize*"), L"fill-column: 61"),
              L"T076: all open *Customize* buffers refresh and the current buffer stays");
        // 項目の行でないところ
        ed.currentBuffer().setPoint(0);
        ed.syncPointToWindow();
        ed.feedKeys(L"RET");
        check(ed.currentMessage() == L"項目の行で使います", L"T076: RET off an item line -> 項目の行で使います");
    }
    {
        nem::Editor again;
        const nem::FaceStyle st = again.faces.style(L"keyword");
        check(again.options.value(L"fill-column", nullptr).i == 72 && st.italic, L"T076: a new Editor loads saved options and faces from custom.json");
    }
}

// ---- T077〜T085: ヘルプ ----
void helpKeys(Check check) {
    TempNemHome home(L"help");
    nem::Editor ed;
    FakeAsk ask;
    ask.install(ed);
    std::vector<std::wstring> keyPrompts;
    std::wstring keyAnswer;
    ed.readKeySequence = [&](const std::wstring& prompt, std::function<void(const std::wstring&)> done) {
        keyPrompts.push_back(prompt);
        done(keyAnswer);
    };

    // T077: M-x の補完の表（TAB・SPC の動きは窓の側）
    ask.reset();
    ed.feedKeys(L"M-x");
    bool allImplemented = ask.options.size() == 1 && !ask.options[0].candidates.empty();
    if (allImplemented) {
        for (const auto& n : ask.options[0].candidates) { const nem::Command* c = ed.registry.find(n); if (!c || !c->implemented) allImplemented = false; }
        const auto& cs = ask.options[0].candidates;
        for (const wchar_t* n : {L"call-last-kbd-macro", L"help-with-tutorial", L"terminal", L"query-replace", L"customize"})
            if (std::find(cs.begin(), cs.end(), n) == cs.end()) allImplemented = false;
    }
    check(allImplemented && ask.prompts[0] == L"M-x " && ask.options[0].spaceCompletes && ask.options[0].requireMatch,
          L"T077: M-x offers every implemented command with spaceCompletes and requireMatch");

    // T078 describe-key
    keyAnswer = L"C-x (";
    ed.feedKeys(L"<f1> k");
    std::wstring help = bufferText(ed, L"*Help*");
    check(keyPrompts.size() == 1 && keyPrompts[0] == L"Describe the following key: " && ed.currentMessage() == L"C-x ( runs the command start-kbd-macro",
          L"T078: <f1> k reads a key sequence and echoes the command");
    check(help.find(L"start-kbd-macro\n") == 0 && !has(help, L"（未実装）") && has(help, L"\nキー: C-x (\n") && has(help, L"\n引数:\n  append (boolean, 省略可") && has(help, L"\nマクロに記録: しない\n") && has(help, L"\nツール定義:\n"),
          L"T078: *Help* has the full describe-command text (live registry: key, params, recordable)");
    nem::Buffer* hb = ed.findBuffer(L"*Help*");
    check(hb && hb->majorMode == L"help-mode" && ed.frames().current().windows().size() == 2 && ed.currentBuffer().name() == L"*scratch*",
          L"T078: *Help* (help-mode) shows in the other window; selection unchanged");
    keyAnswer = L"<f1> t";
    ed.feedKeys(L"<f1> k");
    check(has(bufferText(ed, L"*Help*"), L"help-with-tutorial\n"), L"T078: describe-key on a prefix sequence");

    // T079 describe-key-briefly
    ed.host.setBufferText(L"*Help*", L"untouched", L"help-mode");
    keyPrompts.clear();
    keyAnswer = L"C-x C-f";
    ed.feedKeys(L"<f1> c");
    check(keyPrompts.size() == 1 && keyPrompts[0] == L"Describe key briefly: " && ed.currentMessage() == L"C-x C-f runs the command find-file" && bufferText(ed, L"*Help*") == L"untouched",
          L"T079: <f1> c echoes only");
    keyAnswer = L"C-x C-z";
    ed.feedKeys(L"<f1> c");
    check(ed.currentMessage() == L"C-x C-z is undefined", L"T079: undefined sequence");
    keyAnswer = L"C-c C-z"; // fundamental-mode では C-c が前置きでないので、読むのはそこで止まる
    ed.feedKeys(L"<f1> c");
    check(ed.currentMessage() == L"C-c is undefined", L"T079: reading stops at the first key that is not a prefix");

    // T080 where-is
    ask.reset({L"call-last-kbd-macro"});
    ed.feedKeys(L"<f1> w");
    check(ask.prompts.size() == 1 && ask.prompts[0] == L"Where is command: " && ed.currentMessage() == L"call-last-kbd-macro is on C-x e",
          L"T080: <f1> w asks and echoes '<name> is on <key>'");
    ask.reset({L"name-last-kbd-macro"});
    ed.feedKeys(L"<f1> w");
    check(ed.currentMessage() == L"name-last-kbd-macro is not on any key", L"T080: command without a key");
    Value wi = Value::obj();
    wi.set(L"name", Value::string(L"no-such-command"));
    check(callError(ed, L"where-is", wi) == L"no-such-command は定義されていません", L"T080: unknown command wording");

    // T081 describe-command
    ask.reset({L"forward-char"});
    ed.feedKeys(L"<f1> x");
    help = bufferText(ed, L"*Help*");
    check(ask.prompts.size() == 1 && ask.prompts[0] == L"Describe command: " && help.find(L"forward-char\n\n") == 0 && has(help, L"\nキー: ")
              && has(help, L"\n引数:\n  count (integer, 省略可 既定 1) — ") && has(help, L"\nマクロに記録: する\n"),
          L"T081: <f1> x shows the full grammar (key, params, recordable) in *Help*");
    ask.reset({L"isearch-forward"});
    ed.feedKeys(L"<f1> f");
    check(has(bufferText(ed, L"*Help*"), L"isearch-forward\n\n") && !has(bufferText(ed, L"*Help*"), L"（未実装）"),
          L"T081: <f1> f on a command registered late is not shown as unimplemented");
    ed.host.setBufferText(L"*Help*", L"untouched", L"help-mode");
    Value dc = Value::obj();
    dc.set(L"name", Value::string(L"call-last-kbd-macro"));
    const Value text = ed.registry.call(L"describe-command", dc);
    check(text.isString() && has(text.s, L"\n引数:\n  count (integer, 省略可 既定 1) — ") && bufferText(ed, L"*Help*") == L"untouched",
          L"T081: call returns the text and leaves windows alone");

    // T082 describe-option（nem.mac に describe-symbol は無い。<f1> o・<f1> v は describe-option）
    ask.reset({L"fill-column"});
    ed.feedKeys(L"<f1> o");
    help = bufferText(ed, L"*Help*");
    check(ask.prompts.size() == 1 && ask.prompts[0] == L"Describe option: " && help.find(L"fill-column  (integer・バッファごと・editing)") == 0
              && has(help, L"値: 70") && has(help, L"既定値: 70") && has(help, L"M-x set-option で変える"),
          L"T082: <f1> o shows the option in *Help*");
    ask.reset({L"tab-width"});
    ed.feedKeys(L"<f1> v");
    check(has(bufferText(ed, L"*Help*"), L"tab-width"), L"T082: <f1> v is the same");

    // T083 apropos-command
    ask.reset({L"kbd-macro"});
    ed.feedKeys(L"<f1> a");
    std::wstring apropos = bufferText(ed, L"*Apropos*");
    check(ask.prompts.size() == 1 && ask.prompts[0] == L"Search for a command (word or regexp): " && has(apropos, L"「kbd-macro」に合うコマンド: ")
              && has(apropos, L"start-kbd-macro  (C-x ()\n    ") && has(apropos, L"name-last-kbd-macro\n    ") && !has(apropos, L"name-last-kbd-macro  ()"),
          L"T083: <f1> a lists matching commands with keys in *Apropos* (nem.mac format)");
    nem::Buffer* ab = ed.findBuffer(L"*Apropos*");
    check(ab && ab->majorMode == L"help-mode", L"T083: *Apropos* is help-mode");
    ask.reset({L"^isearch-(forward|backward)$"});
    ed.feedKeys(L"<f1> a");
    check(has(bufferText(ed, L"*Apropos*"), L"2 件") && has(bufferText(ed, L"*Apropos*"), L"isearch-forward"), L"T083: regexp (ICU), late-registered commands included");
    ask.reset({L"\\p{Katakana}ー"});
    ed.feedKeys(L"<f1> a");
    check(has(bufferText(ed, L"*Apropos*"), L"に合うコマンド: ") && !has(bufferText(ed, L"*Apropos*"), L": 0 件"),
          L"T083: ICU syntax (\\p{Katakana}) works on docs");
    ask.reset({L"("});
    ed.feedKeys(L"<f1> a");
    check(has(ed.currentMessage(), L"正規表現"), L"T083: bad regexp -> error in echo");

    // T084 describe-mode
    ed.host.setBufferText(L"*Help*", L"untouched", L"help-mode");
    const Value dm = ed.registry.call(L"describe-mode");
    help = bufferText(ed, L"*Help*");
    check(dm.isNull() && help.find(L"メジャーモード: fundamental-mode（") == 0 && has(help, L"fundamental-mode"), L"T084: describe-mode shows *Help* and returns null");
    ed.host.setBufferText(L"*Help*", L"untouched", L"help-mode");
    ed.feedKeys(L"<f1> m");
    check(bufferText(ed, L"*Help*").find(L"メジャーモード: ") == 0, L"T084: <f1> m");

    // T085 describe-bindings
    ed.host.setBufferText(L"*Help*", L"untouched", L"help-mode");
    ed.feedKeys(L"<f1> b");
    help = bufferText(ed, L"*Help*");
    check(has(help, L"全体:\n") && has(help, L"C-x (") && has(help, L"start-kbd-macro") && has(help, L"<f1> t"), L"T085: <f1> b lists bindings in *Help*");
    check(ed.registry.call(L"describe-bindings").isNull(), L"T085: describe-bindings returns null (registry.json)");

    // help-for-help
    ed.host.setBufferText(L"*Help*", L"untouched", L"help-mode");
    ed.feedKeys(L"<f1> <f1>");
    check(has(bufferText(ed, L"*Help*"), L"<f1> t") && has(bufferText(ed, L"*Help*"), L"<f1> k"), L"T078: <f1> <f1> lists the help keys");
}

// ---- T086: help-with-tutorial ----
void tutorial(Check check) {
    TempNemHome home(L"tutorial");
    nem::Editor ed;
    const nem::Command* c = ed.registry.find(L"help-with-tutorial");
    check(c && c->implemented && !c->recordable, L"T086: help-with-tutorial is registered and implemented");
    ed.feedKeys(L"<f1> t");
    nem::Buffer& b = ed.currentBuffer();
    check(b.name() == L"*nem Survival Card*" && b.majorMode == L"help-mode" && b.readOnly() && b.point() == 0 && ed.frames().current().windows().size() == 1,
          L"T086: <f1> t shows *nem Survival Card* in the current window (help-mode, read-only, point 0)");
    const std::wstring t = b.text();
    check(t.find(L"nem Survival Card — 基本の操作（GNU Emacs Survival Card と同じ粒度。nem 独自の操作も）\nC-x は Ctrl を押しながら x、M-x は Alt を押しながら x") == 0,
          L"T086: header (Alt instead of Option)");
    auto line = [&](const std::wstring& key, const std::wstring& desc) {
        std::wstring k = key;
        if (k.size() < 22) k.append(22 - k.size(), L' ');
        return has(t, L"\n  " + k + L" " + desc + L"\n");
    };
    check(line(L"C-x C-c", L"終了する") && line(L"C-x C-f", L"ファイルを開く（ディレクトリなら Dired）"), L"T086: keys come from the real bindings, 22 columns");
    check(line(L"C-SPC", L"マークを置く（領域の始まり）") && line(L"C-x u / C-/", L"取り消す") && line(L"M-g M-g", L"行番号へ飛ぶ") && line(L"C-x `", L"次のエラーの場所へ"),
          L"T086: preferred keys");
    check(line(L"TAB", L"コマンド名・ファイル名・バッファ名を補完（M-x では SPC で語ごと、? で一覧）") && line(L"M-p / <up>", L"前に入力したもの（M-n で戻る）"),
          L"T086: minibuffer keys");
    check(line(L"M-x describe-kbd-macro", L"中身を見る") && line(L"C-c C-j", L"端末でエディタ操作に（移動・検索・コピー）") == false,
          L"T086: command without a key -> M-x <name>");
    check(line(L"<f1> t", L"この一覧") && has(t, L"\n■ キーボードマクロ（コマンドと引数の列で記録・AI のツールと同じ形）\n"), L"T086: sections");
    check(!has(t, L"siri") && !has(t, L"Option") && !has(t, L"⌘"), L"T086: no macOS-only items");
    // 全角を含む「（なし）」（8 桁）の行も、説明は 25 桁目から（コマンドが登録されれば行は変わる）
    check(ed.registry.find(L"cd") || has(t, L"\n  （なし）" + std::wstring(14, L' ') + L" カレントディレクトリを変える\n"), L"T086: 22 columns count full-width characters as 2");

    // 割り当てを変えると一覧も変わる
    ed.keymaps.global.unbind({L"C-x", L"u"});
    ed.feedKeys(L"<f1> t");
    check(has(ed.currentBuffer().text(), L"\n  C-/                    取り消す\n"), L"T086: the card follows rebinding");
}

// ---- 担当のコマンド: registry.json の interactive: true なら対話で集める処理（collect）を持つ ----
void collectSweep(Check check) {
    TempNemHome home(L"collect");
    nem::Editor ed;
    bool all = true;
    for (const wchar_t* n : {L"start-kbd-macro", L"name-last-kbd-macro", L"delete-kbd-macro", L"describe-command", L"describe-option",
                             L"apropos-command", L"where-is", L"customize-group", L"customize-option", L"execute-extended-command"}) {
        const nem::Command* c = ed.registry.find(n);
        if (!c || !c->collect) { all = false; std::wprintf(L"SWEEP no collect: %ls\n", n); }
    }
    check(all, L"collect: every interactive command in macros/customize/help collects its arguments");
}

} // namespace

void runMacroHelpCustomizeTests(Check check) {
    // 1 つの塊で例外が出ても、どこで出たかを残して次へ進む
    const std::pair<const wchar_t*, void (*)(Check)> blocks[] = {
        {L"macroKeys", macroKeys}, {L"macroNaming", macroNaming}, {L"customizeKeys", customizeKeys},
        {L"helpKeys", helpKeys}, {L"tutorial", tutorial}, {L"collectSweep", collectSweep},
    };
    for (const auto& [name, fn] : blocks) {
        try {
            fn(check);
        } catch (const nem::NemError& e) {
            check(false, (std::wstring(L"exception in ") + name + L": " + e.message).c_str());
        } catch (const std::exception&) {
            check(false, (std::wstring(L"std::exception in ") + name).c_str());
        }
    }
}

} // namespace nemtest
