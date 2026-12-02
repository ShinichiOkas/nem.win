// 端末のバッファ（AD-4・terminal.md）: TerminalSession（ConPTY＋エミュレータ）を中核の Buffer に写し、
// キー・マウス・窓の大きさをつなぐ。端末のコマンドもここ。main の src/NemCore の TerminalBuffer／TerminalHost の載せ替え。
// 画面の写しは取り消しに記録せず「変更なし」のまま。バッファは読み取り専用なので、書くのは Buffer::text へ直接。
#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <sstream>

#include "TerminalSession.h"
#include "nem/Cells.h"
#include "nem/FakeProcess.h"
#include "nem/core/Editor.h"

namespace nem::core {

namespace {

constexpr auto kCoalesce = std::chrono::milliseconds(8);  // §4.3: 写しは 1 コマに 1 回へまとめる

struct LineCol {
  LineNo line = 0;
  Pos col = 0;
};

class Term final : public CellSource, public std::enable_shared_from_this<Term> {
 public:
  Term(Editor& ed, Buffer& b, std::unique_ptr<TerminalSession> s) : ed_(ed), b_(b), session_(std::move(s)) {}
  ~Term() override { session_.reset(); }  // 子を終わらせる（Buffer には触らない）

  TerminalSession& session() { return *session_; }
  bool exited() const { return exited_; }

  // ---------------------------------------------------------------- CellSource
  std::wstring modeName() const override {
    if (exited_) return L"Term:exited";
    return session_->inputMode() == TerminalSession::InputMode::Copy ? L"Term:copy" : L"Term:char";
  }
  bool charMode() const override { return !exited_ && session_->inputMode() == TerminalSession::InputMode::Char; }
  bool cursorVisible() const override { return cursorVisible_; }

  // 描く直前: 窓の大きさに端末を合わせ（§10）、char モードなら画面の頭を窓の頭に固定する（§4.2）
  void prepare(Editor& ed, Window& w) override {
    // 選んでいる窓を優先し、なければ窓の並びで最初の窓に合わせる（いまのフレームに無ければ他のフレームの最初の 1 つ。
    // どの窓にも合わせると、大きさの違う 2 つの窓の間で子の大きさが描くたびに入れ替わる）
    Window* primary = ed.windowShowing(b_.id);
    if (!primary) {
      if (const auto ws = windows(); !ws.empty()) primary = ws.front();
    }
    if (!exited_ && primary && primary->id == w.id) {
      const int cols = std::max(10, w.rect.cols - 1);
      const int rows = std::max(2, w.bodyRows());
      if (cols != session_->cols() || rows != session_->rows()) {
        session_->resize(cols, rows);
        session_->pump();
      }
    }
    // ホイールで画面の頭まで戻ったら、また出力を追う
    if (scrolled_ && w.id == scrolledWindow_ && w.top >= static_cast<LineNo>(histCount_)) scrolled_ = false;
    if (charMode() && !scrolled_) pin(w);
  }

  void spans(Editor& ed, LineNo line, std::vector<HighlightSpan>& out) override {
    const std::vector<uint32_t>* styles = nullptr;
    const LineNo hist = static_cast<LineNo>(histStyles_.size());
    if (line < hist) styles = &histStyles_[static_cast<std::size_t>(line)];
    else if (line - hist < static_cast<LineNo>(screenStyles_.size())) styles = &screenStyles_[static_cast<std::size_t>(line - hist)];
    if (!styles || styles->empty()) return;
    const Pos ls = b_.text.lineStart(line), le = b_.text.lineEnd(line);
    const U16 base = b_.text.toU16(ls);
    uint32_t current = 0;
    Pos from = 0;
    auto flush = [&](Pos to) {
      if (current != 0 && to > from) {
        const std::wstring& name = faceName(ed, current);
        if (!name.empty()) out.push_back({from, to, name});
      }
    };
    for (Pos g = 0; g < le - ls; ++g) {
      const std::size_t u = static_cast<std::size_t>(b_.text.toU16(ls + g) - base);
      const uint32_t s = u < styles->size() ? (*styles)[u] : 0;
      if (s == current) continue;
      flush(g);
      current = s;
      from = g;
    }
    flush(le - ls);
  }

