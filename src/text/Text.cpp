// 本文（行の木・目印・差分の取り消し・差分の購読）。守る仕様: concepts §2.6・§3・§6。
#include "nem/Text.h"

#include <algorithm>

#include "LineTree.h"

namespace nem::text {

using detail::Found;
using detail::Line;
using detail::LineTree;

namespace {

// s を "\n" の後ろで行に分ける。keepTail なら末尾の改行の無い部分（空でも）を最後の行として足す。
std::vector<Line> splitLines(std::wstring_view s, bool keepTail) {
  std::vector<Line> out;
  std::size_t from = 0;
  for (;;) {
    const std::size_t nl = s.find(L'\n', from);
    if (nl == std::wstring_view::npos) break;
    out.emplace_back(std::wstring(s.substr(from, nl + 1 - from)));
    from = nl + 1;
  }
  if (keepTail) out.emplace_back(std::wstring(s.substr(from)));
  return out;
}

// 取り消しの記録 1 件。位置は UTF-16（書記素がまとまり直しても逆の操作が正確になる）。
struct UndoRecord {
  bool boundary = false;
  std::uint64_t serial = 0;  // 区切りでない記録の通し番号（Text::undoMark）
  U16 at = 0;
  std::wstring removed;
  std::wstring inserted;
};

struct Marker {
  Pos pos = 0;
  InsertionType type = InsertionType::Stay;
  bool alive = false;
};

constexpr std::size_t kMaxChanges = 8192;

}  // namespace

struct Text::Impl {
  LineTree tree;
  Version version = 0;
  std::vector<Change> changes;
  Version changeFloor = 0;  // これより古い版からの差分は持っていない
  std::vector<Marker> markers;
  std::vector<std::uint32_t> freeMarkers;
  std::vector<UndoRecord> undo;
  std::uint64_t nextSerial = 1;
  std::uint64_t baseMark = 0;  // 記録が空（または区切りだけ）のときの印。捨てるたびに新しくする
  bool recording = true;

  Pos size() const { return tree.sum().graphemes; }
  U16 sizeU16() const { return tree.sum().u16; }
  Pos clamp(Pos p) const { return std::clamp<Pos>(p, 0, size()); }

  U16 toU16(Pos p) const {
    p = clamp(p);
    const Found f = tree.byGrapheme(p);
    return f.startU16 + static_cast<U16>(f.line->u16At(p - f.start));
  }
  Pos fromU16(U16 u, Snap snap) const {
    u = std::clamp<U16>(u, 0, sizeU16());
    const Found f = tree.byU16(u);
    return f.start + f.line->graphemeAt(static_cast<std::size_t>(u - f.startU16), snap == Snap::Next);
  }

  std::wstring substringU16(U16 from, U16 to) const {
    std::wstring out;
    if (to <= from) return out;
    out.reserve(static_cast<std::size_t>(to - from));
    const Found f = tree.byU16(from);
    std::size_t off = static_cast<std::size_t>(from - f.startU16);
    std::size_t rest = static_cast<std::size_t>(to - from);
    // 必要な行の数は終わりの位置の行から分かる
    const LineNo last = tree.byU16(to).number;
    tree.forEach(f.number, last - f.number + 1, [&](const Line& l) {
      const std::size_t n = std::min(rest, l.s.size() - off);
      out.append(l.s, off, n);
      rest -= n;
      off = 0;
    });
    return out;
  }

