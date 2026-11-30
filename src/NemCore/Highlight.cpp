#include "NemCore/Highlight.h"

#include <algorithm>
#include <cwctype>

#include <icu.h> // OS の ICU（icu.lib）。regex は uregex_*。std::regex は使わない（W-13）

#include "NemCore/Buffer.h"
#include "NemCore/Perf.h"

namespace nem {

// ===================== ICU の正規表現 =====================

static inline const UChar* u16(const std::wstring& s) { return reinterpret_cast<const UChar*>(s.c_str()); }

std::shared_ptr<Regex> Regex::compile(const std::wstring& pattern, bool multiline) {
    UErrorCode st = U_ZERO_ERROR;
    UParseError pe;
    URegularExpression* re = uregex_open(u16(pattern), static_cast<int32_t>(pattern.size()),
                                         multiline ? UREGEX_MULTILINE : 0, &pe, &st);
    if (U_FAILURE(st) || !re) {
        if (re) uregex_close(re);
        return nullptr;
    }
    std::shared_ptr<Regex> r(new Regex());
    r->pattern_ = pattern;
    r->re_ = re;
    return r;
}

Regex::~Regex() {
    if (re_) uregex_close(static_cast<URegularExpression*>(re_));
}

int Regex::groupCount() const {
    UErrorCode st = U_ZERO_ERROR;
    return uregex_groupCount(static_cast<URegularExpression*>(re_), &st);
}

namespace {

Regex::Match readMatch(URegularExpression* re) {
    UErrorCode st = U_ZERO_ERROR;
    Regex::Match m;
    const int gc = uregex_groupCount(re, &st);
    m.groups.reserve(static_cast<size_t>(gc) + 1);
    for (int g = 0; g <= gc; ++g) {
        UErrorCode s2 = U_ZERO_ERROR;
        const int32_t a = uregex_start(re, g, &s2);
        const int32_t b = uregex_end(re, g, &s2);
        if (U_FAILURE(s2) || a < 0) m.groups.emplace_back(-1, -1);
        else m.groups.emplace_back(a, b);
    }
    return m;
}

} // namespace

std::optional<Regex::Match> Regex::firstMatch(const std::wstring& text) const {
    auto* re = static_cast<URegularExpression*>(re_);
    UErrorCode st = U_ZERO_ERROR;
    uregex_setText(re, u16(text), static_cast<int32_t>(text.size()), &st);
    if (U_FAILURE(st)) return std::nullopt;
    if (!uregex_find(re, 0, &st) || U_FAILURE(st)) return std::nullopt;
    return readMatch(re);
}

void Regex::forEachMatch(const std::wstring& text, const std::function<bool(const Match&)>& f) const {
    auto* re = static_cast<URegularExpression*>(re_);
    UErrorCode st = U_ZERO_ERROR;
    uregex_setText(re, u16(text), static_cast<int32_t>(text.size()), &st);
    if (U_FAILURE(st)) return;
    while (uregex_findNext(re, &st) && U_SUCCESS(st)) {
        if (!f(readMatch(re))) break;
    }
}

// ===================== 規則の読み込み =====================

namespace {

bool parseInt(const std::wstring& s, long long& out) {
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == L'+' || s[i] == L'-')) { neg = s[i] == L'-'; ++i; }
    if (i >= s.size()) return false;
    long long v = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < L'0' || s[i] > L'9') return false;
        v = v * 10 + (s[i] - L'0');
        if (v > 1000000000LL) return false;
    }
    out = neg ? -v : v;
    return true;
}

} // namespace

