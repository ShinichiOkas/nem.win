// 打鍵の流れ（keys.md §2・§4・§5）・コマンドの実行（commands.md §5・§6）・ミニバッファと補完（concepts §9）・読み取り。
#include <windows.h>

#include <algorithm>

#include "EditorImpl.h"

namespace nem::core {

// ================================================================ コマンドの実行

void Editor::runCommand(const std::wstring& requested, std::optional<long long> prefix, const std::optional<std::wstring>& typed) {
  // 端末の char モードでは貼り付け（メニュー・yank）は端末へ貼る（terminal.md §6.2 の 5）
  const bool paste = requested == L"yank" && !minibufferActive() && current().cells && current().cells->charMode();
  const std::wstring name = paste ? std::wstring(L"terminal-paste") : requested;
  const std::optional<long long> saved = prefix_;
  prefix_ = prefix;
  thisCommand_.clear();
  ++impl_->runDepth;
  try {
    commands_.run(name, prefix, typed);
  } catch (const NemError& e) {
    message(e.message);
    beep();
  } catch (const std::exception& e) {
    message(name + L": " + utf8ToWide(e.what()));
    beep();
  }
  --impl_->runDepth;
  prefix_ = saved;
  // コマンドが戻った後に走らせる物（ミニバッファの確定）
  while (impl_->runDepth == 0 && !impl_->deferred.empty()) {
    auto fn = std::move(impl_->deferred.front());
    impl_->deferred.erase(impl_->deferred.begin());
    ++impl_->runDepth;
    try {
      fn();
    } catch (const NemError& e) {
      message(e.message);
      beep();
    }
    --impl_->runDepth;
  }
  dirty = true;
}

Value Editor::call(const std::wstring& name, const Value& args) {
  Value r = commands_.call(name, args);
  dirty = true;
  return r;
}

void Editor::insertText(const std::wstring& text) {
  Buffer& b = working();
  b.insertAtPoint(text);
  if (!b.isMinibuffer && graphemeCountOne(text) && modes_.isElectric(b.id, text)) indentLine(b, b.currentLine());
}

void Editor::installExecuteHooks() {
  Editor* e = this;
  commands_.hooks.readOnlyBufferName = [e]() -> std::optional<std::wstring> {
    Buffer& b = e->working();
    if (b.readOnly()) return b.name;
    return std::nullopt;
  };
  commands_.hooks.undoBoundary = [e](const std::wstring& name) {
    Buffer& b = e->working();
    e->impl_->versionBeforeBody = b.text.version();
    e->impl_->bufferBeforeBody = b.id.v;
    // 続けて打った字・続けて消した字は 1 回の取り消しにまとめる（concepts §6.1。直前が同じ名前なら区切らない・上限は無い）
    const bool joins = name == L"self-insert-command" || name == L"delete-char" || name == L"delete-backward-char";
    if (joins && e->lastCommand_ == name) return;
    if (name != L"undo") b.text.undoBoundary();
  };
  commands_.hooks.afterBody = [e](const std::wstring&) {
    if (Buffer* b = e->buffer(BufferId{e->impl_->bufferBeforeBody}))
      if (b->text.version() != e->impl_->versionBeforeBody) b->markActive = false;
  };
  commands_.hooks.setLastCommand = [e](const std::wstring& name) {
    e->lastCommand_ = e->thisCommand_.empty() ? name : e->thisCommand_;
    e->thisCommand_.clear();
  };
  commands_.hooks.prefixArgument = [e] { return e->prefix_; };
}

// ================================================================ 打鍵

void Editor::keyboardQuit() {
  impl_->dispatcher.reset();
  impl_->prefixActive = false;
  while (!impl_->readers.empty()) {
    auto r = impl_->readers.back();
    impl_->readers.pop_back();
    r->onExit(*this);
  }
  current().markActive = false;
  // 閉じるのはミニバッファの窓を選んでいる時だけ（keys.md §8.1。*Completions* を読んでいる間の C-g は Quit だけ）
  if (minibufferSelected()) abortMinibuffer();
  message(L"Quit");
  beep();
}

void Editor::pushReader(std::shared_ptr<KeyReader> r) {
  impl_->readers.push_back(std::move(r));
  dirty = true;
}
void Editor::popReader(KeyReader* r) {
  for (auto it = impl_->readers.begin(); it != impl_->readers.end(); ++it) {
    if (it->get() == r) {
      auto keep = *it;
      impl_->readers.erase(it);
      keep->onExit(*this);
      dirty = true;
      return;
    }
  }
}

static bool isDigitKey(const std::wstring& k, int& d) {
  if (k.size() == 1 && k[0] >= L'0' && k[0] <= L'9') {
    d = k[0] - L'0';
    return true;
  }
  return false;
}

void Editor::handleKey(const std::wstring& rawKey) {
  const std::wstring k = key::normalize(rawKey);
  dirty = true;
  if (!impl_->readers.empty()) {
    auto r = impl_->readers.back();
    bool used = false;
    try {
      used = r->onKey(*this, k);
    } catch (const NemError& e) {
      message(e.message);
      used = true;
    }
    if (used) return;
    popReader(r.get());
  }
  const bool midSequence = impl_->dispatcher.pending();
  if (!midSequence) {
    clearMessage();
    if (impl_->mb) impl_->mbNotice.clear();
    lastKeys.clear();
  }
  // 端末の char モードは打鍵を先に受ける（C-x・M-x・C-c などは通して中核が引く）
  if (!midSequence && !impl_->prefixActive && !minibufferSelected()) {
    if (auto cells = current().cells; cells && cells->key(*this, rawKey)) return;
  }
  // 前置引数（C-u・M-数字・M--）
  if (!midSequence) {
    int d = 0;
    auto show = [&] {
      impl_->prefixEcho += L" " + k;
      message(impl_->prefixEcho + L"-");
    };
    if (impl_->prefixActive) {
      if (k == L"C-u") {
        if (impl_->prefixHasDigits || impl_->prefixNegative) impl_->prefixDigitsDone = true;
        else impl_->prefixValue *= 4;
        show();
        return;
      }
      std::wstring bare = k.size() == 3 && k.compare(0, 2, L"M-") == 0 ? k.substr(2) : k;
      if (!impl_->prefixDigitsDone && isDigitKey(bare, d)) {
        impl_->prefixValue = impl_->prefixHasDigits ? impl_->prefixValue * 10 + d : d;
        impl_->prefixHasDigits = true;
        show();
        return;
      }
      if (!impl_->prefixDigitsDone && !impl_->prefixHasDigits && !impl_->prefixNegative && bare == L"-") {
        impl_->prefixNegative = true;
        show();
        return;
      }
    } else if (k == L"C-u") {
      impl_->prefixActive = true;
      impl_->prefixHasDigits = impl_->prefixDigitsDone = impl_->prefixNegative = false;
      impl_->prefixValue = 4;
      impl_->prefixEcho = L"C-u";
      message(L"C-u-");
      return;
    } else if (k.size() == 3 && k.compare(0, 2, L"M-") == 0 && (isDigitKey(k.substr(2), d) || k[2] == L'-')) {
      impl_->prefixActive = true;
      impl_->prefixDigitsDone = false;
      impl_->prefixHasDigits = k[2] != L'-';
      impl_->prefixNegative = k[2] == L'-';
      impl_->prefixValue = impl_->prefixHasDigits ? d : 4;
      impl_->prefixEcho = k;
      message(k + L"-");
      return;
    }
  }
  lastKeys.push_back(k);
  const bool inMinibuffer = minibufferSelected();
  const KeymapStack stack = modes_.keymapStack(current().id, inMinibuffer);
  KeymapStack full = stack;
  full.global = &keymaps_.global;
  full.minibufferSelected = inMinibuffer;
  if (inMinibuffer) full.minibuffer = &keymaps_.minibuffer;
  const KeyDispatcher::Outcome o = impl_->dispatcher.feed(k, full);
  std::optional<long long> prefix;
  auto takePrefix = [&] {
    if (!impl_->prefixActive) return;
    long long v = impl_->prefixValue;
    if (impl_->prefixNegative) v = impl_->prefixHasDigits ? -v : -1;
    prefix = v;
    impl_->prefixActive = false;
    clearMessage();
  };
  switch (o.kind) {
    case KeyDispatcher::Kind::Prefix:
      message(impl_->prefixActive ? impl_->prefixEcho + L" " + o.echo : o.echo);
      break;
    case KeyDispatcher::Kind::Command:
      clearMessage();
      takePrefix();
      runCommand(o.command, prefix);
      break;
    case KeyDispatcher::Kind::SelfInsert:
      takePrefix();
      runCommand(L"self-insert-command", prefix, o.text);
      break;
    case KeyDispatcher::Kind::KeyboardQuit:
      impl_->prefixActive = false;
      runCommand(L"keyboard-quit");
      break;
    case KeyDispatcher::Kind::Quit:
      impl_->prefixActive = false;
      message(o.echo);
      beep();
      break;
    case KeyDispatcher::Kind::Undefined:
      impl_->prefixActive = false;
      message(o.echo);
      beep();
      break;
  }
}

bool Editor::graphemeCountOne(const std::wstring& s) { return text::graphemeCount(s) == 1; }

void Editor::handleText(const std::wstring& s) {
  if (s.empty()) return;
  dirty = true;
  // 1 文字は打鍵と同じに扱う（前置き・C-u の途中・読み取りの途中）
  const bool single = graphemeCountOne(s);
  if (!impl_->readers.empty()) {
    auto r = impl_->readers.back();
    if (r->onText(*this, s)) return;
    popReader(r.get());
  }
  if (single && (impl_->dispatcher.pending() || impl_->prefixActive)) {
    handleKey(s == L" " ? std::wstring(L"SPC") : s);
    return;
  }
  if (single) {
    handleKey(s == L" " ? std::wstring(L"SPC") : s);
    return;
  }
  clearMessage();
  if (!minibufferSelected() && !impl_->dispatcher.pending()) {
    if (auto cells = current().cells; cells && cells->text(*this, s)) return;
  }
  runCommand(L"self-insert-command", std::nullopt, s);
}

// ================================================================ ミニバッファ

bool Editor::minibufferActive() const { return impl_->mb.has_value(); }

std::wstring Editor::minibufferInput() const {
  auto it = impl_->buffers.find(impl_->minibufferId);
  return it == impl_->buffers.end() ? std::wstring() : it->second->allText();
}

void Editor::setMinibufferInput(const std::wstring& s) {
  Buffer* m = buffer(BufferId{impl_->minibufferId});
  if (!m) return;
  m->setContent(s);
  m->setPoint(m->size());
  dirty = true;
}

void Editor::read(MinibufferRequest r) {
  if (impl_->mb) throw NemError(L"Command attempted to use minibuffer while in minibuffer");
  if (!impl_->minibufferId || !buffer(BufferId{impl_->minibufferId})) {
    Buffer& m = createBuffer(L" *Minibuf*");
    m.isMinibuffer = true;
    m.internal = true;
    impl_->minibufferId = m.id.v;
  }
  Buffer* m = buffer(BufferId{impl_->minibufferId});
  m->directory = working().directory;
  impl_->mb = std::move(r);
  impl_->mbAway = false;
  impl_->mbOrigin = selectedWindow().id;
  impl_->mbNotice.clear();
  impl_->mbHistoryIndex = -1;
  setMinibufferInput(impl_->mb->initial);
  clearMessage();
}

void Editor::closeCompletions() {
  Editor& ed = *this;
  auto& impl = *impl_;
  Buffer* c = ed.findBuffer(L"*Completions*");
  if (impl.completionWindow.v) {
    if (Window* w = ed.window(impl.completionWindow)) ed.deleteWindow(*w);
    impl.completionWindow = {};
  }
  if (c) ed.killBuffer(c->id);
}

bool Editor::minibufferSelected() const { return impl_->mb.has_value() && !impl_->mbAway; }

// ほかの窓へ移ったまま閉じる時は、開く前の窓へ戻る（無くなっていればそのまま）
void Editor::returnFromMinibuffer() {
  if (!impl_->mbAway) return;
  if (window(impl_->mbOrigin)) selectWindow(impl_->mbOrigin);
  impl_->mbAway = false;
  dirty = true;
}

// ミニバッファの窓からほかの窓へ移る。閉じた時に戻る窓は、移った先になる（concepts.md §7・nem.mac の selectWindow）
void Editor::leaveMinibuffer(WindowId to) {
  if (!minibufferSelected()) return;
  impl_->mbOrigin = to;
  impl_->mbAway = true;
}

void Editor::selectMinibuffer() {
  if (impl_->mb) returnFromMinibuffer();
}

// ミニバッファを開いている間の C-x o: 窓の順の最後にミニバッファの窓がある輪を回る
void Editor::otherWindow(long long count) {
  Frame& f = currentFrame();
  const long long windows = static_cast<long long>(f.windows.size());
  long long i = 0;
  while (f.windows[static_cast<std::size_t>(i)]->id != f.selected) ++i;
  const bool open = impl_->mb.has_value();
  const long long n = windows + (open ? 1 : 0);
  if (open && !impl_->mbAway) i = windows;
  i = ((i + count) % n + n) % n;
  if (i == windows) {
    returnFromMinibuffer();
  } else {
    leaveMinibuffer(f.windows[static_cast<std::size_t>(i)]->id);
    selectWindow(f.windows[static_cast<std::size_t>(i)]->id);
  }
  dirty = true;
}

void Editor::abortMinibuffer() {
  if (!impl_->mb) return;
  auto cancel = impl_->mb->cancel;
  returnFromMinibuffer();
  impl_->mb.reset();
  impl_->mbNotice.clear();
  closeCompletions();
  if (cancel) cancel();
  dirty = true;
}

void Editor::exitMinibuffer() {
  if (!impl_->mb) return;
  std::wstring input = minibufferInput();
  MinibufferRequest& r = *impl_->mb;
  if (input.empty() && r.defaultToFirst && r.complete) {
    auto c = r.complete(L"");
    if (!c.empty()) input = c.front();
  }
  if (r.requireMatch && r.complete) {
    auto c = r.complete(input);
    if (std::find(c.begin(), c.end(), input) == c.end()) {
      if (c.size() == 1) {
        input = c.front();
      } else {
        impl_->mbNotice = L" [No match]";
        dirty = true;
        return;
      }
    }
  }
  if (!r.history.empty() && !input.empty() && !r.secret) {
    auto& h = impl_->history[r.history];
    std::erase(h, input);
    h.push_back(input);
    if (h.size() > 100) h.erase(h.begin());
    if (onHistoryAdded) onHistoryAdded();
  }
  auto done = r.done;
  returnFromMinibuffer();
  impl_->mb.reset();
  impl_->mbNotice.clear();
  closeCompletions();
  if (done) {
    if (impl_->runDepth > 0) {
      impl_->deferred.push_back([done, input] { done(input); });
    } else {
      done(input);
    }
  }
  dirty = true;
}

std::map<std::wstring, std::vector<std::wstring>>& Editor::minibufferHistories() { return impl_->history; }

void Editor::minibufferHistory(int delta) {
  if (!impl_->mb || impl_->mb->history.empty()) return;
  auto& h = impl_->history[impl_->mb->history];
  if (impl_->mbHistoryIndex == -1) impl_->mbHistorySaved = minibufferInput();
  int i = impl_->mbHistoryIndex - delta;  // delta < 0 が前の入力
  if (i < -1) {
    impl_->mbNotice = L" [End of history]";
    return;
  }
  if (i >= static_cast<int>(h.size())) {
    impl_->mbNotice = L" [Beginning of history]";
    return;
  }
  impl_->mbHistoryIndex = i;
  setMinibufferInput(i == -1 ? impl_->mbHistorySaved : h[h.size() - 1 - static_cast<std::size_t>(i)]);
}

static std::wstring commonPrefix(const std::vector<std::wstring>& v) {
  std::wstring p = v.front();
  for (const auto& s : v) {
    std::size_t n = 0;
    while (n < p.size() && n < s.size() && p[n] == s[n]) ++n;
    p.resize(n);
  }
  return p;
}

void Editor::minibufferComplete(bool word) {
  if (!impl_->mb) return;
  if (!impl_->mb->complete) {
    if (word) insertText(L" ");
    return;
  }
  const std::wstring input = minibufferInput();
  std::vector<std::wstring> c = impl_->mb->complete(input);
  dirty = true;
  if (c.empty()) {
    impl_->mbNotice = L" [No match]";
    return;
  }
  std::wstring p = commonPrefix(c);
  if (word && p.size() > input.size()) {
    // 1 語ぶんだけ伸ばす
    std::size_t i = input.size() + 1;
    while (i < p.size() && p[i - 1] != L'-') ++i;
    p.resize(i);
  }
  if (p.size() > input.size()) {
    setMinibufferInput(p);
    if (c.size() == 1) impl_->mbNotice = L" [Sole completion]";
    return;
  }
  if (c.size() == 1) {
    if (c.front() != input) setMinibufferInput(c.front());
    impl_->mbNotice = L" [Sole completion]";
    return;
  }
  if (std::find(c.begin(), c.end(), input) != c.end()) impl_->mbNotice = L" [Complete, but not unique]";
  // *Completions*
  std::vector<std::wstring> shown = c;
  if (impl_->mb->completingFiles) {
    for (auto& s : shown) {
      const std::size_t end = (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) ? s.size() - 1 : s.size();
      const std::size_t slash = s.find_last_of(L"\\/", end ? end - 1 : 0);
      if (slash != std::wstring::npos) s = s.substr(slash + 1);
    }
  }
  std::size_t longest = 0;
  for (const auto& s : shown) longest = std::max(longest, s.size());
  const int width = static_cast<int>(longest) + 2;
  const int columns = std::clamp(currentFrame().cols / std::max(1, width), 1, 4);
  std::wstring text = std::to_wstring(shown.size()) + L" possible completions:\n";
  for (std::size_t i = 0; i < shown.size(); ++i) {
    text += shown[i];
    if ((i + 1) % static_cast<std::size_t>(columns) == 0 || i + 1 == shown.size()) text += L"\n";
    else text += std::wstring(static_cast<std::size_t>(width) - shown[i].size(), L' ');
  }
  Buffer& b = getOrCreate(L"*Completions*");
  b.setContent(text);
  if (modes_.findMajor(L"completion-list-mode")) setMajorMode(b, L"completion-list-mode");
  if (!windowShowing(b.id)) {
    const std::size_t before = currentFrame().windows.size();
    Window& w = displayBuffer(b);
    if (currentFrame().windows.size() > before) impl_->completionWindow = w.id;
  }
}

// ---- 補完の元

static std::vector<std::wstring> matching(const std::vector<std::wstring>& all, const std::wstring& input) {
  std::vector<std::wstring> r;
  for (const auto& s : all)
    if (s.compare(0, input.size(), input) == 0) r.push_back(s);
  return r;
}

Completer Editor::listCompleter(std::vector<std::wstring> all) {
  return [all = std::move(all)](const std::wstring& input) { return matching(all, input); };
}

Completer Editor::commandCompleter() {
  return [this](const std::wstring& input) {
    std::vector<std::wstring> all = commands_.names();
    return matching(all, input);
  };
}

Completer Editor::bufferCompleter() {
  return [this](const std::wstring& input) {
    std::vector<std::wstring> all;
    for (Buffer* b : bufferList()) all.push_back(b->name);
    std::sort(all.begin(), all.end());
    return matching(all, input);
  };
}

Completer Editor::fileCompleter() {
  const std::wstring base = working().directory;
  return [base](const std::wstring& rawInput) {
    std::vector<std::wstring> r;
    const std::wstring input = substituteTypedPath(rawInput);
    const std::size_t slash = input.find_last_of(L"\\/");
    const std::wstring dir = slash == std::wstring::npos ? std::wstring() : input.substr(0, slash + 1);
    const std::wstring leaf = slash == std::wstring::npos ? input : input.substr(slash + 1);
    const std::wstring abs = absolutePath(dir.empty() ? L"." : dir, base);
    for (const auto& [name, isDir] : listDirectory(abs)) {
      if (name.size() < leaf.size()) continue;
      if (CompareStringOrdinal(name.c_str(), static_cast<int>(leaf.size()), leaf.c_str(), static_cast<int>(leaf.size()), TRUE) != CSTR_EQUAL) continue;
      r.push_back(dir + leaf + name.substr(leaf.size()) + (isDir ? L"\\" : L""));
    }
    std::sort(r.begin(), r.end());
    return r;
  };
}

// ---- 1 文字の読み取り・y/n

namespace {
class OneChar final : public KeyReader {
 public:
  OneChar(std::wstring p, std::function<void(const std::wstring&)> done) : prompt_(std::move(p)), done_(std::move(done)) {}
  bool onKey(Editor& ed, const std::wstring& key) override {
    auto keep = done_;
    ed.popReader(this);
    if (key == L"C-g") {
      ed.message(L"Quit");
      return true;
    }
    keep(key);
    return true;
  }
  std::wstring prompt() const override { return prompt_; }

