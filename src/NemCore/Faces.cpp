#include "NemCore/Faces.h"

#include <algorithm>
#include <cwctype>

namespace nem {

namespace {

const wchar_t* const kNamedColors[] = {
    L"link", L"secondary", L"tertiary", L"accent", L"code-bg", L"quote-bg",
    L"blue", L"purple", L"teal", L"green", L"orange", L"red", L"pink", L"indigo", L"brown", L"gray",
};

bool isHexDigit(wchar_t c) {
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F');
}

int hexValue(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return 10 + (c - L'a');
    return 10 + (c - L'A');
}

std::wstring hex2(std::uint8_t v) {
    static const wchar_t* digits = L"0123456789abcdef";
    std::wstring s;
    s += digits[v >> 4];
    s += digits[v & 15];
    return s;
}

bool allDigits(const std::wstring& s) {
    if (s.empty()) return false;
    return std::all_of(s.begin(), s.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
}

FaceStyle mk(Color fg, Color bg = Color::none(), bool bold = false, bool italic = false, bool underline = false, bool strike = false) {
    FaceStyle s;
    s.fg = std::move(fg);
    s.bg = std::move(bg);
    s.bold = bold;
    s.italic = italic;
    s.underline = underline;
    s.strike = strike;
    return s;
}

} // namespace

const std::vector<std::wstring>& namedColorNames() {
    static const std::vector<std::wstring> names(std::begin(kNamedColors), std::end(kNamedColors));
    return names;
}

bool isNamedColor(const std::wstring& name) {
    const auto& names = namedColorNames();
    return std::find(names.begin(), names.end(), name) != names.end();
}

std::wstring sixteenColorName(std::uint8_t index) {
    static const wchar_t* const base[] = {L"black", L"red", L"green", L"yellow", L"blue", L"purple", L"teal", L"white"};
    if (index < 8) return base[index];
    if (index < 16) return std::wstring(L"bright-") + base[index - 8];
    if (index < 232) return L"cube";
    return L"gray-ramp";
}

std::optional<Color> parseColor(const Value& v, bool acceptDigitString) {
    if (v.isNull()) return Color::none();
    if (v.isInt()) {
        if (v.i < 0 || v.i > 255) return std::nullopt;
        return Color::indexed(static_cast<std::uint8_t>(v.i));
    }
    if (!v.isString()) return std::nullopt;
    const std::wstring& s = v.s;
    if (s.size() == 7 && s[0] == L'#') {
        for (std::size_t k = 1; k < 7; ++k) if (!isHexDigit(s[k])) return std::nullopt;
        const auto byte = [&](std::size_t at) { return static_cast<std::uint8_t>(hexValue(s[at]) * 16 + hexValue(s[at + 1])); };
        return Color::rgb(byte(1), byte(3), byte(5));
    }
    if (s.size() >= 2 && s[0] == L'@') return Color::named(s.substr(1));
    if (acceptDigitString && allDigits(s) && s.size() <= 3) {
        const int n = std::stoi(s);
        if (n > 255) return std::nullopt;
        return Color::indexed(static_cast<std::uint8_t>(n));
    }
    return std::nullopt;
}

Value colorToValue(const Color& c) {
    switch (c.kind) {
    case Color::Kind::Indexed: return Value::integer(c.index);
    case Color::Kind::Rgb: return Value::string(L"#" + hex2(c.r) + hex2(c.g) + hex2(c.b));
    case Color::Kind::Named: return Value::string(L"@" + c.name);
    case Color::Kind::Default: break;
    }
    return Value::null();
}

Value faceToValue(const FaceStyle& s) {
    Value o = Value::obj();
    if (!s.fg.isDefault()) o.set(L"fg", colorToValue(s.fg));
    if (!s.bg.isDefault()) o.set(L"bg", colorToValue(s.bg));
    if (s.bold) o.set(L"bold", Value::boolean(true));
    if (s.italic) o.set(L"italic", Value::boolean(true));
    if (s.underline) o.set(L"underline", Value::boolean(true));
    if (s.strike) o.set(L"strike", Value::boolean(true));
    return o;
}

// registry.json の faces（options-modes.md §7）。番号は xterm の 256 色、@ はシステムの色の名前。
const std::map<std::wstring, FaceStyle>& Faces::builtin() {
    static const std::map<std::wstring, FaceStyle> table = [] {
        using C = Color;
        std::map<std::wstring, FaceStyle> t;
        t[L"bold"] = mk(C::none(), C::none(), true);
        t[L"builtin"] = mk(C::indexed(6));
        t[L"checkbox"] = mk(C::named(L"green"), C::none(), true);
        t[L"checkbox-done"] = mk(C::named(L"secondary"), C::none(), false, false, false, true);
        t[L"code"] = mk(C::named(L"pink"), C::named(L"code-bg"));
        t[L"code-block"] = mk(C::none(), C::named(L"code-bg"));
        t[L"comment"] = mk(C::indexed(8), C::none(), false, true);
        t[L"constant"] = mk(C::indexed(3));
        t[L"error"] = mk(C::indexed(1));
        t[L"error-location"] = mk(C::indexed(4), C::none(), false, false, true);
        t[L"function-name"] = mk(C::indexed(4));
        t[L"heading-1"] = mk(C::named(L"blue"), C::none(), true, false, true);
        t[L"heading-2"] = mk(C::named(L"purple"), C::none(), true);
        t[L"heading-3"] = mk(C::named(L"teal"), C::none(), true);
        t[L"heading-4"] = mk(C::named(L"indigo"), C::none(), true);
        t[L"hr"] = mk(C::named(L"tertiary"), C::none(), false, false, false, true);
        t[L"italic"] = mk(C::none(), C::none(), false, true);
        t[L"keyword"] = mk(C::indexed(5));
        t[L"link"] = mk(C::named(L"link"), C::none(), false, false, true);
        t[L"list-marker"] = mk(C::named(L"orange"), C::none(), true);
        t[L"markup"] = mk(C::named(L"tertiary"));
        t[L"number"] = mk(C::indexed(3));
        t[L"preprocessor"] = mk(C::indexed(1));
        t[L"quote"] = mk(C::named(L"secondary"), C::named(L"quote-bg"), false, true);
        t[L"strike"] = mk(C::named(L"secondary"), C::none(), false, false, false, true);
        t[L"string"] = mk(C::indexed(2));
        t[L"table"] = mk(C::named(L"tertiary"));
        t[L"type"] = mk(C::indexed(6));
        t[L"url"] = mk(C::named(L"secondary"));
        t[L"variable"] = mk(C::indexed(4));
        t[L"warning"] = mk(C::indexed(3));
        return t;
    }();
    return table;
}

Faces::Faces() : table_(builtin()) {}

FaceStyle Faces::style(const std::wstring& name) const {
    auto it = table_.find(name);
    return it == table_.end() ? FaceStyle() : it->second;
}

bool Faces::has(const std::wstring& name) const { return table_.count(name) != 0; }

StyleId Faces::id(const std::wstring& name) {
    auto it = table_.find(name);
    if (it == table_.end()) return 0;
    return styles_.id(it->second);
}

void Faces::set(const std::wstring& name, const FaceStyle& s) {
    table_[name] = s;
    if (onChange_) onChange_(name);
}

void Faces::setFromValue(const std::wstring& name, const Value& spec, bool acceptDigitString) {
    FaceStyle s;
    const auto color = [&](const wchar_t* key) {
        const Value* v = spec.get(key);
        if (!v) return Color::none();
        auto c = parseColor(*v, acceptDigitString);
        if (!c) {
            throw NemError(std::wstring(L"setFace: ") + key + L" は 0〜255 の整数・\"#rrggbb\"・\"@名前\" のどれか（" + v->jsonString() + L"）");
        }
        return *c;
    };
    s.fg = color(L"fg");
    s.bg = color(L"bg");
    const auto flag = [&](const wchar_t* key) {
        const Value* v = spec.get(key);
        return v && v->isBool() && v->b;
    };
    s.bold = flag(L"bold");
    s.italic = flag(L"italic");
    s.underline = flag(L"underline");
    s.strike = flag(L"strike");
    set(name, s);
}

std::vector<std::wstring> Faces::names() const {
    std::vector<std::wstring> out;
    out.reserve(table_.size());
    for (const auto& [k, v] : table_) out.push_back(k);
    return out;
}

std::optional<std::wstring> Faces::nameOf(const FaceStyle& s) const {
    for (const auto& [k, v] : table_) if (v == s) return k;
    return std::nullopt;
}

Value Faces::toCustomValue() const {
    Value o = Value::obj();
    const auto& b = builtin();
    for (const auto& [k, v] : table_) {
        auto it = b.find(k);
        if (it != b.end() && it->second == v) continue;
        o.set(k, faceToValue(v));
    }
    return o;
}

std::vector<std::wstring> Faces::loadCustomValue(const Value& faces) {
    std::vector<std::wstring> bad;
    if (!faces.isObject()) return bad;
    for (const auto& [k, v] : faces.object) {
        if (!v.isObject()) { bad.push_back(L"@faces." + k); continue; }
        try {
            setFromValue(k, v, true);
        } catch (const NemError&) {
            bad.push_back(L"@faces." + k);
        }
    }
    return bad;
}

} // namespace nem
