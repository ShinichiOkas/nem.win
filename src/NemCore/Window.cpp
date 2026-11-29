// NemCore: 窓と窓の並びの木の実装（nem.mac の Window.swift と同じ規則）。
#include "NemCore/Window.h"

#include <algorithm>

namespace nem {

int Window::nextId_ = 1;

Window::Window(Buffer& b) : id_(nextId_++), buffer_(&b) {
    point_ = b.makeMarker(b.point());
    start_ = b.makeMarker(0);
}

void Window::setStartLine(long long line) {
    start_->position = buffer_->lineStartOfLine(std::max<long long>(1, line));
}

void Window::show(Buffer& b) {
    if (&b == buffer_) return;
    // 前のバッファにはこの窓のポイントを書き戻す（次にそのバッファを出すときの既定）
    buffer_->setPoint(point_->position);
    buffer_ = &b;
    point_ = b.makeMarker(b.point());
    start_ = b.makeMarker(0);
    recenterRequested = true;
}

long long Window::ensurePointVisible() {
    const Buffer& b = *buffer_;
    const long long pl = b.lineOf(point_->position);
    long long sl = b.lineOf(start_->position);
    const long long n = std::max<long long>(1, visibleLines);
    if (recenterRequested) {
        sl = std::max<long long>(1, pl - n / 2);
        recenterRequested = false;
    } else if (pl < sl || pl >= sl + n) {
        sl = std::max<long long>(1, pl - n / 2);
    }
    start_->position = b.lineStartOfLine(sl);
    return sl;
}

void Window::scrollByLines(long long d) {
    const Buffer& b = *buffer_;
    const long long sl = std::max<long long>(1, std::min(b.lineCount(), b.lineOf(start_->position) + d));
    start_->position = b.lineStartOfLine(sl);
    const long long pl = b.lineOf(point_->position);
    const long long n = std::max<long long>(1, visibleLines);
    if (pl < sl) point_->position = b.lineStartOfLine(sl);
    else if (pl >= sl + n) point_->position = b.lineStartOfLine(std::min(b.lineCount(), sl + n - 1));
}

// ---- Layout ----

Layout Layout::leaf(Window* w) {
    Layout l;
    l.kind = Kind::Leaf;
    l.window = w;
    return l;
}

Layout Layout::stacked(std::vector<Layout> c) {
    Layout l;
    l.kind = Kind::Stacked;
    l.children = std::move(c);
    return l;
}

Layout Layout::sideBySide(std::vector<Layout> c) {
    Layout l;
    l.kind = Kind::SideBySide;
    l.children = std::move(c);
    return l;
}

std::vector<Window*> Layout::windows() const {
    std::vector<Window*> out;
    if (kind == Kind::Leaf) {
        if (window) out.push_back(window);
        return out;
    }
    for (const Layout& c : children) {
        std::vector<Window*> sub = c.windows();
        out.insert(out.end(), sub.begin(), sub.end());
    }
    return out;
}

bool Layout::contains(const Window* w) const {
    if (kind == Kind::Leaf) return window == w;
    for (const Layout& c : children) {
        if (c.contains(w)) return true;
    }
    return false;
}

Layout Layout::replacing(const Window* target, const Layout& replacement) const {
    if (kind == Kind::Leaf) return window == target ? replacement : *this;
    Layout l;
    l.kind = kind;
    l.children.reserve(children.size());
    for (const Layout& c : children) l.children.push_back(c.replacing(target, replacement));
    return l;
}

bool Layout::removing(const Window* target, Layout& out) const {
    if (kind == Kind::Leaf) {
        if (window == target) return false;
        out = *this;
        return true;
    }
    std::vector<Layout> rest;
    for (const Layout& c : children) {
        Layout r;
        if (c.removing(target, r)) rest.push_back(std::move(r));
    }
    if (rest.empty()) return false;
    if (rest.size() == 1) {
        out = std::move(rest[0]);
        return true;
    }
    Layout l;
    l.kind = kind;
    l.children = std::move(rest);
    out = std::move(l);
    return true;
}

std::vector<Layout::Placement> Layout::assign(const Rect& r) const {
    std::vector<Placement> out;
    if (kind == Kind::Leaf) {
        if (window) out.push_back({window, r});
        return out;
    }
    const long n = static_cast<long>(children.size());
    if (n == 0) return out;
    for (long i = 0; i < n; ++i) {
        Rect sub = r;
        if (kind == Kind::Stacked) {
            // 上下に等分（端数は最後の窓に寄せる）
            const long y0 = r.y + r.height * i / n;
            const long y1 = r.y + r.height * (i + 1) / n;
            sub.y = y0;
            sub.height = y1 - y0;
        } else {
            const long x0 = r.x + r.width * i / n;
            const long x1 = r.x + r.width * (i + 1) / n;
            sub.x = x0;
            sub.width = x1 - x0;
        }
        std::vector<Placement> p = children[static_cast<size_t>(i)].assign(sub);
        out.insert(out.end(), p.begin(), p.end());
    }
    return out;
}

} // namespace nem
