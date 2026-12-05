// 中核の状態 → 描画の写し（Snapshot.h・mac-behavior.md §4 の形）と、マウス（窓・見える行・書記素 → ポイント）。
#include <windows.h>

#include <algorithm>
#include <tuple>

#include "Display.h"
#include "EditorImpl.h"
#include "HiLock.h"

namespace nem::core {

namespace {

// 折り返さない 1 本の行のうち、横に H 桁ずらした幅 C の窓に掛かる書記素の範囲 [first, second)。
// 左右に印の分の余りを持たせる。右はもう 1 画面分も持つ（IME の変換中は UI が H を右へ寄せ直す）。
// 行の全部が左の外なら最後の 1 字を残す（左端の「$」を出すため）。
// point: ポイントのある行ならその行の中の位置（そうでなければ -1）。ポイントの周りまで必ず載せる（手で横にずらして
// 窓の外に出ても、UI はカーソルと IME の未確定を写しの中の書記素の位置として引き、変換中は H をポイントの所へ寄せる）
std::pair<Pos, Pos> visibleRange(const LineLayout& l, int hscroll, int columns, Pos point) {
  constexpr int kSlack = 8;
  const Pos n = l.size();
  const auto begin = l.x.begin(), end = l.x.begin() + static_cast<std::ptrdiff_t>(n);
  Pos from = static_cast<Pos>(std::lower_bound(begin, end, hscroll - kSlack) - begin);
  const Pos to = static_cast<Pos>(std::lower_bound(begin, end, hscroll + 2 * columns + kSlack) - begin);
  from = std::max<Pos>(0, std::min(from, n - 1));
  Pos until = std::max(to, std::min(n, from + 1));
  if (point >= 0) {
    from = std::min(from, std::max<Pos>(0, point - columns));
    until = std::max(until, std::min<Pos>(n, point + 2 * columns));
  }
  return {from, until};
}

std::wstring percent(long long n) { return std::to_wstring(n) + L"%"; }

// " U:--  名前    All  L1  C0    (モード)"
std::wstring modeLine(Editor& ed, Buffer& b, const Window& w, Pos point) {
  std::wstring s = L" ";
  s += b.file.coding.modelineMark();
  const bool ro = b.readOnly();
  if (ro && !b.cells) s += b.modified() ? L"%*" : L"%%";
  else s += b.modified() ? L"**" : L"--";
  s += L"  " + b.name + L"    ";
  const LineNo total = b.text.lineCount();
  const LineNo rows = w.bodyRows();
  std::wstring where;
  bool atTop = w.top == 0, atBottom = w.top + rows >= total;
  if (!w.shown.empty()) {  // 表示行で決める
    // 横に切り出したとても長い行は写しの始まりが 0 でないので、窓の先頭の目印も見る
    atTop = w.shown.front().line == 0 && (w.shown.front().start == 0 || (w.start.v != 0 && b.text.markerPos(w.start) == 0));
    atBottom = w.shown.back().line + 1 >= total && w.shown.back().last;
  }
  if (atTop && atBottom) where = L"All";
  else if (atTop) where = L"Top";
  else if (atBottom) where = L"Bot";
  else where = percent(std::min<LineNo>(99, w.top * 100 / std::max<LineNo>(1, total - rows)));
  const LineNo line = b.text.lineOf(point);
  s += where + L"  L" + std::to_wstring(line + 1) + L"  C" + std::to_wstring(point - b.text.lineStart(line));
  s += L"    (" + (b.cells ? b.cells->modeName() : ed.modes().modeLineName(b.id)) + L")";
  return s;
}

bool sameLine(const view::Line& a, const view::Line& b) {
  if (a.number != b.number || a.offset != b.offset || a.wrapped != b.wrapped || a.text != b.text || a.faces.size() != b.faces.size() || a.overlays.size() != b.overlays.size()) return false;
  if (a.hscroll != b.hscroll || a.table != b.table || a.cellX != b.cellX || a.cellW != b.cellW || a.fills != b.fills) return false;
  for (std::size_t i = 0; i < a.faces.size(); ++i)
    if (a.faces[i].start != b.faces[i].start || a.faces[i].end != b.faces[i].end || a.faces[i].face != b.faces[i].face) return false;
  for (std::size_t i = 0; i < a.overlays.size(); ++i)
    if (a.overlays[i].start != b.overlays[i].start || a.overlays[i].end != b.overlays[i].end || a.overlays[i].kind != b.overlays[i].kind) return false;
  return true;
}

void addOverlay(view::Line& l, view::Overlay::Kind kind, Pos from, Pos to, Pos ls, Pos le) {
  if (to <= ls || from > le || from >= to) return;
  view::Overlay o;
  o.kind = kind;
  o.start = std::max(from, ls) - ls;
  o.end = to > le ? (le - ls) + 1 : to - ls;
  if (o.end > o.start) l.overlays.push_back(o);
}

// Windows の終了を止める理由（W-29）: ファイルを持つ未保存のバッファの件数と名前。無ければ空。OS の上限は 255 字。
std::wstring sessionEndBlockReason(Editor& ed) {
  std::wstring names;
  std::size_t count = 0;
  for (Buffer* b : ed.bufferList()) {
    if (!b->file.path || !b->modified()) continue;
    if (count++) names += L", ";
    names += b->name;
  }
  if (count == 0) return {};
  std::wstring out = L"保存していないファイルが " + std::to_wstring(count) + L" 件あります: " + names;
  constexpr std::size_t kMax = 255;
  if (out.size() > kMax) {
    std::size_t cut = kMax - 1;
    if (out[cut - 1] >= 0xD800 && out[cut - 1] <= 0xDBFF) --cut;  // サロゲートの組を割らない
    out = out.substr(0, cut) + L"…";
  }
  return out;
}

}  // namespace

view::SnapshotPtr Editor::buildSnapshot() {
  auto s = std::make_shared<view::Snapshot>();
  s->version = ++impl_->snapshotVersion;
  s->dark = dark();
  s->exit = exitRequested_;
  s->sessionEndBlockReason = sessionEndBlockReason(*this);
  s->previews = previews_;
  {
    const Value ff = options_.value(L"font-family", BufferId{});
    if (ff.isString()) s->fontFamily = ff.s;
    const Value fs = options_.value(L"font-size", BufferId{});
    if (fs.isInt()) s->fontSizePt = static_cast<int>(fs.i);
  }
  s->input.processedSeq = processedSeq;
  s->input.keySequencePending = impl_->dispatcher.pending();
  s->input.prefixArgPending = impl_->prefixActive;
  // 英字だけを打つ入力の間（keys §7.2）: コマンド名・設定項目の名前などのミニバッファと、y/n・yes/no の問い（S-62）
  {
    const auto top = topKeyState();
    s->input.wantsASCIIInput = (minibufferSelected() && impl_->mb->asciiOnly) || (top && top->wantsASCII());
  }
  s->input.dragRegionOut = optionBool(L"mouse-drag-and-drop-region") && optionBool(L"mouse-drag-and-drop-region-cross-program");

  {
    const Buffer& cur = this->current();
    s->input.terminalCharMode = !minibufferSelected() && !s->input.keySequencePending && !s->input.prefixArgPending && cur.cells && cur.cells->charMode();
  }

  Frame* current = &currentFrame();
  for (auto& fp : impl_->frames) {
    Frame& f = *fp;
    view::FrameView fv;
    fv.id = f.id;
    fv.current = &f == current;
    for (auto& wp : f.windows) {
      Window& w = *wp;
      Buffer* b = buffer(w.buffer);
      if (!b) continue;
      const bool selected = f.selected == w.id;
      const std::shared_ptr<CellSource> cells = b->cells;
      if (cells) cells->prepare(*this, w);
      const Pos point = (selected && &f == current) ? b->point() : b->text.markerPos(w.point);
      const LineNo total = b->text.lineCount();
      const LineNo rows = w.bodyRows();
      const LineNo pline = b->text.lineOf(point);
      // 表示行・先頭・横のずれ（display.md §2〜§4）
      ScreenLines screen(*this, w, *b);
      const Pos pcolumn = point - b->text.lineStart(pline);
      const VisualRow at = screen.rowOf(point);
      VisualRow topRow = screen.top(w);
      {
        bool visible = !(at < topRow) && at.line - topRow.line < rows;
        if (visible) visible = !(screen.moved(topRow, rows - 1) < at);
        const bool recenter = w.recenter && !cells;
        if (recenter || (w.followCursor && !visible)) topRow = screen.moved(at, -(rows / 2));  // 中央へ
        screen.setTop(w, topRow);
        w.recenter = false;
        w.followCursor = true;
      }
      if (!screen.scrollsHorizontally(pline, pline)) {
        w.hscroll = 0;
        w.manualHScroll = false;
      } else if (w.manualHScroll && w.manualPoint == point && w.manualVersion == b->text.version()) {
        // 手で横にずらした後は、動くか打つまでそのまま
      } else {
        w.manualHScroll = false;
        const LineLayout& l = screen.line(pline).layout;
        const int cx = l.x[static_cast<std::size_t>(pcolumn)];
        const int cw = pcolumn < l.size() ? std::max(1, l.widths[static_cast<std::size_t>(pcolumn)]) : 1;
        const int C = screen.columns();
        const int left = w.hscroll > 0 ? w.hscroll + 1 : 0;  // 左端は「$」の印が 1 桁、右端も印の 1 桁を空ける
        if (cx < left || cx + cw > w.hscroll + C - 1) w.hscroll = cx + cw <= C - 1 ? 0 : std::max(0, cx - C / 2);
      }

      view::WindowView wv;
      wv.id = w.id;
      wv.buffer = b->id;
      wv.rect = w.rect;
      wv.tabWidth = screen.tabWidth();
      wv.textColumns = screen.columns();
      wv.wrapLines = !cells && !screen.truncated();
      wv.lineNumberColumns = screen.numberColumns();
      // ミニバッファを開いている今のフレームでは、打つ所はミニバッファ（偽にすると UI はミニバッファに塗りのカーソルと IME の未確定を出す）
      wv.selected = selected && !(fv.current && minibufferSelected());
      wv.modeLineSelected = selected && fv.current;
      // 窓の題は選んでいる窓のバッファ名（nem.mac の updateTitle）。保存していないファイルは mac の閉じるボタンの点の代わりに ●
      if (selected) fv.title = (b->modified() && b->file.path ? L"● " : L"") + b->name;

      const LineNo count = std::max<LineNo>(0, std::min<LineNo>(rows, total - w.top));
      std::vector<std::vector<HighlightSpan>> spans(static_cast<std::size_t>(count));
      if (cells) {
        wv.layout = view::Layout::Cells;
        for (LineNo i = 0; i < count; ++i) cells->spans(*this, w.top + i, spans[static_cast<std::size_t>(i)]);
      } else if (const FixedFaces* fixed = b->get<FixedFaces>(L"fixed-faces")) {
        for (LineNo i = 0; i < count; ++i)
          if (static_cast<std::size_t>(w.top + i) < fixed->lines.size()) spans[static_cast<std::size_t>(i)] = fixed->lines[static_cast<std::size_t>(w.top + i)];
      } else if (highlighter_ && count > 0) {
        // とても長い行は、写しに載る範囲の区間だけをもらう
        std::vector<std::pair<Pos, Pos>> clip;
        LineNo used = 0;  // この行より上で使う表示行の数
        LineNo wanted = 0;  // 窓に出うる行の数（長い行が窓を埋めれば、後ろの行は色付けしない）
        for (LineNo i = 0; i < count && used < rows; ++i) {
          wanted = i + 1;
          const LineNo n = w.top + i;
          if (b->text.lineEnd(n) - b->text.lineStart(n) <= kLongLine) {
            ++used;  // 少なくとも 1 本
            continue;
          }
          const ScreenLines::Placed& placed = screen.line(n);
          const int sub = i == 0 ? std::min(topRow.sub, placed.layout.rowCount() - 1) : 0;
          std::pair<Pos, Pos> range;
          if (placed.layout.rowCount() == 1) {
            range = visibleRange(placed.layout, screen.scrollsHorizontally(n, pline) ? w.hscroll : 0, screen.columns(),
                                 n == pline ? pcolumn : -1);
            ++used;
          } else {
            const int end = static_cast<int>(std::min<LineNo>(placed.layout.rowCount(), sub + (rows - used)));
            range = {placed.layout.rowBegin(sub), placed.layout.rowEnd(end - 1)};
            used += end - sub;
          }
          if (clip.empty()) clip.assign(static_cast<std::size_t>(count), {0, -1});
          clip[static_cast<std::size_t>(i)] = range;
        }
        if (!clip.empty()) clip.resize(static_cast<std::size_t>(wanted));
        highlighter_->spans(*this, *b, w.top, wanted, spans, clip.empty() ? nullptr : &clip);
        spans.resize(static_cast<std::size_t>(count));
      }
      if (!cells) addHiLockSpans(*this, *b, w.top, count, spans);  // highlight-regexp の強調
      auto& cache = impl_->lineCache[w.id.v];
      std::map<std::pair<LineNo, int>, view::LinePtr> next;
      w.shown.clear();
      int cursorRow = -1;
      for (LineNo i = 0; i < count && static_cast<LineNo>(wv.lines.size()) < rows; ++i) {
        const LineNo n = w.top + i;
        const std::wstring_view full = b->text.lineView(n);
        const Pos ls = b->text.lineStart(n), le = b->text.lineEnd(n);
        const ScreenLines::Placed& placed = screen.line(n);
        const LineLayout& layout = placed.layout;
        const int shift = !cells && screen.scrollsHorizontally(n, pline) ? w.hscroll : 0;
        const int parts = layout.rowCount();
        for (int k = i == 0 ? std::min(topRow.sub, parts - 1) : 0; k < parts && static_cast<LineNo>(wv.lines.size()) < rows; ++k) {
          const bool last = k + 1 == parts;
          Pos from = layout.rowBegin(k);
          Pos to = last ? le - ls : layout.rowEnd(k);
          // 折り返さないとても長い行は、見える桁の範囲だけを写しに載せる（桁は行の頭からの値のまま）
          const bool clipped = !cells && parts == 1 && to - from > kLongLine;
          if (clipped) std::tie(from, to) = visibleRange(layout, shift, screen.columns(), n == pline ? pcolumn : -1);
          auto line = std::make_shared<view::Line>();
          line->number = n;
          line->offset = clipped ? 0 : from;  // 写しの offset は折り返しの続きの印（切り出した 1 本は行の頭と同じに扱う）
          line->wrapped = !last;
          line->hscroll = shift;
          line->table = placed.table != nullptr;
          if (parts == 1 && !clipped) {
            line->text = full;
            if (!cells) line->graphemeU16 = placed.offsets;
          } else {
            const std::uint32_t u0 = placed.offsets[static_cast<std::size_t>(from)];
            line->text = full.substr(u0, placed.offsets[static_cast<std::size_t>(to)] - u0);
            for (Pos g = from; g <= to; ++g) line->graphemeU16.push_back(placed.offsets[static_cast<std::size_t>(g)] - u0);
          }
          if (!cells) {
            for (Pos g = from; g < to; ++g) {
              line->cellX.push_back(layout.x[static_cast<std::size_t>(g)]);
              line->cellW.push_back(layout.widths[static_cast<std::size_t>(g)]);
            }
            // 行末の桁。折り返した行は最後の字の右端
            line->cellX.push_back(last && to == layout.size() ? layout.x[static_cast<std::size_t>(to)]
                                       : (to > from ? layout.x[static_cast<std::size_t>(to) - 1] + layout.widths[static_cast<std::size_t>(to) - 1] : 0));
            line->fills = layout.fills;
          }
          for (const HighlightSpan& h : spans[static_cast<std::size_t>(i)]) {
            view::FaceSpan sp;
            sp.start = std::clamp<Pos>(h.start - from, 0, to - from);
            sp.end = std::clamp<Pos>(h.end - from, 0, to - from);
            if (sp.end <= sp.start) continue;
            sp.face = faceId(h.face);
            line->faces.push_back(sp);
          }
          if (selected && b->markActive) {
            if (auto r = b->region()) addOverlay(*line, view::Overlay::Kind::Region, r->first, r->second, ls + from, ls + to);
          }
          if (selected && b->isearchMatch)
            addOverlay(*line, view::Overlay::Kind::IsearchMatch, b->isearchMatch->first, b->isearchMatch->second, ls + from, ls + to);
          if (n == pline && at.sub == k) cursorRow = static_cast<int>(wv.lines.size());
          view::LinePtr result;
          const std::pair<LineNo, int> key{n, k};
          auto old = cache.find(key);
          if (old != cache.end() && sameLine(*old->second, *line) && (!cells || !old->second->graphemeU16.empty())) {
            result = old->second;
          } else {
            if (cells) line->graphemeU16 = graphemeOffsets(*b, n);
            result = std::move(line);
          }
          next[key] = result;
          w.shown.push_back({n, from, to, last});
          wv.lines.push_back(std::move(result));
        }
      }
      cache = std::move(next);
      wv.cursor.lineIndex = cursorRow;
      wv.cursor.grapheme = cursorRow >= 0 ? pcolumn - w.shown[static_cast<std::size_t>(cursorRow)].start : pcolumn;
      if (cursorRow < 0) wv.cursor.style = view::Cursor::Style::Hidden;
      else wv.cursor.style = (selected && fv.current && !minibufferSelected()) ? view::Cursor::Style::Box : view::Cursor::Style::Hollow;
      if (cells && cells->charMode() && !cells->cursorVisible()) wv.cursor.style = view::Cursor::Style::Hidden;
      wv.modeLine = modeLine(*this, *b, w, point);
      fv.windows.push_back(std::move(wv));
    }
    if (fv.title.empty()) fv.title = L"nem";
    if (fv.current && impl_->mb) {
      Buffer* m = buffer(BufferId{impl_->minibufferId});
      auto& mv = fv.minibuffer;
      mv.active = true;
      mv.prompt = impl_->mb->prompt;
      std::wstring input = m->allText();
      mv.notice = impl_->mbNotice;
      mv.cursor = m->point();
      if (impl_->mb->secret) {
        input = std::wstring(static_cast<std::size_t>(m->size()), L'•');
        for (std::uint32_t u = 0; u <= input.size(); ++u) mv.inputGraphemeU16.push_back(u);
      } else {
        for (Pos p = 0; p <= m->size(); ++p) mv.inputGraphemeU16.push_back(static_cast<std::uint32_t>(m->text.toU16(p)));
      }
      mv.input = std::move(input);
    }
    if (fv.current) {
      fv.echo = echo_;
      std::wstring p;
      // 上の状態の問いが空なら下の状態の問い（前置引数の入力の下の isearch・query-replace など）
      for (auto it = impl_->keyStates.rbegin(); it != impl_->keyStates.rend() && p.empty(); ++it) p = (*it)->prompt();
      if (impl_->keyStates.empty()) {
        if (!impl_->valueReaders.empty()) p = impl_->valueReaders.back()->prompt();
      }
      if (!p.empty()) fv.echo = p + (echo_.empty() ? L"" : L" " + echo_);
    }
    s->frames.push_back(std::move(fv));
  }
  s->faces = faces_;
  return s;
}

// マウスの事象の翻訳（ad1-commands §8.1）。窓の層が送る事象（窓・見える行・書記素）を「事象名＋事象の持ち物」にして返す。
// ここは窓の id・本文の位置を引くだけで、ポイント・マーク・窓の選択・スクロールは変えない（それはコマンドの仕事。mouse-*・mwheel-scroll）。
// 押した位置（start）・押した回数（click-count）は事象の側の持ち物で、押し始めからの覚え（impl_->mouse）に持つ。
std::optional<Editor::PositionedEvent> Editor::mouseEvent(const input::MouseEvent& e) {
  using Kind = input::MouseEvent::Kind;
  auto& track = impl_->mouse;
  const int button = e.button == 0 ? 1 : (e.button == 2 ? 2 : 3);  // 左 mouse-1・中 mouse-2・右 mouse-3（Emacs と同じ番号）
  const std::wstring n = std::to_wstring(button);
  auto named = [&](const std::wstring& base) { return key::normalize(e.modifiers + base); };

  PositionedEvent ev;
  ev.context = Value::obj();
  std::optional<CellSource::MouseCell> cell;  // char モードの端末の窓なら、格子の座標
  auto addTerminalContext = [&](const wchar_t* event) {
    const key::Modifiers mods = key::modifiersOf(e.modifiers);  // 修飾の読み替えは鍵の層（KeyName）
    std::wstring words;
    for (const auto& [on, word] : {std::pair<bool, const wchar_t*>{mods.shift, L"shift"}, {mods.meta, L"meta"}, {mods.ctrl, L"control"}})
      if (on) words += (words.empty() ? L"" : L" ") + std::wstring(word);
    ev.context.set(L"event", Value::string(event));
    ev.context.set(L"col", Value::integer(cell->col));
    ev.context.set(L"row", Value::integer(cell->row));
    ev.context.set(L"button", Value::integer(e.button == 1 ? 2 : (e.button == 2 ? 1 : 0)));  // 中核: 0 左・1 右・2 中 → 端末: 0 左・1 中・2 右
    ev.context.set(L"modifiers", Value::string(words));
  };
  const bool inMinibufferText = e.lineIndex == -3;  // ミニバッファの入力を押した（W-30）
  if (inMinibufferText) {
    if (e.kind == Kind::Wheel) return std::nullopt;
    ev.window = WindowId{0};
    ev.context.set(L"window", Value::integer(0));
    ev.context.set(L"position", Value::integer(e.grapheme));
  } else {
    Window* w = window(e.window);
    if (!w) return std::nullopt;
    Buffer* b = buffer(w->buffer);
    if (!b) return std::nullopt;
    ev.window = w->id;
    ev.context.set(L"window", Value::integer(w->id.v));
    // char モードの端末の窓: 格子の座標（画面の行・桁）と本文の位置は端末が引く。事象は端末のアプリへ送る持ち物（event・col・row・
    // button・modifiers）も運び、キーマップ terminal-char に割り当ての無い事象は terminal-mouse が受ける（handleEvent）
    if (auto cells = b->cells; cells && !minibufferActive() && e.lineIndex != -2 && cells->charInput()) cell = cells->mouseCell(*w, e);
    if (e.kind == Kind::Wheel) {
      // 上へ回すと前の行（rows・columns は符号つき。縦は表示行の単位・横は桁。display.md §8）
      // 束ねた事象は刻み（120）の合計を持つ（Inbox::take）。合計が 0（上と下が打ち消した）なら何も起きない
      if (e.wheelDelta == 0) return std::nullopt;
      const bool back = e.wheelDelta > 0;
      const int ticks = cell ? 1 : std::max(1, std::abs(e.wheelDelta) / 120);  // 端末のアプリへの事象は 1 刻みずつ（Core が刻みの数だけ送る）
      ev.name = named(back ? L"<wheel-up>" : L"<wheel-down>");
      const auto parsed = key::parse(ev.name);
      if (parsed && parsed->shift) ev.context.set(L"columns", Value::integer((back ? -4 : 4) * ticks));  // 横のホイール（Shift+ホイールも）
      else ev.context.set(L"rows", Value::integer((back ? -3 : 3) * ticks));
      if (cell) addTerminalContext(back ? L"wheel-up" : L"wheel-down");
      return ev;
    }
    if (e.lineIndex == -2) {
      ev.area = L"mode-line";
    } else {
      // 押した見える行 → 本文の位置（折り返しの続きの行は、行の中の始まりを足す・W-32）
      const int row = std::max(0, e.lineIndex);
      LineNo line = w->top + row;
      Pos from = 0, limit = -1;
      if (row < static_cast<int>(w->shown.size())) {
        const Window::ShownRow& r = w->shown[static_cast<std::size_t>(row)];
        line = r.line;
        from = r.start;
        if (!r.last) limit = r.end - 1;  // 次の見える行の頭へは行かない
      }
      Pos pos;
      if (e.lineIndex == -1 || line >= b->text.lineCount()) {
        pos = b->size();
      } else {
        pos = std::min<Pos>(b->text.lineStart(line) + from + e.grapheme, b->text.lineEnd(line));
        if (limit >= 0) pos = std::min<Pos>(pos, b->text.lineStart(line) + limit);
      }
      ev.context.set(L"position", Value::integer(cell ? cell->position : pos));
      if (cell)
        addTerminalContext(e.kind == Kind::Up ? L"release" : e.kind == Kind::Drag ? L"drag" : L"press");
    }
  }
  const Value* posValue = ev.context.get(L"position");
  const Pos pos = posValue && posValue->isInt() ? static_cast<Pos>(posValue->i) : -1;

  if (e.kind == Kind::Down || e.kind == Kind::DoubleClick) {
    // 2 回押しの直後（2 回押しの時間の内・同じ窓・同じ位置）の次の 1 回は 3 回目
    int clicks = e.kind == Kind::DoubleClick ? 2 : 1;
    const auto now = std::chrono::steady_clock::now();
    if (clicks == 1 && track.haveDouble && track.lastDoubleWindow == ev.window && track.lastDoublePos == pos && pos >= 0 &&
        now - track.lastDouble <= std::chrono::milliseconds(GetDoubleClickTime()))
      clicks = 3;
    track.haveDouble = clicks == 2;
    if (clicks == 2) {
      track.lastDouble = now;
      track.lastDoubleWindow = ev.window;
      track.lastDoublePos = pos;
    }
    track.start = pos >= 0 ? std::optional<Pos>(pos) : std::nullopt;
    track.window = ev.window;
    track.clicks = clicks;
    track.dragged = false;
    ev.press = true;
    ev.name = named(clicks == 1 ? L"<down-mouse-" + n + L">" : clicks == 2 ? L"<double-down-mouse-" + n + L">" : L"<triple-down-mouse-" + n + L">");
    ev.context.set(L"click-count", Value::integer(clicks));
    return ev;
  }
  // 押した後の動き・離した: 押した位置（start）を持ち物にする。押した場所が窓の本文でなかった（モードライン・窓の外など。start が
  // 無い）ドラッグ・離しは事象にならない（捨てる。ad1-commands §8.1・keys.md §1.3）。mouse-set-region は start が必須で、誤りと
  // ビープを出してしまうため。離しでは押し始めからの覚えを片付ける
  if (!(track.start && track.window == ev.window)) {
    if (e.kind != Kind::Drag) {
      track.start.reset();
      track.dragged = false;
      track.clicks = 0;
    }
    return std::nullopt;
  }
  ev.context.set(L"start", Value::integer(*track.start));
  if (e.kind == Kind::Drag) {
    track.dragged = true;
    ev.name = named(L"<drag-motion-mouse-" + n + L">");
    return ev;
  }
  // 離した: 動いてから離したか・2・3 回押しの後か・ただのクリックか
  const bool dragged = track.dragged;
  const int clicks = track.clicks;
  // 動かずに離したときは、押した位置が位置（手の揺れで別の字にならない。Emacs の click は始まりと終わりが同じ位置）
  if (!dragged && track.start && track.window == ev.window) ev.context.set(L"position", Value::integer(*track.start));
  track.start.reset();
  track.dragged = false;
  track.clicks = 0;
  ev.name = named(dragged ? L"<drag-mouse-" + n + L">" : clicks == 2 ? L"<double-mouse-" + n + L">" : clicks == 3 ? L"<triple-mouse-" + n + L">" : L"<mouse-" + n + L">");
  return ev;
}

// 位置つきの事象を、キーと同じ引き順（keys.md §4.2）で引いて、コマンドを名前で呼ぶ（ad1-commands §8.1）。キー名の比較で操作はしない。
bool Editor::inMouseRelease() const { return impl_->mouseRelease; }

void Editor::handleEvent(const PositionedEvent& ev) {
  dirty = true;
  const std::wstring name = key::normalize(ev.name);
  impl_->mouseRelease = key::isMouseReleaseEvent(name);
  struct ClearRelease {
    bool& f;
    ~ClearRelease() { f = false; }
  } clearRelease{impl_->mouseRelease};
  // キー状態（isearch など）は、押す系の事象に割り当てが無ければ終えて、その事象を普通に処理する（§5.1。isearch-allow-prefix の対象は前置引数だけ）
  if (auto state = topKeyState(); state && ev.press && !impl_->dispatcher.pending()) {
    bool bound = false;
    if (const Keymap* m = keymaps_.find(state->keymapName())) {
      const Keymap::WhenFn* when = keymaps_.keyWhen ? &keymaps_.keyWhen : nullptr;
      bound = m->lookup({name}, when).kind != Keymap::Kind::None;
    }
    if (!bound) {
      state->exitAndProcess(*this);
      popKeyState(state.get());
    }
  }
  // 引く窓のバッファのモード（選んでいない窓・端末の窓へのホイールでも、その窓のバッファのキーマップを引く）
  BufferId id = current().id;
  if (ev.window.v)
    if (Window* w = window(ev.window)) id = w->buffer;
  // 事象の持ち物を、コマンドの引数の名前に合うものだけ解決済みの引数にして名前で呼ぶ（AD-2）
  auto invoke = [&](const std::wstring& command) {
    Value args = Value::obj();
    if (const Command* c = commands_.find(command))
      for (const Param& p : c->params)
        if (const Value* v = ev.context.get(p.name)) args.set(p.name, *v);
    try {
      call(command, args);
    } catch (const NemError& err) {
      message(err.message);
      beep();
    }
  };
  // char モードの端末の窓（持ち物に端末の格子の座標 event・col・row がある）: キーと同じ未割り当ての規則。キーマップ（terminal-char）に
  // 割り当て（・下位へ譲る Pass の印）が無い事象は、端末のアプリへ送るコマンド（terminal-mouse）を呼ぶ（修飾は持ち物 modifiers で渡る）
  if (ev.context.get(L"event") && ev.window.v) {
    if (Window* w = window(ev.window))
      if (Buffer* tb = buffer(w->buffer); tb && tb->cells)
        if (const auto in = tb->cells->charInput(); in && !in->mouseCommand.empty()) {
          const Keymap* m = keymaps_.find(in->keymap);
          const Keymap::WhenFn* when = keymaps_.keyWhen ? &keymaps_.keyWhen : nullptr;
          if (m && m->lookup({name}, when).kind == Keymap::Kind::None) {
            invoke(in->mouseCommand);
            return;
          }
        }
  }
  KeymapStack stack = modes_.keymapStack(id, false);
  stack.global = &keymaps_.global;
  std::vector<std::wstring> keys;
  if (!ev.area.empty()) keys.push_back(L"<" + ev.area + L">");
  keys.push_back(name);
  const Keymap::Lookup hit = resolveKey(stack, keys);
  if (hit.kind != Keymap::Kind::Command) return;  // 割り当ての無い事象（離した・修飾つきのクリックなど）は黙って捨てる
  invoke(hit.command);
}

}  // namespace nem::core
