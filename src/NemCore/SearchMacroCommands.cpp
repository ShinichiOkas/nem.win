// NemCore: 検索・置換・マクロ・レジスタ・ミニバッファ履歴を Editor（中核）に接続する口（SearchMacroCommands.h）。
//   registry.json の名前・引数・型・recordable で登録簿に載せる。台本 07・12・13・20・21。
#include "NemCore/SearchMacroCommands.h"

#include "NemCore/Perf.h"
#include "NemCore/Persist.h"

#include <algorithm>

namespace nem {

// ---- 値の変換 ----
macro::ArgValue toArgValue(const Value& v) {
    switch (v.kind) {
    case Value::Kind::Bool: return macro::ArgValue::boolean(v.b);
    case Value::Kind::Int: return macro::ArgValue::integer(v.i);
    case Value::Kind::String: return macro::ArgValue::string(v.s);
    case Value::Kind::List:
    case Value::Kind::Object: return macro::ArgValue::string(v.jsonString());
    default: return macro::ArgValue::null();
    }
}

Value toValue(const macro::ArgValue& a) {
    switch (a.kind) {
    case macro::ArgValue::Kind::Bool: return Value::boolean(a.b);
    case macro::ArgValue::Kind::Int: return Value::integer(a.i);
    case macro::ArgValue::Kind::String: return Value::string(a.s);
    default: return Value::null();
    }
}

macro::Invocation toMacroInvocation(const Invocation& inv) {
    macro::Invocation m;
    m.name = inv.name;
    if (inv.args.isObject()) {
        for (const auto& [k, v] : inv.args.object) m.args[k] = toArgValue(v);
    }
    return m;
}

Invocation toCoreInvocation(const macro::Invocation& inv) {
    Invocation c;
    c.name = inv.name;
    c.args = Value::obj();
    for (const auto& [k, v] : inv.args) c.args.object[k] = toValue(v);
    return c;
}

Value macroToValue(const macro::Macro& m) {
    Value out = Value::array();
    for (const auto& inv : m) out.list.push_back(toCoreInvocation(inv).toValue());
    return out;
}

namespace {

// 検索・マクロ・履歴の誤りを中核の誤りへ（文言はそのまま）。
template <class F>
Value guarded(F&& f) {
    try {
        return f();
    } catch (const search::Error& e) {
        throw NemError(e.message);
    } catch (const macro::Error& e) {
        throw NemError(e.message);
    }
}

// 対話中のキーは登録簿を通らない（本体の後の同期が走らない）ので、抜けるときに作業のポイントを窓の目印へ写す。
//   写さないと、置換・検索の途中のカーソルが窓では動かない。
struct SyncPointOnExit {
    Editor& ed;
    bool enabled;
    ~SyncPointOnExit() { if (enabled) ed.syncPointToWindow(); }
};

std::wstring stateFileOrEmpty(StateFile f) {
    if (isSnapshotLaunch()) return L"";
    try {
        ensureNemDirectory();
    } catch (...) {
        return L"";
    }
    return stateFilePath(f);
}

} // namespace

SearchMacroExtras::SearchMacroExtras(Editor& ed)
    : isearch(*this), queryReplace(*this), registers(*this), history(*this), macros(*this), ed_(ed) {
    // 記録の口: 対話で実行された recordable なコマンドをマクロへ。既にあった観測者にも渡す（macros.observer 経由）。
    previousObserver_ = ed_.registry.invocationObserver;
    macros.observer = [prev = previousObserver_](const macro::Invocation& m) {
        if (prev) prev(toCoreInvocation(m));
    };
    // ミニバッファが開いている間の編集はマクロに入れない（nem.mac の !minibufferActive。確定した続きのコマンドが引数つきで入る）
    ed_.registry.invocationObserver = [this](const Invocation& inv) {
        if (!ed_.minibufferOpen()) macros.record(toMacroInvocation(inv));
    };
    // 記録中はモードラインに Def を足す
    ed_.modes.modeLineSuffix = [this] { return macros.defining() ? std::wstring(L"Def") : std::wstring(); };
    // 他の機能（shell-command・grep など）が入力を履歴に足す口
    ed_.host.addHistory = [this](const std::wstring& name, const std::wstring& value) { history.add(name, value); };
    registerCommands();
}

std::vector<std::wstring> SearchMacroExtras::loadState() {
    std::vector<std::wstring> skipped;
    if (isSnapshotLaunch()) return skipped;
    try {
        skipped = macros.loadNamedMacros();
        if (!history.load()) skipped.push_back(L"history.json");
    } catch (const macro::Error& e) {
        skipped.push_back(e.message);
    }
    return skipped;
}

// ---- 対話中のキー ----
bool SearchMacroExtras::handleKey(const std::wstring& key) {
    // C-x e の直後の e は、もう一度流す（nem.mac Editor.handleKey の macroRepeatArmed。次の 1 打で必ず解く）
    if (macroRepeatArmed_) {
        macroRepeatArmed_ = false;
        if (key == L"e") {
            try { ed_.registry.run(L"call-last-kbd-macro"); }
            catch (const NemError& e) { ed_.echo(e.message); }
            return true;
        }
    }
    const SyncPointOnExit sync{ed_, isearch.active() || queryReplace.active()};
    try {
        if (isearch.active()) return isearch.handleKey(key);
        if (queryReplace.active()) return queryReplace.handleKey(key);
    } catch (const search::Error& e) {
        ed_.echo(e.message);
        return true;
    } catch (const NemError& e) {
        ed_.echo(e.message);
        return true;
    }
    return false;
}

bool SearchMacroExtras::handleText(const std::wstring& text) {
    // C-x e の直後の e（文字入力の経路）。handleKey と同じく次の 1 打で必ず解く
    if (macroRepeatArmed_) {
        macroRepeatArmed_ = false;
        if (text == L"e") {
            try { ed_.registry.run(L"call-last-kbd-macro"); }
            catch (const NemError& e) { ed_.echo(e.message); }
            return true;
        }
    }
    const SyncPointOnExit sync{ed_, isearch.active() || queryReplace.active()};
    try {
        if (isearch.active()) {
            isearch.append(text);
            return true;
        }
        if (queryReplace.active()) return queryReplace.handleKey(text);
    } catch (const search::Error& e) {
        ed_.echo(e.message);
        return true;
    } catch (const NemError& e) {
        ed_.echo(e.message);
        return true;
    }
    return false;
}

// ---- ホスト: バッファ ----
std::wstring SearchMacroExtras::text() {
    const perf::Span span("search.textCopy");
    return ed_.currentBuffer().text();
}
int SearchMacroExtras::point() { return static_cast<int>(ed_.currentBuffer().point()); }
void SearchMacroExtras::setPoint(int p) { ed_.currentBuffer().setPoint(p); }
void SearchMacroExtras::setMark(int p) { ed_.currentBuffer().setMark(p); }
void SearchMacroExtras::message(const std::wstring& s) { ed_.echo(s); }
void SearchMacroExtras::beep() {
    if (beepCallback) beepCallback();
}
void SearchMacroExtras::emit(const macro::Invocation& inv) { if (!ed_.minibufferOpen()) macros.record(inv); }

std::optional<search::Range> SearchMacroExtras::activeRegion() {
    Buffer& b = ed_.currentBuffer();
    auto m = b.mark();
    if (!b.markActive || !m) return std::nullopt;
    long long p = b.point();
    return search::Range{static_cast<int>(std::min(p, *m)), static_cast<int>(std::max(p, *m))};
}

void SearchMacroExtras::deactivateMark() { ed_.currentBuffer().markActive = false; }
bool SearchMacroExtras::readOnly() { return ed_.currentBuffer().readOnly() || ed_.modes.isReadOnly(ed_.currentBufferId()); }
std::wstring SearchMacroExtras::bufferName() { return ed_.currentBuffer().name(); }

void SearchMacroExtras::replaceRange(search::Range r, const std::wstring& t) {
    Buffer& b = ed_.currentBuffer();
    b.deleteRange(r.begin, r.end);
    b.insert(r.begin, t);
}

std::optional<search::Range> SearchMacroExtras::regionRange() {
    Buffer& b = ed_.currentBuffer();
    auto m = b.mark();
    if (!m) return std::nullopt;
    long long p = b.point();
    return search::Range{static_cast<int>(std::min(p, *m)), static_cast<int>(std::max(p, *m))};
}

void SearchMacroExtras::insertAt(int p, const std::wstring& t) { ed_.currentBuffer().insert(p, t); }

int SearchMacroExtras::makeMarker(int p) {
    Buffer& b = ed_.currentBuffer();
    markers_.emplace_back(b.name(), b.makeMarker(p));
    return static_cast<int>(markers_.size()) - 1;
}

std::optional<int> SearchMacroExtras::markerPosition(const std::wstring& buffer, int marker) {
    if (marker < 0 || marker >= static_cast<int>(markers_.size())) return std::nullopt;
    Buffer* b = ed_.findBuffer(buffer);
    if (!b || markers_[marker].first != buffer) return std::nullopt;
    return static_cast<int>(b->clamp(markers_[marker].second->position));
}

bool SearchMacroExtras::hasBuffer(const std::wstring& name) { return ed_.findBuffer(name) != nullptr; }
void SearchMacroExtras::switchToBuffer(const std::wstring& name) { ed_.switchToBuffer(name); }

// ---- ホスト: 履歴 ----
bool SearchMacroExtras::savehistMode() {
    if (savehistMode_) return savehistMode_();
    Value v = ed_.options.value(L"savehist-mode", ed_.currentBufferId());
    return v.isBool() ? v.b : true;
}
std::wstring SearchMacroExtras::historyFile() { return stateFileOrEmpty(StateFile::HistoryJson); }
std::optional<std::wstring> SearchMacroExtras::currentHistoryName() {
    return currentHistoryName_ ? currentHistoryName_() : std::nullopt;
}
std::wstring SearchMacroExtras::minibufferText() { return minibufferText_ ? minibufferText_() : L""; }
void SearchMacroExtras::setMinibufferText(const std::wstring& s) {
    if (setMinibufferText_) setMinibufferText_(s);
}
void SearchMacroExtras::flash(const std::wstring& t) {
    if (flash_) flash_(t);
    else ed_.echo(t);
}

// ---- ホスト: マクロ ----
void SearchMacroExtras::call(const macro::Invocation& inv) {
    // 再生は対話で打ったのと同じに扱う（nem.mac Macros.swift executeMacro → callReplaying）
    ed_.registry.callReplaying(inv.name, toCoreInvocation(inv).args);
}

bool SearchMacroExtras::hasImplementedCommand(const std::wstring& name) {
    const Command* c = ed_.registry.find(name);
    return c && c->implemented;
}

void SearchMacroExtras::defineMacroCommand(const std::wstring& name, const macro::Macro& m) {
    // 本体は名前で macros の最新を引く（置き換えに追従する）。説明は中身の並び（nem.mac Persist.swift defineNamedMacro）
    Command c;
    c.name = name;
    c.doc = L"キーボードマクロ（" + std::to_wstring(m.size()) + L" 個のコマンド）: ";
    for (size_t i = 0; i < m.size(); ++i) { if (i) c.doc += L" → "; c.doc += m[i].name; }
    c.params = {Param::count()};
    c.returnType = L"null";
    c.recordable = true;
    c.remote = L"write";
    c.implemented = true;
    c.body = [this, name](const CallContext& ctx) -> Value {
        return guarded([&]() -> Value {
            macros.runNamed(name, ctx.integer(L"count", 1));
            return Value::null();
        });
    };
    ed_.registry.define(std::move(c));
}

void SearchMacroExtras::removeMacroCommand(const std::wstring& name) {
    // 登録簿に外す口が無い（中核に要る API: CommandRegistry::remove）。今は呼べない状態にして残す。
    Command* c = ed_.registry.findMutable(name);
    if (!c) return;
    c->implemented = false;
    c->body = nullptr;
    c->run = nullptr;
    c->recordable = false;
}

std::wstring SearchMacroExtras::macrosFile() { return stateFileOrEmpty(StateFile::MacrosJson); }

// ---- コマンドの登録（registry.json の名前・引数・型・recordable・interactive・remote に合わせる） ----
void SearchMacroExtras::registerCommands() {
    CommandRegistry& reg = ed_.registry;

    struct Def {
        std::wstring name;
        std::wstring doc;
        std::vector<Param> params;
        std::wstring returnType = L"null";
        bool recordable = false;
        bool interactive = false;
        std::wstring remote = L"write";
        std::function<Value(const CallContext&)> body;
        // 引数無しの対話で集める処理（§6.1）。無ければ従来どおり（前置引数→count・欠けていれば誤り）。
        std::function<void(const std::optional<long long>&, Value, const std::function<void(Value)>&)> collect;
    };
    auto add = [&reg](Def d) {
        Command c;
        c.name = std::move(d.name);
        c.doc = std::move(d.doc);
        c.params = std::move(d.params);
        c.returnType = std::move(d.returnType);
        c.recordable = d.recordable;
        c.interactive = d.interactive;
        c.remote = std::move(d.remote);
        c.implemented = true;
        c.body = std::move(d.body);
        c.collect = std::move(d.collect);
        reg.define(std::move(c));
    };
    // 文字列の引数 1 つ（param）を、無ければミニバッファで尋ねて集める（FeatureCommands の askOneString と同じ作法）。
    //   prompt は尋ねる時点で作る（default つきの問い）。history は履歴の名前。makeOptions は尋ねる時点で AskOptions を作る（無ければ補完なし）。
    //   emptyMeansOmit が真なら空の入力は引数を置かない（clear-minibuffer-history の「空で全部」）。
    Editor* E = &ed_;
    auto askOne = [E](const wchar_t* param, std::function<std::wstring()> prompt, std::wstring history,
                      std::function<AskOptions()> makeOptions = nullptr, bool emptyMeansOmit = false) {
        return [E, param, prompt, history, makeOptions, emptyMeansOmit](const std::optional<long long>&, Value args,
                                                                        const std::function<void(Value)>& proceed) {
            if (const Value* v = args.get(param); v && v->isString() && !v->s.empty()) { proceed(args); return; }
            if (!E->askString) throw NemError(std::wstring(L"引数 ") + param + L" が要ります（対話では集められません）");
            AskOptions opts = makeOptions ? makeOptions() : AskOptions{};
            E->askString(prompt(), history, [args, param, proceed, emptyMeansOmit](const std::wstring& input) mutable {
                if (!(emptyMeansOmit && input.empty())) args.set(param, Value::string(input));
                proceed(args);
            }, opts);
        };
    };

    const std::wstring queryDoc = L"探す文字列（regexp では ICU の正規表現）";
    const std::wstring toDoc = L"置き換える文字列（regexp では $1・$0 が使える）";
    const std::wstring answersDoc = L"応答の列（y 置換・n 飛ばす・! 残りすべて・. 置換して終わる・, 置換して留まる・^ 戻る・q 終わる）。省略で !（すべて）";
    const std::wstring regDoc = L"レジスタの名前（1 文字）";

    // ---- 文字列・正規表現の検索（features.md §9〜§11）----
    for (bool fwd : {true, false}) {
        add({fwd ? L"search-forward" : L"search-backward",
             fwd ? L"ポイントから後ろへ string を探し、count 個目の一致の後ろへ移る"
                 : L"ポイントから前へ string を探し、count 個目の一致の頭へ移る",
             {Param::requiredString(L"string", L"探す文字列（小文字だけなら大小を区別しない）"), Param::count()},
             L"integer", true, true, L"write",
             [this, fwd](const CallContext& ctx) -> Value {
                 return guarded([&]() -> Value {
                     Buffer& b = ed_.currentBuffer();
                     int p = search::searchString(search::GraphemeText(b.text()), static_cast<int>(b.point()),
                                                  ctx.string(L"string"), fwd, ctx.integer(L"count", 1));
                     b.setPoint(p);
                     return Value::integer(p);
                 });
             }});
        add({fwd ? L"re-search-forward" : L"re-search-backward",
             fwd ? L"ポイントから後ろへ正規表現 regexp を探し、count 個目の一致の後ろへ移る"
                 : L"ポイントから前へ正規表現 regexp を探し、count 個目の一致の頭へ移る",
             {Param::requiredString(L"regexp", L"正規表現（ICU の書き方。小文字だけなら大小を区別しない）"), Param::count()},
             L"integer", true, true, L"write",
             [this, fwd](const CallContext& ctx) -> Value {
                 return guarded([&]() -> Value {
                     Buffer& b = ed_.currentBuffer();
                     int p = search::searchRegex(search::GraphemeText(b.text()), static_cast<int>(b.point()),
                                                 ctx.string(L"regexp"), fwd, ctx.integer(L"count", 1));
                     b.setPoint(p);
                     return Value::integer(p);
                 });
             }});
    }

    // ---- isearch（対話。キーは handleKey が受ける）。結果は search-forward などとして記録される（commands.md §9.3）----
    struct IS { const wchar_t* name; const wchar_t* doc; bool fwd; bool re; };
    const IS iss[] = {
        {L"isearch-forward", L"インクリメンタル検索（前方）。記録では search-forward になる", true, false},
        {L"isearch-backward", L"インクリメンタル検索（後方）。記録では search-backward になる", false, false},
        {L"isearch-forward-regexp", L"正規表現のインクリメンタル検索（前方・C-M-s）。記録では re-search-forward になる", true, true},
        {L"isearch-backward-regexp", L"正規表現のインクリメンタル検索（後方・C-M-r）。記録では re-search-backward になる", false, true},
    };
    for (const IS& s : iss) {
        add({s.name, s.doc, {}, L"null", false, false, L"write",
             [this, s](const CallContext&) -> Value {
                 return guarded([&]() -> Value {
                     isearch.start(s.fwd, s.re);
                     return Value::null();
                 });
             }});
    }

    // ---- query-replace（features.md §12）。answers があるか呼び出しが対話でなければ answers で流して置換の数を返す ----
    for (bool re : {false, true}) {
        add({re ? L"query-replace-regexp" : L"query-replace",
             re ? L"正規表現の一致を一つずつ確かめながら置き換える（C-M-%）"
                : L"一致を一つずつ確かめながら置き換える（M-%。領域があれば領域の中だけ）",
             {Param::requiredString(L"from", queryDoc), Param::requiredString(L"to", toDoc),
              Param::optional(L"answers", L"string", answersDoc)},
             L"integer", false, true, L"write",
             [this, re](const CallContext& ctx) -> Value {
                 return guarded([&]() -> Value {
                     std::optional<std::wstring> answers;
                     if (ctx.has(L"answers")) answers = ctx.string(L"answers");
                     if (!answers && ctx.calledInteractively) {
                         ed_.currentBuffer().undoBoundary();
                         queryReplace.start(ctx.string(L"from"), ctx.string(L"to"), re, true);
                         return Value::integer(queryReplace.lastCount());
                     }
                     ed_.currentBuffer().undoBoundary();
                     long long n = queryReplace.run(ctx.string(L"from"), ctx.string(L"to"), re, answers);
                     return Value::integer(n);
                 });
             },
             // nem.mac QueryReplace.swift の interactive: 「Query replace: 」で探す語（空ならやめる）→「Query replace <from> with: 」で置き換える語。
             //   読み取り専用は尋ねる前に拒む。置き換える語は空でもよい（一致を消す）。
             [E, re](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
                 if (args.get(L"from") && args.get(L"to")) { proceed(args); return; }
                 if (!E->askString) throw NemError(L"引数 from が要ります（対話では集められません）");
                 Buffer& b = E->currentBuffer();
                 if (b.readOnly() || E->modes.isReadOnly(E->currentBufferId()))
                     throw NemError(L"Buffer is read-only: " + b.name());
                 const std::wstring label = re ? L"Query replace regexp" : L"Query replace";
                 const std::wstring history = re ? L"replace-regexp" : L"replace";
                 // 履歴 replace・replace-regexp へは尋ねる口が足す
                 E->askString(label + L": ", history, [E, args, proceed, label, history](const std::wstring& from) mutable {
                     if (from.empty()) return;
                     args.set(L"from", Value::string(from));
                     E->askString(label + L" " + from + L" with: ", history, [E, args, proceed, history](const std::wstring& to) mutable {
                         args.set(L"to", Value::string(to));
                         proceed(args);
                     }, AskOptions{});
                 }, AskOptions{});
             }});
    }

    // ---- キーボードマクロ（features.md §5・commands.md §9）----
    add({L"start-kbd-macro", L"キーボードマクロの記録を始める（C-x (。append が真なら直前のマクロに足す・C-u C-x (）",
         {Param::optional(L"append", L"boolean", L"直前のマクロの後ろに足す", Value::boolean(false))},
         L"null", false, true, L"write",
         [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 macros.startKbdMacro(ctx.boolean(L"append", false));
                 return Value::null();
             });
         },
         // nem.mac Macros.swift の interactive: 前置引数（C-u）があれば append を真にする
         [](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
             if (prefix) args.set(L"append", Value::boolean(true));
             proceed(args);
         }});
    add({L"end-kbd-macro", L"キーボードマクロの記録を終える（C-x )）", {}, L"integer", false, false, L"write",
         [this](const CallContext&) -> Value {
             return guarded([&]() -> Value { return Value::integer(macros.endKbdMacro()); });
         }});
    add({L"call-last-kbd-macro", L"最後に記録したマクロを count 回流す（C-x e。続けて e で繰り返す。C-u 0 で誤りが出るまで）",
         {Param::count()}, L"null", false, false, L"write",
         [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 macros.callLastKbdMacro(ctx.integer(L"count", 1));
                 // 「e で繰り返す」待ちは対話（キー・M-x）で呼んだときだけ（nem.mac Macros.swift）。外の口・JS・call は次の e を奪わない
                 if (ctx.calledInteractively) {
                     macroRepeatArmed_ = true;
                     ed_.echo(L"(Type e to repeat macro)");
                 }
                 return Value::null();
             });
         }});
    add({L"kmacro-start-or-end", L"記録していなければ始め、記録中なら終える（F3・F4 の口）", {}, L"null", false, false, L"write",
         [this](const CallContext&) -> Value {
             return guarded([&]() -> Value {
                 macros.kmacroStartOrEnd();
                 return Value::null();
             });
         }});
    add({L"kmacro-end-or-call-macro", L"記録中なら終え、そうでなければ最後のマクロを流す（F4）", {Param::count()}, L"null", false, false,
         L"write", [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 macros.kmacroEndOrCallMacro(ctx.integer(L"count", 1));
                 return Value::null();
             });
         }});
    // 引数無しの対話: nem.mac Macros.swift は ask("name", "Name for last kbd macro: ")（補完なし・履歴は既定の minibuffer）。
    add({L"name-last-kbd-macro", L"最後のマクロに名前を付けてコマンドにする（M-x で呼べ、AI のツールにもなる）",
         {Param::requiredString(L"name", L"コマンド名")}, L"null", false, true, L"write",
         [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 macros.nameLastKbdMacro(ctx.string(L"name"));
                 return Value::null();
             });
         },
         askOne(L"name", [] { return std::wstring(L"Name for last kbd macro: "); }, L"minibuffer")});
    add({L"kbd-macro-contents", L"最後のマクロ（または name のマクロ）の中身を返す。AI のツールコールと同じ形",
         {Param::optional(L"name", L"string", L"名前を付けたマクロ（省略で最後のマクロ）")}, L"array", false, false, L"read",
         [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 std::optional<std::wstring> name;
                 if (ctx.has(L"name")) name = ctx.string(L"name");
                 return macroToValue(macros.kbdMacroContents(name));
             });
         }});
    add({L"list-kbd-macros", L"名前を付けたマクロの一覧を返す（*Help* にも出す）", {}, L"object", false, false, L"write",
         [this](const CallContext&) -> Value {
             return guarded([&]() -> Value {
                 Value out = Value::obj();
                 for (const auto& [name, m] : macros.listKbdMacros()) out.object[name] = macroToValue(m);
                 if (ed_.host.showSpecialBuffer) ed_.host.showSpecialBuffer(L"*Help*", macros.describeNamedMacros(), L"special-mode");
                 return out;
             });
         }});
    // 引数無しの対話: nem.mac Persist.swift は readString("Delete kbd macro: ", completion: .list(namedMacros.keys, requireMatch: true))（履歴は既定の minibuffer）。
    add({L"delete-kbd-macro", L"名前を付けたマクロを消す（保存からも）", {Param::requiredString(L"name", L"マクロの名前")},
         L"null", false, true, L"write", [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 macros.deleteKbdMacro(ctx.string(L"name"));
                 return Value::null();
             });
         },
         askOne(L"name", [] { return std::wstring(L"Delete kbd macro: "); }, L"minibuffer", [this] {
             AskOptions o;
             for (const auto& kv : macros.listKbdMacros()) o.candidates.push_back(kv.first);
             o.requireMatch = true;
             return o;
         })});
    add({L"describe-kbd-macro", L"最後のマクロの中身を *Help* に出す（コマンドと引数の列）", {}, L"null", false, false, L"write",
         [this](const CallContext&) -> Value {
             return guarded([&]() -> Value {
                 std::wstring t = macros.describeKbdMacro();
                 if (ed_.host.showSpecialBuffer) ed_.host.showSpecialBuffer(L"*Help*", t, L"special-mode");
                 return Value::null();
             });
         }});

    // ---- レジスタ（features.md §6）----
    // 引数無しの対話: nem.mac EditingExtras.swift は readChar("Copy to register: ") など（1 文字を読む。補完なし・履歴に足さない）。
    //   中核の口は Editor::readChar（NemWin が差し込む。1 文字で即確定）。未差し込み（台本・selftest）なら askString に落とし、
    //   問いの文言だけ揃えて補完なし・履歴なし（空）で尋ねる。
    auto askRegister = [E](const wchar_t* prompt) {
        return [E, prompt](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            if (const Value* v = args.get(L"register"); v && v->isString() && !v->s.empty()) { proceed(args); return; }
            auto done = [args, proceed](const std::wstring& input) mutable {
                args.set(L"register", Value::string(input));
                proceed(args);
            };
            if (E->readChar) {
                // 1 打を読む口。1 文字でないキー（C-a・RET など）は言って止める（nem.mac の feedCharReader）。
                E->readChar(prompt, [E, done](const std::wstring& key) mutable {
                    if (!registers::Registers::isSingleChar(key)) { E->echo(L"レジスタには 1 文字を使います: " + key); return; }
                    E->echo(L"");
                    done(key);
                });
                return;
            }
            if (!E->askString) throw NemError(L"引数 register が要ります（対話では集められません）");
            E->askString(prompt, L"", std::move(done), AskOptions{});
        };
    };
    add({L"copy-to-register", L"領域をレジスタに写す（C-x r s）", {Param::requiredString(L"register", regDoc)}, L"null", true, true,
         L"write", [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 registers.copyToRegister(ctx.string(L"register"));
                 return Value::null();
             });
         },
         askRegister(L"Copy to register: ")});
    add({L"insert-register", L"レジスタの文字列をポイントに入れる（C-x r i）", {Param::requiredString(L"register", regDoc)}, L"null",
         true, true, L"write", [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 registers.insertRegister(ctx.string(L"register"));
                 return Value::null();
             });
         },
         askRegister(L"Insert register: ")});
    add({L"point-to-register", L"ポイントの位置をレジスタに覚える（C-x r SPC）", {Param::requiredString(L"register", regDoc)}, L"null",
         true, true, L"write", [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 registers.pointToRegister(ctx.string(L"register"));
                 return Value::null();
             });
         },
         askRegister(L"Point to register: ")});
    add({L"jump-to-register", L"レジスタに覚えた位置へ飛ぶ（C-x r j）", {Param::requiredString(L"register", regDoc)}, L"null", true,
         true, L"write", [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 registers.jumpToRegister(ctx.string(L"register"));
                 return Value::null();
             });
         },
         askRegister(L"Jump to register: ")});
    ed_.registry.setModifying(L"insert-register", true);

    // ---- ミニバッファの履歴（features.md §7）----
    add({L"minibuffer-history", L"ミニバッファの履歴を返す（name: command・file・buffer・minibuffer など）",
         {Param::optional(L"name", L"string", L"履歴の名前", Value::string(L"minibuffer"))}, L"array", false, false, L"read",
         [this](const CallContext& ctx) -> Value {
             Value out = Value::array();
             for (const auto& s : history.history(ctx.string(L"name", L"minibuffer"))) out.list.push_back(Value::string(s));
             return out;
         }});
    // 引数無しの対話: nem.mac MinibufferHistory.swift は readString("Clear history (空で全部): ", completion: .list(履歴の名前の一覧))
    //   〈requireMatch なし・履歴は既定の minibuffer〉。空の入力なら name を置かず全部消す。
    add({L"clear-minibuffer-history", L"ミニバッファの履歴を消す（name を省くと全部。保存した履歴からも）",
         {Param::optional(L"name", L"string", L"履歴の名前（command・file・buffer・shell-command・grep・ai など）")}, L"null", false,
         true, L"write", [this](const CallContext& ctx) -> Value {
             return guarded([&]() -> Value {
                 std::optional<std::wstring> name;
                 if (ctx.has(L"name")) name = ctx.string(L"name");
                 history.clear(name);
                 return Value::null();
             });
         },
         askOne(L"name", [] { return std::wstring(L"Clear history (空で全部): "); }, L"minibuffer", [this] {
             AskOptions o;
             for (const auto& kv : history.all()) o.candidates.push_back(kv.first);
             return o;
         }, true)});
    add({L"previous-history-element", L"ミニバッファに履歴の一つ前の入力を出す（M-p・↑）", {}, L"null", false, false, L"write",
         [this](const CallContext&) -> Value {
             return guarded([&]() -> Value {
                 history.move(-1);
                 return Value::null();
             });
         }});
    add({L"next-history-element", L"ミニバッファに履歴の一つ後の入力を出す（M-n・↓）", {}, L"null", false, false, L"write",
         [this](const CallContext&) -> Value {
             return guarded([&]() -> Value {
                 history.move(1);
                 return Value::null();
             });
         }});
}

} // namespace nem
