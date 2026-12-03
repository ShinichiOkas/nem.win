// NemCore: キー名の文法（keys.md §1〜§2）の実装。
#include "nem/core/KeyName.h"
#include "nem/Text.h"

#include <array>
#include <string_view>

namespace nem::core::key {

namespace {

// 名前キーの一覧（keys.md §1.2 の表。<f13> 以上・<kp-…> は無い）。
constexpr std::array<std::wstring_view, 25> kNamedBases = {
    L"RET", L"TAB", L"DEL", L"ESC", L"SPC",
    L"<backtab>", L"<left>", L"<right>", L"<up>", L"<down>",
    L"<home>", L"<end>", L"<prior>", L"<next>", L"<deletechar>", L"<help>", L"<insert>",
    L"<f1>", L"<f2>", L"<f3>", L"<f4>", L"<f5>", L"<f6>", L"<f7>", L"<f8>",
};
constexpr std::array<std::wstring_view, 4> kNamedBases2 = {L"<f9>", L"<f10>", L"<f11>", L"<f12>"};

bool startsWith(const std::wstring& s, size_t pos, std::wstring_view prefix) {
    return s.size() - pos >= prefix.size() && s.compare(pos, prefix.size(), prefix) == 0;
}

// 書記素 1 つか（keys §1.2・commands §5.3。国旗や結合文字つきの字も 1 つ）。
bool isSingleGrapheme(const std::wstring& s) {
    if (s.size() == 1) return true;
    return !s.empty() && s.size() <= 32 && nem::text::graphemeCount(s) == 1;
}

} // namespace

bool isNamedBase(const std::wstring& base) {
    // "<" や ">" 1 文字は文字のキー。"<…>" で囲った複数文字が名前のキー。
    if (base.size() >= 3 && base.front() == L'<' && base.back() == L'>') return true;
    return base == L"RET" || base == L"TAB" || base == L"DEL" || base == L"ESC" || base == L"SPC";
}

bool isKnownNamedBase(const std::wstring& base) {
    for (auto n : kNamedBases) if (base == n) return true;
    for (auto n : kNamedBases2) if (base == n) return true;
    return false;
}

std::optional<Key> parse(const std::wstring& keyName) {
    if (keyName.empty()) return std::nullopt;
    Key k;
    size_t pos = 0;
    // 修飾の前置きを読む。基が無くなるところ（残りが 1 文字・名前）では止める。
    while (pos + 2 < keyName.size()) {
        if (startsWith(keyName, pos, L"C-")) { k.ctrl = true; pos += 2; }
        else if (startsWith(keyName, pos, L"M-")) { k.meta = true; pos += 2; }
        else if (startsWith(keyName, pos, L"S-")) { k.shift = true; pos += 2; }
        else if (startsWith(keyName, pos, L"s-")) { k.super_ = true; pos += 2; }
        else break;
    }
    k.base = keyName.substr(pos);
    if (k.base.empty()) return std::nullopt;
    // 基は 1 文字（書記素）か名前。それ以外（"xy" など）は読めない。
    if (!isSingleGrapheme(k.base) && !isNamedBase(k.base)) return std::nullopt;
    return k;
}

std::wstring format(const Key& k) {
    std::wstring s;
    if (k.ctrl) s += L"C-";
    if (k.meta) s += L"M-";
    if (k.shift) s += L"S-";
    if (k.super_) s += L"s-";
    s += k.base;
    return s;
}

Modifiers modifiersOf(const std::wstring& modifierPrefix) {
    Modifiers m;
    if (auto k = parse(modifierPrefix + L"a")) {
        m.ctrl = k->ctrl;
        m.meta = k->meta;
        m.shift = k->shift;
    }
    return m;
}

std::wstring normalize(const std::wstring& keyName) {
    auto k = parse(keyName);
    if (!k) return keyName;
    return format(*k);
}

std::vector<std::wstring> splitSequence(const std::wstring& sequence) {
    std::vector<std::wstring> out;
    std::wstring cur;
    for (wchar_t c : sequence) {
        if (c == L' ') {
            if (!cur.empty()) { out.push_back(normalize(cur)); cur.clear(); }
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(normalize(cur));
    return out;
}

SequenceParse parseInputSequence(const std::wstring& sequence) {
    SequenceParse r;
    std::vector<std::wstring> words;
    {
        std::wstring cur;
        for (wchar_t c : sequence) {
            if (c == L' ' || c == L'\t' || c == L'\n' || c == L'\r' || c == L'\f') {
                if (!cur.empty()) { words.push_back(cur); cur.clear(); }
            } else {
                cur += c;
            }
        }
        if (!cur.empty()) words.push_back(cur);
    }
    for (const std::wstring& w : words) {
        if (parse(w)) { r.keys.push_back(normalize(w)); continue; }
        // キー名として読めない語（Emacs の key-parse の最後の枝）
        const bool modPrefix = w.size() >= 3 && (w[0] == L'C' || w[0] == L'M' || w[0] == L'S' || w[0] == L's') && w[1] == L'-';
        std::wstring chars = w;  // 1 字（符号位置）ずつ打つ文字
        std::wstring prefix;
        if (modPrefix) {
            const std::wstring rest = w.substr(2);
            bool digits = w[0] == L'M' && !rest.empty();
            for (size_t i = 0; i < rest.size() && digits; ++i)
                if (!((rest[i] >= L'0' && rest[i] <= L'9') || (i == 0 && rest[i] == L'-' && rest.size() > 1))) digits = false;
            if (!digits) {
                r.keys.clear();
                r.error = L"未知のキー名: " + w + L"（修飾つきの語は 1 キーでなければならない）";
                return r;
            }
            prefix = L"M-";
            chars = rest;
        }
        for (size_t i = 0; i < chars.size(); ++i) {
            size_t n = 1;
            if (chars[i] >= 0xD800 && chars[i] <= 0xDBFF && i + 1 < chars.size() && chars[i + 1] >= 0xDC00 && chars[i + 1] <= 0xDFFF) n = 2;
            r.keys.push_back(normalize(prefix + chars.substr(i, n)));
            i += n - 1;
        }
    }
    return r;
}

std::wstring joinSequence(const std::vector<std::wstring>& keys) {
    std::wstring s;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (i) s += L' ';
        s += keys[i];
    }
    return s;
}

bool isSelfInsertable(const std::wstring& keyName) {
    if (keyName == L"SPC") return true;
    auto k = parse(keyName);
    if (!k || k->hasModifier()) return false;
    return isSingleGrapheme(k->base) && !isNamedBase(k->base);
}

std::optional<std::wstring> insertedText(const std::wstring& keyName) {
    if (keyName == L"SPC") return std::wstring(L" ");
    if (!isSelfInsertable(keyName)) return std::nullopt;
    return keyName;
}

std::optional<std::wstring> eventText(const std::wstring& keyName) {
    const std::wstring k = normalize(keyName);
    if (k == L"S-SPC") return std::wstring(L" ");
    if (k == L"C-j") return std::wstring(L"\n");
    if (k == L"TAB" || k == L"C-i") return std::wstring(L"\t");
    return insertedText(k);
}

bool isMouseReleaseEvent(const std::wstring& eventName) {
    const auto k = parse(eventName);
    if (!k) return false;
    for (const wchar_t* prefix : {L"<mouse-", L"<drag-mouse-", L"<double-mouse-", L"<triple-mouse-"})
        if (k->base.rfind(prefix, 0) == 0) return true;
    return false;
}

std::optional<std::wstring> quotedCharText(const std::wstring& keyName) {
    if (auto t = eventText(keyName)) return t;
    const std::wstring n = normalize(keyName);
    if (n == L"RET") return std::wstring(L"\r");
    if (n == L"ESC") return std::wstring(1, L'\x1b');
    if (n == L"DEL") return std::wstring(1, L'\x7f');
    if (n.size() == 3 && n[0] == L'C' && n[1] == L'-') {
        const wchar_t c = n[2];
        if (c >= L'a' && c <= L'z') return std::wstring(1, static_cast<wchar_t>(c - L'a' + 1));
        if (c >= L'@' && c <= L'_') return std::wstring(1, static_cast<wchar_t>(c - L'@'));
    }
    return std::nullopt;
}

bool isEscapeKey(const std::wstring& keyName) { return normalize(keyName) == L"ESC"; }

bool endsQuotedNumber(const std::wstring& keyName) {
    const std::wstring n = normalize(keyName);
    return n == L"RET";  // Emacs の read-quoted-char は RET だけを捨てる（SPC はほかの打と同じに、その打として処理する）
}

bool isQuitKey(const std::wstring& keyName) {
    return normalize(keyName) == L"C-g";
}

std::wstring fromText(const std::wstring& text) {
    if (text == L" ") return L"SPC";
    return text;
}


std::optional<int> eventDigit(const std::wstring& keyName) {
    auto k = parse(normalize(keyName));
    if (!k || k->base.size() != 1 || k->base[0] < L'0' || k->base[0] > L'9') return std::nullopt;
    return k->base[0] - L'0';
}

std::wstring prefixArgumentEcho(bool hasDigits, bool negative, long long value) {
    if (hasDigits || negative) return L"C-u " + std::wstring(negative ? L"-" : L"") + (hasDigits ? std::to_wstring(value) : std::wstring());
    std::wstring s = L"C-u";
    for (long long v = value; v > 4; v /= 4) s += L" C-u";
    return s;
}

std::wstring withMeta(const std::wstring& keyName) {
    auto k = parse(keyName);
    if (!k) return L"M-" + keyName;
    k->meta = true;
    return format(*k);
}

} // namespace nem::core::key