  // UTF-16 の範囲 [from, to) を s に置き換える。目印を追従させ、差分を 1 件残す。取り消しの記録は呼び手。
  void replaceU16(U16 from, U16 to, std::wstring_view s) {
    const Found a = tree.byU16(from);
    const Found b = tree.byU16(to);
    const bool toLast = b.number == tree.sum().lines - 1;
    const Pos regionStart = a.start;
    const Pos regionEndOld = b.start + static_cast<Pos>(b.line->graphemes);
    const Pos sizeBefore = size();
    const U16 sizeBeforeU16 = sizeU16();

    const std::size_t off1 = static_cast<std::size_t>(from - a.startU16);
    const std::size_t off2 = static_cast<std::size_t>(to - b.startU16);
    const Pos startPos = a.start + a.line->graphemeAt(off1, false);
    const Pos endPos = b.start + b.line->graphemeAt(off2, true);

    // 影響する行の中の目印は UTF-16 の位置で覚えておく
    struct Held { std::size_t index; U16 u; };
    std::vector<Held> held;
    for (std::size_t i = 0; i < markers.size(); ++i) {
      const Marker& m = markers[i];
      if (!m.alive || m.pos < regionStart) continue;
      if (m.pos < regionEndOld || (toLast && m.pos == regionEndOld)) held.push_back({i, toU16(m.pos)});
    }

    std::wstring joined;
    joined.reserve(off1 + s.size() + (b.line->s.size() - off2));
    joined.append(a.line->s, 0, off1);
    joined.append(s);
    joined.append(b.line->s, off2, std::wstring::npos);
    std::vector<Line> lines;
    if (a.number == b.number && a.line->bounds.empty() && s.find(L'\n') == std::wstring_view::npos && detail::isSimple(s)) {
      // 1 単位 = 1 書記素の行に同じ性質の字を入れる・消すだけなら、結果も同じ性質の 1 行（とても長い行の全部を調べ直さない）
      Line one;
      one.graphemes = static_cast<std::uint32_t>(joined.size());
      one.s = std::move(joined);
      lines.push_back(std::move(one));
    } else {
      lines = splitLines(joined, toLast);
    }

    Change c;
    c.firstLine = a.number;
    c.linesRemoved = b.number - a.number + 1;
    c.linesInserted = static_cast<LineNo>(lines.size());
    tree.splice(a.number, c.linesRemoved, std::move(lines));

    const Pos delta = size() - sizeBefore;
    const U16 deltaU16 = sizeU16() - sizeBeforeU16;

    c.version = ++version;
    c.start = startPos;
    c.removed = endPos - startPos;
    c.inserted = c.removed + delta;
    if (c.inserted < 0) {  // 消した結果、前後の文字が 1 つの書記素にまとまった
      const Pos more = std::min<Pos>(-c.inserted, c.start);
      c.start -= more;
      c.removed += -c.inserted;
      c.inserted = 0;
    }
    changes.push_back(c);
    if (changes.size() > kMaxChanges) {
      const std::size_t drop = changes.size() / 2;
      changeFloor = changes[drop - 1].version;
      changes.erase(changes.begin(), changes.begin() + static_cast<std::ptrdiff_t>(drop));
    }

    // 後ろの行の目印は書記素の数の差だけずらす
    for (std::size_t i = 0; i < markers.size(); ++i) {
      Marker& m = markers[i];
      if (m.alive && !toLast && m.pos >= regionEndOld) m.pos += delta;
    }
    const U16 insertedLen = static_cast<U16>(s.size());
    for (const Held& h : held) {
      Marker& m = markers[h.index];
      U16 u = h.u;
      if (u < from) {
        // 変わらない
      } else if (u > to) {
        u += deltaU16;
      } else {  // 消した範囲の中は頭に寄る。ちょうど挿入の位置にある目印は種類による
        u = (m.type == InsertionType::Advance) ? from + insertedLen : from;
      }
      m.pos = fromU16(u, Snap::Next);
    }
  }

