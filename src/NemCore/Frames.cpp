// NemCore: フレームとフレームの集合の実装（nem.mac の Frames.swift・Editor.swift の窓の操作と同じ規則）。
#include "NemCore/Frames.h"

#include <algorithm>
#include <set>

namespace nem {

namespace {

std::wstring padRight(const std::wstring& s, size_t width) {
    const size_t n = graphemeCount(s);
    if (n >= width) return s;
    return s + std::wstring(width - n, L' ');
}

std::wstring padLeft(const std::wstring& s, size_t width) {
    if (s.size() >= width) return s;
    return std::wstring(width - s.size(), L' ') + s;
}

} // namespace

// ---- Frame ----

Frame::Frame(Buffer& b, int id) : id_(id) {
    owned_.push_back(std::make_unique<Window>(b));
    selected_ = owned_.back().get();
    layout_ = Layout::leaf(selected_);
}

Window& Frame::split(bool sideBySide) {
    if (minibufferSelected()) return *selected_;
    return splitWindow(*selected_, sideBySide);
}

Window& Frame::splitWindow(Window& w, bool sideBySide) {
    if (!layout_.contains(&w)) return w;
    owned_.push_back(std::make_unique<Window>(w.buffer()));
    Window& n = *owned_.back();
    n.gotoPoint(w.point());
    n.visibleLines = w.visibleLines;
    n.visibleColumns = w.visibleColumns;
    std::vector<Layout> pair;
    pair.push_back(Layout::leaf(&w));
    pair.push_back(Layout::leaf(&n));
    layout_ = layout_.replacing(&w, sideBySide ? Layout::sideBySide(std::move(pair)) : Layout::stacked(std::move(pair)));
    return n;
}

void Frame::deleteWindow(Window& w) {
    Layout rest;
    if (!layout_.contains(&w) || !layout_.removing(&w, rest)) throw NemError(L"Attempt to delete minibuffer or sole ordinary window");
    const std::vector<Window*> before = layout_.windows();
    size_t idx = 0;
    for (size_t i = 0; i < before.size(); ++i) {
        if (before[i] == &w) { idx = i; break; }
    }
    layout_ = std::move(rest);
    if (selected_ == &w) {
        const std::vector<Window*> after = layout_.windows();
        selected_ = after[std::min(idx, after.size() - 1)];
    }
    if (returnWindow_ == &w) returnWindow_ = nullptr;
    owned_.erase(std::remove_if(owned_.begin(), owned_.end(),
                                [&](const std::unique_ptr<Window>& p) { return p.get() == &w; }),
                 owned_.end());
}

void Frame::deleteOtherWindows() {
    Window* keep = &workingWindow();
    layout_ = Layout::leaf(keep);
    if (minibuffer_) returnWindow_ = keep;
    if (!minibufferSelected()) selected_ = keep;
    owned_.erase(std::remove_if(owned_.begin(), owned_.end(),
                                [&](const std::unique_ptr<Window>& p) { return p.get() != keep; }),
                 owned_.end());
}

Window& Frame::workingWindow() const {
    if (!minibufferSelected()) return *selected_;
    if (returnWindow_ && layout_.contains(returnWindow_)) return *returnWindow_;
    return *layout_.windows().front();
}

void Frame::enterMinibuffer(Window& mini) {
    returnWindow_ = selected_;
    minibuffer_ = &mini;
    selected_ = &mini;
}

void Frame::leaveMinibuffer() {
    if (!minibuffer_) return;
    selected_ = returnWindow_ && layout_.contains(returnWindow_) ? returnWindow_ : layout_.windows().front();
    minibuffer_ = nullptr;
    returnWindow_ = nullptr;
}

void Frame::reselectMinibuffer() {
    if (!minibuffer_ || selected_ == minibuffer_) return;
    returnWindow_ = selected_;
    selected_ = minibuffer_;
}

void Frame::otherWindow(long long count) {
    std::vector<Window*> ws = layout_.windows();
    if (minibuffer_) ws.push_back(minibuffer_);
    const long long n = static_cast<long long>(ws.size());
    if (n == 0) return;
    long long i = 0;
    for (long long k = 0; k < n; ++k) {
        if (ws[static_cast<size_t>(k)] == selected_) { i = k; break; }
    }
    selected_ = ws[static_cast<size_t>(((i + count) % n + n) % n)];
}

void Frame::selectWindow(Window& w) {
    if (&w == minibuffer_) { selected_ = minibuffer_; return; }
    if (!layout_.contains(&w)) return;
    if (minibufferSelected()) returnWindow_ = &w;
    selected_ = &w;
}

// ---- Frames ----

Frames::Frames(Buffer& b) {
    frames_.push_back(std::make_unique<Frame>(b, nextFrameId_++));
    current_ = frames_.back().get();
}

std::vector<Window*> Frames::allWindows() const {
    std::vector<Window*> out;
    for (const auto& f : frames_) {
        std::vector<Window*> ws = f->windows();
        out.insert(out.end(), ws.begin(), ws.end());
    }
    return out;
}

Frame* Frames::frameOf(const Window* w) const {
    for (const auto& f : frames_) {
        if (f->contains(w)) return f.get();
    }
    return nullptr;
}

Frame& Frames::makeFrame(Buffer& b) {
    frames_.push_back(std::make_unique<Frame>(b, nextFrameId_++));
    current_ = frames_.back().get();
    current_->selectedWindow().gotoPoint(b.point());
    if (frameCreated) frameCreated(*current_);
    return *current_;
}

void Frames::deleteFrame(Frame& f) {
    if (frames_.size() <= 1) throw NemError(L"Attempt to delete the sole visible or iconified frame");
    size_t idx = 0;
    for (size_t i = 0; i < frames_.size(); ++i) {
        if (frames_[i].get() == &f) { idx = i; break; }
    }
    const bool wasCurrent = (current_ == &f);
    // 一覧から外し、いまのフレームを決めてから表示側へ知らせる（nem.mac の deleteFrame の順）。f は知らせ終わるまで生かす
    const std::unique_ptr<Frame> removed = std::move(frames_[idx]);
    frames_.erase(frames_.begin() + static_cast<std::ptrdiff_t>(idx));
    if (wasCurrent) current_ = frames_[std::min(idx, frames_.size() - 1)].get();
    if (frameDeleted) frameDeleted(*removed);
    if (frameRaised) frameRaised(*current_);
}

void Frames::deleteOtherFrames() {
    std::vector<Frame*> others;
    for (const auto& f : frames_) {
        if (f.get() != current_) others.push_back(f.get());
    }
    for (Frame* f : others) deleteFrame(*f);
}

void Frames::otherFrame(long long count) {
    const long long n = static_cast<long long>(frames_.size());
    if (n <= 1) return;
    long long i = 0;
    for (long long k = 0; k < n; ++k) {
        if (frames_[static_cast<size_t>(k)].get() == current_) { i = k; break; }
    }
    selectFrame(*frames_[static_cast<size_t>(((i + count) % n + n) % n)]);
    if (frameRaised) frameRaised(*current_);
}

void Frames::selectFrame(Frame& f) {
    if (&f == current_) return;
    for (const auto& p : frames_) {
        if (p.get() == &f) { current_ = &f; return; }
    }
}

void Frames::replaceBuffer(Buffer& b, Buffer& fallback) {
    for (Window* w : allWindows()) {
        if (&w->buffer() == &b) w->show(fallback);
    }
}

// ---- コマンドの戻り値 ----

Value bufferListValue(const std::vector<Buffer*>& buffers) {
    std::vector<Value> out;
    out.reserve(buffers.size());
    for (const Buffer* b : buffers) {
        Value o = Value::obj();
        o.set(L"name", Value::string(b->name()));
        o.set(L"file", b->filePath().empty() ? Value::null() : Value::string(b->filePath()));
        o.set(L"modified", Value::boolean(b->modified()));
        o.set(L"size", Value::integer(b->size()));
        out.push_back(std::move(o));
    }
    return Value::array(std::move(out));
}

Value windowListValue(const Frame& f) {
    std::vector<Value> out;
    const std::vector<Window*> ws = f.windows();
    for (size_t i = 0; i < ws.size(); ++i) {
        Value o = Value::obj();
        o.set(L"index", Value::integer(static_cast<long long>(i)));
        o.set(L"buffer", Value::string(ws[i]->buffer().name()));
        o.set(L"point", Value::integer(ws[i]->point()));
        o.set(L"selected", Value::boolean(ws[i] == &f.selectedWindow()));
        out.push_back(std::move(o));
    }
    return Value::array(std::move(out));
}

Value frameListValue(const Frames& fs) {
    std::vector<Value> out;
    for (const auto& f : fs.all()) {
        Value o = Value::obj();
        o.set(L"id", Value::integer(f->id()));
        o.set(L"buffer", Value::string(f->workingWindow().buffer().name())); // ミニバッファに居れば戻り先の窓のもの
        o.set(L"windows", Value::integer(static_cast<long long>(f->windows().size())));
        o.set(L"selected", Value::boolean(f.get() == &fs.current()));
        out.push_back(std::move(o));
    }
    return Value::array(std::move(out));
}

std::wstring bufferListText(const std::vector<Buffer*>& buffers, const Buffer* current,
                            std::vector<std::pair<long long, std::wstring>>* lineItems) {
    // 名前は切らない。列の幅は最も長い名前に合わせる（20 字より短くはしない）
    size_t w = 20;
    for (const Buffer* b : buffers) w = std::max(w, graphemeCount(b->name()));
    std::vector<std::wstring> lines;
    lines.push_back(L" MR " + padRight(L"Buffer", w) + L"  Size  File");
    lines.push_back(L" -- " + padRight(L"------", w) + L"  ----  ----");
    if (lineItems) lineItems->clear();
    for (const Buffer* b : buffers) {
        const std::wstring flag = std::wstring(b == current ? L"." : L" ") + (b->modified() ? L"*" : L" ");
        if (lineItems) lineItems->push_back({static_cast<long long>(lines.size()) + 1, b->name()});
        lines.push_back(L" " + flag + L" " + padRight(b->name(), w) + L" " + padLeft(std::to_wstring(b->size()), 6) +
                        L"  " + b->filePath());
    }
    std::wstring out;
    for (const std::wstring& l : lines) out += l + L"\n";
    return out;
}

Buffer* otherBuffer(const std::vector<Buffer*>& buffers, const Frames& fs, const Buffer* current) {
    std::set<const Buffer*> shown;
    for (const Window* w : fs.allWindows()) shown.insert(&w->buffer());
    for (Buffer* b : buffers) {
        if (shown.find(b) == shown.end()) return b;
    }
    for (Buffer* b : buffers) {
        if (b != current) return b;
    }
    return nullptr;
}

} // namespace nem
