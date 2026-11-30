// NemCore: TerminalSession の実装（AD-4・terminal.md）。
//   TerminalSessionImpl  エミュレータ + ConPTY。読み取りスレッドは feed するだけ（ロックの下）。UI のスレッドが pump() で写しを受ける。
//   TerminalBuffer       Buffer への写し（§4）・終了表示（§2.7）・窓の大きさへの追従（§10）。
//   TerminalHost         端末のバッファの集合・開く手順（§2）・キーの振り分け（§6）。
#include "NemCore/TerminalSession.h"

#include "NemCore/Buffer.h"
#include "NemCore/Editor.h"
#include "NemCore/KeyName.h"
#include "NemCore/Window.h"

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

std::wstring envValue(const wchar_t* name) {
    wchar_t buf[512];
    DWORD n = GetEnvironmentVariableW(name, buf, 512);
    if (n == 0 || n >= 512) return L"";
    return std::wstring(buf, n);
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::wstring joinRows(const std::vector<std::wstring>& rows, size_t from, size_t to) {
    std::wstring out;
    for (size_t i = from; i < to; ++i) {
        if (i > from) out += L'\n';
        out += rows[i];
    }
    return out;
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

// ---- TerminalBuffer ----

TerminalBuffer::TerminalBuffer(TerminalHost& host, Buffer& buffer, std::unique_ptr<TerminalSession> session)
    : host_(host), buffer_(buffer), session_(std::move(session)) {}

TerminalBuffer::~TerminalBuffer() {
    session_.reset(); // 子を終わらせる（ConPtyProcess の破棄が kill と join）。Buffer には触らない（先に消えていることがある）
}

std::wstring TerminalBuffer::modeName() const {
    if (exited_) return L"Term:exited";
    return session_->inputMode() == TerminalSession::InputMode::Copy ? L"Term:copy" : L"Term:char";
}

std::vector<Window*> TerminalBuffer::myWindows() const {
    std::vector<Window*> out;
    if (!host_.hooks.windows) return out;
    for (Window* w : host_.hooks.windows()) {
        if (w && &w->buffer() == &buffer_) out.push_back(w);
    }
    return out;
}

void TerminalBuffer::setCharMode() {
    if (exited_) throw NemError(L"プロセスは終了しています");
    session_->pump(); // 溜まっている分を先に写す
    session_->setInputMode(TerminalSession::InputMode::Char);
    placeCursor();
}

void TerminalBuffer::setCopyMode() {
    session_->setInputMode(TerminalSession::InputMode::Copy);
}

bool TerminalBuffer::pump() { return session_->pump(); }

void TerminalBuffer::placeCursor() {
    long long screenLine = static_cast<long long>(histCount_) + 1;
    long long lineStart = buffer_.lineStartOfLine(screenLine + cursorRow_);
    size_t utf16 = buffer_.utf16Offset(lineStart) + static_cast<size_t>(std::max(0, cursorTextOffset_));
    long long pos = buffer_.graphemePosition(utf16);
    pos = std::min(pos, buffer_.lineEnd(lineStart));
    pos = std::max(pos, lineStart);
    buffer_.setPoint(pos);
    for (Window* w : myWindows()) {
        w->gotoPoint(pos);
        w->setStartLine(screenLine);
    }
}

namespace {
struct LineCol {
    long long line = 1;
    long long col = 0;
};
LineCol capture(const Buffer& b, long long pos) { return LineCol{b.lineOf(pos), b.columnOf(pos)}; }
long long placeAt(const Buffer& b, LineCol lc) {
    if (lc.line > b.lineCount()) return b.size();
    long long ls = b.lineStartOfLine(lc.line);
    return std::min(ls + lc.col, b.lineEnd(ls));
}
} // namespace

void TerminalBuffer::applyScreen(const std::vector<TerminalLine>& news, const TerminalScreenSnapshot& snap) {
    Buffer& b = buffer_;
    const bool copy = session_->inputMode() == TerminalSession::InputMode::Copy;
    std::vector<Window*> wins = myWindows();

    // copy モード: 位置を（行, 桁）で控える（§4.2）
    LineCol savedPoint;
    std::optional<LineCol> savedMark;
    bool markWasActive = b.markActive;
    std::vector<LineCol> winPoints, winStarts;
    if (copy) {
        savedPoint = capture(b, b.point());
        if (auto m = b.mark()) savedMark = capture(b, *m);
        for (Window* w : wins) {
            winPoints.push_back(capture(b, w->point()));
            winStarts.push_back(LineCol{w->startLine(), 0});
        }
    }

    std::vector<std::wstring> rows;
    rows.reserve(snap.lines.size());
    for (const TerminalLine& l : snap.lines) rows.push_back(l.text);

    long long removeN = 0;
    const bool cleared = snap.scrollbackClearCount != clearSeen_;
    if (cleared) {
        // ED 3: 先頭から書き直す
        std::wstring all;
        for (const TerminalLine& l : news) { all += l.text; all += L'\n'; }
        all += joinRows(rows, 0, rows.size());
        b.setText(all);
        removeN = static_cast<long long>(histCount_); // 位置の復元では「履歴は全部入れ替わった」扱い
        histStyles_.clear();
        for (const TerminalLine& l : news) histStyles_.push_back(l.styles);
        histCount_ = news.size();
        clearSeen_ = snap.scrollbackClearCount;
    } else {
        // 捨てられた古い行を先頭から落とす
        uint64_t dropDelta = snap.scrollbackDropped > histStart_ ? snap.scrollbackDropped - histStart_ : 0;
        removeN = static_cast<long long>(std::min<uint64_t>(dropDelta, histCount_));
        if (removeN > 0) {
            b.deleteRange(0, b.lineStartOfLine(removeN + 1));
            for (long long i = 0; i < removeN; ++i) histStyles_.pop_front();
            histCount_ -= static_cast<size_t>(removeN);
        }
        // 新しい履歴行は画面の頭の手前へ
        if (!news.empty()) {
            std::wstring add;
            for (const TerminalLine& l : news) { add += l.text; add += L'\n'; histStyles_.push_back(l.styles); }
            b.insert(b.lineStartOfLine(static_cast<long long>(histCount_) + 1), add);
            histCount_ += news.size();
        }
        // 画面の行: 行数が同じなら前後の同じ行を残して真ん中だけ置き換える
        const long long screenLine = static_cast<long long>(histCount_) + 1;
        const size_t oldN = screenText_.size();
        const size_t newN = rows.size();
        size_t p = 0, s = 0;
        if (oldN == newN && oldN > 0) {
            while (p < newN && screenText_[p] == rows[p]) ++p;
            while (s < newN - p && screenText_[oldN - 1 - s] == rows[newN - 1 - s]) ++s;
            if (p == newN) { p = newN; s = 0; } // 全部同じ: 何も書き換えない
            else if (s == 0 && p > 0) --p;      // 末尾まで違うなら直前の行から（余分な改行を残さない）
        }
        const bool same = (oldN == newN && oldN > 0 && p == newN);
        if (!same) {
            long long from = b.lineStartOfLine(screenLine + static_cast<long long>(p));
            long long to = (s > 0) ? b.lineStartOfLine(screenLine + static_cast<long long>(oldN - s)) : b.size();
            std::wstring mid = joinRows(rows, p, newN - s);
            if (s > 0) mid += L'\n';
            if (to > from) b.deleteRange(from, to);
            if (!mid.empty()) b.insert(from, mid);
        }
    }
    histStart_ = snap.scrollbackDropped;
    clearSeen_ = snap.scrollbackClearCount;
    screenText_ = std::move(rows);
    screenStyles_.clear();
    screenStyles_.reserve(snap.lines.size());
    for (const TerminalLine& l : snap.lines) screenStyles_.push_back(l.styles);
    cursorRow_ = snap.cursorRow;
    cursorTextOffset_ = snap.cursorTextOffset;

    b.clearUndo();
    b.setModified(false);

    if (copy) {
        auto adj = [&](LineCol lc) {
            lc.line -= removeN;
            if (lc.line < 1) { lc.line = 1; lc.col = 0; }
            return lc;
        };
        b.setPoint(placeAt(b, adj(savedPoint)));
        if (savedMark) b.setMark(placeAt(b, adj(*savedMark)));
        b.markActive = markWasActive;
        for (size_t i = 0; i < wins.size(); ++i) {
            wins[i]->gotoPoint(placeAt(b, adj(winPoints[i])));
            wins[i]->setStartLine(adj(winStarts[i]).line);
        }
    } else {
        placeCursor();
    }
}

void TerminalBuffer::applyExit(uint32_t code) {
    exited_ = true;
    buffer_.append(terminalExitText(code)); // 画面の最後の写しの後に付ける。取り消しに記録せず、変更なしのまま
    buffer_.clearUndo();
    buffer_.setModified(false);
    session_->setInputMode(TerminalSession::InputMode::Copy);
    host_.editor().echo(buffer_.name() + L": プロセスが終了しました");
}

bool TerminalBuffer::syncSize() {
    if (exited_) return false;
    std::vector<Window*> wins = myWindows(); // 選んでいる窓が先頭（hooks.windows の並び）
    if (wins.empty()) return false;
    Window* w = wins.front();
    int cols = static_cast<int>(std::max<long long>(10, w->visibleColumns));
    int rows = static_cast<int>(std::max<long long>(2, w->visibleLines));
    if (cols == session_->cols() && rows == session_->rows()) return false;
    session_->resize(cols, rows);
    session_->pump(); // 即写す
    return true;
}

uint32_t TerminalBuffer::styleAt(long long line, size_t utf16Column) const {
    if (line < 1) return 0;
    const std::vector<uint32_t>* v = nullptr;
    if (static_cast<size_t>(line) <= histCount_) {
        v = &histStyles_[static_cast<size_t>(line) - 1];
    } else {
        size_t r = static_cast<size_t>(line) - histCount_ - 1;
        if (r < screenStyles_.size()) v = &screenStyles_[r];
    }
    if (!v || utf16Column >= v->size()) return 0;
    return (*v)[utf16Column];
}

// ---- TerminalHost ----

TerminalHost::TerminalHost(Editor& editor, TerminalHostHooks h) : hooks(std::move(h)), editor_(editor) {}

TerminalHost::~TerminalHost() {
    terms_.clear(); // 子を全部終わらせる（hooks・editor_ より先に）
}

void TerminalHost::sweep() {
    if (terms_.empty()) return;
    std::vector<Buffer*> live = editor_.buffers();
    terms_.erase(std::remove_if(terms_.begin(), terms_.end(),
                                [&](const std::pair<Buffer*, std::unique_ptr<TerminalBuffer>>& e) {
                                    return std::find(live.begin(), live.end(), e.first) == live.end();
                                }),
                 terms_.end());
}

TerminalBuffer* TerminalHost::find(const Buffer* buffer) {
    sweep();
    for (auto& e : terms_) if (e.first == buffer) return e.second.get();
    return nullptr;
}

TerminalBuffer* TerminalHost::current() { return find(&editor_.currentBuffer()); }

void TerminalHost::bufferKilled(Buffer& buffer) {
    terms_.erase(std::remove_if(terms_.begin(), terms_.end(),
                                [&](const std::pair<Buffer*, std::unique_ptr<TerminalBuffer>>& e) { return e.first == &buffer; }),
                 terms_.end());
}

std::wstring TerminalHost::open(const std::wstring& baseName, const std::wstring& command, const std::wstring& commandLine) {
    sweep();
    // §2.2: 重なれば <2>・<3>
    std::wstring name = baseName;
    for (int n = 2; editor_.findBuffer(name); ++n) name = baseName + L"<" + std::to_wstring(n) + L">";

    // 呼んだ側のバッファの default-directory を受け継ぐ（getOrCreateBuffer）
    Buffer& buf = editor_.getOrCreateBuffer(name);
    buf.setReadOnly(true);
    editor_.modes.setTerminal(&buf, true);

    // §2.3: 窓の大きさ（無ければ 80x24）
    int cols = 80, rows = 24;
    if (hooks.windows) {
        std::vector<Window*> ws = hooks.windows();
        if (!ws.empty() && ws.front()) {
            cols = static_cast<int>(ws.front()->visibleColumns);
            rows = static_cast<int>(ws.front()->visibleLines);
        }
    }
    cols = std::max(10, cols);
    rows = std::max(2, rows);

    std::unique_ptr<TerminalSession> session = hooks.makeSession ? hooks.makeSession(cols, rows) : TerminalSession::create(cols, rows);
    auto colors = hooks.defaultColors ? hooks.defaultColors() : std::pair<uint32_t, uint32_t>{0xCCCCCC, 0x000000};
    session->setDefaultColors(colors.first, colors.second);

    auto tb = std::make_unique<TerminalBuffer>(*this, buf, std::move(session));
    TerminalBuffer* raw = tb.get();
    terms_.emplace_back(&buf, std::move(tb));

    ConPtyOptions opts;
    if (!commandLine.empty()) opts.command = commandLine;
    else if (!command.empty()) opts.command = shellCommandLine(defaultShellPath(), command);
    opts.cwd = buf.defaultDirectory();
    opts.cols = cols;
    opts.rows = rows;
    // §2.4: 環境変数（TERM・COLORTERM は ConPtyProcess が足す）。ConPtyOptions.env は足すだけ（NEM_SNAPSHOT・NEM_SCRIPT は消せない）
    std::wstring lang = envValue(L"LANG");
    if (lang.empty()) lang = L"ja_JP.UTF-8";
    bool lightBg = ((colors.second >> 16) & 0xFF) > 128;
    opts.env.emplace_back(L"TERM_PROGRAM", L"nem");
    opts.env.emplace_back(L"LANG", lang);
    opts.env.emplace_back(L"COLORFGBG", lightBg ? L"0;15" : L"15;0");

    TerminalSessionCallbacks cb;
    cb.onScreen = [raw](const std::vector<TerminalLine>& news, const TerminalScreenSnapshot& s) { raw->applyScreen(news, s); };
    cb.onTitle = [raw](const std::wstring& t) { raw->title_ = t; };
    cb.onWorkingDirectory = [raw](const std::string& uri) {
        if (auto d = terminalDirectoryFromUri(uri)) {
            if (*d != raw->buffer_.defaultDirectory()) raw->buffer_.setDefaultDirectory(*d);
        }
    };
    cb.onExit = [raw](uint32_t code) { raw->applyExit(code); };
    cb.onWake = [this]() { if (hooks.wake) hooks.wake(); };

    std::wstring error;
    bool ok = hooks.startSession ? hooks.startSession(raw->session(), opts, std::move(cb), &error)
                                 : raw->session().start(opts, std::move(cb), &error);
    if (!ok) {
        bufferKilled(buf);
        editor_.killBuffer(name);
        throw NemError(error.empty() ? L"端末を起動できません" : error);
    }
    editor_.switchToBuffer(name); // 呼んだ側の窓に出す
    return name;
}

bool TerminalHost::pumpAll() {
    sweep();
    bool any = false;
    for (auto& e : terms_) {
        any = e.second->pump() || any;
        any = e.second->syncSize() || any;
    }
    if (any && hooks.redraw) hooks.redraw();
    return any;
}

Value TerminalHost::takePendingArgs() {
    Value v = std::move(pendingArgs_);
    pendingArgs_ = Value::obj();
    return v;
}

void TerminalHost::runCommand(const std::wstring& name, Value args) {
    pendingArgs_ = std::move(args);
    try {
        editor_.registry.run(name);
    } catch (...) {
        pendingArgs_ = Value::obj();
        throw;
    }
    pendingArgs_ = Value::obj();
}

bool TerminalHost::handleKey(const std::wstring& rawKey) {
    if (editor_.dispatcher.pending()) return false; // キー列の途中（C-c C-k など）はキーマップへ
    TerminalBuffer* t = current();
    if (!t || t->exited()) return false;
    const TerminalSession::InputMode mode = t->session().inputMode();
    if (mode != TerminalSession::InputMode::Char) return false;

    // W-22: 端末へ行くキーは Shift を残す形（normalize は Shift を落とすので使わない）
    std::wstring k = rawKey;
    if (auto p = key::parse(rawKey)) k = key::format(*p);

    TerminalKeyRoute route = routeTerminalKey(k, mode, false);
    if (route == TerminalKeyRoute::Editor) return false;
    try {
        if (route == TerminalKeyRoute::Paste) {
            runCommand(L"terminal-paste", Value::obj());
        } else if (auto text = key::insertedText(k); text && !text->empty()) {
            runCommand(L"terminal-send-string", Value::obj({{L"text", Value::string(*text)}}));
        } else {
            runCommand(L"terminal-send-key", Value::obj({{L"key", Value::string(k)}}));
        }
    } catch (const NemError& e) {
        editor_.echo(e.message); // 利用者の操作では誤りをエコー領域に出す
    }
    return true;
}

bool TerminalHost::handleText(const std::wstring& text) {
    if (text.empty() || editor_.dispatcher.pending()) return false;
    TerminalBuffer* t = current();
    if (!t || t->exited() || t->session().inputMode() != TerminalSession::InputMode::Char) return false;
    try {
        runCommand(L"terminal-send-string", Value::obj({{L"text", Value::string(text)}}));
    } catch (const NemError& e) {
        editor_.echo(e.message);
    }
    return true;
}

std::wstring TerminalHost::modeLineName(const Buffer& buffer) {
    TerminalBuffer* t = find(&buffer);
    return t ? t->modeName() : std::wstring();
}

} // namespace nem
