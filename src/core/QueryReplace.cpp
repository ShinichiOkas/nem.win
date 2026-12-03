// query-replace（features §8・ad1-commands §7.1）。置換の進行（QueryReplace）と、質問の途中のキー状態（QueryReplaceState）。
// 状態はキーを受けない: キーは keymaps.query-replace（bindings.js の宣言）→ query-replace-act ほか 9 つのコマンドで引く。
// 割り当ての無いキーは状態を終えて、そのキーを普通に処理する（exit-and-process。Emacs の replace.el:3674-3682）。
#include <windows.h>

#include <map>

#include <algorithm>
#include <functional>

#include "SearchCommon.h"
#include "nem/core/Editor.h"

namespace nem::core {
namespace {

// 再生が r・w（再帰編集）で止まっている置換（続きは query-replace-continue。再帰編集の中のコマンドは、その間に別の呼び出しとして再生される）
class QueryReplace;
std::shared_ptr<QueryReplace>& pausedSession() {
  static std::shared_ptr<QueryReplace> s;
  return s;
}

std::vector<std::wstring> editsOf(const CallContext& ctx) {
  std::vector<std::wstring> out;
  if (const Value* v = ctx.args.get(L"edits"); v && v->isList())
    for (const Value& x : v->list)
      if (x.isString()) out.push_back(x.s);
  return out;
}

class QueryReplace : public std::enable_shared_from_this<QueryReplace> {
 public:
  // delimited: 語の境目に挟まれた一致だけ（Emacs の perform-replace の delimited-flag。検索語を \b…\b の正規表現にする。置換の文字列は regex の指定のまま）。
  // backward: 後ろ向きに（ポイント〔領域があれば領域の終わり〕から先頭〔領域の始め〕へ）一致を尋ねる
  QueryReplace(Editor& ed, std::wstring from, std::wstring to, bool regex, bool delimited = false, bool backward = false)
      : ed_(ed), from_(std::move(from)), to_(std::move(to)), regex_(regex), delimited_(delimited), backward_(backward) {
    initialTo_ = to_;
    Buffer& b = ed.working();
    buffer_ = b.id;
    if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);
    if (from_.empty()) throw NemError(L"検索する文字列が空です");
    std::wstring pattern = from_;
    bool asRegex = regex_;
    if (delimited_) {
      if (!regex_) {
        std::wstring q;
        for (wchar_t c : from_) {
          if (c > 32 && c < 127 && !((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'))) q += L'\\';
          q += c;
        }
        pattern = q;
      }
      pattern = L"\\b(?:" + pattern + L")\\b";
      asRegex = true;
    }
    spec_ = makeSpec(pattern, asRegex, backward_);
    spec_.caseFold = !text::patternHasUppercase(from_, regex_);
    Pos start = backward_ ? 0 : b.point(), end = backward_ ? b.point() : b.size();
    if (b.markActive) {
      if (auto r = b.region()) {
        start = r->first;
        end = r->second;
      }
    }
    b.markActive = false;
    if (backward_) {
      end_ = b.text.addMarker(start, text::InsertionType::Stay);  // 後ろ向きでは、範囲の始めが下限
      next_ = end;
    } else {
      end_ = b.text.addMarker(end, text::InsertionType::Advance);
      next_ = start;
    }
  }
  ~QueryReplace() { release(); }

  // 次の一致へ。無ければ偽。
  bool advance() {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return false;
    Pos from = next_;
    const Pos limit = b->text.markerPos(end_);
    if (backward_) {
      for (;;) {
        if (from < limit) return false;
        auto m = findOne(*b, spec_, from, limit);
        if (!m) return false;
        if (m->start == m->end) {
          if (m->start <= limit) return false;
          from = m->start - 1;
          continue;
        }
        current_ = *m;
        b->setPoint(m->start);
        b->isearchMatch = std::make_pair(m->start, m->end);
        if (Window* w = ed_.windowShowing(buffer_)) w->followCursor = true;
        return true;
      }
    }
    for (;;) {
      if (from > limit) return false;
      auto m = findOne(*b, spec_, from, limit);
      if (!m) return false;
      if (m->start == m->end) {
        from = m->start + 1;
        continue;
      }
      current_ = *m;
      b->setPoint(m->end);
      b->isearchMatch = std::make_pair(m->start, m->end);
      if (Window* w = ed_.windowShowing(buffer_)) w->followCursor = true;
      return true;
    }
  }

  void replaceCurrent() {
    Buffer* b = ed_.buffer(buffer_);
    if (!b || replacedHere_) return;
    const std::wstring with = regex_ ? text::expandReplacement(b->text, spec_, current_, to_) : to_;
    const Pos before = b->size();
    lastOriginal_ = b->substring(current_.start, current_.end);
    b->replace(current_.start, current_.end, with);
    const Pos after = current_.end + (b->size() - before);
    lastNewEnd_ = after;
    next_ = backward_ ? current_.start : after;  // 後ろ向きは、置換した一致の頭から前へ
    b->setPoint(backward_ ? current_.start : after);
    b->isearchMatch.reset();
    replacedHere_ = true;
    ++count_;
  }

  // 応答 1 文字。終わったら偽。
  bool answer(wchar_t a) {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return false;
    auto go = [&] {
      if (backward_) next_ = current_.start;
      else if (!replacedHere_) next_ = current_.end;
      history_.push_back({current_.start, lastNewEnd_, replacedHere_, lastOriginal_, current_.end});
      replacedHere_ = false;
      return advance();
    };
    switch (a) {
      case L'y':
        if (!replacedHere_) replaceCurrent();
        if (go()) return true;
        b->setPoint(next_);
        return false;
      case L'n': return go();
      case L',': replaceCurrent(); return true;
      case L'!':
        for (;;) {
          replaceCurrent();
          if (!go()) break;
        }
        b->setPoint(next_);
        return false;
      case L'.': replaceCurrent(); return false;
      case L'^':
        if (history_.empty()) {
          ed_.beep();
          return true;
        }
        next_ = backward_ ? (history_.back().replaced ? history_.back().newEnd : history_.back().origEnd) : history_.back().start;
        history_.pop_back();
        replacedHere_ = false;
        return advance();
      case L'u': undo(false); return true;
      case L'U': undo(true); return true;
      case L'q': return false;
      case L'e': {  // 置換する文字列を edits の次の 1 つに替えて、この一致をそれで置換する（以降もその文字列。再生用。対話の e は QueryReplaceState::editReplacement）
        if (editIndex_ >= edits_.size()) return true;
        to_ = edits_[editIndex_++];
        return answer(L'y');
      }
      case L'r':  // 再帰編集に入る（再生では、ここで止めて続き query-replace-continue を待つ）
      case L'w':  // 一致を消してから再帰編集に入る
        if (a == L'w') deleteCurrent();
        paused_ = true;
        pausedDeleted_ = a == L'w';
        return false;
      default: return true;
    }
  }

  // u（直前の置換を取り消して、その一致をもう一度尋ねる）・U（これまでの置換を全部取り消す）。取り消せたら真
  // （いまの一致を , で置換して留まっているなら、それを戻す。そうでなければ、飛ばした一致を越えて最後に置換した所まで戻す）
  bool undo(bool all) {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return false;
    long long undone = 0;
    for (;;) {
      if (replacedHere_) {
        b->replace(current_.start, lastNewEnd_, lastOriginal_);
        --count_;
        ++undone;
        replacedHere_ = false;
        next_ = current_.start;
        advance();
      } else {
        bool found = false;
        while (!history_.empty()) {
          const Entry e = history_.back();
          history_.pop_back();
          if (!e.replaced) continue;
          b->replace(e.start, e.newEnd, e.original);
          --count_;
          ++undone;
          replacedHere_ = false;
          next_ = e.start;
          advance();
          found = true;
          break;
        }
        if (!found) break;
      }
      if (!all) break;
    }
    if (undone == 0) {
      ed_.message(L"Nothing to undo");
      ed_.beep();
      return false;
    }
    if (all) ed_.message(L"Undid " + std::to_wstring(undone) + (undone == 1 ? L" replacement" : L" replacements"));
    return true;
  }

  // e・E: 置換する文字列を編集して、この一致をそれで置換して次へ（以降の一致もその文字列で置換する）
  void setReplacement(const std::wstring& to) { to_ = to; }
  const std::wstring& replacement() const { return to_; }

  // C-r・C-w の再帰編集の後: いまの一致の頭から探し直す（編集で位置が動いていてもよい）。C-w は一致を消してあるので、そこから次へ
  bool resumeAfterEdit(bool deleted) {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return false;
    const Pos p = std::min<Pos>(current_.start, b->size());
    if (deleted) {
      // 消した所に書いた物を「置換した」とみなす: 同じ質問のまま（y・SPC で次へ）
      current_.start = current_.end = p;
      replacedHere_ = true;
      lastOriginal_.clear();
      lastNewEnd_ = p;
      next_ = p;
      ++count_;
      b->setPoint(p);
      b->isearchMatch.reset();
      return true;
    }
    next_ = p;
    replacedHere_ = false;
    return advance();
  }
  // C-w: 一致を消す（再帰編集に入る前）
  void deleteCurrent() {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return;
    b->replace(current_.start, current_.end, L"");
    b->isearchMatch.reset();
    b->setPoint(current_.start);
  }
  bool hasMatch() const { return !!ed_.buffer(buffer_); }

  // d: これからの置換を diff の形（行ごと）にして返す。置換はしない
  std::wstring diffText() {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return L"";
    std::wstring out = L"--- " + b->name + L"\n+++ " + b->name + L"\n";
    Pos from = replacedHere_ ? next_ : current_.start;
    Pos limit = b->text.markerPos(end_);
    if (backward_) {  // 後ろ向きは、範囲の始めからいまの一致の末尾までを前向きに数える
      from = limit;
      limit = current_.end;
    }
    text::SearchSpec fwd = spec_;
    fwd.backward = false;
    std::map<LineNo, std::vector<text::Match>> byLine;
    for (int guard = 0; guard < 100000; ++guard) {
      if (from > limit) break;
      auto m = findOne(*b, fwd, from, limit);
      if (!m) break;
      if (m->start == m->end) {
        from = m->start + 1;
        continue;
      }
      byLine[b->text.lineOf(m->start)].push_back(*m);
      from = m->end;
    }
    for (const auto& [line, ms] : byLine) {
      const Pos ls = b->text.lineStart(line), le = b->text.lineEnd(line);
      std::wstring oldLine = b->substring(ls, le), newLine;
      Pos at = ls;
      for (const text::Match& m : ms) {
        newLine += b->substring(at, m.start);
        newLine += regex_ ? text::expandReplacement(b->text, spec_, m, to_) : to_;
        at = m.end;
      }
      newLine += b->substring(at, le);
      out += L"@@ -" + std::to_wstring(line + 1) + L" +" + std::to_wstring(line + 1) + L" @@\n-" + oldLine + L"\n+" + newLine + L"\n";
    }
    if (byLine.empty()) out += L"(置換する物はありません)\n";
    return out;
  }

  void finish() {
    if (Buffer* b = ed_.buffer(buffer_)) b->isearchMatch.reset();
    release();
    ed_.message(L"Replaced " + std::to_wstring(count_) + (count_ == 1 ? L" occurrence" : L" occurrences"));
  }

  // 答えを待たずに外された（閉じるボタン・フレームの移動）: 一致の塗りと目印だけ片付ける。何度呼んでもよい
  void abandon() {
    if (Buffer* b = ed_.buffer(buffer_)) b->isearchMatch.reset();
    release();
  }

  long long count() const { return count_; }
  bool canGoBack() const { return !history_.empty(); }
  void note(wchar_t a) { answers_ += a; }
  // 対話の e: 置換する文字列を替えた（再生では edits の次の 1 つで同じことをする）
  void noteEdit(const std::wstring& to) {
    answers_ += L'e';
    edits_.push_back(to);
  }
  bool paused() const { return paused_; }
  bool pausedDeleted() const { return pausedDeleted_; }
  void resume() { paused_ = false; }
  void setEdits(std::vector<std::wstring> e) {
    edits_ = std::move(e);
    editIndex_ = 0;
  }
  void markContinued() { continued_ = true; }
  bool continued() const { return continued_; }
  // 再帰編集に入るとき: ここまでの分を 1 つの呼び出しとして記録の口へ流し（marker は r か w）、続きの分を新しく始める
  // （再帰編集の中のコマンドは、この後に記録される。再生はここで止まり、query-replace-continue が続ける）
  void recordSegmentForEdit(wchar_t marker) {
    answers_ += marker;
    record();
    answers_.clear();
    edits_.clear();
    continued_ = true;
  }
  // 対話で終えたときに、応答の列ごと 1 つの呼び出しとして記録の口へ流す
  void record() {
    if (!ed_.commands().invocationObserver) return;
    Invocation inv;
    if (continued_) {
      inv.name = L"query-replace-continue";
      inv.args = Value::obj({{L"answers", Value::string(answers_)}});
    } else {
      inv.name = regex_ ? L"query-replace-regexp" : L"query-replace";
      inv.args = Value::obj({{L"from", Value::string(from_)}, {L"to", Value::string(initialTo_)}, {L"answers", Value::string(answers_)}});
      if (delimited_) inv.args.set(L"delimited", Value::boolean(true));
      if (backward_) inv.args.set(L"backward", Value::boolean(true));
    }
    if (!edits_.empty()) {
      Value a = Value::array();
      for (const std::wstring& s : edits_) a.list.push_back(Value::string(s));
      inv.args.set(L"edits", a);
    }
    ed_.commands().invocationObserver(inv);
  }
  std::wstring prompt() const {
    return std::wstring(L"Query replacing ") + (backward_ ? L"backward " : L"") + (delimited_ ? L"word " : L"") + (regex_ ? L"regexp " : L"") + from_ + L" with " + to_ +
           L": (? for help)";
  }

 private:
  void release() {
    if (end_.v) {
      if (Buffer* b = ed_.buffer(buffer_)) b->text.removeMarker(end_);
      end_ = {};
    }
  }
  Editor& ed_;
  BufferId buffer_;
  std::wstring from_, to_;
  bool regex_;
  bool delimited_ = false, backward_ = false;
  text::SearchSpec spec_;
  text::MarkerId end_{};
  text::Match current_;
  Pos next_ = 0;
  bool replacedHere_ = false;
  long long count_ = 0;
  struct Entry {
    Pos start = 0, newEnd = 0;   // 通った一致の頭と、置換した後の末尾
    bool replaced = false;
    std::wstring original;       // 置換する前の文字列（u・U で戻す）
    Pos origEnd = 0;             // 通った一致の（置換する前の）末尾（後ろ向きの ^ が戻る先）
  };
  std::vector<Entry> history_;
  std::wstring lastOriginal_;
  Pos lastNewEnd_ = 0;
  std::wstring answers_;
  std::wstring initialTo_;                  // 最初の to（e で替える前。記録する）
  std::vector<std::wstring> edits_;         // e で入れた置換の文字列（記録・再生）
  std::size_t editIndex_ = 0;               // 再生で次に使う edits_ の位置
  bool paused_ = false, pausedDeleted_ = false;  // 再生で r・w に着いて止まっている（続きは query-replace-continue）
  bool continued_ = false;                  // 再帰編集の後の続き（記録は query-replace-continue）
};

// 再帰編集（Emacs の recursive-edit）の間のキー状態。割り当ての無いキーは終えずに普通に処理される（passesThrough）。
// C-M-c（exit-recursive-edit）で戻り、C-]（abort-recursive-edit）で取りやめる（割り当ては keymaps.recursive-edit＝bindings.js の宣言）
class RecursiveEditState final : public KeyState {
 public:
  explicit RecursiveEditState(std::function<void(bool aborted)> done) : done_(std::move(done)) {}
  std::wstring keymapName() const override { return L"recursive-edit"; }
  bool passesThrough() const override { return true; }
  std::wstring prompt() const override { return L"[Recursive edit: C-M-c to resume, C-] to abort]"; }
  void finishEdit(Editor& ed, bool aborted) {
    const auto done = done_;
    ed.popKeyState(this);
    if (done) done(aborted);
  }

 private:
  std::function<void(bool)> done_;
};

// 質問の途中のキー状態。キーを受けない（コマンドが Editor::keyState<QueryReplaceState>() で取り出して操作する）
class QueryReplaceState final : public KeyState {
 public:
  explicit QueryReplaceState(std::shared_ptr<QueryReplace> q) : q_(std::move(q)) {}
  std::wstring keymapName() const override { return L"query-replace"; }
  std::wstring prompt() const override { return q_->prompt(); }
  // 割り当ての無いキーで終える: 結果を記録して終えてから、そのキーを普通に処理する
  void exitAndProcess(Editor& ed) override {
    finishAndRecord(ed);
  }
  void onLeave(Editor&) override {
    if (!suspended_) q_->abandon();
  }

  // u・U: 置換を取り消す（取り消せたときだけ答えの列に積む）
  void undo(Editor& ed, bool all) {
    ed.clearMessage();
    if (q_->undo(all)) q_->note(all ? L'U' : L'u');
    ed.dirty = true;
  }
  // e・E: 置換する文字列をミニバッファで編集し、この一致をその文字列で置換して次へ（C-g は質問ごとやめる）
  void editReplacement(Editor& ed) {
    const auto self = ed.keyState<QueryReplaceState>();
    Editor* e = &ed;
    MinibufferRequest r;
    r.prompt = L"Edit replacement string: ";
    r.initial = q_->replacement();
    r.history = L"replace";
    r.done = [e, self](const std::wstring& to) {
      self->suspended_ = false;
      e->pushKeyState(self);
      self->q_->setReplacement(to);
      self->q_->noteEdit(to);
      self->answerNoNote(*e, L'y');
    };
    r.cancel = [e, self] {
      self->suspended_ = false;
      self->quit(*e);
    };
    suspended_ = true;
    ed.popKeyState(this);
    ed.read(std::move(r));
  }
  // C-r（deleteMatch=false）・C-w（一致を消してから）: 再帰編集に入る。C-M-c で質問に戻り、C-] で質問ごとやめる
  void recursiveEdit(Editor& ed, bool deleteMatch) {
    const auto self = ed.keyState<QueryReplaceState>();
    Editor* e = &ed;
    if (deleteMatch) q_->deleteCurrent();
    // ここまでの分を先に記録する（再帰編集の中のコマンドが、この後に記録されて順序が合う）
    {
      const auto q = q_;
      const wchar_t marker = deleteMatch ? L'w' : L'r';
      ed.afterCommand([q, marker] { q->recordSegmentForEdit(marker); });
    }
    suspended_ = true;
    ed.popKeyState(this);
    ed.pushKeyState(std::make_shared<RecursiveEditState>([e, self, deleteMatch](bool aborted) {
      self->suspended_ = false;
      if (aborted) {
        self->quit(*e);
        return;
      }
      e->pushKeyState(self);
      self->q_->resumeAfterEdit(deleteMatch);
      e->dirty = true;
    }));
  }
  void diff(Editor& ed) { ed.showText(L"*Diff*", q_->diffText()); }

  // query-replace-act ほか: 答えを 1 つ与える。答えの列の語彙は y n , . ! ^ q（記録の answers。AD-2）。終わったら記録して状態を外す
  void answer(Editor& ed, wchar_t a) {
    ed.clearMessage();
    if (a != L'^' || q_->canGoBack()) q_->note(a);
    bool more = false;
    try {
      more = q_->answer(a);
    } catch (const NemError&) {
      // 書き換えを拒まれた（外で書き換わったファイル・読み取り専用など）: Emacs と同じく誤りで query-replace を抜ける（誤りの文をそのまま出す）
      const auto keep = q_;
      ed.popKeyState(this);
      keep->abandon();
      throw;
    }
    if (!more) exitWithRecord(ed);
    ed.dirty = true;
  }
  // e の置換: 答えの列には noteEdit で積み済み（y は積まない）
  void answerNoNote(Editor& ed, wchar_t a) {
    ed.clearMessage();
    if (!q_->answer(a)) exitWithRecord(ed);
    ed.dirty = true;
  }
  // query-replace-exit 以外で終わる（. ! で全部済んだ）・quit: 結果の記録とまとめのメッセージ
  void exitWithRecord(Editor& ed) {
    const auto keep = q_;
    ed.popKeyState(this);
    recordAfter(ed, keep);
    keep->finish();
  }
  // query-replace-quit: 記録せず、まとめのメッセージの後に Quit
  void quit(Editor& ed) {
    const auto keep = q_;
    ed.popKeyState(this);
    if (keep->continued()) {  // 再帰編集で始まった続き: 止まっている再生を終わらせる q を記録する
      keep->note(L'q');
      recordAfter(ed, keep);
    }
    keep->finish();
    ed.message(L"Quit");
  }
  void help(Editor& ed) {
    ed.message(L"SPC/y 置換  , 置換して留まる  DEL/n 飛ばす  ! 全部  . 置換して終わる  ^ 戻る  u 取り消し  U 全部取り消し  e 置換文字列の編集  C-r 再帰編集  C-w 消して再帰編集  C-l 再描画  d diff  RET/q 終わる");
  }

 private:
  bool suspended_ = false;  // ミニバッファ・再帰編集の間は外しても後片付けをしない
  // 記録の呼び出しは、いま動いているコマンドが戻った後に最も外側の呼び出しとして流す（記録の口は入れ子を記録しない）
  static void recordAfter(Editor& ed, const std::shared_ptr<QueryReplace>& q) {
    ed.afterCommand([q] { q->record(); });
  }
  void finishAndRecord(Editor& ed) {
    recordAfter(ed, q_);
    q_->finish();
  }
  std::shared_ptr<QueryReplace> q_;
};

}  // namespace

void registerQueryReplaceCommands(Editor& ed) {
  Editor* e = &ed;
  auto replacer = [e](const std::wstring& name, bool regex) {
    Command& c = e->implement(name, [e, regex](const CallContext& ctx) {
      auto q = std::make_shared<QueryReplace>(*e, ctx.string(L"from"), ctx.string(L"to"), regex, ctx.boolean(L"delimited"), ctx.boolean(L"backward"));
      const bool structured = ctx.has(L"answers");
      bool more = q->advance();
      if (structured || !ctx.calledInteractively) {
        const std::wstring answers = structured ? ctx.string(L"answers") : L"!";
        q->setEdits(editsOf(ctx));
        for (std::size_t i = 0; more && i < answers.size(); ++i) more = q->answer(answers[i]);
        if (q->paused()) {  // r・w で止まった。続きは query-replace-continue
          pausedSession() = q;
          return Value::integer(q->count());
        }
        q->finish();
        return Value::integer(q->count());
      }
      if (more) e->pushKeyState(std::make_shared<QueryReplaceState>(q));
      else q->finish();
      return Value::integer(q->count());
    });
    c.collect = [e, regex](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
      // C-u M-%: 前置引数つきは語の境目に挟まれた一致だけ（Emacs の delimited）。負の前置引数（M-- M-%）は後ろ向き（backward）
      if (prefix && !args.get(L"delimited") && !args.get(L"backward")) args.set(*prefix < 0 ? L"backward" : L"delimited", Value::boolean(true));
      // 検索から置換へ（isearch-query-replace）: from は検索語。to だけ尋ねる
      if (auto pre = queryReplacePrefill()) {
        if (!args.get(L"from")) args.set(L"from", Value::string(*pre));
        queryReplacePrefill().reset();
      }
      if (args.get(L"from") && args.get(L"to")) {
        proceed(std::move(args));
        return;
      }
      // 読み取り専用なら尋ねる前に拒む（features §8）
      if (e->working().readOnly()) throw NemError(L"Buffer is read-only: " + e->working().name);
      const std::wstring head = regex ? L"Query replace regexp" : L"Query replace";
      const std::wstring history = regex ? L"replace-regexp" : L"replace";
      if (const Value* given = args.get(L"from"); given && given->isString() && !given->s.empty()) {
        MinibufferRequest t;
        t.prompt = head + L" " + given->s + L" with: ";
        t.history = history;
        auto cont = proceed;
        t.done = [args, cont](const std::wstring& to) mutable {
          args.set(L"to", Value::string(to));
          cont(args);
        };
        e->read(std::move(t));
        return;
      }
      MinibufferRequest r;
      r.prompt = head + L": ";
      r.history = history;
      auto cont = proceed;
      r.done = [e, args, cont, head, history](const std::wstring& from) mutable {
        if (from.empty()) return;
        args.set(L"from", Value::string(from));
        MinibufferRequest t;
        t.prompt = head + L" " + from + L" with: ";
        t.history = history;
        t.done = [args, cont](const std::wstring& to) mutable {
          args.set(L"to", Value::string(to));
          cont(args);
        };
        e->read(std::move(t));
      };
      e->read(std::move(r));
    };
  };
  replacer(L"query-replace", false);
  replacer(L"query-replace-regexp", true);
  // query-replace-continue: 再帰編集（C-r・C-w）の後の続き（マクロの記録・再生用。answers の r・w で止まった置換を、再帰編集の中のコマンドの後に続ける）
  {
    Command& c = e->implement(L"query-replace-continue", [e](const CallContext& ctx) {
      std::shared_ptr<QueryReplace> q = pausedSession();
      if (!q) throw NemError(L"No query-replace is in progress");
      pausedSession().reset();
      q->markContinued();
      q->resume();
      q->setEdits(editsOf(ctx));
      bool more = q->resumeAfterEdit(q->pausedDeleted());
      const std::wstring answers = ctx.string(L"answers");
      for (std::size_t i = 0; more && i < answers.size(); ++i) more = q->answer(answers[i]);
      if (q->paused()) {
        pausedSession() = q;
        return Value::integer(q->count());
      }
      q->finish();
      return Value::integer(q->count());
    });
    c.collect = nullptr;
  }

  // キー状態 query-replace のコマンド（ad1-commands §7.1。Emacs の query-replace-map の答え。nem はコマンドにする・Emacs に無い追加の名前。
  // docs/deviations.md T-1）。質問の途中だけ効く。割り当ては keymaps.query-replace＝bindings.js の宣言
  auto answerCommand = [e](const std::wstring& name, wchar_t answer, const std::wstring& doc) {
    implementKeyStateCommand<QueryReplaceState>(*e, name, L"query-replace", doc, {},
                                                [e, answer](QueryReplaceState& s, const CallContext&) { s.answer(*e, answer); });
  };
  answerCommand(L"query-replace-act", L'y', L"query-replace の質問の途中だけ。この一致を置換して次へ（SPC・y・Y。query-replace-map の act）");
  answerCommand(L"query-replace-skip", L'n', L"query-replace の質問の途中だけ。置換せず次へ（DEL・n・N。query-replace-map の skip）");
  answerCommand(L"query-replace-act-and-show", L',', L"query-replace の質問の途中だけ。置換して、その一致に留まる（,。query-replace-map の act-and-show）");
  answerCommand(L"query-replace-act-and-exit", L'.', L"query-replace の質問の途中だけ。置換して終わる（.。query-replace-map の act-and-exit）");
  answerCommand(L"query-replace-automatic", L'!', L"query-replace の質問の途中だけ。残りを全部置換する（!。query-replace-map の automatic）");
  answerCommand(L"query-replace-backup", L'^', L"query-replace の質問の途中だけ。1 つ前の一致へ戻る（^。query-replace-map の backup）");
  answerCommand(L"query-replace-exit", L'q', L"query-replace の質問の途中だけ。終わる（変更は残す。RET・q。query-replace-map の exit）");
  // ---- 段 7: query-replace-map の残りの答え（ad1-commands §7.1）
  auto qr = [e](const std::wstring& name, const std::wstring& doc, std::function<void(QueryReplaceState&)> body) {
    implementKeyStateCommand<QueryReplaceState>(*e, name, L"query-replace", doc, {}, [body](QueryReplaceState& s, const CallContext&) { body(s); });
  };
  qr(L"query-replace-undo", L"query-replace の質問の途中だけ。直前の置換を取り消して、その一致をもう一度尋ねる（u。query-replace-map の undo）",
     [e](QueryReplaceState& s) { s.undo(*e, false); });
  qr(L"query-replace-undo-all", L"query-replace の質問の途中だけ。これまでの置換を全部取り消す（U。query-replace-map の undo-all）",
     [e](QueryReplaceState& s) { s.undo(*e, true); });
  qr(L"query-replace-edit-replacement",
     L"query-replace の質問の途中だけ。置換する文字列をミニバッファで編集し、この一致をそれで置換して次へ（e。以降もその文字列。query-replace-map の edit-replacement）",
     [e](QueryReplaceState& s) { s.editReplacement(*e); });
  qr(L"query-replace-edit-replacement-exact-case",
     L"query-replace の質問の途中だけ。query-replace-edit-replacement と同じ（nem に大小の置き換え case-replace は無い。E。query-replace-map の edit-replacement-exact-case）",
     [e](QueryReplaceState& s) { s.editReplacement(*e); });
  qr(L"query-replace-edit", L"query-replace の質問の途中だけ。再帰編集に入る（バッファを自由に編集できる。C-M-c で質問に戻り、C-] で質問ごとやめる）（C-r。query-replace-map の edit）",
     [e](QueryReplaceState& s) { s.recursiveEdit(*e, false); });
  qr(L"query-replace-delete-and-edit", L"query-replace の質問の途中だけ。この一致を消して再帰編集に入る（C-M-c で質問に戻る。書いた物が置換になる）（C-w。query-replace-map の delete-and-edit）",
     [e](QueryReplaceState& s) { s.recursiveEdit(*e, true); });
  qr(L"query-replace-recenter", L"query-replace の質問の途中だけ。いまの行を窓の中央・上・下へ（recenter-top-bottom。C-l。query-replace-map の recenter）",
     [e](QueryReplaceState&) { e->call(L"recenter-top-bottom"); });
  qr(L"query-replace-diff", L"query-replace の質問の途中だけ。これからの置換を diff の形で *Diff* に出す（置換はしない）（d。query-replace-map の diff）",
     [e](QueryReplaceState& s) { s.diff(*e); });
  qr(L"query-replace-scroll-up", L"query-replace の質問の途中だけ。窓を 1 画面分進める（C-v・<next>。query-replace-map の scroll-up）",
     [e](QueryReplaceState&) { e->call(L"scroll-up-command"); });
  qr(L"query-replace-scroll-down", L"query-replace の質問の途中だけ。窓を 1 画面分戻す（M-v・<prior>。query-replace-map の scroll-down）",
     [e](QueryReplaceState&) { e->call(L"scroll-down-command"); });
  auto scrollOther = [e](const wchar_t* command) {
    const WindowId self = e->selectedWindow().id;
    Window* other = nullptr;
    for (auto& w : e->currentFrame().windows)
      if (w->id != self) {
        other = w.get();
        break;
      }
    if (!other) throw NemError(L"No other window to scroll");
    e->selectWindow(other->id);
    try {
      e->call(command);
    } catch (...) {
      e->selectWindow(self);
      throw;
    }
    e->selectWindow(self);
  };
  qr(L"query-replace-scroll-other-window", L"query-replace の質問の途中だけ。ほかの窓を 1 画面分進める（C-M-v・M-<next>。query-replace-map の scroll-other-window）",
     [scrollOther](QueryReplaceState&) { scrollOther(L"scroll-up-command"); });
  qr(L"query-replace-scroll-other-window-down", L"query-replace の質問の途中だけ。ほかの窓を 1 画面分戻す（C-M-S-v・M-<prior>。query-replace-map の scroll-other-window-down）",
     [scrollOther](QueryReplaceState&) { scrollOther(L"scroll-down-command"); });

  // 再帰編集の終わり（recursive-edit のキー状態のコマンド。割り当ては keymaps.recursive-edit）
  auto recursive = [e](const std::wstring& name, const std::wstring& doc, bool aborted) {
    Command& c = e->implement(name, [e, aborted](const CallContext&) {
      const auto st = e->keyState<RecursiveEditState>();
      if (!st) throw NemError(L"No recursive edit is in progress");
      st->finishEdit(*e, aborted);
      return Value::null();
    });
    c.doc = doc;
    c.params.clear();
    c.returnType = L"null";
    c.returns.clear();
    c.recordable = false;
    c.interactive = false;
    c.remote = L"write";
    c.modifying = false;
    c.collect = nullptr;
  };
  recursive(L"exit-recursive-edit", L"再帰編集の間だけ。再帰編集を終えて、元の操作（query-replace の質問）に戻る（C-M-c）", false);
  recursive(L"abort-recursive-edit", L"再帰編集の間だけ。再帰編集を取りやめて、元の操作ごとやめる（C-]）", true);

  implementKeyStateCommand<QueryReplaceState>(ed, L"query-replace-quit", L"query-replace",
                                              L"query-replace の質問の途中だけ。やめる（Quit。C-g・C-]。query-replace-map の quit）", {},
                                              [e](QueryReplaceState& s, const CallContext&) { s.quit(*e); });
  implementKeyStateCommand<QueryReplaceState>(ed, L"query-replace-help", L"query-replace",
                                              L"query-replace の質問の途中だけ。答えの一覧をエコーに出す（?・C-h・<f1>。query-replace-map の help）", {},
                                              [e](QueryReplaceState& s, const CallContext&) { s.help(*e); });
}

}  // namespace nem::core