SyntaxRules SyntaxRules::fromValue(const Value& o) {
    SyntaxRules r;
    if (const Value* v = o.get(L"lineComment")) {
        if (v->isString()) r.lineComment = {v->s};
        else if (v->isList()) {
            std::vector<std::wstring> l;
            bool ok = true;
            for (const auto& e : v->list) { if (e.isString()) l.push_back(e.s); else ok = false; }
            if (ok) r.lineComment = std::move(l);
        }
    }
    if (const Value* v = o.get(L"blockComment")) {
        if (v->isList()) {
            bool ok = true;
            for (const auto& e : v->list) if (!e.isString()) ok = false;
            if (ok) {
                if (v->list.size() != 2) throw NemError(L"blockComment は [開き, 閉じ] の 2 つ");
                r.blockComment = std::make_pair(v->list[0].s, v->list[1].s);
            }
        }
    }
    if (const Value* v = o.get(L"strings"); v && v->isString()) {
        for (wchar_t c : v->s) r.stringDelimiters.insert(c);
    }
    if (const Value* v = o.get(L"escape"); v && v->isString()) {
        if (v->s.empty()) r.escape.reset(); else r.escape = v->s[0];
    }
    if (const Value* v = o.get(L"numbers"); v && v->isBool()) r.numbers = v->b;
    if (const Value* v = o.get(L"wordChars"); v && v->isString()) {
        for (wchar_t c : v->s) r.extraWordChars.insert(c);
    }
    if (const Value* kw = o.get(L"keywords")) {
        if (!kw->isObject()) throw NemError(L"keywords はオブジェクト（顔の名前 → 語の配列）");
        for (const auto& [face, words] : kw->object) { // std::map なので名前の順
            if (!words.isList()) throw NemError(L"keywords の値は語（文字列）の配列: " + face);
            for (const auto& w : words.list) {
                if (!w.isString()) throw NemError(L"keywords の語は文字列: " + face + L" の " + w.description());
                r.keywords[w.s] = face;
            }
        }
    }
    if (const Value* v = o.get(L"exclusive"); v && v->isBool()) r.exclusivePatterns = v->b;
    if (const Value* ps = o.get(L"patterns"); ps && ps->isList()) {
        bool allObjects = true;
        for (const auto& p : ps->list) if (!p.isObject()) allObjects = false;
        if (allObjects) {
            for (const auto& p : ps->list) {
                const Value* mv = p.get(L"match");
                if (!mv || !mv->isString()) throw NemError(L"patterns の各項目には match が要ります");
                const std::wstring& m = mv->s;
                auto re = Regex::compile(m, true);
                if (!re) throw NemError(L"正規表現が読めません: " + m);
                const Value* face = p.get(L"face");
                const Value* faces = p.get(L"faces");
                if (face && face->isString()) {
                    const Value* g = p.get(L"group");
                    r.patterns.push_back({re, (g && g->isInt()) ? static_cast<int>(g->i) : 0, face->s});
                } else if (faces) {
                    if (!faces->isObject()) throw NemError(L"faces はオブジェクト（組の番号 → 顔の名前）: " + m);
                    std::vector<std::pair<long long, std::wstring>> groups;
                    for (const auto& [gk, fv] : faces->object) {
                        long long gi = 0;
                        if (!parseInt(gk, gi) || gi < 0) throw NemError(L"faces の鍵は組の番号: " + gk);
                        if (!fv.isString()) throw NemError(L"faces の値は顔の名前（文字列）: " + gk);
                        groups.emplace_back(gi, fv.s);
                    }
                    std::stable_sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                    for (const auto& [gi, f] : groups) r.patterns.push_back({re, static_cast<int>(gi), f});
                } else {
                    throw NemError(L"patterns の各項目には face か faces が要ります: " + m);
                }
            }
        }
    }
    if (const Value* c = o.get(L"codeBlock"); c && c->isObject()) {
        const Value* b = c->get(L"begin");
        const Value* e = c->get(L"end");
        if (!b || !b->isString() || !e || !e->isString()) throw NemError(L"codeBlock には begin と end が要ります");
        CodeBlockRule cb;
        cb.begin = Regex::compile(b->s, false);
        cb.end = Regex::compile(e->s, false);
        if (!cb.begin || !cb.end) throw NemError(L"codeBlock の正規表現が読めません");
        if (const Value* g = c->get(L"languageGroup"); g && g->isInt()) cb.languageGroup = static_cast<int>(g->i);
        if (const Value* f = c->get(L"face"); f && f->isString()) cb.face = f->s;
        if (const Value* f = c->get(L"fenceFace"); f && f->isString()) cb.fenceFace = f->s;
        if (const Value* a = c->get(L"aliases"); a && a->isObject()) {
            bool ok = true;
            for (const auto& [k, v] : a->object) if (!v.isString()) ok = false;
            if (ok) for (const auto& [k, v] : a->object) cb.aliases[k] = v.s;
        }
        r.codeBlock = std::move(cb);
    }
    return r;
}

// ===================== 1 行の色付け =====================

namespace {

// 書記素（拡張書記素クラスタ）の地図。色は書記素ごと、正規表現は UTF-16 のオフセット。
struct ClusterMap {
    const std::wstring& text;
    bool identity = true;          // 結合文字・サロゲート・CR を含まない行は 1 単位 = 1 書記素
    std::vector<size_t> bounds;    // identity でなければ: 書記素の頭のオフセット（末尾 size を含む）
    std::vector<int> coa;          // identity でなければ: オフセット → それを含む書記素の番号（末尾 = 書記素の数）
    size_t count = 0;

