// NemCore: TerminalSession の実装（AD-4・terminal.md）。
//   TerminalSessionImpl  エミュレータ + ConPTY。読み取りスレッドは feed するだけ（ロックの下）。UI のスレッドが pump() で写しを受ける。
// main の src/NemCore から載せ替えた。Buffer への結び付け（写し・終了表示・窓の大きさ・キー）は Terminal.cpp。
#include "TerminalSession.h"

#include "nem/Base.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cwctype>
#include <mutex>

namespace nem {

namespace {

// ---- セルの行 → 文字列と UTF-16 単位ごとのスタイル ----

size_t cellUnits(const TerminalEmulator& emu, const TermCell& c) {
    size_t n = (c.ch >= 0x10000) ? 2 : 1;
    if (c.ext != 0) {
        TermRow one(1);
        one[0] = c;
        one[0].width = 1;
        std::wstring s = emu.rowText(one);
        n = s.empty() ? 1 : s.size();
    }
    return n;
}

TerminalLine makeLine(const TerminalEmulator& emu, const TermRow& row, int keepThrough) {
    TerminalLine line;
    line.text = emu.rowText(row, keepThrough);
    line.styles.reserve(line.text.size());
    for (const TermCell& c : row) {
        if (line.styles.size() >= line.text.size()) break;
        if (c.width == 0) continue; // 全角の続きは文字にならない
        size_t n = cellUnits(emu, c);
        for (size_t i = 0; i < n; ++i) line.styles.push_back(c.style);
    }
    line.styles.resize(line.text.size(), 0);
    return line;
}

// 桁（セル）col の手前までの UTF-16 の単位数。
int textOffsetOfCell(const TerminalEmulator& emu, const TermRow& row, int col) {
    size_t n = 0;
    if (col > 0 && col < static_cast<int>(row.size()) && row[static_cast<size_t>(col)].width == 0) --col;  // 全角の途中はその字（§4.2）
    int limit = std::min(col, static_cast<int>(row.size()));
    for (int i = 0; i < limit; ++i) {
        const TermCell& c = row[static_cast<size_t>(i)];
        if (c.width == 0) continue;
        n += cellUnits(emu, c);
    }
    if (col > limit) n += static_cast<size_t>(col - limit);
    return static_cast<int>(n);
}

// ---- セッションの実体 ----

class TerminalSessionImpl final : public TerminalSession {
public:
    TerminalSessionImpl(int cols, int rows) : emu_(std::max(10, cols), std::max(2, rows)) {}

    ~TerminalSessionImpl() override {
        pty_.reset(); // 読み取りスレッドを止めてから、ほかのメンバを壊す
    }

    bool start(const ConPtyOptions& opts, TerminalSessionCallbacks callbacks, std::wstring* error) override {
        cb_ = std::move(callbacks);
        wake_ = cb_.onWake;
        ConPtyOptions o = opts;
        {
            std::lock_guard<std::mutex> g(mu_);
            o.cols = emu_.cols();
            o.rows = emu_.rows();
        }
        running_ = true;
        pty_ = std::make_unique<ConPtyProcess>();
        bool ok = pty_->start(
            o, [this](std::string_view b) { onOutput(b); }, [this](uint32_t code) { onChildExit(code); });
        if (!ok) {
            running_ = false;
            if (error) *error = pty_->lastError();
            pty_.reset();
            return false;
        }
        return true;
    }

    bool sendKey(std::wstring_view key) override {
        if (exited_) return true; // 終わった後は黙って何もしない（§7.4）
        bool app;
        {
            std::lock_guard<std::mutex> g(mu_);
            app = emu_.modes().appCursor;
        }
        std::optional<std::string> bytes = terminalKeyBytes(key, app);
        if (!bytes) return false;
        write(*bytes);
        return true;
    }

    void sendString(std::wstring_view text) override {
        if (exited_ || text.empty()) return;
        write(terminalStringBytes(text));
    }

    void paste(std::wstring_view text) override {
        if (exited_) return;
        bool bracketed;
        {
            std::lock_guard<std::mutex> g(mu_);
            bracketed = emu_.modes().bracketedPaste;
        }
        write(terminalPasteBytes(text, bracketed));
    }

    void interrupt() override {
        if (exited_) return;
        write(std::string("\x03", 1));
    }

    bool sendMouse(const TermMouseEvent& ev) override {
        std::optional<std::string> bytes;
        {
            std::lock_guard<std::mutex> g(mu_);
            bytes = emu_.mouseBytes(ev);
        }
        if (!bytes) return false;
        write(*bytes); // 終わった後の書き込みは ConPtyProcess が捨てる
        return true;
    }

    void resize(int cols, int rows) override {
        cols = std::max(10, cols);
        rows = std::max(2, rows);
        {
            std::lock_guard<std::mutex> g(mu_);
            if (cols == emu_.cols() && rows == emu_.rows()) return;
            emu_.resize(cols, rows);
            screenDirty_ = true;
            pending_ = true; // 呼ぶ側がすぐ pump する（§4.3: リサイズの後は即写す）
        }
        if (pty_) pty_->resize(cols, rows);
    }

