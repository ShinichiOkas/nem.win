// NemWin: 中核の窓 → 描画の形の変換の実装。ViewModel.h を参照。
#include "NemWin/ViewModel.h"

#include <algorithm>

namespace nem::win {

namespace {

// i の位置の 1 コードポイントを読んで i を進める。
char32_t takeCodePoint(const std::wstring& s, size_t& i) {
    const wchar_t hi = s[i++];
    if (hi >= 0xD800 && hi <= 0xDBFF && i < s.size() && s[i] >= 0xDC00 && s[i] <= 0xDFFF)
        return 0x10000 + ((static_cast<char32_t>(hi) - 0xD800) << 10) + (static_cast<char32_t>(s[i++]) - 0xDC00);
    return hi;
}

// 先頭から columns 桁に収まるところまでの長さ（UTF-16。全角は割らない）。
size_t prefixWithin(const std::wstring& s, int columns) {
    int col = 0;
    size_t i = 0;
    while (i < s.size()) {
        const size_t start = i;
        const char32_t cp = takeCodePoint(s, i);
        const int w = Grid::cellsAt(s, i, cp);
        if (col + w > columns) return start;
        col += w;
    }
    return s.size();
}

// 末尾が columns 桁に収まるように頭を削るときの開始位置（UTF-16。結合文字だけが頭に残らないようにする）。
size_t suffixStartWithin(const std::wstring& s, int columns) {
    int width = Grid::textWidth(s);
    size_t i = 0;
    while (i < s.size() && width > columns) {
        const char32_t cp = takeCodePoint(s, i);
        width -= Grid::cellsAt(s, i, cp);
    }
    if (i > 0) {
        while (i < s.size()) {
            size_t next = i;
            if (Grid::charWidth(takeCodePoint(s, next)) != 0) break;
            i = next;
        }
    }
    return i;
}

} // namespace

std::wstring minibufferDisplay(const std::wstring& input, bool secret) {
    if (secret) return std::wstring(input.size(), L'*');
    std::wstring out = input;
    std::replace(out.begin(), out.end(), L'\n', L'↵');
    return out;
}

MinibufferLine fitMinibuffer(const std::wstring& prompt, const std::wstring& input, size_t inputCursor,
                             const std::wstring& note, const std::wstring& composition, int columns) {
    const size_t c = std::min(inputCursor, input.size());
    const std::wstring before = input.substr(0, c);
    const std::wstring after = input.substr(c) + note;
    columns = std::max(columns, 1);

    // カーソルの所で空ける桁: 未確定文字列があればその幅とキャレットの 1 桁、無ければカーソルの下の 1 字。
    int cursorCells = 1;
    if (!composition.empty()) {
        cursorCells = Grid::textWidth(composition) + 1;
    } else if (!after.empty()) {
        size_t i = 0;
        const char32_t cp = takeCodePoint(after, i);
        cursorCells = std::max(1, Grid::cellsAt(after, i, cp));
    }
    const int wanted = std::max(cursorCells, Grid::textWidth(after)); // カーソルから後ろに見せたい桁
    const std::wstring all = prompt + input + note;
    const MinibufferLine whole{all.substr(0, prefixWithin(all, columns)), prompt.size() + c};
    if (Grid::textWidth(prompt + before) + wanted <= columns) return whole;

    const bool keepPrompt = Grid::textWidth(prompt) <= columns / 2;
    const std::wstring head = keepPrompt ? prompt : std::wstring();
    std::wstring body = keepPrompt ? before : prompt + before;
    const int room = std::max(1, columns - Grid::textWidth(head) - 1); // 1 桁は "$"
    constexpr int kContext = 8;                                          // 注記が長くても、打っている所の手前はこれだけ残す
    const int context = std::min(kContext, Grid::textWidth(body));
    const int tail = std::min(wanted, std::max(cursorCells, room - context));
    const size_t cut = suffixStartWithin(body, std::max(0, room - tail));
    if (cut == 0) return whole; // 打った所は削らずに済む（はみ出すのは注記の後ろだけ）
    body.erase(0, cut);

    MinibufferLine out;
    const std::wstring shown = head + L"$" + body;
    out.cursor = shown.size();
    const std::wstring full = shown + after;
    out.text = full.substr(0, std::max(prefixWithin(full, columns), std::min(out.cursor, full.size())));
    return out;
}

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

WindowView makeWindowView(const nem::Window& window, bool selected, const std::optional<GraphemeRange>& match) {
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
    if (selected && match && match->second > match->first) {
        v.matchActive = true;
        v.matchStart = b.utf16Offset(match->first);
        v.matchEnd = b.utf16Offset(match->second);
    }
    return v;
}

std::wstring modeLineText(const nem::Window& window, const nem::FileCoding& coding, bool readOnly, bool terminal,
                          const std::wstring& modeName) {
    const nem::Buffer& b = window.buffer();
    std::wstring s = L" ";
    s += coding.encoding == nem::Encoding::Utf8 ? L'U' : L'S';
    s += coding.lineEnding == nem::LineEnding::Lf ? L':' : L'\\';
    if (readOnly && !terminal) s += b.modified() ? L"%*" : L"%%";
    else s += b.modified() ? L"**" : L"--";
    const long long lines = b.lineCount();
    const long long visible = std::max<long long>(1, window.visibleLines);
    const long long first = std::max<long long>(0, window.startLine() - 1);
    std::wstring where;
    if (lines <= visible) where = L"All";
    else if (first == 0) where = L"Top";
    else if (first + visible >= lines) where = L"Bot";
    else where = std::to_wstring(first * 100 / std::max<long long>(1, lines - visible)) + L"%";
    s += L"  " + b.name() + L"    " + where;
    s += L"  L" + std::to_wstring(b.lineOf(window.point())) + L"  C" + std::to_wstring(b.columnOf(window.point()));
    s += L"    (" + modeName + L")";
    return s;
}

} // namespace nem::win
