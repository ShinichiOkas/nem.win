// NemCore: キー名 → 端末へ送るバイト列（terminal.md §7.2・§7.3・§7.5、keys.md の表記）。
#include "TerminalKeys.h"

#include <string>

namespace nem {

namespace {

void appendUtf8(std::string& out, char32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// UTF-16 → UTF-8（孤立したサロゲートは U+FFFD）。
std::string toUtf8(std::wstring_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char32_t cp = static_cast<char32_t>(static_cast<unsigned short>(s[i]));
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 < s.size()) {
                char32_t lo = static_cast<char32_t>(static_cast<unsigned short>(s[i + 1]));
                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    ++i;
                } else {
                    cp = 0xFFFD;
                }
            } else {
                cp = 0xFFFD;
            }
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        appendUtf8(out, cp);
    }
    return out;
}

struct Mods {
    bool ctrl = false;
    bool meta = false;
    bool shift = false;
    bool super = false;
};

// 前置き（C- M- S- s-）を剥がす。残りが空になる剥がし方はしない（`C--` の基は `-`）。
std::wstring_view stripMods(std::wstring_view key, Mods& m) {
    for (;;) {
        if (key.size() <= 2 || key[1] != L'-') return key;
        switch (key[0]) {
        case L'C': m.ctrl = true; break;
        case L'M': m.meta = true; break;
        case L'S': m.shift = true; break;
        case L's': m.super = true; break;
        default: return key;
        }
        key.remove_prefix(2);
    }
}

bool isNamed(std::wstring_view base) {
    // `<` の 1 文字は文字（terminal.md §7.2 の注: nem.mac のバグはまねない）
    return base.size() >= 3 && base.front() == L'<' && base.back() == L'>';
}

// CSI の終端で表す名前キー（矢印・Home・End・F1〜F4）。0 なら該当なし。
char csiFinal(std::wstring_view base, bool& ss3Unmodified) {
    ss3Unmodified = false;
    if (base == L"<up>") return 'A';
    if (base == L"<down>") return 'B';
    if (base == L"<right>") return 'C';
    if (base == L"<left>") return 'D';
    if (base == L"<home>") return 'H';
    if (base == L"<end>") return 'F';
    ss3Unmodified = true; // F1〜F4 は修飾なしなら常に SS3
    if (base == L"<f1>") return 'P';
    if (base == L"<f2>") return 'Q';
    if (base == L"<f3>") return 'R';
    if (base == L"<f4>") return 'S';
    ss3Unmodified = false;
    return 0;
}

// `~` で終わる名前キーの番号。0 なら該当なし。
int tildeNumber(std::wstring_view base) {
    if (base == L"<insert>") return 2;
    if (base == L"<deletechar>") return 3;
    if (base == L"<prior>") return 5;
    if (base == L"<next>") return 6;
    if (base == L"<f5>") return 15;
    if (base == L"<f6>") return 17;
    if (base == L"<f7>") return 18;
    if (base == L"<f8>") return 19;
    if (base == L"<f9>") return 20;
    if (base == L"<f10>") return 21;
    if (base == L"<f11>") return 23;
    if (base == L"<f12>") return 24;
    return 0;
}

// C-<基> の 1 バイト。無ければ -1。
int ctrlByte(std::wstring_view base) {
    if (base == L"SPC" || base == L"@") return 0x00;
    if (base.size() != 1) return -1;
    wchar_t c = base[0];
    if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z')) return c & 0x1F;
    switch (c) {
    case L'[': return 0x1B;
    case L'\\': return 0x1C;
    case L']': return 0x1D;
    case L'^': return 0x1E;
    case L'_': case L'/': return 0x1F;
    default: return -1; // C-<数字>・ほかの記号は送れない
    }
}

// 修飾なしの RET/TAB/DEL/ESC/SPC。無ければ -1。
int plainSpecial(std::wstring_view base) {
    if (base == L"RET") return 0x0D;
    if (base == L"TAB") return 0x09;
    if (base == L"DEL") return 0x7F;
    if (base == L"ESC") return 0x1B;
    if (base == L"SPC") return 0x20;
    return -1;
}

} // namespace