    int cols() const override {
        std::lock_guard<std::mutex> g(mu_);
        return emu_.cols();
    }
    int rows() const override {
        std::lock_guard<std::mutex> g(mu_);
        return emu_.rows();
    }

    void setDefaultColors(uint32_t fgRgb, uint32_t bgRgb) override {
        std::lock_guard<std::mutex> g(mu_);
        emu_.setDefaultColors(fgRgb, bgRgb);
    }

    void setInputMode(InputMode mode) override { mode_ = mode; }
    InputMode inputMode() const override { return mode_; }

    bool pump() override {
        std::vector<TerminalLine> news;
        TerminalScreenSnapshot snap;
        bool screen = false, title = false, cwd = false, exit = false;
        std::wstring t;
        std::string uri;
        uint32_t code = 0;
        {
            std::lock_guard<std::mutex> g(mu_);
            if (!pending_) return false;
            pending_ = false;
            screen = screenDirty_;
            title = titlePending_;
            cwd = cwdPending_;
            exit = exitPending_;
            screenDirty_ = titlePending_ = cwdPending_ = exitPending_ = false;
            if (screen) {
                buildNewScrollbackLocked(news);
                buildSnapshotLocked(snap);
            }
            if (title) t = lastTitle_;
            if (cwd) uri = lastCwd_;
            if (exit) code = exitCode_.value_or(0);
        }
        // コールバックはロックの外で（受け手が styleOf などを引いても詰まらない）
        if (screen && cb_.onScreen) cb_.onScreen(news, snap);
        if (title && cb_.onTitle) cb_.onTitle(t);
        if (cwd && cb_.onWorkingDirectory) cb_.onWorkingDirectory(uri);
        if (exit && cb_.onExit) cb_.onExit(code);
        return true;
    }

    TerminalScreenSnapshot snapshot() const override {
        TerminalScreenSnapshot s;
        std::lock_guard<std::mutex> g(mu_);
        buildSnapshotLocked(s);
        return s;
    }

    std::vector<std::wstring> screenLines() const override {
        std::lock_guard<std::mutex> g(mu_);
        return emu_.screenLines();
    }

    std::wstring title() const override {
        std::lock_guard<std::mutex> g(mu_);
        return emu_.title();
    }

    TermStyle styleOf(uint32_t id) const override {
        std::lock_guard<std::mutex> g(mu_);
        return emu_.style(id);
    }

    const TerminalEmulator& emulator() const override { return emu_; }
    bool running() const override { return running_; }

    std::optional<uint32_t> exitCode() const override {
        std::lock_guard<std::mutex> g(mu_);
        return exitCode_;
    }

    // ---- 検査のための口 ----
    void startDetached(TerminalSessionCallbacks callbacks, std::function<void(std::string_view)> writeSink) override {
        cb_ = std::move(callbacks);
        wake_ = cb_.onWake;
        sink_ = std::move(writeSink);
        running_ = true;
    }
    void injectOutput(std::string_view bytes) override { onOutput(bytes); }
    void injectExit(uint32_t exitCode) override { onChildExit(exitCode); }

private:
    // 子へ書く（検査の受け皿があればそちら）。ロックの外で呼ぶこと。
    void write(const std::string& bytes) {
        if (bytes.empty()) return;
        if (sink_) sink_(bytes);
        else if (pty_) pty_->write(bytes);
    }

    // きれい → 汚れ の変わり目だけ true（ロックの下で呼ぶ）
    bool markPendingLocked() {
        bool wasClean = !pending_;
        pending_ = true;
        return wasClean;
    }

    // 読み取りスレッド: 子の出力
    void onOutput(std::string_view bytes) {
        std::string response;
        bool wake;
        {
            std::lock_guard<std::mutex> g(mu_);
            response = emu_.feed(bytes);
            std::wstring t = emu_.title();
            if (t != lastTitle_) { lastTitle_ = std::move(t); titlePending_ = true; }
            const std::string& u = emu_.workingDirectoryUri();
            if (u != lastCwd_) { lastCwd_ = u; cwdPending_ = true; }
            screenDirty_ = true;
            wake = markPendingLocked();
        }
        if (!response.empty()) write(response); // DSR・DA・OSC 10/11 の返事を子へ
        if (wake && wake_) wake_();
    }

    // 読み取りスレッド: 子が終わった
    void onChildExit(uint32_t code) {
        bool wake;
        {
            std::lock_guard<std::mutex> g(mu_);
            exitCode_ = code;
            exitPending_ = true;
            wake = markPendingLocked();
        }
        exited_ = true;
        running_ = false;
        if (wake && wake_) wake_();
    }

