// NemCore: Value の実装（commands.md §3）。JSON の読み書きと UTF-8 <-> UTF-16。
#include "nem/Base.h"

#include <algorithm>

#include <windows.h>

#include <cwctype>
#include <sstream>

namespace nem {

// ---- UTF-8 <-> UTF-16（Windows SDK のみ） ----

std::wstring utf8ToWide(std::string_view s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string wideToUtf8(std::wstring_view s) {
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// ---- 型 ----

std::wstring Value::typeName() const {
    switch (kind) {
    case Kind::Null: return L"null";
    case Kind::Bool: return L"boolean";
    case Kind::Int: return L"integer";
    case Kind::String: return L"string";
    case Kind::List: return L"array";
    case Kind::Object: return L"object";
    case Kind::Function: return L"function";
    }
    return L"null";
}

bool Value::matchesType(std::wstring_view type) const {
    // `|` でつないだもの（例 "string|null"・"object|string"）
    size_t start = 0;
    while (start <= type.size()) {
        size_t bar = type.find(L'|', start);
        std::wstring_view t = type.substr(start, bar == std::wstring_view::npos ? std::wstring_view::npos : bar - start);
        if (t == L"any") return true;
        if (t == typeName()) return true;
        if (bar == std::wstring_view::npos) break;
        start = bar + 1;
    }
    return false;
}

// ---- JSON 書き ----

namespace {

void appendJsonString(std::wstring& out, const std::wstring& s) {
    // `"`・`\`・制御文字だけをエスケープ。`/` と非 ASCII はそのまま（正規形）。
    out += L'"';
    for (wchar_t c : s) {
        switch (c) {
        case L'"': out += L"\\\""; break;
        case L'\\': out += L"\\\\"; break;
        case L'\n': out += L"\\n"; break;
        case L'\r': out += L"\\r"; break;
        case L'\t': out += L"\\t"; break;
        case L'\b': out += L"\\b"; break;
        case L'\f': out += L"\\f"; break;
        default:
            if (c < 0x20) {
                wchar_t buf[8];
                swprintf(buf, 8, L"\\u%04x", static_cast<unsigned>(c));
                out += buf;
            } else {
                out += c;
            }
        }
    }
    out += L'"';
}

void appendJson(std::wstring& out, const Value& v) {
    switch (v.kind) {
    case Value::Kind::Null: out += L"null"; break;
    case Value::Kind::Bool: out += v.b ? L"true" : L"false"; break;
    case Value::Kind::Int: out += std::to_wstring(v.i); break;
    case Value::Kind::String: appendJsonString(out, v.s); break;
    case Value::Kind::List: {
        out += L'[';
        bool first = true;
        for (const auto& e : v.list) {
            if (!first) out += L',';
            first = false;
            appendJson(out, e);
        }
        out += L']';
        break;
    }
    case Value::Kind::Function: out += L"{}"; break;
    case Value::Kind::Object: {
        out += L'{';
        bool first = true;
        // 正規形: 鍵の順（UTF-16 の順。BMP の範囲ではスカラー値の順と同じ）
        std::vector<const std::pair<std::wstring, Value>*> sorted;
        sorted.reserve(v.object.size());
        for (const auto& kv : v.object) sorted.push_back(&kv);
        std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) { return a->first < b->first; });
        for (const auto* kv : sorted) {
            if (!first) out += L',';
            first = false;
            appendJsonString(out, kv->first);
            out += L':';
            appendJson(out, kv->second);
        }
        out += L'}';
        break;
    }
    }
}

} // namespace

std::wstring Value::jsonString() const {
    std::wstring out;
    appendJson(out, *this);
    return out;
}

std::wstring Value::description() const {
    switch (kind) {
    case Kind::Null: return L"nil";
    case Kind::Bool: return b ? L"t" : L"nil";
    case Kind::Int: return std::to_wstring(i);
    case Kind::String: return s;
    default: return jsonString();
    }
}

bool Value::operator==(const Value& o) const {
    if (kind != o.kind) return false;
    switch (kind) {
    case Kind::Null: return true;
    case Kind::Bool: return b == o.b;
    case Kind::Int: case Kind::Function: return i == o.i;
    case Kind::String: return s == o.s;
    case Kind::List: return list == o.list;
    case Kind::Object:
        if (object.size() != o.object.size()) return false;
        for (const auto& kv : object) {
            const Value* v = o.get(kv.first);
            if (!v || !(*v == kv.second)) return false;
        }
        return true;
    }
    return false;
}

// ---- JSON 読み ----

namespace {

struct Parser {
    std::wstring_view t;
    size_t p = 0;

