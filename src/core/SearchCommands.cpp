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

// isearch のキー状態（ad1-commands §5.1・§6）。キーは keymaps.isearch（bindings.js の宣言）が isearch-* のコマンドへ引く。
// この型はキーを受けない。コマンド（下の registerSearchCommands）が Editor::keyState<ISearch>() で取り出して操作する
class ISearch final : public KeyState {
 public:
  ISearch(Editor& ed, bool regex, bool backward, std::shared_ptr<LastSearch> last)
      : regex_(regex), backward_(backward), last_(std::move(last)), buffer_(ed.current().id), origin_(ed.current().point()) {}

  std::wstring keymapName() const override { return L"isearch"; }
  std::wstring printingCommand() const override { return L"isearch-printing-char"; }
  bool allowsPrefix() const override { return true; }  // isearch-allow-prefix（既定 t）
  void exitAndProcess(Editor& ed) override { finish(ed); }  // 割り当ての無いキーで終える: 結果を確定・記録してから、そのキーを普通に処理する
  void onLeave(Editor& ed) override {
    if (Buffer* b = ed.buffer(buffer_)) b->isearchMatch.reset();
  }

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

  // ---- 状態のコマンドの本体（コマンドは registerSearchCommands。検索の向き・回数・文字は引数で受ける）

  // isearch-repeat-forward・isearch-repeat-backward: 次の（向きを替えたときは同じ一致から逆向きの）一致へ。count 回。負は逆向き
  void repeat(Editor& ed, bool backward, long long count) {
    if (!alive(ed)) return;
    if (count < 0) {
      backward = !backward;
      count = -count;
    }
    for (long long i = 0; i < count; ++i) {
      again(ed, backward);
      if (failing_) break;  // 失敗したら繰り返さない（次の呼び出しで回り込む）
    }
    ed.dirty = true;
  }

  // isearch-delete-char
  void deleteChar(Editor& ed) {
    if (!alive(ed)) return;
    shorten(ed);
    ed.dirty = true;
  }

  // isearch-exit: 終える（ポイントは動かさない。マークを置き、結果を記録する）
  void exit(Editor& ed, bool interactive) {
    finish(ed, interactive);
    ed.popKeyState(this);
  }

