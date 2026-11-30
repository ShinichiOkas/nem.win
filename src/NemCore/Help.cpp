// NemCore: ヘルプ。features.md §15・commands.md §11.4/§11.5。
#include "NemCore/Help.h"
#include "NemCore/RegexSearch.h"

#include <algorithm>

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
    // returns があれば説明の後ろに「戻り値: …」（commands.md §3.2）
    tool.set(L"description", Value::string(d.returns.empty() ? d.doc : d.doc + L"\n戻り値: " + d.returns));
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

namespace {

CommandDecl declOf(const Command& c) {
    CommandDecl d;
    d.name = c.name;
    d.doc = c.doc;
    d.params = c.params;
    d.returns = c.returns;
    d.recordable = c.recordable;
    d.implemented = c.implemented;
    return d;
}

} // namespace

const CommandDecl* HelpEngine::findCommand(const std::wstring& name) {
    if (registry_) {
        if (const Command* c = registry_->find(name)) declareCommand(declOf(*c));
    }
    for (const auto& c : commands_) if (c.name == name) return &c;
    return nullptr;
}

void HelpEngine::refreshAll() {
    if (!registry_) return;
    commands_.clear();
    for (const auto& n : registry_->names()) {
        if (const Command* c = registry_->find(n)) commands_.push_back(declOf(*c));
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
    // *Help* の「キー:」は打った列ではなく、いま効くキー（§11.5。nem.mac describeCommandText）
    if (!briefly && command) {
        if (const CommandDecl* d = findCommand(*command)) {
            const CommandDecl copy = *d;
            showHelp(L"*Help*", describeCommandText(copy, keysFor ? keysFor(copy.name) : std::nullopt));
        }
    }
    return Value::null();
}

Value HelpEngine::listCommands() {
    refreshAll();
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
    // 正規表現は OS の ICU（features.md §11・§15。大文字が無ければ大小を区別しない）。読めなければ誤り。
    std::vector<CommandDecl> hits;
    try {
        const search::Regex re(pattern);
        auto hit = [&re](const std::wstring& s) { return re.find(search::GraphemeText(s), 0, true).has_value(); };
        refreshAll();
        for (const auto& c : commands_) {
            if (c.implemented && (hit(c.name) || hit(c.doc))) hits.push_back(c);
        }
    } catch (const search::Error& e) {
        throw NemError(e.message);
    }
    std::sort(hits.begin(), hits.end(), [](const CommandDecl& a, const CommandDecl& b) { return a.name < b.name; });
    // 書式は nem.mac Help.swift apropos-command（キーの無いものは括弧を付けない）
    std::wstring t = L"「" + pattern + L"」に合うコマンド: " + std::to_wstring(hits.size()) + L" 件\n\n";
    std::vector<Value> arr;
    for (const CommandDecl& c : hits) {
        std::optional<std::wstring> key = keysFor ? keysFor(c.name) : std::nullopt;
        t += c.name + (key ? L"  (" + *key + L")" : std::wstring()) + L"\n    " + c.doc.substr(0, c.doc.find(L'\n')) + L"\n";
        arr.push_back(Value::string(c.name));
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
        L"  <f1> t    help-with-tutorial    基本の操作の一覧\n"
        L"  <f1> <f1> help-for-help         この一覧（<f1> ? も）\n\n"
        L"M-x のあと TAB・SPC でコマンド名を補完できる。\n";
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
    reg.define(L"list-commands", L"実装済みのコマンドの一覧", wrap([this] { return listCommands(); }));
    reg.define(L"apropos-command", L"名前・説明でコマンドを探す", [this]() -> std::wstring { (void)this; return L"Apropos command (regexp): "; });
    reg.define(L"help-for-help", L"ヘルプの一覧", wrap([this] { return helpForHelp(); }));
}

} // namespace nem
