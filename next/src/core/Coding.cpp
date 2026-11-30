// NemCore: 文字コードと改行の実装（files-state.md §3.1〜§3.3・§3.6）。
// CP932 は Windows の表（MultiByteToWideChar／WideCharToMultiByte の 932。W-14）。
#include "nem/core/Coding.h"
#include "nem/Base.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>

namespace nem::core {

namespace {

std::wstring lowerAscii(std::wstring s) {
    for (auto& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

bool endsWith(const std::wstring& s, const std::wstring& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// MultiByteToWideChar で厳密に読む（不正なバイト列があれば nullopt）。
std::optional<std::wstring> strictDecode(UINT codePage, const unsigned char* data, size_t size) {
    if (size == 0) return std::wstring();
    if (size > static_cast<size_t>(INT32_MAX)) return std::nullopt;
    const int n = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS,
                                      reinterpret_cast<const char*>(data), static_cast<int>(size), nullptr, 0);
    if (n <= 0) return std::nullopt;
    std::wstring out(static_cast<size_t>(n), L'\0');
    const int m = MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS,
                                      reinterpret_cast<const char*>(data), static_cast<int>(size), out.data(), n);
    if (m <= 0) return std::nullopt;
    out.resize(static_cast<size_t>(m));
    return out;
}

// 1 つの文字（UTF-16 の 1 単位か代用対の 2 単位）の長さ。
size_t charUnits(const std::wstring& s, size_t i) {
    if (i + 1 < s.size() && s[i] >= 0xD800 && s[i] <= 0xDBFF && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) return 2;
    return 1;
}

} // namespace

// ---- FileCoding ----

std::wstring FileCoding::codingName() const {
    return encoding == Encoding::Utf8 ? L"utf-8" : L"cp932";
}

std::wstring FileCoding::eolName() const {
    return lineEnding == LineEnding::Lf ? L"lf" : L"crlf";
}

std::wstring FileCoding::name() const {
    std::wstring n = codingName();
    if (encoding == Encoding::Utf8 && bom) n += L"-with-signature";
    n += (lineEnding == LineEnding::Lf) ? L"-unix" : L"-dos";
    return n;
}

std::wstring FileCoding::modelineMark() const {
    std::wstring m = (encoding == Encoding::Utf8) ? L"U" : L"S";
    m += (lineEnding == LineEnding::Lf) ? L":" : L"\\";
    return m;
}

// ---- 読む ----

std::optional<std::wstring> strictDecodeUtf8(const unsigned char* data, size_t size) {
    return strictDecode(CP_UTF8, data, size);
}

std::optional<std::wstring> strictDecodeCp932(const unsigned char* data, size_t size) {
    return strictDecode(932, data, size);
}

LineEnding normalizeLineEndings(std::wstring& text) {
    if (text.find(L"\r\n") == std::wstring::npos) return LineEnding::Lf;
    std::wstring out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') continue; // CR LF の CR を落とす
        out.push_back(text[i]);
    }
    text = std::move(out);
    return LineEnding::Crlf;
}

DecodeResult decodeFileBytes(const std::vector<unsigned char>& bytes, std::optional<Encoding> forced) {
    const unsigned char* data = bytes.data();
    size_t size = bytes.size();
    bool bom = false;

    // 1. BOM（cp932 を指定して読み直すときは見ない）
    if (!(forced.has_value() && *forced == Encoding::Cp932)) {
        if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) {
            bom = true;
            data += 3;
            size -= 3;
        }
    }

    // 2. 文字コード: 指定が無ければ UTF-8 → CP932
    std::optional<std::wstring> text;
    Encoding enc = Encoding::Utf8;
    if (!forced.has_value() || *forced == Encoding::Utf8) {
        text = strictDecodeUtf8(data, size);
        enc = Encoding::Utf8;
    }
    if (!text.has_value() && (!forced.has_value() || *forced == Encoding::Cp932)) {
        text = strictDecodeCp932(data, size);
        enc = Encoding::Cp932;
    }
    if (!text.has_value()) {
        throw NemError(L"文字コードが読めません（utf-8・cp932 のどれでもない）");
    }

    // 3. 改行
    DecodeResult r;
    r.text = std::move(*text);
    r.coding.encoding = enc;
    r.coding.lineEnding = normalizeLineEndings(r.text);
    // 4. CP932 なら bom = false
    r.coding.bom = (enc == Encoding::Utf8) ? bom : false;
    return r;
}

// ---- 書く ----