  // isearch-abort: 失敗している部分があれば成功するところまで削る。成功していれば始めた位置に戻ってやめる（Quit・記録しない）
  void abort(Editor& ed) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) {
      ed.popKeyState(this);
      return;
    }
    if (failing_ && !query_.empty()) {
      // 失敗している部分を削る（成功するところまで。始めた位置から探し直す。nem.mac の isearchHandle と同じ）
      do shorten(ed);
      while (failing_ && !query_.empty());
    } else {
      b->setPoint(origin_);
      b->isearchMatch.reset();
      cancelled_ = true;
      ed.popKeyState(this);
      ed.message(L"Quit");
      ed.beep();
    }
    ed.dirty = true;
  }

  // isearch-printing-char: 検索語の末尾に text を count 回足し、いまの一致の頭から探し直す
  void printingChar(Editor& ed, const std::wstring& text, long long count) {
    if (!alive(ed)) return;
    std::wstring all;
    for (long long i = 0; i < std::max<long long>(count, 1); ++i) all += text;
    extend(ed, all);
    ed.dirty = true;
  }

  // isearch-yank-word-or-char: ポイントの語（語でなければ 1 文字）を検索語へ足す。count 個分
  void yankWordOrChar(Editor& ed, long long count) {
    if (!alive(ed)) return;
    yankWord(ed, std::max<long long>(count, 1));
    ed.dirty = true;
  }

 private:
  // 検索していた本文がまだあるか（無ければ状態を外す）
  bool alive(Editor& ed) {
    if (ed.buffer(buffer_)) return true;
    ed.popKeyState(this);
    return false;
  }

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

  // isearch-yank-word-or-char（GNU Emacs の isearch--yank-char-or-syntax と同じ条件。isearch.el 2780-2795・issue #61）:
  // ポイント（後ろへの検索ではいまの一致の末尾）の文字（char-after）か、その次の文字が語の文字なら forward-word（間の非語を飛ばして語の終わりまで）、
  // そうでなければ forward-char（1 文字）。これを count 回。ポイントの直前の文字は見ない。
  // 検索語にまだ大文字が無ければ小文字にして足す（足した語が大小の区別を持ち込まない。Emacs の search-upper-case = not-yanks）。
  // 正規表現の検索では正規表現の記号を逃がして足す。
  // 語の文字は concepts §3.4（forward-word と同じ定義。_ を含む。決定: forward-word を呼ぶ条件なので、語の定義を forward-word とそろえる）
  void yankWord(Editor& ed, long long count) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) return;
    const Pos n = b->size();
    const Pos p = b->isearchMatch ? b->isearchMatch->second : b->point();
    auto wordAt = [&](Pos i) { return i >= 0 && i < n && wordChar(b->substring(i, i + 1)); };
    Pos e = p;
    for (long long i = 0; i < count && e < n; ++i) {
      if (wordAt(e) || wordAt(e + 1)) {
        while (e < n && !wordAt(e)) ++e;
        while (e < n && wordAt(e)) ++e;
      } else {
        ++e;
      }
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
  // 記録の呼び出しは、いま動いているコマンド（isearch-exit など）が戻った後に、最も外側の呼び出しとして流す（記録の口は入れ子を記録しない）
  void record(Editor& ed, Buffer& b) {
    if (cancelled_ || failing_ || incomplete_ || query_.empty() || !b.isearchMatch || !ed.commands().invocationObserver) return;
    auto calls = std::make_shared<std::vector<Invocation>>();
    auto emit = [&](bool backward, long long count) {
      Invocation inv;
      inv.name = std::wstring(regex_ ? L"re-search-" : L"search-") + (backward ? L"backward" : L"forward");
      inv.args = Value::obj();
      inv.args.set(regex_ ? L"regexp" : L"string", Value::string(query_));
      if (count != 1) inv.args.set(L"count", Value::integer(count));
      calls->push_back(std::move(inv));
    };
    const Pos target = b.point();
    try {
      if (const long long n = stepsTo(b, makeSpec(query_, regex_, backward_), origin_, target)) {
        emit(backward_, n);
      } else {
        bool done = false;
        const Pos farEnd = backward_ ? b.isearchMatch->second : b.isearchMatch->first;
        if (const long long k = stepsTo(b, makeSpec(query_, regex_, !backward_), origin_, farEnd)) {
          if (stepsTo(b, makeSpec(query_, regex_, backward_), farEnd, target) == 1) {
            emit(!backward_, k);
            emit(backward_, 1);
            done = true;
          }
        }
        if (!done) emit(backward_, repeats_ + 1);
      }
    } catch (const NemError&) {
      return;
    }
    Editor* e = &ed;
    ed.afterCommand([e, calls] {
      if (!e->commands().invocationObserver) return;
      for (const Invocation& inv : *calls) e->commands().invocationObserver(inv);
    });
  }

  // recordResult: 結果を記録の口へ流すか（対話で終えたときだけ。call-command・MCP・AI のツールから終えても記録しない）
  void finish(Editor& ed, bool recordResult = true) {
    Buffer* b = ed.buffer(buffer_);
    if (!query_.empty()) (regex_ ? last_->regex : last_->text) = query_;
    if (!b) return;
    if (recordResult) record(ed, *b);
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
      if (auto old = e->keyState<ISearch>()) {  // 検索中にもう一度始めたら、前の検索を終えて（結果を確定・記録して）新しく始める
        old->exitAndProcess(*e);
        e->popKeyState(old.get());
      }
      e->pushKeyState(std::make_shared<ISearch>(*e, regex, backward, last));
      return Value::null();
    });
    c.collect = nullptr;
  };
  isearch(L"isearch-forward", false, false);
  isearch(L"isearch-backward", false, true);
  isearch(L"isearch-forward-regexp", true, false);
  isearch(L"isearch-backward-regexp", true, true);

  // キー状態 isearch のコマンド（ad1-commands §6.2。割り当ては keymaps.isearch＝bindings.js の宣言）。検索中だけ効く:
  // 検索中でなければ誤り「isearch is not active」（call-command・MCP・AI のツール・M-x のどこから呼んでも）。remote: write・rec: false
  // （検索の結果は終えたとき 1 つの search-forward などで記録する。AD-2・§5.3）・int: false・戻り値 null
  auto stateCommand = [e](const std::wstring& name, const std::wstring& doc, std::vector<Param> params,
                          std::function<void(ISearch&, const CallContext&)> body) {
    Command& c = e->implement(name, [e, body](const CallContext& ctx) {
      const std::shared_ptr<ISearch> s = e->keyState<ISearch>();  // 最上位にある検索の状態だけ。終えた後は無い
      if (!s) throw NemError(L"isearch is not active");
      body(*s, ctx);
      return Value::null();
    });
    c.doc = doc;
    c.params = std::move(params);
    c.returnType = L"null";
    c.returns.clear();
    c.recordable = false;
    c.interactive = false;
    c.remote = L"write";
    c.modifying = false;
    c.collect = nullptr;
  };
  stateCommand(L"isearch-repeat-forward", L"検索中だけ。次の一致へ進む（向きを替えたときは同じ一致から逆向き）。検索語が空なら前回の語。失敗した後にもう一度で先頭から回り込む。count 回、負は逆向き（isearch-mode-map の C-s・C-M-s）",
               {Param::count()}, [e](ISearch& s, const CallContext& c) { s.repeat(*e, false, c.integer(L"count", 1)); });
  stateCommand(L"isearch-repeat-backward", L"検索中だけ。前の一致へ戻る（向きを替えたときは同じ一致から逆向き）。count 回、負は逆向き（isearch-mode-map の C-r・C-M-r）",
               {Param::count()}, [e](ISearch& s, const CallContext& c) { s.repeat(*e, true, c.integer(L"count", 1)); });
  stateCommand(L"isearch-delete-char", L"検索中だけ。検索語の最後の 1 文字（C-w で足した分は 1 まとまり）を消して、始めた位置から探し直す（isearch-mode-map の DEL）",
               {}, [e](ISearch& s, const CallContext&) { s.deleteChar(*e); });
  stateCommand(L"isearch-exit", L"検索中だけ。検索を終える（ポイントは動かさない。マークを置き、結果を search-forward などの形で記録する）（isearch-mode-map の RET）",
               {}, [e](ISearch& s, const CallContext& c) { s.exit(*e, c.calledInteractively); });
  stateCommand(L"isearch-abort", L"検索中だけ。失敗している部分があれば成功するところまで検索語を削る。成功していれば始めた位置に戻って検索をやめる（Quit。記録しない）（isearch-mode-map の C-g）",
               {}, [e](ISearch& s, const CallContext&) { s.abort(*e); });
  stateCommand(L"isearch-yank-word-or-char", L"検索中だけ。ポイントの語（語でなければ 1 文字）を検索語の末尾に足す。count 個分（isearch-mode-map の C-w。Emacs の isearch-yank-word-or-char と同じ）",
               {Param::count(1, L"足す語・文字の数")}, [e](ISearch& s, const CallContext& c) { s.yankWordOrChar(*e, c.integer(L"count", 1)); });
  stateCommand(L"isearch-printing-char",
               L"検索中だけ。文字を検索語の末尾に足し、いまの一致の頭から探し直す。文字キー・SPC・S-SPC・C-j（改行）・TAB（タブ）・IME の確定列が呼ぶ（text 省略で呼んだキーの文字）",
               {Param::optional(L"text", L"string", L"足す文字列（省略で呼んだキーの文字）"), Param::count(1, L"text を足す回数")},
               [e](ISearch& s, const CallContext& c) {
                 std::wstring text = c.string(L"text");
                 if (!c.has(L"text")) {
                   const auto ev = key::eventText(e->lastCommandEvent());  // 呼んだキーの文字（Emacs の last-command-event）
                   if (!ev) throw NemError(L"isearch-printing-char needs text");
                   text = *ev;
                 }
                 s.printingChar(*e, text, c.integer(L"count", 1));
               });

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
