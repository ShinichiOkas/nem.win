// NemScript: nem.* の受け皿（js-api.md §3）。Bindings.h の説明を参照。
//   JS → ホストの invoke(kind, a, b): a は引数の JSON 配列（Bootstrap.js.h の nem.* が JSON.stringify して渡す）。
//   戻りは {"ok": <値>} か {"error": "<文言>"}（Bindings.h の先頭）。
#include "NemScript/Bindings.h"

#include "NemCore/Buffer.h"
#include "NemCore/Faces.h"
#include "NemCore/FileIO.h"
#include "NemCore/Hooks.h"
#include "NemCore/Keymap.h"
#include "NemCore/Macros.h"
#include "NemCore/Modes.h"
#include "NemCore/Options.h"
#include "NemCore/SearchMacroCommands.h"

#include <algorithm>
#include <set>

namespace nem {

namespace {

// ---- JSON の戻り ----
std::wstring okJson(const Value& v) { return L"{\"ok\":" + v.jsonString() + L"}"; }
std::wstring okNull() { return L"{\"ok\":null}"; }
std::wstring errJson(const std::wstring& m) { return L"{\"error\":" + ScriptHost::jsonQuote(m) + L"}"; }

// ---- 引数 ----
std::vector<Value> argList(const std::wstring& a) {
    try {
        Value v = Value::parseJson(a);
        if (v.isList()) return v.list;
        return {v};
    } catch (const NemError&) {
        return {Value::string(a)}; // 古い口（生の文字列）の保険
    }
}
const Value& at(const std::vector<Value>& v, size_t i) {
    static const Value nul;
    return i < v.size() ? v[i] : nul;
}
std::wstring str(const std::vector<Value>& v, size_t i) {
    const Value& x = at(v, i);
    return x.isString() ? x.s : std::wstring();
}
long long num(const std::vector<Value>& v, size_t i) {
    const Value& x = at(v, i);
    return x.isInt() ? x.i : 0;
}

std::wstring strOf(const Value* v, const std::wstring& dflt = L"") { return v && v->isString() ? v->s : dflt; }
bool isFnMarker(const Value* v) { return v && v->isObject() && v->get(L"$fn") != nullptr; }

std::wstring regexEscape(const std::wstring& s) {
    std::wstring o;
    for (wchar_t c : s) {
        if (std::wstring(L"\\^$.|?*+()[]{}").find(c) != std::wstring::npos) o.push_back(L'\\');
        o.push_back(c);
    }
    return o;
}

bool validUtf8(const std::string& s) {
    size_t i = 0, n = s.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (len == 0 || i + len > n) return false;
        for (size_t k = 1; k < len; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += len;
    }
    return true;
}

std::wstring quote(const std::wstring& s) { return ScriptHost::jsonQuote(s); }

} // namespace

// ---------------------------------------------------------------- 構築

Bindings::Bindings(Editor& editor, ScriptHost& host) : editor_(editor), host_(host) {
    installHandlers();
    host_.invokeDelegate = [this](const std::wstring& kind, const std::wstring& a, const std::wstring& b)
        -> std::optional<std::wstring> { return invoke(kind, a, b); };
    editor_.highlighter.setSyntaxResolver([this](const std::wstring& mode) { return syntaxFor(mode); });
    // indent/electric/preview を中核の口へ（ModeRegistry の解決子。TAB・RET・electric・preview-buffer のときだけ呼ばれる。AD-5）
    editor_.modes.setIndentResolver([this](const std::wstring& mode, long long line) { return indentColumn(mode, line); });
    editor_.modes.setElectricResolver([this](const std::wstring& mode) { return electricChars(mode); });
    editor_.modes.setPreviewResolver([this](const std::wstring& mode, const std::wstring& text, const std::wstring& dir) {
        return preview(mode, text, dir);
    });
    registerEvalExpression();
    registerLoadFile();
}

Bindings::~Bindings() {
    host_.invokeDelegate = nullptr;
    editor_.highlighter.setSyntaxResolver(nullptr);
    editor_.modes.setIndentResolver(nullptr);
    editor_.modes.setElectricResolver(nullptr);
    editor_.modes.setPreviewResolver(nullptr);
}

std::wstring Bindings::invoke(const std::wstring& kind, const std::wstring& a, const std::wstring& b) {
    auto it = handlers_.find(kind);
    if (it == handlers_.end()) return errJson(L"不明な口: " + kind);
    try {
        return it->second(a, b);
    } catch (const NemError& e) {
        return errJson(e.message);
    } catch (const std::exception& e) {
        return errJson(L"JS error: " + utf8ToWide(e.what()));
    }
}

// ---------------------------------------------------------------- JS への呼び戻し

std::wstring Bindings::callBack(const std::wstring& kind, const std::wstring& id, const std::wstring& argJson) {
    return host_.eval(L"__nemCall(" + quote(kind) + L"," + quote(id) + L"," + (argJson.empty() ? L"null" : argJson) + L")");
}

Value Bindings::unwrap(const std::wstring& resultJson, const std::wstring& errorPrefix) {
    Value v;
    try { v = Value::parseJson(resultJson); } catch (const NemError&) { return Value::null(); }
    if (v.isString()) throw NemError(errorPrefix + v.s);   // eval 自体の失敗（"JS error: …"）
    if (v.isObject()) {
        if (const Value* e = v.get(L"error")) throw NemError(errorPrefix + (e->isString() ? e->s : e->jsonString()));
        if (const Value* o = v.get(L"ok")) return *o;
    }
    return Value::null();
}

void Bindings::clearAllTimers() {
    host_.eval(L"typeof __nemClearTimers==='function'&&__nemClearTimers()");
}

// ---------------------------------------------------------------- パス

std::wstring Bindings::resolvePath(const std::wstring& path) const {
    std::wstring p = expandTilde(path);
    std::replace(p.begin(), p.end(), L'/', L'\\');
    std::wstring base;
    if (editor_.host.currentDirectory) base = editor_.host.currentDirectory();
    if (base.empty()) base = const_cast<Editor&>(editor_).currentBuffer().defaultDirectory();
    return absolutePath(p, base);
}

// ---------------------------------------------------------------- 宣言（キー・色付けの検査）

std::vector<std::pair<std::wstring, std::wstring>> Bindings::parseModeKeys(const std::wstring& mode, const Value* keys) {
    std::vector<std::pair<std::wstring, std::wstring>> out;
    if (!keys || keys->isNull()) return out;
    if (!keys->isObject()) throw NemError(mode + L": keys はオブジェクト（キー → コマンド名）");
    for (const auto& [k, v] : keys->object) {          // std::map なので鍵の順
        if (!v.isString()) throw NemError(mode + L": keys の値はコマンド名（文字列）: " + k + L" = " + v.jsonString());
        out.emplace_back(k, v.s);
    }
    return out;
}

void Bindings::checkKeywords(const std::wstring& mode, const Value* syntax) {
    if (!syntax || !syntax->isObject()) return;
    const Value* kw = syntax->get(L"keywords");
    if (!kw || !kw->isObject()) return;
    for (const auto& [face, words] : kw->object) {
        if (!words.isList()) throw NemError(mode + L": keywords の値は語（文字列）の配列: " + face);
        for (const Value& w : words.list)
            if (!w.isString()) throw NemError(mode + L": keywords の語は文字列: " + face + L" の " + w.jsonString());
    }
}

// ---------------------------------------------------------------- モードの付属

const SyntaxRules* Bindings::syntaxFor(const std::wstring& mode) const {
    auto chain = editor_.modes.chain(mode);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        auto e = modeExtras_.find(*it);
        if (e != modeExtras_.end() && e->second.rules) return e->second.rules.get();
    }
    return nullptr;
}