  // char モードの打鍵の行き先（§6.2。AD-1）: キーマップ terminal-char（bindings.js の宣言）が、エディタが取るキーを持つ。
  // 無いキーは、文字なら terminal-send-string・ほかは terminal-send-key（キー・IME の確定列から中核が呼ぶ）
  std::optional<CharInput> charInput() const override {
    if (!charMode()) return std::nullopt;
    return CharInput{L"terminal-char", L"terminal-send-string", L"terminal-send-key", L"terminal-mouse"};
  }
  // 端末へ入力を送ったら、また出力を追う（ホイールで戻って読んでいたときの追従の再開）
  void followOutput() { scrolled_ = false; }

  // マウスの位置（引くだけ。ad1-commands §8.1）: char モードのとき、窓の中の位置を画面のマス（行・桁）と本文の位置にして返す。
  // 事象の翻訳（Editor::mouseEvent）が呼び、事象は terminal-mouse が受ける（onMouseEvent）
  std::optional<MouseCell> mouseCell(const Window& w, const input::MouseEvent& e) const override {
    if (!charMode()) return std::nullopt;
    const LineNo line = w.top + std::max(0, e.lineIndex);
    MouseCell c;
    c.row = static_cast<int>(std::max<LineNo>(0, line - static_cast<LineNo>(histCount_)));
    // アプリへは押したマスの桁を送る（行末より右の空白や全角の右半分もそのまま。terminal.md §8）
    c.col = e.column >= 0 ? e.column : cellColumn(line, e.grapheme);
    c.position = positionAt(w, e);
    return c;
  }

  // 窓の事象としての terminal-mouse（§8.3・§8.4。窓・本文の位置・押した位置が持ち物で来たとき）: アプリがマウスを求めていれば
  // 送る。求めていなければ、ホイール（代替画面は矢印・本画面は窓のスクロール）・クリック（窓を選ぶだけ）・ドラッグ（copy モードに入って
  // 領域にする）を、ほかのコマンド（terminal-send-key・mwheel-scroll・mouse-select-window・terminal-copy-mode・mouse-set-region）を
  // 名前で呼んで行う。戻り値はアプリへ送ったか
  bool onMouseEvent(Editor& ed, const CallContext& c, TermMouseEvent m) {
    const WindowId id{static_cast<std::uint32_t>(c.integer(L"window"))};
    const Pos position = c.integer(L"position");
    if (m.type == TermMouseEvent::WheelUp || m.type == TermMouseEvent::WheelDown) {
      if (session_->sendMouse(m)) return true;
      const bool up = m.type == TermMouseEvent::WheelUp;
      if (session_->snapshot().altScreen) {
        const wchar_t* arrow = up ? L"<up>" : L"<down>";
        for (int i = 0; i < 3; ++i) {
          // 選んでいない窓の上で回しても、矢印はその端末へ（選んでいるバッファのコマンドにしない）
          if (ed.selectedWindow().id == id) send(ed, L"terminal-send-key", Value::obj({{L"key", Value::string(arrow)}}));
          else session_->sendKey(arrow);
        }
        return false;
      }
      scrolled_ = true;  // 本画面は窓をスクロールして履歴を読む。画面の頭まで戻るか次の打鍵でまた追う
      scrolledWindow_ = id;
      ed.call(L"mwheel-scroll", Value::obj({{L"window", Value::integer(id.v)}, {L"rows", Value::integer(up ? -3 : 3)}}));
      return false;
    }
    if (m.type == TermMouseEvent::Press) {
      ed.call(L"mouse-select-window", Value::obj({{L"window", Value::integer(id.v)}}));
      mouseSent_ = session_->sendMouse(m);
      sentButton_ = m.button;
      pressArmed_ = !mouseSent_ && m.button == 0;  // ドラッグで選ぶのは左ボタンだけ
      return mouseSent_;
    }
    if (m.type == TermMouseEvent::Drag) {
      if (mouseSent_) {
        m.button = sentButton_;  // 押したボタンで送る
        session_->sendMouse(m);
        return true;
      }
      if (pressArmed_ && c.has(L"start") && position != c.integer(L"start")) {
        pressArmed_ = false;
        ed.call(L"terminal-copy-mode", Value::obj());  // 以後の引きは copy モードの mouse-set-region が続ける（モードの切り替えも名前で呼ぶ。AD-1）
        ed.call(L"mouse-set-region", Value::obj({{L"window", Value::integer(id.v)}, {L"start", Value::integer(c.integer(L"start"))}, {L"position", Value::integer(position)}}));
      }
      return false;
    }
    if (m.type == TermMouseEvent::Release) {
      const bool sent = mouseSent_;
      if (mouseSent_) {
        m.button = sentButton_;
        session_->sendMouse(m);
        mouseSent_ = false;
      }
      pressArmed_ = false;
      return sent;
    }
    return false;
  }

