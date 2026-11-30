// NemWin: 中核の窓 → 描画の形の変換の実装。ViewModel.h を参照。
#include "NemWin/ViewModel.h"

#include "NemCore/Editor.h"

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

bool applyFontOptions(Renderer& renderer, const nem::OptionRegistry& options) {
    const nem::Value size = options.value(L"font-size", nullptr);
    const nem::Value family = options.value(L"font-family", nullptr);
    const long long points = size.isInt() && size.i > 0 ? std::min<long long>(size.i, 400) : 13;
    return renderer.setFont(static_cast<float>(points) * 96.0f / 72.0f, family.isString() ? family.s : std::wstring());
}

int tabWidthOf(const nem::OptionRegistry& options, const nem::Buffer& buffer) {
    const nem::Value v = options.value(L"tab-width", &buffer);
    return v.isInt() ? static_cast<int>(std::max<long long>(1, std::min<long long>(v.i, 1000))) : 8;
}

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
    const MinibufferLine whole{all.substr(0, prefixWithin(all, columns)), prompt.size() + c, prompt.size(), 0};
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
    // 見えている入力の始まり: 問いを残したときは "$" の後ろ。問いごと送ったときは、残った問いの分だけ後ろ。
    const size_t promptShown = keepPrompt || cut >= prompt.size() ? 0 : prompt.size() - cut;
    out.inputStart = head.size() + 1 + promptShown;
    out.inputSkipped = keepPrompt ? cut : (cut > prompt.size() ? cut - prompt.size() : 0);
    return out;
}

MinibufferLine coreMinibufferLine(const nem::Editor& editor, const std::wstring& composition, int columns) {
    const nem::MinibufferRead& read = *editor.minibufferState();
    const bool inMinibuffer = editor.minibufferSelected();
    // 打っている所（カーソルと、後ろに一時的に出す注記）が見えるように横へ送る。
    //   C-x o で他の窓に居る間も 1 行は出したままで、カーソルはそちらの窓に出る。
    const nem::Buffer& input = editor.minibufferBuffer();
    const long long point = inMinibuffer ? input.point() : editor.minibufferWindow().point();
    return fitMinibuffer(read.prompt, minibufferDisplay(input.text(), read.secret), input.utf16Offset(point), read.note,
                         inMinibuffer ? composition : std::wstring(), columns);
}

PointerHit hitFrame(const LayoutNode& root, const GridSize& grid, double cellWidth, double cellHeight, int x, int y) {
    PointerHit hit;
    if (x < 0 || y < 0 || cellWidth <= 0 || cellHeight <= 0) return hit;
    const double column = x / cellWidth;
    const int row = static_cast<int>(y / cellHeight);
    if (row >= grid.rows - 1) {
        hit.area = PointerHit::Area::Minibuffer;
        hit.column = column;
        return hit;
    }
    for (const WindowRect& r : layoutWindows(root, grid.cols, grid.rows - 1)) {
        if (r.windowIndex < 0 || row < r.row || row >= r.row + r.rows) continue;
        const bool rightmost = r.col + r.cols >= grid.cols;
        if (column < r.col || (!rightmost && column >= r.col + r.cols)) continue;
        const int inside = row - r.row;
        hit.area = inside < r.rows - 1 ? PointerHit::Area::Text : PointerHit::Area::Modeline;
        hit.windowIndex = r.windowIndex;
        hit.windowColumns = r.cols;
        hit.row = std::max(0, std::min(inside, r.rows - 2));
        hit.column = column - r.col;
        return hit;
    }
    return hit;
}

long long positionAtCell(const nem::Window& window, int windowColumns, int row, double column, bool cellGrid, int tabWidth) {
    const nem::Buffer& b = window.buffer();
    const long long line = std::max<long long>(1, std::min(b.lineCount(), window.startLine() + std::max(0, row)));
    const long long start = b.lineStartOfLine(line);
    const long long end = b.lineEnd(start);
    const size_t start16 = b.utf16Offset(start);
    const std::wstring_view text = std::wstring_view(b.text()).substr(start16, b.utf16Offset(end) - start16);
    // 描画と同じ: ポイントのある行だけ左へ送ってある
    int scrolled = 0;
    if (b.lineOf(window.point()) == line)
        scrolled = lineScrollColumns(Grid::columnOf(text, b.utf16Offset(window.point()) - start16, tabWidth), windowColumns);
    const double target = std::max(0.0, column) + scrolled;
    const int tab = tabWidth > 0 ? tabWidth : 8;
    int left = 0;
    size_t from = 0;
    for (long long g = start; g < end; ++g) {
        const size_t to = b.utf16Offset(g + 1) - start16;
        const std::wstring_view piece = text.substr(from, to - from);
        from = to;
        // 書記素ごとの幅の和は Grid::textWidth（行の頭から）と同じ。TAB だけは行の中の桁で幅が決まる
        const int right = left + (piece == L"\t" ? tab - (left % tab) : Grid::textWidth(piece, tabWidth));
        if (target < right) return cellGrid || target < (left + right) / 2.0 ? g : g + 1;
        left = right;
    }
    return end;
}

size_t minibufferInputOffsetAt(const MinibufferLine& line, double column, size_t inputLength) {
    const std::wstring& s = line.text;
    size_t at = s.size();
    int left = 0;
    for (size_t i = 0; i < s.size();) {
        const size_t begin = i;
        const char32_t cp = takeCodePoint(s, i);
        const int width = Grid::cellsAt(s, i, cp);
        // 結合文字・異体字選択子は直前の字と同じ塊
        while (i < s.size()) {
            size_t next = i;
            if (Grid::charWidth(takeCodePoint(s, next)) != 0) break;
            i = next;
        }
        if (column < left + width) {
            at = column < left + width / 2.0 ? begin : i;
            break;
        }
        left += width;
    }
    if (at < line.inputStart) return std::min(line.inputSkipped, inputLength);
    return std::min(inputLength, line.inputSkipped + (at - line.inputStart));
}

long long WheelAccumulator::add(int delta, unsigned linesPerNotch, long long pageLines) {
    if (linesPerNotch == 0) return 0;
    const double perNotch = linesPerNotch == 0xFFFFFFFFu ? static_cast<double>(std::max<long long>(1, pageLines))
                                                         : static_cast<double>(linesPerNotch);
    constexpr double kNotch = 120.0; // WHEEL_DELTA
    remainder -= delta / kNotch * perNotch; // 奥へ回す（正）は上へ（行が負）
    const long long lines = static_cast<long long>(remainder); // 0 の向きへ切り捨て
    remainder -= static_cast<double>(lines);
    return lines;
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
