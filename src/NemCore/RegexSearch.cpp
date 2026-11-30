// NemCore: 検索の本体（文字列・正規表現〈OS 同梱の ICU〉・isearch）。
// 仕様: features.md §9〜§12、commands.md §9.3、台本 07・20・21。
// 位置は書記素の番号。UTF-16 の本文を ICU の ubrk で書記素に切って番号を付ける。
#include "NemCore/RegexSearch.h"
#include "NemCore/Perf.h"

#include <windows.h>
#include <icu.h>

#include <algorithm>
#include <cwctype>
#include <string_view>

namespace nem::search {

namespace {

const UChar* up(const wchar_t* p) { return reinterpret_cast<const UChar*>(p); }
UChar* upw(wchar_t* p) { return reinterpret_cast<UChar*>(p); }

// UTF-16 → コードポイント
std::vector<char32_t> codePoints(const std::wstring& s) {
    std::vector<char32_t> out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char32_t c = s[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (static_cast<char32_t>(s[i + 1]) - 0xDC00);
            ++i;
        }
        out.push_back(c);
    }
    return out;
}

bool isUpper(char32_t c) { return u_hasBinaryProperty(static_cast<UChar32>(c), UCHAR_UPPERCASE) != 0; }

bool isHex(char32_t c) { return (c >= U'0' && c <= U'9') || (c >= U'a' && c <= U'f') || (c >= U'A' && c <= U'F'); }

// 書記素の比較。fold なら小文字へ寄せて比べる（Swift の lowercased() の比較に当たる）
bool graphemeEq(std::wstring_view a, std::wstring_view b, bool fold) {
    if (a == b) return true;
    if (!fold) return false;
    if (a.size() == 1 && b.size() == 1 && a[0] < 0x80 && b[0] < 0x80) {
        return std::towlower(a[0]) == std::towlower(b[0]);
    }
    auto lower = [](std::wstring_view s) {
        std::wstring d(s.size() * 3 + 4, L'\0');
        UErrorCode st = U_ZERO_ERROR;
        int32_t n = u_strToLower(upw(d.data()), static_cast<int32_t>(d.size()), up(s.data()), static_cast<int32_t>(s.size()), "", &st);
        if (U_FAILURE(st)) return std::wstring(s);
        d.resize(static_cast<size_t>(n));
        return d;
    };
    return lower(a) == lower(b);
}

} // namespace

Error::Error(std::wstring m) : message(std::move(m)), utf8(macro::toUtf8(message)) {}

// ---- GraphemeText ----
GraphemeText::GraphemeText(std::wstring text) : text_(std::move(text)) {
    const perf::Span span("search.graphemes");
    u16_.push_back(0);
    if (text_.empty()) return;
    UErrorCode st = U_ZERO_ERROR;
    UBreakIterator* it = ubrk_open(UBRK_CHARACTER, "", up(text_.data()), static_cast<int32_t>(text_.size()), &st);
    if (U_FAILURE(st) || !it) {
        // 切れなければ UTF-16 の単位ごと（サロゲートの対は 1 つ）
        for (size_t i = 1; i <= text_.size(); ++i) {
            bool lowSurrogate = text_[i - 1] >= 0xD800 && text_[i - 1] <= 0xDBFF && i < text_.size() && text_[i] >= 0xDC00 && text_[i] <= 0xDFFF;
            if (!lowSurrogate) u16_.push_back(static_cast<int>(i));
        }
        return;
    }
    ubrk_first(it);
    for (int32_t b = ubrk_next(it); b != UBRK_DONE; b = ubrk_next(it)) u16_.push_back(b);
    ubrk_close(it);
}

int GraphemeText::u16Offset(int i) const {
    if (i <= 0) return 0;
    if (i >= count()) return static_cast<int>(text_.size());
    return u16_[static_cast<size_t>(i)];
}

int GraphemeText::charIndex(int off) const {
    auto it = std::lower_bound(u16_.begin(), u16_.end(), off);
    if (it == u16_.end()) return count();
    return static_cast<int>(it - u16_.begin());
}

std::wstring_view GraphemeText::grapheme(int i) const {
    int b = u16Offset(i), e = u16Offset(i + 1);
    return std::wstring_view(text_).substr(static_cast<size_t>(b), static_cast<size_t>(e - b));
}