  // ---------------------------------------------------------------- モード
  void setCharMode() {
    if (exited_) throw NemError(L"プロセスは終了しています");
    session_->pump();
    session_->setInputMode(TerminalSession::InputMode::Char);
    scrolled_ = false;
    b_.clearMark();
    placeCursor();
  }
  void setCopyMode() { session_->setInputMode(TerminalSession::InputMode::Copy); }

  // ---------------------------------------------------------------- セッションの写し
  TerminalSessionCallbacks callbacks() {
    TerminalSessionCallbacks cb;
    Term* self = this;  // pump はこの Term が生きている間にだけ呼ぶ
    cb.onScreen = [self](const std::vector<TerminalLine>& news, const TerminalScreenSnapshot& s) { self->applyScreen(news, s); };
    cb.onTitle = [self](const std::wstring& t) { self->title_ = t; };
    cb.onWorkingDirectory = [self](const std::string& uri) {
      if (auto d = terminalDirectoryFromUri(uri)) {
        self->dir_ = *d;
        self->b_.directory = *d;
      }
    };
    cb.onExit = [self](uint32_t code) { self->applyExit(code); };
    // 読み取りスレッドから呼ばれる。中核のスレッドへ回し、8ms まとめて写す（Term* は渡さずバッファの id で引き直す）
    Editor* ed = &ed_;
    const BufferId id = b_.id;
    cb.onWake = [ed, id] {
      ed->post([ed, id] {
        ed->setTimer(kCoalesce, [ed, id] {
          Buffer* b = ed->buffer(id);
          if (!b || !b->cells) return;
          auto keep = b->cells;
          if (auto* t = dynamic_cast<Term*>(keep.get())) t->session_->pump();
        });
      });
    };
    return cb;
  }

 private:
  std::vector<Window*> windows() {
    std::vector<Window*> r;
    for (Frame* f : ed_.frameList())
      for (auto& w : f->windows)
        if (w->buffer == b_.id) r.push_back(w.get());
    return r;
  }

  Pos positionAt(const Window& w, const input::MouseEvent& e) const {
    const LineNo line = std::min<LineNo>(w.top + std::max(0, e.lineIndex), b_.text.lineCount() - 1);
    return std::min<Pos>(b_.text.lineStart(line) + e.grapheme, b_.text.lineEnd(line));
  }

  Pos cursorPos() const {
    const LineNo line = static_cast<LineNo>(histCount_) + cursorRow_;
    const Pos ls = b_.text.lineStart(line);
    const Pos p = b_.text.fromU16(b_.text.toU16(ls) + std::max(0, cursorTextOffset_), text::Snap::Previous);
    return std::clamp(p, ls, b_.text.lineEnd(line));
  }

  void pin(Window& w) {
    const Pos p = cursorPos();
    ed_.setWindowPoint(w, p);
    const LineNo top = static_cast<LineNo>(histCount_);
    const LineNo rows = w.bodyRows();
    const LineNo line = b_.text.lineOf(p);
    w.top = line >= top + rows ? line - rows + 1 : top;
  }

