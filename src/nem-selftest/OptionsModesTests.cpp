// nem-selftest: 設定項目・モード・フック（options-modes.md・conformance/11-options-modes.json の中身）。
#include "NemCore/Command.h"
#include "NemCore/Hooks.h"
#include "NemCore/Keymap.h"
#include "NemCore/Modes.h"
#include "NemCore/Options.h"
#include "NemCore/Value.h"

#include <string>
#include <vector>

namespace nemtest {

namespace {

// NemError を投げたら true。文言を out に。
template <class F>
bool throwsNemError(F&& f, std::wstring* out = nullptr) {
    try {
        f();
        return false;
    } catch (const nem::NemError& e) {
        if (out) *out = e.message;
        return true;
    }
}

} // namespace

void runOptionsModesTests(void (*check)(bool, const wchar_t*)) {
    using nem::Value;

    // ---- 設定項目（§1） ----
    nem::OptionRegistry opts;
    nem::registerCoreOptions(opts);
    nem::registerBundledModeOptions(opts);
    check(opts.names().size() == 14, L"options: 14 options registered (13 core + c-basic-offset)");

    int bufA = 0, bufB = 0;
    nem::BufferId a = &bufA;
    nem::BufferId b = &bufB;

    // 11: get-option tab-width -> 8
    check(opts.getOption(L"tab-width", a) == Value::integer(8), L"11: get-option tab-width -> 8");
    // 11: set-option tab-width 4 -> get 4
    opts.setOption(L"tab-width", Value::integer(4), false, a);
    check(opts.getOption(L"tab-width", a) == Value::integer(4), L"11: set-option tab-width 4 -> get 4");
    // 11: 型違い・未登録は誤り
    {
        std::wstring m;
        check(throwsNemError([&] { opts.setOption(L"tab-width", Value::string(L"x"), false, a); }, &m) &&
                  m == L"tab-width は integer です（\"x\"）",
              L"11: set-option tab-width \"x\" -> error (tab-width は integer です（\"x\"）)");
        check(throwsNemError([&] { opts.setOption(L"no-such-option", Value::integer(1), false, a); }, &m) &&
                  m == L"設定項目がありません: no-such-option",
              L"11: set-option no-such-option -> error (設定項目がありません: no-such-option)");
        check(throwsNemError([&] { opts.getOption(L"no-such-option", a); }), L"options: get-option unknown -> error");
    }
    // バッファごと（local）
    opts.setOption(L"tab-width", Value::integer(2), true, a);
    check(opts.getOption(L"tab-width", a) == Value::integer(2) && opts.getOption(L"tab-width", b) == Value::integer(4) && opts.hasLocal(L"tab-width", a),
          L"options: local value wins in its buffer, global elsewhere");
    {
        std::wstring m;
        check(throwsNemError([&] { opts.setOption(L"font-size", Value::integer(12), true, a); }, &m) &&
                  m == L"font-size はバッファごとに設定できません",
              L"options: local set of a global option -> error");
    }
    opts.clearBufferValues(a);
    check(opts.getOption(L"tab-width", a) == Value::integer(4) && !opts.hasLocal(L"tab-width", a), L"options: clearBufferValues");
    opts.resetGlobal(L"tab-width");
    check(opts.getOption(L"tab-width", a) == Value::integer(8), L"options: resetGlobal -> default");
    // 既定値の型違いは宣言できない
    {
        std::wstring m;
        check(throwsNemError([&] { opts.define({L"bad", L"integer", Value::string(L"s"), L"", nem::OptionScope::Global, L"t"}); }, &m) &&
                  m == L"bad: 既定値 \"s\" は integer ではありません",
              L"options: define with mismatched default -> error");
    }
    // 対話の入力（§1.4）
    {
        const nem::OptionDecl* tw = opts.find(L"tab-width");
        const nem::OptionDecl* it = opts.find(L"indent-tabs-mode");
        const nem::OptionDecl* ff = opts.find(L"font-family");
        check(tw && opts.parseInput(*tw, L" 12 ") == Value::integer(12), L"options: parseInput integer");
        check(tw && throwsNemError([&] { opts.parseInput(*tw, L"abc"); }), L"options: parseInput integer rejects abc");
        check(it && opts.parseInput(*it, L"t") == Value::boolean(true) && opts.parseInput(*it, L"nil") == Value::boolean(false),
              L"options: parseInput boolean t / nil");
        check(ff && opts.parseInput(*ff, L"Consolas") == Value::string(L"Consolas"), L"options: parseInput string as-is");
    }
    // custom.json（§1.6）: 既定値と違う全体の値だけ・型の合わない値は飛ばす・未登録の値は後の宣言で検める
    {
        opts.setOption(L"font-size", Value::integer(15), false, nullptr);
        Value saved = Value::parseJson(opts.customJsonText());
        check(saved.isObject() && saved.get(L"font-size") && *saved.get(L"font-size") == Value::integer(15) && !saved.get(L"tab-width"),
              L"custom.json: only non-default globals are written");
        auto msgs = opts.loadCustomJsonText(L"{\"tab-width\": \"bad\", \"fill-column\": 60, \"later-option\": 3}");
        check(msgs.size() == 1 && msgs[0] == L"custom.json: 型の合わない値を飛ばしました: tab-width",
              L"custom.json: mismatched value is skipped with message");
        check(opts.getOption(L"fill-column", a) == Value::integer(60) && opts.getOption(L"tab-width", a) == Value::integer(8),
              L"custom.json: good value applied, bad value ignored");
        opts.define({L"later-option", L"integer", Value::integer(0), L"", nem::OptionScope::Global, L"t"});
        check(opts.getOption(L"later-option", a) == Value::integer(3), L"custom.json: pending value applied when declared later");
        Value saved2 = Value::parseJson(opts.customJsonText());
        check(saved2.get(L"later-option") && *saved2.get(L"later-option") == Value::integer(3), L"custom.json: late-declared value survives save");
        opts.resetGlobal(L"fill-column");
        opts.resetGlobal(L"font-size");
        opts.resetGlobal(L"later-option");
    }
    // save-options は場所が決まっていなければ誤り
    check(throwsNemError([&] { opts.saveOptions(); }), L"save-options: no custom path -> error (custom ファイルの場所が決まっていません)");

    // ---- フック（§2.5） ----
    nem::HookRegistry hooks;
    nem::declareCoreHooks(hooks);
    check(hooks.declaredNames().size() == 22, L"hooks: 22 hooks declared");
    {
        std::vector<std::wstring> order;
        hooks.add(L"c-mode-hook", L"first", [&](const std::wstring& n) { order.push_back(L"first:" + n); });
        hooks.add(L"c-mode-hook", L"second", [&](const std::wstring& n) { order.push_back(L"second:" + n); });
        hooks.add(L"c-mode-hook", L"first", [&](const std::wstring& n) { order.push_back(L"first2:" + n); }); // 同じ id は置き換え（位置はそのまま）
        hooks.run(L"c-mode-hook", L"m.c");
        check(order.size() == 2 && order[0] == L"first2:m.c" && order[1] == L"second:m.c", L"hooks: same id replaces in place; args is buffer name");
        hooks.add(L"c-mode-hook", L"bad", [](const std::wstring&) { throw nem::NemError(L"boom"); });
        auto msgs = hooks.run(L"c-mode-hook", L"m.c");
        check(msgs.size() == 1 && msgs[0] == L"c-mode-hook のフック bad を外しました: boom" && !hooks.has(L"c-mode-hook", L"bad"),
              L"hooks: erroring hook is removed with message");
        hooks.remove(L"c-mode-hook", L"first");
        hooks.remove(L"c-mode-hook", L"second");
        check(hooks.count(L"c-mode-hook") == 0, L"hooks: remove");
    }

    // ---- モード（§2） ----
    nem::KeymapService ks;
    nem::ModeRegistry modes(opts, hooks, ks);
    nem::registerCoreModes(modes);
    nem::registerBundledModes(modes);
    check(modes.majorNames().size() == 17, L"modes: 17 major modes (11 core + 6 bundled)");
    check(modes.minorNames().size() == 2, L"modes: 2 minor modes");
    {
        auto ch = modes.chain(L"grep-mode");
        check(ch.size() == 4 && ch[0] == L"fundamental-mode" && ch[1] == L"special-mode" && ch[2] == L"compilation-mode" && ch[3] == L"grep-mode",
              L"modes: chain(grep-mode) = fundamental -> special -> compilation -> grep");
        auto cc = modes.chain(L"c++-mode");
        check(cc.size() == 4 && cc[1] == L"prog-mode" && cc[2] == L"c-mode", L"modes: chain(c++-mode) via prog-mode and c-mode");
    }
    // 誤り（§2.1・§2.3.1）
    {
        std::wstring m;
        nem::MajorModeDecl d;
        d.name = L"orphan-mode"; d.parent = L"nope-mode";
        check(throwsNemError([&] { modes.defineMajorMode(d); }, &m) && m == L"orphan-mode: 親のモードがありません: nope-mode",
              L"modes: unknown parent -> error");
        nem::MajorModeDecl e;
        e.name = L"bad-opt-mode"; e.optionDefaults[L"tab-width"] = Value::string(L"x");
        check(throwsNemError([&] { modes.defineMajorMode(e); }, &m) && m == L"bad-opt-mode: 設定 tab-width の値 \"x\" は integer ではありません",
              L"modes: option default of wrong type -> error");
        nem::MajorModeDecl g;
        g.name = L"global-opt-mode"; g.optionDefaults[L"font-size"] = Value::integer(12);
        check(throwsNemError([&] { modes.defineMajorMode(g); }, &m) && m == L"global-opt-mode: 設定 font-size は全体の項目なので、モードの既定にできません",
              L"modes: global option as mode default -> error");
        check(!modes.findMajor(L"bad-opt-mode") && !modes.findMajor(L"global-opt-mode"), L"modes: rejected definitions are not registered");
        check(throwsNemError([&] { modes.setMajorMode(a, L"no-such-mode"); }, &m) && m == L"モードがありません: no-such-mode",
              L"modes: setMajorMode unknown -> error");
    }

    // ファイル名からの選択（§2.4）
    check(modes.modeForFileName(L"m.c") == L"c-mode", L"11: m.c -> c-mode");
    check(modes.modeForFileName(L"r.md") == L"markdown-mode", L"11: r.md -> markdown-mode");
    check(modes.modeForFileName(L"Makefile") == L"fundamental-mode", L"11: Makefile -> fundamental-mode");
    check(modes.modeForFileName(L"C:\\src\\Main.JAVA") == L"java-mode", L"modes: Main.JAVA (case-insensitive, last element) -> java-mode");
    check(modes.modeForFileName(L"/tmp/x.txt") == L"text-mode" && modes.modeForFileName(L"x.zzz") == L"fundamental-mode",
          L"modes: x.txt -> text-mode, x.zzz -> fundamental-mode");
    check(modes.modeForFileName(L"a.hpp") == L"c++-mode" && modes.modeForFileName(L"a.tsx") == L"js-mode", L"modes: .hpp -> c++, .tsx -> js");

    // 11: find-file m.c -> mode-info {C, c-mode, []}
    modes.setBufferName(a, L"m.c");
    check(modes.applyModeForFile(a, L"m.c"), L"11: applyModeForFile m.c changed the mode");
    {
        Value info = modes.modeInfo(a);
        Value want = Value::parseJson(L"{\"lighter\":\"C\",\"major\":\"c-mode\",\"minor\":[]}");
        check(info == want, L"11: mode-info after m.c = {C, c-mode, []}");
    }
    // 11: get-option c-basic-offset -> 4。c-mode の options は tab-width 4・indent-tabs-mode false（バッファごと）
    check(opts.getOption(L"c-basic-offset", a) == Value::integer(4), L"11: get-option c-basic-offset -> 4");
    check(opts.getOption(L"tab-width", a) == Value::integer(4) && opts.hasLocal(L"tab-width", a) && opts.getOption(L"tab-width", b) == Value::integer(8),
          L"modes: c-mode optionDefaults set tab-width 4 buffer-locally");
    // 11: auto-fill-mode 1 -> lighter C Fill
    check(modes.toggleMinorMode(L"auto-fill-mode", 1, a) == L"auto-fill-mode enabled", L"11: auto-fill-mode arg 1 -> echo enabled");
    {
        Value want = Value::parseJson(L"{\"lighter\":\"C Fill\",\"major\":\"c-mode\",\"minor\":[\"auto-fill-mode\"]}");
        check(modes.modeInfo(a) == want, L"11: mode-info = {C Fill, c-mode, [auto-fill-mode]}");
    }
    // 11: auto-fill-mode（省略）-> 反転して切る
    check(modes.toggleMinorMode(L"auto-fill-mode", std::nullopt, a) == L"auto-fill-mode disabled", L"11: auto-fill-mode toggle -> disabled");
    {
        Value want = Value::parseJson(L"{\"lighter\":\"C\",\"major\":\"c-mode\",\"minor\":[]}");
        check(modes.modeInfo(a) == want, L"11: mode-info back to {C, c-mode, []}");
    }
    // 既に望む状態なら何もしない（フックも走らない）
    {
        int fired = 0;
        hooks.add(L"auto-fill-mode-hook", L"t", [&](const std::wstring&) { ++fired; });
        modes.toggleMinorMode(L"auto-fill-mode", 0, a);
        check(fired == 0, L"minor: already-off + arg 0 -> no hook");
        modes.toggleMinorMode(L"auto-fill-mode", 5, a);
        modes.toggleMinorMode(L"auto-fill-mode", -1, a);
        check(fired == 2 && !modes.minorEnabled(L"auto-fill-mode", a), L"minor: positive -> on, <= 0 -> off, hook runs each time");
        hooks.remove(L"auto-fill-mode-hook", L"t");
    }
    // 11: find-file r.md -> markdown-mode。バッファごとの値は消える
    modes.setBufferName(b, L"r.md");
    modes.applyModeForFile(b, L"r.md");
    check(modes.modeInfo(b) == Value::parseJson(L"{\"lighter\":\"Markdown\",\"major\":\"markdown-mode\",\"minor\":[]}"),
          L"11: mode-info after r.md = {Markdown, markdown-mode, []}");
    modes.applyModeForFile(a, L"r.md");
    check(!opts.hasLocal(L"tab-width", a) && opts.getOption(L"tab-width", a) == Value::integer(8),
          L"modes: changing mode clears buffer-local values");
    // 11: find-file Makefile -> fundamental-mode（同じモードならフックも走らない）
    int bufC = 0;
    nem::BufferId c = &bufC;
    modes.setBufferName(c, L"Makefile");
    {
        int fired = 0;
        hooks.add(L"fundamental-mode-hook", L"t", [&](const std::wstring&) { ++fired; });
        modes.applyModeForFile(c, L"Makefile"); // いまが fundamental-mode なので当て直す（§2.4）
        check(modes.modeInfo(c) == Value::parseJson(L"{\"lighter\":\"Fundamental\",\"major\":\"fundamental-mode\",\"minor\":[]}"),
              L"11: mode-info after Makefile = {Fundamental, fundamental-mode, []}");
        check(fired == 1, L"modes: fundamental-mode-hook ran once for Makefile");
        hooks.remove(L"fundamental-mode-hook", L"t");
    }
    // 11: read-only-mode 1 -> 読み取り専用（insert はバッファ側で拒む。ここでは isReadOnly を見る）
    check(modes.toggleMinorMode(L"read-only-mode", 1, c) == L"Buffer is read-only" && modes.isReadOnly(c),
          L"11: read-only-mode arg 1 -> Buffer is read-only");
    check(modes.modeInfo(c) == Value::parseJson(L"{\"lighter\":\"Fundamental\",\"major\":\"fundamental-mode\",\"minor\":[\"read-only-mode\"]}"),
          L"modes: derived read-only-mode appears in mode-info minor (empty lighter)");
    check(modes.toggleMinorMode(L"read-only-mode", std::nullopt, c) == L"Buffer is writable" && !modes.isReadOnly(c),
          L"minor: read-only-mode toggle -> Buffer is writable");
    // 端末のバッファでは誤り（並びは戻し・フックは走らない）
    {
        static int bufT = 0; // BufferId はアドレス。ブロックを抜けた後に別の変数が同じ位置を使うと状態が混ざるので static にする
        nem::BufferId t = &bufT;
        modes.setBufferName(t, L"*terminal*");
        modes.setTerminal(t, true);
        std::wstring m;
        check(throwsNemError([&] { modes.toggleMinorMode(L"read-only-mode", 1, t); }, &m) && m == L"端末のバッファは C-c C-j / C-c C-k で切り替える",
              L"minor: read-only-mode in terminal -> error");
    }
    // 読み取り専用の決め方（§2.3 の 6）
    {
        int bufS = 0;
        nem::BufferId s = &bufS;
        modes.setBufferName(s, L"*Help*");
        modes.setMajorMode(s, L"help-mode");
        check(modes.isReadOnly(s), L"modes: special-mode child makes buffer read-only");
        modes.setMajorMode(s, L"text-mode");
        check(!modes.isReadOnly(s), L"modes: leaving a read-only chain clears read-only");
        modes.toggleMinorMode(L"read-only-mode", 1, s);
        modes.setMajorMode(s, L"help-mode");
        modes.setMajorMode(s, L"text-mode");
        check(modes.isReadOnly(s), L"modes: user read-only-mode survives leaving a read-only chain");
        modes.toggleMinorMode(L"read-only-mode", 0, s);
        modes.setReadOnlyExternally(s, true);
        modes.setMajorMode(s, L"prog-mode");
        check(modes.isReadOnly(s), L"modes: externally set read-only is kept across non-read-only modes");
    }
    // フックの順（根 → 子 → after-change-major-mode-hook）
    {
        std::vector<std::wstring> order;
        hooks.add(L"fundamental-mode-hook", L"o", [&](const std::wstring&) { order.push_back(L"fundamental"); });
        hooks.add(L"prog-mode-hook", L"o", [&](const std::wstring&) { order.push_back(L"prog"); });
        hooks.add(L"c-mode-hook", L"o", [&](const std::wstring& n) { order.push_back(L"c:" + n); });
        hooks.add(L"after-change-major-mode-hook", L"o", [&](const std::wstring&) { order.push_back(L"after"); });
        modes.setMajorMode(a, L"c-mode");
        check(order.size() == 4 && order[0] == L"fundamental" && order[1] == L"prog" && order[2] == L"c:m.c" && order[3] == L"after",
              L"modes: hooks run root -> child, then after-change-major-mode-hook");
        for (auto* h : {L"fundamental-mode-hook", L"prog-mode-hook", L"c-mode-hook", L"after-change-major-mode-hook"}) hooks.remove(h, L"o");
    }
    // モードのキーマップ・定義し直し
    {
        const nem::Keymap* km = modes.majorKeymap(L"c-mode");
        check(km && km->lookup({L"C-c", L"C-b"}).command == L"c-insert-block", L"modes: c-mode keymap has C-c C-b");
        nem::MajorModeDecl d;
        d.name = L"c-mode"; d.parent = L"prog-mode"; d.lighter = L"C2"; d.filePatterns = {L"\\.c$"};
        d.optionDefaults[L"tab-width"] = Value::integer(3);
        modes.defineMajorMode(d);
        check(modes.modeForFileName(L"a.h") == L"fundamental-mode" && modes.modeForFileName(L"a.c") == L"c-mode",
              L"modes: redefinition replaces file rules");
        check(modes.findMajor(L"c-mode")->lighter == L"C2" && modes.majorKeymap(L"c-mode")->empty(), L"modes: redefinition rebuilds keymap");
        check(opts.getOption(L"tab-width", a) == Value::integer(3), L"modes: redefinition re-applies to buffers in that mode");
    }

    // describe-mode の見出し
    {
        std::wstring text = modes.describeMode(a);
        check(text.rfind(L"メジャーモード: c-mode（C2）", 0) == 0, L"describe-mode starts with メジャーモード: <name>（<lighter>）");
    }

    // ---- 登録簿への define（<mode> コマンド・mode-info・auto-fill-mode・read-only-mode・set-option など） ----
    {
        nem::CommandRegistry reg;
        nem::BufferId cur = a;
        opts.registerCommands(reg, [&]() { return cur; });
        modes.registerCommands(reg, [&]() { return cur; });
        // describe-option は FeatureCommands.cpp（Editor）が登録する（EditorIntegrationTests が見る）。
        check(reg.find(L"set-option") && reg.find(L"get-option") && reg.find(L"list-options") && reg.find(L"save-options"),
              L"commands: option commands registered");
        check(reg.find(L"c-mode") && reg.find(L"markdown-mode") && reg.find(L"auto-fill-mode") && reg.find(L"read-only-mode") &&
                  reg.find(L"mode-info") && reg.find(L"describe-mode"),
              L"commands: mode commands registered");
        Value args = Value::obj();
        args.set(L"name", Value::string(L"tab-width"));
        check(reg.call(L"get-option", args) == Value::integer(3), L"commands: call get-option tab-width (c-mode local) -> 3");
        reg.call(L"text-mode", Value::obj());
        check(reg.call(L"mode-info", Value::obj()) == Value::parseJson(L"{\"lighter\":\"Text\",\"major\":\"text-mode\",\"minor\":[]}"),
              L"commands: call text-mode then mode-info");
        Value one = Value::obj();
        one.set(L"arg", Value::integer(1));
        check(reg.call(L"auto-fill-mode", one) == Value::string(L"auto-fill-mode enabled"), L"commands: call auto-fill-mode {arg: 1}");
        check(reg.call(L"mode-info", Value::obj()) == Value::parseJson(L"{\"lighter\":\"Text Fill\",\"major\":\"text-mode\",\"minor\":[\"auto-fill-mode\"]}"),
              L"commands: mode-info lighter Text Fill");
        Value listed = reg.call(L"list-options", Value::obj());
        check(listed.isList() && listed.list.size() == opts.names().size(), L"commands: list-options returns every option");
    }
}

} // namespace nemtest
