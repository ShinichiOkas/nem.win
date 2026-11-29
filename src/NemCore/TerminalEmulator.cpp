// NemCore: 端末エミュレータ（terminal.md §3・§8.1）。Win32 の窓・描画には依存しない。
// 文字種の判定だけ OS の ICU（icu.dll・W-13）を使う。
#include "NemCore/TerminalEmulator.h"

#include <icu.h>

#include <algorithm>
#include <cstdio>

namespace nem {

namespace {

constexpr int kMaxParam = 100000;
constexpr size_t kMaxParams = 32;
constexpr size_t kMaxOsc = 4096;
constexpr size_t kMaxExtPool = 1000000;

void appendUtf16(std::wstring& s, char32_t cp) {
    if (cp >= 0x10000) {
        cp -= 0x10000;
        s.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
        s.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
    } else {
        s.push_back(static_cast<wchar_t>(cp));
    }
}

// 題名用の UTF-8 → UTF-16（不正は U+FFFD）。
std::wstring utf8ToWide(const std::string& in) {
    std::wstring out;
    size_t i = 0;
    while (i < in.size()) {
        unsigned char b = static_cast<unsigned char>(in[i]);
        char32_t cp = 0xFFFD;
        size_t need = 0;
        char32_t minv = 0;
        if (b < 0x80) { cp = b; ++i; appendUtf16(out, cp); continue; }
        if (b >= 0xC2 && b <= 0xDF) { cp = b & 0x1F; need = 1; minv = 0x80; }
        else if (b >= 0xE0 && b <= 0xEF) { cp = b & 0x0F; need = 2; minv = 0x800; }
        else if (b >= 0xF0 && b <= 0xF4) { cp = b & 0x07; need = 3; minv = 0x10000; }
        else { ++i; appendUtf16(out, 0xFFFD); continue; }
        ++i;
        bool ok = true;
        for (size_t k = 0; k < need; ++k) {
            if (i >= in.size() || (static_cast<unsigned char>(in[i]) & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (static_cast<unsigned char>(in[i]) & 0x3F);
            ++i;
        }
        if (!ok || cp < minv || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        appendUtf16(out, cp);
    }
    return out;
}

uint64_t packStyle(const TermStyle& s) {
    uint64_t fg = (static_cast<uint64_t>(s.fg.kind) << 24) | (s.fg.value & 0xFFFFFFu);
    uint64_t bg = (static_cast<uint64_t>(s.bg.kind) << 24) | (s.bg.value & 0xFFFFFFu);
    return (fg << 32) | (bg << 6) | (s.attrs & 0x3Fu);
}

bool isCombining(char32_t cp) {
    if (cp == 0x200D || (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0x1F3FB && cp <= 0x1F3FF)) return true;
    int8_t t = u_charType(static_cast<UChar32>(cp));
    return t == U_NON_SPACING_MARK || t == U_ENCLOSING_MARK || t == U_COMBINING_SPACING_MARK;
}

bool isWide(char32_t cp) {
    struct Range { char32_t lo, hi; };
    static constexpr Range kWide[] = {
        {0x1100, 0x115F}, {0x2E80, 0x303E}, {0x3041, 0x33FF}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF},
        {0xA000, 0xA4CF}, {0xA960, 0xA97F}, {0xAC00, 0xD7A3}, {0xF900, 0xFAFF}, {0xFE10, 0xFE19},
        {0xFE30, 0xFE6F}, {0xFF00, 0xFF60}, {0xFFE0, 0xFFE6}, {0x1F300, 0x1F64F}, {0x1F900, 0x1F9FF},
        {0x20000, 0x2FFFD}, {0x30000, 0x3FFFD},
    };
    for (const Range& r : kWide) {
        if (cp >= r.lo && cp <= r.hi) return true;
    }
    // U+1100 以上で絵文字表示の性質を持つもの
    return cp >= 0x1100 && u_hasBinaryProperty(static_cast<UChar32>(cp), UCHAR_EMOJI_PRESENTATION) != 0;
}

} // namespace

int termCharWidth(char32_t cp) {
    if (cp < 0x300) return 1;
    if (isCombining(cp)) return 0;
    return isWide(cp) ? 2 : 1;
}

// ---- 構築・初期化 ----

TerminalEmulator::TerminalEmulator(int cols, int rows)
    : cols_(std::max(2, cols)), rows_(std::max(1, rows)) {
    styles_.push_back(TermStyle{});
    styleIndex_[packStyle(TermStyle{})] = 0;
    grid_.assign(static_cast<size_t>(rows_), TermRow(static_cast<size_t>(cols_)));
    top_ = 0;
    bottom_ = rows_ - 1;
}

void TerminalEmulator::reset() {
    grid_.assign(static_cast<size_t>(rows_), TermRow(static_cast<size_t>(cols_)));
    savedMain_.clear();
    row_ = 0;
    col_ = 0;
    pendingWrap_ = false;
    cursorVisible_ = true;
    top_ = 0;
    bottom_ = rows_ - 1;
    cur_ = TermStyle{};
    style_ = 0;
    saved_ = SavedCursor{};
    modes_ = TermModes{};
    state_ = State::Ground;
    utf8Need_ = 0;
}

uint32_t TerminalEmulator::internStyle(const TermStyle& s) {
    uint64_t key = packStyle(s);
    auto it = styleIndex_.find(key);
    if (it != styleIndex_.end()) return it->second;
    uint32_t id = static_cast<uint32_t>(styles_.size());
    styles_.push_back(s);
    styleIndex_[key] = id;
    return id;
}

uint32_t TerminalEmulator::eraseStyle() {
    if (cur_.bg.kind == TermColor::Default) return 0;
    TermStyle s;
    s.bg = cur_.bg;
    return internStyle(s);
}

TermCell TerminalEmulator::blankCell(uint32_t style) const {
    TermCell c;
    c.style = style;
    return c;
}

TermRow TerminalEmulator::blankRow() const {
    TermRow r;
    fillRow(r);
    return r;
}

void TerminalEmulator::fillRow(TermRow& r) const {
    // const メソッドから eraseStyle（表への登録がある）を呼べないので、背景だけ直接引く。
    uint32_t st = 0;
    if (cur_.bg.kind != TermColor::Default) {
        TermStyle s;
        s.bg = cur_.bg;
        auto it = styleIndex_.find(packStyle(s));
        st = (it != styleIndex_.end()) ? it->second : 0;
    }
    r.assign(static_cast<size_t>(cols_), blankCell(st));
}

bool TerminalEmulator::rowUsed(const TermRow& r) const {
    for (const TermCell& c : r) {
        if (c.ch != U' ' || c.ext != 0) return true;
        const TermStyle& s = style(c.style);
        if (s.bg.kind != TermColor::Default || (s.attrs & (TermInverse | TermUnderline))) return true;
    }
    return false;
}

// ---- 読み出し ----

std::wstring TerminalEmulator::rowText(const TermRow& row, int keepThrough) const {
    int last = -1;
    for (int i = static_cast<int>(row.size()) - 1; i >= 0; --i) {
        const TermCell& c = row[static_cast<size_t>(i)];
        bool used = c.ch != U' ' || c.ext != 0;
        if (!used) {
            const TermStyle& s = style(c.style);
            used = s.bg.kind != TermColor::Default || (s.attrs & (TermInverse | TermUnderline)) != 0;
        }
        if (used) { last = i; break; }
    }
    last = std::max(last, std::min(keepThrough, static_cast<int>(row.size()) - 1));
    std::wstring out;
    for (int i = 0; i <= last; ++i) {
        const TermCell& c = row[static_cast<size_t>(i)];
        if (c.width == 0) continue;
        appendUtf16(out, c.ch == 0 ? U' ' : c.ch);
        if (c.ext != 0 && c.ext <= extPool_.size()) {
            for (char32_t e : extPool_[c.ext - 1]) appendUtf16(out, e);
        }
    }
    return out;
}

std::vector<std::wstring> TerminalEmulator::screenLines() const {
    std::vector<std::wstring> out;
    out.reserve(grid_.size());
    for (const TermRow& r : grid_) out.push_back(rowText(r));
    return out;
}

std::wstring TerminalEmulator::title() const { return utf8ToWide(title_); }

// ---- 入力の解析 ----

std::string TerminalEmulator::feed(std::string_view bytes) {
    for (char ch : bytes) step(static_cast<uint8_t>(ch));
    std::string out;
    out.swap(response_);
    return out;
}

void TerminalEmulator::step(uint8_t b) {
    switch (state_) {
    case State::Ground: ground(b); break;
    case State::Esc: escape(b); break;
    case State::EscSkip: state_ = State::Ground; break; // 文字集合の指定などの 1 文字を読み捨てる
    case State::Csi: csiByte(b); break;
    case State::Osc: oscByte(b); break;
    case State::OscEsc:
        if (b == '\\') {
            oscDispatch(false);
            state_ = State::Ground;
        } else {
            oscDispatch(false);
            state_ = State::Esc;
            escape(b);
        }
        break;
    case State::Str:
        if (b == 0x07) state_ = State::Ground;
        else if (b == 0x1B) state_ = State::StrEsc;
        break;
    case State::StrEsc:
        if (b == '\\') {
            state_ = State::Ground;
        } else {
            state_ = State::Esc;
            escape(b);
        }
        break;
    }
}

void TerminalEmulator::ground(uint8_t b) {
    if (utf8Need_ > 0) {
        if ((b & 0xC0) == 0x80) {
            utf8Cp_ = (utf8Cp_ << 6) | (b & 0x3F);
            if (--utf8Need_ == 0) {
                char32_t cp = utf8Cp_;
                if (cp < utf8Min_ || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
                putChar(cp);
            }
            return;
        }
        // 途中で切れた列。不正として U+FFFD を出し、この 1 バイトを読み直す。
        utf8Need_ = 0;
        putChar(0xFFFD);
    }
    if (b < 0x20) {
        if (b == 0x1B) { state_ = State::Esc; return; }
        c0(b);
        return;
    }
    if (b < 0x80) {
        if (b == 0x7F) return;
        putChar(b);
        return;
    }
    if (b >= 0xC2 && b <= 0xDF) { utf8Need_ = 1; utf8Cp_ = b & 0x1F; utf8Min_ = 0x80; }
    else if (b >= 0xE0 && b <= 0xEF) { utf8Need_ = 2; utf8Cp_ = b & 0x0F; utf8Min_ = 0x800; }
    else if (b >= 0xF0 && b <= 0xF4) { utf8Need_ = 3; utf8Cp_ = b & 0x07; utf8Min_ = 0x10000; }
    else putChar(0xFFFD);
}

void TerminalEmulator::c0(uint8_t b) {
    switch (b) {
    case 0x08:
        if (col_ > 0) --col_;
        pendingWrap_ = false;
        break;
    case 0x09:
        col_ = std::min(((col_ / 8) + 1) * 8, cols_ - 1);
        break;
    case 0x0A:
    case 0x0B:
    case 0x0C:
        linefeed();
        break;
    case 0x0D:
        col_ = 0;
        pendingWrap_ = false;
        break;
    default:
        break; // BEL を含め無視
    }
}

void TerminalEmulator::escape(uint8_t b) {
    switch (b) {
    case '[':
        state_ = State::Csi;
        params_.clear();
        curParam_ = -1;
        priv_ = 0;
        inter_ = 0;
        return;
    case ']':
        state_ = State::Osc;
        oscBuf_.clear();
        return;
    case 'P': case 'X': case '^': case '_':
        state_ = State::Str;
        return;
    case '(': case ')': case '*': case '+':
        state_ = State::EscSkip;
        return;
    case 0x1B:
        return; // ESC ESC: 次を待つ
    default:
        break;
    }
    if (b < 0x20) { c0(b); return; } // ESC の途中の C0 はその場で実行して続ける
    state_ = State::Ground;
    switch (b) {
    case '7': saveCursor(); break;
    case '8': restoreCursor(); break;
    case 'D': linefeed(); break;
    case 'E': col_ = 0; linefeed(); break;
    case 'M': reverseIndex(); break;
    case 'c': reset(); break;
    default:
        if (b >= 0x20 && b <= 0x2F) state_ = State::EscSkip; // ESC # 8 など
        break;
    }
}

void TerminalEmulator::csiByte(uint8_t b) {
    if (b < 0x20) {
        if (b == 0x1B) { state_ = State::Esc; return; }
        if (b == 0x18 || b == 0x1A) { state_ = State::Ground; return; }
        c0(b); // CSI の途中の C0 はその場で実行（xterm と同じ）
        return;
    }
    if (b >= '0' && b <= '9') {
        int v = (curParam_ < 0 ? 0 : curParam_) * 10 + (b - '0');
        curParam_ = std::min(v, kMaxParam);
        return;
    }
    if (b == ';' || b == ':') { // ':' も ';' と同じに読む
        if (params_.size() < kMaxParams) params_.push_back(curParam_);
        curParam_ = -1;
        return;
    }
    if (b >= 0x3C && b <= 0x3F) { // < = > ?
        if (params_.empty() && curParam_ < 0 && priv_ == 0) priv_ = b;
        return;
    }
    if (b >= 0x20 && b <= 0x2F) { inter_ = b; return; }
    if (b >= 0x40 && b <= 0x7E) {
        if (!params_.empty() || curParam_ >= 0) {
            if (params_.size() < kMaxParams) params_.push_back(curParam_);
        }
        csiDispatch(b);
        if (state_ == State::Csi) state_ = State::Ground;
        return;
    }
    // 0x7F・0x80 以上は無視
}

int TerminalEmulator::p(size_t i, int def) const {
    if (i >= params_.size() || params_[i] < 0) return def;
    return (params_[i] == 0 && def == 1) ? 1 : params_[i];
}

int TerminalEmulator::p0(size_t i) const {
    return (i < params_.size() && params_[i] >= 0) ? params_[i] : 0;
}

void TerminalEmulator::csiDispatch(uint8_t f) {
    if (priv_ == '?') {
        if (inter_ == 0 && (f == 'h' || f == 'l')) privateMode(f == 'h');
        return;
    }
    if (priv_ != 0 || inter_ != 0) {
        if (priv_ == '>' && inter_ == 0 && f == 'c') respond("\x1b[>0;10;1c"); // 二次 DA
        return;
    }
    const int regionHeight = bottom_ - top_ + 1;
    switch (f) {
    case '@': insertChars(p(0)); break;
    case 'A': moveTo(row_ - p(0), col_); break;
    case 'B': case 'e': moveTo(row_ + p(0), col_); break;
    case 'C': case 'a': moveTo(row_, col_ + p(0)); break;
    case 'D': moveTo(row_, col_ - p(0)); break;
    case 'E': moveTo(row_ + p(0), 0); break;
    case 'F': moveTo(row_ - p(0), 0); break;
    case 'G': case '`': moveTo(row_, p(0) - 1); break;
    case 'H': case 'f': moveTo(p(0) - 1, p(1) - 1); break;
    case 'J': eraseDisplay(p0(0)); break;
    case 'K': eraseLine(p0(0)); break;
    case 'L':
        if (row_ >= top_ && row_ <= bottom_) {
            int n = std::min(p(0), bottom_ - row_ + 1);
            for (int i = 0; i < n; ++i) {
                grid_.erase(grid_.begin() + bottom_);
                grid_.insert(grid_.begin() + row_, blankRow());
            }
        }
        break;
    case 'M':
        if (row_ >= top_ && row_ <= bottom_) {
            int n = std::min(p(0), bottom_ - row_ + 1);
            for (int i = 0; i < n; ++i) {
                grid_.erase(grid_.begin() + row_);
                grid_.insert(grid_.begin() + bottom_, blankRow());
            }
        }
        break;
    case 'P': deleteChars(p(0)); break;
    case 'S': scrollUp(std::min(p(0), regionHeight)); break;
    case 'T': scrollDown(std::min(p(0), regionHeight)); break;
    case 'X': eraseRange(row_, col_, col_ + p(0)); break;
    case 'd': moveTo(p(0) - 1, col_); break;
    case 'h': case 'l':
        for (size_t i = 0; i < params_.size(); ++i) {
            if (params_[i] == 4) modes_.insertMode = (f == 'h');
        }
        break;
    case 'm': sgr(); break;
    case 'n': {
        int v = p0(0);
        if (v == 5) {
            respond("\x1b[0n");
        } else if (v == 6) {
            respond("\x1b[" + std::to_string(row_ + 1) + ";" + std::to_string(col_ + 1) + "R");
        }
        break;
    }
    case 'c':
        if (p0(0) == 0) respond("\x1b[?62;22c");
        break;
    case 'r': {
        int t = p(0, 1);
        int bt = p(1, rows_);
        if (t >= 1 && bt <= rows_ && t < bt) {
            top_ = t - 1;
            bottom_ = bt - 1;
            moveTo(0, 0);
        }
        break;
    }
    case 's': saveCursor(); break;
    case 'u': restoreCursor(); break;
    default:
        break; // 未対応は黙って捨てる
    }
}

void TerminalEmulator::privateMode(bool on) {
    for (size_t i = 0; i < params_.size(); ++i) {
        int m = params_[i];
        switch (m) {
        case 1: modes_.appCursor = on; break;
        case 7: modes_.autoWrap = on; break;
        case 25: cursorVisible_ = on; break;
        case 47: case 1047: setAltScreen(on, false); break;
        case 1049: setAltScreen(on, true); break;
        case 1000: case 1002: case 1003:
            modes_.mouseTracking = on ? m : (modes_.mouseTracking == m ? 0 : modes_.mouseTracking);
            break;
        case 1006: modes_.mouseSgr = on; break;
        case 1007: modes_.alternateScroll = on; break;
        case 2004: modes_.bracketedPaste = on; break;
        default: break; // 1004・2026・9001 など未対応は無視
        }
    }
}

void TerminalEmulator::sgr() {
    if (params_.empty()) {
        cur_ = TermStyle{};
        applyStyle();
        return;
    }
    auto at = [&](size_t k) -> int { return (k < params_.size() && params_[k] > 0) ? params_[k] : 0; };
    auto clamp255 = [](int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); };
    // 38/48 の続き。i は 38/48 の位置。読んだ最後の位置へ進める。
    auto extended = [&](size_t& i, TermColor& c) {
        if (i + 1 >= params_.size()) { i = params_.size(); return; }
        int mode = params_[i + 1];
        if (mode == 5) {
            if (i + 2 < params_.size()) {
                c.kind = TermColor::Palette;
                c.value = static_cast<uint32_t>(clamp255(at(i + 2)));
            }
            i += 2;
        } else if (mode == 2) {
            size_t k = i + 2;
            if (k < params_.size() && params_[k] < 0 && params_.size() >= i + 6) ++k; // 色空間の欄が空（38:2::r:g:b）
            c.kind = TermColor::Rgb;
            c.value = (static_cast<uint32_t>(clamp255(at(k))) << 16) |
                      (static_cast<uint32_t>(clamp255(at(k + 1))) << 8) |
                      static_cast<uint32_t>(clamp255(at(k + 2)));
            i = k + 2;
        } else {
            i += 1;
        }
    };
    auto palette = [](uint32_t n) { TermColor c; c.kind = TermColor::Palette; c.value = n; return c; };
    for (size_t i = 0; i < params_.size(); ++i) {
        int v = params_[i] < 0 ? 0 : params_[i];
        if (v == 0) cur_ = TermStyle{};
        else if (v == 1) cur_.attrs |= TermBold;
        else if (v == 2) cur_.attrs |= TermDim;
        else if (v == 3) cur_.attrs |= TermItalic;
        else if (v == 4) cur_.attrs |= TermUnderline;
        else if (v == 7) cur_.attrs |= TermInverse;
        else if (v == 9) cur_.attrs |= TermStrike;
        else if (v == 22) cur_.attrs = static_cast<uint16_t>(cur_.attrs & ~(TermBold | TermDim));
        else if (v == 23) cur_.attrs = static_cast<uint16_t>(cur_.attrs & ~TermItalic);
        else if (v == 24) cur_.attrs = static_cast<uint16_t>(cur_.attrs & ~TermUnderline);
        else if (v == 27) cur_.attrs = static_cast<uint16_t>(cur_.attrs & ~TermInverse);
        else if (v == 29) cur_.attrs = static_cast<uint16_t>(cur_.attrs & ~TermStrike);
        else if (v >= 30 && v <= 37) cur_.fg = palette(static_cast<uint32_t>(v - 30));
        else if (v == 38) extended(i, cur_.fg);
        else if (v == 39) cur_.fg = TermColor{};
        else if (v >= 40 && v <= 47) cur_.bg = palette(static_cast<uint32_t>(v - 40));
        else if (v == 48) extended(i, cur_.bg);
        else if (v == 49) cur_.bg = TermColor{};
        else if (v >= 90 && v <= 97) cur_.fg = palette(static_cast<uint32_t>(v - 90 + 8));
        else if (v >= 100 && v <= 107) cur_.bg = palette(static_cast<uint32_t>(v - 100 + 8));
        // 5・6（点滅）・8（隠す）・21・53 などは無視
    }
    applyStyle();
}

// ---- OSC ----

void TerminalEmulator::oscByte(uint8_t b) {
    if (b == 0x07) { oscDispatch(true); state_ = State::Ground; return; }
    if (b == 0x1B) { state_ = State::OscEsc; return; }
    if (b == 0x18 || b == 0x1A) { state_ = State::Ground; return; }
    if (b < 0x20) return;
    if (oscBuf_.size() < kMaxOsc) oscBuf_.push_back(static_cast<char>(b));
}

void TerminalEmulator::oscDispatch(bool bel) {
    size_t semi = oscBuf_.find(';');
    std::string num = oscBuf_.substr(0, semi);
    std::string arg = (semi == std::string::npos) ? std::string() : oscBuf_.substr(semi + 1);
    if (num.empty() || num.size() > 4) return;
    for (char c : num) {
        if (c < '0' || c > '9') return;
    }
    int n = std::stoi(num);
    if (n == 0 || n == 2) {
        title_ = arg;
    } else if (n == 7) {
        cwdUri_ = arg;
    } else if ((n == 10 || n == 11) && arg == "?") {
        uint32_t rgb = (n == 10) ? defaultFg_ : defaultBg_;
        char buf[64];
        std::snprintf(buf, sizeof buf, "\x1b]%d;rgb:%02x%02x/%02x%02x/%02x%02x", n,
                      (rgb >> 16) & 0xFF, (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, (rgb >> 8) & 0xFF,
                      rgb & 0xFF, rgb & 0xFF);
        respond(buf);
        respond(bel ? "\x07" : "\x1b\\");
    }
    // 1・4・8・52・133 などは無視
}

// ---- 文字の書き込み ----

void TerminalEmulator::sanitize(TermRow& r) {
    const size_t n = r.size();
    for (size_t i = 0; i < n; ++i) {
        TermCell& c = r[i];
        if (c.width == 2) {
            if (i + 1 >= n || r[i + 1].width != 0) c = blankCell(c.style);
        } else if (c.width == 0) {
            if (i == 0 || r[i - 1].width != 2) c = blankCell(c.style);
        }
    }
}

void TerminalEmulator::breakWide(TermRow& r, int c) {
    TermCell& cell = r[static_cast<size_t>(c)];
    if (cell.width == 0 && c > 0) {
        r[static_cast<size_t>(c - 1)] = blankCell(r[static_cast<size_t>(c - 1)].style);
    } else if (cell.width == 2 && c + 1 < static_cast<int>(r.size())) {
        r[static_cast<size_t>(c + 1)] = blankCell(r[static_cast<size_t>(c + 1)].style);
    }
}

void TerminalEmulator::writeCell(TermRow& r, int c, char32_t cp, int w) {
    breakWide(r, c);
    if (w == 2) breakWide(r, c + 1);
    TermCell& cell = r[static_cast<size_t>(c)];
    cell.ch = cp;
    cell.ext = 0;
    cell.style = style_;
    cell.width = static_cast<uint8_t>(w);
    if (w == 2) {
        TermCell& tail = r[static_cast<size_t>(c + 1)];
        tail.ch = U' ';
        tail.ext = 0;
        tail.style = style_;
        tail.width = 0;
    }
}

void TerminalEmulator::attachCombining(char32_t cp) {
    int tc = pendingWrap_ ? cols_ - 1 : col_ - 1;
    if (tc < 0) return;
    TermRow& r = grid_[static_cast<size_t>(row_)];
    if (r[static_cast<size_t>(tc)].width == 0 && tc > 0) --tc;
    TermCell& cell = r[static_cast<size_t>(tc)];
    if (extPool_.size() >= kMaxExtPool) return;
    std::u32string s;
    if (cell.ext != 0 && cell.ext <= extPool_.size()) s = extPool_[cell.ext - 1];
    s.push_back(cp);
    extPool_.push_back(std::move(s));
    cell.ext = static_cast<uint32_t>(extPool_.size());
}

void TerminalEmulator::putChar(char32_t cp) {
    int w = termCharWidth(cp);
    if (w == 0) { attachCombining(cp); return; }
    if (pendingWrap_) {
        if (modes_.autoWrap) {
            col_ = 0;
            linefeed(); // pendingWrap_ も解く
        } else {
            col_ = cols_ - 1;
        }
        pendingWrap_ = false;
    }
    if (w == 2 && col_ >= cols_ - 1) {
        if (!modes_.autoWrap) return;
        TermRow& last = grid_[static_cast<size_t>(row_)];
        breakWide(last, cols_ - 1);
        last[static_cast<size_t>(cols_ - 1)] = blankCell(0);
        col_ = 0;
        linefeed();
    }
    TermRow& r = grid_[static_cast<size_t>(row_)];
    if (modes_.insertMode) {
        for (int i = 0; i < w; ++i) {
            r.insert(r.begin() + col_, blankCell(0));
            r.pop_back();
        }
        sanitize(r);
    }
    writeCell(r, col_, cp, w);
    col_ += w;
    if (col_ >= cols_) {
        col_ = cols_ - 1;
        pendingWrap_ = modes_.autoWrap;
    }
}

// ---- カーソル・スクロール ----

void TerminalEmulator::linefeed() {
    pendingWrap_ = false;
    if (row_ == bottom_) scrollUp(1);
    else if (row_ < rows_ - 1) ++row_;
}

void TerminalEmulator::reverseIndex() {
    pendingWrap_ = false;
    if (row_ == top_) scrollDown(1);
    else if (row_ > 0) --row_;
}

void TerminalEmulator::pushHistory(TermRow&& row) {
    history_.push_back(std::move(row));
    if (static_cast<int>(history_.size()) > kMaxScrollback) {
        history_.pop_front();
        ++historyDropped_;
    }
}

void TerminalEmulator::scrollUp(int n) {
    for (int i = 0; i < std::max(1, n); ++i) {
        if (top_ == 0 && !modes_.altScreen) {
            pushHistory(std::move(grid_[0]));
            grid_[0] = TermRow();
        }
        std::rotate(grid_.begin() + top_, grid_.begin() + top_ + 1, grid_.begin() + bottom_ + 1);
        TermRow& last = grid_[static_cast<size_t>(bottom_)];
        uint32_t st = eraseStyle();
        last.assign(static_cast<size_t>(cols_), blankCell(st));
    }
}

void TerminalEmulator::scrollDown(int n) {
    for (int i = 0; i < std::max(1, n); ++i) {
        std::rotate(grid_.begin() + top_, grid_.begin() + bottom_, grid_.begin() + bottom_ + 1);
        TermRow& first = grid_[static_cast<size_t>(top_)];
        uint32_t st = eraseStyle();
        first.assign(static_cast<size_t>(cols_), blankCell(st));
    }
}

void TerminalEmulator::moveTo(int r, int c) {
    row_ = std::max(0, std::min(rows_ - 1, r));
    col_ = std::max(0, std::min(cols_ - 1, c));
    pendingWrap_ = false;
}

void TerminalEmulator::saveCursor() {
    saved_.row = row_;
    saved_.col = col_;
    saved_.style = cur_;
    saved_.valid = true;
}

void TerminalEmulator::restoreCursor() {
    if (saved_.valid) {
        row_ = std::min(saved_.row, rows_ - 1);
        col_ = std::min(saved_.col, cols_ - 1);
        cur_ = saved_.style;
        applyStyle();
    }
    pendingWrap_ = false;
}

void TerminalEmulator::setAltScreen(bool on, bool saveRestoreCursor) {
    if (on && !modes_.altScreen) {
        if (saveRestoreCursor) saveCursor();
        savedMain_ = std::move(grid_);
        grid_.assign(static_cast<size_t>(rows_), TermRow(static_cast<size_t>(cols_)));
        modes_.altScreen = true;
    } else if (!on && modes_.altScreen) {
        grid_ = std::move(savedMain_);
        savedMain_.clear();
        modes_.altScreen = false;
        if (saveRestoreCursor) restoreCursor();
    }
}

// ---- 消去・挿入・削除 ----

void TerminalEmulator::eraseRange(int row, int from, int to) {
    from = std::max(0, from);
    to = std::min(cols_, to);
    if (row < 0 || row >= rows_ || from >= to) return;
    uint32_t st = eraseStyle();
    TermRow& r = grid_[static_cast<size_t>(row)];
    for (int c = from; c < to; ++c) r[static_cast<size_t>(c)] = blankCell(st);
    sanitize(r);
}

void TerminalEmulator::eraseDisplay(int mode) {
    uint32_t st = eraseStyle();
    auto blankAll = [&](int from, int to) { // [from, to) の行を全部
        for (int r = from; r < to; ++r) grid_[static_cast<size_t>(r)].assign(static_cast<size_t>(cols_), blankCell(st));
    };
    switch (mode) {
    case 0:
        eraseRange(row_, col_, cols_);
        blankAll(row_ + 1, rows_);
        break;
    case 1:
        blankAll(0, row_);
        eraseRange(row_, 0, col_ + 1);
        break;
    case 2:
        blankAll(0, rows_);
        break;
    case 3:
        blankAll(0, rows_);
        history_.clear();
        ++clearCount_;
        break;
    default:
        break;
    }
}

void TerminalEmulator::eraseLine(int mode) {
    switch (mode) {
    case 0: eraseRange(row_, col_, cols_); break;
    case 1: eraseRange(row_, 0, col_ + 1); break;
    case 2: eraseRange(row_, 0, cols_); break;
    default: break;
    }
}

void TerminalEmulator::insertChars(int n) {
    n = std::min(n, cols_ - col_);
    if (n <= 0) return;
    TermRow& r = grid_[static_cast<size_t>(row_)];
    r.insert(r.begin() + col_, static_cast<size_t>(n), blankCell(0));
    r.erase(r.end() - n, r.end());
    sanitize(r);
}

void TerminalEmulator::deleteChars(int n) {
    n = std::min(n, cols_ - col_);
    if (n <= 0) return;
    TermRow& r = grid_[static_cast<size_t>(row_)];
    r.erase(r.begin() + col_, r.begin() + col_ + n);
    r.insert(r.end(), static_cast<size_t>(n), blankCell(0));
    sanitize(r);
}

// ---- 大きさの変更（reflow しない。§3.9） ----

void TerminalEmulator::resize(int cols, int rows) {
    cols = std::max(2, cols);
    rows = std::max(1, rows);
    if (cols == cols_ && rows == rows_) return;
    cols_ = cols;
    auto fit = [&](TermRow& r) {
        r.resize(static_cast<size_t>(cols_), TermCell{});
        sanitize(r);
    };
    for (TermRow& r : grid_) fit(r);
    for (TermRow& r : savedMain_) fit(r);
    for (TermRow& r : history_) {
        if (static_cast<int>(r.size()) > cols_) {
            r.resize(static_cast<size_t>(cols_));
            sanitize(r);
        }
    }

    // 行を減らす: カーソルより下の空行を下から削り、足りなければ上の行を履歴へ送る（代替画面では捨てる）。
    while (static_cast<int>(grid_.size()) > rows) {
        bool lastIsBlank = row_ < static_cast<int>(grid_.size()) - 1 && !rowUsed(grid_.back());
        if (lastIsBlank) {
            grid_.pop_back();
        } else {
            if (!modes_.altScreen) pushHistory(std::move(grid_.front()));
            grid_.erase(grid_.begin());
            --row_;
        }
    }
    while (static_cast<int>(grid_.size()) < rows) grid_.push_back(TermRow(static_cast<size_t>(cols_)));
    // 預かっている本画面は単純に切る・足す
    if (!savedMain_.empty()) {
        while (static_cast<int>(savedMain_.size()) > rows) savedMain_.pop_back();
        while (static_cast<int>(savedMain_.size()) < rows) savedMain_.push_back(TermRow(static_cast<size_t>(cols_)));
    }

    rows_ = rows;
    top_ = 0;
    bottom_ = rows_ - 1;
    pendingWrap_ = false;
    row_ = std::max(0, std::min(row_, rows_ - 1));
    col_ = std::max(0, std::min(col_, cols_ - 1));
    saved_.row = std::min(saved_.row, rows_ - 1);
    saved_.col = std::min(saved_.col, cols_ - 1);
}

// ---- マウス（§8.1） ----

std::optional<std::string> TerminalEmulator::mouseBytes(const TermMouseEvent& ev) const {
    const int tracking = modes_.mouseTracking;
    if (tracking == 0) return std::nullopt;
    int b = 0;
    bool release = false;
    switch (ev.type) {
    case TermMouseEvent::Press: b = ev.button; break;
    case TermMouseEvent::Release: b = modes_.mouseSgr ? ev.button : 3; release = true; break;
    case TermMouseEvent::Drag:
        if (tracking < 1002) return std::nullopt;
        b = ev.button + 32;
        break;
    case TermMouseEvent::Move:
        if (tracking != 1003) return std::nullopt;
        b = 3 + 32;
        break;
    case TermMouseEvent::WheelUp: b = 64; break;
    case TermMouseEvent::WheelDown: b = 65; break;
    }
    if (ev.shift) b += 4;
    if (ev.meta) b += 8;
    if (ev.control) b += 16;
    int x = std::max(0, std::min(cols_ - 1, ev.col)) + 1;
    int y = std::max(0, std::min(rows_ - 1, ev.row)) + 1;
    if (modes_.mouseSgr) {
        return "\x1b[<" + std::to_string(b) + ";" + std::to_string(x) + ";" + std::to_string(y) + (release ? "m" : "M");
    }
    if (x >= 224 || y >= 224) return std::nullopt;
    std::string s = "\x1b[M";
    s.push_back(static_cast<char>(32 + b));
    s.push_back(static_cast<char>(32 + x));
    s.push_back(static_cast<char>(32 + y));
    return s;
}

} // namespace nem
