// 中核の状態: バッファ・窓とフレーム・ファイル・エコー・キルリング・時計・コマンドの実行。
#include <windows.h>

#include <algorithm>
#include <cwctype>

#include "EditorImpl.h"
#include "nem/core/Persist.h"

namespace nem::core {

// ================================================================ Buffer

Buffer::Buffer(BufferId i, std::wstring n) : id(i), name(std::move(n)) { point_ = text.addMarker(0); }

std::optional<Pos> Buffer::mark() const {
  if (!mark_) return std::nullopt;
  return text.markerPos(*mark_);
}
void Buffer::setMark(Pos p) {
  p = text.clamp(p);
  if (mark_) text.setMarker(*mark_, p);
  else mark_ = text.addMarker(p);
}
void Buffer::pushMark(Pos p) {
  constexpr std::size_t kMarkRingMax = 16;
  if (mark_) {
    markRing_.insert(markRing_.begin(), text.addMarker(text.markerPos(*mark_)));
    while (markRing_.size() > kMarkRingMax) {
      text.removeMarker(markRing_.back());
      markRing_.pop_back();
    }
  }
  setMark(p);
}
bool Buffer::popMarkRing() {
  if (markRing_.empty()) return false;
  if (mark_) markRing_.push_back(text.addMarker(text.markerPos(*mark_)));
  const Pos to = text.markerPos(markRing_.front());
  text.removeMarker(markRing_.front());
  markRing_.erase(markRing_.begin());
  setMark(to);
  return true;
}
void Buffer::clearMark() {
  if (mark_) text.removeMarker(*mark_);
  mark_.reset();
  markActive = false;
}
std::optional<std::pair<Pos, Pos>> Buffer::region() const {
  auto m = mark();
  if (!m) return std::nullopt;
  Pos p = point();
  return std::make_pair(std::min(*m, p), std::max(*m, p));
}

void Buffer::checkWritable() const {
  if (readOnly()) throw NemError(L"Buffer is read-only: " + name);
}

static void check(const Status& s) {
  if (!s.isOk()) throw NemError(s.message);
}

void Buffer::insert(Pos at, std::wstring_view s) {
  checkWritable();
  if (s.empty()) return;
  if (prepareToModify && !modified_) prepareToModify(*this);
  check(text.insert(text.clamp(at), s));
  modified_ = true;
}
void Buffer::insertAtPoint(std::wstring_view s) {
  checkWritable();
  if (s.empty()) return;
  if (prepareToModify && !modified_) prepareToModify(*this);
  const Pos at = point();
  const Pos before = text.size();
  check(text.insert(at, s));
  text.setMarker(point_, at + (text.size() - before));
  modified_ = true;
}
void Buffer::erase(Pos start, Pos end) {
  checkWritable();
  start = text.clamp(start);
  end = text.clamp(end);
  if (start > end) std::swap(start, end);
  if (start == end) return;
  if (prepareToModify && !modified_) prepareToModify(*this);
  check(text.erase(start, end));
  modified_ = true;
}
void Buffer::replace(Pos start, Pos end, std::wstring_view s) {
  checkWritable();
  start = text.clamp(start);
  end = text.clamp(end);
  if (start > end) std::swap(start, end);
  if (prepareToModify && !modified_ && !(start == end && s.empty())) prepareToModify(*this);
  check(text.replace(start, end, s));
  modified_ = true;
}
void Buffer::setContent(std::wstring_view s, bool keepPoint) {
  const Pos p = point();
  text.resetContent(s);
  text.setMarker(point_, keepPoint ? text.clamp(p) : 0);
  setModified(false);
  markActive = false;
}
void Buffer::setTextKeepingUndo(std::wstring_view s) {
  if (!file.path && !modified_ && !text.canUndo()) {
    setContent(s, true);
    return;
  }
  if (allText() != s) {
    if (prepareToModify && !modified_) prepareToModify(*this);
    const Pos p = point();
    text.undoBoundary();  // 直前に打った分と同じ束にしない（取り消しのやり直しが無いので戻しすぎない）
    check(text.replace(0, size(), s));
    text.undoBoundary();
    text.setMarker(point_, text.clamp(p));
    markActive = false;
    // ファイルを訪れているバッファは、書き換えたら変更ありにする（Emacs の insert・erase-buffer と同じ。S-48）。
    // ファイルの無い特殊なバッファ（*Hanoi*・*Tick* など。描画に使う）は今までどおり変更なし（js-api §3.1）
    if (file.path) {
      modified_ = true;
      return;
    }
  }
  if (!file.path) setModified(false);
}
void Buffer::appendOutput(std::wstring_view s) {
  if (s.empty()) return;
  const bool atEnd = point() == text.size();
  // 取り消しの記録を止めると記録が全部消えるので止めない（記録しないバッファは持ち主が setUndoRecording(false) にする）
  (void)text.insert(text.size(), s);
  if (atEnd) text.setMarker(point_, text.size());
}
bool Buffer::readOnly() const { return modeRegistry_ && modeRegistry_->isReadOnly(id); }

// ================================================================ Editor の土台

Editor::Editor() : impl_(std::make_unique<Impl>()) {}
Editor::~Editor() {
  highlighter_.reset();
}

Command& Editor::implement(const std::wstring& name, std::function<Value(const CallContext&)> body) {
  Command* c = commands_.findMutable(name);
  if (!c) {
    Command n;
    n.name = name;
    n.body = body;
    n.implemented = true;
    commands_.define(std::move(n));
    return *commands_.findMutable(name);
  }
  c->body = std::move(body);
  c->implemented = true;
  c->run = nullptr;
  return *c;
}

Editor::Collect Editor::askString(const std::wstring& param, std::function<MinibufferRequest()> make, Collect next) {
  return [this, param, make, next](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (args.get(param)) {
      if (next) next(prefix, std::move(args), proceed);
      else proceed(std::move(args));
      return;
    }
    MinibufferRequest r = make();
    auto cont = proceed;
    r.done = [prefix, args, cont, next, param](const std::wstring& input) mutable {
      args.set(param, Value::string(input));
      if (next) next(prefix, args, cont);
      else cont(args);
    };
    read(std::move(r));
  };
}

Value Editor::option(const std::wstring& name) { return options_.value(name, workingBuffer().id); }

Buffer& Editor::workingBuffer() {
  if (impl_->workingStack.empty() && minibufferSelected())
    if (Window* w = window(impl_->mbOrigin))
      if (Buffer* b = buffer(w->buffer)) return *b;
  return working();
}
std::int64_t Editor::optionInt(const std::wstring& name, std::int64_t dflt) {
  Value v = option(name);
  return v.isInt() ? v.i : dflt;
}
bool Editor::optionBool(const std::wstring& name, bool dflt) {
  Value v = option(name);
  return v.isBool() ? v.b : dflt;
}
std::wstring Editor::optionString(const std::wstring& name, const std::wstring& dflt) {
  Value v = option(name);
  return v.isString() ? v.s : dflt;
}

// ================================================================ バッファ

Buffer* Editor::buffer(BufferId id) {
  auto it = impl_->buffers.find(id.v);
  return it == impl_->buffers.end() ? nullptr : it->second.get();
}

Buffer* Editor::findBuffer(const std::wstring& name) {
  for (auto& [id, b] : impl_->buffers)
    if (b->name == name) return b.get();
  return nullptr;
}

Buffer& Editor::createBuffer(const std::wstring& base) {
  std::wstring name = base;
  for (int i = 2; findBuffer(name); ++i) name = base + L"<" + std::to_wstring(i) + L">";
  const std::uint32_t id = impl_->nextBuffer++;
  std::wstring dir = config.startDirectory;
  if (!impl_->frames.empty()) dir = working().directory;
  auto b = std::make_unique<Buffer>(BufferId{id}, name);
  b->directory = dir;
  b->internal = name == L" *Minibuf*";  // 空白で始まる名前を一般に隠す規則は無い（concepts §2.2）
  b->modeRegistry_ = &modes_;
  b->prepareToModify = [this](Buffer& x) {  // 書き換えの直前の確かめ（files-state §3.3 の入口 ⑵）
    if (supersessionThreat(x)) throw NemError(fileNameOf(*x.file.path) + L" changed on disk; edit not confirmed");
  };
  Buffer& r = *b;
  impl_->buffers[id] = std::move(b);
  impl_->mru.insert(impl_->mru.begin(), id);
  modes_.setBufferName(r.id, name);
  return r;
}

Buffer& Editor::getOrCreate(const std::wstring& name) {
  if (Buffer* b = findBuffer(name)) return *b;
  return createBuffer(name);
}

std::vector<Buffer*> Editor::bufferList() {
  std::vector<Buffer*> r;
  for (std::uint32_t id : impl_->mru) {
    Buffer* b = buffer(BufferId{id});
    if (b && !b->internal) r.push_back(b);
  }
  return r;
}

static void touch(std::vector<std::uint32_t>& mru, std::uint32_t id) {
  auto it = std::find(mru.begin(), mru.end(), id);
  if (it != mru.end()) mru.erase(it);
  mru.insert(mru.begin(), id);
}

void Editor::buryBuffer(BufferId id) {
  auto it = std::find(impl_->mru.begin(), impl_->mru.end(), id.v);
  if (it == impl_->mru.end()) return;
  impl_->mru.erase(it);
  impl_->mru.push_back(id.v);
}

bool Editor::killBuffer(BufferId id) {
  Buffer* b = buffer(id);
  if (!b || b->isMinibuffer) return false;
  for (auto& f : b->onKill) f();
  b->onKill.clear();
  Buffer* other = nullptr;
  for (Buffer* c : bufferList())
    if (c->id != id) { other = c; break; }
  if (!other) other = &createBuffer(L"*scratch*");
  for (auto& f : impl_->frames)
    for (auto& w : f->windows)
      if (w->buffer == id) showInWindow(*w, *other);
  closePreview(id);
  modes_.forgetBuffer(id);
  options_.clearBufferValues(id);
  if (highlighter_) highlighter_->forget(id);
  auto it = std::find(impl_->mru.begin(), impl_->mru.end(), id.v);
  if (it != impl_->mru.end()) impl_->mru.erase(it);
  impl_->buffers.erase(id.v);
  dirty = true;
  return true;
}

void Editor::renameBuffer(Buffer& b, const std::wstring& name) {
  b.name = name;
  modes_.setBufferName(b.id, name);
}

// 保存先のファイル名に名前を変える。ほかと重なれば <2> … の空いている最小（concepts §2.2）
void Editor::renameForFile(Buffer& b, const std::wstring& path) {
  const std::wstring base = fileNameOf(path);
  if (b.name == base) return;
  std::wstring name = base;
  for (int i = 2; findBuffer(name); ++i) name = base + L"<" + std::to_wstring(i) + L">";
  renameBuffer(b, name);
}

// いまのフレームのどの窓にも出ていないバッファのうち最も最近のもの。全部出ていれば、いまのバッファ以外で最も最近のもの（concepts §2.4）
Buffer* Editor::otherBuffer() {
  const BufferId cur = working().id;
  const std::vector<Buffer*> recent = bufferList();
  for (Buffer* b : recent) {
    bool shown = b->id == cur;
    for (auto& w : currentFrame().windows)
      if (w->buffer == b->id) shown = true;
    if (!shown) return b;
  }
  for (Buffer* b : recent)
    if (b->id != cur) return b;
  return nullptr;
}

void Editor::setReadOnly(Buffer& b, bool ro) { modes_.setReadOnlyExternally(b.id, ro); }

void Editor::setMajorMode(Buffer& b, const std::wstring& mode) {
  // フックの中の「いまのバッファ」は変えない（nem.mac の setMajorMode と同じ。選んでいる窓のバッファのまま）
  modes_.setMajorMode(b.id, mode);
  rehighlight(b.id);
}

void Editor::withBuffer(Buffer& b, const std::function<void()>& body) {
  impl_->workingStack.push_back(b.id.v);
  struct Pop {
    std::vector<std::uint32_t>& s;
    ~Pop() { s.pop_back(); }
  } pop{impl_->workingStack};
  body();
}

// JS の nem.insert（ad1-commands §8.1）。待機中は self-insert-command {text} を対話の経路で呼ぶ。キーの割り当てを引かない
void Editor::insertFromScript(const std::wstring& s) {
  if (s.empty()) return;
  dirty = true;
  const bool idle = impl_->keyStates.empty() && !impl_->dispatcher.pending() && !impl_->prefixActive &&
                    !minibufferSelected() && !current().cells;
  // 1 文字にモード（メジャー・マイナー）の割り当てがあれば、打った文字と同じにそれを呼ぶ（js-api §3.1「打った文字と同じ経路」。
  // 全体のキーマップは引かない: 割り当てを付け替えても nem.insert は文字を入れる）
  // JS は問いの答えを待てない（問いを残して先へ進み、後の y で遅れて挿入される）ので、外で書き換わったファイルのバッファへは
  // 問わずに誤り（エコー。読み取り専用と同じ。files-state §3.3 の対話でない呼び出し）にして何も入れない。
  // 読み取り専用を先に確かめる（Emacs は barf-if-buffer-read-only が prepare_to_modify_buffer の外の書き換えの確かめより先。
  // 読み取り専用なら下の self-insert-command が「Buffer is read-only: <名前>」にする。#108）
  if (idle) {
    Buffer& wb = working();
    if (!wb.readOnly() && supersessionThreat(wb)) {
      message(fileNameOf(*wb.file.path) + L" changed on disk; edit not confirmed");
      beep();
      return;
    }
  }
  bool modeKey = false;
  if (idle && graphemeCountOne(s) && s.size() <= 2) {
    KeymapStack st = modes_.keymapStack(current().id, false);
    st.global = nullptr;
    modeKey = resolveKey(st, {key::fromText(s)}).kind != Keymap::Kind::None;
  }
  if (!idle || modeKey) {
    handleText(s);  // 前置き・前置引数・キー状態・読み取り・ミニバッファ・端末 char モードの途中・モードのキーは、文字の入力として状態の処理へ
    return;
  }
  clearMessage();
  runCommand(L"self-insert-command", std::nullopt, s);  // 誤り（読み取り専用）は runCommand がエコーに出す
}

Buffer& Editor::current() {
  if (impl_->mb && !impl_->mbAway) {
    Buffer* m = buffer(BufferId{impl_->minibufferId});
    if (m) return *m;
  }
  return *buffer(selectedWindow().buffer);
}

Buffer& Editor::working() {
  for (auto it = impl_->workingStack.rbegin(); it != impl_->workingStack.rend(); ++it)
    if (Buffer* b = buffer(BufferId{*it})) return *b;
  return current();
}

// ================================================================ 窓とフレーム

Frame& Editor::currentFrame() { return *impl_->frames[impl_->currentFrame]; }

std::vector<Frame*> Editor::frameList() {
  std::vector<Frame*> r;
  for (auto& f : impl_->frames) r.push_back(f.get());
  return r;
}

static Window* findIn(Frame& f, WindowId id) {
  for (auto& w : f.windows)
    if (w->id == id) return w.get();
  return nullptr;
}

Window& Editor::selectedWindow() {
  Frame& f = currentFrame();
  Window* w = findIn(f, f.selected);
  return w ? *w : *f.windows.front();
}

Window* Editor::window(WindowId id) {
  for (auto& f : impl_->frames)
    if (Window* w = findIn(*f, id)) return w;
  return nullptr;
}

Window* Editor::windowShowing(BufferId id) {
  Window& s = selectedWindow();
  if (s.buffer == id) return &s;
  for (auto& w : currentFrame().windows)
    if (w->buffer == id) return w.get();
  return nullptr;
}

static void layoutNode(Frame& f, const Frame::Split& s, view::Rect r) {
  if (s.leaf) {
    if (Window* w = findIn(f, s.window)) {
      w->rect = r;
      w->partialWidth = r.cols < std::max(10, f.cols);
    }
    return;
  }
  view::Rect a = r, b = r;
  if (s.below) {
    a.rows = r.rows - r.rows / 2;
    b.rows = r.rows / 2;
    b.row = r.row + a.rows;
  } else {
    a.cols = r.cols - r.cols / 2;
    b.cols = r.cols / 2;
    b.col = r.col + a.cols;
  }
  layoutNode(f, *s.a, a);
  layoutNode(f, *s.b, b);
}

static void relayout(Frame& f) {
  if (f.layout) layoutNode(f, *f.layout, view::Rect{0, 0, std::max(2, f.rows - 1), std::max(10, f.cols)});
}

// 窓がバッファに置いた目印（ポイントと先頭）を外す
static void removeWindowMarkers(Buffer& b, const Window& w) {
  b.text.removeMarker(w.point);
  if (w.start.v != 0) b.text.removeMarker(w.start);
}

// 選んでいる窓の「生きたポイント」（Buffer::point）を窓の目印へ写す
static void saveSelectedPoint(Editor& ed, Window& w) {
  if (Buffer* b = ed.buffer(w.buffer)) b->text.setMarker(w.point, b->point());
}
static void loadSelectedPoint(Editor& ed, Window& w) {
  if (Buffer* b = ed.buffer(w.buffer)) b->setPoint(b->text.markerPos(w.point));
}

Pos Editor::windowPoint(const Window& w) {
  Buffer* b = buffer(w.buffer);
  if (!b) return 0;
  if (w.id == selectedWindow().id) return b->point();
  return b->text.markerPos(w.point);
}

void Editor::setWindowPoint(Window& w, Pos p) {
  Buffer* b = buffer(w.buffer);
  if (!b) return;
  if (w.id == selectedWindow().id) b->setPoint(p);
  else b->text.setMarker(w.point, b->text.clamp(p));
  w.followCursor = true;
}

void Editor::selectWindow(WindowId id) {
  Window& old = selectedWindow();
  if (old.id == id) return;
  Window* w = findIn(currentFrame(), id);
  if (!w) return;
  saveSelectedPoint(*this, old);
  currentFrame().selected = id;
  loadSelectedPoint(*this, *w);
  touch(impl_->mru, w->buffer.v);
  w->followCursor = true;
  dirty = true;
}

void Editor::showInWindow(Window& w, Buffer& b) {
  const bool selected = !impl_->frames.empty() && w.id == selectedWindow().id;
  if (w.buffer == b.id) return;
  if (Buffer* old = buffer(w.buffer)) removeWindowMarkers(*old, w);
  if (w.buffer.v) {
    std::erase(w.prevBuffers, w.buffer.v);
    w.prevBuffers.push_back(w.buffer.v);
    if (w.prevBuffers.size() > 32) w.prevBuffers.erase(w.prevBuffers.begin());
  }
  w.buffer = b.id;
  w.point = b.text.addMarker(b.point());
  w.start = {};
  w.top = 0;
  w.recenter = true;
  w.hscroll = 0;
  w.manualHScroll = false;
  w.shown.clear();
  w.followCursor = true;
  if (selected) touch(impl_->mru, b.id.v);
  dirty = true;
}

void Editor::switchToBuffer(Buffer& b) {
  showInWindow(selectedWindow(), b);
  touch(impl_->mru, b.id.v);
}

static std::shared_ptr<Frame::Split>* findLeaf(std::shared_ptr<Frame::Split>& s, WindowId id) {
  if (!s) return nullptr;
  if (s->leaf) return s->window == id ? &s : nullptr;
  if (auto* r = findLeaf(s->a, id)) return r;
  return findLeaf(s->b, id);
}

Window& Editor::splitWindow(Window& w, bool below) {
  Frame* frame = nullptr;
  for (auto& f : impl_->frames)
    if (findIn(*f, w.id)) frame = f.get();
  if (!frame) throw NemError(L"No such window");
  if (below ? w.rect.rows < 4 : w.rect.cols < 20) throw NemError(L"Window too small for splitting");
  Buffer& b = *buffer(w.buffer);
  auto n = std::make_unique<Window>();
  n->id = WindowId{impl_->nextWindow++};
  n->buffer = w.buffer;
  n->point = b.text.addMarker(windowPoint(w));
  Window& r = *n;
  auto* leaf = findLeaf(frame->layout, w.id);
  auto node = std::make_shared<Frame::Split>();
  node->leaf = false;
  node->below = below;
  node->a = *leaf;
  node->b = std::make_shared<Frame::Split>();
  node->b->window = r.id;
  *leaf = node;
  auto it = frame->windows.begin();
  while (it != frame->windows.end() && (*it)->id != w.id) ++it;
  if (it != frame->windows.end()) ++it;
  frame->windows.insert(it, std::move(n));
  relayout(*frame);
  dirty = true;
  return r;
}

static bool removeLeaf(std::shared_ptr<Frame::Split>& s, WindowId id) {
  if (!s || s->leaf) return false;
  if (s->a->leaf && s->a->window == id) { auto k = s->b; s = k; return true; }
  if (s->b->leaf && s->b->window == id) { auto k = s->a; s = k; return true; }
  return removeLeaf(s->a, id) || removeLeaf(s->b, id);
}

bool Editor::deleteWindow(Window& w) {
  Frame* frame = nullptr;
  for (auto& f : impl_->frames)
    if (findIn(*f, w.id)) frame = f.get();
  if (!frame || frame->windows.size() <= 1) return false;
  const WindowId id = w.id;
  if (frame->selected == id) {
    std::size_t i = 0;
    while (frame->windows[i]->id != id) ++i;
    // 閉じた後の同じ番号（無ければ最後）の窓を選ぶ（concepts §7.1）
    const WindowId next = frame->windows[i + 1 < frame->windows.size() ? i + 1 : i - 1]->id;
    if (frame == &currentFrame()) selectWindow(next);
    else frame->selected = next;
  }
  if (Buffer* b = buffer(w.buffer)) removeWindowMarkers(*b, w);
  removeLeaf(frame->layout, id);
  impl_->lineCache.erase(id.v);
  for (auto it = frame->windows.begin(); it != frame->windows.end(); ++it)
    if ((*it)->id == id) { frame->windows.erase(it); break; }
  relayout(*frame);
  dirty = true;
  return true;
}

void Editor::deleteOtherWindows(Window& w) {
  selectWindow(w.id);
  std::vector<WindowId> others;
  for (auto& o : currentFrame().windows)
    if (o->id != w.id) others.push_back(o->id);
  for (WindowId id : others)
    if (Window* o = window(id)) deleteWindow(*o);
}

Window& Editor::displayBuffer(Buffer& b, bool select) {
  Window* w = windowShowing(b.id);
  if (!w) {
    Window& s = selectedWindow();
    if (currentFrame().windows.size() > 1) {
      for (auto& o : currentFrame().windows)
        if (o->id != s.id) { w = o.get(); break; }
    } else {
      try {
        w = &splitWindow(s, true);
      } catch (const NemError&) {
        w = &s;
      }
    }
    showInWindow(*w, b);
  }
  if (select) selectWindow(w->id);
  dirty = true;
  return *w;
}

Window& Editor::otherWindowForDisplay(BufferId preferred) {
  Window& s = selectedWindow();
  if (preferred.v != 0) {
    for (auto& o : currentFrame().windows)
      if (o->id != s.id && o->buffer == preferred) return *o;
  }
  if (currentFrame().windows.size() > 1) {
    for (auto& o : currentFrame().windows)
      if (o->id != s.id) return *o;
  }
  try {
    return splitWindow(s, true);
  } catch (const NemError&) {
    return s;
  }
}

Frame& Editor::makeFrame() {
  if (minibufferActive()) {  // 開いているミニバッファは中止する（concepts §8）
    abortMinibuffer();
    message(L"Quit");
  }
  Buffer* b = impl_->frames.empty() ? &getOrCreate(L"*scratch*") : &current();
  auto f = std::make_unique<Frame>();
  f->id = FrameId{impl_->nextFrame++};
  if (!impl_->frames.empty()) {
    f->rows = currentFrame().rows;
    f->cols = currentFrame().cols;
    saveSelectedPoint(*this, selectedWindow());
  }
  auto w = std::make_unique<Window>();
  w->id = WindowId{impl_->nextWindow++};
  w->buffer = b->id;
  w->point = b->text.addMarker(b->point());
  f->selected = w->id;
  f->layout = std::make_shared<Frame::Split>();
  f->layout->window = w->id;
  f->windows.push_back(std::move(w));
  relayout(*f);
  impl_->frames.push_back(std::move(f));
  impl_->currentFrame = impl_->frames.size() - 1;
  dirty = true;
  return currentFrame();
}

bool Editor::deleteFrame(FrameId id) {
  if (impl_->frames.size() <= 1) return false;
  if (minibufferActive() && minibufferInFrame(id)) {
    abortMinibuffer();
    message(L"Quit");
  }
  for (std::size_t i = 0; i < impl_->frames.size(); ++i) {
    Frame& f = *impl_->frames[i];
    if (!(f.id == id)) continue;
    for (auto& w : f.windows)
      if (Buffer* b = buffer(w->buffer)) removeWindowMarkers(*b, *w);
    const bool wasCurrent = i == impl_->currentFrame;
    impl_->frames.erase(impl_->frames.begin() + static_cast<std::ptrdiff_t>(i));
    if (impl_->currentFrame > i || impl_->currentFrame >= impl_->frames.size())
      impl_->currentFrame = impl_->currentFrame ? impl_->currentFrame - 1 : 0;
    if (wasCurrent) loadSelectedPoint(*this, selectedWindow());
    dirty = true;
    return true;
  }
  return false;
}

void Editor::selectFrame(FrameId id) {
  for (std::size_t i = 0; i < impl_->frames.size(); ++i) {
    if (!(impl_->frames[i]->id == id) || i == impl_->currentFrame) continue;
    // 別のフレームへ移る: ミニバッファは中止・インクリメンタル検索は抜ける・打ちかけのキー列は捨てる（concepts §8）
    leaveTransientInput();
    saveSelectedPoint(*this, selectedWindow());
    impl_->currentFrame = i;
    loadSelectedPoint(*this, selectedWindow());
    dirty = true;
  }
}

void Editor::handleResize(const input::ResizeEvent& e) {
  for (auto& f : impl_->frames) {
    if (!(f->id == e.frame)) continue;
    if (e.rows > 0) f->rows = e.rows;
    if (e.cols > 0) f->cols = e.cols;
    relayout(*f);
    for (auto& w : f->windows) {
      w->followCursor = true;
      if (!f->sized && w->recenterOnFirstSize) w->recenter = true;
      w->recenterOnFirstSize = false;
    }
    f->sized = true;
    dirty = true;
  }
}

Buffer& Editor::showText(const std::wstring& name, const std::wstring& text, const std::wstring& mode, bool select) {
  Buffer& b = getOrCreate(name);
  b.setContent(text);
  if (!mode.empty() && modes_.findMajor(mode)) setMajorMode(b, mode);
  displayBuffer(b, select);
  return b;
}

// ================================================================ ファイル

std::wstring Editor::expandPath(const std::wstring& path) { return absolutePath(path, workingBuffer().directory); }

static bool samePath(const std::wstring& a, const std::wstring& b) {
  return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

Buffer& Editor::findFile(const std::wstring& path, bool select) {
  const std::wstring abs = expandPath(path);
  if (isDirectory(abs)) {
    if (!openDirectory) throw NemError(L"未実装: dired");
    Buffer& d = openDirectory(abs);
    if (select) switchToBuffer(d);
    return d;
  }
  for (auto& [id, b] : impl_->buffers) {
    if (b->file.path && samePath(*b->file.path, abs)) {
      if (select) switchToBuffer(*b);
      return *b;
    }
  }
  LoadResult r = loadFile(abs);
  Buffer& b = createBuffer(fileNameOf(abs));
  b.directory = directoryOf(abs);
  b.setContent(r.text);
  b.file.path = abs;
  b.file.coding = r.coding;
  b.file.lastWrite = r.lastWrite;
  b.file.originals = r.originals;
  if (select) switchToBuffer(b);
  // 窓に出してからモードと find-file-hook（フックの中の「いまのバッファ」は開いたバッファ）。窓に出さない経路
  // （create-file など）では、いまのバッファは変わらない（options-modes §2.5）
  try {
    modes_.applyModeForFile(b.id, abs);
  } catch (const NemError& e) {
    message(e.message);
  }
  hooks_.run(L"find-file-hook", b.name);
  if (!r.existed) message(L"(New file)");  // モードと find-file-hook の後（Editor.swift findFile）
  rehighlight(b.id);
  notifyFileOpened(abs);
  return b;
}

void Editor::saveBuffer(Buffer& b) {
  if (!b.file.path) throw NemError(L"Buffer has no file（path を与える）");
  saveToFile(b.file, b.allText());
  b.setModified(false);
  message(L"Wrote " + *b.file.path);
  hooks_.run(L"after-save-hook", b.name);
}

// ================================================================ エコー

void Editor::message(const std::wstring& m) {
  echo_ = m;
  dirty = true;
  if (!m.empty()) logMessage(m);
}

void Editor::echoKeystrokes(const std::wstring& m) {
  echo_ = m;
  dirty = true;
}

// *Messages*: message の文言を 1 行ずつ末尾に足す（Emacs の message_dolog）。直前と同じ文言は 1 行にまとめて「<文言> [N times]」にする。
// 1000 行を超えたら古い行から捨てる（message-log-max の既定）。読み取り専用（special-mode）で、取り消しの記録は持たず、変更の印も立てない。
// ファイルが無く、起動で窓には出さない。バッファの一覧では最も古い（Emacs は起動の最初に作る）。
void Editor::logMessage(const std::wstring& m) {
  if (impl_->logging) return;
  impl_->logging = true;
  struct Reset {
    bool& f;
    ~Reset() { f = false; }
  } reset{impl_->logging};
  Buffer* b = impl_->messagesBuffer ? buffer(BufferId{impl_->messagesBuffer}) : nullptr;
  if (!b) {
    b = &createBuffer(L"*Messages*");
    impl_->messagesBuffer = b->id.v;
    impl_->mru.erase(std::remove(impl_->mru.begin(), impl_->mru.end(), b->id.v), impl_->mru.end());
    impl_->mru.push_back(b->id.v);  // いちばん古い物として並べる
    b->text.setUndoRecording(false);
    modes_.setMajorMode(b->id, L"special-mode");
    impl_->lastLogged.clear();
    impl_->lastLoggedCount = 0;
  }
  const bool atEnd = b->point() == b->text.size();
  if (m == impl_->lastLogged && b->size() > 0) {
    // 最後の行を「<文言> [N times]」に置き換える
    ++impl_->lastLoggedCount;
    const LineNo last = b->text.lineCount() >= 2 ? b->text.lineCount() - 2 : 0;  // 末尾の改行の後ろは空行
    (void)b->text.replace(b->text.lineStart(last), b->text.lineEnd(last), m + L" [" + std::to_wstring(impl_->lastLoggedCount) + L" times]");
  } else {
    impl_->lastLogged = m;
    impl_->lastLoggedCount = 1;
    (void)b->text.insert(b->text.size(), m + L"\n");
  }
  constexpr LineNo kMessageLogMax = 1000;
  if (b->text.lineCount() - 1 > kMessageLogMax)
    (void)b->text.erase(0, b->text.lineStart(b->text.lineCount() - 1 - kMessageLogMax));
  if (atEnd) b->setPoint(b->size());
  b->setModified(false);
}
void Editor::clearMessage() {
  if (!echo_.empty()) dirty = true;
  echo_.clear();
}
void Editor::beep() {
  if (platform.beep) platform.beep();
}

// ================================================================ キルリング

void Editor::killNew(const std::wstring& s) {
  impl_->killRing.push_front(s);
  while (impl_->killRing.size() > 60) impl_->killRing.pop_back();
  impl_->killIndex = 0;
  if (platform.writeClipboard) {
    platform.writeClipboard(s);
    impl_->lastClipboard = s;
  }
}
void Editor::killAppend(const std::wstring& s, bool before) {
  if (impl_->killRing.empty()) {
    killNew(s);
    return;
  }
  std::wstring& h = impl_->killRing.front();
  h = before ? s + h : h + s;
  impl_->killIndex = 0;
  if (platform.writeClipboard) {
    platform.writeClipboard(h);
    impl_->lastClipboard = h;
  }
}
std::optional<std::wstring> Editor::latestKill() {
  impl_->killIndex = 0;
  return currentKill(0);
}
std::vector<std::wstring> Editor::killRingEntries() const { return std::vector<std::wstring>(impl_->killRing.begin(), impl_->killRing.end()); }

std::optional<std::wstring> Editor::currentKill(int rotate) {
  if (rotate == 0 && platform.readClipboard) {
    auto c = platform.readClipboard();
    if (c && !c->empty() && *c != impl_->lastClipboard) {
      impl_->killRing.push_front(*c);
      while (impl_->killRing.size() > 60) impl_->killRing.pop_back();
      impl_->lastClipboard = *c;
      impl_->killIndex = 0;
    }
  }
  if (impl_->killRing.empty()) return std::nullopt;
  const long long n = static_cast<long long>(impl_->killRing.size());
  long long i = (static_cast<long long>(impl_->killIndex) + rotate) % n;
  if (i < 0) i += n;
  impl_->killIndex = static_cast<std::size_t>(i);
  return impl_->killRing[impl_->killIndex];
}
bool Editor::lastCommandWasKill() const {
  return lastCommand_ == L"kill-line" || lastCommand_ == L"kill-region" || lastCommand_ == L"kill-word" ||
         lastCommand_ == L"backward-kill-word" || lastCommand_ == L"kill-whole-line" || lastCommand_ == L"kill-sentence" ||
         lastCommand_ == L"zap-to-char" || lastCommand_ == L"append-next-kill";
}

// ================================================================ 字下げ

bool Editor::indentLine(Buffer& b, LineNo line) {
  std::optional<long long> col;
  withBuffer(b, [&] {
    try {
      col = modes_.indentColumn(b.id, line);
    } catch (const NemError& e) {
      message(e.message);
    }
  });
  if (!col) return false;
  const std::wstring t = b.lineText(line);
  std::size_t n = 0;
  while (n < t.size() && (t[n] == L' ' || t[n] == L'\t')) ++n;
  const long long width = std::max<long long>(0, *col);
  std::wstring pad;
  const Value tabs = options_.value(L"indent-tabs-mode", b.id);
  const Value tw = options_.value(L"tab-width", b.id);
  const long long tabWidth = tw.isInt() && tw.i > 0 ? tw.i : 8;
  if (tabs.isBool() && tabs.b) pad = std::wstring(static_cast<std::size_t>(width / tabWidth), L'\t') + std::wstring(static_cast<std::size_t>(width % tabWidth), L' ');
  else pad = std::wstring(static_cast<std::size_t>(width), L' ');
  const Pos ls = b.text.lineStart(line);
  const Pos oldIndent = static_cast<Pos>(n);
  const Pos p = b.point();
  const bool inIndent = p >= ls && p <= ls + oldIndent;
  if (t.substr(0, n) != pad) {
    const Pos rel = p - (ls + oldIndent);
    const bool onLine = p >= ls && p <= b.text.lineEnd(line);
    b.replace(ls, ls + oldIndent, pad);
    if (onLine && !inIndent) b.setPoint(ls + static_cast<Pos>(pad.size()) + rel);
  }
  if (inIndent) b.setPoint(ls + static_cast<Pos>(pad.size()));
  return true;
}

// ================================================================ 色と顔・プレビュー

void Editor::setFace(const view::FaceStyle& f) {
  for (auto& x : faces_) {
    if (x.name == f.name) {
      x = f;
      dirty = true;
      return;
    }
  }
  faces_.push_back(f);
  dirty = true;
}
const view::FaceStyle* Editor::findFace(const std::wstring& name) const {
  for (auto& x : faces_)
    if (x.name == name) return &x;
  return nullptr;
}
view::FaceId Editor::faceId(const std::wstring& name) {
  for (std::size_t i = 0; i < faces_.size(); ++i)
    if (faces_[i].name == name) return static_cast<view::FaceId>(i);
  view::FaceStyle f;
  f.name = name;
  faces_.push_back(f);
  return static_cast<view::FaceId>(faces_.size() - 1);
}
void Editor::setHighlighter(std::unique_ptr<Highlighter> h) { highlighter_ = std::move(h); }
void Editor::rehighlight(BufferId id) {
  if (highlighter_) highlighter_->invalidate(id);
  dirty = true;
}

void Editor::showPreview(const view::PreviewView& p) {
  for (auto& x : previews_) {
    if (x.buffer == p.buffer) {
      x = p;
      dirty = true;
      return;
    }
  }
  previews_.push_back(p);
  dirty = true;
}
void Editor::closePreview(BufferId id) {
  std::erase_if(previews_, [&](const view::PreviewView& p) { return p.buffer == id; });
  dirty = true;
}

// ================================================================ 時計とスレッド

void Editor::post(std::function<void()> fn) {
  if (!inbox) return;
  input::WorkerDone w;
  w.task = 0;
  w.payload = std::make_shared<std::function<void()>>(std::move(fn));
  inbox->push(std::move(w));
}

std::uint64_t Editor::setTimer(std::chrono::milliseconds delay, std::function<void()> fn) {
  const std::uint64_t id = impl_->nextTimerId++;
  impl_->timers[id] = {std::chrono::steady_clock::now() + delay, std::move(fn)};
  return id;
}
void Editor::cancelTimer(std::uint64_t id) { impl_->timers.erase(id); }

void Editor::scheduleAutoRevert() {
  if (impl_->autoRevertTimer != 0) return;
  bool any = false;
  for (Buffer* b : bufferList()) {
    if (modes_.minorEnabled(L"auto-revert-buffer-mode", b->id)) { any = true; break; }
  }
  if (!any) return;
  impl_->autoRevertTimer = setTimer(std::chrono::milliseconds(500), [this] {
    impl_->autoRevertTimer = 0;
    checkAutoRevert();
  });
}

void Editor::checkAutoRevert() {
  bool anyEnabled = false;
  for (Buffer* b : bufferList()) {
    if (!modes_.minorEnabled(L"auto-revert-buffer-mode", b->id)) continue;
    anyEnabled = true;
    if (!b->file.path || !b->readOnly() || b->modified()) continue;
    const BufferModeState* st = modes_.findState(b->id);
    const std::wstring major = st ? st->major : std::wstring(L"fundamental-mode");
    const std::vector<std::wstring> chain = modes_.chain(major);
    if (std::find(chain.begin(), chain.end(), L"text-mode") == chain.end()) continue;
    if (!modifiedOutside(b->file)) continue;
    try {
      const LoadResult r = revertBuffer(b->file);
      b->file.lastWrite = r.lastWrite;
      if (r.text != b->allText()) {
        b->setContent(r.text, true);
        rehighlight(b->id);
        dirty = true;
      }
    } catch (const NemError&) {
      // 外部ツールの書き込み途中などで一時的に読めない場合は次回再試行する
    }
  }
  if (anyEnabled) scheduleAutoRevert();
}

std::optional<std::chrono::steady_clock::time_point> Editor::nextTimer() const {
  std::optional<std::chrono::steady_clock::time_point> r;
  for (auto& [id, t] : impl_->timers)
    if (!r || t.at < *r) r = t.at;
  return r;
}

void Editor::runDueTimers(std::chrono::steady_clock::time_point now) {
  std::vector<std::function<void()>> due;
  for (auto it = impl_->timers.begin(); it != impl_->timers.end();) {
    if (it->second.at <= now) {
      due.push_back(std::move(it->second.fn));
      it = impl_->timers.erase(it);
    } else {
      ++it;
    }
  }
  for (auto& f : due) {
    try {
      f();
    } catch (const NemError& e) {
      message(e.message);
    }
    dirty = true;
  }
}

}  // namespace nem::core
