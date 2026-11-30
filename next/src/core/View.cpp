// 中核の状態 → 描画の写し（Snapshot.h・mac-behavior.md §4 の形）と、マウス（窓・見える行・書記素 → ポイント）。
#include <windows.h>

#include <algorithm>

#include "Display.h"
#include "EditorImpl.h"
#include "../features/preview/MarkdownTable.h"

namespace nem::core {

namespace {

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
  if (w.wrapColumns > 0 && !w.shown.empty()) {  // 折り返し中は見える行で決める（W-32）
    atTop = w.shown.front().line == 0 && w.shown.front().start == 0;
    atBottom = w.shown.back().line + 1 >= total && w.shown.back().last;
  }
  if (atTop && atBottom) where = L"All";
  else if (atTop) where = L"Top";
  else if (atBottom) where = L"Bot";
  else where = percent(w.top * 100 / std::max<LineNo>(1, total - rows));
  const LineNo line = b.text.lineOf(point);
  s += where + L"  L" + std::to_wstring(line + 1) + L"  C" + std::to_wstring(point - b.text.lineStart(line));
  s += L"    (" + (b.cells ? b.cells->modeName() : ed.modes().modeLineName(b.id)) + L")";
  return s;
}

bool sameLine(const view::Line& a, const view::Line& b) {
  if (a.number != b.number || a.offset != b.offset || a.wrapped != b.wrapped || a.text != b.text || a.faces.size() != b.faces.size() || a.overlays.size() != b.overlays.size()) return false;
  if (!a.table != !b.table || (a.table && (a.table->block != b.table->block || a.table->row != b.table->row))) return false;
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
  s->dark = dark_;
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
  s->input.wantsASCIIInput = (!impl_->readers.empty() && impl_->readers.back()->wantsASCII) || (minibufferSelected() && impl_->mb->asciiOnly);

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
      // 長い行の見せ方（W-32）: 折り返す窓は、本文の桁数を決めて見える行で数える
      {
        const Value tw = options_.value(L"tab-width", b->id);
        w.tabWidth = tw.isInt() && tw.i > 0 && tw.i <= 64 ? static_cast<int>(tw.i) : 8;
      }
      int digits = 0;  // 行番号の欄の桁: いちばん大きい行の番号の桁
      if (!cells) {
        const Value ln = options_.value(L"display-line-numbers", b->id);
        if (ln.isBool() && ln.b) digits = static_cast<int>(std::to_wstring(std::max<LineNo>(1, total)).size());
      }
      const Value truncate = options_.value(L"truncate-lines", b->id);
      w.wideColumns = f.wideColumns;
      // 右の 2 個分は折り返しの印とカーソルの余り
      w.wrapColumns = (!cells && truncate.isBool() && !truncate.b) ? std::max(4, w.rect.cols - 2 - (digits ? digits + 1 : 0)) : 0;
      std::vector<Pos> plineStarts{0};
      VisualRow topRow{};
      if (w.wrapColumns > 0) {
        plineStarts = wrapStarts(*b, pline, w);
        const VisualRow at{pline, subOfColumn(plineStarts, point - b->text.lineStart(pline))};
        w.top = std::clamp<LineNo>(w.top, 0, std::max<LineNo>(0, total - 1));
        topRow = moveRows(*b, windowTopRow(w), 0, w);
        bool visible = !(at < topRow) && at.line - topRow.line < rows;
        if (visible) visible = !(moveRows(*b, topRow, rows - 1, w) < at);
        if (w.followCursor && !visible) topRow = moveRows(*b, at, -(rows / 2), w);
        setWindowTopRow(w, topRow);
        w.hscroll = 0;
      } else {
        if (w.followCursor && (pline < w.top || pline >= w.top + rows)) w.top = std::max<LineNo>(0, pline - rows / 2);
        w.top = std::clamp<LineNo>(w.top, 0, std::max<LineNo>(0, total - 1));
        if (w.hscroll > 0 && w.hscrollPoint != point) w.hscroll = 0;  // ポイントが動けば、カーソルを追う見せ方に戻る
        topRow = {w.top, 0};
      }
      w.followCursor = true;

      view::WindowView wv;
      wv.id = w.id;
      wv.buffer = b->id;
      wv.rect = w.rect;
      wv.tabWidth = w.tabWidth;
      wv.wrapColumns = w.wrapColumns;
      wv.hscroll = w.hscroll;
      wv.lineNumberDigits = digits;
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
        highlighter_->spans(*this, *b, w.top, count, spans);
      }
      auto& cache = impl_->lineCache[w.id.v];
      std::map<std::pair<LineNo, int>, view::LinePtr> next;
      w.shown.clear();
      int cursorRow = -1;
      Pos cursorColumn = point - b->text.lineStart(pline);
      for (LineNo i = 0; i < count && static_cast<LineNo>(wv.lines.size()) < rows; ++i) {
        const LineNo n = w.top + i;
        const std::wstring full = b->text.lineText(n);
        const Pos ls = b->text.lineStart(n), le = b->text.lineEnd(n);
        // Markdown の表はそろえて描く。ポイントのある行・重ねのある行・折り返している窓では元の文字のまま（W-31）
        std::shared_ptr<const view::TableRow> table;
        if (!cells && n != pline && w.wrapColumns == 0) {
          bool overlaid = false;
          if (selected && b->markActive) {
            if (auto r = b->region()) overlaid = r->first < r->second && r->second > ls && r->first <= le;
          }
          if (selected && b->isearchMatch) overlaid = overlaid || (b->isearchMatch->second > ls && b->isearchMatch->first <= le);
          if (!overlaid) table = markdownTableRow(*this, *b, n);
        }
        std::vector<Pos> starts{0};
        std::vector<std::uint32_t> offsets;
        if (w.wrapColumns > 0 && !table) {
          offsets = graphemeOffsets(*b, n);
          starts = wrapStarts(full, offsets, w.wrapColumns, w.tabWidth, w.wideColumns);
        }
        const int parts = static_cast<int>(starts.size());
        for (int k = i == 0 ? std::min(topRow.sub, parts - 1) : 0; k < parts && static_cast<LineNo>(wv.lines.size()) < rows; ++k) {
          const bool last = k + 1 == parts;
          const Pos from = starts[static_cast<std::size_t>(k)];
          const Pos to = last ? le - ls : starts[static_cast<std::size_t>(k) + 1];
          auto line = std::make_shared<view::Line>();
          line->number = n;
          line->offset = from;
          line->wrapped = !last;
          line->text = parts == 1 ? full
                                  : full.substr(offsets[static_cast<std::size_t>(from)],
                                                offsets[static_cast<std::size_t>(to)] - offsets[static_cast<std::size_t>(from)]);
          line->table = table;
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
          if (n == pline && cursorColumn >= from && (last || cursorColumn < to)) {
            cursorRow = static_cast<int>(wv.lines.size());
          }
          view::LinePtr result;
          const std::pair<LineNo, int> key{n, k};
          auto old = cache.find(key);
          if (old != cache.end() && sameLine(*old->second, *line)) {
            result = old->second;
          } else {
            if (parts == 1) {
              line->graphemeU16 = graphemeOffsets(*b, n);
            } else {
              for (Pos g = from; g <= to; ++g)
                line->graphemeU16.push_back(offsets[static_cast<std::size_t>(g)] - offsets[static_cast<std::size_t>(from)]);
            }
            result = std::move(line);
          }
          next[key] = result;
          w.shown.push_back({n, from, to, last});
          wv.lines.push_back(std::move(result));
        }
      }
      cache = std::move(next);
      wv.cursor.lineIndex = cursorRow;
      wv.cursor.grapheme = cursorRow >= 0 ? cursorColumn - w.shown[static_cast<std::size_t>(cursorRow)].start : cursorColumn;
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
      if (!impl_->readers.empty()) {
        const std::wstring p = impl_->readers.back()->prompt();
        if (!p.empty()) fv.echo = p + (echo_.empty() ? L"" : L" " + echo_);
      }
    }
    s->frames.push_back(std::move(fv));
  }
  s->faces = faces_;
  return s;
}

