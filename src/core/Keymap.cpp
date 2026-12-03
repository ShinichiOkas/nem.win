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
    std::wstring when;  // 割り当ての条件（空は無条件）。Command の節だけが持つ
    std::wstring origin;  // 割り当てを宣言した所（空は不明）。Command の節だけが持つ
    std::map<std::wstring, std::unique_ptr<Node>> children;
};

Keymap::Keymap() : root_(std::make_unique<Node>()) {}
Keymap::Keymap(Keymap&&) noexcept = default;
Keymap& Keymap::operator=(Keymap&&) noexcept = default;
Keymap::~Keymap() = default;

bool keymapWhenKnown(const std::wstring& when) { return when.empty() || when == L"prefix-not-integer"; }

void Keymap::bind(const std::wstring& sequence, const std::wstring& command, const std::wstring& when, const std::wstring& origin) {
    bind(key::splitSequence(sequence), command, when, origin);
}

void Keymap::bind(const std::vector<std::wstring>& keys, const std::wstring& command, const std::wstring& when, const std::wstring& origin) {
    if (keys.empty()) return;
    Node* n = root_.get();
    for (size_t i = 0; i < keys.size(); ++i) {
        const std::wstring k = key::normalize(keys[i]);
        auto it = n->children.find(k);
        if (it == n->children.end()) it = n->children.emplace(k, std::make_unique<Node>()).first;
        Node* child = it->second.get();
        if (i + 1 < keys.size()) {
            // 途中: コマンドなら前置きで置き換える
            if (child->kind == Kind::Command || child->kind == Kind::Pass) { child->kind = Kind::Prefix; child->command.clear(); child->when.clear(); child->origin.clear(); }
        } else {
            // 最後: 前置きならコマンドで置き換え（下の割り当ては消える）
            child->children.clear();
            child->kind = Kind::Command;
            child->command = command;
            child->when = when;
            child->origin = origin;
        }
        n = child;
    }
}

void Keymap::bindPass(const std::vector<std::wstring>& keys, const std::wstring& origin) {
    if (keys.empty()) return;
    bind(keys, L"", L"", origin);  // 空のコマンド名の葉を Pass の印にする（下で kind を直す）
    Node* n = root_.get();
    for (const auto& k : keys) n = n->children.at(key::normalize(k)).get();
    n->kind = Kind::Pass;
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

Keymap::Lookup Keymap::lookup(const std::vector<std::wstring>& keys, const WhenFn* when) const {
    Lookup r;
    if (keys.empty()) return r;
    const Node* n = root_.get();
    bool found = true;
    for (const auto& k : keys) {
        auto it = n->children.find(k);
        if (it == n->children.end()) { found = false; break; } // None
        n = it->second.get();
        if ((n->kind == Kind::Command || n->kind == Kind::Pass) && &k != &keys.back()) { found = false; break; } // コマンド・Pass の下にはキーが無い
    }
    if (found) {
        // 条件が偽の行は割り当てが無い物として扱う（未割り当ての規則に落ちる）
        if (n->kind == Kind::Command && !n->when.empty() && when && *when && !(*when)(n->when)) found = false;
        else {
            r.kind = n->kind;
            if (n->kind == Kind::Command) { r.command = n->command; r.origin = n->origin; }
            return r;
        }
    }
    if (parent_) return parent_->lookup(keys, when);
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

namespace {
void collectEntries(const Keymap::Node* n, std::vector<std::wstring>& path, std::vector<Keymap::Entry>& out) {
    for (const auto& [k, child] : n->children) {
        path.push_back(k);
        if (child->kind == Keymap::Kind::Command || child->kind == Keymap::Kind::Pass)
            out.push_back({key::joinSequence(path), child->command, child->when, child->kind == Keymap::Kind::Pass});
        else collectEntries(child.get(), path, out);
        path.pop_back();
    }
}
} // namespace

std::vector<Keymap::Entry> Keymap::entries() const {
    std::vector<Entry> out;
    std::vector<std::wstring> path;
    collectEntries(root_.get(), path, out);
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.key != b.key ? a.key < b.key : a.command < b.command; });
    return out;
}

std::vector<std::pair<std::wstring, std::wstring>> Keymap::bindings() const {
    std::vector<std::pair<std::wstring, std::wstring>> out;
    std::vector<std::wstring> path;
    collect(root_.get(), path, out);
    std::sort(out.begin(), out.end());
    return out;
}

