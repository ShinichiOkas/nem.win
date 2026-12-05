// 打鍵の流れ（keys.md §2・§4・§5）・コマンドの実行（commands.md §5・§6）・ミニバッファと補完（concepts §9）・読み取り。
#include <windows.h>

#include <algorithm>

#include "EditorImpl.h"

namespace nem::core {

// ================================================================ コマンドの実行

void Editor::runCommand(const std::wstring& requested, std::optional<long long> prefix, const std::optional<std::wstring>& typed,
                        const std::optional<std::wstring>& eventKey) {
  // 端末の char モードの貼り付け（terminal.md §6.2 の 5）は yank の本体が解決する（呼び口が名前を差し替えない。AD-1）
  const std::wstring& name = requested;
  const std::optional<long long> saved = prefix_;
  const bool savedRaw = impl_->rawCU;
  prefix_ = prefix;
  impl_->rawCU = prefix && impl_->pendingRawCU;
  impl_->pendingRawCU = false;
  thisCommand_.clear();
  if (impl_->runDepth == 0) ++runSerial_;
  const unsigned long long serial = runSerial_;
  ++impl_->runDepth;
  try {
    commands_.run(name, prefix, typed, nullptr, eventKey);
  } catch (const NemError& e) {
    message(e.message);
    beep();
    if (onCommandError) onCommandError(serial);
  } catch (const std::exception& e) {
    message(name + L": " + utf8ToWide(e.what()));
    beep();
    if (onCommandError) onCommandError(serial);
  }
  --impl_->runDepth;
  prefix_ = saved;
  impl_->rawCU = savedRaw;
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
      if (onCommandError) onCommandError(serial);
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

// 値が後で届く呼び出し（S-29。外の口・M-x ai のツール）。call-command で包まれていれば中の名前で見る。
bool Editor::callAsync(const std::wstring& name, const Value& args, AsyncDone done) {
  std::wstring target = name;
  Value targetArgs = args;
  if (name == L"call-command") {
    const Value* n = args.get(L"name");
    const Value* a = args.get(L"args");
    if (!n || !n->isString() || n->s == L"call-command") return false;  // 誤りは同期の呼び出しが同じ文で出す
    target = n->s;
    targetArgs = a && a->isObject() ? *a : Value::obj();
  }
  Command* c = commands_.findMutable(target);
  if (!c || !c->implemented || !c->startAsync) return false;
  CallContext ctx;
  ctx.args = commands_.checkArguments(*c, targetArgs);  // 検査の誤りは投げる（同期の呼び出しと同じ文）
  const bool started = c->startAsync(ctx, std::move(done));
  dirty = true;
  return started;
}

void Editor::insertText(const std::wstring& text, long long count) {
  Buffer& b = working();
  // 前置引数の分は 1 回で入れて、electric は打った 1 文字で 1 回だけ見る（nem.mac の self-insert-command）
  std::wstring all;
  for (long long i = 0; i < count; ++i) all += text;
  if (!all.empty()) b.insertAtPoint(all);
  if (!b.isMinibuffer && graphemeCountOne(text) && modes_.isElectric(b.id, text, [&] { return b.lineText(b.currentLine()); }))
    indentLine(b, b.currentLine());
}

// 外で書き換わったファイルの確かめの判定（入口 ⑴〔コマンドの実行の手順〕と ⑵〔バッファの書き換えの直前〕が共有する。files-state §3.3）。
// 対象はファイルを訪れていて、まだ変更の印が立っていないバッファ。y と答えた書き換えの間（supersessionApproved）は問わない。
bool Editor::supersessionThreat(Buffer& b) {
  if (b.isMinibuffer || !b.file.path || b.modified() || b.file.lastWrite == 0) return false;
  if (impl_->supersessionApproved == b.id.v) return false;  // y と答えた書き換えの続き
  if (!modifiedOutside(b.file)) return false;
  if (b.file.approvedWrite != 0) {  // y と答えた書き換えの続き（query-replace の置換など）。ファイルがまた書き換わって時刻が変われば、また問う
    const auto t = lastWriteTime(*b.file.path);
    if (t && *t == b.file.approvedWrite) return false;
  }
  // 中身が同じなら問わない（Emacs の userlock--check-content-unchanged。時刻だけ覚え直す）
  try {
    const LoadResult r = loadFile(*b.file.path, b.file.coding.encoding);
    if (r.existed && r.text == b.allText()) {
      b.file.lastWrite = r.lastWrite;
      return false;
    }
  } catch (const NemError&) {
  }
  return true;
}

void Editor::installExecuteHooks() {
  Editor* e = this;
  commands_.hooks.readOnlyBufferName = [e]() -> std::optional<std::wstring> {
    Buffer& b = e->working();
    if (b.readOnly()) return b.name;
    return std::nullopt;
  };
  // 訪れているバッファの最初の編集の前の確かめ（Emacs の prepare_to_modify_buffer → lock_file → ask-user-about-supersession-threat。S-37 第 2 段）。
  // 書き換えるコマンドの共通の入口（CommandRegistry::execute）に 1 か所。編集のコマンドごとには書かない。
  // 開いた・保存した後に外で書き換わっていて（かつ中身がバッファと違い）、まだ変更していないバッファだけ。
  commands_.hooks.supersession = [e](const Command&, bool askable, std::function<void()> resume) -> bool {
    Buffer& b = e->working();
    if (!e->supersessionThreat(b)) return false;
    if (!askable) throw NemError(fileNameOf(*b.file.path) + L" changed on disk; edit not confirmed");  // 問えない呼び出し（JS・外の口・マクロの再生）
    e->askSupersession(b.id, std::move(resume));
    return true;
  };
  commands_.hooks.undoBoundary = [e](const std::wstring& name) {
    Buffer& b = e->working();
    e->impl_->versionBeforeBody = b.text.version();
    e->impl_->bufferBeforeBody = b.id.v;
    // 続けて打った字・続けて消した字は 1 回の取り消しにまとめる（concepts §6.1。直前が同じ名前なら区切らない。
    // 1 つの束は 20 コマンドまで。Emacs の amalgamating-undo-limit の既定）
    constexpr int kAmalgamatingUndoLimit = 20;
    const bool joins = name == L"self-insert-command" || name == L"delete-char" || name == L"delete-backward-char";
    if (joins && e->lastCommand_ == name && e->impl_->amalgamated < kAmalgamatingUndoLimit) {
      ++e->impl_->amalgamated;
      return;
    }
    e->impl_->amalgamated = joins ? 1 : 0;
    if (name != L"undo") b.text.undoBoundary();
  };
  commands_.hooks.afterBody = [e](const std::wstring&) {
    if (Buffer* b = e->buffer(BufferId{e->impl_->bufferBeforeBody}))
      if (!b->cells && b->text.version() != e->impl_->versionBeforeBody) b->markActive = false;  // 端末の写しは書き換えに数えない
  };
  commands_.hooks.afterSuccess = [e](const std::wstring& name) {
    for (const wchar_t* edit : {L"self-insert-command", L"newline", L"delete-char", L"delete-backward-char", L"yank", L"insert",
                                L"kill-line", L"kill-word", L"backward-kill-word", L"undo", L"open-line", L"delete-region"})
      if (name == edit) e->working().markActive = false;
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
  impl_->valueReaders.clear();
  while (!impl_->keyStates.empty()) {  // キー状態（isearch など）も外す（結果の確定・記録はしない）
    auto s = impl_->keyStates.back();
    impl_->keyStates.pop_back();
    s->onLeave(*this);
  }
  current().markActive = false;
  // 閉じるのはミニバッファの窓を選んでいる時だけ（keys.md §8.1。*Completions* を読んでいる間の C-g は Quit だけ）
  if (minibufferSelected()) abortMinibuffer();
  message(L"Quit");
  beep();
}

void Editor::pushKeyValueReader(std::shared_ptr<KeyValueReader> r) {
  impl_->valueReaders.push_back(std::move(r));
  dirty = true;
}
void Editor::popKeyValueReader(KeyValueReader* r) {
  for (auto it = impl_->valueReaders.begin(); it != impl_->valueReaders.end(); ++it) {
    if (it->get() == r) {
      impl_->valueReaders.erase(it);
      dirty = true;
      return;
    }
  }
}

void Editor::afterCommand(std::function<void()> fn) {
  if (impl_->runDepth > 0) impl_->deferred.push_back(std::move(fn));
  else fn();
}

void Editor::pushKeyState(std::shared_ptr<KeyState> s, const std::wstring& entryKey) {
  // 登録簿のキーマップに仮のキー名 `<repeat-key>` の割り当てがあれば、状態の間だけ、それを入ったキーに解いた写しに差し替える（キー名はコアに書かない。
  // 割り当て先のコマンドは bindings.js の宣言）。入ったキーが無ければ `<repeat-key>` はどのキーにも当たらない
  const std::wstring name = s->keymapName();
  if (const Keymap* src = keymaps_.find(name)) {
    if (auto resolved = src->withEntryKey(entryKey.empty() ? impl_->lastEvent : entryKey)) keymaps_.setStateKeymap(name, std::move(resolved));
  }
  impl_->keyStates.push_back(std::move(s));
  dirty = true;
}

void Editor::popKeyState(KeyState* s) {
  for (auto it = impl_->keyStates.begin(); it != impl_->keyStates.end(); ++it) {
    if (it->get() == s) {
      auto keep = *it;
      impl_->keyStates.erase(it);
      const std::wstring name = keep->keymapName();
      if (std::none_of(impl_->keyStates.begin(), impl_->keyStates.end(), [&](const auto& o) { return o->keymapName() == name; }))
        keymaps_.clearStateKeymap(name);
      keep->onLeave(*this);
      dirty = true;
      return;
    }
  }
}

std::shared_ptr<KeyState> Editor::topKeyState() const { return impl_->keyStates.empty() ? nullptr : impl_->keyStates.back(); }

const std::wstring& Editor::lastCommandEvent() const { return impl_->lastEvent; }

std::size_t Editor::lastCommandKeyCount() const { return impl_->lastSeqLen ? impl_->lastSeqLen : (impl_->lastEvent.empty() ? 0 : 1); }

void Editor::handleKey(const std::wstring& rawKey) { dispatchKey(rawKey); }
void Editor::unreadKey(const std::wstring& rawKey) { dispatchKey(rawKey); }

void Editor::dispatchKey(const std::wstring& rawKey) {
  const std::wstring k = key::normalize(rawKey);
  dirty = true;
  // ---- 1 打を値として読む入力待ち（read-char・read-key-sequence）: キーの意味を決めず、1 打を値として渡す。
  // 中断（C-g）はここ 1 か所で、鍵の層の判定（key::isQuitKey）で扱う。キー状態（検索中など）より先に取る: describe-key の次の 1 打は、
  // 状態を働かせずに、状態のキーマップも引いて答える（features §15・ad1-commands §5.1）
  if (!impl_->valueReaders.empty()) {
    auto r = impl_->valueReaders.back();
    if (key::isQuitKey(k)) {
      popKeyValueReader(r.get());
      message(L"Quit");
      return;
    }
    try {
      r->take(*this, k);
    } catch (const NemError& e) {
      message(e.message);
    }
    return;
  }
  // ---- キー状態（引き順の 0 番。ad1-commands §5.1）: 状態のキーマップに割り当てがあれば、そのコマンドを呼ぶ。
  // 無いキーは、状態を終えて、そのキーを普通に処理する（exit-and-process）。前置引数だけは状態を保つ（isearch-allow-prefix）
  // 状態が積み重なっていても（前置引数の入力の下に isearch など）、上から順に引く。割り当ての無い状態は終えて、下の状態で同じキーをもう一度引く
  std::shared_ptr<KeyState> state = topKeyState();
  while (state && !impl_->dispatcher.pending()) {
    bool bound = false;
    if (const Keymap* m = keymaps_.find(state->keymapName())) {
      const Keymap::WhenFn* when = keymaps_.keyWhen ? &keymaps_.keyWhen : nullptr;
      bound = m->lookup({k}, when).kind != Keymap::Kind::None;
      if (!bound && key::isEscapeKey(k)) bound = m->hasMetaBindings();  // ESC は Meta の前置き（keys §4.3）: 状態のキーマップに M-… があれば ESC x も状態で引く
    }
    if (!bound && !state->printingCommand().empty() && key::eventText(k)) bound = true;  // 文字キーの暗黙の割り当て
    if (bound || state->passesThrough()) break;  // 再帰編集の状態は、割り当ての無いキーを終えずに普通に処理する
    if (const std::wstring fallback = state->defaultCommand(); !fallback.empty()) {  // 割り当ての無いキーの既定のコマンド（y-or-n-p）
      impl_->lastEvent = k;
      runCommand(fallback);
      impl_->lastEvent.clear();
      return;
    }
    if (state->allowsPrefix()) {  // 前置引数のコマンドに当たるキーは状態を終えず、前置引数だけ積む（isearch-allow-prefix）
      KeymapStack outer = modes_.keymapStack(current().id, minibufferSelected());
      outer.keyState = nullptr;
      outer.keyStatePrinting.clear();
      const Keymap::Lookup hit = resolveKey(outer, {k});
      if (hit.kind == Keymap::Kind::Command && CommandRegistry::isPrefixCommand(hit.command)) {
        clearMessage();
        impl_->lastEvent = k;
        runCommand(hit.command);
        impl_->lastEvent.clear();
        return;
      }
    }
    state->exitAndProcess(*this);
    popKeyState(state.get());
    state = topKeyState();
  }
  const bool midSequence = impl_->dispatcher.pending();
  if (!midSequence) {
    clearMessage();
    if (impl_->mb) impl_->mbNotice.clear();
    lastKeys.clear();
  }
  if (!state) {
    // 端末の char モード: エディタが取るキー（terminal-char の割り当て・Pass の印）以外は端末へ送るコマンドを走らせる
    if (!midSequence && !impl_->prefixActive && !minibufferSelected() && handleCharModeKey(k)) return;
  }
  lastKeys.push_back(k);
  const KeymapStack stack = modes_.keymapStack(current().id, minibufferSelected());  // キー状態・ミニバッファ（補完の問いは minibuffer-completion）・全体まで
  const KeyDispatcher::Outcome o = impl_->dispatcher.feed(k, stack);
  // ESC で始まった列（ESC x → M-x）が状態のキーマップの外のコマンドに当たったら、状態を終えてから普通に処理する（exit-and-process）
  if (o.kind == KeyDispatcher::Kind::Command || o.kind == KeyDispatcher::Kind::Undefined) {
    if (auto top = topKeyState(); top && o.sequence.size() >= 1) {
      const Keymap* sm = keymaps_.find(top->keymapName());
      const Keymap::WhenFn* when = keymaps_.keyWhen ? &keymaps_.keyWhen : nullptr;
      const Keymap::Lookup own = sm ? sm->lookup(o.sequence, when) : Keymap::Lookup{};
      const bool fromState = own.kind == Keymap::Kind::Command && own.command == o.command;
      if (!fromState && o.kind == KeyDispatcher::Kind::Command) {
        top->exitAndProcess(*this);
        popKeyState(top.get());
      }
    }
  }
  std::optional<long long> prefix;
  auto takePrefix = [&] {
    impl_->pendingRawCU = impl_->prefixActive && !impl_->prefixHasDigits && !impl_->prefixNegative && impl_->prefixValue == 4;
    if (!impl_->prefixActive) return;
    long long v = impl_->prefixValue;
    if (impl_->prefixNegative) v = impl_->prefixHasDigits ? -v : -1;
    prefix = v;
    impl_->prefixActive = false;
    clearMessage();
  };
  switch (o.kind) {
    case KeyDispatcher::Kind::Prefix:
      echoKeystrokes(impl_->prefixActive ? impl_->prefixEcho + L" " + o.echo : o.echo);
      break;
    case KeyDispatcher::Kind::Command:
      clearMessage();
      if (!CommandRegistry::isPrefixCommand(o.command)) takePrefix();  // 前置引数のコマンドは、打ちかけの前置引数を消費せず変える
      impl_->lastEvent = o.sequence.empty() ? k : o.sequence.back();
      impl_->lastSeqLen = o.sequence.empty() ? 1 : o.sequence.size();
      runCommand(o.command, prefix);
      impl_->lastEvent.clear();
      impl_->lastSeqLen = 0;
      break;
    case KeyDispatcher::Kind::SelfInsert:
      takePrefix();
      impl_->lastEvent = o.sequence.empty() ? k : o.sequence.back();
      runCommand(o.command, prefix, o.text);  // 通常は self-insert-command。キー状態の中は、その状態の文字のコマンド
      impl_->lastEvent.clear();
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

bool Editor::handleCharModeKey(const std::wstring& k) {
  auto cells = current().cells;
  if (!cells) return false;
  const auto in = cells->charInput();
  if (!in) return false;
  const Keymap* m = keymaps_.find(in->keymap);
  if (!m) return false;  // キーマップが無ければエディタが取る（エディタへ戻るキーを失わない）
  const Keymap::WhenFn* when = keymaps_.keyWhen ? &keymaps_.keyWhen : nullptr;
  if (m->lookup({k}, when).kind != Keymap::Kind::None) return false;  // 割り当て・Pass の印はキー引きへ（terminal-char が terminal の前）
  impl_->lastEvent = k;
  if (auto t = key::insertedText(k); t && !t->empty()) runCommand(in->textCommand, std::nullopt, *t);
  else runCommand(in->keyCommand, std::nullopt, std::nullopt, k);
  impl_->lastEvent.clear();
  return true;
}

bool Editor::keyWhenHolds(const std::wstring& when) const {
  if (when == L"prefix-not-integer") return !(impl_->prefixActive && impl_->prefixHasDigits);
  return true;
}

std::optional<long long> Editor::consumePendingPrefix() {
  if (!impl_->prefixActive) return std::nullopt;
  impl_->pendingRawCU = !impl_->prefixHasDigits && !impl_->prefixNegative && impl_->prefixValue == 4;
  long long v = impl_->prefixValue;
  if (impl_->prefixNegative) v = impl_->prefixHasDigits ? -v : -1;
  impl_->prefixActive = false;
  endPrefixInput();  // 前置引数の入力は終わった（外から取り出された）
  clearMessage();
  return v;
}

bool Editor::prefixArgumentIsUniversalOnce() const { return impl_->rawCU; }

bool Editor::graphemeCountOne(const std::wstring& s) { return text::graphemeCount(s) == 1; }

void Editor::handleText(const std::wstring& s) {
  if (s.empty()) return;
  dirty = true;
  // 1 文字は打鍵と同じに扱う（前置き・C-u の途中・読み取りの途中）
  // 打鍵として扱うのは 1 つの字（1 コードポイント）。国旗・結合文字などの 1 書記素は文字列として入れる
  const bool single = s.size() == 1 || (s.size() == 2 && IS_HIGH_SURROGATE(s[0]) && IS_LOW_SURROGATE(s[1]));
  // 1 打を値として読む入力待ちは、キー状態より先に、確定した文字列（2 文字以上）もそのまま値として受ける（dispatchKey と同じ順。
  // 状態の間に積んだ読み取りでも、状態が外れたあとでも、読み取りが先）。1 文字は下の dispatchKey が読み取りへキー名で渡す
  if (!single && !impl_->valueReaders.empty()) {
    auto r = impl_->valueReaders.back();
    r->take(*this, s);
    return;
  }
  // 状態が積み重なっていれば（前置引数の入力の下に isearch など）、上から順に: 文字のコマンドを持つ状態はそれを呼び、
  // 既定のコマンドのある状態は質問を続け、ほかは終えて下の状態へ
  while (auto state = (single ? nullptr : topKeyState())) {
    if (state->passesThrough()) break;  // 再帰編集の間は、確定列もそのまま入れる
    if (!state->printingCommand().empty()) {  // IME の確定列: 状態の文字のコマンド（文字キーと同じ暗黙の割り当て。§5.1）
      impl_->dispatcher.reset();
      clearMessage();
      runCommand(state->printingCommand(), consumePendingPrefix(), s);
      return;
    }
    if (const std::wstring fallback = state->defaultCommand(); !fallback.empty()) {  // 既定のコマンドのある状態（y-or-n-p）は質問を続ける
      impl_->dispatcher.reset();
      runCommand(fallback);
      return;
    }
    state->exitAndProcess(*this);  // 文字のコマンドの無い状態は、終えてから普通に入れる
    popKeyState(state.get());
  }
  if (single) {
    dispatchKey(key::fromText(s));  // 1 文字は打鍵と同じ入口（文字→キー名の翻訳は鍵の層）
    return;
  }
  // 2 文字以上の確定（日本語の変換の結果）は、打ちかけのキー列を捨てて入れる（keys §2.4 の 2）
  impl_->dispatcher.reset();
  clearMessage();
  if (!minibufferSelected()) {  // 端末の char モード: IME の確定列は端末へ送るコマンド（文字のコマンド）へ
    if (auto cells = current().cells; cells) {
      if (auto in = cells->charInput(); in && keymaps_.find(in->keymap)) {
        runCommand(in->textCommand, std::nullopt, s);
        return;
      }
    }
  }
  std::optional<long long> prefix;
  if (impl_->prefixActive) {
    prefix = impl_->prefixNegative ? (impl_->prefixHasDigits ? -impl_->prefixValue : -1) : impl_->prefixValue;
    impl_->prefixActive = false;
  }
  runCommand(L"self-insert-command", prefix, s);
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

// 空白で補完する問い（コマンド名・設定項目の名前）か。SPC・? は補完（keys §2.4 の 4）。キーは minibuffer-completion のキーマップが引く（ad1-commands §5.1）
bool Editor::minibufferSpaceCompletes() const { return impl_->mb.has_value() && impl_->mb->complete && impl_->mb->spaceCompletes; }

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
  if (impl_->mb->history.empty() && !impl_->mb->secret) impl_->mb->history = L"minibuffer";  // 指定の無い問いの履歴（concepts §9.3）
  impl_->mbAway = false;
  impl_->mbOrigin = selectedWindow().id;
  impl_->mbNotice.clear();
  impl_->mbHistoryIndex = -1;
  setMinibufferInput(impl_->mb->initial);
  clearMessage();
}

// 一覧を出す前の窓に戻す（分けた窓は閉じる・借りた窓は元のバッファ）。どの窓にも出ていなければ *Completions* は消す
void Editor::closeCompletions() {
  Buffer* c = findBuffer(L"*Completions*");
  if (impl_->completionWindow.v) {
    if (Window* w = window(impl_->completionWindow)) deleteWindow(*w);
    impl_->completionWindow = {};
  }
  if (impl_->completionBorrowed.v) {
    Window* w = window(impl_->completionBorrowed);
    Buffer* back = buffer(BufferId{impl_->completionBorrowedFrom});
    if (w && back && c && w->buffer == c->id) showInWindow(*w, *back);
    impl_->completionBorrowed = {};
  }
  if (!c) return;
  for (Frame* f : frameList())
    for (auto& w : f->windows)
      if (w->buffer == c->id) return;
  killBuffer(c->id);
}

bool Editor::minibufferSelected() const { return impl_->mb.has_value() && !impl_->mbAway; }

bool Editor::minibufferInFrame(FrameId id) const {
  if (!impl_->mb) return false;
  for (auto& f : impl_->frames)
    if (f->id == id)
      for (auto& w : f->windows)
        if (w->id == impl_->mbOrigin) return true;
  return false;
}

void Editor::leaveTransientInput() {
  impl_->dispatcher.reset();
  impl_->valueReaders.clear();
  while (!impl_->keyStates.empty()) {
    auto s = impl_->keyStates.back();
    impl_->keyStates.pop_back();
    s->onLeave(*this);
  }
  if (impl_->mb) {
    abortMinibuffer();
    message(L"Quit");
  }
}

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

static bool sameText(const std::wstring& a, const std::wstring& b, bool ignoreCase) {
  return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()), ignoreCase ? TRUE : FALSE) == CSTR_EQUAL;
}

static std::wstring commonPrefix(const std::vector<std::wstring>& v, bool ignoreCase) {
  std::wstring p = v.front();
  for (const auto& s : v) {
    std::size_t n = 0;
    while (n < p.size() && n < s.size() && sameText(p.substr(n, 1), s.substr(n, 1), ignoreCase)) ++n;
    p.resize(n);
  }
  return p;
}

void Editor::exitMinibuffer() {
  if (!impl_->mb) return;
  std::wstring input = minibufferInput();
  MinibufferRequest& r = *impl_->mb;
  if (input.empty() && r.defaultToFirst && r.complete) {
    auto c = r.complete(L"");
    if (!c.empty()) input = c.front();
  }
  // 一致を要る表: 一致か空なら確定。そうでなければ補完して、唯一に決まれば確定（concepts §9.2）
  if (r.requireMatch && r.complete) {
    while (!input.empty() && iswspace(input.front())) input.erase(input.begin());
    while (!input.empty() && iswspace(input.back())) input.pop_back();
    auto c = r.complete(input);
    const bool exact = std::any_of(c.begin(), c.end(), [&](const std::wstring& s) { return sameText(s, input, r.completingFiles); });
    if (!input.empty() && !exact) {
      if (c.size() == 1) {
        input = c.front();
      } else if (c.empty()) {
        impl_->mbNotice = L" [No match]";
        dirty = true;
        return;
      } else {
        const std::wstring p = commonPrefix(c, r.completingFiles);
        if (p.size() > input.size()) setMinibufferInput(p);
        impl_->mbNotice = L" [Incomplete]";
        showCompletions(c);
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
  if (!impl_->mb) return;
  if (impl_->mb->history.empty() || impl_->mb->secret) {
    impl_->mbNotice = L" [No history]";
    dirty = true;
    return;
  }
  auto& h = impl_->history[impl_->mb->history];
  int i = impl_->mbHistoryIndex - delta;  // -1 は打ちかけの入力。delta < 0 が前の入力
  dirty = true;
  if (i < -1) {
    impl_->mbNotice = L" [End of history; no default available]";
    return;
  }
  if (i >= static_cast<int>(h.size())) {
    impl_->mbNotice = L" [Beginning of history; no preceding item]";
    return;
  }
  if (impl_->mbHistoryIndex == -1) impl_->mbHistorySaved = minibufferInput();
  impl_->mbHistoryIndex = i;
  setMinibufferInput(i == -1 ? impl_->mbHistorySaved : h[h.size() - 1 - static_cast<std::size_t>(i)]);
}

// 候補の一覧に出す（開いたままなら作り直す）
void Editor::minibufferCompletionHelp() {
  if (!impl_->mb) return;
  dirty = true;
  if (!impl_->mb->complete) {
    impl_->mbNotice = L" [No completions]";
    return;
  }
  const std::vector<std::wstring> c = impl_->mb->complete(minibufferInput());
  if (c.empty()) impl_->mbNotice = L" [No match]";
  else showCompletions(c);
}

void Editor::minibufferComplete(bool word) {
  if (!impl_->mb) return;
  if (word && (!impl_->mb->complete || !impl_->mb->spaceCompletes)) {  // 空白で補完しない所の SPC は空白
    insertText(L" ");
    return;
  }
  dirty = true;
  if (!impl_->mb->complete) {
    impl_->mbNotice = L" [No completions]";
    return;
  }
  const std::wstring input = minibufferInput();
  std::vector<std::wstring> c = impl_->mb->complete(input);
  if (c.empty()) {
    impl_->mbNotice = L" [No match]";
    return;
  }
  const bool ignoreCase = impl_->mb->completingFiles;
  const std::wstring effectiveInput = impl_->mb->completingFiles ? substituteTypedPath(input) : input;
  const bool substituted = effectiveInput != input;
  std::wstring p = commonPrefix(c, ignoreCase);
  if (word && p.size() > effectiveInput.size()) {
    // 入力の後ろの最初の区切り（文字・数字でない字）まで
    std::size_t i = effectiveInput.size();
    while (i < p.size() && iswalnum(p[i])) ++i;
    if (i < p.size()) p.resize(i + 1);
  }
  if (p.size() > effectiveInput.size() || substituted || (c.size() == 1 && p != input)) {
    setMinibufferInput(p);
    const bool directory = !p.empty() && (p.back() == L'\\' || p.back() == L'/');
    if (c.size() == 1 && p == c.front() && !directory) impl_->mbNotice = L" [Sole completion]";
    if (findBuffer(L"*Completions*") && (impl_->completionWindow.v || impl_->completionBorrowed.v)) showCompletions(impl_->mb->complete(p));
    return;
  }
  if (c.size() == 1) {
    impl_->mbNotice = L" [Sole completion]";
    return;
  }
  if (std::any_of(c.begin(), c.end(), [&](const std::wstring& s) { return sameText(s, input, ignoreCase); }))
    impl_->mbNotice = L" [Complete, but not unique]";
  showCompletions(c);
}

// *Completions* を、ミニバッファを開いた窓とは別の窓に出す
void Editor::showCompletions(const std::vector<std::wstring>& c) {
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
  const Window* opened = window(impl_->mbOrigin);  // 列の数はミニバッファを開いた窓の幅に合わせる
  const int columns = std::clamp(((opened ? opened->rect.cols : currentFrame().cols) - 1) / std::max(1, width), 1, 4);
  std::wstring text = std::to_wstring(shown.size()) + L" possible completions:\n";
  for (std::size_t i = 0; i < shown.size(); ++i) {
    text += shown[i];
    if ((i + 1) % static_cast<std::size_t>(columns) == 0 || i + 1 == shown.size()) text += L"\n";
    else text += std::wstring(static_cast<std::size_t>(width) - shown[i].size(), L' ');
  }
  Buffer& b = getOrCreate(L"*Completions*");
  b.setContent(text);
  if (modes_.findMajor(L"completion-list-mode")) setMajorMode(b, L"completion-list-mode");
  for (auto& w : currentFrame().windows)
    if (w->buffer == b.id) {
      setWindowPoint(*w, 0);
      return;
    }
  Window* from = window(impl_->mbOrigin);
  if (!from) from = currentFrame().windows.front().get();
  if (currentFrame().windows.size() == 1) {
    try {
      Window& n = splitWindow(*from, true);
      showInWindow(n, b);
      impl_->completionWindow = n.id;
    } catch (const NemError&) {
    }
    return;
  }
  for (auto& w : currentFrame().windows)
    if (w->id != from->id) {
      impl_->completionBorrowed = w->id;
      impl_->completionBorrowedFrom = w->buffer.v;
      showInWindow(*w, b);
      return;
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
    // 実装済みのコマンドだけ（未実装は M-x の候補に出さない。commands §8）
    std::vector<std::wstring> all;
    for (const std::wstring& n : commands_.names())
      if (const Command* c = commands_.find(n); c && c->implemented) all.push_back(n);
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

Completer Editor::fileCompleter(bool directoriesOnly) {
  const std::wstring base = working().directory;
  return [base, directoriesOnly](const std::wstring& rawInput) {
    std::vector<std::wstring> r;
    const std::wstring input = substituteTypedPath(rawInput);
    if (input.size() == 1 && input.front() == L'~') {
      if (!homeDirectory().empty()) r.push_back(L"~/");
      return r;
    }
    const std::size_t slash = input.find_last_of(L"\\/");
    const std::wstring dir = slash == std::wstring::npos ? std::wstring() : input.substr(0, slash + 1);
    const std::wstring leaf = slash == std::wstring::npos ? input : input.substr(slash + 1);
    const std::wstring abs = absolutePath(dir.empty() ? L"." : dir, base);
    for (const auto& [name, isDir] : listDirectory(abs)) {
      if (name.size() < leaf.size()) continue;
      if (CompareStringOrdinal(name.c_str(), static_cast<int>(leaf.size()), leaf.c_str(), static_cast<int>(leaf.size()), TRUE) != CSTR_EQUAL) continue;
      if (!name.empty() && name.front() == L'.' && (leaf.empty() || leaf.front() != L'.')) continue;  // . の名前は . を打ったときだけ
      if (directoriesOnly && !isDir) continue;
      r.push_back(dir + name + (isDir ? L"\\" : L""));
    }
    std::sort(r.begin(), r.end(), [](const std::wstring& x, const std::wstring& y) {
      return CompareStringOrdinal(x.c_str(), static_cast<int>(x.size()), y.c_str(), static_cast<int>(y.size()), TRUE) == CSTR_LESS_THAN;
    });
    return r;
  };
}

// ---- 1 文字の読み取り・y/n

namespace {
// read-char: 次の 1 打を値として読む。キーの意味は決めない（中断の C-g は Editor が鍵の層の判定で扱う）
class OneChar final : public KeyValueReader {
 public:
  OneChar(std::wstring p, std::function<void(const std::wstring&)> done) : prompt_(std::move(p)), done_(std::move(done)) {}
  void take(Editor& ed, const std::wstring& key) override {
    auto keep = done_;
    ed.popKeyValueReader(this);
    keep(key);
  }
  std::wstring prompt() const override { return prompt_; }

 private:
  std::wstring prompt_;
  std::function<void(const std::wstring&)> done_;
};

}  // namespace

void Editor::readChar(const std::wstring& prompt, std::function<void(const std::wstring&)> done) {
  clearMessage();
  pushKeyValueReader(std::make_shared<OneChar>(prompt, std::move(done)));
}

void Editor::yesOrNo(const std::wstring& prompt, std::function<void(bool)> done) {
  MinibufferRequest r;
  r.prompt = prompt + L"(yes or no) ";
  r.asciiOnly = true;  // yes/no の答えは英字だけ（S-62。keys §7.2）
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