    explicit ClusterMap(const std::wstring& t) : text(t) {
        for (wchar_t c : t) {
            if (c >= 0x300 || c == L'\r') { identity = false; break; }
        }
        if (identity) { count = t.size(); return; }
        bounds = graphemeBoundaries(t);
        count = bounds.empty() ? 0 : bounds.size() - 1;
        coa.assign(t.size() + 1, 0);
        for (size_t k = 0; k < count; ++k)
            for (size_t o = bounds[k]; o < bounds[k + 1]; ++o) coa[o] = static_cast<int>(k);
        coa[t.size()] = static_cast<int>(count);
    }
    size_t off(size_t k) const { return identity ? k : bounds[k]; }
    size_t idx(size_t offset) const { return identity ? offset : static_cast<size_t>(coa[offset]); }
    size_t len(size_t k) const { return identity ? 1 : bounds[k + 1] - bounds[k]; }
    bool isBoundary(size_t o) const { return identity || o >= text.size() || bounds[static_cast<size_t>(coa[o])] == o; }
    // 書記素 k の先頭の符号点
    char32_t cp(size_t k) const {
        const size_t o = off(k);
        const UChar* s = reinterpret_cast<const UChar*>(text.c_str());
        int32_t i = static_cast<int32_t>(o);
        UChar32 c;
        U16_NEXT(s, i, static_cast<int32_t>(text.size()), c);
        return static_cast<char32_t>(c);
    }
    bool single(size_t k, wchar_t w) const { return len(k) == 1 && text[off(k)] == w; }
};

bool isLetterCp(char32_t c) {
    if (c < 128) return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    const int8_t t = u_charType(static_cast<UChar32>(c));
    return t >= U_UPPERCASE_LETTER && t <= U_OTHER_LETTER;
}

bool isNumberCp(char32_t c) {
    if (c < 128) return c >= '0' && c <= '9';
    const int8_t t = u_charType(static_cast<UChar32>(c));
    return t == U_DECIMAL_DIGIT_NUMBER || t == U_LETTER_NUMBER || t == U_OTHER_NUMBER;
}

} // namespace

std::wstring escapeHTML(const std::wstring& s) {
    std::wstring o;
    o.reserve(s.size());
    for (wchar_t c : s) {
        if (c == L'&') o += L"&amp;";
        else if (c == L'<') o += L"&lt;";
        else if (c == L'>') o += L"&gt;";
        else o += c;
    }
    return o;
}

Highlighter::Highlighter(Faces& faces) : faces_(faces) {
    faces_.onChange([this](const std::wstring&) { invalidateAll(); });
}

StyleId Highlighter::fid(const std::wstring& name) {
    auto it = faceIds_.find(name);
    if (it != faceIds_.end()) return it->second;
    const StyleId i = faces_.id(name);
    faceIds_.emplace(name, i);
    return i;
}

StyleId Highlighter::overlay(StyleId base, const std::wstring& face) {
    return faces_.styles().overlay(base, fid(face));
}

void Highlighter::invalidateAll() {
    faceIds_.clear();
    for (auto& kv : buffers_) { BufferHighlight& h = kv.second; h.clear(); h.fontMode.clear(); h.rules = nullptr; }
}