std::optional<long long> Bindings::indentColumn(const std::wstring& mode, long long line) {
    auto chain = editor_.modes.chain(mode);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        auto e = modeExtras_.find(*it);
        if (e == modeExtras_.end() || !e->second.hasIndent) continue;
        Value v = unwrap(callBack(L"indent", *it, std::to_wstring(line)), L"indent: ");
        if (v.isInt()) return v.i;
        return std::nullopt;
    }
    return std::nullopt;
}

std::wstring Bindings::electricChars(const std::wstring& mode) const {
    auto chain = editor_.modes.chain(mode);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        auto e = modeExtras_.find(*it);
        if (e != modeExtras_.end() && !e->second.electric.empty()) return e->second.electric;
    }
    return L"";
}

std::optional<Bindings::ModeDeclInfo> Bindings::modeDeclInfo(const std::wstring& mode) const {
    auto e = modeExtras_.find(mode);
    if (e == modeExtras_.end()) return std::nullopt;
    ModeDeclInfo info;
    info.hasIndent = e->second.hasIndent;
    info.hasPreview = e->second.hasPreview;
    info.hasSyntax = static_cast<bool>(e->second.rules);
    info.electric = e->second.electric;
    return info;
}

std::optional<std::wstring> Bindings::preview(const std::wstring& mode, const std::wstring& text, const std::wstring& directory) {
    auto chain = editor_.modes.chain(mode);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        auto e = modeExtras_.find(*it);
        if (e == modeExtras_.end() || !e->second.hasPreview) continue;
        Value v = unwrap(callBack(L"preview", *it, L"[" + quote(text) + L"," + quote(directory) + L"]"), L"");
        if (!v.isString()) throw NemError(*it + L": preview は文字列（HTML）を返す");
        return v.s;
    }
    return std::nullopt;
}

