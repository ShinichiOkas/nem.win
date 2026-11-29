// NemCore: ヘルプ。features.md §15・commands.md §11.4/§11.5。
#include "NemCore/Help.h"

#include <algorithm>
#include <regex>

namespace nem {

namespace {

bool isUpper(wchar_t c) { return iswupper(c) != 0; }

} // namespace

// ---- 書式 ----

std::wstring defaultValueText(const Value& v) {
    if (v.isBool()) return v.b ? L"t" : L"nil";
    if (v.isInt()) return std::to_wstring(v.i);
    return v.jsonString(); // 文字列は "…"、配列・オブジェクトは詰めた JSON
}

Value toolSchema(const CommandDecl& d) {
    Value props = Value::obj();
    std::vector<Value> required;
    for (const auto& p : d.params) {
        Value prop = Value::obj();
        if (p.def && !p.def->isNull()) prop.set(L"default", *p.def);
        prop.set(L"description", Value::string(p.doc));
        // `any` と `a|b` の型は JSON Schema の type を付けない（§3.2）
        if (p.type != L"any" && p.type.find(L'|') == std::wstring::npos) prop.set(L"type", Value::string(p.type));
        props.set(p.name, prop);
        if (p.required()) required.push_back(Value::string(p.name));
    }
    Value schema = Value::obj();
    schema.set(L"properties", props);
    schema.set(L"required", Value::array(required)); // 常に付ける
    schema.set(L"type", Value::string(L"object"));
    Value tool = Value::obj();
    tool.set(L"description", Value::string(d.doc));
    tool.set(L"input_schema", schema);
    tool.set(L"name", Value::string(d.name));
    return tool; // std::map なので鍵の順（正規形）
}

std::wstring describeCommandText(const CommandDecl& d, const std::optional<std::wstring>& key) {
    std::wstring t = d.name;
    if (!d.implemented) t += L"（未実装）";
    t += L"\n\n" + d.doc + L"\n";
    if (key && !key->empty()) t += L"\nキー: " + *key + L"\n";
    if (!d.params.empty()) {
        t += L"\n引数:\n";
        for (const auto& p : d.params) {
            t += L"  " + p.name + L" (" + p.type;
            if (p.def) {
                t += L", 省略可";
                if (!p.def->isNull()) t += L" 既定 " + defaultValueText(*p.def);
            }
            t += L") — " + p.doc + L"\n";
        }
    }
    if (!d.returns.empty()) t += L"\n戻り値: " + d.returns + L"\n";
    t += L"\nマクロに記録: " + std::wstring(d.recordable ? L"する" : L"しない") + L"\n";
    t += L"\nツール定義:\n" + toolSchema(d).jsonString() + L"\n";
    return t;
}

bool regexHasUppercase(const std::wstring& p) {
    for (size_t i = 0; i < p.size(); ++i) {
        wchar_t c = p[i];
        if (c == L'\\' && i + 1 < p.size()) {
            wchar_t n = p[i + 1];
            if (n == L'Q') { // \Q…\E の中は字面
                size_t e = p.find(L"\\E", i + 2);
                size_t end = e == std::wstring::npos ? p.size() : e;
                for (size_t j = i + 2; j < end; ++j) if (isUpper(p[j])) return true;
                i = e == std::wstring::npos ? p.size() : e + 1;
                continue;
            }
            if ((n == L'p' || n == L'P' || n == L'N' || n == L'x') && i + 2 < p.size() && p[i + 2] == L'{') {
                size_t e = p.find(L'}', i + 3);
                i = e == std::wstring::npos ? p.size() : e;
                continue;
            }
            size_t skip = 1;
            if (n == L'x') skip = 3;       // \xhh
            else if (n == L'u') skip = 5;  // \uhhhh
            else if (n == L'U') skip = 9;  // \Uhhhhhhhh
            else if (n == L'c') skip = 2;  // \cX
            else if (n == L'p' || n == L'P') skip = 2; // \pL
            i += skip;
            continue;
        }
        if (isUpper(c)) return true;
    }
    return false;
}

// ---- HelpEngine ----

HelpEngine::HelpEngine(EditorHost& host, CustomizeEngine* customize) : host_(host), customize_(customize) {}

void HelpEngine::declareCommand(const CommandDecl& d) {
    for (auto& c : commands_) if (c.name == d.name) { c = d; return; }
    commands_.push_back(d);
}

const CommandDecl* HelpEngine::findCommand(const std::wstring& name) const {
    for (const auto& c : commands_) if (c.name == name) return &c;
    return nullptr;
}

void HelpEngine::importRegistry(const CommandRegistry& reg) {
    for (const auto& n : reg.names()) {
        if (findCommand(n)) continue;
        const Command* c = reg.find(n);
        CommandDecl d;
        d.name = n;
        d.doc = c ? c->doc : L"";
        d.implemented = c ? c->implemented : false;
        commands_.push_back(d);
    }
}

void HelpEngine::showHelp(const std::wstring& bufferName, const std::wstring& text) {
    if (host_.showSpecialBuffer) host_.showSpecialBuffer(bufferName, text, L"help-mode");
}

Value HelpEngine::describeCommand(const std::wstring& name, bool interactive) {
    const CommandDecl* d = findCommand(name);
    if (!d) throw NemError(name + L" は定義されていません");
    std::optional<std::wstring> key = keysFor ? keysFor(name) : std::nullopt;
    std::wstring text = describeCommandText(*d, key);
    if (interactive) showHelp(L"*Help*", text);
    return Value::string(text);
}

Value HelpEngine::describeKey(const std::wstring& keySequence, const std::optional<std::wstring>& command, bool briefly) {
    std::wstring e = command ? keySequence + L" runs the command " + *command : keySequence + L" is undefined";
    if (host_.echo) host_.echo(e);
    if (!briefly && command) {
        if (const CommandDecl* d = findCommand(*command)) showHelp(L"*Help*", describeCommandText(*d, keySequence));
    }
    return Value::null();
}

Value HelpEngine::describeOption(const std::wstring& name) {
    const OptionDecl* d = nullptr;
    if (customize_) for (const auto& o : customize_->options()) if (o.name == name) d = &o;
    if (!d) throw NemError(L"設定項目がありません: " + name);
    Value cur = customize_->optionValue(name);
    std::wstring t = name + L"  (" + d->type + L"・" + (d->scope == OptionScope::Buffer ? L"バッファごと" : L"全体") + L"・" + d->group + L")\n\n";
    t += L"値: " + customizeValueText(cur) + L"\n";
    t += L"既定値: " + customizeValueText(d->def) + L"\n\n";
    t += d->doc + L"\n\n";
    t += L"変え方: M-x set-option（C-u でこのバッファだけ）・M-x customize-option " + name + L"・~/.nem/init.js の nem.setOption\n";
    showHelp(L"*Help*", t);
    return Value::null();
}

Value HelpEngine::listCommands() {
    std::vector<std::wstring> names;
    for (const auto& c : commands_) if (c.implemented) names.push_back(c.name);
    std::sort(names.begin(), names.end());
    std::wstring t;
    std::vector<Value> arr;
    for (const auto& n : names) { t += n + L"\n"; arr.push_back(Value::string(n)); }
    showHelp(L"*Help*", t);
    return Value::array(arr);
}

Value HelpEngine::aproposCommand(const std::wstring& pattern) {
    // 正規表現は std::wregex（ECMAScript）。ICU と書き方が違う点は中核の RegexSearch（icu.dll）が揃ったら差し替える。
    std::wregex re;
    try {
        auto flags = std::regex_constants::ECMAScript;
        if (!regexHasUppercase(pattern)) flags |= std::regex_constants::icase;
        re = std::wregex(pattern, flags);
    } catch (...) {
        throw NemError(L"正規表現が読めません: " + pattern);
    }
    std::vector<const CommandDecl*> hits;
    for (const auto& c : commands_) {
        if (!c.implemented) continue;
        if (std::regex_search(c.name, re) || std::regex_search(c.doc, re)) hits.push_back(&c);
    }
    std::sort(hits.begin(), hits.end(), [](const CommandDecl* a, const CommandDecl* b) { return a->name < b->name; });
    std::wstring t;
    std::vector<Value> arr;
    for (const CommandDecl* c : hits) {
        std::optional<std::wstring> key = keysFor ? keysFor(c->name) : std::nullopt;
        std::wstring doc1 = c->doc.substr(0, c->doc.find(L'\n'));
        t += c->name + L"  (" + (key ? *key : L"") + L")\n    " + doc1 + L"\n";
        arr.push_back(Value::string(c->name));
    }
    showHelp(L"*Apropos*", t);
    return Value::array(arr);
}

Value HelpEngine::whereIs(const std::wstring& name) {
    if (!findCommand(name)) throw NemError(name + L" は定義されていません");
    std::optional<std::wstring> key = keysFor ? keysFor(name) : std::nullopt;
    if (host_.echo) host_.echo(key ? name + L" is on " + *key : name + L" is not on any key");
    return key ? Value::string(*key) : Value::null();
}

Value HelpEngine::helpForHelp() {
    std::wstring t =
        L"ヘルプ（<f1> がヘルプの前置き。C-h は DEL のまま）\n\n"
        L"  <f1> k    describe-key          キーの説明\n"
        L"  <f1> c    describe-key-briefly  キーが呼ぶコマンドの名前だけ\n"
        L"  <f1> w    where-is              コマンドのキー\n"
        L"  <f1> x    describe-command      コマンドの説明（<f1> f も）\n"
        L"  <f1> o    describe-option       設定項目の説明（<f1> v も）\n"
        L"  <f1> a    apropos-command       名前・説明でコマンドを探す\n"
        L"  <f1> m    describe-mode         今のモードの説明\n"
        L"  <f1> b    describe-bindings     今効くキーの一覧\n"
        L"  <f1> t    help-with-tutorial    nem Survival Card\n"
        L"  <f1> <f1> help-for-help         この一覧（<f1> ? も）\n";
    showHelp(L"*Help*", t);
    return Value::null();
}

void HelpEngine::registerCommands(CommandRegistry& reg) {
    auto wrap = [](std::function<Value()> f) {
        return [f]() -> std::wstring { try { return f().description(); } catch (const NemError& e) { return e.message; } };
    };
    reg.define(L"describe-command", L"コマンドの説明", [this]() -> std::wstring { (void)this; return L"Describe command: "; });
    reg.define(L"describe-key", L"キーの説明", [this]() -> std::wstring { (void)this; return L"Describe key: "; });
    reg.define(L"describe-key-briefly", L"キーが呼ぶコマンドの名前だけ", [this]() -> std::wstring { (void)this; return L"Describe key briefly: "; });
    reg.define(L"describe-option", L"設定項目の説明", [this]() -> std::wstring { (void)this; return L"Describe option: "; });
    reg.define(L"list-commands", L"実装済みのコマンドの一覧", wrap([this] { return listCommands(); }));
    reg.define(L"apropos-command", L"名前・説明でコマンドを探す", [this]() -> std::wstring { (void)this; return L"Apropos command (regexp): "; });
    reg.define(L"help-for-help", L"ヘルプの一覧", wrap([this] { return helpForHelp(); }));
}

} // namespace nem
