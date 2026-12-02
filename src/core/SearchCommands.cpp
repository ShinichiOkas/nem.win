// 検索と置換（features §8 query-replace・§9 isearch・§11 大小の規則・§12 正規表現）。照合は本文（役 C の uregex＋UText）。
#include <windows.h>
#include <icu.h>

#include <algorithm>

#include "Words.h"
#include "nem/core/Editor.h"

namespace nem::core {
namespace {

text::SearchSpec makeSpec(const std::wstring& pattern, bool regex, bool backward) {
  text::SearchSpec s;
  s.pattern = pattern;
  s.regex = regex;
  s.backward = backward;
  s.caseFold = !text::patternHasUppercase(pattern, regex);
  return s;
}

// from から 1 件。読めないパターンは NemError。
std::optional<text::Match> findOne(Buffer& b, const text::SearchSpec& spec, Pos from, Pos limit) {
  auto r = text::search(b.text, spec, from, limit);
  if (!r.status.isOk()) throw NemError(r.status.message);
  return r.value;
}

Value searchCommand(Editor& ed, const CallContext& c, const wchar_t* param, bool regex, bool backward) {
  Buffer& b = ed.working();
  const std::wstring pattern = c.string(param);
  if (pattern.empty()) throw NemError(L"検索する文字列が空です");
  long long count = c.integer(L"count", 1);
  bool back = backward;
  if (count < 0) {
    back = !back;
    count = -count;
  }
  const Pos start = b.point();
  Pos p = start;
  const text::SearchSpec spec = makeSpec(pattern, regex, back);
  for (long long i = 0; i < count; ++i) {
    auto m = findOne(b, spec, p, back ? 0 : b.size());
    if (m && regex && !back && m->start == m->end && m->start == p && p < b.size()) m = findOne(b, spec, p + 1, b.size());
    if (!m) throw NemError(L"Search failed: \"" + pattern + L"\"");
    p = back ? m->start : m->end;
  }
  if (count > 0 && c.calledInteractively) b.setMark(start);
  b.setPoint(p);
  return Value::integer(b.point());
}

// ---------------------------------------------------------------- isearch
struct LastSearch {
  std::wstring text, regex;
};

class ISearch final : public KeyReader {
 public:
  ISearch(Editor& ed, bool regex, bool backward, std::shared_ptr<LastSearch> last)
      : regex_(regex), backward_(backward), last_(std::move(last)), buffer_(ed.current().id), origin_(ed.current().point()) {}

  std::wstring prompt() const override {
    std::wstring s;
    if (failing_) s += L"Failing ";
    if (regex_) s += s.empty() ? L"Regexp " : L"Regexp ";
    s += L"I-search";
    if (backward_) s += L" backward";
    s += L": ";
    for (wchar_t c : query_) {  // C-w で改行・タブも足せる。エコーは 1 行なので Emacs と同じ ^J・^I で見せる
      if (c == L'\n') s += L"^J";
      else if (c == L'\t') s += L"^I";
      else s += c;
    }
    if (incomplete_) s += L" [incomplete input]";
    return s;
  }

  bool onText(Editor& ed, const std::wstring& t) override {
    extend(ed, t);
    return true;
  }

  bool onKey(Editor& ed, const std::wstring& k) override {
    Buffer* b = ed.buffer(buffer_);
    if (!b) return false;
    const bool forwardKey = k == L"C-s" || (regex_ && k == L"C-M-s");
    const bool backwardKey = k == L"C-r" || (regex_ && k == L"C-M-r");
    if (forwardKey || backwardKey) {
      again(ed, backwardKey);
    } else if (k == L"DEL") {
      shorten(ed);
    } else if (k == L"RET") {
      finish(ed);
      ed.popReader(this);
    } else if (k == L"C-g") {
      if (failing_ && !query_.empty()) {
        // 失敗している部分を削る（成功するところまで。始めた位置から探し直す。nem.mac の isearchHandle と同じ）
        do shorten(ed);
        while (failing_ && !query_.empty());
      } else {
        b->setPoint(origin_);
        b->isearchMatch.reset();
        cancelled_ = true;
        ed.popReader(this);
        ed.message(L"Quit");
        ed.beep();
      }
    } else if (k == L"C-w") {
      yankWord(ed);
    } else if (k == L"SPC") {
      extend(ed, L" ");
    } else if (key::isSelfInsertable(k)) {
      extend(ed, k);
    } else {
      finish(ed);
      return false;  // 検索を終えてから、そのキーを普通に処理する
    }
    ed.dirty = true;
    return true;
  }

