// nem-selftest: キー名・キーマップ・前置きの処理（keys.md・conformance/19-keys.json の中身）。
#include "NemCore/KeyName.h"
#include "NemCore/Keymap.h"
#include "NemCore/Hooks.h"
#include "NemCore/Modes.h"
#include "NemCore/Options.h"

#include <string>
#include <vector>

namespace nemtest {

namespace {

using nem::KeyDispatcher;
using K = nem::KeyDispatcher::Kind;

// キー列を 1 打ずつ feed し、最後の結果を返す。
KeyDispatcher::Outcome feedAll(KeyDispatcher& d, const std::wstring& seq, const nem::KeymapStack& st) {
    KeyDispatcher::Outcome o;
    for (const auto& k : nem::key::splitSequence(seq)) o = d.feed(k, st);
    return o;
}

} // namespace

void runKeymapTests(void (*check)(bool, const wchar_t*)) {
    // ---- キー名（§1〜§2） ----
    check(nem::key::normalize(L"M-C-s") == L"C-M-s", L"key: normalize M-C-s -> C-M-s");
    check(nem::key::normalize(L"C-C-x") == L"C-x", L"key: normalize dedupes C-C-x -> C-x");
    check(nem::key::normalize(L"S-M-C-RET") == L"C-M-S-RET", L"key: normalize order C- M- S-");
    check(nem::key::normalize(L"<f1>") == L"<f1>", L"key: <f1> is a named base");
    check(nem::key::isNamedBase(L"<f1>") && nem::key::isNamedBase(L"RET") && !nem::key::isNamedBase(L"<") && !nem::key::isNamedBase(L">"),
          L"key: isNamedBase (< and > are chars)");
    check(nem::key::withMeta(L"x") == L"M-x" && nem::key::withMeta(L"C-s") == L"C-M-s" && nem::key::withMeta(L"M-x") == L"M-x" &&
              nem::key::withMeta(L"ESC") == L"M-ESC",
          L"key: withMeta (ESC folding)");
    {
        auto v = nem::key::splitSequence(L"  C-x   C-f ");
        check(v.size() == 2 && v[0] == L"C-x" && v[1] == L"C-f", L"key: splitSequence collapses whitespace");
        check(nem::key::joinSequence(v) == L"C-x C-f", L"key: joinSequence");
    }
    check(nem::key::isSelfInsertable(L"a") && nem::key::isSelfInsertable(L"SPC") && !nem::key::isSelfInsertable(L"C-a") &&
              !nem::key::isSelfInsertable(L"RET"),
          L"key: isSelfInsertable");
    check(nem::key::insertedText(L"SPC").value_or(L"?") == L" " && nem::key::insertedText(L"%").value_or(L"?") == L"%",
          L"key: insertedText (SPC -> space)");
    {
        auto k = nem::key::parse(L"C-M--");
        check(k && k->ctrl && k->meta && k->base == L"-", L"key: parse C-M-- (base is '-')");
        auto k2 = nem::key::parse(L"C-/");
        check(k2 && k2->ctrl && k2->base == L"/", L"key: parse C-/");
    }

    // ---- キーマップ 1 つ（§4.1） ----
    {
        nem::Keymap m;
        m.bind(L"C-c C-s b", L"markdown-insert-bold");
        check(m.lookup({L"C-c"}).kind == nem::Keymap::Kind::Prefix, L"keymap: C-c is a prefix");
        check(m.lookup({L"C-c", L"C-s", L"b"}).command == L"markdown-insert-bold", L"keymap: C-c C-s b -> command");
        check(m.lookup({L"C-c", L"C-s", L"z"}).kind == nem::Keymap::Kind::None, L"keymap: unbound leaf is None");
        m.bind(L"C-c C-s", L"replaced");
        check(m.lookup({L"C-c", L"C-s"}).command == L"replaced" && m.lookup({L"C-c", L"C-s", L"b"}).kind == nem::Keymap::Kind::None,
              L"keymap: command replaces prefix and drops children");
        m.unbind({L"C-c"});
        check(m.empty(), L"keymap: unbind prefix removes subtree");
        m.bind(L"M-C-y", L"end-of-buffer");
        check(m.lookup({L"C-M-y"}).command == L"end-of-buffer", L"keymap: bind normalizes M-C-y -> C-M-y");
    }

    // ---- 既定の割り当て（Survival Card・C-h は DEL・<f1> はヘルプ） ----
    nem::KeymapService ks;
    check(ks.global.lookup({L"C-x", L"C-f"}).command == L"find-file", L"default: C-x C-f -> find-file");
    check(ks.global.lookup({L"C-h"}).command == L"delete-backward-char", L"default: C-h -> delete-backward-char");
    check(ks.global.lookup({L"<f1>"}).kind == nem::Keymap::Kind::Prefix && ks.global.lookup({L"<f1>", L"k"}).command == L"describe-key",
          L"default: <f1> is the help prefix (<f1> k -> describe-key)");
    check(ks.global.lookup({L"M-b"}).command == L"backward-word" && ks.global.lookup({L"M-<"}).command == L"beginning-of-buffer",
          L"default: M-b / M-<");
    check(ks.minibuffer.lookup({L"RET"}).command == L"exit-minibuffer", L"default: minibuffer RET -> exit-minibuffer");
    check(ks.terminal.bindings().size() == 3, L"default: terminal keymap has 3 bindings");

    // ---- 前置きの処理（§4.3・19-keys.json） ----
    nem::KeymapStack st = ks.stack();
    KeyDispatcher d;
    {
        auto o = feedAll(d, L"ESC b", st);
        check(o.kind == K::Command && o.command == L"backward-word" && o.sequence.size() == 1 && o.sequence[0] == L"M-b",
              L"19: ESC b runs backward-word (ESC folded to M-b)");
    }
    {
        auto o = feedAll(d, L"ESC <", st);
        check(o.kind == K::Command && o.command == L"beginning-of-buffer", L"19: ESC < runs beginning-of-buffer");
    }
    {
        auto o1 = d.feed(L"C-x", st);
        check(o1.kind == K::Prefix && o1.echo == L"C-x-", L"19: C-x is a prefix (echo C-x-)");
        auto o = d.feed(L"C-g", st);
        check(o.kind == K::Quit && o.echo == L"Quit" && o.beep && !d.pending(), L"19: C-x C-g -> Quit");
    }
    {
        auto o = feedAll(d, L"C-x z", st);
        check(o.kind == K::Undefined && o.echo == L"C-x z is undefined" && o.beep, L"19: C-x z is undefined");
    }
    {
        check(ks.globalSetKey(L"M-C-y", L"end-of-buffer").empty(), L"19: nem.bindKey('M-C-y', ...) via globalSetKey");
        auto o = feedAll(d, L"ESC C-y", st);
        check(o.kind == K::Command && o.command == L"end-of-buffer", L"19: ESC C-y runs end-of-buffer (C-M-y)");
    }
    {
        auto o = d.feed(L"C-g", st);
        // 既定のキーマップに C-g が割り当て済みなので Command で返る。KeyboardQuit は割り当てが無いときの C-g（commands.md: 割り当てが無くても keyboard-quit）
        check((o.kind == K::Command || o.kind == K::KeyboardQuit) && o.command == L"keyboard-quit", L"keys: lone C-g -> keyboard-quit");
        auto s = d.feed(L"SPC", st);
        check(s.kind == K::SelfInsert && s.text == L" ", L"keys: SPC self-inserts a space");
        auto a = d.feed(L"a", st);
        check(a.kind == K::SelfInsert && a.text == L"a" && a.command == L"self-insert-command", L"keys: unbound 1-char self-inserts");
        auto e1 = d.feed(L"ESC", st);
        check(e1.kind == K::Prefix && e1.echo == L"ESC-", L"keys: ESC is a prefix (echo ESC-)");
        auto e2 = d.feed(L"ESC", st);
        // ESC ESC は M-ESC に畳まれる。既定で `M-ESC :`・`M-ESC ESC` があるので M-ESC は前置き（echo M-ESC-）
        check(e2.kind == K::Prefix && e2.echo == L"M-ESC-", L"keys: ESC ESC folds to M-ESC (a prefix with M-ESC : and M-ESC ESC)");
        d.reset();
    }

    // ---- where-is / describe-key-briefly ----
    check(ks.whereIsCommand(L"find-file").value_or(L"") == L"C-x C-f", L"where-is find-file -> C-x C-f");
    check(!ks.whereIsCommand(L"no-such-command").has_value(), L"where-is unknown -> none");
    check(ks.describeKeyBriefly(L"C-x C-f") == L"C-x C-f runs the command find-file", L"describe-key-briefly C-x C-f");
    check(ks.describeKeyBriefly(L"C-x z") == L"C-x z is undefined", L"describe-key-briefly C-x z");
    check(ks.describeKeyBriefly(L"a") == L"a runs the command self-insert-command", L"describe-key-briefly a -> self-insert-command");

    // ---- 引き順（§4.2）: モードのキーマップ（dired の n・special-mode の q）→ 全体 ----
    {
        nem::OptionRegistry opts;
        nem::registerCoreOptions(opts);
        nem::HookRegistry hooks;
        nem::ModeRegistry modes(opts, hooks, ks);
        nem::registerCoreModes(modes);
        int dummy = 0;
        nem::BufferId b = &dummy;
        modes.setBufferName(b, L"*dired*");
        modes.setMajorMode(b, L"dired-mode");
        nem::KeymapStack ds = modes.keymapStack(b, false);
        check(ds.major.size() == 3, L"stack: dired-mode chain has 3 keymaps (dired -> special -> fundamental)");
        check(nem::resolveKey(ds, {L"n"}).command == L"dired-next-line", L"19: n in dired-mode -> dired-next-line");
        check(nem::resolveKey(ds, {L"q"}).command == L"quit-window", L"19: q in dired-mode -> quit-window (from special-mode)");
        check(nem::resolveKey(ds, {L"SPC"}).command == L"dired-next-line", L"stack: child SPC overrides special-mode SPC");
        check(nem::resolveKey(ds, {L"C-x", L"C-f"}).command == L"find-file", L"stack: falls through to global");
        // 上位の前置きは下位のコマンドを隠す（最初に None でないものを採る）
        nem::Keymap minor;
        minor.bind(L"C-c C-z", L"minor-thing");
        ds.minor.push_back(&minor);
        check(nem::resolveKey(ds, {L"C-c"}).kind == nem::Keymap::Kind::Prefix, L"stack: minor prefix wins first");
        // 端末: char モードの表は C-c の前置きだけを持つ
        modes.setTerminal(b, true);
        nem::KeymapStack ts = modes.keymapStack(b, false);
        check(ts.terminal != nullptr && nem::resolveKey(ts, {L"C-c", L"C-k"}).command == L"terminal-char-mode",
              L"stack: terminal buffer consults terminal keymap first");
        // ミニバッファを選んでいれば minor・major は飛ばす
        nem::KeymapStack ms = modes.keymapStack(b, true);
        check(nem::resolveKey(ms, {L"RET"}).command == L"exit-minibuffer", L"stack: minibuffer selected -> minibuffer keymap");
        check(nem::resolveKey(ms, {L"n"}).kind == nem::Keymap::Kind::None, L"stack: minibuffer selected skips major keymaps");
    }
}

} // namespace nemtest