std::pair<std::vector<StyleId>, LineState> Highlighter::line(const std::wstring& text, LineState entry, const SyntaxRules& r) {
    const ClusterMap cm(text);
    const size_t n = cm.count;
    std::vector<StyleId> ids(n, 0);
    std::vector<char> marked(n, 0); // コメント・文字列・キーワード・数（排他の正規表現の規則は塗られた所を塗らない）
    const StyleId comment = fid(L"comment"), string = fid(L"string"), number = fid(L"number");
    LineState state = entry == 1 ? 1 : 0;
    size_t i = 0;

    const auto at = [&](size_t p, const std::wstring& s) {
        if (s.empty() || p >= n) return false;
        const size_t o = cm.off(p);
        if (o + s.size() > text.size()) return false;
        if (text.compare(o, s.size(), s) != 0) return false;
        return cm.isBoundary(o + s.size());
    };
    // s が p から始まるとき、その直後の書記素の番号
    const auto after = [&](size_t p, const std::wstring& s) { return cm.idx(cm.off(p) + s.size() - 1) + 1; };
    const auto paint = [&](size_t a, size_t b, StyleId id) {
        for (size_t k = a; k < std::min(b, n); ++k) { ids[k] = id; marked[k] = 1; }
    };
    const auto isWord = [&](size_t k) {
        const char32_t c = cm.cp(k);
        if (isLetterCp(c) || isNumberCp(c)) return true;
        return cm.len(k) == 1 && r.extraWordChars.count(text[cm.off(k)]) != 0;
    };

    while (i < n) {
        if (state == 1 && r.blockComment) {
            const auto& bc = *r.blockComment;
            size_t j = i;
            while (j < n && !at(j, bc.second)) ++j;
            if (j < n) {
                const size_t e = after(j, bc.second);
                paint(i, e, comment); i = e; state = 0;
            } else {
                paint(i, n, comment); i = n;
            }
            continue;
        }
        bool isLineComment = false;
        for (const auto& lc : r.lineComment) if (at(i, lc)) { isLineComment = true; break; }
        if (isLineComment) { paint(i, n, comment); break; }
        if (r.blockComment && at(i, r.blockComment->first)) {
            const size_t e = after(i, r.blockComment->first);
            paint(i, e, comment); i = e; state = 1; continue;
        }
        if (cm.len(i) == 1 && r.stringDelimiters.count(text[cm.off(i)]) != 0) {
            const wchar_t ch = text[cm.off(i)];
            size_t j = i + 1;
            while (j < n && !cm.single(j, ch)) {
                if (r.escape && cm.single(j, *r.escape)) ++j;
                ++j;
            }
            paint(i, j + 1, string); i = std::min(n, j + 1); continue;
        }
        if (r.numbers && isNumberCp(cm.cp(i)) && (i == 0 || !isWord(i - 1))) {
            size_t j = i;
            while (j < n && (isWord(j) || cm.single(j, L'.'))) ++j;
            paint(i, j, number); i = j; continue;
        }
        if (isWord(i)) {
            size_t j = i;
            while (j < n && isWord(j)) ++j;
            if (!r.keywords.empty()) {
                const size_t a = cm.off(i), b = cm.off(j);
                auto it = r.keywords.find(text.substr(a, b - a));
                if (it != r.keywords.end()) paint(i, j, fid(it->second));
            }
            i = j; continue;
        }
        ++i;
    }

    // 正規表現の規則（UTF-16 の位置を書記素の位置に直して当てる）
    for (const auto& p : r.patterns) {
        if (n == 0) break;
        const StyleId id = fid(p.face);
        p.regex->forEachMatch(text, [&](const Regex::Match& m) {
            const auto g = m.group(p.group);
            if (g.first < 0 || g.second <= g.first) return true;
            const size_t a = cm.idx(static_cast<size_t>(g.first));
            const size_t b = cm.idx(std::min(text.size(), static_cast<size_t>(g.second)));
            for (size_t k = a; k < b && k < n; ++k) {
                if (marked[k]) continue;
                ids[k] = id;
                if (r.exclusivePatterns) marked[k] = 1;
            }
            return true;
        });
    }
    return {std::move(ids), state};
}

int Highlighter::languageIndex(const std::wstring& lang) {
    for (size_t i = 0; i < languages_.size(); ++i) if (languages_[i] == lang) return static_cast<int>(i);
    if (languages_.size() >= 126) return 0;
    languages_.push_back(lang);
    return static_cast<int>(languages_.size() - 1);
}

const SyntaxRules* Highlighter::embeddedRules(const std::wstring& lang, const std::map<std::wstring, std::wstring>* aliases) {
    if (lang.empty() || !syntaxOf_) return nullptr;
    std::wstring mode;
    if (aliases) {
        auto it = aliases->find(lang);
        if (it != aliases->end()) mode = it->second;
    }
    if (mode.empty() && modeForFile_) {
        const std::wstring m = modeForFile_(L"x." + lang);
        if (!m.empty() && m != L"fundamental-mode") mode = m;
    }
    if (mode.empty() && hasMode_ && hasMode_(lang + L"-mode")) mode = lang + L"-mode";
    if (mode.empty()) return nullptr;
    return syntaxOf_(mode); // 入れ子のコードブロックは見ない（line は codeBlock を見ない）
}