std::unique_ptr<Keymap> Keymap::withEntryKey(const std::wstring& entryKey) const {
    static const std::wstring placeholder = L"<repeat-key>";
    if (lookup({placeholder}).kind != Kind::Command) return nullptr;
    const std::wstring key = key::normalize(entryKey);
    auto resolved = std::make_unique<Keymap>();
    for (const Entry& e : entries()) {
        const std::vector<std::wstring> seq = key::splitSequence(e.key);
        const std::wstring origin = lookup(seq).origin;
        if (e.key == placeholder) {
            if (!key.empty()) resolved->bind(key, e.command, e.when, origin);
        } else if (e.pass) {
            resolved->bindPass(seq, origin);
        } else {
            resolved->bind(seq, e.command, e.when, origin);
        }
    }
    resolved->setParent(parent_);
    return resolved;
}

void Keymap::clear() { root_->children.clear(); }
bool Keymap::empty() const { return root_->children.empty(); }
bool Keymap::hasMetaBindings() const {
    for (const auto& kv : root_->children)
        if (kv.first.rfind(L"M-", 0) == 0 || kv.first.rfind(L"C-M-", 0) == 0 || kv.first.rfind(L"M-C-", 0) == 0) return true;
    return false;
}

// ------------------------------------------------------------
// 引き順
// ------------------------------------------------------------
namespace {
void forEachKeymap(const KeymapStack& s, const std::function<bool(const Keymap&)>& f) {
    // 返り値 true で打ち切り
    if (s.keyState && f(*s.keyState)) return;  // 引き順の 0 番: 有効なキー状態のキーマップ
    if (s.minibufferSelected) {
        for (const Keymap* m = s.minibuffer; m; m = m->parent())  // 補完の問いのキーマップは親（minibuffer）へ続く
            if (f(*m)) return;
        if (s.global) f(*s.global);
        return;
    }
    if (s.terminalChar && f(*s.terminalChar)) return;
    if (s.terminal && f(*s.terminal)) return;
    for (auto* m : s.minor) if (m && f(*m)) return;
    for (auto* m : s.major) if (m && f(*m)) return;
    if (s.global) f(*s.global);
}
} // namespace

Keymap::Lookup resolveKey(const KeymapStack& stack, const std::vector<std::wstring>& keys) {
    Keymap::Lookup found;
    forEachKeymap(stack, [&](const Keymap& m) {
        auto r = m.lookup(keys, stack.when ? &stack.when : nullptr);
        if (r.kind == Keymap::Kind::Pass) return false;  // 下位へ譲る印（端末のエディタのキー）
        if (r.kind != Keymap::Kind::None) { found = r; return true; } // 最初に返したものを採る
        return false;
    });
    return found;
}

