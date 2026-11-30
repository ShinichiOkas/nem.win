// 中核の状態 → 描画の写し（Snapshot.h・mac-behavior.md §4 の形）と、マウス（窓・見える行・書記素 → ポイント）。
#include <windows.h>

#include <algorithm>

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
  if (w.top == 0 && total <= rows) where = L"All";
  else if (w.top == 0) where = L"Top";
  else if (w.top + rows >= total) where = L"Bot";
  else where = percent(w.top * 100 / std::max<LineNo>(1, total - rows));
  const LineNo line = b.text.lineOf(point);
  s += where + L"  L" + std::to_wstring(line + 1) + L"  C" + std::to_wstring(point - b.text.lineStart(line));
  s += L"    (" + (b.cells ? b.cells->modeName() : ed.modes().modeLineName(b.id)) + L")";
  return s;
}

std::vector<std::uint32_t> graphemeOffsets(const Buffer& b, LineNo line) {
  const Pos ls = b.text.lineStart(line), le = b.text.lineEnd(line);
  const U16 u0 = b.text.toU16(ls);
  std::vector<std::uint32_t> r;
  r.reserve(static_cast<std::size_t>(le - ls + 1));
  for (Pos p = ls; p <= le; ++p) r.push_back(static_cast<std::uint32_t>(b.text.toU16(p) - u0));
  return r;
}

bool sameLine(const view::Line& a, const view::Line& b) {
  if (a.number != b.number || a.text != b.text || a.faces.size() != b.faces.size() || a.overlays.size() != b.overlays.size()) return false;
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
      if (w.followCursor && (pline < w.top || pline >= w.top + rows)) w.top = std::max<LineNo>(0, pline - rows / 2);
      w.top = std::clamp<LineNo>(w.top, 0, std::max<LineNo>(0, total - 1));
      w.followCursor = true;

      view::WindowView wv;
      wv.id = w.id;
      wv.buffer = b->id;
      wv.rect = w.rect;
      {
        const Value tw = options_.value(L"tab-width", b->id);
        if (tw.isInt() && tw.i > 0 && tw.i <= 64) wv.tabWidth = static_cast<int>(tw.i);
      }
      // ミニバッファを開いている今のフレームでは、打つ所はミニバッファ（偽にすると UI はミニバッファに塗りのカーソルと IME の未確定を出す）
      wv.selected = selected && !(fv.current && minibufferSelected());
      wv.modeLineSelected = selected && fv.current;
      // 窓の題は選んでいる窓のバッファ名（nem.mac の updateTitle）。保存していないファイルは mac の閉じるボタンの点の代わりに ●
      if (selected) fv.title = (b->modified() && b->file.path ? L"● " : L"") + b->name;

      if (!cells) {  // 行番号の欄の桁（W-32）: いちばん大きい行の番号の桁
        const Value ln = options_.value(L"display-line-numbers", b->id);
        if (ln.isBool() && ln.b) wv.lineNumberDigits = static_cast<int>(std::to_wstring(std::max<LineNo>(1, total)).size());
      }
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
      std::map<LineNo, view::LinePtr> next;
      for (LineNo i = 0; i < count; ++i) {
        const LineNo n = w.top + i;
        auto line = std::make_shared<view::Line>();
        line->number = n;
        line->text = b->text.lineText(n);
        const Pos ls = b->text.lineStart(n), le = b->text.lineEnd(n);
        for (const HighlightSpan& h : spans[static_cast<std::size_t>(i)]) {
          view::FaceSpan sp;
          sp.start = std::clamp<Pos>(h.start, 0, le - ls);
          sp.end = std::clamp<Pos>(h.end, 0, le - ls);
          sp.face = faceId(h.face);
          if (sp.end > sp.start) line->faces.push_back(sp);
        }
        if (selected && b->markActive) {
          if (auto r = b->region()) addOverlay(*line, view::Overlay::Kind::Region, r->first, r->second, ls, le);
        }
        if (selected && b->isearchMatch) addOverlay(*line, view::Overlay::Kind::IsearchMatch, b->isearchMatch->first, b->isearchMatch->second, ls, le);
        // Markdown の表はそろえて描く。ポイントのある行と重ねのある行は元の文字のまま（W-31）
        if (!cells && n != pline && line->overlays.empty()) line->table = markdownTableRow(*this, *b, n);
        view::LinePtr result;
        auto old = cache.find(n);
        if (old != cache.end() && sameLine(*old->second, *line)) {
          result = old->second;
        } else {
          line->graphemeU16 = graphemeOffsets(*b, n);
          result = std::move(line);
        }
        next[n] = result;
        wv.lines.push_back(std::move(result));
      }
      cache = std::move(next);
      wv.cursor.lineIndex = static_cast<int>(pline - w.top);
      wv.cursor.grapheme = point - b->text.lineStart(pline);
      if (pline < w.top || pline >= w.top + rows) wv.cursor.style = view::Cursor::Style::Hidden;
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
  const LineNo line = w->top + std::max(0, e.lineIndex);
  Pos pos;
  if (e.lineIndex == -1 || line >= b->text.lineCount()) pos = b->size();
  else pos = std::min<Pos>(b->text.lineStart(line) + e.grapheme, b->text.lineEnd(line));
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
