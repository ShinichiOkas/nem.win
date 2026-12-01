// 画面の表示行・横スクロール・行番号とそのコマンド（display.md §2〜§5。nem.mac の Display.swift と同じ）。
#include "Display.h"

#include <algorithm>

#include "Tables.h"

namespace nem::core {

std::vector<std::uint32_t> graphemeOffsets(const Buffer& b, LineNo line) {
  std::vector<std::uint32_t> r;
  b.text.lineOffsets(line, r);
  return r;
}

namespace {

// とても長い行の置き方の覚え（バッファに付ける）。1 打の中で何度も ScreenLines を作る（移動・先頭・写し）ので、
// 本文・幅・タブが同じ間は置き直さない
struct LongLines {
  struct Entry {
    Version version = 0;
    LineNo line = -1;
    int tab = 0, wrap = 0;
    std::shared_ptr<ScreenLines::Placed> placed;  // 覚えた後は書き換えない（ほかに持ち手が無くなった前の版は使い回す）
  };
  static constexpr std::size_t kMax = 4;
  std::vector<Entry> entries;  // 新しく使った順
};

}  // namespace

bool bufferBool(Editor& ed, const Buffer& b, const std::wstring& name) {
  const Value v = ed.options().value(name, b.id);
  return v.isBool() && v.b;
}

int lineNumberColumns(Editor& ed, const Buffer& b) {
  if (b.cells || !bufferBool(ed, b, L"display-line-numbers")) return 0;
  const int digits = static_cast<int>(std::to_wstring(std::max<LineNo>(1, b.text.lineCount())).size());
  return std::max(2, digits) + 2;
}

bool truncatesLines(Editor& ed, const Buffer& b) { return b.cells != nullptr || bufferBool(ed, b, L"truncate-lines"); }

ScreenLines::ScreenLines(Editor& ed, const Window& w, Buffer& b, bool noWrap) : ed_(ed), b_(b), noWrap_(noWrap) {
  terminal_ = b.cells != nullptr;
  numbers_ = lineNumberColumns(ed, b);
  columns_ = std::max(2, w.rect.cols - (w.partialWidth ? 1 : 0) - numbers_);
  truncated_ = truncatesLines(ed, b);
  const Value tw = ed.options().value(L"tab-width", b.id);
  tab_ = tw.isInt() && tw.i > 0 && tw.i <= 64 ? static_cast<int>(tw.i) : 8;
}

const ScreenLines::Placed& ScreenLines::line(LineNo n) {
  const auto it = cache_.find(n);
  if (it != cache_.end()) return *it->second;
  auto made = std::make_shared<Placed>();
  Placed& p = *made;
  if (terminal_) {  // 端末の写しは、エミュレータの幅で折り返さずに置く（Shell の格子）。ここでは 1 行 = 1 表示行だけを持つ
    const Pos len = b_.text.lineEnd(n) - b_.text.lineStart(n);
    p.layout.widths.assign(static_cast<std::size_t>(len), 1);
    for (Pos i = 0; i <= len; ++i) p.layout.x.push_back(static_cast<int>(i));
    p.layout.rowStarts.push_back(0);
  } else {
    p.table = tableLine(ed_, b_, n);
    // 表の行は折り返さない（列がずれるので、横にずらして見せる）。右端の 1 桁は印と行末のカーソルに空ける
    const int wrap = truncated_ || noWrap_ || p.table ? 0 : std::max(1, columns_ - 1);
    const bool keep = !p.table && b_.text.lineEnd(n) - b_.text.lineStart(n) > kLongLine;
    if (keep) {
      std::vector<LongLines::Entry>& kept = b_.ensure<LongLines>(L"long-lines").entries;
      for (std::size_t i = 0; i < kept.size(); ++i) {
        const LongLines::Entry& e = kept[i];
        if (e.version == b_.text.version() && e.line == n && e.tab == tab_ && e.wrap == wrap) {
          std::rotate(kept.begin(), kept.begin() + static_cast<std::ptrdiff_t>(i), kept.begin() + static_cast<std::ptrdiff_t>(i) + 1);
          return *cache_.emplace(n, kept.front().placed).first->second;
        }
      }
    }
    if (keep) {
      // 前の版の同じ行の置き場があれば、その確保を使う
      for (LongLines::Entry& e : b_.ensure<LongLines>(L"long-lines").entries) {
        if (e.line != n || e.version == b_.text.version() || !e.placed || e.placed.use_count() != 1) continue;
        std::swap(p.offsets, e.placed->offsets);
        std::swap(p.layout, e.placed->layout);
        e.placed.reset();
        break;
      }
    }
    b_.text.lineOffsets(n, p.offsets);
    layoutLine(p.layout, b_.text.lineView(n), p.offsets, tab_, wrap, p.table.get());
    if (keep) {
      std::vector<LongLines::Entry>& kept = b_.ensure<LongLines>(L"long-lines").entries;
      // 前の版の置き方は使わないので捨てる（大きい行は 1 つで数十 MB）
      std::erase_if(kept, [&](const LongLines::Entry& e) { return e.version != b_.text.version(); });
      if (kept.size() >= LongLines::kMax) kept.pop_back();
      kept.insert(kept.begin(), {b_.text.version(), n, tab_, wrap, made});
    }
  }
  return *cache_.emplace(n, std::move(made)).first->second;
}

VisualRow ScreenLines::rowOf(Pos point) {
  const LineNo n = b_.text.lineOf(point);
  return {n, line(n).layout.rowOf(point - b_.text.lineStart(n))};
}

Pos ScreenLines::start(VisualRow r) { return b_.text.lineStart(r.line) + line(r.line).layout.rowBegin(r.sub); }

VisualRow ScreenLines::moved(VisualRow from, long long delta) {
  const LineNo total = b_.text.lineCount();
  for (; delta > 0; --delta) {
    if (from.sub + 1 < line(from.line).layout.rowCount()) {
      ++from.sub;
    } else if (from.line + 1 < total) {
      ++from.line;
      from.sub = 0;
    } else {
      break;
    }
  }
  for (; delta < 0; ++delta) {
    if (from.sub > 0) {
      --from.sub;
    } else if (from.line > 0) {
      --from.line;
      from.sub = line(from.line).layout.rowCount() - 1;
    } else {
      break;
    }
  }
  return from;
}

// 窓の先頭は本文の位置の目印で持ち、その位置のある表示行を先頭にする（nem.mac の startRow・setStart）。
// 幅が変わっても、先頭より上を書き換えても、同じ本文が先頭に残る。端末の格子は行の番号（w.top）のまま。
VisualRow ScreenLines::top(const Window& w) {
  if (!terminal_ && w.start.v != 0 && w.buffer == b_.id) return rowOf(b_.text.markerPos(w.start));
  return {std::clamp<LineNo>(w.top, 0, std::max<LineNo>(0, b_.text.lineCount() - 1)), 0};
}

void ScreenLines::setTop(Window& w, VisualRow r) {
  if (w.buffer != b_.id) return;  // 目印は窓のバッファの本文のもの
  w.top = r.line;
  if (terminal_) return;
  const Pos p = start(r);
  if (w.start.v != 0) b_.text.setMarker(w.start, p);
  else w.start = b_.text.addMarker(p);
}

bool ScreenLines::scrollsHorizontally(LineNo n, LineNo pointLine) {
  if (terminal_) return false;
  if (truncated_) return true;
  const std::shared_ptr<const TableLine> t = line(pointLine).table;
  return t && n >= t->first && n <= t->last;
}

Pos scrollRows(Editor& ed, Window& w, Buffer& b, Pos point, long long delta) {
  ScreenLines lines(ed, w, b);
  const VisualRow top = lines.moved(lines.top(w), delta);
  lines.setTop(w, top);
  const VisualRow at = lines.rowOf(point);
  const VisualRow bottom = lines.moved(top, w.bodyRows() - 1);
  if (at < top) return lines.start(top);
  if (bottom < at) return lines.start(bottom);
  return point;
}

bool scrollColumns(Editor& ed, Window& w, Buffer& b, Pos point, long long delta) {
  ScreenLines lines(ed, w, b);
  const LineNo pline = b.text.lineOf(point);
  if (!lines.scrollsHorizontally(pline, pline)) return false;
  long long widest = 0;  // 見えている行の右端より先へは行かない
  VisualRow at = lines.top(w);
  for (int i = 0; i < w.bodyRows(); ++i) {
    if (lines.scrollsHorizontally(at.line, pline)) widest = std::max<long long>(widest, lines.line(at.line).layout.endColumn());
    const VisualRow next = lines.moved(at, 1);
    if (next == at) break;
    at = next;
  }
  const long long h = w.hscroll;
  w.hscroll = static_cast<int>(std::max<long long>(0, std::min(h + delta, std::max(h, widest - 1))));
  // ずらした後は、ポイントが動くか中身が変わるまで自動の寄せをしない
  w.manualHScroll = true;
  w.manualPoint = point;
  w.manualVersion = b.text.version();
  return true;
}

void registerDisplayCommands(Editor& ed) {
  Editor* e = &ed;
  // 行番号は fundamental-mode の層の基本の機能。このバッファだけを切り替える（全部のバッファは設定項目）
  {
    MinorModeDecl d;
    d.name = L"display-line-numbers-mode";
    d.lighter = L"";
    d.doc = L"左の欄に行番号を出す・消す（このバッファ。全部のバッファは設定項目 display-line-numbers）";
    d.isEnabled = [e](BufferId id) {
      const Value v = e->options().value(L"display-line-numbers", id);
      return v.isBool() && v.b;
    };
    d.toggled = [e](BufferId id, bool on) -> std::optional<std::wstring> {
      e->options().setOption(L"display-line-numbers", Value::boolean(on), true, id);
      return std::nullopt;
    };
    ed.modes().defineMinorMode(std::move(d));
  }

  ed.implement(L"toggle-truncate-lines", [e](const CallContext&) -> Value {
    Buffer& b = e->working();
    const bool on = !bufferBool(*e, b, L"truncate-lines");
    e->options().setOption(L"truncate-lines", Value::boolean(on), true, b.id);
    e->message(on ? L"Truncate long lines enabled" : L"Truncate long lines disabled");
    return Value::boolean(on);
  });

  auto sideways = [e](const CallContext& c, int sign) -> Value {
    Window& w = e->selectedWindow();
    Buffer& b = *e->buffer(w.buffer);
    const long long columns = c.has(L"columns") ? c.integer(L"columns") : std::max(1, ScreenLines(*e, w, b).columns() - 2);
    if (!scrollColumns(*e, w, b, b.point(), sign * columns)) e->message(L"折り返しの表示です（C-x x t で横スクロールの表示にする）");
    return Value::null();
  };
  ed.implement(L"scroll-left", [sideways](const CallContext& c) { return sideways(c, 1); });
  ed.implement(L"scroll-right", [sideways](const CallContext& c) { return sideways(c, -1); });
  for (const wchar_t* name : {L"scroll-left", L"scroll-right"}) {  // 前置引数は columns
    if (Command* c = ed.commands().findMutable(name)) {
      c->collect = [](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
        if (prefix) args.set(L"columns", Value::integer(*prefix));
        proceed(std::move(args));
      };
    }
  }
}

}  // namespace nem::core
