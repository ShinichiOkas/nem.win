// NemCore: 端末エミュレータ（xterm 互換の解析器と画面の格子。AD-4・terminal.md §3）。
// Win32 の窓・描画・Buffer に依存しない純粋な解析器。バイト列を feed して、画面・履歴・カーソル・モードを読む。
// 応答（DSR・DA・OSC 10/11 の返事）は feed の戻り値のバイト列として返す（呼ぶ側が子へ書く）。
#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nem {

// ---- 見た目 ----

struct TermColor {
    enum Kind : uint8_t { Default = 0, Palette = 1, Rgb = 2 };
    Kind kind = Default;
    uint32_t value = 0; // Palette: 0-255 / Rgb: 0xRRGGBB
    bool operator==(const TermColor& o) const { return kind == o.kind && value == o.value; }
};

enum TermAttr : uint16_t {
    TermBold = 1,
    TermDim = 2,
    TermItalic = 4,
    TermUnderline = 8,
    TermInverse = 16,
    TermStrike = 32,
};

struct TermStyle {
    TermColor fg;
    TermColor bg;
    uint16_t attrs = 0;
    bool operator==(const TermStyle& o) const { return fg == o.fg && bg == o.bg && attrs == o.attrs; }
};

// セル: 文字＋スタイル番号。全角は 2 セル（左が width=2 の本体、右が width=0 の「続き」）。
// 結合文字は ext（エミュレータ内の表の番号。0 = 無し）に持つ。
struct TermCell {
    char32_t ch = U' ';
    uint32_t ext = 0;
    uint32_t style = 0; // 0 = 既定
    uint8_t width = 1;  // 1 / 2 / 0（全角の続き）
};

using TermRow = std::vector<TermCell>;

struct TermCursor {
    int row = 0;
    int col = 0; // セルの桁（折り返し待ちの間は cols-1 のまま）
    bool visible = true;
};

struct TermModes {
    bool altScreen = false;
    bool bracketedPaste = false; // 2004
    bool appCursor = false;      // DECCKM (1)
    bool autoWrap = true;        // DECAWM (7)
    bool insertMode = false;     // IRM (4)
    int mouseTracking = 0;       // 0 / 1000 / 1002 / 1003
    bool mouseSgr = false;       // 1006
    bool alternateScroll = false; // 1007（状態だけ）
};

struct TermMouseEvent {
    enum Type { Press, Release, Drag, Move, WheelUp, WheelDown };
    Type type = Press;
    int col = 0; // 0 始まり
    int row = 0;
    int button = 0; // 0 左・1 中・2 右
    bool shift = false;
    bool meta = false;
    bool control = false;
};

// 文字の表示幅（0 = 結合 / 1 / 2）。terminal.md §3.7。
int termCharWidth(char32_t cp);

class TerminalEmulator {
public:
    static constexpr int kMaxScrollback = 5000;

    explicit TerminalEmulator(int cols = 80, int rows = 24);

    // バイト列を流し込む。戻り値は、この入力に対する応答のバイト列（子へ書き戻す。無ければ空）。
    std::string feed(std::string_view bytes);

    // 窓の大きさの変更（reflow しない。§3.9）。
    void resize(int cols, int rows);

    // RIS 相当（履歴は消さない）。
    void reset();

    int cols() const { return cols_; }
    int rows() const { return rows_; }

    // 画面（いま見えている側。代替画面ならそちら）。rows() 本の行。
    const std::vector<TermRow>& screen() const { return grid_; }
    // 履歴（古い順）。本画面だけが積む。
    const std::deque<TermRow>& scrollback() const { return history_; }
    // 履歴の古い行を捨てた累計 / ED 3 で履歴を消した回数（バッファへの写しが差分を取るため）。
    uint64_t scrollbackDropped() const { return historyDropped_; }
    uint64_t scrollbackClearCount() const { return clearCount_; }

    TermCursor cursor() const { return TermCursor{row_, col_, cursorVisible_}; }
    const TermModes& modes() const { return modes_; }

    const TermStyle& style(uint32_t id) const { return styles_[id < styles_.size() ? id : 0]; }