std::optional<std::string> terminalKeyBytes(std::wstring_view key, bool appCursor) {
    if (key.empty()) return std::nullopt;
    Mods m;
    std::wstring_view base = stripMods(key, m);
    if (m.super) return std::nullopt;

    // ---- 名前キー ----
    if (isNamed(base)) {
        if (base == L"<backtab>") {
            if (m.ctrl || m.meta || m.shift) return std::nullopt;
            return std::string("\x1b[Z");
        }
        const int mod = 1 + (m.shift ? 1 : 0) + (m.meta ? 2 : 0) + (m.ctrl ? 4 : 0);
        bool ss3;
        if (char f = csiFinal(base, ss3); f != 0) {
            std::string s;
            if (mod == 1) {
                s = (ss3 || appCursor) ? "\x1bO" : "\x1b[";
            } else {
                s = "\x1b[1;" + std::to_string(mod);
            }
            s.push_back(f);
            return s;
        }
        if (int n = tildeNumber(base); n != 0) {
            std::string s = "\x1b[" + std::to_string(n);
            if (mod != 1) s += ";" + std::to_string(mod);
            s.push_back('~');
            return s;
        }
        return std::nullopt; // <help>・<f13> 以上など
    }

    // ---- RET・TAB・DEL・ESC・SPC ----
    if (int b = plainSpecial(base); b >= 0) {
        std::string s;
        if (m.ctrl) {
            if (base == L"SPC") b = 0x00;        // C-SPC
            else if (base == L"ESC") b = 0x1B;   // ESC の修飾は無視
            else return std::nullopt;             // C-RET・C-TAB・C-DEL は表に無い
        } else if (m.shift) {
            if (base == L"RET" && !m.meta) return std::string("\x1b\r"); // S-RET
            if (base != L"ESC") return std::nullopt;                       // S-TAB は <backtab> として届く
        }
        if (m.meta) s.push_back('\x1b');
        s.push_back(static_cast<char>(b));
        return s;
    }

    // ---- 文字（と文字列） ----
    if (m.ctrl) {
        // W-22: C-S-<文字> は Shift を落として C-<文字>
        int b = ctrlByte(base);
        if (b < 0) return std::nullopt;
        std::string s;
        if (m.meta) s.push_back('\x1b');
        s.push_back(static_cast<char>(b));
        return s;
    }
    // S-<文字> は Shift が文字に畳まれている前提で、文字そのもの
    std::string s;
    if (m.meta) s.push_back('\x1b');
    s += toUtf8(base);
    return s;
}

std::string terminalStringBytes(std::wstring_view text) { return toUtf8(text); }

std::string terminalPasteBytes(std::wstring_view text, bool bracketed) {
    std::wstring body;
    body.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        wchar_t c = text[i];
        if (c == L'\r') {
            body.push_back(L'\r');
            if (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
        } else if (c == L'\n') {
            body.push_back(L'\r');
        } else {
            body.push_back(c);
        }
    }
    // 貼り付けの終わりの列を本文に含められると、続きが打鍵として扱われる（terminal §7.5 の 3。xterm の disallowedPasteControls・AD-4）。
    // 取り除いた跡でまた現れても残らないよう、残らなくなるまで繰り返す。2004 が off のときは変えない（端末へそのまま送る）
    if (bracketed) {
        static const std::wstring kPasteEnd = L"\x1b[201~";
        for (size_t at = body.find(kPasteEnd); at != std::wstring::npos;
             at = body.find(kPasteEnd, at >= kPasteEnd.size() ? at - (kPasteEnd.size() - 1) : 0))
            body.erase(at, kPasteEnd.size());
    }
    std::string out;
    if (bracketed) out += "\x1b[200~";
    out += toUtf8(body);
    if (bracketed) out += "\x1b[201~";
    return out;
}

} // namespace nem