  void onExit(Editor& ed) override {
    if (Buffer* b = ed.buffer(buffer_)) b->isearchMatch.reset();
  }

 private:
  // 検索語の最後の 1 文字（書記素）を消し、始めた位置から探し直す
  void shorten(Editor& ed) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) {
      query_.clear();
      failing_ = false;
      return;
    }
    if (!query_.empty()) {
      if (!yanks_.empty() && yanks_.back().second == query_.size()) {
        // C-w で足した分は 1 まとまりで戻す（Emacs の DEL と同じ単位）
        query_.resize(yanks_.back().first);
        yanks_.pop_back();
      } else {
        text::Text q(query_);
        query_ = q.substring(0, q.size() - 1);
      }
    }
    while (!yanks_.empty() && yanks_.back().second > query_.size()) yanks_.pop_back();
    b->setPoint(origin_);
    b->isearchMatch.reset();
    failing_ = incomplete_ = false;
    repeats_ = 0;
    if (!query_.empty()) find(ed, origin_);
  }

  // advance: 検索語に足した分が本文の何文字に当たるか（C-w は正規表現の逃がしで検索語のほうが長くなる）
  void extend(Editor& ed, const std::wstring& t, std::optional<Pos> advance = std::nullopt, bool yank = false) {
    query_ += t;
    Buffer* b = ed.buffer(buffer_);
    if (!b) return;
    const Pos adv = advance ? *advance : text::graphemeCount(t);
    // いまの一致の頭から探し直す
    Pos from = origin_;
    if (b->isearchMatch) from = backward_ ? b->isearchMatch->second + adv : b->isearchMatch->first;
    else if (yank && backward_) from = origin_ + adv;  // 一致がまだ無い C-r C-w: 足した語がポイントの直後にあるので、そこまでを探す
    find(ed, std::min(from, b->size()));
    ed.dirty = true;
  }

