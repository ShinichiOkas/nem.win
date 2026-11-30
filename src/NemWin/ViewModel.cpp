// NemWin: 中核の窓 → 描画の形の変換の実装。ViewModel.h を参照。
#include "NemWin/ViewModel.h"

#include <algorithm>

namespace nem::win {

LayoutNode toLayoutNode(const nem::Layout& layout, const std::vector<nem::Window*>& order) {
    if (layout.kind == nem::Layout::Kind::Leaf) {
        int index = -1;
        for (size_t i = 0; i < order.size(); ++i) {
            if (order[i] == layout.window) { index = static_cast<int>(i); break; }
        }
        return LayoutNode::leaf(index);
    }
    LayoutNode n;
    n.kind = (layout.kind == nem::Layout::Kind::Stacked) ? LayoutNode::Kind::Stacked : LayoutNode::Kind::SideBySide;
    for (const auto& c : layout.children) n.children.push_back(toLayoutNode(c, order));
    return n;
}

bool syncWindowGeometry(nem::Frame& frame, const GridSize& grid) {
    const std::vector<nem::Window*> order = frame.windows();
    bool sizeChanged = false;
    for (const WindowRect& r : layoutWindows(toLayoutNode(frame.layout(), order), grid.cols, grid.rows - 1)) {
        if (r.windowIndex < 0 || static_cast<size_t>(r.windowIndex) >= order.size()) continue;
        nem::Window& w = *order[static_cast<size_t>(r.windowIndex)];
        const long long lines = std::max(1, r.rows - 1);
        const long long columns = std::max(1, r.cols);
        if (w.visibleLines != lines || w.visibleColumns != columns) sizeChanged = true;
        w.visibleLines = lines;
        w.visibleColumns = columns;
        w.ensurePointVisible();
    }
    return sizeChanged;
}

WindowView makeWindowView(const nem::Window& window, bool selected) {
    const nem::Buffer& b = window.buffer();
    WindowView v;
    v.buffer = &b;
    v.point = b.utf16Offset(window.point());
    v.topLine = static_cast<size_t>(std::max<long long>(0, window.startLine() - 1));
    v.selected = selected;
    if (selected && b.markActive) {
        if (auto mark = b.mark()) {
            const long long from = std::min<long long>(*mark, window.point());
            const long long to = std::max<long long>(*mark, window.point());
            if (to > from) {
                v.regionActive = true;
                v.regionStart = b.utf16Offset(from);
                v.regionEnd = b.utf16Offset(to);
            }
        }
    }
    return v;
}

} // namespace nem::win
