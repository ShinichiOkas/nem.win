// EditorIntegrationTests.cpp: Editor の統合点（Frames・部分編集・set-option の 2 段の対話・機能群の宣言）の検査。
//   台本 10（buffer-list の順・split/delete/other-window）・08（buffer-lines/search-lines）・15（apply-patch）を nem-spec を通さず直接叩き、
//   機能群のコマンドの宣言が external/nem.mac/docs/spec/generated/registry.json（名前・引数の名前と型）に一致するかを見る。
//   Win32 の窓・描画・WebView2 は使わない。
#include "NemCore/Coding.h"
#include "NemCore/Editor.h"
#include "NemCore/FileIO.h"
#include "NemCore/ProcessRunner.h"
#include "NemCore/TerminalSession.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace nemtest {

// registry.json を探す（カレントと exe の場所から上へ辿る）。無ければ空。InteractiveTests.cpp も使う。
std::wstring findRegistryJson() {
    const std::filesystem::path rel = std::filesystem::path(L"external") / L"nem.mac" / L"docs" / L"spec" / L"generated" / L"registry.json";
    std::vector<std::filesystem::path> starts;
    std::error_code ec;
    starts.push_back(std::filesystem::current_path(ec));
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (n > 0 && n < std::size(buf)) starts.push_back(std::filesystem::path(std::wstring(buf, n)).parent_path());
    for (std::filesystem::path p : starts) {
        for (int i = 0; i < 8 && !p.empty(); ++i) {
            std::filesystem::path c = p / rel;
            if (std::filesystem::exists(c, ec)) return c.wstring();
            std::filesystem::path parent = p.parent_path();
            if (parent == p) break;
            p = parent;
        }
    }
    return L"";
}

