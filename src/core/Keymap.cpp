// NemCore: キーマップ（keys.md §4）の実装。
#include "nem/core/Keymap.h"
#include "nem/core/KeyName.h"

#include <algorithm>
#include <set>

namespace nem::core {

// ------------------------------------------------------------
// Keymap（前置きの木）
// ------------------------------------------------------------
struct Keymap::Node {
    Kind kind = Kind::Prefix;
    std::wstring command;
    std::map<std::wstring, std::unique_ptr<Node>> children;
};

Keymap::Keymap() : root_(std::make_unique<Node>()) {}
Keymap::Keymap(Keymap&&) noexcept = default;
Keymap& Keymap::operator=(Keymap&&) noexcept = default;
Keymap::~Keymap() = default;

void Keymap::bind(const std::wstring& sequence, const std::wstring& command) {
    bind(key::splitSequence(sequence), command);
}

void Keymap::bind(const std::vector<std::wstring>& keys, const std::wstring& command) {
    if (keys.empty()) return;
    Node* n = root_.get();
    for (size_t i = 0; i < keys.size(); ++i) {
        const std::wstring k = key::normalize(keys[i]);
        auto it = n->children.find(k);
        if (it == n->children.end()) it = n->children.emplace(k, std::make_unique<Node>()).first;
        Node* child = it->second.get();
        if (i + 1 < keys.size()) {
            // 途中: コマンドなら前置きで置き換える
            if (child->kind == Kind::Command) { child->kind = Kind::Prefix; child->command.clear(); }
        } else {
            // 最後: 前置きならコマンドで置き換え（下の割り当ては消える）
            child->children.clear();
            child->kind = Kind::Command;
            child->command = command;
        }
        n = child;
    }
}

void Keymap::unbind(const std::vector<std::wstring>& keys) {
    if (keys.empty()) return;
    Node* n = root_.get();
    for (size_t i = 0; i + 1 < keys.size(); ++i) {
        auto it = n->children.find(key::normalize(keys[i]));
        if (it == n->children.end()) return;
        n = it->second.get();
    }
    n->children.erase(key::normalize(keys.back()));
}

Keymap::Lookup Keymap::lookup(const std::vector<std::wstring>& keys) const {
    Lookup r;
    if (keys.empty()) return r;
    const Node* n = root_.get();
    for (const auto& k : keys) {
        auto it = n->children.find(k);
        if (it == n->children.end()) return r; // None
        n = it->second.get();
        if (n->kind == Kind::Command && &k != &keys.back()) return r; // コマンドの下にはキーが無い
    }
    r.kind = n->kind;
    if (n->kind == Kind::Command) r.command = n->command;
    return r;
}

namespace {
void collect(const Keymap::Node* n, std::vector<std::wstring>& path,
             std::vector<std::pair<std::wstring, std::wstring>>& out) {
    for (const auto& [k, child] : n->children) {
        path.push_back(k);
        if (child->kind == Keymap::Kind::Command) out.emplace_back(key::joinSequence(path), child->command);
        else collect(child.get(), path, out);
        path.pop_back();
    }
}
} // namespace

std::vector<std::pair<std::wstring, std::wstring>> Keymap::bindings() const {
    std::vector<std::pair<std::wstring, std::wstring>> out;
    std::vector<std::wstring> path;
    collect(root_.get(), path, out);
    std::sort(out.begin(), out.end());
    return out;
}

void Keymap::clear() { root_->children.clear(); }
bool Keymap::empty() const { return root_->children.empty(); }

// ------------------------------------------------------------
// 引き順
// ------------------------------------------------------------
namespace {
void forEachKeymap(const KeymapStack& s, const std::function<bool(const Keymap&)>& f) {
    // 返り値 true で打ち切り
    if (s.minibufferSelected) {
        if (s.minibuffer && f(*s.minibuffer)) return;
        if (s.global) f(*s.global);
        return;
    }
    if (s.terminal && f(*s.terminal)) return;
    for (auto* m : s.minor) if (m && f(*m)) return;
    for (auto* m : s.major) if (m && f(*m)) return;
    if (s.global) f(*s.global);
}
} // namespace

Keymap::Lookup resolveKey(const KeymapStack& stack, const std::vector<std::wstring>& keys) {
    Keymap::Lookup found;
    forEachKeymap(stack, [&](const Keymap& m) {
        auto r = m.lookup(keys);
        if (r.kind != Keymap::Kind::None) { found = r; return true; } // 最初に返したものを採る
        return false;
    });
    return found;
}

std::vector<std::wstring> whereIsAll(const KeymapStack& stack, const std::wstring& command) {
    // 並びはキーマップの引き順、キーマップの中は列の文字の順（commands.md §11.5。先頭が where-is の答え）
    std::vector<std::wstring> result;
    std::set<std::wstring> seen;
    forEachKeymap(stack, [&](const Keymap& m) {
        for (const auto& [seq, cmd] : m.bindings()) {
            if (cmd != command || seen.count(seq)) continue;
            // 引き順で引き直し、実際にそのコマンドになるものだけ。打鍵は 1 打ずつ引くので、途中の各段が前置きのままかも確かめる
            const std::vector<std::wstring> keys = key::splitSequence(seq);
            bool reachable = true;
            for (size_t i = 1; i < keys.size() && reachable; ++i) {
                reachable = resolveKey(stack, std::vector<std::wstring>(keys.begin(), keys.begin() + i)).kind == Keymap::Kind::Prefix;
            }
            if (!reachable) continue;
            auto r = resolveKey(stack, keys);
            if (r.kind == Keymap::Kind::Command && r.command == command) { result.push_back(seq); seen.insert(seq); }
        }
        return false;
    });
    return result;
}

std::optional<std::wstring> whereIs(const KeymapStack& stack, const std::wstring& command) {
    auto all = whereIsAll(stack, command);
    if (all.empty()) return std::nullopt;
    return all.front();
}

// ------------------------------------------------------------
// KeyDispatcher
// ------------------------------------------------------------
std::wstring KeyDispatcher::echoText() const {
    if (pending_.empty() && !escPending_) return L"";
    std::wstring s = key::joinSequence(pending_);
    if (escPending_) { if (!s.empty()) s += L' '; s += L"ESC"; }
    return s + L"-";
}

void KeyDispatcher::reset() { pending_.clear(); escPending_ = false; }

KeyDispatcher::Outcome KeyDispatcher::feed(const std::wstring& keyNameIn, const KeymapStack& stack) {
    Outcome o;
    std::wstring k = key::normalize(keyNameIn);

    // 前置きの途中の C-g: 列を捨てて Quit（keyboard-quit は走らせない）
    if (k == L"C-g" && pending()) {
        reset();
        o.kind = Kind::Quit; o.echo = L"Quit"; o.beep = true;
        return o;
    }

    // ESC は Meta の前置き（§4.3 の 7）。ESC を足した列に割り当てがあれば（M-ESC ESC）、ESC はそのキーとして引く
    bool escBound = false;
    if (!escPending_ && k == L"ESC" && !pending_.empty()) {
        std::vector<std::wstring> with = pending_;
        with.push_back(k);
        const auto kind = resolveKey(stack, with).kind;
        escBound = kind == Keymap::Kind::Command || kind == Keymap::Kind::Prefix;
    }
    if (escPending_) {
        escPending_ = false;
        k = key::withMeta(k); // ESC ESC → M-ESC、ESC C-s → C-M-s、既に Meta つきならそのまま
    } else if (k == L"ESC" && !escBound) {
        escPending_ = true;
        o.kind = Kind::Prefix; o.echo = echoText();
        return o;
    }

    pending_.push_back(k);
    auto r = resolveKey(stack, pending_);
    if (r.kind == Keymap::Kind::Prefix) {
        o.kind = Kind::Prefix; o.echo = echoText();
        return o;
    }
    o.sequence = pending_;
    reset();
    if (r.kind == Keymap::Kind::Command) {
        o.kind = Kind::Command; o.command = r.command;
        return o;
    }
    // 割り当て無し
    if (o.sequence.size() == 1) {
        if (k == L"C-g") { o.kind = Kind::KeyboardQuit; o.command = L"keyboard-quit"; return o; }
        if (auto t = key::insertedText(k)) { o.kind = Kind::SelfInsert; o.text = *t; o.command = L"self-insert-command"; return o; }
    }
    o.kind = Kind::Undefined;
    o.echo = key::joinSequence(o.sequence) + L" is undefined";
    o.beep = true;
    return o;
}

// ------------------------------------------------------------
// 既定の割り当て（generated/keys.md・registry.json の keymaps）
// ------------------------------------------------------------
void installDefaultGlobalKeymap(Keymap& g) {
    static const std::pair<const wchar_t*, const wchar_t*> kGlobal[] = {
        {L"<deletechar>", L"delete-char"}, {L"<down>", L"next-line"}, {L"<end>", L"move-end-of-line"},
        {L"<f1> <f1>", L"help-for-help"}, {L"<f1> ?", L"help-for-help"}, {L"<f1> a", L"apropos-command"},
        {L"<f1> b", L"describe-bindings"}, {L"<f1> c", L"describe-key-briefly"}, {L"<f1> f", L"describe-command"},
        {L"<f1> k", L"describe-key"}, {L"<f1> m", L"describe-mode"}, {L"<f1> o", L"describe-option"},
        {L"<f1> t", L"help-with-tutorial"}, {L"<f1> v", L"describe-option"}, {L"<f1> w", L"where-is"},
        {L"<f1> x", L"describe-command"}, {L"<f3>", L"kmacro-start-or-end"}, {L"<f4>", L"kmacro-end-or-call-macro"},
        {L"<help>", L"help-for-help"}, {L"<home>", L"move-beginning-of-line"}, {L"<left>", L"backward-char"},
        {L"<next>", L"scroll-up-command"}, {L"<prior>", L"scroll-down-command"}, {L"<right>", L"forward-char"},
        {L"<up>", L"previous-line"}, {L"C-/", L"undo"}, {L"C-@", L"set-mark-command"},
        {L"C-M-%", L"query-replace-regexp"}, {L"C-M-r", L"isearch-backward-regexp"}, {L"C-M-s", L"isearch-forward-regexp"},
        {L"C-SPC", L"set-mark-command"}, {L"C-_", L"undo"}, {L"C-a", L"move-beginning-of-line"},
        {L"C-b", L"backward-char"}, {L"C-d", L"delete-char"}, {L"C-e", L"move-end-of-line"},
        {L"C-f", L"forward-char"}, {L"C-g", L"keyboard-quit"}, {L"C-h", L"delete-backward-char"},
        {L"C-i", L"indent-for-tab-command"}, {L"C-j", L"newline"}, {L"C-k", L"kill-line"},
        {L"C-l", L"recenter-top-bottom"}, {L"C-m", L"newline"}, {L"C-n", L"next-line"},
        {L"C-o", L"open-line"}, {L"C-p", L"previous-line"}, {L"C-r", L"isearch-backward"},
        {L"C-s", L"isearch-forward"}, {L"C-t", L"transpose-chars"}, {L"C-u", L"universal-argument"},
        {L"C-v", L"scroll-up-command"}, {L"C-w", L"kill-region"},
        {L"C-x (", L"start-kbd-macro"}, {L"C-x )", L"end-kbd-macro"}, {L"C-x 0", L"delete-window"},
        {L"C-x 1", L"delete-other-windows"}, {L"C-x 2", L"split-window-below"}, {L"C-x 3", L"split-window-right"},
        {L"C-x 5 0", L"delete-frame"}, {L"C-x 5 1", L"delete-other-frames"}, {L"C-x 5 2", L"make-frame"},
        {L"C-x 5 C-f", L"find-file-other-frame"}, {L"C-x 5 b", L"switch-to-buffer-other-frame"},
        {L"C-x 5 d", L"dired-other-frame"}, {L"C-x 5 f", L"find-file-other-frame"}, {L"C-x 5 o", L"other-frame"},
        {L"C-x C-;", L"comment-line"}, {L"C-x C-b", L"list-buffers"}, {L"C-x C-c", L"save-buffers-kill-terminal"},
        {L"C-x C-f", L"find-file"}, {L"C-x C-q", L"read-only-mode"}, {L"C-x C-s", L"save-buffer"},
        {L"C-x C-w", L"write-file"}, {L"C-x C-x", L"exchange-point-and-mark"},
        {L"C-x RET f", L"set-buffer-file-coding-system"}, {L"C-x RET r", L"revert-buffer-with-coding-system"},
        {L"C-x `", L"next-error"}, {L"C-x b", L"switch-to-buffer"}, {L"C-x d", L"dired"},
        {L"C-x e", L"call-last-kbd-macro"}, {L"C-x h", L"mark-whole-buffer"}, {L"C-x k", L"kill-buffer"},
        {L"C-x o", L"other-window"}, {L"C-x r SPC", L"point-to-register"}, {L"C-x r g", L"insert-register"},
        {L"C-x r i", L"insert-register"}, {L"C-x r j", L"jump-to-register"}, {L"C-x r s", L"copy-to-register"},
        {L"C-x r x", L"copy-to-register"}, {L"C-x u", L"undo"}, {L"C-y", L"yank"},
        {L"DEL", L"delete-backward-char"}, {L"M-!", L"shell-command"}, {L"M-%", L"query-replace"},
        {L"M--", L"negative-argument"}, {L"M-/", L"dabbrev-expand"},
        {L"M-0", L"digit-argument"}, {L"M-1", L"digit-argument"}, {L"M-2", L"digit-argument"},
        {L"M-3", L"digit-argument"}, {L"M-4", L"digit-argument"}, {L"M-5", L"digit-argument"},
        {L"M-6", L"digit-argument"}, {L"M-7", L"digit-argument"}, {L"M-8", L"digit-argument"},
        {L"M-9", L"digit-argument"}, {L"M-:", L"eval-expression"}, {L"M-;", L"comment-dwim"},
        {L"M-<", L"beginning-of-buffer"}, {L"M->", L"end-of-buffer"}, {L"M-DEL", L"backward-kill-word"},
        {L"M-ESC :", L"eval-expression"}, {L"M-ESC ESC", L"keyboard-escape-quit"},
        {L"M-b", L"backward-word"}, {L"M-c", L"capitalize-word"}, {L"M-d", L"kill-word"},
        {L"M-f", L"forward-word"}, {L"M-g M-g", L"goto-line"}, {L"M-g M-n", L"next-error"},
        {L"M-g M-p", L"previous-error"}, {L"M-g g", L"goto-line"}, {L"M-g n", L"next-error"},
        {L"M-g p", L"previous-error"}, {L"M-h", L"mark-paragraph"}, {L"M-l", L"downcase-word"},
        {L"M-q", L"fill-paragraph"}, {L"M-u", L"upcase-word"}, {L"M-v", L"scroll-down-command"},
        {L"M-w", L"kill-ring-save"}, {L"M-x", L"execute-extended-command"}, {L"M-y", L"yank-pop"},
        {L"M-|", L"shell-command-on-region"}, {L"RET", L"newline"}, {L"S-RET", L"newline"},
        {L"TAB", L"indent-for-tab-command"},
    };
    for (const auto& [k, c] : kGlobal) g.bind(std::wstring(k), std::wstring(c));
}

void installDefaultMinibufferKeymap(Keymap& m) {
    static const std::pair<const wchar_t*, const wchar_t*> kMini[] = {
        {L"<down>", L"next-history-element"}, {L"<up>", L"previous-history-element"}, {L"C-g", L"keyboard-quit"},
        {L"C-j", L"exit-minibuffer"}, {L"C-m", L"exit-minibuffer"}, {L"M-n", L"next-history-element"},
        {L"M-p", L"previous-history-element"}, {L"RET", L"exit-minibuffer"}, {L"SPC", L"minibuffer-complete-word"},
        {L"TAB", L"minibuffer-complete"},
    };
    for (const auto& [k, c] : kMini) m.bind(std::wstring(k), std::wstring(c));
}

void installDefaultTerminalKeymap(Keymap& t) {
    t.bind(L"C-c C-c", L"terminal-interrupt");
    t.bind(L"C-c C-j", L"terminal-copy-mode");
    t.bind(L"C-c C-k", L"terminal-char-mode");
}

// ------------------------------------------------------------
// KeymapService
// ------------------------------------------------------------
KeymapService::KeymapService() {
    installDefaultGlobalKeymap(global);
    installDefaultMinibufferKeymap(minibuffer);
    installDefaultTerminalKeymap(terminal);
}

KeymapStack KeymapService::stack() const {
    if (currentStack) return currentStack();
    KeymapStack s;
    s.global = &global;
    s.minibuffer = &minibuffer;
    return s;
}

std::wstring KeymapService::globalSetKey(const std::wstring& sequence, const std::wstring& command) {
    auto keys = key::splitSequence(sequence);
    if (keys.empty()) return L"キー列が空です";
    global.bind(keys, command);
    return L"";
}

std::wstring KeymapService::localSetKey(const std::wstring& sequence, const std::wstring& command) {
    auto keys = key::splitSequence(sequence);
    if (keys.empty()) return L"キー列が空です";
    Keymap* local = currentLocalKeymap ? currentLocalKeymap() : nullptr;
    if (!local) return L"いまのバッファにローカルのキーマップがありません";
    local->bind(keys, command);
    return L"";
}

std::optional<std::wstring> KeymapService::whereIsCommand(const std::wstring& command) const {
    return whereIs(stack(), command);
}

std::wstring KeymapService::describeKeyBriefly(const std::wstring& sequence) const {
    KeyDispatcher d;
    KeyDispatcher::Outcome o;
    const auto st = stack();
    using K = KeyDispatcher::Kind;
    // 打鍵を読むのと同じに、前置きでなくなった所で止める（nem.mac feedKeyDescriber）
    for (const auto& k : key::splitSequence(sequence)) {
        o = d.feed(k, st);
        if (o.kind != K::Prefix) break;
    }
    switch (o.kind) {
    case K::Command:
    case K::KeyboardQuit:
    case K::SelfInsert:
        return key::joinSequence(o.sequence) + L" runs the command " + o.command;
    case K::Prefix:
        return o.echo; // "C-x-" のような途中の表示
    case K::Quit:
        return L"Quit";
    case K::Undefined:
    default:
        return o.echo.empty() ? std::wstring(L"") : o.echo; // "<列> is undefined"
    }
}

std::wstring KeymapService::describeBindings() const {
    // いまのバッファで効く割り当てを、引き順で引き直して重なりを除く（辞書順）。
    const auto st = stack();
    std::map<std::wstring, std::wstring> effective;
    forEachKeymap(st, [&](const Keymap& m) {
        for (const auto& [seq, cmd] : m.bindings()) {
            auto r = resolveKey(st, key::splitSequence(seq));
            if (r.kind == Keymap::Kind::Command) effective.emplace(seq, r.command);
        }
        return false;
    });
    std::wstring out;
    for (const auto& [seq, cmd] : effective) {
        out += seq;
        if (seq.size() < 16) out.append(16 - seq.size(), L' '); else out += L' ';
        out += cmd;
        out += L'\n';
    }
    return out;
}

void KeymapService::registerCommands(CommandRegistry& reg) {
    // where-is{name} -> string|null（registry.json）。無ければ null を返し、文言はミニバッファ側で "<name> is not on any key"。
    reg.define(L"where-is", L"コマンドに割り当てられたキーを示す",
               {Param::requiredString(L"name", L"コマンド名")}, L"string|null", false,
               [this](const CallContext& c) -> Value {
                   auto k = whereIsCommand(c.string(L"name"));
                   return k ? Value::string(*k) : Value::null();
               });
    reg.setRemote(L"where-is", L"read");
    reg.define(L"describe-key-briefly", L"キー列が走らせるコマンドの名前を示す（<f1> c）",
               {Param::requiredString(L"key", L"キー列（例 C-x C-f）")}, L"string", false,
               [this](const CallContext& c) -> Value { return Value::string(describeKeyBriefly(c.string(L"key"))); });
    reg.define(L"describe-key", L"キー列が走らせるコマンドとその説明を示す（<f1> k）",
               {Param::requiredString(L"key", L"キー列（例 C-x C-f）")}, L"string", false,
               [this](const CallContext& c) -> Value { return Value::string(describeKeyBriefly(c.string(L"key"))); });
    reg.define(L"describe-bindings", L"いまのバッファで効くキーの一覧を *Help* に出す（<f1> b）",
               {}, L"string", false,
               [this](const CallContext&) -> Value { return Value::string(describeBindings()); });
    // registry.json に無い補助（JS の nem.bindKey が全体に足す口と同じ中身）。
    reg.define(L"global-set-key", L"全体のキーマップにキー列を割り当てる",
               {Param::requiredString(L"key", L"キー列"), Param::requiredString(L"command", L"コマンド名")}, L"null", false,
               [this](const CallContext& c) -> Value {
                   auto e = globalSetKey(c.string(L"key"), c.string(L"command"));
                   if (!e.empty()) throw NemError(e);
                   return Value::null();
               });
    reg.define(L"local-set-key", L"いまのメジャーモードのキーマップにキー列を割り当てる",
               {Param::requiredString(L"key", L"キー列"), Param::requiredString(L"command", L"コマンド名")}, L"null", false,
               [this](const CallContext& c) -> Value {
                   auto e = localSetKey(c.string(L"key"), c.string(L"command"));
                   if (!e.empty()) throw NemError(e);
                   return Value::null();
               });
}

} // namespace nem::core