std::wstring GraphemeText::substr(Range r) const {
    int b = u16Offset(r.begin), e = u16Offset(r.end);
    return text_.substr(static_cast<size_t>(b), static_cast<size_t>(std::max(0, e - b)));
}

// ---- 大小の規則（features.md §11）----
bool stringHasUppercase(const std::wstring& s) {
    for (char32_t c : codePoints(s)) if (isUpper(c)) return true;
    return false;
}

bool regexHasUppercase(const std::wstring& pattern) {
    std::vector<char32_t> c = codePoints(pattern);
    size_t i = 0;
    bool quoted = false;
    while (i < c.size()) {
        char32_t ch = c[i];
        if (quoted) {
            if (ch == U'\\' && i + 1 < c.size() && c[i + 1] == U'E') { quoted = false; i += 2; continue; }
            if (isUpper(ch)) return true;
            ++i;
            continue;
        }
        if (!(ch == U'\\' && i + 1 < c.size())) {
            if (isUpper(ch)) return true;
            ++i;
            continue;
        }
        char32_t e = c[i + 1];
        i += 2;
        switch (e) {
        case U'Q': quoted = true; break;
        case U'p': case U'P': case U'N': case U'x':
            if (i < c.size() && c[i] == U'{') { // \p{Lu}・\N{NAME}・\x{hhhh}
                while (i < c.size() && c[i] != U'}') ++i;
                ++i;
            } else if (e == U'x') { // \xhh
                int k = 0;
                while (k < 2 && i < c.size() && isHex(c[i])) { ++i; ++k; }
            } else if (e == U'p' || e == U'P') { // \pL
                if (i < c.size()) ++i;
            }
            break;
        case U'u': { int k = 0; while (k < 4 && i < c.size() && isHex(c[i])) { ++i; ++k; } break; }
        case U'U': { int k = 0; while (k < 8 && i < c.size() && isHex(c[i])) { ++i; ++k; } break; }
        case U'c': if (i < c.size()) ++i; break; // \cX
        default: break;
        }
    }
    return false;
}

// ---- Regex（ICU）----
Regex::Regex(const std::wstring& pattern) : pattern_(pattern) {
    bool fold = !regexHasUppercase(pattern);
    uint32_t flags = UREGEX_MULTILINE | (fold ? UREGEX_CASE_INSENSITIVE : 0);
    UErrorCode st = U_ZERO_ERROR;
    UParseError pe{};
    re_ = uregex_open(up(pattern_.data()), static_cast<int32_t>(pattern_.size()), flags, &pe, &st);
    if (U_FAILURE(st) || !re_) {
        if (re_) { uregex_close(re_); re_ = nullptr; }
        throw Error(L"正規表現が読めません: " + pattern);
    }
}

Regex::~Regex() {
    if (re_) uregex_close(re_);
}

std::optional<Range> Regex::find(const GraphemeText& t, int from, bool forward, std::optional<Range> limit) const {
    const perf::Span span("search.find");
    Range lim = limit ? *limit : Range{0, t.count()};
    UErrorCode st = U_ZERO_ERROR;
    uregex_setText(re_, up(t.text().data()), static_cast<int32_t>(t.text().size()), &st);
    if (U_FAILURE(st)) return std::nullopt;
    uregex_useTransparentBounds(re_, TRUE, &st);
    uregex_useAnchoringBounds(re_, FALSE, &st); // ^ と $ は行の頭・末尾（探し始める位置では頭にならない）

    if (forward) {
        int start = std::max(from, lim.begin);
        if (start > lim.end) return std::nullopt;
        uregex_setRegion64(re_, t.u16Offset(start), t.u16Offset(lim.end), &st);
        if (U_FAILURE(st)) return std::nullopt;
        if (!uregex_findNext(re_, &st) || U_FAILURE(st)) return std::nullopt;
        int64_t s = uregex_start64(re_, 0, &st), e = uregex_end64(re_, 0, &st);
        if (U_FAILURE(st)) return std::nullopt;
        return Range{t.charIndex(static_cast<int>(s)), t.charIndex(static_cast<int>(e))};
    }

    int end = std::min(from, lim.end);
    if (end < lim.begin) return std::nullopt;
    uregex_setRegion64(re_, t.u16Offset(lim.begin), t.u16Offset(lim.end), &st);
    if (U_FAILURE(st)) return std::nullopt;
    std::optional<Range> best;
    while (uregex_findNext(re_, &st) && U_SUCCESS(st)) {
        int64_t s = uregex_start64(re_, 0, &st), e = uregex_end64(re_, 0, &st);
        if (U_FAILURE(st)) break;
        if (t.charIndex(static_cast<int>(s)) < end) best = Range{t.charIndex(static_cast<int>(s)), t.charIndex(static_cast<int>(e))};
        else break;
    }
    return best;
}