    // 履歴に新しく積まれた行（ED 3 の直後は残っている全部）。ロックの下で。
    void buildNewScrollbackLocked(std::vector<TerminalLine>& out) {
        const std::deque<TermRow>& hist = emu_.scrollback();
        uint64_t dropped = emu_.scrollbackDropped();
        uint64_t clear = emu_.scrollbackClearCount();
        uint64_t total = dropped + hist.size();
        size_t take;
        if (clear != deliveredClear_) take = hist.size();
        else if (total > deliveredAbs_) take = static_cast<size_t>(std::min<uint64_t>(total - deliveredAbs_, hist.size()));
        else take = 0;
        out.reserve(take);
        for (size_t i = hist.size() - take; i < hist.size(); ++i) out.push_back(makeLine(emu_, hist[i], -1));
        deliveredAbs_ = total;
        deliveredClear_ = clear;
    }

    void buildSnapshotLocked(TerminalScreenSnapshot& s) const {
        const std::vector<TermRow>& grid = emu_.screen();
        TermCursor cur = emu_.cursor();
        s.lines.clear();
        s.lines.reserve(grid.size());
        for (size_t r = 0; r < grid.size(); ++r) {
            bool curRow = static_cast<int>(r) == cur.row;
            s.lines.push_back(makeLine(emu_, grid[r], curRow ? cur.col - 1 : -1));
        }
        s.cursorRow = cur.row;
        s.cursorCol = cur.col;
        s.cursorVisible = cur.visible;
        s.cursorTextOffset = 0;
        if (cur.row >= 0 && cur.row < static_cast<int>(grid.size())) {
            int off = textOffsetOfCell(emu_, grid[static_cast<size_t>(cur.row)], cur.col);
            int len = static_cast<int>(s.lines[static_cast<size_t>(cur.row)].text.size());
            s.cursorTextOffset = std::min(off, len);
        }
        s.altScreen = emu_.modes().altScreen;
        s.scrollbackDropped = emu_.scrollbackDropped();
        s.scrollbackClearCount = emu_.scrollbackClearCount();
        s.scrollbackCount = emu_.scrollback().size();
    }

    mutable std::mutex mu_;
    TerminalEmulator emu_;
    std::unique_ptr<ConPtyProcess> pty_;
    TerminalSessionCallbacks cb_;
    std::function<void()> wake_;
    std::function<void(std::string_view)> sink_;

    bool pending_ = false;
    bool screenDirty_ = false;
    bool titlePending_ = false;
    bool cwdPending_ = false;
    bool exitPending_ = false;
    std::wstring lastTitle_;
    std::string lastCwd_;
    std::optional<uint32_t> exitCode_;
    uint64_t deliveredAbs_ = 0;
    uint64_t deliveredClear_ = 0;

    std::atomic<bool> running_{false};
    std::atomic<bool> exited_{false};
    InputMode mode_ = InputMode::Char;
};

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

std::unique_ptr<TerminalSession> TerminalSession::create(int cols, int rows) {
    return std::make_unique<TerminalSessionImpl>(cols, rows);
}

// ---- 純粋な関数 ----

std::wstring terminalExitText(uint32_t exitCode) {
    return L"\n\n[Process exited " + std::to_wstring(exitCode) + L"]\n";
}

std::optional<std::wstring> terminalDirectoryFromUri(const std::string& uri) {
    if (uri.size() < 5) return std::nullopt;
    for (size_t i = 0; i < 5; ++i) {
        if (std::tolower(static_cast<unsigned char>(uri[i])) != "file:"[i]) return std::nullopt;
    }
    std::string rest = uri.substr(5);
    if (rest.compare(0, 2, "//") == 0) { // ホストは見ない
        size_t slash = rest.find('/', 2);
        rest = (slash == std::string::npos) ? std::string() : rest.substr(slash);
    }
    std::string dec;
    dec.reserve(rest.size());
    for (size_t i = 0; i < rest.size(); ++i) {
        if (rest[i] == '%' && i + 2 < rest.size() + 0 && hexValue(rest[i + 1]) >= 0 && hexValue(rest[i + 2]) >= 0) {
            dec.push_back(static_cast<char>(hexValue(rest[i + 1]) * 16 + hexValue(rest[i + 2])));
            i += 2;
        } else {
            dec.push_back(rest[i]);
        }
    }
    if (dec.empty()) return std::nullopt;
    std::wstring w = utf8ToWide(dec);
    bool drive = w.size() >= 3 && w[0] == L'/' && std::iswalpha(w[1]) && w[2] == L':';
    if (drive) {
        w.erase(0, 1);
        w[0] = static_cast<wchar_t>(std::towupper(w[0]));
        for (wchar_t& c : w) if (c == L'/') c = L'\\';
    }
    size_t minLen = drive ? 3 : 1;
    while (w.size() > minLen && (w.back() == L'/' || w.back() == L'\\')) w.pop_back();
    if (drive && w.size() == 2) w += L'\\';
    return w;
}

TerminalKeyRoute routeTerminalKey(std::wstring_view key, TerminalSession::InputMode mode, bool exited) {
    if (exited || mode == TerminalSession::InputMode::Copy) return TerminalKeyRoute::Editor;
    if (key == L"C-x" || key == L"M-x" || key == L"C-c" || key == L"<f10>") return TerminalKeyRoute::Editor;
    if (key == L"C-y" || key == L"S-<insert>") return TerminalKeyRoute::Paste;
    return TerminalKeyRoute::Terminal;
}

} // namespace nem
