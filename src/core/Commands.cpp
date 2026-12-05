// 基本のコマンド（移動・編集・キル・取り消し・窓・ファイル・バッファ・M-x・ミニバッファ）。
// 引数の宣言と doc は registry.json で登録済み（Registry.cpp）。ここは本体を implement で入れる。
#include <windows.h>
#include <icu.h>

#include <algorithm>
#include <cstdlib>

#include "nem/core/Editor.h"
#include "Display.h"
#include "Words.h"

namespace nem::core {

// 語の文字は Unicode の文字（L*）・数字（N*）・_（concepts §3.4）。isearch の C-w（SearchCommands.cpp）も同じ規則を使う
bool wordChar(const std::wstring& g) {
  if (g.empty()) return false;
  UChar32 c = g[0];
  if (g.size() > 1 && IS_HIGH_SURROGATE(g[0]) && IS_LOW_SURROGATE(g[1])) c = 0x10000 + ((g[0] - 0xD800) << 10) + (g[1] - 0xDC00);
  if (c == L'_') return true;
  return (U_GET_GC_MASK(c) & (U_GC_L_MASK | U_GC_N_MASK)) != 0;
}

// Emacs の標準の語の構文（w）: 文字と数字だけ。_ は記号で語でない（isearch の C-w。isearch--yank-char-or-syntax の '(?w)。#61）
bool wordSyntaxChar(const std::wstring& g) {
  if (g.empty()) return false;
  UChar32 c = g[0];
  if (g.size() > 1 && IS_HIGH_SURROGATE(g[0]) && IS_LOW_SURROGATE(g[1])) c = 0x10000 + ((g[0] - 0xD800) << 10) + (g[1] - 0xDC00);
  return (U_GET_GC_MASK(c) & (U_GC_L_MASK | U_GC_N_MASK)) != 0;
}

Pos wordForward(const Buffer& b, Pos p) {
  const Pos n = b.size();
  while (p < n && !wordChar(b.substring(p, p + 1))) ++p;
  while (p < n && wordChar(b.substring(p, p + 1))) ++p;
  return p;
}
Pos wordBackward(const Buffer& b, Pos p) {
  while (p > 0 && !wordChar(b.substring(p - 1, p))) --p;
  while (p > 0 && wordChar(b.substring(p - 1, p))) --p;
  return p;
}

namespace {

long long countOf(const CallContext& c, long long dflt = 1) { return c.integer(L"count", dflt); }

std::wstring at(const Buffer& b, Pos p) { return b.substring(p, p + 1); }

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

// next-line・previous-line（display.md §4.1）。保つ桁は表示の桁
void moveLine(Editor& ed, LineMove& st, long long n) {
  Buffer& b = ed.working();
  Window& w = ed.selectedWindow();
  const bool visual = bufferBool(ed, b, L"line-move-visual") && !truncatesLines(ed, b) && !ed.minibufferSelected();
  ScreenLines lines(ed, w, b, !visual);
  VisualRow at = lines.rowOf(b.point());
  const std::wstring& last = ed.lastCommand();
  if (last != L"next-line" && last != L"previous-line")
    st.goal = lines.line(at.line).layout.x[static_cast<std::size_t>(b.point() - b.text.lineStart(at.line))];
  for (long long k = n < 0 ? -n : n; k > 0; --k) {
    const VisualRow next = lines.moved(at, n > 0 ? 1 : -1);
    if (next == at) {
      b.setPoint(n > 0 ? b.size() : 0);
      throw NemError(n > 0 ? L"End of buffer" : L"Beginning of buffer");
    }
    at = next;
  }
  b.setPoint(b.text.lineStart(at.line) + lines.line(at.line).layout.index(at.sub, st.goal));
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

// self-insert-command・newline・open-line の回数: 0 なら何もしない・負は誤り（commands §2）
long long repeatOf(const CallContext& c) {
  const long long n = countOf(c);
  if (n < 0) throw NemError(L"Negative repetition argument " + std::to_wstring(n));
  return n;
}

// 範囲を読む・消す引数: どちらかの端がバッファの外なら誤り。start > end は入れ替える（concepts §3.2）
std::pair<Pos, Pos> checkedRange(const CallContext& c, const Buffer& b) {
  const long long s = c.integer(L"start"), t = c.integer(L"end"), n = b.size();
  if (s < 0 || t < 0 || s > n || t > n)
    throw NemError(L"範囲がバッファの外です: " + std::to_wstring(s) + L".." + std::to_wstring(t) + L"（長さ " + std::to_wstring(n) + L"）");
  return {std::min(s, t), std::max(s, t)};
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

// *Buffer List* の本文（features §20）。並びは使った順で古いものが上。rows[i] は本文の 2 + i 行目のバッファ。
std::wstring bufferListText(Editor& ed, std::vector<BufferId>& rows) {
  std::vector<Buffer*> list = ed.bufferList();
  std::reverse(list.begin(), list.end());
  Pos width = 20;
  for (Buffer* b : list) width = std::max(width, text::graphemeCount(b->name));
  auto pad = [width](const std::wstring& s) {
    const Pos n = text::graphemeCount(s);
    return s + std::wstring(static_cast<std::size_t>(width > n ? width - n : 0), L' ');
  };
  std::wstring out = L" MR " + pad(L"Buffer") + L"  Size  File\n -- " + pad(L"------") + L"  ----  ----\n";
  const BufferId current = ed.working().id;
  for (Buffer* b : list) {
    std::wstring size = std::to_wstring(b->size());
    if (size.size() < 6) size.insert(0, 6 - size.size(), L' ');
    out += std::wstring(L" ") + (b->id == current ? L"." : L" ") + (b->modified() ? L"*" : L" ") + L" " + pad(b->name) + L" " + size + L"  " +
           (b->file.path ? *b->file.path : std::wstring()) + L"\n";
    rows.push_back(b->id);
  }
  return out;
}

}  // namespace

void registerBasicCommands(Editor& ed) {
  Editor* e = &ed;
  auto line = std::make_shared<LineMove>();

  // ---------------------------------------------------------------- 挿入と削除
  ed.implement(L"self-insert-command", v([e](const CallContext& c) {
                 const std::wstring text = c.string(L"text");
                 e->insertText(text, repeatOf(c));
               }));
  ed.implement(L"insert", [e](const CallContext& c) {
    Buffer& b = e->working();
    b.insertAtPoint(c.string(L"text"));
    return Value::integer(b.point());
  });
  // nem.message の本体（js-api §3.1・ad1-commands §8.1）。エコー領域に出すだけ
  ed.implement(L"message", v([e](const CallContext& c) { e->message(c.string(L"text")); }));
  // nem.setBufferText の本体（同）。名前のバッファを丸ごと置き換える。無ければ作る。選んでいるバッファ・窓・ポイントは変えない。読み取り専用でも書く
  // いまのバッファの変更の印（Emacs の set-buffer-modified-p）。偽にしたその時点の本文が「保存した状態」になる（undo で戻ると下りる）
  ed.implement(L"set-buffer-modified-p", [e](const CallContext& c) {
    const bool flag = c.boolean(L"flag", false);
    e->working().setModified(flag);
    return Value::boolean(flag);  // 戻り値は flag（登録簿: boolean）
  });
  ed.implement(L"set-buffer-text", v([e](const CallContext& c) { e->getOrCreate(c.string(L"name")).setTextKeepingUndo(c.string(L"text")); }));
  // Emacs の set-buffer-modified-p（S-48）。変更の印を flag にする。戻り値は flag。いまのバッファが対象（引数・戻り値の型は登録簿）
  {
    Command& c = ed.implement(L"set-buffer-modified-p", [e](const CallContext& cx) {
      const bool flag = cx.boolean(L"flag");
      e->working().setModified(flag);
      return Value::boolean(flag);
    });
    c.params = {Param{L"flag", L"boolean", L"変更の印（true で変更あり・false で変更なし）", std::nullopt}};
    c.returnType = L"boolean";
    c.returns = L"設定した flag";
    c.recordable = false;
  }
  ed.implement(L"newline", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 for (long long i = 0, n = repeatOf(c); i < n; ++i) {
                   b.insertAtPoint(L"\n");
                   if (!b.isMinibuffer) e->indentLine(b, b.currentLine());
                 }
               }));
  ed.implement(L"open-line", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const Pos p = b.point();
                 for (long long i = 0, n = repeatOf(c); i < n; ++i) b.insert(p, L"\n");
                 b.setPoint(p);
               }));
  ed.implement(L"delete-char", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long n = countOf(c);
                 const Pos p = b.point(), q = p + n;
                 if (q < 0) throw NemError(L"Beginning of buffer");
                 if (q > b.size()) throw NemError(L"End of buffer");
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
  ed.implement(L"delete-region", [e](const CallContext& c) {
    Buffer& b = e->working();
    const auto r = checkedRange(c, b);
    const std::wstring gone = b.substring(r.first, r.second);
    b.erase(r.first, r.second);
    return Value::string(gone);
  });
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
    b.pushMark(b.point());  // いつも置く（push-mark）。有効にするかは変えない（concepts §4.2）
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
  ed.implement(L"goto-line", [e](const CallContext& c) {
    Buffer& b = e->working();
    const LineNo l = std::clamp<LineNo>(std::max<long long>(c.integer(L"line", 1), 1) - 1, 0, b.text.lineCount() - 1);
    b.setPoint(b.text.lineStart(l));
    return Value::integer(b.point());
  });
  auto scroll = [e](const CallContext& c, int dir) {
    Window& w = e->selectedWindow();
    Buffer& b = *e->buffer(w.buffer);
    const long long amount = c.has(L"lines") ? c.integer(L"lines") : std::max(1, w.bodyRows() - 2);
    // lines は表示行の数。端でも誤りにせず止まる（display.md §4.2）
    const Pos to = scrollRows(*e, w, b, b.point(), dir * amount);
    if (to != b.point()) b.setPoint(to);
  };
  // 前置引数は行数（C-u 3 C-v は 3 行。concepts §12.2）
  const Editor::Collect prefixLines = [](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (prefix && !args.get(L"lines")) args.set(L"lines", Value::integer(*prefix));
    proceed(std::move(args));
  };
  ed.implement(L"scroll-up-command", v([scroll](const CallContext& c) { scroll(c, 1); })).collect = prefixLines;
  ed.implement(L"scroll-down-command", v([scroll](const CallContext& c) { scroll(c, -1); })).collect = prefixLines;
  // 次の描画でポイントの行を中央にする（上・下へ回す動きは無い。concepts §7.2）
  ed.implement(L"recenter-top-bottom", v([e](const CallContext&) {
                 Window& w = e->selectedWindow();
                 Buffer& b = *e->buffer(w.buffer);
                 const LineNo rows = w.bodyRows();
                 ScreenLines lines(*e, w, b);
                 lines.setTop(w, lines.moved(lines.rowOf(b.point()), -(rows / 2)));
                 w.recenter = false;
               }));

  // ---------------------------------------------------------------- マークと領域
  // C-SPC: マークを置く（push-mark）。C-u C-SPC（引数 arg が真）: マークへ戻り、mark ring を 1 つ戻す（Emacs の pop-to-mark-command。S-88）
  Command& smc = ed.implement(L"set-mark-command", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 if (const Value* arg = c.arg(L"arg"); arg && !arg->isNull()) {
                   const auto m = b.mark();
                   if (!m) throw NemError(L"No mark set in this buffer");
                   if (b.point() == *m) e->message(L"Mark popped");
                   b.setPoint(*m);
                   b.popMarkRing();
                   return;
                 }
                 // 直前のコマンドも set-mark-command なら積まず、リージョンの有効・無効を切り替えるだけ（Emacs の set-mark-command。simple.el）
                 if (e->lastCommand() == L"set-mark-command" && b.mark()) {
                   b.markActive = !b.markActive;
                   e->message(b.markActive ? L"Mark activated" : L"Mark deactivated");
                   return;
                 }
                 b.pushMark(b.point());
                 b.markActive = true;
                 e->message(L"Mark set");
               }));
  smc.collect = [](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (prefix) args.set(L"arg", Value::integer(*prefix));
    proceed(std::move(args));
  };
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
                 b.pushMark(b.size());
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
                 const bool counted = c.has(L"count");
                 const long long n = counted ? c.integer(L"count") : 1;
                 if (n > 0 && p >= b.size()) throw NemError(L"End of buffer");
                 Pos from = p, to = p;
                 if (!counted) {
                   const Pos le = b.text.lineEnd(l);
                   to = p == le ? p + 1 : le;
                 } else if (n > 0) {
                   to = l + n < b.text.lineCount() ? b.text.lineStart(l + n) : b.size();
                 } else {
                   from = b.text.lineStart(std::max<LineNo>(0, l + n));
                 }
                 killRange(*e, from, to, false);  // kill-line はいつも後ろへつなぐ（concepts §5.1）
               }));
  ed.implement(L"kill-region", v([e](const CallContext&) {
                 auto r = requireRegion(e->working());
                 killRange(*e, r.first, r.second, false);
                 e->working().markActive = false;
               }));
  ed.implement(L"kill-ring-save", v([e](const CallContext&) {
                 Buffer& b = e->working();
                 auto r = requireRegion(b);
                 const std::wstring s = b.substring(r.first, r.second);
                 // 直前が kill なら最新の要素へつなぐ（M-w 自身は「直前」に数えない。concepts §5.1）
                 if (e->lastCommandWasKill()) e->killAppend(s, false);
                 else e->killNew(s);
                 b.markActive = false;
                 e->message(L"Saved text from region");
               }));
  ed.implement(L"kill-word", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long n = countOf(c);
                 if (n == 0) return;
                 Pos q = b.point();
                 for (long long i = 0; i < std::llabs(n); ++i) q = n > 0 ? wordForward(b, q) : wordBackward(b, q);
                 killRange(*e, b.point(), q, n < 0);
               }));
  ed.implement(L"backward-kill-word", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 const long long n = countOf(c);
                 if (n == 0) return;
                 Pos q = b.point();
                 for (long long i = 0; i < std::llabs(n); ++i) q = n > 0 ? wordBackward(b, q) : wordForward(b, q);
                 killRange(*e, q, b.point(), n > 0);
               }));
  auto yanked = std::make_shared<std::pair<Pos, Pos>>(0, 0);
  ed.implement(L"yank", v([e, yanked](const CallContext&) {
                 Buffer& b = e->working();
                 if (b.cells && b.cells->charMode()) {  // JS・MCP から呼んでも端末へ貼る（キーとメニューは runCommand が替える）
                   e->call(L"terminal-paste", Value::obj());
                   return;
                 }
                 if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);
                 auto s = e->latestKill();  // 貼るのはいつも最新（concepts §5.2）
                 if (!s) throw NemError(L"Kill ring is empty");
                 const Pos from = b.point();
                 b.insertAtPoint(*s);
                 b.pushMark(from);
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
               }));

  // ---------------------------------------------------------------- 取り消し
  ed.implement(L"undo", v([e](const CallContext& c) {
                 Buffer& b = e->working();
                 if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);
                 for (long long i = 0, n = std::max<long long>(1, countOf(c)); i < n; ++i) {
                   auto r = b.text.undoOnce();
                   if (!r.status.isOk()) throw NemError(r.status.message);
                   b.setPoint(r.value);
                   b.setModified(true);
                   b.settleModifiedAfterUndo();  // 保存した状態まで戻れば変更の印を下ろす（Emacs の primitive-undo）
                 }
                 e->message(L"Undo");
               }));

  // ---------------------------------------------------------------- 情報
  ed.implement(L"point", [e](const CallContext&) { return Value::integer(e->working().point()); });
  ed.implement(L"buffer-name", [e](const CallContext&) { return Value::string(e->working().name); });
  ed.implement(L"buffer-string", [e](const CallContext&) { return Value::string(e->working().allText()); });
  ed.implement(L"buffer-substring", [e](const CallContext& c) {
    Buffer& b = e->working();
    const auto r = checkedRange(c, b);
    return Value::string(b.substring(r.first, r.second));
  });
  ed.implement(L"current-message", [e](const CallContext&) { return Value::string(e->currentMessage()); });
  ed.implement(L"keyboard-quit", v([e](const CallContext&) { e->keyboardQuit(); }));
  ed.implement(L"keyboard-escape-quit", v([e](const CallContext&) {
                 if (e->minibufferActive()) {  // ほかの窓に居ても閉じる
                   e->abortMinibuffer();
                   e->message(L"Quit");
                 } else if (e->working().markActive) e->working().markActive = false;  // ビープはしない（keys §4.3）
                 else if (e->currentFrame().windows.size() > 1) e->deleteOtherWindows(e->selectedWindow());
               }));

  // ---------------------------------------------------------------- 窓とフレーム
  ed.implement(L"split-window-below", v([e](const CallContext&) { e->splitWindow(e->selectedWindow(), true); }));
  ed.implement(L"split-window-right", v([e](const CallContext&) { e->splitWindow(e->selectedWindow(), false); }));
  ed.implement(L"delete-window", v([e](const CallContext&) {
                 if (!e->deleteWindow(e->selectedWindow())) throw NemError(L"Attempt to delete minibuffer or sole ordinary window");
               }));
  ed.implement(L"delete-other-windows", v([e](const CallContext&) { e->deleteOtherWindows(e->selectedWindow()); }));
  ed.implement(L"other-window", v([e](const CallContext& c) { e->otherWindow(countOf(c)); }));
  // この窓に前のバッファを出し、外したバッファは一覧の古い側へ（concepts §2.4。窓は閉じない）。前のバッファは「この窓にこれまで出ていた
  // バッファのうち最近の生きている物」（Emacs の quit-restore-window → switch-to-prev-buffer は window-prev-buffers を見る）。無ければ
  // C-x b の既定（otherBuffer）。*Messages* は一覧で最も古い物なので、前に出ていた物があればそれが先
  ed.implement(L"quit-window", v([e](const CallContext&) {
                 const BufferId shown = e->current().id;
                 Buffer* prev = nullptr;
                 const Window& w = e->selectedWindow();
                 for (auto it = w.prevBuffers.rbegin(); it != w.prevBuffers.rend() && !prev; ++it) {
                   Buffer* c = e->buffer(BufferId{*it});
                   if (c && c->id != shown && !c->internal) prev = c;
                 }
                 if (!prev) prev = e->otherBuffer();
                 if (prev && prev->id != shown) e->switchToBuffer(*prev);
                 e->buryBuffer(shown);
               }));
  ed.implement(L"make-frame", [e](const CallContext&) {
    e->makeFrame();
    return Value::integer(static_cast<long long>(e->frameList().size()));
  });
  ed.implement(L"delete-frame", v([e](const CallContext& c) {  // frame 省略はいまのフレーム（窓の閉じるボタンは frame を渡して呼ぶ。AD-1）
                 const FrameId id = c.has(L"frame") ? FrameId{static_cast<std::uint32_t>(c.integer(L"frame"))} : e->currentFrame().id;
                 bool exists = false;
                 for (Frame* f : e->frameList()) exists = exists || f->id == id;
                 if (!exists) throw NemError(L"No such frame: " + std::to_wstring(id.v));
                 if (!e->deleteFrame(id)) throw NemError(L"Attempt to delete the sole visible or iconified frame");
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

  // line・column（1 始まり）があればそこへ移り、窓の中央に寄せる（OS から行つきで開く・ジャンプリスト・コマンドラインのファイルの口。AD-1）
  Command& ff = ed.implement(L"find-file", [e, typedPath](const CallContext& c) {
    Buffer& b = e->findFile(typedPath(c));
    if (c.has(L"line")) {
      const LineNo last = std::max<LineNo>(0, b.text.lineCount() - 1);
      const LineNo line = std::clamp<LineNo>(c.integer(L"line") - 1, 0, last);
      const Pos start = b.text.lineStart(line);
      const Pos column = std::max<long long>(0, c.integer(L"column", 1) - 1);
      b.setPoint(std::min<Pos>(start + column, b.text.lineEnd(line)));
      Window& w = e->selectedWindow();
      w.recenter = true;  // その行を窓の中央に
      w.recenterOnFirstSize = !e->currentFrame().sized;  // 起動の時は窓の大きさがまだ届いていないことがある
    }
    return Value::string(b.name);
  });
  ff.collect = ed.askString(L"path", askFile(L"Find file: "));

  // バッファをファイルに結び付ける: 名前を変え、モードをファイル名から決め直す（Builtins.swift save-buffer・write-file。保存の前）
  auto visit = [e](Buffer& b, const std::wstring& path) {
    b.file.path = path;
    b.file.lastWrite = 0;  // 別のファイルになった: 前のファイルの時刻を持ち越さない（0 は外の書き換えを確かめない。Emacs の set-visited-file-name）
    b.directory = directoryOf(path);
    e->renameForFile(b, path);
    b.setModified(true);  // 保存に失敗したら、新しいパスにまだ書けていないので変更の印を残す
    e->modes().applyModeForFile(b.id, path);
    e->rehighlight(b.id);
  };
  // 既存のファイルへ書く前の上書きの確認（Emacs の write-file・basic-save-buffer の「File `%s' exists; overwrite? 」を y-or-n-p で。S-37）。
  // 対話のときだけ。「いいえ」は Emacs の user-error「Canceled」。済んだら next を呼ぶ
  auto confirmOverwrite = [e](const std::wstring& path, std::function<void()> next) {
    if (!fileExists(path)) {
      next();
      return;
    }
    e->yOrN(L"File `" + path + L"' exists; overwrite? ", [e, next](bool yes) {
      if (yes) next();
      else e->message(L"Canceled");
    });
  };
  ed.implement(L"save-buffer", [e, typedPath, askFile, visit, confirmOverwrite](const CallContext& c) {
    Buffer& b = e->working();
    if (c.has(L"path")) visit(b, e->expandPath(typedPath(c)));
    // ファイルの無いバッファは、変更の有無より先に保存先を聞く（Builtins.swift save-buffer の順）
    if (!b.file.path) {
      if (!c.calledInteractively) throw NemError(L"Buffer has no file（path を与える）");
      MinibufferRequest r = askFile(L"File to save in: ")();
      const BufferId id = b.id;
      r.done = [e, id, visit, confirmOverwrite](const std::wstring& input) {
        if (Buffer* x = e->buffer(id)) {
          const std::wstring path = e->expandPath(substituteTypedPath(input));
          confirmOverwrite(path, [e, id, visit, path] {
            if (Buffer* y = e->buffer(id)) {
              visit(*y, path);
              e->saveBuffer(*y);
            }
          });
        }
      };
      e->read(std::move(r));
    } else if (!b.modified()) {
      e->message(L"(No changes need to be saved)");
    } else if (modifiedOutside(b.file)) {
      // 開いた・保存した後でファイルが外で書き換わっている（Emacs の basic-save-buffer の verify-visited-file-modtime。S-37）
      const std::wstring question = fileNameOf(*b.file.path) + L" has changed since visited or saved.  Save anyway? ";
      if (!c.calledInteractively) throw NemError(fileNameOf(*b.file.path) + L" has changed since visited or saved; save not confirmed");
      const BufferId id = b.id;
      e->yesOrNo(question, [e, id](bool yes) {
        if (!yes) {
          e->message(L"Save not confirmed");
          return;
        }
        if (Buffer* x = e->buffer(id)) e->saveBuffer(*x);
      });
    } else {
      e->saveBuffer(b);
    }
    return b.file.path ? Value::string(*b.file.path) : Value::null();
  });

  Command& wf = ed.implement(L"write-file", [e, typedPath, visit, confirmOverwrite](const CallContext& c) {
    Buffer& b = e->working();
    const std::wstring path = e->expandPath(typedPath(c));
    auto write = [e, id = b.id, path, visit] {
      if (Buffer* x = e->buffer(id)) {
        visit(*x, path);
        e->saveBuffer(*x);
      }
    };
    if (c.calledInteractively) confirmOverwrite(path, write);  // 対話のときだけ上書きを確かめる（Emacs は confirm を対話の呼び出しで真にする）
    else write();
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
      std::wstring dflt = e->working().name;
      if (skipCurrent)
        if (Buffer* o = e->otherBuffer()) dflt = o->name;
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
        if (Buffer* o = e->otherBuffer()) dflt = o->name;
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
    // 変更のあるファイルのバッファを対話で閉じるときは確かめる（Emacs の kill-buffer--possibly-save。concepts §2.5。S-38・S-90 の 3）。
    // 対話でない呼び出し（JS・外の口・台本の call）は確かめない（Emacs の Fkill_buffer は INTERACTIVE のときだけ）
    if (c.calledInteractively && b->file.path && b->modified()) {
      MinibufferRequest r;
      r.prompt = L"Buffer " + b->name + L" modified; kill anyway? (yes/no/save and then kill) ";  // completing-read の long-form
      r.history = L"minibuffer";
      r.complete = Editor::listCompleter({L"yes", L"no", L"save and then kill"});
      r.requireMatch = true;
      r.asciiOnly = true;
      r.done = [e, id](const std::wstring& answer) {
        if (answer == L"no") return;  // 何もしない（nil）
        Buffer* x = e->buffer(id);
        if (!x) return;
        if (answer == L"yes") {
          e->killBuffer(id);
          return;
        }
        // 保存してから閉じる（with-current-buffer buffer (save-buffer)。外で書き換わっていれば save-buffer と同じ確かめ。「いいえ」なら閉じない）
        if (modifiedOutside(x->file)) {
          e->yesOrNo(fileNameOf(*x->file.path) + L" has changed since visited or saved.  Save anyway? ", [e, id](bool yes) {
            if (!yes) {
              e->message(L"Save not confirmed");
              return;
            }
            if (Buffer* y = e->buffer(id)) {
              e->saveBuffer(*y);
              e->killBuffer(id);
            }
          });
        } else {
          e->saveBuffer(*x);
          e->killBuffer(id);
        }
      };
      e->read(std::move(r));
      return Value::boolean(false);
    }
    return Value::boolean(e->killBuffer(id));
  });

  ed.implement(L"kill-buffer-and-window", [e](const CallContext& c) {
    if (e->currentFrame().windows.size() <= 1) throw NemError(L"Attempt to delete minibuffer or sole ordinary window");
    const WindowId winId = e->selectedWindow().id;
    Buffer& b = e->working();
    const BufferId id = b.id;
    auto finishDelete = [e, winId] {
      if (Window* w = e->window(winId)) e->deleteWindow(*w);
    };
    if (c.calledInteractively && b.file.path && b.modified()) {
      MinibufferRequest r;
      r.prompt = L"Buffer " + b.name + L" modified; kill anyway? (yes/no/save and then kill) ";
      r.history = L"minibuffer";
      r.complete = Editor::listCompleter({L"yes", L"no", L"save and then kill"});
      r.requireMatch = true;
      r.asciiOnly = true;
      r.done = [e, id, finishDelete](const std::wstring& answer) {
        if (answer == L"no") return;
        Buffer* x = e->buffer(id);
        if (!x) return;
        if (answer == L"yes") {
          if (e->killBuffer(id)) finishDelete();
          return;
        }
        if (modifiedOutside(x->file)) {
          e->yesOrNo(fileNameOf(*x->file.path) + L" has changed since visited or saved.  Save anyway? ", [e, id, finishDelete](bool yes) {
            if (!yes) {
              e->message(L"Save not confirmed");
              return;
            }
            if (Buffer* y = e->buffer(id)) {
              e->saveBuffer(*y);
              if (e->killBuffer(id)) finishDelete();
            }
          });
        } else {
          e->saveBuffer(*x);
          if (e->killBuffer(id)) finishDelete();
        }
      };
      e->read(std::move(r));
      return Value::boolean(false);
    }
    const bool killed = e->killBuffer(id);
    if (killed) finishDelete();
    return Value::boolean(killed);
  });

  kb.collect = bufferCollect(
      [e, make = askBuffer(L"Kill buffer", false)] {
        MinibufferRequest r = make();
        r.requireMatch = true;
        return r;
      },
      false);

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
                 auto rows = std::make_shared<std::vector<BufferId>>();
                 const std::wstring text = bufferListText(*e, *rows);
                 Buffer& list = e->showText(L"*Buffer List*", text, L"buffer-menu-mode");
                 list.ensure<std::vector<BufferId>>(L"buffer-menu-rows") = *rows;
                 // g（revert-buffer）は同じバッファを作り直す
                 const BufferId id = list.id;
                 list.ensure<std::function<void()>>(L"revert") = [e, id] {
                   Buffer* x = e->buffer(id);
                   if (!x) return;
                   std::vector<BufferId> next;
                   const LineNo line = x->currentLine();
                   x->setContent(bufferListText(*e, next));
                   x->setPoint(x->text.lineStart(line));
                   x->ensure<std::vector<BufferId>>(L"buffer-menu-rows") = std::move(next);
                 };
               }));

  // 呼び方（キー・JS・call-command・ツール）によらず、未保存のファイルがあれば確かめる（nem.mac と同じ。commands.md §6 の注）
  ed.implement(L"save-buffers-kill-terminal", v([e](const CallContext& c) {
                 // 問いの前に対話（検索・置換・ミニバッファ）を終える。残すと、答えの y が置換の応答になって本文が変わる。
                 // 窓の閉じるボタン・メニューの終了はこのコマンドを名前で呼ぶ（AD-1）ので、前処理はここに置く
                 if (c.calledInteractively) e->leaveTransientInput();
                 std::wstring names;
                 const std::vector<Buffer*> recent = e->bufferList();
                 for (auto it = recent.rbegin(); it != recent.rend(); ++it)  // 使った順で古いものから
                   if ((*it)->modified() && (*it)->file.path) names += (names.empty() ? L"" : L", ") + (*it)->name;
                 if (names.empty()) {
                   e->requestExit();
                   return;
                 }
                 // 尋ね方は nem.mac と同じ 1 問（features §19）。y で始まる答えで終了する
                 MinibufferRequest r;
                 r.prompt = L"Modified buffers exist (" + names + L"); exit anyway? (yes or no) ";
                 r.asciiOnly = true;  // yes/no の答えは英字だけ（S-62）
                 r.done = [e](const std::wstring& answer) {
                   if (!answer.empty() && (answer[0] == L'y' || answer[0] == L'Y')) e->requestExit();
                   else e->clearMessage();
                 };
                 e->read(std::move(r));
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
    r.prompt = prefix ? std::to_wstring(*prefix) + L" M-x " : std::wstring(L"M-x ");  // C-u 5 M-x は「5 M-x 」
    r.history = L"command";
    r.complete = e->commandCompleter();
    r.requireMatch = r.spaceCompletes = r.asciiOnly = true;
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
  ed.implement(L"minibuffer-completion-help", v([e](const CallContext&) { e->minibufferCompletionHelp(); }));
  ed.implement(L"previous-history-element", v([e](const CallContext&) { e->minibufferHistory(-1); }));
  ed.implement(L"next-history-element", v([e](const CallContext&) { e->minibufferHistory(1); }));
}

}  // namespace nem::core
