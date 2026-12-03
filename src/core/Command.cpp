// NemCore: Command の登録簿の実装（commands.md §2〜§8）。
#include "nem/core/Command.h"

#include <memory>

namespace nem::core {

// ---- 定義 ----

void CommandRegistry::define(const std::wstring& name, const std::wstring& doc, std::vector<Param> params,
                             const std::wstring& returnType, bool recordable,
                             std::function<Value(const CallContext&)> body) {
    Command c;
    c.name = name;
    c.doc = doc;
    c.params = std::move(params);
    c.returnType = returnType;
    c.implemented = true;
    c.recordable = recordable;
    c.body = std::move(body);
    commands_[name] = std::move(c); // 同じ名前は黙って置き換える（§2.1）
}

void CommandRegistry::define(Command c) {
    c.implemented = c.implemented || static_cast<bool>(c.body) || static_cast<bool>(c.run);
    std::wstring name = c.name;
    commands_[name] = std::move(c);
}

void CommandRegistry::define(const std::wstring& name, const std::wstring& doc,
                             std::function<std::wstring()> run) {
    Command c;
    c.name = name;
    c.doc = doc;
    c.implemented = true;
    c.returnType = L"string";
    c.run = std::move(run);
    commands_[name] = std::move(c);
}

void CommandRegistry::defineUnimplemented(const std::wstring& name, const std::wstring& doc) {
    Command c;
    c.name = name;
    c.doc = doc.empty() ? L"未実装" : doc; // 空の doc は持たない（§1）
    c.implemented = false;
    c.recordable = false; // 未実装はマクロに記録しない（§8）
    commands_[name] = std::move(c);
}

void CommandRegistry::setRemote(const std::wstring& name, const std::wstring& remote) {
    if (Command* c = findMutable(name)) c->remote = remote;
}

void CommandRegistry::setModifying(const std::wstring& name, bool modifying) {
    if (Command* c = findMutable(name)) c->modifying = modifying;
}

// ---- 引く ----

const Command* CommandRegistry::find(const std::wstring& name) const {
    auto it = commands_.find(name);
    if (it == commands_.end()) return nullptr;
    return &it->second;
}

Command* CommandRegistry::findMutable(const std::wstring& name) {
    auto it = commands_.find(name);
    if (it == commands_.end()) return nullptr;
    return &it->second;
}

std::vector<std::wstring> CommandRegistry::names() const {
    std::vector<std::wstring> out;
    out.reserve(commands_.size());
    for (const auto& kv : commands_) out.push_back(kv.first);
    return out; // std::map なので辞書順
}

// ---- 検査（§4） ----

Value CommandRegistry::checkArguments(const Command& c, const Value& args) const {
    Value in = args.isObject() ? args : Value::obj();
    // 1. 知らない引数
    for (const auto& kv : in.object) {
        bool known = false;
        for (const auto& p : c.params) if (p.name == kv.first) { known = true; break; }
        if (!known) throw NemError(c.name + L": 知らない引数 " + kv.first);
    }
    // 2. 宣言の順に
    Value out = Value::obj();
    for (const auto& p : c.params) {
        const Value* v = in.get(p.name);
        if (v && !v->isNull()) {
            if (!v->matchesType(p.type)) {
                throw NemError(c.name + L": 引数 " + p.name + L" は " + p.type + L" です（" + v->jsonString() + L"）");
            }
            out.set(p.name, *v);
        } else {
            if (!p.def.has_value()) throw NemError(c.name + L": 引数 " + p.name + L" が要ります");
            if (!p.def->isNull()) out.set(p.name, *p.def); // 既定値が null なら「値なし」（鍵を作らない）
        }
    }
    return out;
}

// ---- 呼ぶ ----

bool CommandRegistry::isPrefixCommand(const std::wstring& name) {
    return name == L"universal-argument" || name == L"universal-argument-more" || name == L"digit-argument" || name == L"negative-argument";
}

bool CommandRegistry::keepsLastCommand(const std::wstring& name) {
    return name == L"keyboard-quit" || isPrefixCommand(name);
}

Invocation CommandRegistry::recordedInvocation(const Command& c, const Value& checkedArgs) const {
    Invocation inv;
    inv.name = c.name;
    inv.args = Value::obj();
    // 既定値と等しい引数は記録しない（§9.2）
    for (const auto& p : c.params) {
        const Value* v = checkedArgs.get(p.name);
        if (!v) continue;
        if (p.def.has_value() && *p.def == *v) continue;
        inv.args.set(p.name, *v);
    }
    return inv;
}

Value CommandRegistry::execute(const Command& c, Value checkedArgs, bool interactive, bool replaying) {
    // 1. 未実装
    if (!c.implemented) throw NemError(L"未実装: " + c.name);
    // 自分を呼ぶ JS のコマンドなどがスタックを使い切ると、nem ごと落ちて未保存を失う
    if (depth_ >= 60) throw NemError(L"コマンドの入れ子が深すぎます: " + c.name);
    // 2. 読み取り専用（書き換えるコマンドだけ）
    // yank は本体で調べる（端末の char モードでは読み取り専用でも端末へ貼る。terminal.md §6.2）
    if (c.modifying && c.name != L"yank" && hooks.readOnlyBufferName) {
        if (auto ro = hooks.readOnlyBufferName()) throw NemError(L"Buffer is read-only: " + *ro);
    }
    // 2.5. 外で書き換わったファイルの最初の編集（問う呼び出しは、答えの後に本体を走り直す）
    if ((c.modifying || c.name == L"yank") && hooks.supersession) {  // yank は読み取り専用の検査が本体なので modifying ではない（端末の char モード）が、ファイルのバッファへ書くので問う
        if (hooks.supersession(c, interactive && !replaying, [this, c, checkedArgs, interactive] { execute(c, checkedArgs, interactive, false); })) return Value::null();
    }
    // 外（MCP・JS・ツール）から読むだけのコマンドを呼んでも、利用者の操作のつながり
    // （kill の結合・連続入力の取り消し単位・C-n の桁・yank-pop）を切らない（nem.mac の quiet）。
    const bool quiet = !interactive && !c.recordable && !c.modifying;
    // 3. 取り消しの区切り（quiet なら入れない）
    if (hooks.undoBoundary && !quiet) hooks.undoBoundary(c.name);
    // 4. 記録（run で・recordable・実装済み。本体の前）
    if (interactive && c.recordable && invocationObserver) invocationObserver(recordedInvocation(c, checkedArgs));
    // 5. 本体
    if (executeObserver) executeObserver(c.name);
    Value result;
    ++depth_;
    try {
        if (c.body) {
            CallContext ctx;
            ctx.args = std::move(checkedArgs);
            ctx.calledInteractively = interactive || replaying;
            result = c.body(ctx);
        } else if (c.run) {
            result = Value::string(c.run());
        }
    } catch (...) {
        --depth_;
        if (!quiet) {
            if (hooks.afterBody) hooks.afterBody(c.name);
            if ((depth_ == 0 || replaying) && hooks.setLastCommand && !keepsLastCommand(c.name)) hooks.setLastCommand(c.name);
        }
        throw;
    }
    --depth_;
    if (!quiet) {
        // 6. 本体の後
        if (hooks.afterBody) hooks.afterBody(c.name);
        if (hooks.afterSuccess) hooks.afterSuccess(c.name);
        // 7. 直前のコマンド（いちばん外側と、マクロの再生で流れた 1 つ 1 つ。Emacs の execute-kbd-macro は 1 つ 1 つを command_loop_1 で走らせる）
        if ((depth_ == 0 || replaying) && hooks.setLastCommand && !keepsLastCommand(c.name)) hooks.setLastCommand(c.name);
    }
    return result;
}

Value CommandRegistry::call(const std::wstring& name, const Value& args) {
    const Command* c = find(name);
    if (!c) throw NemError(name + L" は定義されていません");
    if (!c->implemented) throw NemError(L"未実装: " + name);
    Command copy = *c; // 本体の中で同じ名前を定義し直しても壊れないように写す
    Value checked = checkArguments(copy, args);
    return execute(copy, std::move(checked), false);
}

Value CommandRegistry::callReplaying(const std::wstring& name, const Value& args) {
    const Command* c = find(name);
    if (!c) throw NemError(name + L" は定義されていません");
    if (!c->implemented) throw NemError(L"未実装: " + name);
    Command copy = *c;
    Value checked = checkArguments(copy, args);
    return execute(copy, std::move(checked), false, true);
}

std::optional<std::wstring> CommandRegistry::call(const std::wstring& name) const {
    const Command* c = find(name);
    if (!c) return std::nullopt;
    if (!c->implemented) return L"未実装: " + name;
    try {
        // const の互換口: execute の手順は通さず本体だけ呼ぶ（最小版と同じ振る舞い）。
        if (c->run) return c->run();
        if (c->body) {
            CallContext ctx;
            ctx.args = checkArguments(*c, Value::obj());
            return c->body(ctx).description();
        }
        return L"未実装: " + name;
    } catch (const NemError& e) {
        return e.message;
    }
}

Value CommandRegistry::run(const std::wstring& name, const std::optional<long long>& prefix,
                           const std::optional<std::wstring>& typedText,
                           const std::function<void(const Value&)>& onDone,
                           const std::optional<std::wstring>& eventKey) {
    const Command* c = find(name);
    if (!c) throw NemError(name + L" は定義されていません");
    if (!c->implemented) throw NemError(L"未実装: " + name);
    Command copy = *c;

    std::optional<long long> pfx = prefix;
    if (!pfx && hooks.prefixArgument) pfx = hooks.prefixArgument();

    // 対話の処理を持つコマンド（§6.1）: 集め終えたら続きで検査→execute。
    // 続きはミニバッファの確定（RET）など、run が戻った後に呼ばれる。ローカルへの参照は持たず、共有の値で持つ。
    if (copy.collect) {
        struct Shared { Value result; bool done = false; };
        auto st = std::make_shared<Shared>();
        auto cmd = std::make_shared<Command>(copy);
        auto onDoneCopy = onDone;
        Value seed = Value::obj();
        for (const auto& p : copy.params) {  // 打った文字・呼んだキーは集める前の種に入れる（端末の送信系。キーから呼ばれたとき）
            if (p.name == L"text" && typedText) seed.set(L"text", Value::string(*typedText));
            if (p.name == L"key" && eventKey) seed.set(L"key", Value::string(*eventKey));
        }
        copy.collect(pfx, seed, [this, st, cmd, onDoneCopy](Value collected) {
            Value checked = checkArguments(*cmd, collected);
            st->result = execute(*cmd, std::move(checked), true);
            st->done = true;
            if (onDoneCopy) onDoneCopy(st->result);
        });
        return st->done ? st->result : Value::null();
    }

    // 対話の処理を持たない（§6.2）
    Value args = Value::obj();
    bool hasCount = false, hasText = false, hasKey = false;
    for (const auto& p : copy.params) {
        if (p.name == L"count") hasCount = true;
        if (p.name == L"text") hasText = true;
        if (p.name == L"key") hasKey = true;
    }
    if (pfx && hasCount) args.set(L"count", Value::integer(*pfx));
    // 打った文字（self-insert-command・キー状態の文字のコマンド isearch-printing-char）。text を持つコマンドだけ
    if (hasText && typedText) args.set(L"text", Value::string(*typedText));
    if (hasKey && eventKey) args.set(L"key", Value::string(*eventKey));  // 呼んだキー（端末の terminal-send-key）
    for (const auto& p : copy.params) {
        if (p.required() && !args.get(p.name)) {
            throw NemError(name + L": 引数 " + p.name + L" が要ります（対話では集められません）");
        }
    }
    Value checked = checkArguments(copy, args);
    Value result = execute(copy, std::move(checked), true);
    if (onDone) onDone(result);
    return result;
}

// ---- 宣言（§3.2） ----

Value CommandRegistry::commandSchema(const Command& c) const {
    Value props = Value::obj();
    Value required = Value::array();
    for (const auto& p : c.params) {
        Value prop = Value::obj();
        if (p.type != L"any") prop.set(L"type", Value::string(p.type));
        if (p.def.has_value() && !p.def->isNull()) prop.set(L"default", *p.def);
        prop.set(L"description", Value::string(p.doc));
        props.set(p.name, prop);
        if (p.required()) required.list.push_back(Value::string(p.name));
    }
    Value schema = Value::obj();
    schema.set(L"type", Value::string(L"object"));
    schema.set(L"properties", props);
    schema.set(L"required", required); // 空でも必ず付ける（§3.3）
    Value tool = Value::obj();
    tool.set(L"name", Value::string(c.name));
    std::wstring desc = c.doc;
    if (!c.returns.empty()) desc += L"\n戻り値: " + c.returns;
    tool.set(L"description", Value::string(desc));
    tool.set(L"input_schema", schema);
    return tool;
}

Value CommandRegistry::commandSchemas(bool includeUnimplemented) const {
    Value out = Value::array();
    for (const auto& kv : commands_) { // 名前の順
        if (!kv.second.implemented && !includeUnimplemented) continue;
        out.list.push_back(commandSchema(kv.second));
    }
    return out;
}

// ---- registry.json ----

Value CommandRegistry::registryEntry(const Command& c) const {
    Value e = Value::obj();
    e.set(L"name", Value::string(c.name));
    e.set(L"doc", Value::string(c.doc));
    e.set(L"implemented", Value::boolean(c.implemented));
    e.set(L"recordable", Value::boolean(c.recordable));
    e.set(L"interactive", Value::boolean(c.interactive));
    e.set(L"remote", Value::string(c.remote));
    e.set(L"returnType", Value::string(c.returnType));
    if (!c.returns.empty()) e.set(L"returns", Value::string(c.returns));
    Value params = Value::array();
    for (const auto& p : c.params) {
        Value pv = Value::obj();
        pv.set(L"name", Value::string(p.name));
        pv.set(L"type", Value::string(p.type));
        pv.set(L"doc", Value::string(p.doc));
        pv.set(L"required", Value::boolean(p.required()));
        if (p.def.has_value()) pv.set(L"default", *p.def); // 既定値があれば null でも出す（§3.3）
        params.list.push_back(pv);
    }
    e.set(L"params", params);
    return e;
}

Value CommandRegistry::registryCommands() const {
    Value out = Value::array();
    for (const auto& kv : commands_) out.list.push_back(registryEntry(kv.second));
    return out;
}

} // namespace nem::core

namespace nem::core {

Value Invocation::toValue() const {
    Value v = Value::obj();
    v.set(L"name", Value::string(name));
    v.set(L"args", args.isObject() ? args : Value::obj());
    return v;
}

} // namespace nem::core