  // C-w（isearch-yank-word-or-char。GNU Emacs と同じ）: ポイント（後ろへの検索ではいまの一致の末尾）から、語の中・語の直後なら
  // その語の終わりまで（語の直後なら次の語の終わりまで）、そうでなければ 1 文字を検索語の末尾に足す。
  // 検索語にまだ大文字が無ければ小文字にして足す（足した語が大小の区別を持ち込まない。Emacs の search-upper-case = not-yanks）。
  // 正規表現の検索では正規表現の記号を逃がして足す。
  void yankWord(Editor& ed) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) return;
    const Pos n = b->size();
    const Pos p = b->isearchMatch ? b->isearchMatch->second : b->point();
    auto wordAt = [&](Pos i) { return wordChar(b->substring(i, i + 1)); };
    Pos e = p;
    if ((p < n && wordAt(p)) || (p > 0 && wordAt(p - 1))) {
      while (e < n && !wordAt(e)) ++e;
      while (e < n && wordAt(e)) ++e;
    } else if (p < n) {
      e = p + 1;
    }
    if (e <= p) {
      ed.message(L"End of buffer");
      ed.beep();
      return;
    }
    std::wstring chunk = b->substring(p, e);
    if (!text::patternHasUppercase(query_, regex_)) {
      std::wstring lower(chunk.size() * 3 + 4, L'\0');
      UErrorCode st = U_ZERO_ERROR;
      const int32_t len = u_strToLower(reinterpret_cast<UChar*>(lower.data()), static_cast<int32_t>(lower.size()), reinterpret_cast<const UChar*>(chunk.data()),
                                       static_cast<int32_t>(chunk.size()), "", &st);
      if (U_SUCCESS(st) && len >= 0 && static_cast<std::size_t>(len) <= lower.size()) {
        lower.resize(static_cast<std::size_t>(len));
        chunk = lower;
      }
    }
    if (regex_) {
      std::wstring quoted;
      for (wchar_t c : chunk) {
        if (std::wstring_view(L"\\^$.|?*+()[]{}-").find(c) != std::wstring_view::npos) quoted += L'\\';
        quoted += c;
      }
      chunk = quoted;
    }
    const std::size_t start = query_.size();
    extend(ed, chunk, e - p, true);
    yanks_.emplace_back(start, query_.size());
  }

  void again(Editor& ed, bool backward) {
    Buffer* b = ed.buffer(buffer_);
    if (query_.empty()) {
      query_ = regex_ ? last_->regex : last_->text;
      backward_ = backward;
      if (!query_.empty()) find(ed, b->point());
      return;
    }
    const bool turned = backward != backward_;
    backward_ = backward;
    if (turned) repeats_ = 0;
    else ++repeats_;
    if (failing_ && !turned) {
      find(ed, backward_ ? b->size() : 0);  // 回り込む
      return;
    }
    Pos from = b->point();
    if (b->isearchMatch) {
      // 重なる一致も 1 つずつ（前へは一致の頭の 1 つ先から、後ろへは末尾の 1 つ前から）。後ろ向きの正規表現は
      // 「頭がいまの一致の頭より前」（末尾の 1 つ前からだと同じ一致にまた当たる）
      if (turned) from = backward_ ? b->isearchMatch->second : b->isearchMatch->first;
      else if (backward_) from = regex_ ? b->isearchMatch->first : std::max<Pos>(0, b->isearchMatch->second - 1);
      else from = std::min(b->size(), b->isearchMatch->first + 1);
    }
    find(ed, from);
  }

  void find(Editor& ed, Pos from) {
    Buffer* b = ed.buffer(buffer_);
    incomplete_ = false;
    std::optional<text::Match> m;
    try {
      m = findOne(*b, makeSpec(query_, regex_, backward_), from, backward_ ? 0 : b->size());
    } catch (const NemError&) {
      incomplete_ = true;
      return;
    }
    if (!m) {
      failing_ = true;
      ed.beep();
      return;
    }
    failing_ = false;
    good_ = query_;
    b->isearchMatch = std::make_pair(m->start, m->end);
    b->setPoint(backward_ ? m->start : m->end);
    if (Window* w = ed.windowShowing(buffer_)) w->followCursor = true;
  }

  // 始めた位置から from の向きで探して target に着くまでの回数（着かなければ 0）
  static long long stepsTo(Buffer& b, const text::SearchSpec& spec, Pos from, Pos target) {
    Pos p = from;
    for (long long n = 1; n <= 10000; ++n) {
      auto m = findOne(b, spec, p, spec.backward ? 0 : b.size());
      if (m && spec.regex && !spec.backward && m->start == m->end && m->start == p && p < b.size()) m = findOne(b, spec, p + 1, b.size());
      if (!m) return 0;
      p = spec.backward ? m->start : m->end;
      if (p == target) return n;
    }
    return 0;
  }

  // 抜けたときの結果を、始めた位置から再生して同じ位置に着く呼び出しにして記録の口へ流す
  void record(Editor& ed, Buffer& b) {
    if (cancelled_ || failing_ || incomplete_ || query_.empty() || !b.isearchMatch || !ed.commands().invocationObserver) return;
    auto emit = [&](bool backward, long long count) {
      Invocation inv;
      inv.name = std::wstring(regex_ ? L"re-search-" : L"search-") + (backward ? L"backward" : L"forward");
      inv.args = Value::obj();
      inv.args.set(regex_ ? L"regexp" : L"string", Value::string(query_));
      if (count != 1) inv.args.set(L"count", Value::integer(count));
      ed.commands().invocationObserver(inv);
    };
    const Pos target = b.point();
    try {
      if (const long long n = stepsTo(b, makeSpec(query_, regex_, backward_), origin_, target)) {
        emit(backward_, n);
        return;
      }
      const Pos farEnd = backward_ ? b.isearchMatch->second : b.isearchMatch->first;
      if (const long long k = stepsTo(b, makeSpec(query_, regex_, !backward_), origin_, farEnd)) {
        if (stepsTo(b, makeSpec(query_, regex_, backward_), farEnd, target) == 1) {
          emit(!backward_, k);
          emit(backward_, 1);
          return;
        }
      }
    } catch (const NemError&) {
      return;
    }
    emit(backward_, repeats_ + 1);
  }

  void finish(Editor& ed) {
    Buffer* b = ed.buffer(buffer_);
    if (!query_.empty()) (regex_ ? last_->regex : last_->text) = query_;
    if (!b) return;
    record(ed, *b);
    b->isearchMatch.reset();
    if (!cancelled_ && b->point() != origin_) {
      b->setMark(origin_);
      ed.message(L"Mark saved where search started");
    }
  }

  bool regex_, backward_;
  std::shared_ptr<LastSearch> last_;
  BufferId buffer_;
  Pos origin_;
  std::wstring query_, good_;
  bool failing_ = false, incomplete_ = false, cancelled_ = false;
  long long repeats_ = 0;
  std::vector<std::pair<std::size_t, std::size_t>> yanks_;  // C-w で足した検索語の範囲 [始まり, 終わり)（DEL が 1 まとまりで戻す）
};

