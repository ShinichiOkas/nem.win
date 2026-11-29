// NemCore: キー名の文法（keys.md §1〜§2）の実装。
#include "NemCore/KeyName.h"

#include <array>
#include <string_view>

namespace nem::key {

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

// 書記素 1 つか（簡易: UTF-16 の 1 単位、またはサロゲートペア 1 組）。
bool isSingleGrapheme(const std::wstring& s) {
    if (s.size() == 1) return true;
    if (s.size() == 2) {
        wchar_t hi = s[0], lo = s[1];
        return hi >= 0xD800 && hi <= 0xDBFF && lo >= 0xDC00 && lo <= 0xDFFF;
    }
    return false;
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
    while (pos + 2 < keyName.size() || (pos + 2 == keyName.size() && false)) {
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

std::wstring withMeta(const std::wstring& keyName) {
    auto k = parse(keyName);
    if (!k) return L"M-" + keyName;
    k->meta = true;
    return format(*k);
}

} // namespace nem::key