    // 行を文字列（UTF-16）にする。全角の続きは文字にしない。末尾の使っていないセルを落とす。
    // keepThrough >= 0 のときは、その桁（セル）までは空白を残す（バッファへの写しのカーソル行。§4.1）。
    std::wstring rowText(const TermRow& row, int keepThrough = -1) const;
    // 画面の各行（§9 の lines: カーソル行も落とす）。
    std::vector<std::wstring> screenLines() const;

    // OSC 0/2 の題名。OSC 7 の URI（file://host/path をそのまま。解釈は呼ぶ側）。
    std::wstring title() const;
    const std::string& workingDirectoryUri() const { return cwdUri_; }

    // 既定の前景・背景（OSC 10/11 の返事に使う）。0xRRGGBB。
    void setDefaultColors(uint32_t fgRgb, uint32_t bgRgb) { defaultFg_ = fgRgb; defaultBg_ = bgRgb; }

    // マウスの符号化（§8.1）。アプリが求めていない事象なら nullopt。
    std::optional<std::string> mouseBytes(const TermMouseEvent& ev) const;

private:
    enum class State { Ground, Esc, EscSkip, Csi, Osc, OscEsc, Str, StrEsc };

    struct SavedCursor {
        int row = 0;
        int col = 0;
        TermStyle style;
        bool valid = false;
    };

    void step(uint8_t b);
    void ground(uint8_t b);
    void escape(uint8_t b);
    void c0(uint8_t b);
    void csiByte(uint8_t b);
    void oscByte(uint8_t b);
    void oscDispatch(bool bel);
    void csiDispatch(uint8_t f);
    void privateMode(bool on);
    void sgr();

    void putChar(char32_t cp);
    void attachCombining(char32_t cp);
    void writeCell(TermRow& r, int c, char32_t cp, int w);
    void breakWide(TermRow& r, int c);
    void sanitize(TermRow& r);

    void linefeed();
    void reverseIndex();
    void scrollUp(int n);
    void scrollDown(int n);
    void moveTo(int r, int c);
    void saveCursor();
    void restoreCursor();
    void eraseDisplay(int mode);
    void eraseLine(int mode);
    void eraseRange(int row, int from, int to);
    void insertChars(int n);
    void deleteChars(int n);
    void setAltScreen(bool on, bool saveRestoreCursor);
    void pushHistory(TermRow&& row);

    int p(size_t i, int def = 1) const;  // 移動系: 省略・0 は既定値
    int p0(size_t i) const;              // 省略は 0

    uint32_t internStyle(const TermStyle& s);
    uint32_t eraseStyle();               // 現在の背景色だけを持つスタイル（BCE）
    TermCell blankCell(uint32_t style) const;
    TermRow blankRow() const;
    void fillRow(TermRow& r) const;
    bool rowUsed(const TermRow& r) const;
    void applyStyle() { style_ = internStyle(cur_); }

    void respond(std::string_view s) { response_.append(s.data(), s.size()); }

    int cols_;
    int rows_;
    std::vector<TermRow> grid_;       // 見えている画面
    std::vector<TermRow> savedMain_;  // 代替画面の間、本画面を預かる
    std::deque<TermRow> history_;
    uint64_t historyDropped_ = 0;
    uint64_t clearCount_ = 0;

    int row_ = 0;
    int col_ = 0;
    bool pendingWrap_ = false;
    bool cursorVisible_ = true;
    int top_ = 0;
    int bottom_ = 0;
    SavedCursor saved_;
    TermModes modes_;

    TermStyle cur_;
    uint32_t style_ = 0;
    std::vector<TermStyle> styles_;
    std::unordered_map<uint64_t, uint32_t> styleIndex_;
    std::vector<std::u32string> extPool_;

    // 解析器の状態
    State state_ = State::Ground;
    int utf8Need_ = 0;
    char32_t utf8Cp_ = 0;
    char32_t utf8Min_ = 0;
    std::vector<int> params_;
    int curParam_ = -1;
    uint8_t priv_ = 0;
    uint8_t inter_ = 0;
    std::string oscBuf_;

    std::string title_;
    std::string cwdUri_;
    uint32_t defaultFg_ = 0xCCCCCC;
    uint32_t defaultBg_ = 0x000000;
    std::string response_;
};

} // namespace nem
