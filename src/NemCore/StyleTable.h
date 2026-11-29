// NemCore: 色と見た目（顔の中身）と、見た目の番号表（AD-5 界面 3・9）。
// Win32 の窓・描画に依存しない。色は「番号・RGB・システムの色の名前」で持ち、実際の色の割り当ては NemWin（options-modes.md §3.6）。
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace nem {

// 色（§3.6 の 3 種 + なし）。
struct Color {
    enum class Kind { Default, Indexed, Rgb, Named };

    Kind kind = Kind::Default;
    std::uint8_t index = 0;               // Indexed: xterm の 256 色の番号（0〜15 は明暗の外観に合わせて表示側が決める）
    std::uint8_t r = 0, g = 0, b = 0;     // Rgb
    std::wstring name;                    // Named: システムの色の名前（"@" は付けない。例 link）

    static Color none() { return Color(); }
    static Color indexed(std::uint8_t i) { Color c; c.kind = Kind::Indexed; c.index = i; return c; }
    static Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        Color c; c.kind = Kind::Rgb; c.r = r; c.g = g; c.b = b; return c;
    }
    static Color named(std::wstring n) { Color c; c.kind = Kind::Named; c.name = std::move(n); return c; }

    bool isDefault() const { return kind == Kind::Default; }
    bool operator==(const Color& o) const {
        return kind == o.kind && index == o.index && r == o.r && g == o.g && b == o.b && name == o.name;
    }
    bool operator!=(const Color& o) const { return !(*this == o); }
};

// 顔の見た目: 前景・背景・太字・斜体・下線・打ち消し（§3.6）。
struct FaceStyle {
    Color fg;
    Color bg;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strike = false;

    bool operator==(const FaceStyle& o) const {
        return fg == o.fg && bg == o.bg && bold == o.bold && italic == o.italic && underline == o.underline && strike == o.strike;
    }
    bool operator!=(const FaceStyle& o) const { return !(*this == o); }
};

struct FaceStyleHash {
    std::size_t operator()(const FaceStyle& s) const noexcept;
};

using StyleId = std::uint32_t;

// 見た目 → 番号。番号 0 は「何も付けない」（既定の見た目）。
// バッファの文字ごとの見た目は、この番号で持つ（Highlight が行ごとに持つ）。
class StyleTable {
public:
    StyleTable();

    // 見た目に番号を振る（同じ見た目は同じ番号）。
    StyleId id(const FaceStyle& s);

    // 番号の見た目。範囲外は plain。
    const FaceStyle& style(StyleId id) const;

    // 見た目 base に、顔 face の背景を重ねる（コードブロックの背景。§3.5）:
    // face に背景があれば背景を置き換え、base の前景が既定なら face の前景を使う。
    StyleId overlay(StyleId base, StyleId face);

    std::size_t size() const { return styles_.size(); }

private:
    std::vector<FaceStyle> styles_;
    std::unordered_map<FaceStyle, StyleId, FaceStyleHash> ids_;
    std::unordered_map<std::uint64_t, StyleId> overlays_;
};

} // namespace nem