std::optional<std::wstring> Regex::replacement(const GraphemeText& t, Range r, const std::wstring& tmpl) const {
    UErrorCode st = U_ZERO_ERROR;
    uregex_setText(re_, up(t.text().data()), static_cast<int32_t>(t.text().size()), &st);
    if (U_FAILURE(st)) return std::nullopt;
    int32_t b = t.u16Offset(r.begin), e = t.u16Offset(r.end);
    if (!uregex_find(re_, b, &st) || U_FAILURE(st)) return std::nullopt;
    if (uregex_start64(re_, 0, &st) != b || uregex_end64(re_, 0, &st) != e || U_FAILURE(st)) return std::nullopt;

    int32_t groups = uregex_groupCount(re_, &st);
    auto group = [&](int32_t n) -> std::wstring {
        if (n < 0 || n > groups) return L"";
        UErrorCode gs = U_ZERO_ERROR;
        int32_t len = uregex_group(re_, n, nullptr, 0, &gs);
        if (len <= 0) return L"";
        std::wstring buf(static_cast<size_t>(len), L'\0');
        gs = U_ZERO_ERROR;
        uregex_group(re_, n, upw(buf.data()), len, &gs);
        return U_FAILURE(gs) ? L"" : buf;
    };

    // ICU の置換の書き方: $n・${name}・\ で次の 1 文字をそのまま
    std::wstring out;
    size_t i = 0;
    while (i < tmpl.size()) {
        wchar_t c = tmpl[i];
        if (c == L'\\') {
            if (i + 1 < tmpl.size()) { out += tmpl[i + 1]; i += 2; } else { out += c; ++i; }
            continue;
        }
        if (c == L'$') {
            if (i + 1 < tmpl.size() && tmpl[i + 1] >= L'0' && tmpl[i + 1] <= L'9') {
                int32_t n = tmpl[i + 1] - L'0';
                i += 2;
                while (i < tmpl.size() && tmpl[i] >= L'0' && tmpl[i] <= L'9' && n * 10 + (tmpl[i] - L'0') <= groups) {
                    n = n * 10 + (tmpl[i] - L'0');
                    ++i;
                }
                out += group(n);
                continue;
            }
            if (i + 1 < tmpl.size() && tmpl[i + 1] == L'{') {
                size_t close = tmpl.find(L'}', i + 2);
                if (close != std::wstring::npos) {
                    std::wstring name = tmpl.substr(i + 2, close - (i + 2));
                    UErrorCode ns = U_ZERO_ERROR;
                    int32_t n = uregex_groupNumberFromName(re_, up(name.data()), static_cast<int32_t>(name.size()), &ns);
                    if (U_SUCCESS(ns)) out += group(n);
                    i = close + 1;
                    continue;
                }
            }
        }
        out += c;
        ++i;
    }
    return out;
}

// ---- 文字列の検索 ----
std::optional<Range> findString(const GraphemeText& q, const GraphemeText& text, int from, bool forward) {
    int qn = q.count(), tn = text.count();
    if (qn == 0 || qn > tn) return std::nullopt;
    const perf::Span span("search.find");
    bool fold = !stringHasUppercase(q.text());
    auto matchesAt = [&](int i) {
        for (int j = 0; j < qn; ++j) if (!graphemeEq(text.grapheme(i + j), q.grapheme(j), fold)) return false;
        return true;
    };
    int last = tn - qn;
    if (forward) {
        for (int i = std::max(0, from); i <= last; ++i) if (matchesAt(i)) return Range{i, i + qn};
    } else {
        for (int i = std::min(last, from - qn); i >= 0; --i) if (matchesAt(i)) return Range{i, i + qn};
    }
    return std::nullopt;
}