 private:
  std::wstring prompt_;
  std::function<void(const std::wstring&)> done_;
};

class YesNoKey final : public KeyReader {
 public:
  YesNoKey(std::wstring p, std::function<void(bool)> done) : prompt_(std::move(p)), done_(std::move(done)) { wantsASCII = true; }
  bool onKey(Editor& ed, const std::wstring& key) override {
    if (key == L"y" || key == L"SPC" || key == L"n" || key == L"DEL") {
      auto keep = done_;
      const bool yes = key == L"y" || key == L"SPC";
      ed.popReader(this);
      keep(yes);
    } else if (key == L"C-g") {
      ed.popReader(this);
      ed.message(L"Quit");
    } else {
      ed.message(L"Please answer y or n.");
    }
    return true;
  }
  std::wstring prompt() const override { return prompt_ + L"(y or n) "; }

 private:
  std::wstring prompt_;
  std::function<void(bool)> done_;
};
}  // namespace

void Editor::readChar(const std::wstring& prompt, std::function<void(const std::wstring&)> done) {
  clearMessage();
  pushReader(std::make_shared<OneChar>(prompt, std::move(done)));
}

void Editor::yOrN(const std::wstring& prompt, std::function<void(bool)> done) {
  clearMessage();
  pushReader(std::make_shared<YesNoKey>(prompt, std::move(done)));
}

void Editor::yesOrNo(const std::wstring& prompt, std::function<void(bool)> done) {
  MinibufferRequest r;
  r.prompt = prompt + L"(yes or no) ";
  r.asciiOnly = true;
  r.done = [this, prompt, done](const std::wstring& in) {
    if (in == L"yes") done(true);
    else if (in == L"no") done(false);
    else {
      message(L"Please answer yes or no.");
      yesOrNo(prompt, done);
    }
  };
  read(std::move(r));
}

}  // namespace nem::core