// ---------------------------------------------------------------- defineCommand

std::wstring Bindings::defineCommand(const Value& spec) {
    std::wstring name = strOf(spec.get(L"name"));
    std::wstring doc = strOf(spec.get(L"doc"), L"JavaScript で定義");
    Command c;
    c.name = name;
    c.doc = doc;
    c.params = {Param::optional(L"args", L"object", L"コマンドに渡す引数（JS の関数の第 1 引数）", Value::null())};
    c.returnType = L"any";
    c.implemented = true;
    c.recordable = true;
    c.remote = L"write";
    c.body = [this, name](const CallContext& ctx) -> Value {
        const Value* a = ctx.arg(L"args");
        std::wstring argJson = (a && a->isObject()) ? a->jsonString() : L"{}";
        return unwrap(callBack(L"command", name, argJson), L"");
    };
    editor_.registry.define(std::move(c));
    // W-21: JS が定義した名前は macros.json の同名を負かす（読んだ側が使う。結果は使わない）
    if (editor_.extras) editor_.extras->macros.jsCommandDefined(name);
    return okNull();
}

// ---------------------------------------------------------------- defineOption

std::wstring Bindings::defineOption(const Value& spec) {
    std::wstring name = strOf(spec.get(L"name"));
    if (name.empty()) throw NemError(L"defineOption: name が要ります");
    OptionDecl d;
    d.name = name;
    const Value* def = spec.get(L"default");
    d.def = def ? *def : Value::null();
    const Value* type = spec.get(L"type");
    if (type && type->isString()) {
        static const std::set<std::wstring> kTypes = {L"integer", L"string", L"boolean", L"array", L"object", L"any"};
        if (!kTypes.count(type->s)) throw NemError(L"defineOption: type は integer・string・boolean・array・object・any のどれか: " + type->s);
        d.type = type->s;
    } else if (type && !type->isNull()) {
        throw NemError(L"defineOption: type は integer・string・boolean・array・object・any のどれか: " + type->jsonString());
    } else {
        switch (d.def.kind) {
        case Value::Kind::Int: d.type = L"integer"; break;
        case Value::Kind::Bool: d.type = L"boolean"; break;
        case Value::Kind::String: d.type = L"string"; break;
        case Value::Kind::List: d.type = L"array"; break;
        case Value::Kind::Object: d.type = L"object"; break;
        default: d.type = L"any"; break;
        }
    }
    d.doc = strOf(spec.get(L"doc"));
    d.scope = strOf(spec.get(L"scope")) == L"buffer" ? OptionScope::Buffer : OptionScope::Global;
    d.group = strOf(spec.get(L"group"), L"user");
    editor_.options.define(std::move(d));   // 既定値が型に合わなければ NemError
    return okNull();
}

// ---------------------------------------------------------------- defineMajorMode / defineMinorMode