int searchString(const GraphemeText& text, int point, const std::wstring& str, bool fwd, long long count) {
    if (str.empty()) throw Error(L"検索する文字列が空です");
    if (count == 0) return point;
    bool forward = count < 0 ? !fwd : fwd;
    GraphemeText q(str);
    int p = point;
    long long n = count < 0 ? -count : count;
    for (long long k = 0; k < n; ++k) {
        auto r = findString(q, text, p, forward);
        if (!r) throw Error(L"Search failed: \"" + str + L"\"");
        p = forward ? r->end : r->begin;
    }
    return p;
}

int searchRegex(const GraphemeText& text, int point, const std::wstring& pattern, bool fwd, long long count) {
    Regex re(pattern);
    if (count == 0) return point;
    bool forward = count < 0 ? !fwd : fwd;
    int p = point;
    long long n = count < 0 ? -count : count;
    for (long long k = 0; k < n; ++k) {
        auto r = re.find(text, p, forward);
        if (!r) throw Error(L"Search failed: \"" + pattern + L"\"");
        // 空の一致で止まらないように 1 文字進める
        p = forward ? (r->empty() && r->end == p ? r->end + 1 : r->end) : r->begin;
    }
    return std::min(p, text.count());
}

// ---- isearch ----
namespace {
int graphemeCount(const std::wstring& s) { return GraphemeText(s).count(); }

// 末尾の書記素を 1 つ落とす
void removeLastGrapheme(std::wstring& s) {
    GraphemeText g(s);
    if (g.count() == 0) return;
    s.resize(static_cast<size_t>(g.u16Offset(g.count() - 1)));
}
} // namespace

void ISearch::start(bool forward, bool regexp) {
    ISearchState s;
    s.forward = forward;
    s.regexp = regexp;
    s.origin = host_.point();
    state_ = s;
    echo();
}

void ISearch::echo() {
    if (!state_) return;
    const ISearchState& s = *state_;
    host_.message(std::wstring(s.failing ? L"Failing " : L"") + (s.regexp ? L"Regexp " : L"") + L"I-search" + (s.forward ? L"" : L" backward") +
                  L": " + s.query + (s.incomplete ? L" [incomplete input]" : L""));
}

void ISearch::searchFrom(int from) {
    if (!state_) return;
    ISearchState& s = *state_;
    if (s.query.empty()) {
        s.match.reset();
        s.failing = false;
        host_.setPoint(s.origin);
        echo();
        return;
    }
    s.incomplete = false;
    GraphemeText t(host_.text());
    std::optional<Range> found;
    if (s.regexp) {
        try {
            Regex re(s.query);
            found = re.find(t, from, s.forward);
        } catch (const Error&) {
            s.incomplete = true;
            echo();
            return;
        }
    } else {
        found = findString(GraphemeText(s.query), t, from, s.forward);
    }
    if (found) {
        s.match = found;
        s.failing = false;
        host_.setPoint(s.forward ? found->end : found->begin);
    } else {
        s.failing = true;
        host_.beep();
    }
    echo();
}

void ISearch::append(const std::wstring& text) {
    if (!state_) return;
    ISearchState& s = *state_;
    s.query += text;
    // 今の一致の頭から探し直す（文字を足すと一致が伸びる）
    int from = s.origin;
    if (s.match) from = s.forward ? s.match->begin : s.match->end + graphemeCount(text);
    searchFrom(from);
}

void ISearch::exit() {
    if (!state_) return;
    ISearchState s = *state_;
    int point = host_.point();
    // 記録の口へは、対話の途中経過ではなく結果を search-forward / search-backward として流す（AD-2）
    if (!s.query.empty() && s.match && !s.failing) {
        for (const macro::Invocation& inv : replayInvocations(s, GraphemeText(host_.text()), point)) host_.emit(inv);
    }
    if (s.origin != point) {
        host_.setMark(s.origin);
        host_.message(L"Mark saved where search started");
    } else {
        host_.message(L"");
    }
    if (!s.query.empty()) (s.regexp ? lastRegexpSearch : lastSearch) = s.query;
    state_.reset();
}