  void placeCursor() {
    const auto ws = windows();
    if (ws.empty()) b_.setPoint(cursorPos());
    for (Window* w : ws) pin(*w);
  }

  LineCol capture(Pos p) const {
    const LineNo l = b_.text.lineOf(p);
    return {l, p - b_.text.lineStart(l)};
  }
  Pos placeAt(LineCol lc, LineNo removed) const {
    lc.line -= removed;
    if (lc.line < 0) return 0;
    if (lc.line >= b_.text.lineCount()) return b_.size();
    const Pos ls = b_.text.lineStart(lc.line);
    return std::min(ls + lc.col, b_.text.lineEnd(lc.line));
  }

  static std::wstring join(const std::vector<std::wstring>& rows, std::size_t from, std::size_t to) {
    std::wstring out;
    for (std::size_t i = from; i < to; ++i) {
      if (i > from) out += L'\n';
      out += rows[i];
    }
    return out;
  }

  // §4: 履歴の行＋画面の行を差し替える
  void applyScreen(const std::vector<TerminalLine>& news, const TerminalScreenSnapshot& snap) {
    if (exited_) return;  // 終了の行を書き足した後は写さない（§2.7）
    const bool copy = session_->inputMode() == TerminalSession::InputMode::Copy;
    // ポイント・マーク・窓の頭を行と桁で覚えて戻すのは、copy モードと、char モードで領域が有効な間（§4.2）。
    // ホイールで履歴を読んでいる間も同じにする（古い行が捨てられても同じ所を見せる）
    const bool keep = copy || b_.markActive || scrolled_;
    const auto ws = windows();
    LineCol savedPoint = capture(b_.point());
    std::optional<LineCol> savedMark;
    const bool markWasActive = b_.markActive;
    std::vector<LineCol> winPoints;
    std::vector<LineNo> winTops;
    if (keep) {
      if (auto m = b_.mark()) savedMark = capture(*m);
      for (Window* w : ws) {
        winPoints.push_back(capture(ed_.windowPoint(*w)));
        winTops.push_back(w->top);
      }
    }

    std::vector<std::wstring> rows;
    rows.reserve(snap.lines.size());
    for (const TerminalLine& l : snap.lines) rows.push_back(l.text);

    LineNo removed = 0;
    if (snap.scrollbackClearCount != clearSeen_) {
      // ED 3: 先頭から書き直す
      std::wstring all;
      for (const TerminalLine& l : news) {
        all += l.text;
        all += L'\n';
      }
      all += join(rows, 0, rows.size());
      (void)b_.text.replace(0, b_.size(), all);
      removed = static_cast<LineNo>(histCount_);
      histStyles_.clear();
      for (const TerminalLine& l : news) histStyles_.push_back(l.styles);
      histCount_ = news.size();
    } else {
      const uint64_t drop = snap.scrollbackDropped > histStart_ ? snap.scrollbackDropped - histStart_ : 0;
      removed = static_cast<LineNo>(std::min<uint64_t>(drop, histCount_));
      if (removed > 0) {
        (void)b_.text.erase(0, b_.text.lineStart(removed));
        for (LineNo i = 0; i < removed; ++i) histStyles_.pop_front();
        histCount_ -= static_cast<std::size_t>(removed);
      }
      if (!news.empty()) {
        std::wstring add;
        for (const TerminalLine& l : news) {
          add += l.text;
          add += L'\n';
          histStyles_.push_back(l.styles);
        }
        const Pos at = screenText_.empty() ? b_.size() : b_.text.lineStart(static_cast<LineNo>(histCount_));
        (void)b_.text.insert(at, add);
        histCount_ += news.size();
      }
      // 画面の行: 行数が同じなら前後の同じ行を残して真ん中だけ置き換える
      const LineNo screenLine = static_cast<LineNo>(histCount_);
      const std::size_t oldN = screenText_.size(), newN = rows.size();
      std::size_t p = 0, s = 0;
      if (oldN == newN && oldN > 0) {
        while (p < newN && screenText_[p] == rows[p]) ++p;
        while (s < newN - p && screenText_[oldN - 1 - s] == rows[newN - 1 - s]) ++s;
        if (p == newN) s = 0;
        else if (s == 0 && p > 0) --p;
      }
      if (!(oldN == newN && oldN > 0 && p == newN)) {
        const Pos from = b_.text.lineStart(screenLine + static_cast<LineNo>(p));
        const Pos to = s > 0 ? b_.text.lineStart(screenLine + static_cast<LineNo>(oldN - s)) : b_.size();
        std::wstring mid = join(rows, p, newN - s);
        if (s > 0) mid += L'\n';
        (void)b_.text.replace(from, to, mid);
      }
    }
    histStart_ = snap.scrollbackDropped;
    clearSeen_ = snap.scrollbackClearCount;
    screenText_ = std::move(rows);
    screenStyles_.clear();
    for (const TerminalLine& l : snap.lines) screenStyles_.push_back(l.styles);
    cursorRow_ = snap.cursorRow;
    cursorTextOffset_ = snap.cursorTextOffset;
    cursorVisible_ = snap.cursorVisible;
    b_.setModified(false);

    if (keep) {
      b_.setPoint(placeAt(savedPoint, removed));
      if (savedMark) {
        b_.setMark(placeAt(*savedMark, removed));
        b_.markActive = markWasActive;
      }
      for (std::size_t i = 0; i < ws.size(); ++i) {
        ed_.setWindowPoint(*ws[i], placeAt(winPoints[i], removed));
        ws[i]->top = std::max<LineNo>(0, winTops[i] - removed);
      }
    }
    if (!copy && !scrolled_) placeCursor();  // char モードはポイントを端末のカーソルに置く
    // シェルが知らせたディレクトリ（OSC 7）は、出力を受けるたびに違っていれば入れ直す（§2.6）
    if (!dir_.empty() && b_.directory != dir_) b_.directory = dir_;
    ed_.rehighlight(b_.id);
    ed_.dirty = true;
  }