std::optional<std::vector<unsigned char>> encodeCp932(const std::wstring& text, std::wstring* badChar) {
    std::vector<unsigned char> out;
    if (text.empty()) return out;
    if (text.size() > static_cast<size_t>(INT32_MAX)) return std::nullopt;
    BOOL usedDefault = FALSE;
    const int n = WideCharToMultiByte(932, WC_NO_BEST_FIT_CHARS, text.data(), static_cast<int>(text.size()),
                                      nullptr, 0, nullptr, &usedDefault);
    if (n <= 0 || usedDefault) {
        // 最初の表せない文字を探す（1 文字ずつ試す）
        if (badChar) {
            badChar->clear();
            for (size_t i = 0; i < text.size();) {
                const size_t u = charUnits(text, i);
                BOOL bad = FALSE;
                const int k = WideCharToMultiByte(932, WC_NO_BEST_FIT_CHARS, text.data() + i, static_cast<int>(u),
                                                  nullptr, 0, nullptr, &bad);
                if (k <= 0 || bad) {
                    *badChar = text.substr(i, u);
                    break;
                }
                i += u;
            }
        }
        return std::nullopt;
    }
    out.resize(static_cast<size_t>(n));
    const int m = WideCharToMultiByte(932, WC_NO_BEST_FIT_CHARS, text.data(), static_cast<int>(text.size()),
                                      reinterpret_cast<char*>(out.data()), n, nullptr, &usedDefault);
    if (m <= 0 || usedDefault) return std::nullopt;
    out.resize(static_cast<size_t>(m));
    return out;
}

std::vector<unsigned char> encodeFileBytes(const std::wstring& text, const FileCoding& coding) {
    // 改行を戻す
    std::wstring body;
    if (coding.lineEnding == LineEnding::Crlf) {
        body.reserve(text.size() + text.size() / 16);
        for (wchar_t c : text) {
            if (c == L'\n') body += L"\r\n";
            else body.push_back(c);
        }
    } else {
        body = text;
    }

    std::vector<unsigned char> out;
    if (coding.encoding == Encoding::Cp932) {
        std::wstring bad;
        auto bytes = encodeCp932(body, &bad);
        if (!bytes.has_value()) {
            throw NemError(L"cp932 で表せない文字があります（" + bad +
                           L"）。M-x set-buffer-file-coding-system で utf-8 にしてください");
        }
        return *bytes;
    }

    if (coding.bom) {
        out.push_back(0xEF);
        out.push_back(0xBB);
        out.push_back(0xBF);
    }
    if (!body.empty()) {
        if (body.size() > static_cast<size_t>(INT32_MAX)) throw NemError(L"文字列が大きすぎます");
        const int n = WideCharToMultiByte(CP_UTF8, 0, body.data(), static_cast<int>(body.size()), nullptr, 0, nullptr, nullptr);
        // 符号化できないときは誤りにする（空や BOM だけの中身で元を置き換えない）
        if (n <= 0) throw NemError(L"utf-8 にできません（保存していません）");
        const size_t head = out.size();
        out.resize(head + static_cast<size_t>(n));
        if (WideCharToMultiByte(CP_UTF8, 0, body.data(), static_cast<int>(body.size()),
                                reinterpret_cast<char*>(out.data() + head), n, nullptr, nullptr) != n)
            throw NemError(L"utf-8 にできません（保存していません）");
    }
    return out;
}

// ---- 名前（§3.6） ----

ParsedCodingName parseCodingName(const std::wstring& value) {
    std::wstring s = lowerAscii(value);
    ParsedCodingName p{Encoding::Utf8, false, std::nullopt};

    if (endsWith(s, L"-unix")) {
        p.lineEnding = LineEnding::Lf;
        s.erase(s.size() - 5);
    } else if (endsWith(s, L"-dos")) {
        p.lineEnding = LineEnding::Crlf;
        s.erase(s.size() - 4);
    }
    if (endsWith(s, L"-with-signature")) {
        p.bom = true;
        s.erase(s.size() - 15);
    }

    if (s == L"utf-8") {
        p.encoding = Encoding::Utf8;
    } else if (s == L"cp932" || s == L"sjis" || s == L"shift_jis" || s == L"shift-jis" || s == L"windows-31j") {
        p.encoding = Encoding::Cp932;
        if (p.bom) throw NemError(L"-with-signature（BOM）は utf-8 だけ: " + value);
    } else {
        throw NemError(L"文字コードは utf-8・utf-8-with-signature・cp932 のどれか（末尾に -unix・-dos を付けてよい）: " + value);
    }
    return p;
}

LineEnding parseEolName(const std::wstring& value) {
    const std::wstring s = lowerAscii(value);
    if (s == L"lf" || s == L"unix") return LineEnding::Lf;
    if (s == L"crlf" || s == L"dos") return LineEnding::Crlf;
    throw NemError(L"改行は lf・crlf のどれか: " + value);
}

std::vector<std::wstring> codingNameCandidates() {
    return {L"utf-8", L"utf-8-with-signature", L"cp932",
            L"utf-8-unix", L"utf-8-dos",
            L"utf-8-with-signature-unix", L"utf-8-with-signature-dos",
            L"cp932-unix", L"cp932-dos"};
}

} // namespace nem::core
