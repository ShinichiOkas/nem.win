// InteractiveTests.cpp: 対話で呼んだときの引数の集め方と、ミニバッファの履歴（役E）。
//   1. 登録簿の全コマンドを機械で洗い、「必須の引数があるのに対話の処理（collect）が無い」「nem.mac では対話ありなのに collect が無い」を
//      失敗にする。正は external/nem.mac/docs/spec/generated/registry.json の interactive。
//   2. 直したコマンドの問い・初期値・履歴・前置引数（nem.mac の Sources の interactive が正）をキー列と偽のミニバッファで通す。
//   3. 履歴は尋ねる口が一括して足す（nem.mac の exitMinibuffer）。M-p・M-n はミニバッファのキーマップで引ける。
//   ファイルは自分で作った一時フォルダにだけ書き、そこだけを消す。
#include "NemAssist/Agent.h"
#include "NemCore/Editor.h"
#include "NemCore/FileIO.h"
#include "NemCore/TerminalSession.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace nemtest {

std::wstring findRegistryJson(); // EditorIntegrationTests.cpp

namespace {

using nem::Value;
using Check = void (*)(bool, const wchar_t*);

// 必須の引数があっても対話の処理を持たないコマンド。nem.mac でも interactive の無いもの（キー・M-x から呼ぶと
//   「引数 … が要ります（対話では集められません）」になるのが nem.mac と同じ振る舞い）。
//   self-insert-command は CommandRegistry::run が打った文字を text に入れる（commands.md §6.2）。
//   ここに足すのは registry.json で interactive: false のものだけ（下で突き合わせる）。
const std::set<std::wstring> kNoInteractive = {
    L"apply-patch", L"buffer-substring", L"call-command", L"completing-read-candidates", L"create-file",
    L"delete-region", L"get-option", L"replace-text", L"search-lines", L"self-insert-command", L"set-mark",
    L"terminal-mouse", L"terminal-send-key", L"terminal-send-string",
};
// nem.mac の登録簿には無い nem.win のコマンドで、対話なしでよいもの（nem.mac の割り当ては JS の nem.bindKey）。
const std::set<std::wstring> kNoInteractiveWinOnly = {L"global-set-key", L"local-set-key"};

struct MacCommand {
    bool interactive = false;
    bool implemented = false;
};

std::map<std::wstring, MacCommand> macRegistry() {
    std::map<std::wstring, MacCommand> out;
    const std::wstring path = findRegistryJson();
    if (path.empty()) return out;
    auto bytes = nem::readFileBytes(path);
    if (!bytes) return out;
    const unsigned char* d = bytes->data();
    size_t size = bytes->size();
    if (size >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF) { d += 3; size -= 3; }
    auto text = nem::strictDecodeUtf8(d, size);
    if (!text) return out;
    const Value root = Value::parseJson(*text);
    const Value* cmds = root.get(L"commands");
    if (!cmds) return out;
    for (const Value& c : cmds->list) {
        const Value* n = c.get(L"name");
        if (!n) continue;
        const Value* i = c.get(L"interactive");
        const Value* m = c.get(L"implemented");
        out[n->s] = MacCommand{i && i->isBool() && i->b, m && m->isBool() && m->b};
    }
    return out;
}

// 登録簿に NemAssist の llm・ai の組を載せた Editor（NemWin と同じ組。JS の eval-expression・load-file は NemScript が載せる）。
struct SweepEditor {
    nem::Editor ed;
    nem::assist::LLMSettings settings;
    nem::assist::Secrets secrets;
    std::unique_ptr<nem::assist::Http> http;
    std::unique_ptr<nem::assist::LLMClient> llm;
    std::unique_ptr<nem::assist::Assistant> assistant;
    explicit SweepEditor(nem::assist::AssistHost host = {}) {
        http = std::make_unique<nem::assist::Http>([](std::function<void()> fn) { fn(); });
        llm = std::make_unique<nem::assist::LLMClient>(settings, secrets, *http);
        assistant = std::make_unique<nem::assist::Assistant>(ed, &ed.options, *llm, std::move(host));
        assistant->install();
    }
};

void sweep(Check check) {
    const auto mac = macRegistry();
    check(!mac.empty(), L"interactive: registry.json of nem.mac is readable (submodule)");
    if (mac.empty()) return;

    SweepEditor s;
    int missing = 0, macMissing = 0;
    for (const std::wstring& name : s.ed.registry.names()) {
        const nem::Command* c = s.ed.registry.find(name);
        if (!c || !c->implemented || c->collect) continue;
        const bool required = std::any_of(c->params.begin(), c->params.end(), [](const nem::Param& p) { return p.required(); });
        if (required && !kNoInteractive.count(name) && !kNoInteractiveWinOnly.count(name)) {
            ++missing;
            std::wprintf(L"SWEEP required param but no collect: %ls\n", name.c_str());
        }
        auto m = mac.find(name);
        if (m != mac.end() && m->second.interactive) {
            ++macMissing;
            std::wprintf(L"SWEEP interactive in nem.mac but no collect: %ls\n", name.c_str());
        }
    }
    check(missing == 0, L"interactive: every command with a required argument collects it (or is non-interactive in nem.mac too)");
    check(macMissing == 0, L"interactive: every command that is interactive in nem.mac has a collect");

    bool listOk = true;
    for (const std::wstring& name : kNoInteractive) {
        auto m = mac.find(name);
        if (m == mac.end() || m->second.interactive) {
            listOk = false;
            std::wprintf(L"SWEEP allow list entry is not interactive:false in nem.mac: %ls\n", name.c_str());
        }
    }
    for (const std::wstring& name : kNoInteractiveWinOnly) {
        if (mac.count(name)) {
            listOk = false;
            std::wprintf(L"SWEEP nem.win-only allow list entry exists in nem.mac: %ls\n", name.c_str());
        }
    }
    check(listOk, L"interactive: the non-interactive allow lists match nem.mac (interactive: false, or not in its registry)");

    // nem.mac で対話ありの実装済みコマンドが、登録簿に無い・未実装のまま、になっていないか。
    //   eval-expression・load-file は NemScript（Bindings）が載せる（JsApiTests）。
    bool allThere = true;
    for (const auto& [name, m] : mac) {
        if (!m.interactive || !m.implemented || name == L"eval-expression" || name == L"load-file") continue;
        const nem::Command* c = s.ed.registry.find(name);
        if (!c || !c->implemented) {
            allThere = false;
            std::wprintf(L"SWEEP interactive in nem.mac but not implemented here: %ls\n", name.c_str());
        }
    }
    check(allThere, L"interactive: every interactive command of nem.mac is implemented");
}

// ---- 偽のミニバッファ（NemWin と同じく、尋ねている間は currentHistoryName を返し、確定で閉じてから done） ----

struct Ask {
    nem::Editor& ed;
    std::vector<std::wstring> prompts, histories;
    std::vector<nem::AskOptions> options;
    bool reading = false;
    std::wstring input;
    nem::AskStringHook::Done done;