bool ISearch::handleKey(const std::wstring& key) {
    if (!state_) return false;
    ISearchState& s = *state_;
    if (key == L"C-s" || key == L"C-r" || key == L"C-M-s" || key == L"C-M-r") {
        bool fwd = key == L"C-s" || key == L"C-M-s";
        if (s.query.empty()) s.query = s.regexp ? lastRegexpSearch : lastSearch;
        bool dirChanged = fwd != s.forward;
        s.forward = fwd;
        if (s.match && !dirChanged) ++s.steps;
        std::optional<Range> m = s.match;
        if (dirChanged && m) {
            searchFrom(fwd ? m->begin : m->end);
        } else if (m) {
            searchFrom(fwd ? m->begin + 1 : m->end - 1);
        } else if (s.failing) {
            // 端で失敗した後はもう一周（wrap）
            searchFrom(fwd ? 0 : graphemeCount(host_.text()));
        } else {
            searchFrom(host_.point());
        }
        return true;
    }
    if (key == L"DEL") {
        if (!s.query.empty()) removeLastGrapheme(s.query);
        s.match.reset();
        s.steps = 0;
        searchFrom(s.origin);
        return true;
    }
    if (key == L"C-g") {
        if (s.failing && !s.query.empty()) {
            // Emacs と同じく、失敗部分だけを捨てる
            while (state_ && state_->failing && !state_->query.empty()) {
                removeLastGrapheme(state_->query);
                state_->match.reset();
                searchFrom(state_->origin);
            }
            return true;
        }
        host_.setPoint(s.origin);
        state_.reset();
        host_.message(L"Quit");
        return true;
    }
    if (key == L"RET") {
        exit();
        return true;
    }
    if (graphemeCount(key) == 1) {
        append(key);
        return true;
    }
    exit();
    return false;
}

std::vector<macro::Invocation> ISearch::replayInvocations(const ISearchState& s, const GraphemeText& t, int target) {
    std::optional<Regex> re;
    if (s.regexp) {
        try { re.emplace(s.query); } catch (const Error&) {}
    }
    GraphemeText q(s.query);
    const int n = t.count();

    // search-* / re-search-* の 1 回分（再生と同じ規則）。from から探して移る位置。見つからない・動かないなら nullopt
    auto step = [&](bool forward, int p) -> std::optional<int> {
        if (re) {
            auto r = re->find(t, p, forward);
            if (!r) return std::nullopt;
            int x = forward ? (r->empty() && r->end == p ? r->end + 1 : r->end) : r->begin;
            if (x == p) return std::nullopt;
            return std::min(x, n);
        }
        if (s.regexp) return std::nullopt;
        auto r = findString(q, t, p, forward);
        if (!r) return std::nullopt;
        int x = forward ? r->end : r->begin;
        if (x == p) return std::nullopt;
        return x;
    };
    auto name = [&](bool fwd) -> std::wstring {
        return s.regexp ? (fwd ? L"re-search-forward" : L"re-search-backward") : (fwd ? L"search-forward" : L"search-backward");
    };
    auto inv = [&](bool fwd, long long cnt) {
        macro::Invocation v(name(fwd));
        v.args[s.regexp ? L"regexp" : L"string"] = macro::ArgValue::string(s.query);
        if (cnt != 1) v.args[L"count"] = macro::ArgValue::integer(cnt);
        return v;
    };
    // from から fwd の向きに探して to に着く回数
    auto countTo = [&](bool fwd, int from, int to) -> std::optional<long long> {
        int p = from;
        for (long long k = 1; k <= 10000; ++k) {
            auto x = step(fwd, p);
            if (!x) return std::nullopt;
            p = *x;
            if (p == to) return k;
            if (fwd ? p > to : p < to) return std::nullopt;
        }
        return std::nullopt;
    };

    if (auto k = countTo(s.forward, s.origin, target)) return {inv(s.forward, *k)};
    if (s.match) {
        int farPos = s.forward ? s.match->begin : s.match->end;
        if (auto k = countTo(!s.forward, s.origin, farPos)) {
            auto back = step(s.forward, farPos);
            if (back && *back == target) return {inv(!s.forward, *k), inv(s.forward, 1)};
        }
    }
    return {inv(s.forward, static_cast<long long>(s.steps) + 1)};
}

} // namespace nem::search