std::pair<std::vector<StyleId>, LineState> Highlighter::fontifyLine(const std::wstring& text, LineState st, const SyntaxRules& r) {
    if (!r.codeBlock) return line(text, st >= 1 ? 1 : 0, r);
    const CodeBlockRule& cb = *r.codeBlock;
    const ClusterMap cm(text);
    const size_t n = cm.count;
    const StyleId fence = overlay(fid(cb.fenceFace), cb.face);
    if (st >= 2) {
        const int v = st - 2, li = v >> 1;
        const LineState inner = static_cast<LineState>(v & 1);
        if (cb.end->firstMatch(text)) return {std::vector<StyleId>(n, fence), 0};
        const std::wstring lang = li < static_cast<int>(languages_.size()) ? languages_[li] : std::wstring();
        const SyntaxRules* ir = embeddedRules(lang, &cb.aliases);
        if (!ir) return {std::vector<StyleId>(n, overlay(0, cb.face)), st};
        auto [ids, exit] = line(text, inner, *ir);
        for (auto& id : ids) id = overlay(id, cb.face);
        return {std::move(ids), static_cast<LineState>(2 + li * 2 + exit)};
    }
    if (auto m = cb.begin->firstMatch(text)) {
        std::wstring lang;
        if (cb.languageGroup > 0) {
            const auto g = m->group(cb.languageGroup);
            if (g.first >= 0) {
                lang = text.substr(static_cast<size_t>(g.first), static_cast<size_t>(g.second - g.first));
                for (auto& c : lang) c = static_cast<wchar_t>(std::towlower(c));
            }
        }
        return {std::vector<StyleId>(n, fence), static_cast<LineState>(2 + languageIndex(lang) * 2)};
    }
    return line(text, st >= 1 ? 1 : 0, r);
}

// ===================== jit-lock =====================

namespace {

// 0 始まりの行 l の頭の UTF-16 オフセット（行が足りなければ npos）
size_t lineOffset(const std::wstring& t, long long l, size_t from = 0, long long fromLine = 0) {
    size_t pos = from;
    for (long long k = fromLine; k < l; ++k) {
        const size_t nl = t.find(L'\n', pos);
        if (nl == std::wstring::npos) return std::wstring::npos;
        pos = nl + 1;
    }
    return pos;
}

} // namespace

void Highlighter::setOwnStyles(const Buffer& b, std::vector<std::vector<StyleId>> lines) { own_[&b] = std::move(lines); }

void Highlighter::noteChange(const Buffer& b, long long position) {
    own_.erase(&b); // 直接付けた見た目は、その本文のもの
    auto& h = buffers_[&b];
    if (!h.changedFrom || position < *h.changedFrom) h.changedFrom = position;
    ++h.changeCount;
}

void Highlighter::forget(const Buffer& b) {
    buffers_.erase(&b);
    own_.erase(&b);
}

const BufferHighlight* Highlighter::state(const Buffer& b) const {
    auto it = buffers_.find(&b);
    return it == buffers_.end() ? nullptr : &it->second;
}

const std::vector<StyleId>* Highlighter::lineStyles(const Buffer& b, long long line) const {
    if (auto own = own_.find(&b); own != own_.end()) {
        if (line < 0 || line >= static_cast<long long>(own->second.size())) return nullptr;
        return &own->second[static_cast<size_t>(line)];
    }
    const BufferHighlight* h = state(b);
    if (!h || line < 0 || line >= h->validLines || line >= static_cast<long long>(h->lines.size())) return nullptr;
    return &h->lines[static_cast<size_t>(line)];
}

StyleId Highlighter::styleAt(const Buffer& b, long long position) const {
    const long long l = b.lineOf(b.clamp(position)) - 1;
    const auto* ls = lineStyles(b, l);
    if (!ls) return 0;
    const long long col = b.columnOf(b.clamp(position));
    return col >= 0 && col < static_cast<long long>(ls->size()) ? (*ls)[static_cast<size_t>(col)] : 0;
}