    [[noreturn]] void fail(const wchar_t* why) {
        throw NemError(std::wstring(L"JSON が読めません: ") + why);
    }
    void ws() { while (p < t.size() && (t[p] == L' ' || t[p] == L'\t' || t[p] == L'\n' || t[p] == L'\r')) ++p; }
    bool eat(wchar_t c) { ws(); if (p < t.size() && t[p] == c) { ++p; return true; } return false; }
    void expect(wchar_t c) { if (!eat(c)) fail(L"文字が合いません"); }
    bool lit(const wchar_t* w) {
        size_t n = wcslen(w);
        if (t.compare(p, n, w) == 0) { p += n; return true; }
        return false;
    }

    unsigned hex4() {
        if (p + 4 > t.size()) fail(L"\\u の後ろが短い");
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            wchar_t c = t[p++];
            v <<= 4;
            if (c >= L'0' && c <= L'9') v |= static_cast<unsigned>(c - L'0');
            else if (c >= L'a' && c <= L'f') v |= static_cast<unsigned>(c - L'a' + 10);
            else if (c >= L'A' && c <= L'F') v |= static_cast<unsigned>(c - L'A' + 10);
            else fail(L"\\u の 16 進が読めない");
        }
        return v;
    }

    std::wstring str() {
        expect(L'"');
        std::wstring out;
        while (true) {
            if (p >= t.size()) fail(L"文字列が閉じていない");
            wchar_t c = t[p++];
            if (c == L'"') break;
            if (c != L'\\') { out += c; continue; }
            if (p >= t.size()) fail(L"エスケープが途中");
            wchar_t e = t[p++];
            switch (e) {
            case L'"': out += L'"'; break;
            case L'\\': out += L'\\'; break;
            case L'/': out += L'/'; break;
            case L'b': out += L'\b'; break;
            case L'f': out += L'\f'; break;
            case L'n': out += L'\n'; break;
            case L'r': out += L'\r'; break;
            case L't': out += L'\t'; break;
            case L'u': out += static_cast<wchar_t>(hex4()); break; // サロゲートはそのまま UTF-16 の列になる
            default: fail(L"知らないエスケープ");
            }
        }
        return out;
    }

    Value number() {
        size_t start = p;
        if (p < t.size() && (t[p] == L'-' || t[p] == L'+')) ++p;
        bool frac = false, exp = false;
        while (p < t.size()) {
            wchar_t c = t[p];
            if (c >= L'0' && c <= L'9') { ++p; continue; }
            if (c == L'.') { frac = true; ++p; continue; }
            if (c == L'e' || c == L'E') { exp = true; ++p; if (p < t.size() && (t[p] == L'-' || t[p] == L'+')) ++p; continue; }
            break;
        }
        std::wstring tok(t.substr(start, p - start));
        if (tok.empty() || tok == L"-") fail(L"数が読めない");
        if (!frac && !exp) {
            try {
                return Value::integer(std::stoll(tok));
            } catch (...) { fail(L"整数の範囲を超えた"); }
        }
        // 3.0 のように整数と等しい値は integer として受ける。1.5 は誤り（数は整数だけ）。
        double d = 0;
        try { d = std::stod(tok); } catch (...) { fail(L"数が読めない"); }
        if (d != d || d > 9.2e18 || d < -9.2e18) fail(L"数は整数だけ");
        long long ll = static_cast<long long>(d);
        if (static_cast<double>(ll) != d) fail(L"数は整数だけ");
        return Value::integer(ll);
    }

    Value value() {
        ws();
        if (p >= t.size()) fail(L"値が無い");
        wchar_t c = t[p];
        if (c == L'{') {
            ++p;
            Value v = Value::obj();
            if (eat(L'}')) return v;
            while (true) {
                ws();
                std::wstring k = str();
                expect(L':');
                v.set(k, value());
                if (eat(L',')) continue;
                expect(L'}');
                return v;
            }
        }
        if (c == L'[') {
            ++p;
            Value v = Value::array();
            if (eat(L']')) return v;
            while (true) {
                v.list.push_back(value());
                if (eat(L',')) continue;
                expect(L']');
                return v;
            }
        }
        if (c == L'"') return Value::string(str());
        if (lit(L"null")) return Value::null();
        if (lit(L"true")) return Value::boolean(true);
        if (lit(L"false")) return Value::boolean(false);
        if (lit(L"NaN") || lit(L"Infinity") || lit(L"-Infinity")) fail(L"数は整数だけ");
        return number();
    }
};

} // namespace

Value Value::parseJson(std::wstring_view text) {
    Parser ps{text};
    Value v = ps.value();
    ps.ws();
    if (ps.p != text.size()) ps.fail(L"後ろに余りがある");
    return v;
}

} // namespace nem