std::wstring Bindings::defineMajorMode(const Value& spec) {
    std::wstring name = strOf(spec.get(L"name"));
    if (name.empty()) throw NemError(L"defineMajorMode: name が要ります");

    MajorModeDecl d;
    d.name = name;
    d.lighter = strOf(spec.get(L"lighter"), name);
    d.parent = strOf(spec.get(L"parent"));
    d.doc = strOf(spec.get(L"doc"));
    if (const Value* ext = spec.get(L"extensions"); ext && ext->isList()) {
        for (const Value& e : ext->list) {
            if (!e.isString()) continue;
            std::wstring x = e.s;
            if (!x.empty() && x.front() == L'.') x.erase(0, 1);
            d.filePatterns.push_back(L"\\." + regexEscape(x) + L"$");
        }
    }
    if (const Value* fp = spec.get(L"filePatterns"); fp && fp->isList())
        for (const Value& e : fp->list) if (e.isString()) d.filePatterns.push_back(e.s);
    if (const Value* o = spec.get(L"options"); o && o->isObject())
        for (const auto& [k, v] : o->object)
            if (editor_.options.find(k)) d.optionDefaults[k] = v;     // 宣言の無い名前は無視する
    d.keys = parseModeKeys(name, spec.get(L"keys"));

    const Value* syntax = spec.get(L"syntax");
    checkKeywords(name, syntax);
    std::unique_ptr<SyntaxRules> rules;
    if (syntax && syntax->isObject()) {
        try { rules = std::make_unique<SyntaxRules>(SyntaxRules::fromValue(*syntax)); }
        catch (const NemError& e) { throw NemError(name + L": " + e.message); }   // モードは登録しない
    }
    const Value* preview = spec.get(L"preview");
    if (preview && !preview->isNull() && !isFnMarker(preview)) throw NemError(name + L": preview は文字列（HTML）を返す");

    editor_.modes.defineMajorMode(std::move(d));   // 親が無ければ「<name>: 親のモードがありません: <親>」

    ModeExtras& x = modeExtras_[name];
    if (x.rules) retiredRules_.push_back(std::move(x.rules));    // BufferHighlight が指しているかもしれないので捨てない
    x.rules = std::move(rules);
    x.hasIndent = isFnMarker(spec.get(L"indent"));
    x.hasPreview = isFnMarker(preview);
    x.electric = strOf(spec.get(L"electric"));
    editor_.highlighter.invalidateAll();
    return okNull();
}

std::wstring Bindings::defineMinorMode(const Value& spec) {
    std::wstring name = strOf(spec.get(L"name"));
    if (name.empty()) throw NemError(L"defineMinorMode: name が要ります");
    MinorModeDecl d;
    d.name = name;
    d.lighter = strOf(spec.get(L"lighter"));
    d.doc = strOf(spec.get(L"doc"));
    if (const Value* g = spec.get(L"global"); g && g->isBool()) d.global = g->b;
    d.keys = parseModeKeys(name, spec.get(L"keys"));
    if (isFnMarker(spec.get(L"toggled"))) {
        d.toggled = [this, name](BufferId, bool on) -> std::optional<std::wstring> {
            Value v = unwrap(callBack(L"toggled", name, on ? L"true" : L"false"), name + L": ");
            if (v.isString()) return v.s;
            return std::nullopt;
        };
    }
    editor_.modes.defineMinorMode(std::move(d));
    return okNull();
}

// ---------------------------------------------------------------- defineProjectType / defineAIPreset

std::wstring Bindings::defineProjectType(const Value& spec) {
    std::wstring name = strOf(spec.get(L"name"));
    const Value* mk = spec.get(L"markers");
    if (name.empty() || !mk || !mk->isList() || mk->list.empty())
        throw NemError(L"defineProjectType: name と markers が要ります");
    std::vector<std::wstring> markers;
    for (const Value& m : mk->list) if (m.isString()) markers.push_back(m.s);
    if (markers.empty()) throw NemError(L"defineProjectType: name と markers が要ります");
    const Value* cmd = spec.get(L"command");
    if (!editor_.compile) throw NemError(L"defineProjectType: compile が使えません");
    if (cmd && cmd->isString()) {
        editor_.compile->defineProjectType(name, markers, cmd->s);
    } else if (isFnMarker(cmd)) {
        editor_.compile->defineProjectType(name, markers, [this, name](const std::wstring& root) -> std::optional<std::wstring> {
            try {
                Value v = unwrap(callBack(L"projectCommand", name, quote(root)), L"");
                if (v.isString()) return v.s;
            } catch (const NemError&) {}   // 誤りは「この型ではない」
            return std::nullopt;
        });
    } else {
        throw NemError(L"defineProjectType: command は文字列か関数");
    }
    projectTypes_[name] = spec;
    return okNull();
}