long long Highlighter::fontify(Buffer& b, long long lastLine) {
    const perf::Span span("highlight");
    if (auto own = own_.find(&b); own != own_.end()) return static_cast<long long>(own->second.size());
    const SyntaxRules* rules = syntaxOf_ ? syntaxOf_(b.majorMode) : nullptr;
    BufferHighlight& h = buffers_[&b];
    if (!rules) {
        h.clear();
        h.fontMode.clear();
        h.rules = nullptr;
        return 0;
    }
    if (h.fontMode != b.majorMode || h.rules != rules) {
        h.clear();
        h.fontMode = b.majorMode;
        h.rules = rules;
    }
    const std::wstring& t = b.text();
    const long long lineCount = b.lineCount();
    long long n = 0;

    if (h.changedFrom) {
        const long long l = b.lineOf(std::min(*h.changedFrom, b.size())) - 1;
        // 1 回の編集で行の数が変わらないなら、その行だけの変更（差分）。出口の状態が同じなら後ろは付け直さない
        const bool single = h.changeCount == 1 && h.lineCountAtFontify == lineCount;
        h.changedFrom.reset();
        h.changeCount = 0;
        if (l < h.validLines) {
            if (single && l >= 0) {
                const size_t s = lineOffset(t, l);
                if (s != std::wstring::npos) {
                    size_t e = t.find(L'\n', s);
                    if (e == std::wstring::npos) e = t.size();
                    auto [ids, exit] = fontifyLine(t.substr(s, e - s), h.states[static_cast<size_t>(l)], *rules);
                    ++n;
                    const bool same = exit == h.states[static_cast<size_t>(l) + 1];
                    h.lines[static_cast<size_t>(l)] = std::move(ids);
                    if (!same) {
                        h.states[static_cast<size_t>(l) + 1] = exit;
                        h.validLines = l + 1;
                        h.states.resize(static_cast<size_t>(h.validLines) + 1);
                        h.lines.resize(static_cast<size_t>(h.validLines));
                    }
                }
            } else {
                h.validLines = std::max(0LL, l);
                h.states.resize(static_cast<size_t>(h.validLines) + 1);
                h.lines.resize(static_cast<size_t>(h.validLines));
            }
        }
    }
    // 行の数より後ろは持たない
    if (h.validLines > lineCount) {
        h.validLines = lineCount;
        h.states.resize(static_cast<size_t>(h.validLines) + 1);
        h.lines.resize(static_cast<size_t>(h.validLines));
    }
    const long long last = std::min(lastLine, lineCount - 1);
    if (h.validLines <= last) {
        size_t pos = lineOffset(t, h.validLines);
        while (h.validLines <= last && pos != std::wstring::npos) {
            size_t e = t.find(L'\n', pos);
            const bool hasNl = e != std::wstring::npos;
            if (!hasNl) e = t.size();
            auto [ids, exit] = fontifyLine(t.substr(pos, e - pos), h.states[static_cast<size_t>(h.validLines)], *rules);
            h.lines.push_back(std::move(ids));
            h.states.push_back(exit);
            ++h.validLines;
            ++n;
            pos = hasNl ? e + 1 : std::wstring::npos;
        }
    }
    h.lineCountAtFontify = lineCount;
    return n;
}

// ===================== nem.highlight(code, lang) =====================

std::wstring Highlighter::highlightHTML(const std::wstring& code, const std::wstring& language) {
    std::wstring lang = language;
    for (auto& c : lang) c = static_cast<wchar_t>(std::towlower(c));
    const SyntaxRules* rules = embeddedRules(lang, nullptr);
    if (!rules) return escapeHTML(code);

    // 顔の番号 → 名前（見た目が同じ顔は名前の順で最初の物。number は constant と同じ見た目なので f-constant）
    std::unordered_map<StyleId, std::wstring> names;
    for (const auto& nme : faces_.names()) {
        const StyleId i = faces_.id(nme);
        if (i != 0 && !names.count(i)) names[i] = nme;
    }
    std::wstring out;
    LineState state = 0;
    size_t pos = 0;
    bool first = true;
    while (true) {
        size_t e = code.find(L'\n', pos);
        const bool hasNl = e != std::wstring::npos;
        if (!hasNl) e = code.size();
        if (!first) out += L'\n';
        first = false;
        const std::wstring ln = code.substr(pos, e - pos);
        auto [ids, exit] = line(ln, state, *rules);
        state = exit;
        const ClusterMap cm(ln);
        size_t i = 0;
        while (i < cm.count) {
            size_t j = i;
            while (j < cm.count && ids[j] == ids[i]) ++j;
            const std::wstring seg = escapeHTML(ln.substr(cm.off(i), cm.off(j) - cm.off(i)));
            auto it = names.find(ids[i]);
            if (it != names.end()) out += L"<span class=\"f-" + it->second + L"\">" + seg + L"</span>";
            else out += seg;
            i = j;
        }
        if (!hasNl) break;
        pos = e + 1;
    }
    return out;
}

} // namespace nem
