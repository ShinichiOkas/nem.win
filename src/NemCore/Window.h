// NemCore: 窓（Emacs の window。concepts.md §7・features.md §20。台本 10）。Win32 の窓・描画に依存しない。
//   窓はバッファを表示し、ポイント（目印）と表示の先頭を窓ごとに持つ。窓の並びは木（Layout）。
//   大きさ・座標は持たない（論理の配置だけ。矩形への割り付けは NemWin 側が Layout::assign で等分する）。
#pragma once

#include "NemCore/Buffer.h"

#include <memory>
#include <vector>

namespace nem {

class Window {
public:
    explicit Window(Buffer& b);

    int id() const { return id_; }
    Buffer& buffer() const { return *buffer_; }
    // この窓のポイント（書記素の位置。バッファの目印なので編集に追従する）。
    long long point() const { return point_->position; }
    void gotoPoint(long long p) { point_->position = buffer_->clamp(p); }
    // 表示の先頭行の頭の位置。
    long long start() const { return start_->position; }
    long long startLine() const { return buffer_->lineOf(start_->position); }
    void setStartLine(long long line);

    // 直近の描画で見えた行数・桁数（表示側が書き込む。スクロールと端末の大きさに使う）。
    long long visibleLines = 20;
    long long visibleColumns = 80;
    bool recenterRequested = false;

    // バッファを替える（同じなら何もしない）。前のバッファにはこの窓のポイントを書き戻す。
    void show(Buffer& b);

    // ポイントが見えるように先頭行を調整し、先頭行（1 始まり）を返す。
    long long ensurePointVisible();
    void scrollByLines(long long d);

private:
    static int nextId_;
    int id_;
    Buffer* buffer_;
    std::shared_ptr<Marker> point_;
    std::shared_ptr<Marker> start_;
};

// 窓の並びの木。葉が窓、節が分割（上下に積む stacked = C-x 2、左右に並べる sideBySide = C-x 3）。
struct Layout {
    enum class Kind { Leaf, Stacked, SideBySide };
    Kind kind = Kind::Leaf;
    Window* window = nullptr;          // Leaf
    std::vector<Layout> children;      // Stacked／SideBySide

    static Layout leaf(Window* w);
    static Layout stacked(std::vector<Layout> c);
    static Layout sideBySide(std::vector<Layout> c);

    // 左上から右下の順のすべての窓（window-list の index の順）。
    std::vector<Window*> windows() const;
    bool contains(const Window* w) const;
    // target を new で置き換えた木。
    Layout replacing(const Window* target, const Layout& replacement) const;
    // target を取り除いた木。取り除けない（最後の 1 つ）なら false を返し、*this は変えない。
    bool removing(const Window* target, Layout& out) const;

    // 矩形（左上が原点）に窓を等分で割り付ける。NemWin の描画が使う。
    struct Rect { long x = 0, y = 0, width = 0, height = 0; };
    struct Placement { Window* window; Rect rect; };
    std::vector<Placement> assign(const Rect& r) const;
};

} // namespace nem
