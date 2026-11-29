// NemCore: キーボードマクロの本体（features.md §5・commands.md §9・files-state.md §1.5）。
#include "NemCore/Macros.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace nem::macro {

// ---- UTF-8 <-> UTF-16（Win32 の変換。外部ライブラリは使わない）----
std::wstring toUtf16(const std::string& utf8) {
    if (utf8.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}

std::string toUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string u(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), u.data(), n, nullptr, nullptr);
    return u;
}

Error::Error(std::wstring m) : message(std::move(m)), utf8(toUtf8(message)) {}

// ---- ファイル（UTF-8・BOM なし）----
std::optional<std::wstring> readUtf8File(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string bytes = ss.str();
    // BOM は読み飛ばす（W-20）
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF && static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) bytes.erase(0, 3);
    return toUtf16(bytes);
}

bool writeUtf8File(const std::wstring& path, const std::wstring& text) {
    std::error_code ec;
    std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    std::string bytes = toUtf8(text);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

// ---- 小さな JSON ----
namespace json {

const Node* Node::get(const std::wstring& key) const {
    if (kind != Kind::Object) return nullptr;
    auto it = object.find(key);
    return it == object.end() ? nullptr : &it->second;
}

std::wstring quote(const std::wstring& s) {
    std::wstring o = L"\"";
    for (wchar_t c : s) {
        switch (c) {
        case L'"': o += L"\\\""; break;
        case L'\\': o += L"\\\\"; break;
        case L'\n': o += L"\\n"; break;
        case L'\r': o += L"\\r"; break;
        case L'\t': o += L"\\t"; break;
        case L'\b': o += L"\\b"; break;
        case L'\f': o += L"\\f"; break;
        default:
            if (c < 0x20) {
                wchar_t buf[8];
                swprintf(buf, 8, L"\\u%04x", static_cast<unsigned>(c));
                o += buf;
            } else {
                o += c; // `/` と非 ASCII はエスケープしない（commands.md §3.3）
            }
        }
    }
    o += L'"';
    return o;
}

namespace {

struct Parser {
    const std::wstring& t;
    size_t i = 0;

    [[noreturn]] void fail() { throw Error(L"JSON が読めません"); }
    void ws() { while (i < t.size() && (t[i] == L' ' || t[i] == L'\t' || t[i] == L'\n' || t[i] == L'\r')) ++i; }
    bool eat(wchar_t c) { ws(); if (i < t.size() && t[i] == c) { ++i; return true; } return false; }
    void expect(wchar_t c) { if (!eat(c)) fail(); }

    std::wstring str() {
        expect(L'"');
        std::wstring o;
        while (true) {
            if (i >= t.size()) fail();
            wchar_t c = t[i++];
            if (c == L'"') break;
            if (c != L'\\') { o += c; continue; }
            if (i >= t.size()) fail();
            wchar_t e = t[i++];
            switch (e) {
            case L'"': o += L'"'; break;
            case L'\\': o += L'\\'; break;
            case L'/': o += L'/'; break;
            case L'b': o += L'\b'; break;
            case L'f': o += L'\f'; break;
            case L'n': o += L'\n'; break;
            case L'r': o += L'\r'; break;
            case L't': o += L'\t'; break;
            case L'u': {
                if (i + 4 > t.size()) fail();
                unsigned v = 0;
                for (int k = 0; k < 4; ++k) {
                    wchar_t h = t[i++];
                    v <<= 4;
                    if (h >= L'0' && h <= L'9') v |= h - L'0';
                    else if (h >= L'a' && h <= L'f') v |= h - L'a' + 10;
                    else if (h >= L'A' && h <= L'F') v |= h - L'A' + 10;
                    else fail();
                }
                o += static_cast<wchar_t>(v);
                break;
            }
            default: fail();
            }
        }
        return o;
    }

    Node value() {
        ws();
        if (i >= t.size()) fail();
        Node n;
        wchar_t c = t[i];
        if (c == L'{') {
            ++i; n.kind = Node::Kind::Object;
            if (eat(L'}')) return n;
            while (true) {
                std::wstring k = str();
                expect(L':');
                n.object[k] = value();
                if (eat(L',')) continue;
                expect(L'}');
                break;
            }
            return n;
        }
        if (c == L'[') {
            ++i; n.kind = Node::Kind::Array;
            if (eat(L']')) return n;
            while (true) {
                n.list.push_back(value());
                if (eat(L',')) continue;
                expect(L']');
                break;
            }
            return n;
        }
        if (c == L'"') { n.kind = Node::Kind::String; n.s = str(); return n; }
        if (t.compare(i, 4, L"true") == 0) { i += 4; n.kind = Node::Kind::Bool; n.b = true; return n; }
        if (t.compare(i, 5, L"false") == 0) { i += 5; n.kind = Node::Kind::Bool; n.b = false; return n; }
        if (t.compare(i, 4, L"null") == 0) { i += 4; return n; }
        // 数（整数だけ。小数・指数は誤り）
        size_t s = i;
        if (t[i] == L'-') ++i;
        if (i >= t.size() || t[i] < L'0' || t[i] > L'9') fail();
        while (i < t.size() && t[i] >= L'0' && t[i] <= L'9') ++i;
        if (i < t.size() && (t[i] == L'.' || t[i] == L'e' || t[i] == L'E')) fail();
        n.kind = Node::Kind::Int;
        n.i = std::stoll(t.substr(s, i - s));
        return n;
    }
};

} // namespace

Node parse(const std::wstring& text) {
    Parser p{text};
    Node n = p.value();
    p.ws();
    if (p.i != text.size()) p.fail();
    return n;
}

} // namespace json

// ---- ArgValue / Invocation ----
bool ArgValue::operator==(const ArgValue& o) const {
    if (kind != o.kind) return false;
    switch (kind) {
    case Kind::Null: return true;
    case Kind::Bool: return b == o.b;
    case Kind::Int: return i == o.i;
    case Kind::String: return s == o.s;
    }
    return false;
}

std::wstring ArgValue::json() const {
    switch (kind) {
    case Kind::Null: return L"null";
    case Kind::Bool: return b ? L"true" : L"false";
    case Kind::Int: return std::to_wstring(i);
    case Kind::String: return json::quote(s);
    }
    return L"null";
}

const ArgValue* Invocation::arg(const std::wstring& key) const {
    auto it = args.find(key);
    return it == args.end() ? nullptr : &it->second;
}

namespace {
std::wstring argsJson(const std::map<std::wstring, ArgValue>& args) {
    std::wstring o = L"{";
    bool first = true;
    for (const auto& [k, v] : args) {
        if (!first) o += L',';
        first = false;
        o += json::quote(k) + L":" + v.json();
    }
    return o + L"}";
}
} // namespace

std::wstring Invocation::json() const {
    return L"{\"args\":" + argsJson(args) + L",\"name\":" + json::quote(name) + L"}";
}

std::wstring Invocation::description() const {
    return args.empty() ? name : name + L" " + argsJson(args);
}

// ---- 記録 ----
void Macros::record(const Invocation& inv) {
    if (defining_ && !executing_) {
        Macro& m = *defining_;
        // 続けて打った文字は 1 つにまとめる（どちらも count が 1〈省略〉のとき）
        if (inv.name == L"self-insert-command" && !m.empty() && m.back().name == L"self-insert-command") {
            const ArgValue* a = m.back().arg(L"text");
            const ArgValue* b = inv.arg(L"text");
            const ArgValue* ca = m.back().arg(L"count");
            const ArgValue* cb = inv.arg(L"count");
            bool oneA = !ca || (ca->kind == ArgValue::Kind::Int && ca->i == 1);
            bool oneB = !cb || (cb->kind == ArgValue::Kind::Int && cb->i == 1);
            if (a && b && a->kind == ArgValue::Kind::String && b->kind == ArgValue::Kind::String && oneA && oneB) {
                m.back() = Invocation(L"self-insert-command", {{L"text", ArgValue::string(a->s + b->s)}});
                if (observer) observer(inv);
                return;
            }
        }
        m.push_back(inv);
    }
    if (observer) observer(inv);
}

// ---- 再生 ----
void Macros::execute(const Macro& m, long long count) {
    if (m.empty()) throw Error(L"No kbd macro has been defined");
    bool saved = executing_;
    executing_ = true;
    struct Restore { bool& e; bool v; ~Restore() { e = v; } } restore{executing_, saved};
    long long i = 0;
    while (count <= 0 ? i < 100000 : i < count) {
        try {
            for (const Invocation& inv : m) host_.call(inv);
        } catch (...) {
            if (count <= 0) break; // 誤りが出るまで。誤りは表に出さない
            throw;
        }
        ++i;
    }
}

void Macros::startKbdMacro(bool append) {
    if (defining_) throw Error(L"Already defining keyboard macro");
    defining_ = append ? last_ : Macro{};
    host_.message(append ? L"Appending to kbd macro..." : L"Defining kbd macro...");
}

long long Macros::endKbdMacro() {
    if (!defining_) throw Error(L"Not defining kbd macro");
    last_ = std::move(*defining_);
    defining_.reset();
    host_.message(L"Keyboard macro defined");
    return static_cast<long long>(last_.size());
}

void Macros::abortDefining() {
    if (!defining_) return;
    defining_.reset();
    host_.message(L"Keyboard macro aborted");
}

void Macros::callLastKbdMacro(long long count) {
    if (defining_) throw Error(L"Can't execute anonymous macro while defining one");
    execute(last_, count);
}

void Macros::kmacroStartOrEnd() {
    if (defining_) endKbdMacro(); else startKbdMacro(false);
}

void Macros::kmacroEndOrCallMacro(long long count) {
    if (defining_) { endKbdMacro(); return; }
    callLastKbdMacro(count);
}

// ---- 名前付け ----
namespace {
std::wstring trimSpaces(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t')) --e;
    return s.substr(b, e - b);
}
} // namespace

void Macros::nameLastKbdMacro(const std::wstring& rawName) {
    std::wstring name = trimSpaces(rawName);
    if (last_.empty()) throw Error(L"No kbd macro has been defined");
    if (name.empty() || name.find(L' ') != std::wstring::npos) throw Error(L"名前に空白は使えません: " + name);
    if (named_.find(name) == named_.end() && host_.hasImplementedCommand(name)) throw Error(name + L" は既にあるコマンドです");
    named_[name] = last_;
    host_.defineMacroCommand(name, last_);
    saveNamedMacros();
    host_.message(L"Macro named " + name + (host_.macrosFile().empty() ? L"" : L"（保存しました）"));
}

Macro Macros::kbdMacroContents(const std::optional<std::wstring>& name) {
    if (!name) return last_;
    auto it = named_.find(*name);
    if (it == named_.end()) throw Error(L"そのマクロはありません: " + *name);
    return it->second;
}

void Macros::deleteKbdMacro(const std::wstring& name) {
    auto it = named_.find(name);
    if (it == named_.end()) throw Error(L"そのマクロはありません: " + name);
    named_.erase(it);
    host_.removeMacroCommand(name);
    saveNamedMacros();
}

std::wstring Macros::describeKbdMacro() const {
    if (last_.empty()) throw Error(L"No kbd macro has been defined");
    std::wstring t = L"最後のキーボードマクロ（" + std::to_wstring(last_.size()) + L" 個のコマンド。AI のツールコールと同じ形・AD-2）\n\n";
    for (size_t i = 0; i < last_.size(); ++i) t += std::to_wstring(i + 1) + L". " + last_[i].description() + L"\n";
    t += L"\nM-x name-last-kbd-macro で名前を付けるとコマンドになる。";
    return t;
}

std::wstring Macros::describeNamedMacros() const {
    std::wstring t = L"名前を付けたキーボードマクロ（" + std::to_wstring(named_.size()) + L" 個）\n";
    for (const auto& [name, m] : named_) {
        t += L"\n" + name + L"（" + std::to_wstring(m.size()) + L" 個のコマンド）\n";
        for (size_t i = 0; i < m.size(); ++i) t += L"  " + std::to_wstring(i + 1) + L". " + m[i].description() + L"\n";
    }
    return t;
}

void Macros::runNamed(const std::wstring& name, long long count) {
    auto it = named_.find(name);
    if (it == named_.end()) throw Error(L"そのマクロはありません: " + name);
    execute(it->second, count);
}

// ---- 保存 ----
std::wstring Macros::macrosJson(const std::map<std::wstring, Macro>& m) {
    std::wstring o = L"{";
    bool first = true;
    for (const auto& [name, macro] : m) {
        if (!first) o += L',';
        first = false;
        o += json::quote(name) + L":[";
        for (size_t i = 0; i < macro.size(); ++i) {
            if (i) o += L',';
            o += macro[i].json();
        }
        o += L"]";
    }
    return o + L"}";
}

std::map<std::wstring, Macro> Macros::parseMacrosJson(const std::wstring& text, std::vector<std::wstring>& skipped) {
    std::map<std::wstring, Macro> out;
    json::Node root = json::parse(text);
    if (root.kind != json::Node::Kind::Object) throw Error(L"macros.json はオブジェクトではありません");
    for (const auto& [name, v] : root.object) {
        if (v.kind != json::Node::Kind::Array) { skipped.push_back(name); continue; }
        Macro m;
        for (const json::Node& e : v.list) {
            const json::Node* n = e.get(L"name");
            if (!n || n->kind != json::Node::Kind::String) continue; // name の無い要素は捨てる
            Invocation inv(n->s);
            if (const json::Node* a = e.get(L"args"); a && a->kind == json::Node::Kind::Object) {
                for (const auto& [k, av] : a->object) {
                    switch (av.kind) {
                    case json::Node::Kind::Null: inv.args[k] = ArgValue::null(); break;
                    case json::Node::Kind::Bool: inv.args[k] = ArgValue::boolean(av.b); break;
                    case json::Node::Kind::Int: inv.args[k] = ArgValue::integer(av.i); break;
                    case json::Node::Kind::String: inv.args[k] = ArgValue::string(av.s); break;
                    default: break; // 配列・オブジェクトの引数は仮の値型が持たない（接続の段で nem::Value に）
                    }
                }
            }
            m.push_back(std::move(inv));
        }
        out[name] = std::move(m);
    }
    return out;
}

std::vector<std::wstring> Macros::loadNamedMacros() {
    std::vector<std::wstring> skipped;
    std::wstring f = host_.macrosFile();
    if (f.empty()) return skipped;
    auto text = readUtf8File(f);
    if (!text) return skipped;
    std::map<std::wstring, Macro> loaded;
    try {
        loaded = parseMacrosJson(*text, skipped);
    } catch (const Error&) {
        skipped.push_back(L"macros.json");
        return skipped;
    }
    for (auto& [name, m] : loaded) {
        // 組み込みの（実装済みの）コマンドと同じ名前は登録しない
        if (host_.hasImplementedCommand(name)) { skipped.push_back(name + L"（既にあるコマンド）"); continue; }
        named_[name] = m;
        host_.defineMacroCommand(name, m);
    }
    return skipped;
}

void Macros::saveNamedMacros() {
    std::wstring f = host_.macrosFile();
    if (f.empty()) return;
    writeUtf8File(f, macrosJson(named_));
}

std::optional<std::wstring> Macros::jsCommandDefined(const std::wstring& name) {
    auto it = named_.find(name);
    if (it == named_.end()) return std::nullopt;
    named_.erase(it); // W-21: JS が勝つ（後勝ち）。登録簿の口は JS の定義が置き換えている
    return name;
}

} // namespace nem::macro