  void edit(U16 from, U16 to, std::wstring_view s) {
    if (from == to && s.empty()) return;
    if (recording) {
      UndoRecord r;
      r.at = from;
      r.removed = substringU16(from, to);
      r.inserted = std::wstring(s);
      r.serial = nextSerial++;
      replaceU16(from, to, s);
      undo.push_back(std::move(r));
    } else {
      undo.clear();  // 記録しない書き換えの後は、前の記録の位置が合わない
      baseMark = nextSerial++;
      replaceU16(from, to, s);
    }
  }
};

Text::Text() : impl_(std::make_unique<Impl>()) {}
Text::Text(std::wstring_view initial) : impl_(std::make_unique<Impl>()) { impl_->tree.reset(splitLines(initial, true)); }
Text::~Text() = default;
Text::Text(Text&&) noexcept = default;
Text& Text::operator=(Text&&) noexcept = default;

Pos Text::size() const { return impl_->size(); }
U16 Text::sizeU16() const { return impl_->sizeU16(); }
LineNo Text::lineCount() const { return impl_->tree.sum().lines; }
Version Text::version() const { return impl_->version; }

LineNo Text::lineOf(Pos p) const { return impl_->tree.byGrapheme(clamp(p)).number; }
Pos Text::lineStart(LineNo line) const { return impl_->tree.byLine(std::clamp<LineNo>(line, 0, lineCount() - 1)).start; }
Pos Text::lineEnd(LineNo line) const {
  const Found f = impl_->tree.byLine(std::clamp<LineNo>(line, 0, lineCount() - 1));
  return f.start + static_cast<Pos>(f.line->graphemes) - (f.line->endsWithNewline() ? 1 : 0);
}
Pos Text::column(Pos p) const {
  p = clamp(p);
  return p - impl_->tree.byGrapheme(p).start;
}
U16 Text::toU16(Pos p) const { return impl_->toU16(p); }
Pos Text::fromU16(U16 u, Snap snap) const { return impl_->fromU16(u, snap); }
Pos Text::clamp(Pos p) const { return impl_->clamp(p); }

std::wstring Text::lineText(LineNo line) const {
  const Found f = impl_->tree.byLine(std::clamp<LineNo>(line, 0, lineCount() - 1));
  return f.line->s.substr(0, f.line->bodyLength());
}

std::wstring_view Text::lineView(LineNo line) const {
  const Found f = impl_->tree.byLine(std::clamp<LineNo>(line, 0, lineCount() - 1));
  return std::wstring_view(f.line->s).substr(0, f.line->bodyLength());
}

void Text::lineOffsets(LineNo line, std::vector<std::uint32_t>& r) const {
  const Found f = impl_->tree.byLine(std::clamp<LineNo>(line, 0, lineCount() - 1));
  const std::size_t n = static_cast<std::size_t>(f.line->graphemes) - (f.line->endsWithNewline() ? 1 : 0);
  if (f.line->bounds.empty()) {
    r.resize(n + 1);
    for (std::size_t i = 0; i <= n; ++i) r[i] = static_cast<std::uint32_t>(i);
  } else {
    r.assign(f.line->bounds.begin(), f.line->bounds.begin() + static_cast<std::ptrdiff_t>(n + 1));
  }
}

std::wstring Text::substring(Pos start, Pos end) const {
  start = clamp(start);
  end = clamp(end);
  if (start > end) std::swap(start, end);
  return impl_->substringU16(impl_->toU16(start), impl_->toU16(end));
}

Chunk Text::chunkAt(U16 u) const {
  u = std::clamp<U16>(u, 0, sizeU16());
  Found f = impl_->tree.byU16(u);
  // 末尾の空の行に当たったら、その前の行を返す（本文が空でなければ長さのある塊を返す）
  if (f.line->s.empty() && f.number > 0) f = impl_->tree.byLine(f.number - 1);
  return {f.line->s.data(), f.line->s.size(), f.startU16};
}

void Text::lines(LineNo first, LineNo count, std::vector<std::wstring>& texts, std::vector<Pos>& starts) const {
  texts.clear();
  starts.clear();
  if (first < 0) {
    count += first;
    first = 0;
  }
  count = std::min(count, lineCount() - first);
  if (count <= 0) return;
  texts.reserve(static_cast<std::size_t>(count));
  starts.reserve(static_cast<std::size_t>(count));
  Pos at = impl_->tree.byLine(first).start;
  impl_->tree.forEach(first, count, [&](const Line& l) {
    texts.push_back(l.s.substr(0, l.bodyLength()));
    starts.push_back(at);
    at += static_cast<Pos>(l.graphemes);
  });
}

Status Text::insert(Pos at, std::wstring_view s) {
  const U16 u = impl_->toU16(at);
  impl_->edit(u, u, s);
  return Status::ok();
}
Status Text::erase(Pos start, Pos end) { return replace(start, end, {}); }
Status Text::replace(Pos start, Pos end, std::wstring_view s) {
  if (start > end) std::swap(start, end);
  impl_->edit(impl_->toU16(start), impl_->toU16(end), s);
  return Status::ok();
}

void Text::resetContent(std::wstring_view s) {
  impl_->tree.reset(splitLines(s, true));
  impl_->undo.clear();
  impl_->baseMark = impl_->nextSerial++;
  impl_->changes.clear();
  impl_->changeFloor = ++impl_->version;
  for (Marker& m : impl_->markers)
    if (m.alive) m.pos = impl_->clamp(m.pos);
}

// ---- 目印

MarkerId Text::addMarker(Pos p, InsertionType type) {
  std::uint32_t i;
  if (!impl_->freeMarkers.empty()) {
    i = impl_->freeMarkers.back();
    impl_->freeMarkers.pop_back();
  } else {
    i = static_cast<std::uint32_t>(impl_->markers.size());
    impl_->markers.emplace_back();
  }
  impl_->markers[i] = {clamp(p), type, true};
  return {i + 1};
}
void Text::removeMarker(MarkerId m) {
  if (m.v == 0 || m.v > impl_->markers.size() || !impl_->markers[m.v - 1].alive) return;
  impl_->markers[m.v - 1].alive = false;
  impl_->freeMarkers.push_back(m.v - 1);
}
Pos Text::markerPos(MarkerId m) const {
  if (m.v == 0 || m.v > impl_->markers.size()) return 0;
  return impl_->markers[m.v - 1].pos;
}
void Text::setMarker(MarkerId m, Pos p) {
  if (m.v == 0 || m.v > impl_->markers.size() || !impl_->markers[m.v - 1].alive) return;
  impl_->markers[m.v - 1].pos = clamp(p);
}

// ---- 取り消し

void Text::undoBoundary() {
  if (impl_->undo.empty() || impl_->undo.back().boundary) return;
  UndoRecord r;
  r.boundary = true;
  impl_->undo.push_back(std::move(r));
}
void Text::setUndoRecording(bool on) { impl_->recording = on; }
std::uint64_t Text::undoMark() const {
  for (auto it = impl_->undo.rbegin(); it != impl_->undo.rend(); ++it)
    if (!it->boundary) return it->serial;
  return impl_->baseMark;
}
bool Text::canUndo() const {
  for (const auto& r : impl_->undo)
    if (!r.boundary) return true;
  return false;
}

Result<Pos> Text::undoOnce() {
  auto& log = impl_->undo;
  while (!log.empty() && log.back().boundary) log.pop_back();
  if (log.empty()) return {Status::error(L"No further undo information"), 0};
  U16 point = 0;
  bool restoredText = false;
  U16 restoredLen = 0;
  while (!log.empty() && !log.back().boundary) {
    const UndoRecord r = std::move(log.back());
    log.pop_back();
    impl_->replaceU16(r.at, r.at + static_cast<U16>(r.inserted.size()), r.removed);
    point = r.at;
    restoredText = !r.removed.empty();
    restoredLen = static_cast<U16>(r.removed.size());
  }
  // 挿入を消したならその位置、削除を戻したなら戻した文字列の後ろ（concepts §6.2）
  return {Status::ok(), impl_->fromU16(restoredText ? point + restoredLen : point, Snap::Next)};
}

// ---- 差分の購読

std::span<const Change> Text::changesSince(Version since, bool& truncated) const {
  truncated = since < impl_->changeFloor;
  if (truncated) return {};
  const auto& v = impl_->changes;
  const auto it = std::upper_bound(v.begin(), v.end(), since, [](Version s, const Change& c) { return s < c.version; });
  return std::span<const Change>(v.data() + (it - v.begin()), static_cast<std::size_t>(v.end() - it));
}
}  // namespace nem::text