namespace {

using nem::Value;

std::wstring errorOf(nem::Editor& ed, const wchar_t* name, const Value& args = Value::obj()) {
    try { ed.registry.call(name, args); return L""; } catch (const nem::NemError& e) { return e.message; }
}

std::vector<std::wstring> namesOf(const Value& list) {
    std::vector<std::wstring> out;
    for (const Value& e : list.list) { const Value* n = e.get(L"name"); out.push_back(n && n->isString() ? n->s : L"?"); }
    return out;
}


// ---- 台本 10: バッファの一覧の順・窓・フレーム ----
void test10(void (*check)(bool, const wchar_t*)) {
    nem::Editor ed;
    check(ed.currentBuffer().name() == L"*scratch*" && ed.frames().count() == 1 && ed.frames().current().windows().size() == 1,
          L"editor: starts with one frame, one window, *scratch*");

    Value a = Value::obj(); a.set(L"name", Value::string(L"x.txt"));
    ed.registry.call(L"switch-to-buffer", a);
    Value b = Value::obj(); b.set(L"name", Value::string(L"x.txt<2>"));
    ed.registry.call(L"switch-to-buffer", b);
    check(ed.currentBuffer().name() == L"x.txt<2>", L"switch-to-buffer: current is x.txt<2>");

    auto names = namesOf(ed.registry.call(L"buffer-list"));
    check(names.size() == 3 && names[0] == L"*scratch*" && names[1] == L"x.txt" && names[2] == L"x.txt<2>",
          L"buffer-list: least recently used first, current last [*scratch*, x.txt, x.txt<2>]");

    // split-window-below: 2 つの窓、どちらも x.txt<2>・ポイント 0。選んでいる窓は元のまま
    ed.registry.call(L"split-window-below");
    Value wl = ed.registry.call(L"window-list");
    bool twoSame = wl.list.size() == 2;
    for (const Value& w : wl.list) {
        const Value* bn = w.get(L"buffer"); const Value* pt = w.get(L"point");
        if (!(bn && bn->isString() && bn->s == L"x.txt<2>" && pt && pt->isInt() && pt->i == 0)) twoSame = false;
    }
    check(twoSame, L"split-window-below: two windows on x.txt<2> at point 0");
    const Value* sel0 = wl.list.size() == 2 ? wl.list[0].get(L"selected") : nullptr;
    check(sel0 && sel0->isBool() && sel0->b, L"split-window-below: selection stays on the original (first) window");

    // other-window で 2 つ目を選び、そこで switch-to-buffer すると、その窓だけが替わる
    ed.registry.call(L"other-window");
    ed.registry.call(L"switch-to-buffer", a);
    wl = ed.registry.call(L"window-list");
    const Value* b0 = wl.list.size() == 2 ? wl.list[0].get(L"buffer") : nullptr;
    const Value* b1 = wl.list.size() == 2 ? wl.list[1].get(L"buffer") : nullptr;
    check(b0 && b1 && b0->s == L"x.txt<2>" && b1->s == L"x.txt" && ed.currentBuffer().name() == L"x.txt",
          L"other-window + switch-to-buffer: only the selected window changes");

    // 窓ごとのポイント: 2 つ目の窓で動かしても 1 つ目の窓のポイントは動かない
    ed.currentBuffer().setText(L"abc\ndef\n");
    Value g = Value::obj(); g.set(L"position", Value::integer(5));
    try { ed.registry.call(L"goto-char", g); } catch (const nem::NemError&) { ed.currentBuffer().setPoint(5); }
    ed.registry.call(L"other-window");
    check(ed.currentBuffer().name() == L"x.txt<2>" && ed.frames().selectedWindow().point() == 0,
          L"other-window: back on first window, its own point (0) is restored");
    ed.registry.call(L"other-window");
    check(ed.currentBuffer().name() == L"x.txt" && ed.currentBuffer().point() == 5, L"window point is kept per window (5)");

    // delete-other-windows → 1 つ。delete-window の最後の 1 つは誤り
    ed.registry.call(L"delete-other-windows");
    check(ed.frames().current().windows().size() == 1 && ed.currentBuffer().name() == L"x.txt", L"delete-other-windows: one window remains (x.txt)");
    check(errorOf(ed, L"delete-window") == L"Attempt to delete minibuffer or sole ordinary window", L"delete-window on sole window -> error wording");

    // kill-buffer（いまのバッファ）: 窓は代わりのバッファに替わり、一覧から消える。いまが末尾
    ed.registry.call(L"kill-buffer");
    names = namesOf(ed.registry.call(L"buffer-list"));
    bool gone = true; for (auto& n : names) if (n == L"x.txt") gone = false;
    check(gone && names.size() == 2 && names.back() == ed.currentBuffer().name(), L"kill-buffer: removed from list, window shows fallback, current last");
    check(ed.frames().selectedWindow().buffer().name() == ed.currentBuffer().name(), L"kill-buffer: selected window and currentBuffer agree");

    // フレーム
    Value fid = ed.registry.call(L"make-frame");
    check(fid.isInt() && ed.frames().count() == 2, L"make-frame: returns id, two frames");
    Value fl = ed.registry.call(L"frame-list");
    check(fl.list.size() == 2, L"frame-list: two entries");
    ed.registry.call(L"other-frame");
    ed.registry.call(L"delete-other-frames");
    check(ed.frames().count() == 1, L"delete-other-frames: one frame");
    check(errorOf(ed, L"delete-frame") == L"Attempt to delete the sole visible or iconified frame", L"delete-frame on sole frame -> error wording");

    // list-buffers: *Buffer List* が他の窓に出る（窓が 1 つなら分けてから）。選んでいる窓は変わらない
    std::wstring before = ed.currentBuffer().name();
    ed.registry.call(L"list-buffers");
    bool shown = false;
    for (nem::Window* w : ed.frames().current().windows()) if (w->buffer().name() == L"*Buffer List*") shown = true;
    check(shown && ed.frames().current().windows().size() == 2 && ed.currentBuffer().name() == before,
          L"list-buffers: *Buffer List* in the other window, selection unchanged");
    nem::Buffer* lb = ed.findBuffer(L"*Buffer List*");
    check(lb && lb->majorMode == L"buffer-menu-mode" && lb->text().find(L"*scratch*") != std::wstring::npos, L"list-buffers: buffer-menu-mode, lists *scratch*");

    // buffer-menu-this-window: 一覧でない行は誤り
    check(errorOf(ed, L"buffer-menu-this-window") == L"この行にバッファはありません", L"buffer-menu-this-window outside *Buffer List* -> error wording");
}

// ---- 台本 08: buffer-lines / search-lines（buffer 引数の解決はここ） ----
void test08(void (*check)(bool, const wchar_t*)) {
    nem::Editor ed;
    ed.currentBuffer().setText(L"alpha\nbeta\ngamma\n");
    Value r = ed.registry.call(L"buffer-lines");
    check(r.isString() && r.s.find(L"*scratch*: 1-") == 0 && r.s.find(L"| alpha") != std::wstring::npos, L"buffer-lines: header and numbered lines");
    // alpha・beta・gamma はどれも a で終わるので a$ では全行に当たる。先頭が a か g の行（alpha・gamma）に絞る
    Value s = Value::obj(); s.set(L"regexp", Value::string(L"^[ag]"));
    r = ed.registry.call(L"search-lines", s);
    check(r.isString() && r.s.find(L"| alpha") != std::wstring::npos && r.s.find(L"| beta") == std::wstring::npos && r.s.find(L"| gamma") != std::wstring::npos,
          L"search-lines: matching lines only");
    Value o = Value::obj(); o.set(L"name", Value::string(L"other"));
    ed.registry.call(L"switch-to-buffer", o);
    Value bl = Value::obj(); bl.set(L"buffer", Value::string(L"*scratch*"));
    r = ed.registry.call(L"buffer-lines", bl);
    check(r.isString() && r.s.find(L"| beta") != std::wstring::npos, L"buffer-lines {buffer}: reads the named buffer");
    Value nb = Value::obj(); nb.set(L"buffer", Value::string(L"nope"));
    check(errorOf(ed, L"buffer-lines", nb) == L"No such buffer: nope", L"buffer-lines unknown buffer -> No such buffer: nope");
}

// ---- 台本 15: apply-patch / replace-text ----
void test15(void (*check)(bool, const wchar_t*)) {
    nem::Editor ed;
    ed.currentBuffer().setText(L"one\ntwo\nthree\n");
    Value p = Value::obj();
    p.set(L"patch", Value::string(L"--- a\n+++ b\n@@ -1,3 +1,3 @@\n one\n-two\n+TWO\n three\n"));
    Value r = ed.registry.call(L"apply-patch", p);
    check(r.isString() && r.s.find(L"ok: ") == 0 && ed.currentBuffer().text() == L"one\nTWO\nthree\n", L"apply-patch: unified diff applied, returns ok:");
    check(ed.currentMessage().find(L"パッチを当てました") == 0, L"apply-patch: echo パッチを当てました");
    Value rt = Value::obj(); rt.set(L"old", Value::string(L"TWO")); rt.set(L"new", Value::string(L"two"));
    r = ed.registry.call(L"replace-text", rt);
    check(r.isString() && r.s.find(L"ok: 1 か所") == 0 && ed.currentBuffer().text() == L"one\ntwo\nthree\n", L"replace-text: one occurrence");
    ed.currentBuffer().setReadOnly(true);
    check(errorOf(ed, L"replace-text", rt) == L"Buffer is read-only: *scratch*", L"replace-text on read-only -> Buffer is read-only: *scratch*");
}

// ---- set-option の 2 段の対話（options.md §1.4） ----
void testSetOption(void (*check)(bool, const wchar_t*)) {
    nem::Editor ed;
    std::vector<std::wstring> prompts;
    std::vector<std::wstring> answers = {L"tab-width", L"3"};
    ed.askString = [&](const std::wstring& prompt, const std::wstring&, std::function<void(const std::wstring&)> done) {
        prompts.push_back(prompt);
        std::wstring a = answers.empty() ? L"" : answers.front();
        if (!answers.empty()) answers.erase(answers.begin());
        done(a);
    };
    ed.registry.run(L"set-option");
    check(prompts.size() == 2 && prompts[0] == L"Set option: " && prompts[1].find(L"Set tab-width to (integer, now ") == 0,
          L"set-option: two prompts 'Set option: ' then 'Set <name> to (<type>, now <value>): '");
    Value tw = ed.options.value(L"tab-width", ed.currentBufferId());
    check(tw.isInt() && tw.i == 3, L"set-option: value parsed with parseInput (tab-width = 3)");
    check(ed.currentMessage() == L"tab-width = 3", L"set-option: echo '<name> = <value>'");

    // C-u → local
    answers = {L"tab-width", L"5"};
    ed.registry.run(L"set-option", 4);
    check(ed.options.hasLocal(L"tab-width", ed.currentBufferId()) && ed.options.value(L"tab-width", ed.currentBufferId()).i == 5,
          L"set-option with C-u: buffer-local value");

    // 型に合わない入力は parseInput の誤り（投げる）
    answers = {L"tab-width", L"abc"};
    bool threw = false;
    try { ed.registry.run(L"set-option"); } catch (const nem::NemError&) { threw = true; }
    check(threw, L"set-option: non-integer input for integer option -> NemError from parseInput");

    // 口が無ければ「対話では集められません」
    nem::Editor ed2;
    bool threw2 = false;
    try { ed2.registry.run(L"set-option"); } catch (const nem::NemError& e) { threw2 = e.message.find(L"対話では集められません") != std::wstring::npos; }
    check(threw2, L"set-option without askString -> cannot collect interactively");
}

// ---- describe-option・customize-group・customize-option の引数無しの対話（nem.mac の readString の問い） ----
void testOptionPrompts(void (*check)(bool, const wchar_t*)) {
    nem::Editor ed;
    std::vector<std::wstring> prompts, histories;
    std::wstring answer;
    ed.askString = [&](const std::wstring& prompt, const std::wstring& history, std::function<void(const std::wstring&)> done) {
        prompts.push_back(prompt);
        histories.push_back(history);
        done(answer);
    };
    std::wstring helpName, helpText;
    ed.host.showSpecialBuffer = [&](const std::wstring& name, const std::wstring& text, const std::wstring&) { helpName = name; helpText = text; };

    // describe-option: 問い「Describe option: 」→ 名前を受けて *Help* に出す
    answer = L"tab-width";
    ed.registry.run(L"describe-option");
    check(prompts.size() == 1 && prompts[0] == L"Describe option: " && histories[0] == L"option", L"describe-option: asks 'Describe option: ' (history option)");
    check(helpName == L"*Help*" && helpText.find(L"tab-width") == 0, L"describe-option: answer shown in *Help*");

    // 引数ありの呼び出し（call）は問わない
    prompts.clear(); helpName.clear();
    Value a = Value::obj(); a.set(L"name", Value::string(L"tab-width"));
    ed.registry.call(L"describe-option", a);
    check(prompts.empty() && helpName == L"*Help*", L"describe-option with name argument: no prompt");

    // 無い名前は 設定項目がありません（問いの後の誤り）
    answer = L"no-such-option";
    bool threw = false;
    try { ed.registry.run(L"describe-option"); } catch (const nem::NemError& e) { threw = e.message == L"設定項目がありません: no-such-option"; }
    check(threw, L"describe-option: unknown name -> 設定項目がありません: <name>");

    // customize-group: 問い「Customize group: 」
    prompts.clear(); histories.clear();
    answer = L"faces";
    ed.registry.run(L"customize-group");
    check(prompts.size() == 1 && prompts[0] == L"Customize group: ", L"customize-group: asks 'Customize group: '");

    // customize-option: 問い「Customize option: 」（履歴 option）
    prompts.clear(); histories.clear();
    answer = L"tab-width";
    ed.registry.run(L"customize-option");
    check(prompts.size() == 1 && prompts[0] == L"Customize option: " && histories[0] == L"option", L"customize-option: asks 'Customize option: ' (history option)");
    answer = L"no-such-option";
    bool threw2 = false;
    try { ed.registry.run(L"customize-option"); } catch (const nem::NemError& e) { threw2 = e.message == L"設定項目がありません: no-such-option"; }
    check(threw2, L"customize-option: unknown name -> 設定項目がありません: <name>");

    // 引数ありなら問わない
    prompts.clear();
    Value g = Value::obj(); g.set(L"group", Value::string(L"faces"));
    ed.registry.call(L"customize-group", g);
    Value o = Value::obj(); o.set(L"name", Value::string(L"tab-width"));
    ed.registry.call(L"customize-option", o);
    check(prompts.empty(), L"customize-group/customize-option with arguments: no prompt");

    // 口が無ければ「対話では集められません」
    nem::Editor ed2;
    bool threw3 = false;
    try { ed2.registry.run(L"describe-option"); } catch (const nem::NemError& e) { threw3 = e.message.find(L"対話では集められません") != std::wstring::npos; }
    check(threw3, L"describe-option without askString -> cannot collect interactively");

    // ---- 4 引数の差し込み: 補完候補・requireMatch・asciiOnly・spaceCompletes が届く（nem.mac の CompletionTable と同じ値） ----
    nem::Editor ed3;
    std::vector<nem::AskOptions> opts;
    std::vector<std::wstring> hist3;
    std::wstring answer3;
    ed3.askString = [&](const std::wstring&, const std::wstring& history, std::function<void(const std::wstring&)> done, const nem::AskOptions& o) {
        opts.push_back(o);
        hist3.push_back(history);
        done(answer3);
    };
    ed3.host.showSpecialBuffer = [](const std::wstring&, const std::wstring&, const std::wstring&) {};
    auto has = [](const std::vector<std::wstring>& v, const std::wstring& s) { return std::find(v.begin(), v.end(), s) != v.end(); };

    // describe-option: 設定項目名の一覧・requireMatch・asciiOnly・spaceCompletes・履歴 option
    answer3 = L"tab-width";
    ed3.registry.run(L"describe-option");
    check(opts.size() == 1 && opts[0].candidates == ed3.options.names() && has(opts[0].candidates, L"tab-width")
              && opts[0].requireMatch && opts[0].asciiOnly && opts[0].spaceCompletes && hist3[0] == L"option",
          L"describe-option: candidates = option names, requireMatch, asciiOnly, spaceCompletes, history option");

    // customize-option: 同じ
    opts.clear(); hist3.clear();
    ed3.registry.run(L"customize-option");
    check(opts.size() == 1 && opts[0].candidates == ed3.options.names() && opts[0].requireMatch && opts[0].asciiOnly && opts[0].spaceCompletes
              && hist3[0] == L"option",
          L"customize-option: candidates = option names, requireMatch, asciiOnly, spaceCompletes, history option");

    // customize-group: 群の一覧 + faces・requireMatch・asciiOnly なし・履歴 minibuffer
    opts.clear(); hist3.clear();
    answer3 = L"faces";
    ed3.registry.run(L"customize-group");
    bool groupsOk = opts.size() == 1 && has(opts[0].candidates, L"faces") && opts[0].requireMatch && !opts[0].asciiOnly && !opts[0].spaceCompletes
                    && hist3[0] == L"minibuffer";
    if (groupsOk) {
        for (const std::wstring& n : ed3.options.names()) {
            const nem::OptionDecl* d = ed3.options.find(n);
            if (d && !has(opts[0].candidates, d->group)) groupsOk = false;
        }
    }
    check(groupsOk, L"customize-group: candidates = groups + faces, requireMatch, no asciiOnly, history minibuffer");

    // set-option: 1 段目は設定項目名の補完（requireMatch・asciiOnly・spaceCompletes・履歴 option）、2 段目は補完なし（履歴 minibuffer）
    opts.clear(); hist3.clear();
    std::vector<std::wstring> answers3 = {L"tab-width", L"7"};
    ed3.askString = [&](const std::wstring&, const std::wstring& history, std::function<void(const std::wstring&)> done, const nem::AskOptions& o) {
        opts.push_back(o);
        hist3.push_back(history);
        std::wstring a = answers3.empty() ? L"" : answers3.front();
        if (!answers3.empty()) answers3.erase(answers3.begin());
        done(a);
    };
    ed3.registry.run(L"set-option");
    check(opts.size() == 2 && opts[0].candidates == ed3.options.names() && opts[0].requireMatch && opts[0].asciiOnly && opts[0].spaceCompletes
              && hist3[0] == L"option" && opts[1].candidates.empty() && !opts[1].requireMatch && !opts[1].asciiOnly && hist3[1] == L"minibuffer",
          L"set-option: 1st prompt option-name completion (history option), 2nd prompt no completion (history minibuffer)");
    check(ed3.options.value(L"tab-width", ed3.currentBufferId()).i == 7, L"set-option via 4-arg askString: value set");

    // describe-command・where-is: 実装済みのコマンド名・requireMatch・asciiOnly・spaceCompletes・履歴 command
    opts.clear(); hist3.clear();
    answers3 = {L"describe-option", L"describe-option"};
    ed3.registry.run(L"describe-command");
    ed3.registry.run(L"where-is");
    check(opts.size() == 2 && has(opts[0].candidates, L"describe-option") && opts[0].requireMatch && opts[0].asciiOnly && opts[0].spaceCompletes
              && hist3[0] == L"command" && has(opts[1].candidates, L"where-is") && opts[1].requireMatch && hist3[1] == L"command",
          L"describe-command/where-is: candidates = implemented command names, requireMatch, asciiOnly, history command");
    bool noUnimpl = true;
    for (const std::wstring& n : opts[0].candidates) { const nem::Command* c = ed3.registry.find(n); if (!c || !c->implemented) noUnimpl = false; }
    check(noUnimpl, L"describe-command: unimplemented commands are not candidates");

    // 3 引数の差し込みもそのまま通る（候補と旗は捨てる）
    nem::Editor ed4;
    std::wstring p4;
    ed4.askString = [&](const std::wstring& prompt, const std::wstring&, std::function<void(const std::wstring&)> done) { p4 = prompt; done(L"tab-width"); };
    ed4.host.showSpecialBuffer = [](const std::wstring&, const std::wstring&, const std::wstring&) {};
    ed4.registry.run(L"describe-option");
    check(p4 == L"Describe option: ", L"askString with 3-arg hook still works (options dropped)");

    // ---- 残りの askString の対話（nem.mac の readString に揃えた問い・候補・旗・履歴・initial。load-file は NemScript なので見ない） ----
    nem::Editor ed5;
    std::vector<std::wstring> p5, h5;
    std::vector<nem::AskOptions> o5;
    std::vector<std::wstring> answers5;
    bool answer5 = true;   // false なら記録だけして done を呼ばない（本文を走らせない: 保存した履歴・マクロに触る物）
    ed5.askString = [&](const std::wstring& prompt, const std::wstring& history, std::function<void(const std::wstring&)> done, const nem::AskOptions& o) {
        p5.push_back(prompt); h5.push_back(history); o5.push_back(o);
        if (!answer5) return;
        std::wstring a = answers5.empty() ? L"" : answers5.front();
        if (!answers5.empty()) answers5.erase(answers5.begin());
        done(a);
    };
    ed5.host.showSpecialBuffer = [](const std::wstring&, const std::wstring&, const std::wstring&) {};
    auto reset5 = [&] { p5.clear(); h5.clear(); o5.clear(); answers5.clear(); answer5 = true; };
    auto run5 = [&](const wchar_t* name, const std::optional<long long>& prefix = std::nullopt) {
        try { ed5.registry.run(name, prefix); } catch (const nem::NemError&) {}
    };

    // switch-to-buffer: バッファ名の候補・requireMatch なし・履歴 buffer・問いに既定（他のバッファ）
    ed5.getOrCreateBuffer(L"alpha");
    reset5(); answers5 = {L"alpha"};
    run5(L"switch-to-buffer");
    check(p5.size() == 1 && p5[0].rfind(L"Switch to buffer (default ", 0) == 0 && h5[0] == L"buffer" && has(o5[0].candidates, L"alpha")
              && has(o5[0].candidates, L"*scratch*") && !o5[0].requireMatch && ed5.currentBuffer().name() == L"alpha",
          L"switch-to-buffer: asks 'Switch to buffer (default ...): ', candidates = buffer names, no requireMatch, history buffer");

    // kill-buffer: 候補はバッファ名・requireMatch・履歴 buffer・空の答えは現在のバッファ
    reset5(); answers5 = {L""};
    run5(L"kill-buffer");
    check(p5.size() == 1 && p5[0] == L"Kill buffer (default alpha): " && h5[0] == L"buffer" && o5[0].requireMatch && has(o5[0].candidates, L"alpha")
              && ed5.currentBuffer().name() != L"alpha",
          L"kill-buffer: asks 'Kill buffer (default <current>): ', requireMatch, history buffer, empty answer = current");

    // switch-to-buffer-other-frame: 同じ候補・履歴 buffer（本文は走らせない）
    reset5(); answer5 = false;
    run5(L"switch-to-buffer-other-frame");
    check(p5.size() == 1 && p5[0].rfind(L"Switch to buffer in other frame (default ", 0) == 0 && h5[0] == L"buffer" && has(o5[0].candidates, L"*scratch*"),
          L"switch-to-buffer-other-frame: asks 'Switch to buffer in other frame (default ...): ', buffer candidates, history buffer");

    // execute-extended-command: 実装済みのコマンド名・requireMatch・asciiOnly・spaceCompletes・履歴 command。前後の空白は捨てる。C-u 4 で "4 M-x "
    reset5(); answers5 = {L"  describe-option ", L"tab-width"};
    run5(L"execute-extended-command");
    check(p5.size() == 2 && p5[0] == L"M-x " && h5[0] == L"command" && has(o5[0].candidates, L"describe-option") && o5[0].requireMatch && o5[0].asciiOnly
              && o5[0].spaceCompletes && p5[1] == L"Describe option: ",
          L"execute-extended-command: asks 'M-x ', implemented command names, requireMatch, asciiOnly, spaceCompletes, history command, trims input");
    bool noUnimpl5 = p5.size() == 2;
    if (noUnimpl5) for (const std::wstring& n : o5[0].candidates) { const nem::Command* c = ed5.registry.find(n); if (!c || !c->implemented) noUnimpl5 = false; }
    check(noUnimpl5, L"execute-extended-command: unimplemented commands are not candidates");
    reset5(); answer5 = false;
    run5(L"execute-extended-command", 4);
    check(p5.size() == 1 && p5[0] == L"4 M-x ", L"execute-extended-command with prefix: asks '4 M-x '");

    // キーボードマクロ: name-last-kbd-macro（補完なし・履歴 minibuffer）・delete-kbd-macro（名前付きマクロの候補・requireMatch・履歴 minibuffer）
    reset5(); answer5 = false;
    run5(L"name-last-kbd-macro");
    check(p5.size() == 1 && p5[0] == L"Name for last kbd macro: " && h5[0] == L"minibuffer" && o5[0].candidates.empty() && !o5[0].requireMatch,
          L"name-last-kbd-macro: asks 'Name for last kbd macro: ', no completion, history minibuffer");
    reset5(); answer5 = false;
    run5(L"delete-kbd-macro");
    check(p5.size() == 1 && p5[0] == L"Delete kbd macro: " && h5[0] == L"minibuffer" && o5[0].requireMatch && !o5[0].asciiOnly,
          L"delete-kbd-macro: asks 'Delete kbd macro: ', named-macro candidates with requireMatch, history minibuffer");

    // clear-minibuffer-history: 履歴の名前の候補・requireMatch なし・履歴 minibuffer（本文は走らせない: 保存した履歴に触る）
    reset5(); answer5 = false;
    run5(L"clear-minibuffer-history");
    check(p5.size() == 1 && p5[0] == L"Clear history (空で全部): " && h5[0] == L"minibuffer" && !o5[0].requireMatch,
          L"clear-minibuffer-history: asks 'Clear history (空で全部): ', history-name candidates, no requireMatch, history minibuffer");

    // レジスタ: 問いの文言だけ nem.mac の readChar と同じ。補完なし・履歴なし（空）
    const wchar_t* regCmds[] = {L"copy-to-register", L"insert-register", L"point-to-register", L"jump-to-register"};
    const wchar_t* regPrompts[] = {L"Copy to register: ", L"Insert register: ", L"Point to register: ", L"Jump to register: "};
    bool regOk = true;
    for (int i = 0; i < 4; ++i) {
        reset5(); answer5 = false;
        run5(regCmds[i]);
        if (!(p5.size() == 1 && p5[0] == regPrompts[i] && h5[0].empty() && o5[0].candidates.empty() && !o5[0].requireMatch)) regOk = false;
    }
    check(regOk, L"registers: copy/insert/point/jump-to-register ask nem.mac's prompt, no completion, no history");

    // describe-key・describe-key-briefly: 問いは nem.mac の readKeySequence と同じ。履歴なし（空）
    reset5(); answers5 = {L"C-x C-f"};
    run5(L"describe-key");
    check(p5.size() == 1 && p5[0] == L"Describe the following key: " && h5[0].empty(), L"describe-key: asks 'Describe the following key: ', no history");
    reset5(); answers5 = {L"C-x C-f"};
    run5(L"describe-key-briefly");
    check(p5.size() == 1 && p5[0] == L"Describe key briefly: " && h5[0].empty(), L"describe-key-briefly: asks 'Describe key briefly: ', no history");

    // customize-set: *Customize Option: tab-width* の項目の行で RET → "Set tab-width (integer): "・initial は現在値・履歴 minibuffer・答えで値が変わる
    {
        Value o = Value::obj(); o.set(L"name", Value::string(L"tab-width"));
        ed5.registry.call(L"customize-option", o);
        nem::Buffer& cb = ed5.currentBuffer();
        std::wstring before = ed5.options.value(L"tab-width", ed5.currentBufferId()).description();
        bool placed = false;
        for (long long l = 1; l <= cb.lineCount(); ++l) {
            long long s = cb.lineStartOfLine(l);
            if (cb.substring(s, cb.lineEnd(s)).rfind(L"  tab-width:", 0) == 0) { cb.setPoint(s); placed = true; break; }
        }
        reset5(); answers5 = {L"9"};
        run5(L"customize-set");
        check(placed && cb.name() == L"*Customize Option: tab-width*" && p5.size() == 1 && p5[0] == L"Set tab-width (integer): " && h5[0] == L"minibuffer"
                  && o5[0].initial == before && o5[0].candidates.empty(),
              L"customize-set: asks 'Set <name> (<type>): ' with current value as initial, no completion, history minibuffer");
        check(ed5.options.value(L"tab-width", ed5.currentBufferId()).i == 9, L"customize-set via askString: value set");
    }
}

// ---- 機能群の宣言と registry.json の突き合わせ（名前・引数の名前と型） ----
void testRegistryMatch(void (*check)(bool, const wchar_t*)) {
    const wchar_t* names[] = {
        L"shell-command", L"shell-command-on-region", L"compile", L"recompile", L"kill-compilation", L"next-error", L"previous-error",
        L"compile-goto-error", L"compilation-next-error", L"compilation-previous-error", L"project-info", L"grep",
        L"dired", L"dired-list", L"dired-flag-file-deletion", L"dired-unmark", L"dired-do-flagged-delete", L"dired-find-file",
        L"dired-up-directory", L"dired-sort-toggle-or-edit", L"dired-next-line", L"dired-previous-line", L"dired-do-copy",
        L"customize", L"customize-group", L"customize-option", L"save-options", L"customize-set", L"customize-save", L"customize-reset",
        L"customize-next", L"customize-previous", L"customize-refresh",
        L"describe-command", L"describe-key", L"describe-key-briefly", L"describe-option", L"apropos-command", L"where-is", L"help-for-help",
        // 窓・フレーム・部分編集・set-option も同じ表で見る
        L"list-buffers", L"buffer-list", L"window-list", L"frame-list", L"split-window-below", L"split-window-right", L"delete-window",
        L"delete-other-windows", L"other-window", L"make-frame", L"delete-frame", L"delete-other-frames", L"other-frame",
        L"find-file-other-frame", L"switch-to-buffer-other-frame", L"dired-other-frame", L"buffer-menu-this-window",
        L"buffer-lines", L"search-lines", L"replace-text", L"apply-patch", L"revert-buffer", L"revert-buffer-with-coding-system",
        L"describe-coding-system", L"set-buffer-file-coding-system", L"set-option", L"keyboard-quit",
        L"quit-window", L"fill-paragraph", L"dabbrev-expand",
    };
    std::wstring path = findRegistryJson();
    if (path.empty()) { check(false, L"registry.json: external/nem.mac/docs/spec/generated/registry.json not found (submodule?)"); return; }
    auto bytes = nem::readFileBytes(path);
    if (!bytes) { check(false, L"registry.json: unreadable"); return; }
    const unsigned char* d = bytes->data(); size_t sz = bytes->size();
    if (sz >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF) { d += 3; sz -= 3; }
    auto text = nem::strictDecodeUtf8(d, sz);
    if (!text) { check(false, L"registry.json: not UTF-8"); return; }
    Value j = Value::parseJson(*text);
    const Value* cmds = j.get(L"commands");
    if (!cmds) { check(false, L"registry.json: no commands array"); return; }

    nem::Editor ed;
    Value schemas = ed.registry.commandSchemas();
    int mismatches = 0;
    for (const wchar_t* n : names) {
        const Value* spec = nullptr;
        for (const Value& c : cmds->list) { const Value* cn = c.get(L"name"); if (cn && cn->isString() && cn->s == n) { spec = &c; break; } }
        const nem::Command* ours = ed.registry.find(n);
        bool ok = spec && ours && ours->implemented;
        if (ok) {
            const Value* ps = spec->get(L"params");
            size_t count = ps ? ps->list.size() : 0;
            ok = ours->params.size() == count;
            for (size_t i = 0; ok && i < count; ++i) {
                const Value* pn = ps->list[i].get(L"name"); const Value* pt = ps->list[i].get(L"type"); const Value* pr = ps->list[i].get(L"required");
                ok = pn && pt && pn->s == ours->params[i].name && pt->s == ours->params[i].type &&
                     (!pr || !pr->isBool() || pr->b == ours->params[i].required());
            }
            const Value* rt = spec->get(L"returnType"); if (ok && rt && rt->isString()) ok = rt->s == ours->returnType;
            const Value* rm = spec->get(L"remote"); if (ok && rm && rm->isString()) ok = rm->s == ours->remote;
            const Value* rc = spec->get(L"recordable"); if (ok && rc && rc->isBool()) ok = rc->b == ours->recordable;
            // commandSchemas にも載っている（実装済みの宣言）
            bool inSchemas = false;
            for (const Value& s : schemas.list) { const Value* sn = s.get(L"name"); if (sn && sn->s == n) inSchemas = true; }
            ok = ok && inSchemas;
        }
        if (!ok) { ++mismatches; std::wstring m = std::wstring(L"registry.json mismatch: ") + n; check(false, m.c_str()); }
    }
    check(mismatches == 0, L"features/frames/partial-edit commands match registry.json (name, params name/type/required, returnType, remote, recordable)");
}

// ---- keyboard-quit（C-g）: 対話を止め、領域の強調を外し、Quit をエコー ----
void testKeyboardQuit(void (*check)(bool, const wchar_t*)) {
    nem::Editor ed;
    ed.currentBuffer().setText(L"abc");
    ed.currentBuffer().setMark(0);
    ed.currentBuffer().markActive = true;
    ed.prefix.universal();
    ed.feedKey(L"C-g");
    check(!ed.currentBuffer().markActive && !ed.prefix.present() && ed.currentMessage() == L"Quit", L"keyboard-quit: mark inactive, prefix cleared, echo Quit");
    const nem::Command* kq = ed.registry.find(L"keyboard-quit");
    check(kq && kq->implemented && !kq->recordable, L"keyboard-quit is implemented and not recordable");
}

// ---- サバイバル T050〜T061: M-%・C-M-% の応答キーとレジスタのキーを、窓の入力と同じ経路（feedKey）で通す ----
void testQueryReplaceAndRegisterKeys(void (*check)(bool, const wchar_t*)) {
    auto makeEd = [](nem::Editor& ed, const wchar_t* text, std::vector<std::wstring>& answers) {
        ed.askString = [&answers](const std::wstring&, const std::wstring&, std::function<void(const std::wstring&)> done) {
            std::wstring a = answers.empty() ? L"" : answers.front();
            if (!answers.empty()) answers.erase(answers.begin());
            done(a);
        };
        ed.readChar = [&answers](const std::wstring&, std::function<void(const std::wstring&)> done) {
            std::wstring a = answers.empty() ? L"" : answers.front();
            if (!answers.empty()) answers.erase(answers.begin());
            done(a);
        };
        ed.options.setOption(L"savehist-mode", Value::boolean(false), false, nullptr); // 利用者の ~/.nem/history.json に書かない
        ed.currentBuffer().setText(text);
        ed.currentBuffer().setPoint(0);
    };
    auto qr = [&](const wchar_t* text, const wchar_t* start, std::vector<std::wstring> ans, const wchar_t* keys) {
        nem::Editor ed;
        makeEd(ed, text, ans);
        ed.feedKeys(start);
        ed.feedKeys(keys);
        return ed.currentBuffer().text();
    };
    check(qr(L"foo foo foo", L"M-%", {L"foo", L"X"}, L"SPC DEL SPC") == L"X foo X", L"T050/T052/T054: M-% SPC DEL SPC -> 'X foo X'");
    check(qr(L"foo foo foo", L"M-%", {L"foo", L"X"}, L"!") == L"X X X", L"T055: M-% ! replaces all");
    check(qr(L"foo foo", L"M-%", {L"foo", L"X"}, L", RET") == L"X foo", L"T053/T057: M-% , replaces and stays, RET ends");
    check(qr(L"foo foo", L"M-%", {L"foo", L"X"}, L"DEL ^ SPC RET") == L"X foo", L"T056: M-% DEL ^ SPC goes back to the previous match");
    check(qr(L"ab12 cd34", L"C-M-%", {L"[a-z]+([0-9]+)", L"$1"}, L"!") == L"12 34", L"T051: C-M-% regexp with $1");

    // 窓では SPC , ! ^ は文字の経路（WM_CHAR → insertText）で届く
    {
        nem::Editor ed;
        std::vector<std::wstring> ans = {L"foo", L"X"};
        makeEd(ed, L"foo foo foo foo", ans);
        ed.feedKeys(L"M-%");
        ed.insertText(L" ");
        ed.feedKey(L"DEL");
        ed.insertText(L"^");
        ed.insertText(L",");
        ed.insertText(L"!");
        check(ed.currentBuffer().text() == L"X X X X", L"T052-T056: query-replace answers arriving as typed text (insertText)");
    }
    // 対話中のキーでも窓のポイント（描画が読む）が追う
    {
        nem::Editor ed;
        std::vector<std::wstring> ans = {L"foo", L"X"};
        makeEd(ed, L"foo\nfoo\nfoo", ans);
        ed.feedKeys(L"M-%");
        ed.insertText(L",");
        const bool afterComma = ed.frames().selectedWindow().point() == 1;
        ed.insertText(L" ");
        const bool nextMatch = ed.frames().selectedWindow().point() == 5;
        ed.feedKey(L"DEL");
        const bool third = ed.frames().selectedWindow().point() == 9;
        ed.feedKey(L"RET");
        check(afterComma && nextMatch && third, L"query-replace: the window point follows the dialogue keys");
        ed.currentBuffer().setPoint(0);
        ed.syncPointToWindow();
        ed.feedKeys(L"C-s");
        ed.insertText(L"foo");
        check(ed.frames().selectedWindow().point() == ed.currentBuffer().point() && ed.frames().selectedWindow().point() > 0,
              L"isearch: the window point follows typed search text");
        ed.feedKey(L"RET");
    }
    // 問いの文言・履歴・エコー・1 回の undo
    {
        nem::Editor ed;
        std::vector<std::wstring> prompts, histories, ans = {L"fo+", L"X"};
        makeEd(ed, L"foo foo", ans);
        ed.askString = [&](const std::wstring& p, const std::wstring& h, std::function<void(const std::wstring&)> done) {
            prompts.push_back(p);
            histories.push_back(h);
            std::wstring a = ans.empty() ? L"" : ans.front();
            if (!ans.empty()) ans.erase(ans.begin());
            done(a);
        };
        ed.feedKeys(L"C-M-%");
        check(prompts == std::vector<std::wstring>{L"Query replace regexp: ", L"Query replace regexp fo+ with: "} &&
                  histories == std::vector<std::wstring>{L"replace-regexp", L"replace-regexp"} &&
                  ed.currentMessage() == L"Query replacing regexp fo+ with X: (? for help)",
              L"T051: C-M-% prompts, history name and echo");
        ed.feedKeys(L"!");
        check(ed.currentMessage() == L"Replaced 2 occurrences", L"T055: echo 'Replaced 2 occurrences'");
        Value q = Value::obj(); q.set(L"name", Value::string(L"replace-regexp"));
        Value h = ed.registry.call(L"minibuffer-history", q);
        bool hasFrom = false, hasTo = false;
        for (const Value& e : h.list) { if (e.s == L"fo+") hasFrom = true; if (e.s == L"X") hasTo = true; }
        check(hasFrom && hasTo, L"T051: both answers go into history replace-regexp");
        ed.feedKeys(L"C-x u");
        check(ed.currentBuffer().text() == L"foo foo", L"T051: one C-x u undoes the whole query-replace");
    }
    // 読み取り専用のモード（special-mode）では尋ねる前に拒む
    {
        nem::Editor ed;
        std::vector<std::wstring> ans = {L"a", L"b"};
        makeEd(ed, L"aaa", ans);
        ed.modes.setMajorMode(ed.currentBufferId(), L"special-mode");
        ed.feedKeys(L"M-%");
        check(ans.size() == 2 && ed.currentMessage().rfind(L"Buffer is read-only: ", 0) == 0, L"T050: M-% refuses a read-only mode before asking");
    }

    // レジスタ: C-x r s / C-x r i / C-x r SPC / C-x r j（1 文字は readChar で読む）
    {
        nem::Editor ed;
        std::vector<std::wstring> ans = {L"a", L"a"};
        makeEd(ed, L"hello world", ans);
        ed.feedKeys(L"C-SPC M-f C-x r s");
        ed.feedKeys(L"M-> C-x r i");
        check(ed.currentBuffer().text() == L"hello worldhello", L"T058/T059: C-x r s a then C-x r i a inserts the saved text");
    }
    {
        nem::Editor ed;
        std::vector<std::wstring> ans = {L"b", L"b"};
        makeEd(ed, L"hello world", ans);
        ed.feedKeys(L"M-f C-x r SPC");
        long long saved = ed.currentBuffer().point();
        ed.feedKeys(L"M-> C-x r j");
        check(saved > 0 && ed.currentBuffer().point() == saved, L"T060/T061: C-x r SPC b then C-x r j b returns to the saved point");
    }
}

// ---- サバイバル T063〜T066: M-!・M-|（C-u で挿入・置き換え）。走らせるのは echo と sort だけ ----
void testShellCommandKeys(void (*check)(bool, const wchar_t*)) {
    std::vector<std::wstring> prompts, histories, answers;
    nem::Editor ed;
    ed.options.setOption(L"savehist-mode", Value::boolean(false), false, nullptr);
    ed.askString = [&](const std::wstring& p, const std::wstring& h, std::function<void(const std::wstring&)> done) {
        prompts.push_back(p);
        histories.push_back(h);
        std::wstring a = answers.empty() ? L"" : answers.front();
        if (!answers.empty()) answers.erase(answers.begin());
        done(a);
    };
    auto reset = [&](const wchar_t* text, const wchar_t* answer) {
        prompts.clear();
        histories.clear();
        answers = {answer};
        ed.switchToBuffer(L"*scratch*");
        ed.currentBuffer().setText(text);
        ed.currentBuffer().setPoint(0);
        ed.echo(L"");
    };

    reset(L"", L"echo hi");
    ed.feedKeys(L"M-!");
    check(prompts == std::vector<std::wstring>{L"Shell command: "} && histories == std::vector<std::wstring>{L"shell-command"} &&
              ed.currentMessage() == L"hi" && ed.currentBuffer().text().empty(),
          L"T063: M-! asks 'Shell command: ' (history shell-command) and echoes one line of output");
    {
        Value q = Value::obj(); q.set(L"name", Value::string(L"shell-command"));
        Value h = ed.registry.call(L"minibuffer-history", q);
        int n = 0;
        for (const Value& e : h.list) if (e.s == L"echo hi") ++n;
        check(n == 1, L"T063: the command is in history shell-command once");
    }

    reset(L"[]", L"echo hi");
    ed.currentBuffer().setPoint(1);
    ed.feedKeys(L"C-u M-!");
    check(ed.currentBuffer().text() == L"[hi\n]" && ed.currentBuffer().point() == 1 && ed.currentBuffer().mark() &&
              *ed.currentBuffer().mark() == 4,
          L"T066: C-u M-! inserts the output at point, point before it and mark after it");

    // 注: Windows の sort.exe は短い LF だけの入力を UTF-16 と誤って読むことがある（OS の道具の癖）。2 語を長めにする
    reset(L"pear\napple\n", L"sort");
    ed.feedKeys(L"C-x h M-|");
    {
        nem::Buffer* out = ed.findBuffer(L"*Shell Command Output*");
        check(prompts == std::vector<std::wstring>{L"Shell command on region: "} && histories == std::vector<std::wstring>{L"shell-command"} &&
                  out && out->text() == L"apple\npear\n" && ed.findBuffer(L"*scratch*")->text() == L"pear\napple\n",
              L"T064: M-| pipes the region and shows several lines in *Shell Command Output*, region untouched");
    }

    ed.feedKeys(L"C-x 1");
    reset(L"pear\napple\nz", L"sort");
    ed.currentBuffer().setMark(11);
    ed.feedKeys(L"C-u M-|");
    check(ed.currentBuffer().text() == L"apple\npear\nz" && ed.currentBuffer().point() == 11 && ed.currentBuffer().mark() &&
              *ed.currentBuffer().mark() == 0 && !ed.currentBuffer().markActive,
          L"T065: C-u M-| replaces the region with the output");
}

// ---- 端末に渡すコマンド行（M-x terminal の command と M-! の末尾 &。子は起こさず、組んだコマンド行を見る） ----
void testTerminalCommandLine(void (*check)(bool, const wchar_t*)) {
    check(nem::shellCommandLine(L"C:\\Program Files\\PowerShell\\7\\pwsh.exe", L"echo \"a b\"") ==
              L"\"C:\\Program Files\\PowerShell\\7\\pwsh.exe\" -NoLogo -Command \"echo \\\"a b\\\"\"",
          L"shellCommandLine: pwsh gets the command line as one quoted -Command argument");
    check(nem::shellCommandLine(L"C:\\Windows\\System32\\cmd.exe", L"echo hi") == L"C:\\Windows\\System32\\cmd.exe /d /s /c \"echo hi\"",
          L"shellCommandLine: cmd.exe gets /d /s /c");

    nem::Editor ed;
    ed.options.setOption(L"savehist-mode", Value::boolean(false), false, nullptr);
    std::wstring started;
    ed.terminalHost().hooks.startSession = [&started](nem::TerminalSession&, const nem::ConPtyOptions& o, nem::TerminalSessionCallbacks, std::wstring*) {
        started = o.command;
        return true;
    };
    ed.askString = [](const std::wstring&, const std::wstring&, std::function<void(const std::wstring&)> done) { done(L"echo hi &"); };
    ed.feedKeys(L"M-!");
    check(started == nem::buildCmdLine(L"echo hi") && ed.currentBuffer().name() == L"*Async Shell Command*",
          L"T063: M-! with trailing & runs cmd.exe /d /s /c in *Async Shell Command*");
    ed.switchToBuffer(L"*scratch*");
    started.clear();
    Value a = Value::obj(); a.set(L"command", Value::string(L"echo hi"));
    ed.registry.call(L"terminal", a);
    check(started == nem::shellCommandLine(nem::defaultShellPath(), L"echo hi"), L"T062: terminal {command} hands the command line to the default shell");
    started = L"x";
    ed.switchToBuffer(L"*scratch*");
    ed.registry.call(L"shell");
    check(started.empty(), L"T062: M-x shell starts the default shell with no command line");
}

// ---- サバイバル T067・T068: C-x RET f／C-x RET r。保存したバイト列で確かめる ----
void testCodingKeys(void (*check)(bool, const wchar_t*)) {
    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    const std::filesystem::path dir = std::filesystem::path(tmp) / (L"nem-selftest-coding-" + std::to_wstring(GetCurrentProcessId()));
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::wstring file = (dir / L"c.txt").wstring();

    std::vector<std::wstring> prompts, histories, answers;
    std::vector<nem::AskOptions> options;
    {
        nem::Editor ed;
        ed.options.setOption(L"savehist-mode", Value::boolean(false), false, nullptr);
        ed.askString = [&](const std::wstring& p, const std::wstring& h, std::function<void(const std::wstring&)> done, const nem::AskOptions& o) {
            prompts.push_back(p);
            histories.push_back(h);
            options.push_back(o);
            std::wstring a = answers.empty() ? L"" : answers.front();
            if (!answers.empty()) answers.erase(answers.begin());
            done(a);
        };
        Value open = Value::obj(); open.set(L"path", Value::string(file));
        ed.registry.call(L"find-file", open);
        ed.currentBuffer().setText(L"\u65e5\u672c\n2\n"); // 「日本」

        auto savedBytes = [&]() {
            ed.feedKeys(L"C-x C-s");
            auto b = nem::readFileBytes(file);
            return b ? std::string(b->begin(), b->end()) : std::string("(unreadable)");
        };
        auto ask = [&](const wchar_t* keys, const wchar_t* answer) {
            prompts.clear(); histories.clear(); options.clear();
            answers = {answer};
            ed.feedKeys(keys);
        };

        ask(L"C-x RET f", L"cp932-dos");
        check(prompts == std::vector<std::wstring>{L"Coding system for saving file (utf-8, utf-8-with-signature, cp932, -unix/-dos): "} &&
                  histories == std::vector<std::wstring>{L"minibuffer"} && options.size() == 1 && !options[0].requireMatch &&
                  options[0].candidates == nem::codingNameCandidates() && ed.currentMessage() == L"Coding system: cp932-dos",
              L"T067: C-x RET f asks nem.mac's prompt with coding-name completion");
        check(savedBytes() == "\x93\xfa\x96\x7b\r\n2\r\n", L"T067: saved bytes are CP932 with CR LF");

        ask(L"C-x RET f", L"utf-8-with-signature-unix");
        check(savedBytes() == "\xef\xbb\xbf\xe6\x97\xa5\xe6\x9c\xac\n2\n", L"T067: utf-8-with-signature-unix saves BOM and LF");

        ask(L"C-x RET f", L"-DOS"); // eol だけ（大小を区別しない）。文字コードと BOM は変えない
        check(savedBytes() == "\xef\xbb\xbf\xe6\x97\xa5\xe6\x9c\xac\r\n2\r\n", L"T068: '-dos' alone changes only the line ending to CR LF");

        ask(L"C-x RET f", L"utf-8-unix");
        check(savedBytes() == "\xe6\x97\xa5\xe6\x9c\xac\n2\n", L"T068: utf-8-unix saves LF without BOM");

        // C-x RET r: ファイルを外で CP932・CR LF に書き換えて読み直す
        { const std::string raw = "\x93\xfa\x96\x7b\r\n3\r\n"; nem::writeFileAtomic(file, std::vector<unsigned char>(raw.begin(), raw.end())); }
        ask(L"C-x RET r", L"cp932-unix"); // eol は捨てる（改行は読み直しで判定し直す）
        check(prompts == std::vector<std::wstring>{L"Coding system for visited file (utf-8, cp932): "} &&
                  ed.currentBuffer().text() == L"\u65e5\u672c\n3\n" && ed.currentMessage() == L"Reverted c.txt (cp932-dos)",
              L"T068: C-x RET r asks nem.mac's prompt and re-reads as cp932, line ending re-detected");
        ask(L"C-x RET r", L"");
        check(ed.currentBuffer().text() == L"\u65e5\u672c\n3\n" && ed.currentMessage() == L"Reverted c.txt (cp932-dos)",
              L"T068: C-x RET r with empty input re-detects");
        ask(L"C-x RET r", L"latin-1");
        check(ed.currentMessage().find(L"latin-1") != std::wstring::npos, L"T068: unknown coding name is reported in the echo area");
    }
    std::filesystem::remove_all(dir, ec);
}

} // namespace

void runEditorIntegrationTests(void (*check)(bool, const wchar_t*)) {
    try {
        testQueryReplaceAndRegisterKeys(check);
        testShellCommandKeys(check);
        testCodingKeys(check);
        testTerminalCommandLine(check);
        test10(check);
        test08(check);
        test15(check);
        testSetOption(check);
        testOptionPrompts(check);
        testRegistryMatch(check);
        testKeyboardQuit(check);
    } catch (const nem::NemError& e) {
        check(false, (L"editor integration tests: unexpected NemError: " + e.message).c_str());
    } catch (const std::exception&) {
        check(false, L"editor integration tests: unexpected exception");
    }
}

} // namespace nemtest
