// 基本のコマンド（移動・編集・キル・取り消し・窓・ファイル・バッファ・M-x・ミニバッファ）。
// 引数の宣言と doc は registry.json で登録済み（Registry.cpp）。ここは本体を implement で入れる。
#include <windows.h>

#include <algorithm>
#include <cstdlib>

#include "nem/core/Editor.h"

namespace nem::core {
namespace {

long long countOf(const CallContext& c, long long dflt = 1) { return c.integer(L"count", dflt); }

bool wordChar(const std::wstring& g) {
  if (g.empty()) return false;
  WORD type = 0;
  const wchar_t ch = g[0];
  if (IS_HIGH_SURROGATE(ch)) return true;
  if (!GetStringTypeW(CT_CTYPE1, &ch, 1, &type)) return false;
  if (type & (C1_ALPHA | C1_DIGIT)) return true;
  return (ch >= 0x3040 && ch <= 0x30FF) || (ch >= 0x4E00 && ch <= 0x9FFF);
}

std::wstring at(const Buffer& b, Pos p) { return b.substring(p, p + 1); }

Pos wordForward(const Buffer& b, Pos p) {
  const Pos n = b.size();
  while (p < n && !wordChar(at(b, p))) ++p;
  while (p < n && wordChar(at(b, p))) ++p;
  return p;
}
Pos wordBackward(const Buffer& b, Pos p) {
  while (p > 0 && !wordChar(at(b, p - 1))) --p;
  while (p > 0 && wordChar(at(b, p - 1))) --p;
  return p;
}

void moveChar(Buffer& b, long long n) {
  const Pos t = b.point() + n;
  if (t < 0) {
    b.setPoint(0);
    throw NemError(L"Beginning of buffer");
  }
  if (t > b.size()) {
    b.setPoint(b.size());
    throw NemError(L"End of buffer");
  }
  b.setPoint(t);
}

struct LineMove {
  Pos goal = 0;
};

void moveLine(Editor& ed, LineMove& st, long long n) {
  Buffer& b = ed.working();
  const LineNo line = b.currentLine();
  const std::wstring& last = ed.lastCommand();
  if (last != L"next-line" && last != L"previous-line") st.goal = b.point() - b.text.lineStart(line);
  const LineNo target = line + n;
  if (target < 0) {
    b.setPoint(0);
    throw NemError(L"Beginning of buffer");
  }
  if (target >= b.text.lineCount()) {
    b.setPoint(b.size());
    throw NemError(L"End of buffer");
  }
  b.setPoint(std::min(b.text.lineStart(target) + st.goal, b.text.lineEnd(target)));
}

void killRange(Editor& ed, Pos from, Pos to, bool before) {
  Buffer& b = ed.working();
  if (from > to) std::swap(from, to);
  const std::wstring s = b.substring(from, to);
  const bool append = ed.lastCommandWasKill();
  if (b.readOnly()) {
    if (append) ed.killAppend(s, before);
    else ed.killNew(s);
    throw NemError(L"Buffer is read-only: " + b.name);
  }
  b.erase(from, to);
  b.setPoint(from);
  if (append) ed.killAppend(s, before);
  else ed.killNew(s);
}

std::pair<Pos, Pos> requireRegion(Buffer& b) {
  auto r = b.region();
  if (!r) throw NemError(L"The mark is not set now, so there is no region");
  return *r;
}

std::wstring withSlash(std::wstring d) {
  if (!d.empty() && d.back() != L'\\' && d.back() != L'/') d += L'\\';
  return d;
}

// 戻り値の無いコマンドの形
std::function<Value(const CallContext&)> v(std::function<void(const CallContext&)> f) {
  return [f](const CallContext& c) {
    f(c);
    return Value::null();
  };
}

}  // namespace

void registerBasicCommands(Editor& ed) {
  Editor* e = &ed;
  auto line = std::make_shared<LineMove>();

  // ---------------------------------------------------------------- 挿入と削除
  ed.implement(L"self-insert-command", v([e](const CallContext& c) {
                 const std::wstring text = c.string(L"text");
                 const long long n = countOf(c);
                 for (long long i = 0; i < n; ++i) e->insertText(text);
               }));
  ed.implement(L"insert", [e](const CallContext& c) {
    Buffer& b = e->working();
    b.insertAtPoint(c.string(L"text"));
    return Value::integer(b.point());
  });
  ed.implement(L"newline", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 for (long long i = 0, n = countOf(c); i < n; ++i) {
                   b.insertAtPoint(L"\n");
                   if (!b.isMinibuffer) e->indentLine(b, b.currentLine());
                 }
               }));
  ed.implement(L"open-line", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const Pos p = b.point();
                 for (long long i = 0, n = countOf(c); i < n; ++i) b.insert(p, L"\n");
                 b.setPoint(p);
               }));
  ed.implement(L"delete-char", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long n = countOf(c);
                 const Pos p = b.point(), q = p + n;
                 if (q > b.size()) throw NemError(L"End of buffer");
                 if (q < 0) throw NemError(L"Beginning of buffer");
                 b.erase(p, q);
               }));
  ed.implement(L"delete-backward-char", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long n = countOf(c);
                 const Pos p = b.point(), q = p - n;
                 if (q > b.size()) throw NemError(L"End of buffer");
                 if (q < 0) throw NemError(L"Beginning of buffer");
                 b.erase(q, p);
               }));
  ed.implement(L"delete-region", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long s = c.integer(L"start"), t = c.integer(L"end");
                 if (s < 0 || s > b.size() || t < 0 || t > b.size()) throw NemError(L"Args out of range: " + std::to_wstring(s) + L", " + std::to_wstring(t));
                 b.erase(s, t);
               }));
  ed.implement(L"erase-buffer", v([e](const CallContext&) { e->working().erase(0, e->working().size()); }));
  ed.implement(L"indent-for-tab-command", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 if (!e->indentLine(b, b.currentLine())) b.insertAtPoint(L"\t");
               }));

  // ---------------------------------------------------------------- 移動
  ed.implement(L"forward-char", v([e](const CallContext& c) { moveChar(e->working(), countOf(c)); }));
  ed.implement(L"backward-char", v([e](const CallContext& c) { moveChar(e->working(), -countOf(c)); }));
  ed.implement(L"next-line", v([e, line](const CallContext& c) { moveLine(*e, *line, countOf(c)); }));
  ed.implement(L"previous-line", v([e, line](const CallContext& c) { moveLine(*e, *line, -countOf(c)); }));
  ed.implement(L"move-beginning-of-line", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 b.setPoint(b.text.lineStart(b.currentLine()));
               }));
  ed.implement(L"move-end-of-line", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 b.setPoint(b.text.lineEnd(b.currentLine()));
               }));
  auto toEnd = [e](bool end) {
    Buffer& b = e->working();
    if (!b.markActive) b.setMark(b.point());
    b.setPoint(end ? b.size() : 0);
  };
  ed.implement(L"beginning-of-buffer", v([toEnd](const CallContext&) { toEnd(false); }));
  ed.implement(L"end-of-buffer", v([toEnd](const CallContext&) { toEnd(true); }));
  ed.implement(L"forward-word", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 long long n = countOf(c);
                 for (; n > 0; --n) b.setPoint(wordForward(b, b.point()));
                 for (; n < 0; ++n) b.setPoint(wordBackward(b, b.point()));
               }));
  ed.implement(L"backward-word", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 long long n = countOf(c);
                 for (; n > 0; --n) b.setPoint(wordBackward(b, b.point()));
                 for (; n < 0; ++n) b.setPoint(wordForward(b, b.point()));
               }));
  ed.implement(L"goto-char", [e](const CallContext& c) {
    Buffer& b = e->working();
    b.setPoint(c.integer(L"position"));
    return Value::integer(b.point());
  });
  ed.implement(L"goto-line", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const LineNo l = std::clamp<LineNo>(c.integer(L"line", 1) - 1, 0, b.text.lineCount() - 1);
                 b.setPoint(b.text.lineStart(l));
               }));
  auto scroll = [e](const CallContext& c, int dir) {
    Window& w = e->selectedWindow();
    Buffer& b = *e->buffer(w.buffer);
    const long long amount = c.has(L"lines") ? c.integer(L"lines") : std::max(1, w.bodyRows() - 2);
    const LineNo total = b.text.lineCount();
    if (dir > 0 && w.top + amount >= total) throw NemError(L"End of buffer");
    if (dir < 0 && w.top == 0) throw NemError(L"Beginning of buffer");
    w.top = std::clamp<LineNo>(w.top + dir * amount, 0, total - 1);
    const LineNo l = b.currentLine();
    if (l < w.top) b.setPoint(b.text.lineStart(w.top));
    else if (l >= w.top + w.bodyRows()) b.setPoint(b.text.lineStart(w.top + w.bodyRows() - 1));
  };
  ed.implement(L"scroll-up-command", v([scroll](const CallContext& c) { scroll(c, 1); }));
  ed.implement(L"scroll-down-command", v([scroll](const CallContext& c) { scroll(c, -1); }));
  auto recenter = std::make_shared<int>(0);
  ed.implement(L"recenter-top-bottom", v([e, recenter](const CallContext&) {
                 Window& w = e->selectedWindow();
                 Buffer& b = *e->buffer(w.buffer);
                 if (e->lastCommand() != L"recenter-top-bottom") *recenter = 0;
                 const LineNo l = b.currentLine();
                 const LineNo rows = w.bodyRows();
                 const LineNo top = *recenter == 0 ? l - rows / 2 : (*recenter == 1 ? l : l - rows + 1);
                 w.top = std::max<LineNo>(0, top);
                 *recenter = (*recenter + 1) % 3;
               }));

  // ---------------------------------------------------------------- マークと領域
  ed.implement(L"set-mark-command", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 b.setMark(b.point());
                 b.markActive = true;
                 e->message(L"Mark set");
               }));
  ed.implement(L"set-mark", [e](const CallContext& c) {
    Buffer& b = e->working();
    const Value* p = c.arg(L"position");
    b.setMark(p && p->isInt() ? p->i : b.point());
    b.markActive = true;
    return Value::integer(*b.mark());
  });
  ed.implement(L"exchange-point-and-mark", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 auto m = b.mark();
                 if (!m) throw NemError(L"No mark set in this buffer");
                 const Pos p = b.point();
                 b.setPoint(*m);
                 b.setMark(p);
                 b.markActive = true;
               }));
  ed.implement(L"mark-whole-buffer", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 b.setPoint(0);
                 b.setMark(b.size());
                 b.markActive = true;
               }));
  ed.implement(L"region", [e](const CallContext&) {
    Buffer& b = e->working();
    auto r = b.region();
    if (!r) return Value::null();
    return Value::obj({{L"active", Value::boolean(b.markActive)},
                       {L"start", Value::integer(r->first)},
                       {L"end", Value::integer(r->second)},
                       {L"text", Value::string(b.substring(r->first, r->second))}});
  });

  // ---------------------------------------------------------------- キルとヤンク
  ed.implement(L"kill-line", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const Pos p = b.point();
                 const LineNo l = b.currentLine();
                 Pos to;
                 if (c.has(L"count")) {
                   const long long n = c.integer(L"count");
                   const LineNo t = std::clamp<LineNo>(l + n, 0, b.text.lineCount() - 1);
                   to = (n > 0 && l + n >= b.text.lineCount()) ? b.size() : b.text.lineStart(t);
                 } else {
                   const Pos le = b.text.lineEnd(l);
                   bool blank = true;
                   for (wchar_t ch : b.substring(p, le))
                     if (ch != L' ' && ch != L'\t') blank = false;
                   to = (blank && le < b.size()) ? le + 1 : le;
                   if (to == p) throw NemError(L"End of buffer");
                 }
                 killRange(*e, p, to, to < p);
                 e->setThisCommand(L"kill-line");
               }));
  ed.implement(L"kill-region", v([e](const CallContext&) {
                 auto r = requireRegion(e->working());
                 killRange(*e, r.first, r.second, e->working().point() == r.second ? false : false);
                 e->setThisCommand(L"kill-region");
               }));
  ed.implement(L"kill-ring-save", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 auto r = requireRegion(b);
                 e->killNew(b.substring(r.first, r.second));
                 b.markActive = false;
               }));
  ed.implement(L"kill-word", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long n = countOf(c);
                 Pos q = b.point();
                 for (long long i = 0; i < std::llabs(n); ++i) q = n > 0 ? wordForward(b, q) : wordBackward(b, q);
                 killRange(*e, b.point(), q, n < 0);
                 e->setThisCommand(L"kill-word");
               }));
  ed.implement(L"backward-kill-word", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long n = countOf(c);
                 Pos q = b.point();
                 for (long long i = 0; i < std::llabs(n); ++i) q = n > 0 ? wordBackward(b, q) : wordForward(b, q);
                 killRange(*e, q, b.point(), n > 0);
                 e->setThisCommand(L"backward-kill-word");
               }));
  auto yanked = std::make_shared<std::pair<Pos, Pos>>(0, 0);
  ed.implement(L"yank", v([e, yanked](const CallContext&) {
                 Buffer& b = e->working();
                 auto s = e->currentKill(0);
                 if (!s) throw NemError(L"Kill ring is empty");
                 const Pos from = b.point();
                 b.insertAtPoint(*s);
                 b.setMark(from);
                 b.markActive = false;
                 *yanked = {from, b.point()};
               }));
  ed.implement(L"yank-pop", v([e, yanked](const CallContext& c) {
                 if (e->lastCommand() != L"yank" && e->lastCommand() != L"yank-pop") throw NemError(L"Previous command was not a yank");
                 Buffer& b = e->working();
                 auto s = e->currentKill(static_cast<int>(countOf(c)));
                 if (!s) throw NemError(L"Kill ring is empty");
                 b.erase(yanked->first, yanked->second);
                 b.setPoint(yanked->first);
                 b.insertAtPoint(*s);
                 yanked->second = b.point();
                 e->setThisCommand(L"yank-pop");
               }));

  // ---------------------------------------------------------------- 取り消し
  ed.implement(L"undo", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);
                 for (long long i = 0, n = countOf(c); i < n; ++i) {
                   auto r = b.text.undoOnce();
                   if (!r.status.isOk()) throw NemError(r.status.message);
                   b.setPoint(r.value);
                   b.setModified(true);
                 }
                 e->message(L"Undo");
               }));

  // ---------------------------------------------------------------- 情報
  ed.implement(L"point", [e](const CallContext&) { return Value::integer(e->working().point()); });
  ed.implement(L"buffer-name", [e](const CallContext&) { return Value::string(e->working().name); });
  ed.implement(L"buffer-string", [e](const CallContext&) { return Value::string(e->working().allText()); });
  ed.implement(L"buffer-substring", [e](const CallContext& c) {
    Buffer& b = e->working();
    const long long s = c.integer(L"start"), t = c.integer(L"end");
    if (s < 0 || s > b.size() || t < 0 || t > b.size()) throw NemError(L"Args out of range: " + std::to_wstring(s) + L", " + std::to_wstring(t));
    return Value::string(b.substring(s, t));
  });
  ed.implement(L"current-message", [e](const CallContext&) { return Value::string(e->currentMessage()); });
  ed.implement(L"keyboard-quit", v([e](const CallContext&) { e->keyboardQuit(); }));
  ed.implement(L"keyboard-escape-quit", v([e](const CallContext&) {
                 if (e->minibufferActive() || e->working().markActive) e->keyboardQuit();
                 else e->deleteOtherWindows(e->selectedWindow());
               }));

  // ---------------------------------------------------------------- 窓とフレーム
  ed.implement(L"split-window-below", v([e](const CallContext&) { e->splitWindow(e->selectedWindow(), true); }));
  ed.implement(L"split-window-right", v([e](const CallContext&) { e->splitWindow(e->selectedWindow(), false); }));
  ed.implement(L"delete-window", v([e](const CallContext&) {
                 if (!e->deleteWindow(e->selectedWindow())) throw NemError(L"Attempt to delete minibuffer or sole ordinary window");
               }));
  ed.implement(L"delete-other-windows", v([e](const CallContext&) { e->deleteOtherWindows(e->selectedWindow()); }));
  ed.implement(L"other-window", v([e](const CallContext& c) {
                 Frame& f = e->currentFrame();
                 const long long n = static_cast<long long>(f.windows.size());
                 long long i = 0;
                 while (f.windows[static_cast<std::size_t>(i)]->id != f.selected) ++i;
                 i = ((i + countOf(c)) % n + n) % n;
                 e->selectWindow(f.windows[static_cast<std::size_t>(i)]->id);
               }));
  ed.implement(L"quit-window", v([e](const CallContext&) {
                 Window& w = e->selectedWindow();
                 const BufferId shown = w.buffer;
                 if (!e->deleteWindow(w)) {
                   for (Buffer* b : e->bufferList())
                     if (b->id != shown) {
                       e->switchToBuffer(*b);
                       break;
                     }
                 }
                 e->buryBuffer(shown);
               }));
  ed.implement(L"make-frame", v([e](const CallContext&) { e->makeFrame(); }));
  ed.implement(L"delete-frame", v([e](const CallContext&) {
                 if (!e->deleteFrame(e->currentFrame().id)) throw NemError(L"Attempt to delete the sole frame");
               }));
  ed.implement(L"other-frame", v([e](const CallContext& c) {
                 auto fs = e->frameList();
                 const long long n = static_cast<long long>(fs.size());
                 long long i = 0;
                 while (fs[static_cast<std::size_t>(i)] != &e->currentFrame()) ++i;
                 i = ((i + countOf(c)) % n + n) % n;
                 e->selectFrame(fs[static_cast<std::size_t>(i)]->id);
               }));

  // ---------------------------------------------------------------- ファイルとバッファ
  auto askFile = [e](const std::wstring& prompt) {
    return [e, prompt] {
      MinibufferRequest r;
      r.prompt = prompt;
      r.initial = withSlash(displayPath(e->working().directory));
      r.history = L"file";
      r.complete = e->fileCompleter();
      r.completingFiles = true;
      return r;
    };
  };
  auto typedPath = [](const CallContext& c) { return substituteTypedPath(c.string(L"path")); };

  Command& ff = ed.implement(L"find-file", [e, typedPath](const CallContext& c) { return Value::string(e->findFile(typedPath(c)).name); });
  ff.collect = ed.askString(L"path", askFile(L"Find file: "));

  ed.implement(L"save-buffer", [e, typedPath, askFile](const CallContext& c) {
    Buffer& b = e->working();
    if (c.has(L"path")) {
      b.file.path = e->expandPath(typedPath(c));
      b.directory = directoryOf(*b.file.path);
      e->renameBuffer(b, fileNameOf(*b.file.path));
      b.setModified(true);
    }
    if (!b.modified()) {
      e->message(L"(No changes need to be saved)");
    } else if (!b.file.path) {
      if (!c.calledInteractively) throw NemError(L"Buffer has no file（path を与える）");
      MinibufferRequest r = askFile(L"File to save in: ")();
      const BufferId id = b.id;
      r.done = [e, id](const std::wstring& input) {
        if (Buffer* x = e->buffer(id)) {
          x->file.path = e->expandPath(substituteTypedPath(input));
          x->directory = directoryOf(*x->file.path);
          e->renameBuffer(*x, fileNameOf(*x->file.path));
          e->saveBuffer(*x);
        }
      };
      e->read(std::move(r));
    } else {
      e->saveBuffer(b);
    }
    return b.file.path ? Value::string(*b.file.path) : Value::null();
  });

  Command& wf = ed.implement(L"write-file", [e, typedPath](const CallContext& c) {
    Buffer& b = e->working();
    const std::wstring path = e->expandPath(typedPath(c));
    b.file.path = path;
    b.directory = directoryOf(path);
    const std::wstring name = fileNameOf(path);
    if (b.name != name && !e->findBuffer(name)) e->renameBuffer(b, name);
    e->saveBuffer(b);
    e->modes().applyModeForFile(b.id, path);
    e->rehighlight(b.id);
    return Value::string(path);
  });
  wf.collect = ed.askString(L"path", askFile(L"Write file: "));

  Command& sw = ed.implement(L"switch-to-buffer", [e](const CallContext& c) {
    Buffer& b = e->getOrCreate(c.string(L"name"));
    e->switchToBuffer(b);
    return Value::string(b.name);
  });
  auto askBuffer = [e](const std::wstring& label, bool skipCurrent) {
    return [e, label, skipCurrent] {
      std::wstring dflt;
      if (skipCurrent) {
        for (Buffer* b : e->bufferList())
          if (b->id != e->working().id) {
            dflt = b->name;
            break;
          }
      } else {
        dflt = e->working().name;
      }
      MinibufferRequest r;
      r.prompt = label + L" (default " + dflt + L"): ";
      r.history = L"buffer";
      r.complete = e->bufferCompleter();
      return r;
    };
  };
  // 空の RET は既定のバッファ
  auto bufferCollect = [e](std::function<MinibufferRequest()> make, bool skipCurrent) -> Editor::Collect {
    return [e, make, skipCurrent](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"name")) {
        proceed(std::move(args));
        return;
      }
      std::wstring dflt = e->working().name;
      if (skipCurrent)
        for (Buffer* b : e->bufferList())
          if (b->id != e->working().id) {
            dflt = b->name;
            break;
          }
      MinibufferRequest r = make();
      auto cont = proceed;
      r.done = [args, cont, dflt](const std::wstring& in) mutable {
        args.set(L"name", Value::string(in.empty() ? dflt : in));
        cont(args);
      };
      e->read(std::move(r));
    };
  };
  sw.collect = bufferCollect(askBuffer(L"Switch to buffer", true), true);

  Command& kb = ed.implement(L"kill-buffer", [e](const CallContext& c) {
    Buffer* b = c.has(L"name") ? e->findBuffer(c.string(L"name")) : &e->working();
    if (!b) throw NemError(L"No such buffer: " + c.string(L"name"));
    const BufferId id = b->id;
    if (c.calledInteractively && b->modified() && b->file.path) {
      e->yesOrNo(L"Buffer " + b->name + L" modified; kill anyway? ", [e, id](bool yes) {
        if (yes) e->killBuffer(id);
      });
      return Value::boolean(false);
    }
    return Value::boolean(e->killBuffer(id));
  });
  kb.collect = bufferCollect(askBuffer(L"Kill buffer", false), false);

  ed.implement(L"buffer-list", [e](const CallContext&) {
    Value r = Value::array();
    const std::vector<Buffer*> recent = e->bufferList();  // 先頭が最も最近。返すのは古い順（concepts §2.4）
    for (auto it = recent.rbegin(); it != recent.rend(); ++it) {
      Buffer* b = *it;
      r.list.push_back(Value::obj({{L"name", Value::string(b->name)},
                                   {L"file", b->file.path ? Value::string(*b->file.path) : Value::null()},
                                   {L"size", Value::integer(b->size())},
                                   {L"modified", Value::boolean(b->modified())}}));
    }
    return r;
  });
  ed.implement(L"list-buffers", v([e](const CallContext&) {
                 std::wstring text = L" MR Name                          Size  Mode            File\n";
                 for (Buffer* b : e->bufferList()) {
                   std::wstring l = L" ";
                   l += b->modified() ? L"*" : L" ";
                   l += b->readOnly() ? L"%" : L" ";
                   l += L" " + b->name;
                   if (l.size() < 32) l += std::wstring(32 - l.size(), L' ');
                   l += L" " + std::to_wstring(b->size());
                   if (l.size() < 40) l += std::wstring(40 - l.size(), L' ');
                   l += L" " + e->modes().modeLineName(b->id);
                   if (b->file.path) l += L"  " + displayPath(*b->file.path);
                   text += l + L"\n";
                 }
                 e->showText(L"*Buffer List*", text, L"buffer-menu-mode");
               }));

  ed.implement(L"save-buffers-kill-terminal", v([e](const CallContext& c) {
                 if (!c.calledInteractively) {
                   e->requestExit();
                   return;
                 }
                 auto pending = std::make_shared<std::vector<BufferId>>();
                 for (Buffer* b : e->bufferList())
                   if (b->modified() && b->file.path) pending->push_back(b->id);
                 auto step = std::make_shared<std::function<void(std::size_t, bool)>>();
                 std::weak_ptr<std::function<void(std::size_t, bool)>> weak = step;
                 *step = [e, pending, weak](std::size_t i, bool skipped) {
                   auto self = weak.lock();
                   if (i >= pending->size()) {
                     if (skipped) {
                       e->yesOrNo(L"Modified buffers exist; exit anyway? ", [e](bool yes) {
                         if (yes) e->requestExit();
                       });
                     } else {
                       e->requestExit();
                     }
                     return;
                   }
                   Buffer* b = e->buffer((*pending)[i]);
                   if (!b) {
                     (*self)(i + 1, skipped);
                     return;
                   }
                   e->yOrN(L"Save file " + *b->file.path + L"? ", [e, pending, self, i, skipped](bool yes) {
                     Buffer* x = e->buffer((*pending)[i]);
                     if (yes && x) e->saveBuffer(*x);
                     (*self)(i + 1, skipped || !yes);
                   });
                 };
                 (*step)(0, false);
               }));

  // ---------------------------------------------------------------- M-x とミニバッファ
  Command& mx = ed.implement(L"execute-extended-command", [e](const CallContext& c) {
    const std::wstring name = c.string(L"command");
    if (!e->commands().find(name)) throw NemError(name + L" は定義されていません");
    std::optional<long long> prefix;
    if (c.has(L"prefix")) prefix = c.integer(L"prefix");
    e->runCommand(name, prefix);
    return Value::null();
  });
  mx.collect = [e](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (prefix) args.set(L"prefix", Value::integer(*prefix));
    if (args.get(L"command")) {
      proceed(std::move(args));
      return;
    }
    MinibufferRequest r;
    r.prompt = L"M-x ";
    r.history = L"command";
    r.complete = e->commandCompleter();
    auto cont = proceed;
    r.done = [e, args, cont](const std::wstring& in) mutable {
      if (in.empty()) return;
      args.set(L"command", Value::string(in));
      cont(args);
    };
    e->read(std::move(r));
  };
  ed.implement(L"exit-minibuffer", v([e](const CallContext&) { e->exitMinibuffer(); }));
  ed.implement(L"minibuffer-complete", v([e](const CallContext&) { e->minibufferComplete(false); }));
  ed.implement(L"minibuffer-complete-word", v([e](const CallContext&) { e->minibufferComplete(true); }));
  ed.implement(L"minibuffer-completion-help", v([e](const CallContext&) { e->minibufferComplete(false); }));
  ed.implement(L"previous-history-element", v([e](const CallContext&) { e->minibufferHistory(-1); }));
  ed.implement(L"next-history-element", v([e](const CallContext&) { e->minibufferHistory(1); }));
}

}  // namespace nem::core