// ---------------------------------------------------------------- query-replace
class QueryReplace : public std::enable_shared_from_this<QueryReplace> {
 public:
  QueryReplace(Editor& ed, std::wstring from, std::wstring to, bool regex) : ed_(ed), from_(std::move(from)), to_(std::move(to)), regex_(regex) {
    Buffer& b = ed.working();
    buffer_ = b.id;
    if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);
    if (from_.empty()) throw NemError(L"検索する文字列が空です");
    spec_ = makeSpec(from_, regex_, false);
    Pos start = b.point(), end = b.size();
    if (b.markActive) {
      if (auto r = b.region()) {
        start = r->first;
        end = r->second;
      }
    }
    b.markActive = false;
    end_ = b.text.addMarker(end, text::InsertionType::Advance);
    next_ = start;
  }
  ~QueryReplace() { release(); }

  // 次の一致へ。無ければ偽。
  bool advance() {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return false;
    Pos from = next_;
    const Pos limit = b->text.markerPos(end_);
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
    b->replace(current_.start, current_.end, with);
    const Pos after = current_.end + (b->size() - before);
    next_ = after;
    b->setPoint(after);
    b->isearchMatch.reset();
    replacedHere_ = true;
    ++count_;
  }

  // 応答 1 文字。終わったら偽。
  bool answer(wchar_t a) {
    Buffer* b = ed_.buffer(buffer_);
    if (!b) return false;
    auto go = [&] {
      if (!replacedHere_) next_ = current_.end;
      history_.push_back(current_.start);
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
        next_ = history_.back();
        history_.pop_back();
        replacedHere_ = false;
        return advance();
      case L'q': return false;
      default: return true;
    }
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
  // 対話で終えたときに、応答の列ごと 1 つの呼び出しとして記録の口へ流す
  void record() {
    if (!ed_.commands().invocationObserver) return;
    Invocation inv;
    inv.name = regex_ ? L"query-replace-regexp" : L"query-replace";
    inv.args = Value::obj({{L"from", Value::string(from_)}, {L"to", Value::string(to_)}, {L"answers", Value::string(answers_)}});
    ed_.commands().invocationObserver(inv);
  }
  std::wstring prompt() const {
    return std::wstring(L"Query replacing ") + (regex_ ? L"regexp " : L"") + from_ + L" with " + to_ + L": (? for help)";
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
  text::SearchSpec spec_;
  text::MarkerId end_{};
  text::Match current_;
  Pos next_ = 0;
  bool replacedHere_ = false;
  long long count_ = 0;
  std::vector<Pos> history_;
  std::wstring answers_;
};

class QueryReplaceReader final : public KeyReader {
 public:
  explicit QueryReplaceReader(std::shared_ptr<QueryReplace> q) : q_(std::move(q)) { wantsASCII = true; }
  std::wstring prompt() const override { return q_->prompt(); }
  void onExit(Editor&) override { q_->abandon(); }
  bool onKey(Editor& ed, const std::wstring& k) override {
    wchar_t a = 0;
    if (k == L"SPC" || k == L"y") a = L'y';
    else if (k == L"DEL" || k == L"n") a = L'n';
    else if (k == L"RET" || k == L"q") a = L'q';
    else if (k == L"," || k == L"!" || k == L"." || k == L"^") a = k[0];
    else if (k == L"C-g") {
      q_->finish();
      ed.popReader(this);
      ed.message(L"Quit");
      return true;
    } else if (k == L"?") {
      ed.message(L"SPC/y 置換  , 置換して留まる  DEL/n 飛ばす  ! 全部  . 置換して終わる  ^ 戻る  RET/q 終わる");
      return true;
    } else if (k.size() == 1) {
      ed.beep();
      return true;
    } else {
      q_->record();
      q_->finish();
      return false;
    }
    ed.clearMessage();
    if (a != L'^' || q_->canGoBack()) q_->note(a);
    if (!q_->answer(a)) {
      auto q = q_;
      ed.popReader(this);
      q->record();
      q->finish();
    }
    return true;
  }

 private:
  std::shared_ptr<QueryReplace> q_;
};

}  // namespace

