// query-replace（features §8・ad1-commands §7.1）。置換の進行（QueryReplace）と、質問の途中のキー状態（QueryReplaceState）。
// 状態はキーを受けない: キーは keymaps.query-replace（bindings.js の宣言）→ query-replace-act ほか 9 つのコマンドで引く。
// 割り当ての無いキーは状態を終えて、そのキーを普通に処理する（exit-and-process。Emacs の replace.el:3674-3682）。
#include <windows.h>

#include "SearchCommon.h"
#include "nem/core/Editor.h"

namespace nem::core {
namespace {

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
  void onLeave(Editor&) override { q_->abandon(); }

  // query-replace-act ほか: 答えを 1 つ与える。答えの列の語彙は y n , . ! ^ q（記録の answers。AD-2）。終わったら記録して状態を外す
  void answer(Editor& ed, wchar_t a) {
    ed.clearMessage();
    if (a != L'^' || q_->canGoBack()) q_->note(a);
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
    keep->finish();
    ed.message(L"Quit");
  }
  void help(Editor& ed) {
    ed.message(L"SPC/y 置換  , 置換して留まる  DEL/n 飛ばす  ! 全部  . 置換して終わる  ^ 戻る  RET/q 終わる");
  }

 private:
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
      auto q = std::make_shared<QueryReplace>(*e, ctx.string(L"from"), ctx.string(L"to"), regex);
      const bool structured = ctx.has(L"answers");
      bool more = q->advance();
      if (structured || !ctx.calledInteractively) {
        const std::wstring answers = structured ? ctx.string(L"answers") : L"!";
        for (std::size_t i = 0; more && i < answers.size(); ++i) more = q->answer(answers[i]);
        q->finish();
        return Value::integer(q->count());
      }
      if (more) e->pushKeyState(std::make_shared<QueryReplaceState>(q));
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
  implementKeyStateCommand<QueryReplaceState>(ed, L"query-replace-quit", L"query-replace",
                                              L"query-replace の質問の途中だけ。やめる（Quit。C-g・C-]。query-replace-map の quit）", {},
                                              [e](QueryReplaceState& s, const CallContext&) { s.quit(*e); });
  implementKeyStateCommand<QueryReplaceState>(ed, L"query-replace-help", L"query-replace",
                                              L"query-replace の質問の途中だけ。答えの一覧をエコーに出す（?・C-h・<f1>。query-replace-map の help）", {},
                                              [e](QueryReplaceState& s, const CallContext&) { s.help(*e); });
}

}  // namespace nem::core