  // §2.7
  void applyExit(uint32_t code) {
    const bool wasChar = session_->inputMode() == TerminalSession::InputMode::Char;
    exited_ = true;
    b_.appendOutput(terminalExitText(code));
    b_.setModified(false);
    session_->setInputMode(TerminalSession::InputMode::Copy);
    // char モードで見ていたら、終わりの行が見える所へ（画面の空行の後ろに足すので、そのままでは窓の外になる）。
    // copy モードで読んでいる・選んでいる間は、ポイントと領域を動かさない
    for (Window* w : wasChar ? windows() : std::vector<Window*>()) {
      ed_.setWindowPoint(*w, b_.size());
      w->top = std::max<LineNo>(0, b_.text.lineCount() - w->bodyRows());
    }
    ed_.message(b_.name + L": プロセスが終了しました");
    ed_.dirty = true;
  }

  // 送信系はコマンドとして走らせる（マクロに記録される・AD-1）
  void send(Editor& ed, const wchar_t* command, Value args);

  // スタイル番号 → 顔の名前（無ければ顔を作る）。既定の見た目は空
  const std::wstring& faceName(Editor& ed, uint32_t id) {
    auto it = faces_.find(id);
    if (it != faces_.end()) return it->second;
    const TermStyle s = session_->styleOf(id);
    std::wstring name;
    if (!(s == TermStyle{})) {
      wchar_t buf[64];
      swprintf_s(buf, L"term:%d.%06x:%d.%06x:%x", s.fg.kind, s.fg.value, s.bg.kind, s.bg.value, s.attrs);
      name = buf;
      // 顔の番号は 16 ビット。真色を使い続ける出力で表を使い切らないよう、上限の後の新しい色は既定の色で出す
      if (!ed.findFace(name) && ed.faces().size() >= 16000) {
        name.clear();
      } else if (!ed.findFace(name)) {
        auto color = [](const TermColor& c) {
          view::Color v;
          if (c.kind == TermColor::Palette) {
            v.kind = view::Color::Kind::Indexed;
            v.index = static_cast<std::uint8_t>(c.value);
          } else if (c.kind == TermColor::Rgb) {
            v.kind = view::Color::Kind::Rgb;
            v.rgb = c.value;
          }
          return v;
        };
        view::FaceStyle f;
        f.name = name;
        f.fg = color(s.fg);
        f.bg = color(s.bg);
        f.bold = (s.attrs & TermBold) != 0;
        f.dim = (s.attrs & TermDim) != 0;
        f.italic = (s.attrs & TermItalic) != 0;
        f.underline = (s.attrs & TermUnderline) != 0;
        f.inverse = (s.attrs & TermInverse) != 0;
        f.strike = (s.attrs & TermStrike) != 0;
        ed.setFace(f);
      }
    }
    return faces_.emplace(id, std::move(name)).first->second;
  }

