// NemCore: バッファの実装（concepts.md §2〜§6）。書記素の境界は OS の ICU（icu.dll の ubrk。W-13）。
#include "NemCore/Buffer.h"
#include "NemCore/Perf.h"

#include <windows.h>
#include <icu.h>

#include <algorithm>
#include <memory>
#include <stdexcept>

namespace nem {

// ---- 書記素の境界（UAX #29 の拡張書記素クラスタ） ----

namespace {

bool isHighSurrogate(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
bool isLowSurrogate(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }

} // namespace

std::vector<size_t> graphemeBoundaries(const std::wstring& text) {
    const perf::Span span("icu.graphemeBoundaries");
    std::vector<size_t> out;
    out.push_back(0);
    if (text.empty()) return out;
    // 区切り器はスレッドごとに 1 つ作って使い回す（作るのは重く、本文の差し替えは軽い）。
    struct Closer { void operator()(UBreakIterator* p) const { ubrk_close(p); } };
    thread_local std::unique_ptr<UBreakIterator, Closer> breaker = [] {
        UErrorCode status = U_ZERO_ERROR;
        UBreakIterator* p = ubrk_open(UBRK_CHARACTER, "", nullptr, 0, &status);
        if (U_FAILURE(status)) throw std::runtime_error("ubrk_open failed");
        return std::unique_ptr<UBreakIterator, Closer>(p);
    }();
    UErrorCode status = U_ZERO_ERROR;
    ubrk_setText(breaker.get(), reinterpret_cast<const UChar*>(text.data()), static_cast<int32_t>(text.size()), &status);
    if (U_FAILURE(status)) throw std::runtime_error("ubrk_setText failed");
    out.reserve(text.size() + 1);
    ubrk_first(breaker.get());
    for (int32_t p = ubrk_next(breaker.get()); p != UBRK_DONE; p = ubrk_next(breaker.get())) out.push_back(static_cast<size_t>(p));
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
    const perf::Span span("buffer.lineCount");
    if (lineCount_ < 0) { // 本文が変わるまで覚える（1 回の打鍵の中で何度も引かれる）
        long long n = 1;
        for (wchar_t c : text_) if (c == L'\n') ++n;
        lineCount_ = n;
    }
    return lineCount_;
}

long long Buffer::lineOf(long long position) const {
    size_t off = utf16Offset(position);
    const perf::Span span("buffer.lineOf");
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
    const perf::Span span("buffer.lineStartOfLine");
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

std::vector<long long> Buffer::lineStarts(long long first, long long last) const {
    std::vector<long long> out;
    const long long count = lineCount();
    if (first < 1) first = 1;
    if (first > count) first = count;
    if (last > count) last = count;
    if (first > last) return out;
    out.reserve(static_cast<size_t>(last - first + 1));
    size_t off = utf16Offset(lineStartOfLine(first));
    for (long long l = first; l <= last; ++l) {
        out.push_back(graphemePosition(off));
        const size_t nl = text_.find(L'\n', off);
        if (nl == std::wstring::npos) break;
        off = nl + 1;
    }
    return out;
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
    const perf::Span span("buffer.insert");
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
    const perf::Span span("buffer.delete");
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