void registerSearchCommands(Editor& ed) {
  Editor* e = &ed;
  auto last = std::make_shared<LastSearch>();
  auto isearch = [e, last](const std::wstring& name, bool regex, bool backward) {
    Command& c = e->implement(name, [e, last, regex, backward](const CallContext&) {
      e->pushReader(std::make_shared<ISearch>(*e, regex, backward, last));
      return Value::null();
    });
    c.collect = nullptr;
  };
  isearch(L"isearch-forward", false, false);
  isearch(L"isearch-backward", false, true);
  isearch(L"isearch-forward-regexp", true, false);
  isearch(L"isearch-backward-regexp", true, true);

  auto searcher = [e](const std::wstring& name, const wchar_t* param, bool regex, bool backward, const std::wstring& prompt) {
    Command& c = e->implement(name, [e, param, regex, backward](const CallContext& ctx) { return searchCommand(*e, ctx, param, regex, backward); });
    const Editor::Collect ask = e->askString(param, [prompt] {
      MinibufferRequest r;
      r.prompt = prompt;
      r.history = L"minibuffer";
      return r;
    });
    // 前置引数は何個目か（concepts §12.2）
    c.collect = [ask](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
      if (prefix && !args.get(L"count")) args.set(L"count", Value::integer(*prefix));
      ask(prefix, std::move(args), proceed);
    };
  };
  searcher(L"search-forward", L"string", false, false, L"Search: ");
  searcher(L"search-backward", L"string", false, true, L"Search backward: ");
  searcher(L"re-search-forward", L"regexp", true, false, L"RE search: ");
  searcher(L"re-search-backward", L"regexp", true, true, L"RE search backward: ");

  auto replacer = [e](const std::wstring& name, bool regex) {
    Command& c = e->implement(name, [e, regex](const CallContext& ctx) {
      auto q = std::make_shared<QueryReplace>(*e, ctx.string(L"from"), ctx.string(L"to"), regex);
      const bool structured = ctx.has(L"answers");
      bool more = q->advance();
      if (structured || !ctx.calledInteractively) {
        const std::wstring answers = structured ? ctx.string(L"answers") : L"!";
        for (std::size_t i = 0; more && i < answers.size(); ++i) more = q->answer(answers[i]);
        q->finish();
        return Value::integer(q->count());
      }
      if (more) e->pushReader(std::make_shared<QueryReplaceReader>(q));
      else q->finish();
      return Value::integer(q->count());
    });
    c.collect = [e, regex](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"from") && args.get(L"to")) {
        proceed(std::move(args));
        return;
      }
      // 読み取り専用なら尋ねる前に拒む（features §8）
      if (e->working().readOnly()) throw NemError(L"Buffer is read-only: " + e->working().name);
      const std::wstring head = regex ? L"Query replace regexp" : L"Query replace";
      const std::wstring history = regex ? L"replace-regexp" : L"replace";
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
}

}  // namespace nem::core