void Editor::handleMouse(const input::MouseEvent& e) {
  if (e.lineIndex == -3) {  // ミニバッファの入力を押した: ポイントを置く（W-30。nem.mac には無い）
    const bool press = e.kind == input::MouseEvent::Kind::Down || e.kind == input::MouseEvent::Kind::DoubleClick;
    if (press && e.button == 0 && minibufferActive()) {
      selectMinibuffer();
      if (Buffer* m = buffer(BufferId{impl_->minibufferId})) {
        m->setPoint(e.grapheme);
        m->markActive = false;
        dirty = true;
      }
    }
    return;
  }
  Window* w = window(e.window);
  if (!w) return;
  Buffer* b = buffer(w->buffer);
  if (!b) return;
  if (auto cells = b->cells; cells && !minibufferActive() && cells->mouse(*this, *w, e)) {
    dirty = true;
    return;
  }
  if (e.kind == input::MouseEvent::Kind::Wheel) {
    // 上へ回すと前の行
    const LineNo delta = e.wheelDelta > 0 ? -3 : 3;
    const LineNo total = b->text.lineCount();
    if (w->wrapColumns > 0) {  // 折り返している窓は見える行で送る（W-32）
      const Pos p = windowPoint(*w);
      const Pos to = scrollWrapped(*b, *w, p, delta);
      if (to != p) setWindowPoint(*w, to);
      dirty = true;
      return;
    }
    if (e.modifiers.find(L"S-") != std::wstring::npos) {  // Shift+ホイール・横ホイール: 横に送る（W-32）
      long long longest = 0;
      for (const auto& r : w->shown)
        if (r.line < total) {
          longest = std::max(longest, displayColumns(b->text.lineText(r.line), w->tabWidth));
          if (const auto t = markdownTableRow(*this, *b, r.line)) {  // そろえた表は元の行より広いことがある
            long long columns = t->block->leadingBar ? 1 : 0;
            for (const int cells1 : t->block->widths) columns += cells1 + 3;
            longest = std::max(longest, columns);
          }
        }
      const long long limit = std::max<long long>(0, longest - 8);
      w->hscroll = static_cast<int>(std::clamp<long long>(w->hscroll + (e.wheelDelta > 0 ? -8 : 8), 0, limit));
      const bool selected = w->id == selectedWindow().id;
      w->hscrollPoint = selected ? b->point() : b->text.markerPos(w->point);
      dirty = true;
      return;
    }
    w->top = std::clamp<LineNo>(w->top + delta, 0, std::max<LineNo>(0, total - 1));
    // ポイントは見える範囲に寄せる
    const Pos p = windowPoint(*w);
    const LineNo l = b->text.lineOf(p);
    const LineNo rows = w->bodyRows();
    if (l < w->top) setWindowPoint(*w, b->text.lineStart(w->top));
    else if (l >= w->top + rows) setWindowPoint(*w, b->text.lineStart(w->top + rows - 1));
    dirty = true;
    return;
  }
  using Kind = input::MouseEvent::Kind;
  // ドラッグの起点（nem.mac の dragAnchor）。押した位置を覚え、マークはドラッグが始まってから置く。
  struct DragAnchor { std::optional<Pos> pos; };
  if (e.kind == Kind::Up) {
    b->ensure<DragAnchor>(L"mouse-drag").pos.reset();
    return;
  }
  if (minibufferActive()) {  // 開いている間に押した窓は選べる（concepts.md §7）
    if (e.kind == Kind::Down || e.kind == Kind::DoubleClick) leaveMinibuffer(w->id);
    else if (minibufferSelected()) return;
  }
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
  if (e.kind == Kind::Down || e.kind == Kind::DoubleClick) {
    selectWindow(w->id);
    if (e.lineIndex == -2 || e.button != 0) {  // モードライン・左でないボタンは窓を選ぶだけ
      dirty = true;
      return;
    }
    b->markActive = false;
    b->setPoint(pos);
    b->ensure<DragAnchor>(L"mouse-drag").pos = pos;
    if (e.kind == Kind::DoubleClick) {  // 2 回押しで語を選ぶ（字・数字・_）
      auto isWord = [&](Pos p) {
        const std::wstring g = b->substring(p, p + 1);
        return !g.empty() && (g[0] == L'_' || IsCharAlphaNumericW(g[0]) || (g[0] >= 0xD800 && g[0] <= 0xDBFF));
      };
      Pos from = pos, to = pos;
      while (from > 0 && isWord(from - 1)) --from;
      while (to < b->size() && isWord(to)) ++to;
      if (from < to) {
        b->setMark(from);
        b->markActive = true;
        b->setPoint(to);
      }
    }
    message(L"");
  } else if (e.kind == Kind::Drag && e.lineIndex != -2 && w->id == selectedWindow().id) {
    const std::optional<Pos> anchor = b->ensure<DragAnchor>(L"mouse-drag").pos;
    if (!anchor || *anchor == pos) return;
    if (!b->markActive) {
      b->setMark(*anchor);
      b->markActive = true;
    }
    b->setPoint(pos);
  }
  dirty = true;
}

}  // namespace nem::core