    explicit Ask(nem::Editor& e) : ed(e) {
        ed.askString = [this](const std::wstring& p, const std::wstring& h, nem::AskStringHook::Done d, const nem::AskOptions& o) {
            prompts.push_back(p);
            histories.push_back(h);
            options.push_back(o);
            reading = true;
            input = o.initial;
            done = std::move(d);
        };
        ed.currentHistoryName = [this]() -> std::optional<std::wstring> {
            if (!reading) return std::nullopt;
            return histories.back();
        };
        ed.minibufferText = [this]() { return input; };
        ed.setMinibufferText = [this](const std::wstring& s) { input = s; };
        ed.flash = [](const std::wstring&) {};
    }
    // RET: 打った文字列（省略で入力欄のまま）で確定する。誤りはエコーに出す（NemWin と同じ）。
    void answer(const std::optional<std::wstring>& text = std::nullopt) {
        const std::wstring s = text ? *text : input;
        auto d = std::move(done);
        done = nullptr;
        reading = false;
        ed.minibufferClosed(); // NemWin と同じく、続きより先に *Completions* を片付ける
        if (!d) return;
        try { d(s); }
        catch (const nem::NemError& e) { ed.echo(e.message); }
    }
    void quit() { reading = false; done = nullptr; ed.minibufferClosed(); }
    void reset() { prompts.clear(); histories.clear(); options.clear(); quit(); }
    bool asked(const wchar_t* prompt, const wchar_t* history) const {
        return prompts.size() == 1 && prompts[0] == prompt && histories[0] == history;
    }
};

std::vector<std::wstring> historyOf(nem::Editor& ed, const wchar_t* name) {
    Value q = Value::obj();
    q.set(L"name", Value::string(name));
    const Value h = ed.registry.call(L"minibuffer-history", q);
    std::vector<std::wstring> out;
    for (const Value& e : h.list) out.push_back(e.s);
    return out;
}

void clearHistory(nem::Editor& ed) { ed.registry.call(L"clear-minibuffer-history"); }

// 自分の一時フォルダ。終わったら中身ごと消す。
struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const wchar_t* tag) {
        path = std::filesystem::temp_directory_path() /
               (std::wstring(L"nem-selftest-interactive-") + tag + L"-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
    std::wstring file(const wchar_t* name) const { return (path / name).wstring(); }
};

std::string bytesOf(const std::wstring& path) {
    auto b = nem::readFileBytes(path);
    return b ? std::string(b->begin(), b->end()) : std::string("<none>");
}

void mx(nem::Editor& ed, Ask& ask, const wchar_t* command) {
    ed.feedKeys(L"M-x");
    ask.answer(std::wstring(command));
}

void setText(nem::Editor& ed, const wchar_t* text, long long point = 0) {
    ed.currentBuffer().setText(text);
    ed.currentBuffer().setPoint(point);
    ed.syncPointToWindow();
}

// ---- C-x C-s・C-x C-w（ファイルのバイト列で確かめる） ----
void saveAndWrite(Check check) {
    const TempDir dir(L"save");
    nem::Editor ed;
    clearHistory(ed);
    Ask ask(ed);
    ed.currentBuffer().setDefaultDirectory(dir.path.wstring());
    setText(ed, L"one\ntwo\n");

    ed.feedKeys(L"C-x C-s");
    check(ask.asked(L"File to save in: ", L"file") && !ask.options[0].initial.empty() && ask.options[0].initial.back() == L'\\',
          L"C-x C-s on a buffer without a file asks 'File to save in: ' (history file, initial = the directory)");
    ask.answer(ask.input + L"new.txt");
    check(bytesOf(dir.file(L"new.txt")) == "one\ntwo\n" && ed.currentBuffer().name() == L"new.txt" && !ed.currentBuffer().modified(),
          L"C-x C-s: the answer is written (LF), the buffer takes the file name");

    ask.reset();
    ed.currentBuffer().setPoint(0);
    ed.syncPointToWindow();
    ed.insertText(L"x");
    ed.feedKeys(L"C-x C-s");
    check(ask.prompts.empty() && bytesOf(dir.file(L"new.txt")) == "xone\ntwo\n", L"C-x C-s on a file buffer saves without asking");

    // 中断: 何も書かない・結び付けない（*scratch* はファイル名のバッファになったので作り直す）
    ed.getOrCreateBuffer(L"*scratch*");
    ed.switchToBuffer(L"*scratch*");
    ed.currentBuffer().setDefaultDirectory(dir.path.wstring());
    ask.reset();
    ed.feedKeys(L"C-x C-s");
    ask.quit();
    check(ed.currentBuffer().filePath().empty() && !ed.fileStateOf(ed.currentBuffer()).path, L"C-x C-s then C-g leaves the buffer without a file");

    // ディレクトリのまま RET: 書けないのでバッファは結び付けない
    ask.reset();
    ed.feedKeys(L"C-x C-s");
    ask.answer();
    check(ed.currentMessage().find(L" is a directory") != std::wstring::npos && !ed.fileStateOf(ed.currentBuffer()).path &&
              ed.currentBuffer().name() == L"*scratch*",
          L"save-buffer: answering a directory is an error and changes nothing");

    ask.reset();
    ed.switchToBuffer(L"new.txt");
    ed.feedKeys(L"C-x C-w");
    check(ask.asked(L"Write file: ", L"file") && !ask.options[0].initial.empty(), L"C-x C-w asks 'Write file: ' (history file)");
    ask.answer(L"other.txt");
    check(bytesOf(dir.file(L"other.txt")) == "xone\ntwo\n" && ed.currentBuffer().name() == L"other.txt",
          L"C-x C-w: relative answer is written next to the file, the buffer is renamed");

    // 初期値を消さずに絶対パスを打ち足す
    ask.reset();
    ed.feedKeys(L"C-x C-w");
    ask.answer(ask.input + dir.file(L"abs.txt"));
    check(bytesOf(dir.file(L"abs.txt")) == "xone\ntwo\n", L"file prompts: an absolute path typed after the initial directory wins");

    // nem.mac: path つきの save-buffer は変更が無くても書き、そのファイルにする
    Value a = Value::obj();
    a.set(L"path", Value::string(dir.file(L"again.txt")));
    ed.registry.call(L"save-buffer", a);
    check(bytesOf(dir.file(L"again.txt")) == "xone\ntwo\n" && ed.currentBuffer().name() == L"again.txt",
          L"save-buffer {path} writes even when unmodified and visits that file");
}

void substitutePaths(Check check) {
    using nem::substituteTypedPath;
    check(substituteTypedPath(L"~/proj\\C:\\x\\y.txt") == L"C:\\x\\y.txt" && substituteTypedPath(L"C:\\a\\d:/b") == L"d:/b" &&
              substituteTypedPath(L"C:\\a\\~/b") == L"~/b" && substituteTypedPath(L"~/proj\\\\\\srv\\share\\f") == L"\\\\srv\\share\\f",
          L"substituteTypedPath: drive, ~ and UNC typed after a directory restart the path");
    check(substituteTypedPath(L"C:\\a\\~$doc.docx") == L"C:\\a\\~$doc.docx" && substituteTypedPath(L"C:\\a\\b.txt") == L"C:\\a\\b.txt" &&
              substituteTypedPath(L"\\\\srv\\share\\f") == L"\\\\srv\\share\\f" && substituteTypedPath(L"src/a.txt") == L"src/a.txt" &&
              substituteTypedPath(L"").empty(),
          L"substituteTypedPath: ordinary paths stay as typed");
}

// ---- 起動時の *scratch* のディレクトリ（concepts.md §2.8） ----
void startupDirectories(Check check) {
    using nem::startupDirectory;
    const std::wstring home = nem::homeDirectory();
    check(startupDirectory(L"S:\\work\\a\\", L"C:\\Windows") == L"S:\\work\\a" &&
              startupDirectory(L"C:\\Windows.old\\x", L"C:\\Windows") == L"C:\\Windows.old\\x",
          L"startupDirectory: the process directory, without a trailing separator");
    check(startupDirectory(L"C:\\Windows\\System32", L"C:\\Windows") == home && startupDirectory(L"c:\\windows", L"C:\\Windows") == home &&
              startupDirectory(L"D:\\", L"C:\\Windows") == home && startupDirectory(L"", L"C:\\Windows") == home,
          L"startupDirectory: a system directory, a drive root or nothing becomes the home directory");
    nem::Editor ed;
    check(!ed.currentBuffer().defaultDirectory().empty() && ed.currentBuffer().defaultDirectory() == startupDirectory(),
          L"*scratch* starts in the startup directory");
    Ask ask(ed);
    ed.feedKeys(L"C-x C-f");
    check(ask.options.size() == 1 && !ask.options[0].initial.empty(), L"C-x C-f in a fresh *scratch* has the directory as initial input");
    ask.quit();
}

// ---- C-x C-f・C-x 5 C-f・C-x 5 d・cd・pwd ----
void filesAndDirectories(Check check) {
    const TempDir dir(L"files");
    std::filesystem::create_directories(dir.path / L"sub");
    nem::writeFileAtomic(dir.file(L"a.txt"), std::vector<unsigned char>{'a', '\n'});
    nem::Editor ed;
    clearHistory(ed);
    Ask ask(ed);
    ed.currentBuffer().setDefaultDirectory(dir.path.wstring());

    ed.feedKeys(L"C-x C-f");
    check(ask.asked(L"Find file: ", L"file") && !ask.options[0].initial.empty() && ask.options[0].initial.back() == L'\\',
          L"C-x C-f asks 'Find file: ' (history file, initial = the directory)");
    ask.answer(ask.input + L"a.txt");
    check(ed.currentBuffer().name() == L"a.txt" && ed.currentBuffer().text() == L"a\n", L"C-x C-f opens the answer");
    check(historyOf(ed, L"file").size() == 1 && historyOf(ed, L"file")[0].find(L"a.txt") != std::wstring::npos,
          L"history: the C-x C-f answer goes into history file");

    ask.reset();
    const int frames = static_cast<int>(ed.frames().count());
    ed.feedKeys(L"C-x 5 C-f");
    check(ask.asked(L"Find file in other frame: ", L"file") && !ask.options[0].initial.empty(),
          L"C-x 5 C-f asks 'Find file in other frame: '");
    ask.answer(L"a.txt");
    check(static_cast<int>(ed.frames().count()) == frames + 1 && ed.currentBuffer().name() == L"a.txt", L"C-x 5 C-f opens it in a new frame");

    ask.reset();
    ed.feedKeys(L"C-x 5 d");
    check(ask.asked(L"Dired in other frame (directory): ", L"file") && !ask.options[0].initial.empty(),
          L"C-x 5 d asks 'Dired in other frame (directory): '");
    ask.answer();
    check(static_cast<int>(ed.frames().count()) == frames + 2 && ed.modes.state(ed.currentBufferId()).major == L"dired-mode",
          L"C-x 5 d opens Dired in a new frame");

    ed.switchToBuffer(L"*scratch*");
    ed.currentBuffer().setDefaultDirectory(dir.path.wstring());
    ask.reset();
    mx(ed, ask, L"cd");
    check(ask.prompts.size() == 2 && ask.prompts[1] == L"Change default directory: " && ask.histories[1] == L"file" &&
              !ask.options[1].initial.empty(),
          L"M-x cd asks 'Change default directory: '");
    ask.answer(L"sub");
    check(ed.currentBuffer().defaultDirectory() == nem::absolutePath(dir.file(L"sub"), L"") && ed.currentMessage().rfind(L"Directory ", 0) == 0,
          L"M-x cd changes the default directory and echoes it");
    check(ed.registry.call(L"pwd").s == ed.currentBuffer().defaultDirectory(), L"pwd returns the default directory");
    bool refused = false;
    try {
        Value a = Value::obj();
        a.set(L"directory", Value::string(L"no-such-directory"));
        ed.registry.call(L"cd", a);
    } catch (const nem::NemError& e) { refused = e.message == L"no-such-directory is not a directory"; }
    check(refused, L"cd refuses what is not a directory");
}

// ---- M-x insert・検索・goto・grep ----
void textCommands(Check check) {
    nem::Editor ed;
    clearHistory(ed);
    Ask ask(ed);

    mx(ed, ask, L"insert");
    check(ask.prompts.back() == L"Insert: " && ask.histories.back() == L"minibuffer", L"M-x insert asks 'Insert: '");
    ask.answer(L"hello hello hello");
    check(ed.currentBuffer().text() == L"hello hello hello", L"M-x insert inserts the answer");

    struct Row { const wchar_t* command; const wchar_t* prompt; const wchar_t* answer; long long start; long long expect; long long twice; };
    for (const Row& r : {Row{L"search-forward", L"Search: ", L"hello", 0, 5, 11},
                         Row{L"search-backward", L"Search backward: ", L"hello", 17, 12, 6},
                         Row{L"re-search-forward", L"RE search: ", L"h.l+o", 0, 5, 11},
                         Row{L"re-search-backward", L"RE search backward: ", L"h.l+o", 17, 12, 6}}) {
        ask.reset();
        setText(ed, L"hello hello hello", r.start);
        mx(ed, ask, r.command);
        const bool prompted = ask.prompts.back() == r.prompt && ask.histories.back() == L"minibuffer";
        ask.answer(std::wstring(r.answer));
        const bool once = ed.currentBuffer().point() == r.expect;
        // 前置引数は回数（C-u 2 M-x search-forward）
        ask.reset();
        setText(ed, L"hello hello hello", r.start);
        ed.feedKeys(L"C-u 2 M-x");
        ask.answer(std::wstring(r.command));
        ask.answer(std::wstring(r.answer));
        const bool twice = ed.currentBuffer().point() == r.twice;
        check(prompted && once && twice, (std::wstring(L"M-x ") + r.command + L": asks '" + r.prompt + L"', C-u 2 gives count 2").c_str());
    }

    ask.reset();
    setText(ed, L"a\nb\nc\n");
    ed.feedKeys(L"M-g M-g");
    const bool gotoAsked = ask.asked(L"Goto line: ", L"minibuffer");
    ask.answer(L" 3 ");
    check(gotoAsked && ed.currentBuffer().point() == 4 && historyOf(ed, L"minibuffer").back() == L" 3 ",
          L"M-g M-g asks through the common prompt (history minibuffer)");
    ask.reset();
    ed.feedKeys(L"M-g M-g");
    ask.answer(L"3x");
    check(ed.currentMessage() == L"数ではありません: 3x", L"M-g M-g refuses a non-number");

    // grep は走らせず、問いと初期値だけを見る（C-g）
    ask.reset();
    mx(ed, ask, L"grep");
    check(ask.prompts.back() == L"Run grep (like this): " && ask.histories.back() == L"grep" &&
              ask.options.back().initial == ed.grep->grepCommand() + L" ",
          L"M-x grep asks 'Run grep (like this): ' with grep-command as the initial input");
    ask.quit();
    check(nem::completeInteractiveGrepInput(L"findstr /s /n foo") == L"findstr /s /n foo *" &&
              nem::completeInteractiveGrepInput(L"findstr /s /n foo *") == L"findstr /s /n foo *",
          L"completeInteractiveGrepInput: findstr gets '*'");
}

// ---- 履歴の一括と M-p・M-n ----
void historyKeys(Check check) {
    nem::Editor ed;
    clearHistory(ed);
    Ask ask(ed);

    ed.feedKeys(L"C-x b");
    ask.answer(L"first-buffer");
    ed.feedKeys(L"C-x b");
    ask.answer(L"second-buffer");
    check(historyOf(ed, L"buffer") == std::vector<std::wstring>{L"first-buffer", L"second-buffer"},
          L"history: C-x b answers are recorded by the prompt itself");

    ed.feedKeys(L"C-x b");
    ask.input = L"typing";
    ed.feedKey(L"M-p");
    const bool p1 = ask.input == L"second-buffer";
    ed.feedKey(L"M-p");
    const bool p2 = ask.input == L"first-buffer";
    ed.feedKey(L"M-n");
    ed.feedKey(L"M-n");
    check(p1 && p2 && ask.input == L"typing", L"M-p / M-n walk the history while the minibuffer reads, and restore the typed text");
    ed.feedKey(L"M-p");
    ask.quit();
    check(historyOf(ed, L"buffer").size() == 2, L"history: C-g adds nothing");

    // 次の読み込みは末尾からたどり直す
    ed.feedKeys(L"C-x b");
    ed.feedKey(L"M-p");
    check(ask.input == L"second-buffer", L"history: each prompt starts walking from the newest entry");
    ask.quit();

    // C-x RET f・C-x RET r の答え
    ask.reset();
    ed.switchToBuffer(L"*scratch*");
    ed.feedKeys(L"C-x RET f");
    ask.answer(L"utf-8-unix");
    ed.feedKeys(L"C-x RET r");
    ed.feedKey(L"M-p");
    check(ask.input == L"utf-8-unix", L"history: M-p in C-x RET r recalls the C-x RET f answer (history minibuffer)");
    ask.quit();

    // M-x の履歴
    ask.reset();
    mx(ed, ask, L"pwd");
    ed.feedKeys(L"M-x");
    ed.feedKey(L"M-p");
    check(ask.input == L"pwd", L"history: M-p in M-x recalls the last command");
    ask.quit();

    // 外の口・JS の呼び出し（call）は履歴に足さない（nem.mac は readString だけが足す）
    clearHistory(ed);
    Value a = Value::obj();
    a.set(L"command", Value::string(L"echo hi"));
    ed.registry.call(L"shell-command", a);
    check(historyOf(ed, L"shell-command").empty(), L"history: a non-interactive call records nothing");

    // 端末のバッファの上でも、読んでいる間の M-p はミニバッファへ
    clearHistory(ed);
    ed.feedKeys(L"C-x b");
    ask.answer(L"zzz");
    ed.terminalHost().hooks.startSession = [](nem::TerminalSession&, const nem::ConPtyOptions&, nem::TerminalSessionCallbacks, std::wstring*) { return true; };
    ed.registry.call(L"shell");
    ed.feedKeys(L"C-x b");
    ed.feedKey(L"M-p");
    check(ask.input == L"zzz", L"history: M-p reaches the minibuffer from a terminal buffer");
    ask.quit();
}

// ---- 補完のコマンド（登録簿の minibuffer-complete ほか。nem.mac Completion.swift・concepts.md §9.2） ----
std::wstring completionsOf(nem::Editor& ed) {
    nem::Buffer* b = ed.findBuffer(L"*Completions*");
    return b ? b->text() : std::wstring(L"<none>");
}

void completionCommands(Check check) {
    const TempDir dir(L"complete");
    std::filesystem::create_directories(dir.path / L"subdir" / L"inner");
    nem::writeFileAtomic(dir.file(L"Alpha.txt"), std::vector<unsigned char>{'a'});
    nem::writeFileAtomic(dir.file(L".hidden"), std::vector<unsigned char>{'h'});
    nem::Editor ed;
    clearHistory(ed);
    Ask ask(ed);
    std::wstring flashed;
    ed.flash = [&flashed](const std::wstring& s) { flashed = s; };
    ed.currentBuffer().setDefaultDirectory(dir.path.wstring());
    auto windowCount = [&ed] { return ed.frames().current().windows().size(); };

    ed.feedKeys(L"M-x");
    ask.input = L"kill-r";
    nem::Window* selected = &ed.frames().selectedWindow();
    ed.feedKey(L"TAB");
    const nem::Buffer* list = ed.findBuffer(L"*Completions*");
    check(ask.input == L"kill-r" && completionsOf(ed) == L"2 possible completions:\nkill-region     kill-ring-save\n" && list &&
              list->readOnly() && !list->modified() && list->majorMode == L"completion-list-mode" && windowCount() == 2 &&
              &ed.frames().selectedWindow() == selected,
          L"TAB lists the candidates in *Completions* below, keeping the selected window");
    ask.input = L"kill-ri";
    flashed.clear();
    ed.feedKey(L"TAB");
    check(ask.input == L"kill-ring-save" && flashed == L" [Sole completion]" &&
              completionsOf(ed) == L"1 possible completions:\nkill-ring-save\n" && windowCount() == 2,
          L"TAB completes the sole one and rebuilds the shown list");
    ask.quit();
    check(!ed.findBuffer(L"*Completions*") && windowCount() == 1, L"leaving the minibuffer removes the window and the buffer");

    // 窓が 2 つなら、いまの窓でない方を借りて、閉じたら元のバッファを出し直す
    ed.getOrCreateBuffer(L"other");
    ed.registry.call(L"split-window-below");
    ed.frames().current().windows()[1]->show(*ed.findBuffer(L"other"));
    ed.feedKeys(L"M-x");
    ask.input = L"kill-r";
    ed.feedKey(L"TAB");
    const bool borrowed = windowCount() == 2 && ed.frames().current().windows()[1]->buffer().name() == L"*Completions*";
    ask.quit();
    check(borrowed && windowCount() == 2 && ed.frames().current().windows()[1]->buffer().name() == L"other" &&
              !ed.findBuffer(L"*Completions*"),
          L"with two windows *Completions* borrows the other one and gives it back");
    ed.registry.call(L"delete-other-windows");

    // 同じバッファを 2 つの窓で別の位置に出していても、借りた窓のポイントと先頭行はそのまま戻る
    {
        std::wstring rows;
        for (int i = 1; i <= 100; ++i) rows += L"row " + std::to_wstring(i) + L"\n";
        ed.getOrCreateBuffer(L"hundred");
        ed.switchToBuffer(L"hundred");
        setText(ed, rows.c_str(), 0);
        ed.registry.call(L"split-window-below");
        nem::Window* lower = ed.frames().current().windows()[1];
        lower->gotoPoint(ed.currentBuffer().lineStartOfLine(90));
        lower->setStartLine(80);
        const long long wasPoint = lower->point(), wasStart = lower->startLine();
        ed.feedKeys(L"M-x");
        ask.input = L"kill-r";
        ed.feedKey(L"TAB");
        ask.quit();
        check(lower->buffer().name() == L"hundred" && lower->point() == wasPoint && lower->startLine() == wasStart &&
                  !lower->recenterRequested && ed.currentBuffer().point() == 0,
              L"*Completions* gives a borrowed window back with its own point and scroll position");
        ed.registry.call(L"delete-other-windows");
        // 窓が 1 つで分けたときも、元の窓の先頭行は戻る
        nem::Window& only = ed.frames().selectedWindow();
        only.setStartLine(40);
        only.gotoPoint(ed.currentBuffer().lineStartOfLine(55));
        ed.syncPointFromWindow();
        ed.feedKeys(L"M-x");
        ask.input = L"kill-r";
        ed.feedKey(L"TAB");
        only.setStartLine(52); // 半分の高さで描くと先頭行が動く
        ask.quit();
        check(windowCount() == 1 && only.startLine() == 40 && only.point() == ed.currentBuffer().lineStartOfLine(55),
              L"*Completions* restores the scroll position of the window it split");
        ed.switchToBuffer(L"*scratch*");
        ed.currentBuffer().setDefaultDirectory(dir.path.wstring());
    }

    ed.feedKeys(L"M-x");
    ask.input = L"find";
    ed.feedKey(L"SPC");
    check(ask.input == L"find-", L"SPC completes up to the next word boundary in M-x");
    ask.input = L"zzz-no";
    ed.registry.call(L"minibuffer-completion-help");
    check(flashed == L" [No match]", L"minibuffer-completion-help: [No match]");
    ask.input = L"kill-r";
    ed.registry.call(L"minibuffer-completion-help");
    check(completionsOf(ed).rfind(L"2 possible completions:\n", 0) == 0, L"minibuffer-completion-help lists in *Completions*");
    ask.quit();

    bool unwired = false;
    ed.feedKeys(L"M-x");
    try { ed.registry.call(L"exit-minibuffer"); } catch (const nem::NemError& e) { unwired = e.message.rfind(L"未実装: exit-minibuffer", 0) == 0; }
    ask.quit();
    check(unwired, L"exit-minibuffer says so when the window has no confirm hook");

    // ---- RET（exit-minibuffer。一致を要る読み込み） ----
    std::vector<std::wstring> confirmed;
    ed.confirmMinibuffer = [&] { confirmed.push_back(ask.input); ask.answer(); };
    std::vector<std::wstring> got;
    auto askStrict = [&](const wchar_t* typed) {
        nem::AskOptions o;
        o.candidates = {L"alpha", L"alpha-two", L"beta"};
        o.requireMatch = true;
        ed.askString(L"Pick: ", L"minibuffer", [&got](const std::wstring& s) { got.push_back(s); }, o);
        ask.input = typed;
        flashed.clear();
        ed.registry.call(L"exit-minibuffer");
    };
    askStrict(L"be");
    const bool completedAndLeft = got == std::vector<std::wstring>{L"beta"} && !ask.reading;
    askStrict(L"");
    const bool emptyAccepted = got.size() == 2 && got[1].empty() && !ask.reading;
    askStrict(L"alpha");
    const bool exactAccepted = got.size() == 3 && got[2] == L"alpha";
    check(completedAndLeft && emptyAccepted && exactAccepted, L"RET with require-match: a sole completion, an empty input and an exact name are accepted");
    askStrict(L"al");
    const bool incomplete = ask.reading && ask.input == L"alpha" && flashed == L" [Incomplete]" && ed.findBuffer(L"*Completions*");
    ask.quit();
    askStrict(L"zzz");
    check(incomplete && ask.reading && flashed == L" [No match]" && got.size() == 3,
          L"RET with require-match: [Incomplete] with the list, and [No match] keeps the minibuffer open");
    ask.quit();
    ed.feedKeys(L"C-x b");
    ask.input = L"brand-new";
    ed.registry.call(L"exit-minibuffer");
    check(ed.currentBuffer().name() == L"brand-new", L"RET without require-match takes the input as it is");
    ed.switchToBuffer(L"*scratch*");
    ed.currentBuffer().setDefaultDirectory(dir.path.wstring());

    // 窓が尋ねる口を通らずに開く問いは beginAsking で伝える。前の問いの候補は残らない
    ed.feedKeys(L"M-x");
    ask.quit();
    ed.beginAsking(L"", nem::AskOptions{});
    ask.reading = true;
    ask.histories.push_back(L"");
    ask.input = L"kill-r";
    flashed.clear();
    ed.registry.call(L"minibuffer-complete");
    check(ask.input == L"kill-r" && flashed == L" [No completions]", L"beginAsking drops the completion of the previous prompt");
    ask.quit();

    // ---- ファイル名 ----
    ed.feedKeys(L"C-x C-f");
    ask.input = ask.input + L"al";
    ed.feedKey(L"TAB");
    check(ask.input.size() > 9 && ask.input.substr(ask.input.size() - 9) == L"Alpha.txt", L"TAB completes a file name, ignoring case");
    ask.quit();
    // 初期値の後ろに打ち足した絶対パスと ~（W-10。打った書き方は保つ）
    ed.currentBuffer().setDefaultDirectory((dir.path / L"subdir").wstring());
    ed.feedKeys(L"C-x C-f");
    const std::wstring typed = ask.input + dir.path.wstring() + L"\\Alp";
    ask.input = typed;
    ed.feedKey(L"TAB");
    check(ask.input == typed + L"ha.txt", L"TAB completes an absolute path typed after the initial directory");
    ask.quit();
    {
        wchar_t previous[MAX_PATH * 4] = {};
        const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", previous, static_cast<DWORD>(std::size(previous)));
        SetEnvironmentVariableW(L"USERPROFILE", dir.path.wstring().c_str());
        ed.feedKeys(L"C-x C-f");
        const std::wstring home = ask.input + L"~\\sub";
        ask.input = home;
        ed.feedKey(L"TAB");
        const bool tilde = ask.input == home + L"dir\\";
        ask.quit();
        SetEnvironmentVariableW(L"USERPROFILE", n > 0 && n < std::size(previous) ? previous : nullptr);
        check(tilde, L"TAB completes a ~ path typed after the initial directory");
    }
    ed.currentBuffer().setDefaultDirectory(dir.path.wstring());
    ed.feedKeys(L"M-x");
    ask.answer(std::wstring(L"cd"));
    const std::wstring cdInitial = ask.input;
    ed.feedKey(L"TAB");
    check(ask.input == cdInitial + L"subdir\\", L"TAB in M-x cd offers directories only");
    ask.quit();
    ed.feedKeys(L"C-x C-f");
    ed.feedKey(L"TAB");
    check(completionsOf(ed) == L"2 possible completions:\nAlpha.txt  subdir\\\n", L"the file list shows names without the directory part");
    ask.quit();
    ed.feedKeys(L"C-x C-f");
    ask.input = L"a b";
    ed.feedKey(L"SPC");
    check(ask.input == L"a b ", L"SPC inserts a space where the prompt has no word completion");
    ask.quit();

    auto candidates = [&ed](const wchar_t* kind, const wchar_t* input) {
        Value a = Value::obj();
        a.set(L"kind", Value::string(kind));
        a.set(L"input", Value::string(input));
        std::vector<std::wstring> out;
        for (const Value& v : ed.registry.call(L"completing-read-candidates", a).list) out.push_back(v.s);
        return out;
    };
    check(candidates(L"file", L"") == std::vector<std::wstring>{L"Alpha.txt", L"subdir\\"} &&
              candidates(L"file", L".") == std::vector<std::wstring>{L".hidden"} && candidates(L"buffer", L"*scr") == std::vector<std::wstring>{L"*scratch*"},
          L"completing-read-candidates: files (directories end with a separator, dot files only when typed) and buffers");
    bool refused = false;
    try { candidates(L"nope", L""); } catch (const nem::NemError& e) { refused = e.message == L"kind は command・buffer・file のどれか: nope"; }
    check(refused, L"completing-read-candidates refuses an unknown kind");

    // M-x で呼んだコマンドは execute-extended-command の内側で走る。それでも領域は下りる
    setText(ed, L"one two", 0);
    ed.currentBuffer().setMark(0);
    ed.currentBuffer().markActive = true;
    ed.currentBuffer().setPoint(3);
    ed.syncPointToWindow();
    mx(ed, ask, L"kill-ring-save");
    check(!ed.currentBuffer().markActive && ed.currentBuffer().text() == L"one two" && ed.killRingEntry(0) == std::wstring(L"one"),
          L"M-x kill-ring-save deactivates the region like the key does");

    // M-w と C-x u のエコー（nem.mac と同じ文言）
    ed.currentBuffer().setMark(0);
    ed.currentBuffer().setPoint(3);
    ed.syncPointToWindow();
    ed.feedKey(L"M-w");
    const bool saved = ed.currentMessage() == L"Saved text from region";
    ed.feedKey(L"C-k");
    ed.feedKeys(L"C-x u");
    check(saved && ed.currentMessage() == L"Undo" && ed.currentBuffer().text() == L"one two",
          L"M-w echoes 'Saved text from region' and C-x u echoes 'Undo'");

    // erase-buffer（読み取り専用は拒む）
    setText(ed, L"abc");
    ed.registry.call(L"erase-buffer");
    const bool erased = ed.currentBuffer().text().empty();
    setText(ed, L"abc");
    ed.modes.setMajorMode(ed.currentBufferId(), L"special-mode");
    bool readOnly = false;
    try { ed.registry.call(L"erase-buffer"); } catch (const nem::NemError& e) { readOnly = e.message.rfind(L"Buffer is read-only: ", 0) == 0; }
    check(erased && readOnly && ed.currentBuffer().text() == L"abc", L"erase-buffer empties the buffer and refuses a read-only one");
}

// NemAssist は NemWin の別の口（AssistHost.readString）で尋ねる。そこの答えも履歴に残る。
void assistHistory(Check check) {
    std::vector<std::wstring> histories;
    nem::assist::AssistHost host;
    host.readString = [&histories](const std::wstring&, std::vector<std::wstring>, bool, const std::wstring& history,
                                   std::function<void(std::optional<std::wstring>)> done) {
        histories.push_back(history);
        done(std::wstring(L"ollama")); // 鍵の要らない提供元（資格情報には触れない）
    };
    host.readSecret = [](const std::wstring&, std::function<void(std::optional<std::wstring>)> done) { done(std::nullopt); };
    SweepEditor s(std::move(host));
    clearHistory(s.ed);
    s.ed.registry.run(L"llm-set-api-key");
    check(histories == std::vector<std::wstring>{L"llm-provider"} &&
              historyOf(s.ed, L"llm-provider") == std::vector<std::wstring>{L"ollama"},
          L"history: NemAssist prompts record their answers too");
}

} // namespace

void runInteractiveTests(Check check) {
    const std::pair<const wchar_t*, void (*)(Check)> blocks[] = {
        {L"sweep", sweep},
        {L"saveAndWrite", saveAndWrite},
        {L"substitutePaths", substitutePaths},
        {L"startupDirectories", startupDirectories},
        {L"filesAndDirectories", filesAndDirectories},
        {L"textCommands", textCommands},
        {L"historyKeys", historyKeys},
        {L"assistHistory", assistHistory},
        {L"completionCommands", completionCommands},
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