  int cellColumn(LineNo line, Pos grapheme) const {
    const std::wstring t = b_.text.lineText(line);
    const Pos ls = b_.text.lineStart(line), le = b_.text.lineEnd(line);
    const U16 base = b_.text.toU16(ls);
    int col = 0;
    for (Pos g = 0; g < grapheme; ++g) {
      if (ls + g >= le) {
        ++col;
        continue;
      }
      const std::size_t u = static_cast<std::size_t>(b_.text.toU16(ls + g) - base);
      const std::size_t next = static_cast<std::size_t>(b_.text.toU16(ls + g + 1) - base);
      col += u < t.size() && next > u ? gridCells(std::wstring_view(t).substr(u, next - u)) : 1;
    }
    return col;
  }

  Editor& ed_;
  Buffer& b_;
  std::unique_ptr<TerminalSession> session_;
  bool exited_ = false;
  bool scrolled_ = false;
  WindowId scrolledWindow_{};
  bool mouseSent_ = false;
  int sentButton_ = 0;
  bool pressArmed_ = false;   // 左を押した（引けば選び始める）
  std::wstring dir_;          // OSC 7 で知らせられたディレクトリ
  std::wstring title_;
  uint64_t histStart_ = 0;
  std::size_t histCount_ = 0;
  uint64_t clearSeen_ = 0;
  std::deque<std::vector<uint32_t>> histStyles_;
  std::vector<std::wstring> screenText_;
  std::vector<std::vector<uint32_t>> screenStyles_;
  int cursorRow_ = 0;
  int cursorTextOffset_ = 0;
  bool cursorVisible_ = true;
  std::map<uint32_t, std::wstring> faces_;
};

// 打鍵の横取りが runCommand に渡す引数（run は引数を渡せないので collect が受け取る）
struct Pending {
  Value args = Value::obj();
};
Pending g_pending;  // 中核のスレッドだけが触る

void Term::send(Editor& ed, const wchar_t* command, Value args) {
  g_pending.args = std::move(args);
  ed.runCommand(command);
  g_pending.args = Value::obj();
}

std::wstring envValue(const wchar_t* name) {
  wchar_t buf[512];
  const DWORD n = GetEnvironmentVariableW(name, buf, 512);
  return n == 0 || n >= 512 ? std::wstring() : std::wstring(buf, n);
}

Term& requireTerminal(Editor& ed) {
  Buffer& b = ed.working();
  if (auto* t = dynamic_cast<Term*>(b.cells.get())) return *t;
  throw NemError(L"端末のバッファではありません: " + b.name);
}

// 窓の事象（window が持ち物で来たとき）は、その窓のバッファの端末（選んでいない窓でも）
Term& terminalOf(Editor& ed, const CallContext& c) {
  if (c.has(L"window"))
    if (Window* w = ed.window(WindowId{static_cast<std::uint32_t>(c.integer(L"window"))}))
      if (Buffer* b = ed.buffer(w->buffer))
        if (auto* t = dynamic_cast<Term*>(b->cells.get())) return *t;
  return requireTerminal(ed);
}

}  // namespace

// 端末を開く（§2.3）。command が空ならログインシェル。commandLine を与えるとそれを子のコマンド行にする。戻り値はバッファ名。
std::wstring openTerminal(Editor& ed, const std::wstring& baseName, const std::wstring& command, const std::wstring& commandLine) {
  Window& w = ed.selectedWindow();
  Buffer* from = ed.minibufferActive() ? ed.buffer(w.buffer) : &ed.working();
  const std::wstring directory = from ? from->directory : ed.config.startDirectory;

  Buffer& b = ed.createBuffer(baseName);
  b.directory = directory;
  b.text.setUndoRecording(false);
  ed.modes().setTerminal(b.id, true);
  ed.setReadOnly(b, true);

  const int cols = std::max(10, w.rect.cols - 1);
  const int rows = std::max(2, w.bodyRows());
  auto session = TerminalSession::create(cols, rows);
  const bool dark = ed.dark();
  session->setDefaultColors(dark ? 0xE6E6E6u : 0x000000u, dark ? 0x1E1E1Eu : 0xFFFFFFu);
  auto term = std::make_shared<Term>(ed, b, std::move(session));
  b.cells = term;

  ConPtyOptions opts;
  if (!commandLine.empty()) opts.command = commandLine;
  else if (!command.empty()) opts.command = shellCommandLine(defaultShellPath(), command);
  opts.cwd = directory;
  opts.cols = cols;
  opts.rows = rows;
  const std::wstring lang = envValue(L"LANG");
  opts.env.emplace_back(L"TERM_PROGRAM", L"nem");
  opts.env.emplace_back(L"LANG", lang.empty() ? std::wstring(L"ja_JP.UTF-8") : lang);
  opts.env.emplace_back(L"COLORFGBG", dark ? L"15;0" : L"0;15");

  std::wstring error;
  if (nem::fakeproc::active() && nem::fakeproc::ptyWrite()) {  // 確かめの偽の端末（子は起こさない）
    term->session().startDetached(term->callbacks(), [](std::string_view bytes) { nem::fakeproc::ptyWrite()(std::string(bytes)); });
    nem::fakeproc::ptyFeed() = [weak = std::weak_ptr<Term>(term)](const std::string& bytes) {
      if (auto t = weak.lock()) t->session().injectOutput(bytes);
    };
    nem::fakeproc::ptyExit() = [weak = std::weak_ptr<Term>(term)](unsigned code) {
      if (auto t = weak.lock()) t->session().injectExit(code);
    };
  } else if (!term->session().start(opts, term->callbacks(), &error)) {
    const BufferId id = b.id;
    b.cells.reset();
    ed.killBuffer(id);
    throw NemError(error.empty() ? std::wstring(L"端末を起動できません") : error);
  }
  const std::wstring name = b.name;
  ed.switchToBuffer(b);
  if (nem::fakeproc::active() && !nem::fakeproc::ptyOutput().empty()) term->session().injectOutput(nem::fakeproc::ptyOutput());
  return name;
}

void registerTerminalCommands(Editor& ed) {
  Editor* e = &ed;
  auto passThrough = [](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) { proceed(std::move(args)); };
  auto pending = [](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
    Value p = std::move(g_pending.args);
    g_pending.args = Value::obj();
    if (p.isObject())
      for (auto& kv : p.object)
        if (!args.get(kv.first)) args.set(kv.first, kv.second);
    proceed(std::move(args));
  };

  ed.implement(L"terminal", [e](const CallContext& c) {
    const std::wstring cmd = c.string(L"command");
    return Value::string(openTerminal(*e, cmd.empty() ? std::wstring(L"*terminal*") : L"*" + cmd + L"*", cmd, L""));
  }).collect = passThrough;
  ed.implement(L"shell", [e](const CallContext&) { return Value::string(openTerminal(*e, L"*shell*", L"", L"")); });

  ed.implement(L"terminal-char-mode", [e](const CallContext&) {
    requireTerminal(*e).setCharMode();
    return Value::null();
  });
  ed.implement(L"terminal-copy-mode", [e](const CallContext& c) {
    requireTerminal(*e).setCopyMode();
    if (c.calledInteractively) e->message(L"端末: エディタ操作（C-c C-k で端末へ戻る）");
    return Value::null();
  });
  ed.implement(L"terminal-interrupt", [e](const CallContext&) {
    requireTerminal(*e).session().interrupt();
    return Value::null();
  });
  ed.implement(L"terminal-send-key", [e](const CallContext& c) {
    Term& t = requireTerminal(*e);
    const std::wstring k = c.string(L"key");
    t.followOutput();
    if (!t.session().sendKey(k)) throw NemError(L"端末へ送れないキー: " + k);
    return Value::null();
  }).collect = pending;
  ed.implement(L"terminal-send-string", [e](const CallContext& c) {
    Term& t = requireTerminal(*e);
    t.followOutput();
    t.session().sendString(c.string(L"text"));
    return Value::null();
  }).collect = pending;
  ed.implement(L"terminal-paste", [e](const CallContext& c) {
    Term& t = requireTerminal(*e);
    std::optional<std::wstring> text;
    if (c.has(L"text")) text = c.string(L"text");
    if (!text) text = e->currentKill(0);  // クリップボード → kill ring の最新（§7.5）
    if (!text || text->empty()) throw NemError(L"貼る文字列がありません");
    t.followOutput();
    t.session().paste(*text);
    return Value::null();
  }).collect = pending;

  ed.implement(L"terminal-mouse", [e](const CallContext& c) {
    Term& t = terminalOf(*e, c);
    static const std::map<std::wstring, TermMouseEvent::Type> types = {
        {L"press", TermMouseEvent::Press},   {L"release", TermMouseEvent::Release},  {L"drag", TermMouseEvent::Drag},
        {L"move", TermMouseEvent::Move},     {L"wheel-up", TermMouseEvent::WheelUp}, {L"wheel-down", TermMouseEvent::WheelDown}};
    const std::wstring ev = c.string(L"event");
    const auto it = types.find(ev);
    if (it == types.end()) throw NemError(L"event が読めません: " + ev);
    TermMouseEvent m;
    m.type = it->second;
    m.col = static_cast<int>(c.integer(L"col"));
    m.row = static_cast<int>(c.integer(L"row"));
    m.button = static_cast<int>(c.integer(L"button", 0));
    std::wistringstream mods(c.string(L"modifiers"));
    std::wstring word;
    while (mods >> word) {
      if (word == L"shift") m.shift = true;
      else if (word == L"meta") m.meta = true;
      else if (word == L"control") m.control = true;
    }
    // 窓の事象（window・position が持ち物で来た）は、アプリへ送れなければ表示側の振る舞い（§8.3・§8.4）。外の口の呼び出しは送るだけ（§8.2）
    if (c.has(L"window") && c.has(L"position")) return Value::boolean(t.onMouseEvent(*e, c, m));
    return Value::boolean(t.session().sendMouse(m));
  });

  ed.implement(L"terminal-screen", [e](const CallContext&) {
    TerminalSession& s = requireTerminal(*e).session();
    const TerminalScreenSnapshot snap = s.snapshot();
    Value lines = Value::array();
    for (const std::wstring& l : s.screenLines()) lines.list.push_back(Value::string(l));
    return Value::obj({{L"lines", std::move(lines)},
                       {L"cursor", Value::obj({{L"row", Value::integer(snap.cursorRow)}, {L"col", Value::integer(snap.cursorCol)}})},
                       {L"rows", Value::integer(s.rows())},
                       {L"cols", Value::integer(s.cols())},
                       {L"title", Value::string(s.title())},
                       {L"alt_screen", Value::boolean(snap.altScreen)},
                       {L"running", Value::boolean(s.running())}});
  });

  // 終わるときに子を全部終わらせる（中核の列が消える前に読み取りスレッドを止める）
  ed.onShutdown.push_back([e] {
    for (Buffer* b : e->bufferList()) b->cells.reset();
  });
}

void registerShellCommands(Editor& ed);  // ShellCommands.cpp（M-!・M-|）

void registerTerminal(Editor& ed) {
  registerTerminalCommands(ed);
  registerShellCommands(ed);
}

}  // namespace nem::core
