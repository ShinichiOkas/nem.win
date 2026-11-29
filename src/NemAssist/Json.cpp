// NemAssist: 小さな JSON 値の読み書き（UTF-8）。
#include "NemAssist/Json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace nem::assist {

const Json* Json::get(std::string_view key) const {
    if (kind != Kind::Object) return nullptr;
    auto it = object.find(std::string(key));
    return it == object.end() ? nullptr : &it->second;
}

std::string Json::str(std::string_view key) const {
    const Json* v = get(key);
    return (v && v->isString()) ? v->s : std::string();
}

bool Json::integersOnly() const {
    switch (kind) {
    case Kind::Double: return false;
    case Kind::Array:
        for (const auto& x : array) if (!x.integersOnly()) return false;
        return true;
    case Kind::Object:
        for (const auto& [k, x] : object) if (!x.integersOnly()) return false;
        return true;
    default: return true;
    }
}

namespace {

void dumpString(const std::string& s, std::string& out) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
}

void dumpInto(const Json& j, std::string& out) {
    switch (j.kind) {
    case Json::Kind::Null: out += "null"; break;
    case Json::Kind::Bool: out += j.b ? "true" : "false"; break;
    case Json::Kind::Int: out += std::to_string(j.i); break;
    case Json::Kind::Double: {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.17g", j.d);
        out += buf;
        break;
    }
    case Json::Kind::String: dumpString(j.s, out); break;
    case Json::Kind::Array: {
        out.push_back('[');
        bool first = true;
        for (const auto& x : j.array) { if (!first) out.push_back(','); first = false; dumpInto(x, out); }
        out.push_back(']');
        break;
    }
    case Json::Kind::Object: {
        out.push_back('{');
        bool first = true;
        for (const auto& [k, x] : j.object) {
            if (!first) out.push_back(',');
            first = false;
            dumpString(k, out);
            out.push_back(':');
            dumpInto(x, out);
        }
        out.push_back('}');
        break;
    }
    }
}

struct Parser {
    std::string_view t;
    size_t p = 0;
    bool ok = true;

    void ws() { while (p < t.size() && (t[p] == ' ' || t[p] == '\t' || t[p] == '\n' || t[p] == '\r')) ++p; }
    bool eat(char c) { ws(); if (p < t.size() && t[p] == c) { ++p; return true; } return false; }

    static void utf8(unsigned cp, std::string& out) {
        if (cp < 0x80) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    }

    bool hex4(unsigned& v) {
        if (p + 4 > t.size()) return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = t[p++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    std::string string() {
        std::string out;
        // 先頭の '"' は呼ぶ側で消費済み
        while (p < t.size()) {
            char c = t[p++];
            if (c == '"') return out;
            if (c != '\\') { out.push_back(c); continue; }
            if (p >= t.size()) { ok = false; return out; }
            char e = t[p++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned cp;
                if (!hex4(cp)) { ok = false; return out; }
                if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= t.size() && t[p] == '\\' && t[p + 1] == 'u') {
                    p += 2;
                    unsigned lo;
                    if (!hex4(lo)) { ok = false; return out; }
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8(cp, out);
                break;
            }
            default: ok = false; return out;
            }
        }
        ok = false;
        return out;
    }

    Json value() {
        ws();
        if (p >= t.size()) { ok = false; return Json(); }
        char c = t[p];
        if (c == '{') {
            ++p;
            Json o = Json::obj();
            if (eat('}')) return o;
            while (ok) {
                if (!eat('"')) { ok = false; break; }
                std::string k = string();
                if (!ok) break;
                if (!eat(':')) { ok = false; break; }
                o.object[k] = value();
                if (!ok) break;
                if (eat(',')) continue;
                if (eat('}')) break;
                ok = false;
            }
            return o;
        }
        if (c == '[') {
            ++p;
            Json a = Json::arr();
            if (eat(']')) return a;
            while (ok) {
                a.array.push_back(value());
                if (!ok) break;
                if (eat(',')) continue;
                if (eat(']')) break;
                ok = false;
            }
            return a;
        }
        if (c == '"') { ++p; return Json::string(string()); }
        if (t.substr(p, 4) == "true") { p += 4; return Json::boolean(true); }
        if (t.substr(p, 5) == "false") { p += 5; return Json::boolean(false); }
        if (t.substr(p, 4) == "null") { p += 4; return Json::null(); }
        // 数
        size_t start = p;
        if (p < t.size() && (t[p] == '-' || t[p] == '+')) ++p;
        bool isDouble = false;
        while (p < t.size()) {
            char d = t[p];
            if (d >= '0' && d <= '9') { ++p; continue; }
            if (d == '.' || d == 'e' || d == 'E' || d == '-' || d == '+') { isDouble = true; ++p; continue; }
            break;
        }
        if (start == p) { ok = false; return Json(); }
        std::string num(t.substr(start, p - start));
        if (!isDouble) {
            char* end = nullptr;
            long long v = std::strtoll(num.c_str(), &end, 10);
            if (end && *end == '\0') return Json::integer(v);
        }
        char* end = nullptr;
        double dv = std::strtod(num.c_str(), &end);
        if (!end || *end != '\0') { ok = false; return Json(); }
        // 小数点が無くても範囲外なら小数として持つ。整数値に戻せる小数（1.0）は整数とみなさない（仕様: 整数だけ）。
        return Json::number(dv);
    }
};

} // namespace

std::string Json::dump() const {
    std::string out;
    dumpInto(*this, out);
    return out;
}

Json Json::parse(std::string_view text, bool* ok) {
    Parser ps{text};
    Json v = ps.value();
    ps.ws();
    if (ps.p != text.size()) ps.ok = false;
    if (ok) *ok = ps.ok;
    return ps.ok ? v : Json();
}

} // namespace nem::assist