std::vector<std::wstring> whereIsAll(const KeymapStack& stack, const std::wstring& command) {
    // 並びはキーマップの引き順、キーマップの中は列の文字の順（commands.md §11.5。先頭が where-is の答え）
    std::vector<std::wstring> result;
    std::set<std::wstring> seen;
    // 文字のコマンドは文字キー全部への暗黙の割り当て。範囲の 1 行にまとめて出す（Emacs の describe-bindings の範囲の形。§5.1）
    if (!stack.keyStatePrinting.empty() && stack.keyStatePrinting == command) result.push_back(L"SPC .. ~");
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

    // キー状態の文字キーの暗黙の割り当て（isearch-printing-char。§5.1）は、引き順の 0 番（状態）の中で決める: 状態のキーマップに無い
    // 文字キーは、下位のキーマップ（dired の n・q・SPC、ミニバッファの SPC など）に取られず、状態の文字のコマンドへ引く
    if (pending_.empty() && !stack.keyStatePrinting.empty()) {
        const bool inState = stack.keyState && stack.keyState->lookup({k}, stack.when ? &stack.when : nullptr).kind != Keymap::Kind::None;
        if (!inState) {
            if (auto t = key::eventText(k)) {
                o.kind = Kind::SelfInsert; o.text = *t; o.command = stack.keyStatePrinting; o.sequence = {k};
                return o;
            }
        }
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
// KeymapService
// ------------------------------------------------------------
// キーの割り当て（データ）はコアに持たない（AD-5・ad1-commands §5.5）。起動時に built-in の JS（bindings.js）の宣言
// （nem.defineKeymap・nem.bindKey）がここへ入る。
KeymapService::KeymapService() = default;

void KeymapService::setStateKeymap(const std::wstring& name, std::unique_ptr<Keymap> m) { stateMaps_[name] = std::move(m); }
void KeymapService::clearStateKeymap(const std::wstring& name) { stateMaps_.erase(name); }

Keymap* KeymapService::find(const std::wstring& name) {
    if (auto s = stateMaps_.find(name); s != stateMaps_.end()) return s->second.get();
    if (name == L"global") return &global;
    if (name == L"minibuffer") return &minibuffer;
    if (name == L"terminal") return &terminal;
    if (modeKeymap) {
        if (Keymap* m = modeKeymap(name)) return m;  // メジャーモードの名前＝そのモードのキーマップ
    }
    auto it = extra_.find(name);
    return it == extra_.end() ? nullptr : it->second.get();
}

const Keymap* KeymapService::find(const std::wstring& name) const { return const_cast<KeymapService*>(this)->find(name); }

Keymap& KeymapService::define(const std::wstring& name, const std::wstring& parent) {
    Keymap* m = find(name);
    if (!m) {
        if (name.empty()) throw NemError(L"defineKeymap: name が要ります");
        m = extra_.emplace(name, std::make_unique<Keymap>()).first->second.get();
    }
    if (!parent.empty()) {
        if (modeKeymap && modeKeymap(name)) throw NemError(L"defineKeymap: " + name + L" はモードのキーマップで、親は付けられない（モードの親を使う）");
        const Keymap* p = find(parent);
        if (!p) throw NemError(L"defineKeymap: 親のキーマップ " + parent + L" がありません");
        if (p == m) throw NemError(L"defineKeymap: " + name + L" は自分を親にできません");
        for (const Keymap* a = p->parent(); a; a = a->parent())
            if (a == m) throw NemError(L"defineKeymap: " + name + L" の親が輪になります");
        m->setParent(p);
    }
    return *m;
}

std::vector<std::wstring> KeymapService::names() const {
    std::vector<std::wstring> out{L"global", L"minibuffer", L"terminal"};
    for (const auto& [n, m] : extra_) out.push_back(n);  // map なので名前の順
    return out;
}

std::wstring KeymapService::bindKey(const std::wstring& sequence, const std::wstring& command, const std::wstring& keymap,
                                    const std::wstring& when) {
    Keymap* m = find(keymap.empty() ? std::wstring(L"global") : keymap);
    if (!m) throw NemError(L"bindKey: キーマップ " + keymap + L" がありません（nem.defineKeymap で作る）");
    if (!keymapWhenKnown(when)) throw NemError(L"bindKey: when は prefix-not-integer だけです: " + when);
    auto keys = key::splitSequence(sequence);
    if (keys.empty()) return L"キー列が空です";
    m->bind(keys, command, when, declaringOrigin);
    return L"";
}

KeymapStack KeymapService::stack() const {
    if (currentStack) return currentStack();
    KeymapStack s;
    s.global = &global;
    s.minibuffer = &minibuffer;
    s.when = keyWhen;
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

std::vector<std::pair<std::wstring, std::wstring>> KeymapService::keyStateBindings(std::wstring* name) const {
    std::vector<std::pair<std::wstring, std::wstring>> rows;
    if (name) name->clear();
    const auto st = stack();
    if (!st.keyState) return rows;
    if (name && activeKeyState) *name = activeKeyState().first;
    std::map<std::wstring, std::wstring> effective;
    for (const auto& [seq, cmd] : st.keyState->bindings()) {
        auto r = resolveKey(st, key::splitSequence(seq));  // 引き直す（when・前置きの途中を含め、実際に効くものだけ）
        if (r.kind == Keymap::Kind::Command) effective.emplace(seq, r.command);
    }
    if (!st.keyStatePrinting.empty()) effective.emplace(L"SPC .. ~", st.keyStatePrinting);  // 文字キーの暗黙の割り当て（範囲の 1 行。§5.1）
    rows.assign(effective.begin(), effective.end());
    return rows;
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
    if (!st.keyStatePrinting.empty()) effective.emplace(L"SPC .. ~", st.keyStatePrinting);  // 文字キーの暗黙の割り当て（範囲の 1 行。§5.1）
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
