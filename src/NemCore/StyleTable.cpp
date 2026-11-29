#include "NemCore/StyleTable.h"

#include <functional>

namespace nem {

namespace {

inline void mix(std::size_t& h, std::size_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
}

std::size_t hashColor(const Color& c) {
    std::size_t h = static_cast<std::size_t>(c.kind);
    mix(h, c.index);
    mix(h, (static_cast<std::size_t>(c.r) << 16) | (static_cast<std::size_t>(c.g) << 8) | c.b);
    if (!c.name.empty()) mix(h, std::hash<std::wstring>()(c.name));
    return h;
}

} // namespace

std::size_t FaceStyleHash::operator()(const FaceStyle& s) const noexcept {
    std::size_t h = hashColor(s.fg);
    mix(h, hashColor(s.bg));
    mix(h, (s.bold ? 1u : 0u) | (s.italic ? 2u : 0u) | (s.underline ? 4u : 0u) | (s.strike ? 8u : 0u));
    return h;
}

StyleTable::StyleTable() {
    styles_.push_back(FaceStyle());
    ids_.emplace(FaceStyle(), 0u);
}

StyleId StyleTable::id(const FaceStyle& s) {
    auto it = ids_.find(s);
    if (it != ids_.end()) return it->second;
    const StyleId n = static_cast<StyleId>(styles_.size());
    styles_.push_back(s);
    ids_.emplace(s, n);
    return n;
}

const FaceStyle& StyleTable::style(StyleId i) const {
    return i < styles_.size() ? styles_[i] : styles_[0];
}

StyleId StyleTable::overlay(StyleId base, StyleId face) {
    const std::uint64_t key = (static_cast<std::uint64_t>(base) << 32) | face;
    auto it = overlays_.find(key);
    if (it != overlays_.end()) return it->second;
    FaceStyle st = style(base);
    const FaceStyle f = style(face);
    if (!f.bg.isDefault()) st.bg = f.bg;
    if (st.fg.isDefault()) st.fg = f.fg;
    const StyleId v = id(st);
    overlays_.emplace(key, v);
    return v;
}

} // namespace nem