std::wstring Bindings::defineAIPreset(const Value& spec) {
    std::wstring name = strOf(spec.get(L"name"));
    const Value* tools = spec.get(L"tools");
    if (name.empty() || !tools || !tools->isList()) throw NemError(L"defineAIPreset: name と tools が要ります");
    const Value* sys = spec.get(L"system");
    if (sys && sys->isString()) {
        presets_.define(spec);
    } else if (isFnMarker(sys)) {
        Value s = spec;
        s.object.erase(L"system");
        presets_.define(s, [this, name](const AIPresetContext& ctx) -> std::optional<std::wstring> {
            Value c = Value::obj({{L"cwd", Value::string(ctx.cwd)}, {L"buffer", Value::string(ctx.buffer)}});
            Value v = unwrap(callBack(L"system", name, c.jsonString()), L"");
            if (v.isString()) return v.s;
            return std::nullopt;
        });
    } else {
        throw NemError(L"defineAIPreset: system は文字列か関数");
    }
    return okNull();
}

std::function<std::optional<Bindings::PresetForAssist>(const std::wstring&)> Bindings::presetFinder() {
    return [this](const std::wstring& name) -> std::optional<PresetForAssist> {
        const AIPreset* p = presets_.find(name);
        if (!p) return std::nullopt;
        PresetForAssist r;
        r.name = p->name;
        r.doc = p->doc;
        r.tools = p->tools;
        AIPreset copy = *p;
        r.system = [copy](const std::wstring& cwd, const std::wstring& buffer) {
            return copy.resolveSystem(AIPresetContext{cwd, buffer});
        };
        return r;
    };
}

std::function<std::vector<std::wstring>()> Bindings::presetNames() {
    return [this] { return presets_.names(); };
}

// ---------------------------------------------------------------- eval-expression・load-file

void Bindings::registerEvalExpression() {
    Command c;
    c.name = L"eval-expression";
    c.doc = L"JavaScript の式を評価して結果をエコーに出す（M-:）。戻り値は結果の文字列。JS の誤りは戻り値の「JS error: …」";
    c.params = {Param::requiredString(L"code", L"評価する JavaScript の式")};
    c.returnType = L"string";
    c.returns = L"評価結果の文字列（誤りは JS error: …）";
    c.implemented = true;
    c.recordable = true;
    c.interactive = true;
    c.remote = L"write";
    c.collect = [this](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
        if (const Value* v = args.get(L"code"); v && v->isString()) { proceed(args); return; }
        if (!editor_.askString) throw NemError(L"eval-expression: 引数 code が要ります（対話では集められません）");
        auto done = proceed;
        // nem.mac Builtins.swift: ask("code", { _ in "Eval (JS): " })〈completion・history 無し → 履歴は既定の "minibuffer"〉
        editor_.askString(L"Eval (JS): ", L"minibuffer", [args, done](const std::wstring& text) mutable {
            args.set(L"code", Value::string(text));
            done(args);
        });
    };
    c.body = [this](const CallContext& ctx) -> Value {
        std::wstring r = host_.evalDisplay(ctx.string(L"code"));
        if (ctx.calledInteractively) editor_.echo(r);
        return Value::string(r);
    };
    editor_.registry.define(std::move(c));
}

void Bindings::registerLoadFile() {
    if (editor_.registry.find(L"load-file")) return;   // コアに本実装があればそちらを使う
    Command c;
    c.name = L"load-file";
    c.doc = L"JavaScript のファイルを読み込んで評価する。読む前に JS のタイマーを全部消す。戻り値は ok";
    c.params = {Param::requiredString(L"path", L"JavaScript のファイルのパス（~ 可）")};
    c.returnType = L"string";
    c.returns = L"ok";
    c.implemented = true;
    c.recordable = true;
    c.remote = L"write";
    c.interactive = true;
    // 引数無しの対話: nem.mac CommandSystem.swift は readString("Load file: ", initial: <~ 表記の defaultDirectory>/, completion: .files(relativeTo: defaultDirectory))
    //   〈履歴 "file"〉。ファイル名の補完候補（ディレクトリの中身）は NemWin 側が差し込む仕事なので、ここは問い・initial・履歴名だけ渡す。
    c.collect = [this](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
        if (const Value* v = args.get(L"path"); v && v->isString() && !v->s.empty()) { proceed(args); return; }
        if (!editor_.askString) throw NemError(L"load-file: 引数 path が要ります（対話では集められません）");
        AskOptions opts;
        std::wstring dir = editor_.currentBuffer().defaultDirectory();
        if (!dir.empty()) opts.initial = displayPath(dir) + L"/";
        editor_.askString(L"Load file: ", L"file", [args, proceed](const std::wstring& input) mutable {
            args.set(L"path", Value::string(input));
            proceed(args);
        }, opts);
    };
    c.body = [this](const CallContext& ctx) -> Value {
        std::wstring given = ctx.string(L"path");
        std::wstring abs = resolvePath(given);
        std::optional<std::vector<unsigned char>> bytes;
        try { bytes = readFileBytes(abs); } catch (const NemError&) {}
        if (!bytes) throw NemError(L"ファイルがありません: " + given);
        std::string u8(bytes->begin(), bytes->end());
        std::wstring code = utf8ToWide(u8);
        clearAllTimers();
        unwrap(host_.eval(L"__nemLoad(" + quote(code) + L")"), L"");   // {"error": "JS error（N 行目）: …"} は NemError
        editor_.echo(L"Loaded " + displayPath(abs));
        return Value::string(L"ok");
    };
    editor_.registry.define(std::move(c));
}

