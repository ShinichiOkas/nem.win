// NemCore: バッファの実装（concepts.md §2〜§6）。書記素の境界は自前の UAX #29 の近似（W-13 の仮）。
#include "NemCore/Buffer.h"

#include <windows.h>

#include <algorithm>

namespace nem {

// ---- 書記素の境界（UAX #29 の近似） ----

namespace {

bool isHighSurrogate(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
bool isLowSurrogate(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }

// text[i] から 1 コードポイントを読む。読んだ UTF-16 の単位数を len に返す。
unsigned codePointAt(const std::wstring& t, size_t i, size_t& len) {
    wchar_t c = t[i];
    if (isHighSurrogate(c) && i + 1 < t.size() && isLowSurrogate(t[i + 1])) {
        len = 2;
        return 0x10000u + ((static_cast<unsigned>(c) - 0xD800u) << 10) + (static_cast<unsigned>(t[i + 1]) - 0xDC00u);
    }
    len = 1;
    return static_cast<unsigned>(c);
}

bool isRegionalIndicator(unsigned cp) { return cp >= 0x1F1E6 && cp <= 0x1F1FF; }
bool isZwj(unsigned cp) { return cp == 0x200D; }

// 拡張（結合文字・異体字選択子・肌の色・タグ・ZWJ・ZWNJ など）。
bool isExtend(const std::wstring& t, size_t i, size_t len, unsigned cp) {
    if (cp == 0x200C || cp == 0x200D) return true;                 // ZWNJ・ZWJ
    if (cp >= 0xFE00 && cp <= 0xFE0F) return true;                 // 異体字選択子
    if (cp >= 0xE0100 && cp <= 0xE01EF) return true;               // 異体字選択子（補助）
    if (cp >= 0x1F3FB && cp <= 0x1F3FF) return true;               // 肌の色
    if (cp >= 0xE0020 && cp <= 0xE007F) return true;               // タグ（地域の旗）
    if (cp >= 0x0300 && cp <= 0x036F) return true;                 // 結合ダイアクリティカルマーク
    if (cp >= 0x1AB0 && cp <= 0x1AFF) return true;
    if (cp >= 0x1DC0 && cp <= 0x1DFF) return true;
    if (cp >= 0x20D0 && cp <= 0x20FF) return true;
    if (cp >= 0xFE20 && cp <= 0xFE2F) return true;
    if (cp == 0x3099 || cp == 0x309A) return true;                 // 結合の濁点・半濁点
    // それ以外は OS の分類（非スペーシング・ダイアクリティカル・母音記号）で見る。
    WORD type = 0;
    if (GetStringTypeW(CT_CTYPE3, t.data() + i, static_cast<int>(len), &type)) {
        if (type & (C3_NONSPACING | C3_DIACRITIC | C3_VOWELMARK)) return true;
    }
    return false;
}

// 絵文字らしいもの（Extended_Pictographic の近似）。ZWJ の連結に使う。
bool isPictographic(unsigned cp) {
    if (cp >= 0x1F000 && cp <= 0x1FAFF) return true;
    if (cp >= 0x2600 && cp <= 0x27BF) return true;
    if (cp >= 0x2300 && cp <= 0x23FF) return true;
    if (cp >= 0x2B00 && cp <= 0x2BFF) return true;
    if (cp >= 0x2194 && cp <= 0x21AA) return true;
    if (cp >= 0x25AA && cp <= 0x25FE) return true;
    switch (cp) {
    case 0x00A9: case 0x00AE: case 0x203C: case 0x2049: case 0x2122: case 0x2139: case 0x24C2:
    case 0x3030: case 0x303D: case 0x3297: case 0x3299:
        return true;
    default: return false;
    }
}

// ハングルの字母（L・V・T）と音節（LV・LVT）。
enum class Hangul { None, L, V, T, LV, LVT };
Hangul hangulOf(unsigned cp) {
    if ((cp >= 0x1100 && cp <= 0x115F) || (cp >= 0xA960 && cp <= 0xA97C)) return Hangul::L;
    if ((cp >= 0x1160 && cp <= 0x11A7) || (cp >= 0xD7B0 && cp <= 0xD7C6)) return Hangul::V;
    if ((cp >= 0x11A8 && cp <= 0x11FF) || (cp >= 0xD7CB && cp <= 0xD7FB)) return Hangul::T;
    if (cp >= 0xAC00 && cp <= 0xD7A3) return ((cp - 0xAC00) % 28 == 0) ? Hangul::LV : Hangul::LVT;
    return Hangul::None;
}

bool isControl(unsigned cp) {
    if (cp == 0x200C || cp == 0x200D) return false;
    return cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || cp == 0x2028 || cp == 0x2029;
}

} // namespace

std::vector<size_t> graphemeBoundaries(const std::wstring& text) {
    std::vector<size_t> out;
    out.push_back(0);
    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        size_t len = 0;
        unsigned cp = codePointAt(text, i, len);
        size_t j = i + len;

        // GB3: CR LF
        if (cp == 0x0D) {
            if (j < n && text[j] == 0x0A) ++j;
            i = j; out.push_back(i); continue;
        }
        // GB4/GB5: 制御文字は単独
        if (isControl(cp)) { i = j; out.push_back(i); continue; }

        unsigned prev = cp;
        int riCount = isRegionalIndicator(cp) ? 1 : 0;
        bool prevZwj = false;
        bool prevPict = isPictographic(cp);
        Hangul prevH = hangulOf(cp);

        while (j < n) {
            size_t len2 = 0;
            unsigned next = codePointAt(text, j, len2);
            if (next == 0x0D || next == 0x0A || isControl(next)) break;

            bool join = false;
            // GB9/GB9a: 拡張文字はつなぐ
            if (isExtend(text, j, len2, next)) {
                join = true;
            }
            // GB11: 絵文字 ZWJ 絵文字
            else if (prevZwj && prevPict && isPictographic(next)) {
                join = true;
            }
            // GB12/GB13: 地域表示記号は 2 つずつ
            else if (isRegionalIndicator(prev) && isRegionalIndicator(next) && (riCount % 2) == 1) {
                join = true;
            }
            // GB6〜GB8: ハングル
            else {
                Hangul h = hangulOf(next);
                if (h != Hangul::None && prevH != Hangul::None) {
                    if (prevH == Hangul::L && (h == Hangul::L || h == Hangul::V || h == Hangul::LV || h == Hangul::LVT)) join = true;
                    else if ((prevH == Hangul::LV || prevH == Hangul::V) && (h == Hangul::V || h == Hangul::T)) join = true;
                    else if ((prevH == Hangul::LVT || prevH == Hangul::T) && h == Hangul::T) join = true;
                }
            }
            if (!join) break;

            if (isZwj(next)) { prevZwj = true; }
            else {
                prevZwj = false;
                if (!isExtend(text, j, len2, next)) { prevPict = isPictographic(next); prevH = hangulOf(next); }
            }
            if (isRegionalIndicator(next)) ++riCount;
            prev = next;
            j += len2;
        }
        i = j;
        out.push_back(i);
    }
    return out;
}

size_t graphemeCount(const std::wstring& text) {
    return graphemeBoundaries(text).size() - 1;
}

bool isWordChar(const std::wstring& text, size_t utf16Index) {
    if (utf16Index >= text.size()) return false;
    wchar_t c = text[utf16Index];
    if (c == L'_') return true;
    size_t len = 1;
    if (isHighSurrogate(c) && utf16Index + 1 < text.size() && isLowSurrogate(text[utf16Index + 1])) len = 2;
    WORD type = 0;
    if (!GetStringTypeW(CT_CTYPE1, text.data() + utf16Index, static_cast<int>(len), &type)) return false;
    return (type & (C1_ALPHA | C1_DIGIT)) != 0;
}

// ---- Buffer ----

Buffer::Buffer(std::wstring name) : name_(std::move(name)) {
    point_ = std::make_shared<Marker>();
    markers_.push_back(point_);
}

const std::vector<size_t>& Buffer::boundaries() const {
    if (!boundariesValid_) {
        boundaries_ = graphemeBoundaries(text_);
        boundariesValid_ = true;
    }
    return boundaries_;
}

long long Buffer::size() const {
    return static_cast<long long>(boundaries().size()) - 1;
}

long long Buffer::clamp(long long position) const {
    long long s = size();
    if (position < 0) return 0;
    if (position > s) return s;
    return position;
}

size_t Buffer::utf16Offset(long long graphemePosition) const {
    const auto& b = boundaries();
    long long p = clamp(graphemePosition);
    return b[static_cast<size_t>(p)];
}

long long Buffer::graphemePosition(size_t utf16Offset) const {
    const auto& b = boundaries();
    // 途中に落ちたら次の書記素の頭（§3.1）
    auto it = std::lower_bound(b.begin(), b.end(), utf16Offset);
    if (it == b.end()) return size();
    return static_cast<long long>(it - b.begin());
}

std::wstring Buffer::substring(long long start, long long end) const {
    if (start > end) std::swap(start, end);
    size_t a = utf16Offset(start), z = utf16Offset(end);
    return text_.substr(a, z - a);
}

std::wstring Buffer::graphemeAt(long long position) const {
    if (position < 0 || position >= size()) return L"";
    return substring(position, position + 1);
}

// ---- 行と桁 ----

long long Buffer::lineCount() const {
    long long n = 1;
    for (wchar_t c : text_) if (c == L'\n') ++n;
    return n;
}

long long Buffer::lineOf(long long position) const {
    size_t off = utf16Offset(position);
    long long n = 1;
    for (size_t i = 0; i < off; ++i) if (text_[i] == L'\n') ++n;
    return n;
}

long long Buffer::lineStart(long long position) const {
    size_t off = utf16Offset(position);
    if (off == 0) return 0;
    size_t nl = text_.rfind(L'\n', off - 1);
    if (nl == std::wstring::npos) return 0;
    return graphemePosition(nl + 1);
}

long long Buffer::lineEnd(long long position) const {
    size_t off = utf16Offset(position);
    size_t nl = text_.find(L'\n', off);
    if (nl == std::wstring::npos) return size();
    return graphemePosition(nl);
}

long long Buffer::lineStartOfLine(long long line) const {
    long long count = lineCount();
    if (line < 1) line = 1;
    if (line > count) line = count;
    size_t off = 0;
    for (long long l = 1; l < line; ++l) {
        size_t nl = text_.find(L'\n', off);
        if (nl == std::wstring::npos) break;
        off = nl + 1;
    }
    return graphemePosition(off);
}

long long Buffer::columnOf(long long position) const {
    return clamp(position) - lineStart(position);
}

// ---- 目印 ----

std::shared_ptr<Marker> Buffer::makeMarker(long long position, bool insertionType) {
    auto m = std::make_shared<Marker>();
    m->position = clamp(position);
    m->insertionType = insertionType;
    markers_.push_back(m);
    return m;
}

std::optional<long long> Buffer::mark() const {
    if (!mark_) return std::nullopt;
    return mark_->position;
}

void Buffer::setMark(long long p) {
    if (!mark_) mark_ = makeMarker(p);
    else mark_->position = clamp(p);
}

void Buffer::clearMark() {
    mark_.reset();
    markActive = false;
}

void Buffer::adjustMarkersForInsert(long long position, long long count) {
    for (auto it = markers_.begin(); it != markers_.end();) {
        auto m = it->lock();
        if (!m) { it = markers_.erase(it); continue; }
        if (m->position > position || (m->position == position && m->insertionType)) m->position += count;
        ++it;
    }
}

void Buffer::adjustMarkersForDelete(long long start, long long end) {
    long long removed = end - start;
    for (auto it = markers_.begin(); it != markers_.end();) {
        auto m = it->lock();
        if (!m) { it = markers_.erase(it); continue; }
        if (m->position > end) m->position -= removed;
        else if (m->position > start) m->position = start; // 範囲の中は頭へ寄る
        ++it;
    }
}

// ---- 編集 ----

void Buffer::record(UndoRecord r) {
    if (!recording_) return;
    undo_.push_back(std::move(r));
}

void Buffer::insert(long long position, const std::wstring& t) {
    if (t.empty()) return;
    position = clamp(position);
    long long before = size();
    size_t off = utf16Offset(position);
    text_.insert(off, t);
    invalidate();
    long long after = size();
    adjustMarkersForInsert(position, after - before);
    record(UndoRecord{UndoRecord::Kind::Insert, position, t});
    modified_ = true;
    if (onChanged) onChanged(*this, position);
}

std::wstring Buffer::deleteRange(long long start, long long end) {
    start = clamp(start);
    end = clamp(end);
    if (start > end) std::swap(start, end);
    if (start == end) return L"";
    size_t a = utf16Offset(start), z = utf16Offset(end);
    std::wstring removed = text_.substr(a, z - a);
    text_.erase(a, z - a);
    invalidate();
    adjustMarkersForDelete(start, end);
    record(UndoRecord{UndoRecord::Kind::Delete, start, removed});
    modified_ = true;
    if (onChanged) onChanged(*this, start);
    return removed;
}

void Buffer::setText(const std::wstring& t) {
    text_ = t;
    invalidate();
    undo_.clear();
    for (auto it = markers_.begin(); it != markers_.end();) {
        auto m = it->lock();
        if (!m) { it = markers_.erase(it); continue; }
        m->position = clamp(m->position);
        ++it;
    }
    modified_ = false;
    if (onChanged) onChanged(*this, 0); // 全体の置き換えは先頭から付け直す
}

void Buffer::append(const std::wstring& t) {
    insert(size(), t);
}

// ---- 取り消し ----

void Buffer::undoBoundary() {
    if (undo_.empty()) return;
    if (undo_.back().kind == UndoRecord::Kind::Boundary) return;
    undo_.push_back(UndoRecord{UndoRecord::Kind::Boundary, 0, L""});
}

bool Buffer::canUndo() const {
    for (const auto& r : undo_) if (r.kind != UndoRecord::Kind::Boundary) return true;
    return false;
}

std::optional<long long> Buffer::undoOnce() {
    // 末尾の区切りを捨てる
    while (!undo_.empty() && undo_.back().kind == UndoRecord::Kind::Boundary) undo_.pop_back();
    if (undo_.empty()) return std::nullopt;
    recording_ = false;
    long long pointAfter = point();
    while (!undo_.empty() && undo_.back().kind != UndoRecord::Kind::Boundary) {
        UndoRecord r = undo_.back();
        undo_.pop_back();
        if (r.kind == UndoRecord::Kind::Insert) {
            long long n = static_cast<long long>(graphemeCount(r.text));
            deleteRange(r.position, r.position + n);
            pointAfter = r.position;
        } else {
            insert(r.position, r.text);
            pointAfter = r.position + static_cast<long long>(graphemeCount(r.text));
        }
    }
    recording_ = true;
    // 取り消しで戻っても modified は下りない（§2.6・W-16）
    modified_ = true;
    setPoint(pointAfter);
    return pointAfter;
}

} // namespace nem