// ---------------------------------------------------------------- 振り分け表

void Bindings::installHandlers() {
    auto& H = handlers_;

    // ---- 1 バッファ・位置 ----
    H[L"message"] = [this](const std::wstring& a, const std::wstring&) {
        editor_.echo(str(argList(a), 0));
        return okNull();
    };
    H[L"insert"] = [this](const std::wstring& a, const std::wstring&) {
        try { editor_.insertText(str(argList(a), 0)); }
        catch (const NemError& e) { editor_.echo(e.message); }   // 読み取り専用は「Buffer is read-only: <名前>」をエコーに（例外にしない）
        return okNull();
    };
    H[L"point"] = [this](const std::wstring&, const std::wstring&) {
        return okJson(Value::integer(editor_.currentBuffer().point()));
    };
    H[L"gotoChar"] = [this](const std::wstring& a, const std::wstring&) {
        editor_.currentBuffer().setPoint(num(argList(a), 0));   // 範囲の外は黙って寄せる（setPoint が丸める）
        editor_.syncPointToWindow();
        return okNull();
    };
    H[L"bufferString"] = [this](const std::wstring&, const std::wstring&) {
        return okJson(Value::string(editor_.currentBuffer().text()));
    };
    H[L"bufferName"] = [this](const std::wstring&, const std::wstring&) {
        return okJson(Value::string(editor_.currentBuffer().name()));
    };
    H[L"lineCount"] = [this](const std::wstring&, const std::wstring&) {
        return okJson(Value::integer(editor_.currentBuffer().lineCount()));
    };
    H[L"currentLine"] = [this](const std::wstring&, const std::wstring&) {
        Buffer& b = editor_.currentBuffer();
        return okJson(Value::integer(b.lineOf(b.point()) - 1));   // 0 始まり
    };
    H[L"lineText"] = [this](const std::wstring& a, const std::wstring&) {
        Buffer& b = editor_.currentBuffer();
        long long n = std::clamp(num(argList(a), 0), 0LL, b.lineCount() - 1);
        long long s = b.lineStartOfLine(n + 1);
        return okJson(Value::string(b.substring(s, b.lineEnd(s))));
    };
    H[L"lineStart"] = [this](const std::wstring& a, const std::wstring&) {
        Buffer& b = editor_.currentBuffer();
        long long n = std::clamp(num(argList(a), 0), 0LL, b.lineCount() - 1);
        return okJson(Value::integer(b.lineStartOfLine(n + 1)));
    };
    H[L"charCount"] = [](const std::wstring& a, const std::wstring&) {
        return okJson(Value::integer(static_cast<long long>(graphemeCount(str(argList(a), 0)))));
    };
    H[L"setBufferText"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        Buffer& b = editor_.getOrCreateBuffer(str(v, 0));
        bool ro = b.readOnly();
        b.setReadOnly(false);
        b.setText(str(v, 1));        // 取り消しの記録は捨てる（W-20 未決）。modified も下りる
        b.setModified(false);
        b.setReadOnly(ro);
        if (&b == &editor_.currentBuffer()) editor_.syncPointToWindow();
        return okNull();
    };
    H[L"findFile"] = [this](const std::wstring& a, const std::wstring&) {
        try { editor_.registry.call(L"find-file", Value::obj({{L"path", Value::string(str(argList(a), 0))}})); }
        catch (const NemError& e) { editor_.echo(e.message); }
        return okNull();
    };

    // ---- コマンド ----
    H[L"call"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        std::wstring name = str(v, 0);
        const Value& args = at(v, 1);
        if (const Command* c = editor_.registry.find(name); c && !c->implemented) throw NemError(L"未実装: " + name);
        Value r = editor_.registry.call(name, args.isObject() ? args : Value::obj());   // 引数の検査はコアの checkArguments
        return okJson(r);
    };
    H[L"commands"] = [this](const std::wstring&, const std::wstring&) {
        return okJson(editor_.registry.commandSchemas());
    };
    H[L"runCommand"] = [this](const std::wstring& a, const std::wstring&) {
        try { editor_.registry.run(str(argList(a), 0)); }
        catch (const NemError& e) { editor_.echo(e.message); }
        return okNull();
    };
    H[L"keys"] = [this](const std::wstring& a, const std::wstring&) {
        try { editor_.feedKeys(str(argList(a), 0)); }
        catch (const NemError& e) { editor_.echo(e.message); }
        return okNull();
    };
    H[L"bindKey"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        std::wstring seq = str(v, 0);
        if (seq.empty()) return okNull();
        try { editor_.keymaps.globalSetKey(seq, str(v, 1)); }
        catch (const NemError& e) { editor_.echo(e.message); }
        return okNull();
    };
    H[L"defineCommand"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        return defineCommand(Value::obj({{L"name", Value::string(str(v, 0))}, {L"doc", at(v, 1)}}));
    };

    // ---- 宣言 ----
    H[L"defineOption"] = [this](const std::wstring& a, const std::wstring&) { return defineOption(at(argList(a), 0)); };
    H[L"defineMajorMode"] = [this](const std::wstring& a, const std::wstring&) { return defineMajorMode(at(argList(a), 0)); };
    H[L"defineMinorMode"] = [this](const std::wstring& a, const std::wstring&) { return defineMinorMode(at(argList(a), 0)); };
    H[L"defineProjectType"] = [this](const std::wstring& a, const std::wstring&) { return defineProjectType(at(argList(a), 0)); };
    H[L"defineAIPreset"] = [this](const std::wstring& a, const std::wstring&) { return defineAIPreset(at(argList(a), 0)); };

    // ---- 設定・見た目 ----
    H[L"setOption"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        const Value& lv = at(v, 2);
        bool local = lv.isBool() && lv.b;
        editor_.options.setOption(str(v, 0), at(v, 1), local, local ? editor_.currentBufferId() : nullptr);
        return okNull();
    };
    H[L"getOption"] = [this](const std::wstring& a, const std::wstring&) {
        return okJson(editor_.options.getOption(str(argList(a), 0), editor_.currentBufferId()));
    };
    H[L"setFace"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        editor_.faces.setFromValue(str(v, 0), at(v, 1));
        return okNull();
    };
    H[L"highlight"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        return okJson(Value::string(editor_.highlighter.highlightHTML(str(v, 0), str(v, 1))));
    };

    // ---- フック ----
    H[L"addHook"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        std::wstring hook = str(v, 0), id = str(v, 1), key = hook + L"\x01" + id;
        editor_.hooks.add(hook, id, [this, key](const std::wstring& bufferName) {
            unwrap(callBack(L"hook", key, quote(bufferName)), L"");   // 誤りはフックの登録簿が外してエコーに出す
        });
        return okNull();
    };
    H[L"removeHook"] = [this](const std::wstring& a, const std::wstring&) {
        auto v = argList(a);
        editor_.hooks.remove(str(v, 0), str(v, 1));
        return okNull();
    };

    // ---- ファイル ----
    H[L"fileExists"] = [this](const std::wstring& a, const std::wstring&) {
        return okJson(Value::boolean(fileExists(resolvePath(str(argList(a), 0)))));
    };
    H[L"readFile"] = [this](const std::wstring& a, const std::wstring&) {
        try {
            auto bytes = readFileBytes(resolvePath(str(argList(a), 0)));
            if (!bytes) return okNull();
            std::string u8(bytes->begin(), bytes->end());
            if (!validUtf8(u8)) return okNull();
            return okJson(Value::string(utf8ToWide(u8)));
        } catch (const NemError&) {
            return okNull();
        }
    };

    // ---- 描き直し（タイマーの呼び戻しの後に Bootstrap が呼ぶ）。エコー（JS のタイマーの誤り）もここ ----
    H[L"redraw"] = [this](const std::wstring&, const std::wstring&) {
        if (editor_.redisplay) editor_.redisplay();
        return okNull();
    };
}

} // namespace nem
