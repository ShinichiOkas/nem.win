// 検索と置換（features §8 query-replace・§9 isearch・§11 大小の規則・§12 正規表現）。照合は本文（役 C の uregex＋UText）。
#include <windows.h>
#include <icu.h>

#include <algorithm>
#include <cwctype>
#include <functional>
#include <map>

#include "CharFold.h"
#include "SearchCommon.h"
#include "Words.h"
#include "nem/core/Editor.h"

namespace nem::core {
namespace {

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
    // 空の一致も採る（Emacs の search_buffer_re は一致の終わりへ進めるだけで、空の一致を飛ばさない。count 回とも同じ位置のこともある）
    const auto m = findOne(b, spec, p, back ? 0 : b.size());
    if (!m) throw NemError(L"Search failed: \"" + pattern + L"\"");
    p = back ? m->start : m->end;
  }
  if (count > 0 && c.calledInteractively) b.pushMark(start);
  b.setPoint(p);
  return Value::integer(b.point());
}

// ---------------------------------------------------------------- isearch
struct LastSearch {
  std::wstring text, regex;                   // 前回の語（C-s で語が空のときに使う。ring の先頭と同じ）
  std::vector<std::wstring> ring, regexRing;  // 検索の履歴（新しい順。Emacs の search-ring・regexp-search-ring。最大 16）
};

constexpr std::size_t kSearchRingMax = 16;

void updateRing(LastSearch& l, const std::wstring& s, bool regex) {
  std::vector<std::wstring>& ring = regex ? l.regexRing : l.ring;
  ring.erase(std::remove(ring.begin(), ring.end(), s), ring.end());
  ring.insert(ring.begin(), s);
  if (ring.size() > kSearchRingMax) ring.resize(kSearchRingMax);
  (regex ? l.regex : l.text) = s;
}

// ICU の正規表現で字面の文字にする（ASCII の記号は \ で逃がす）
std::wstring quoteRegex(const std::wstring& s) {
  std::wstring r;
  for (wchar_t c : s) {
    if (c > 32 && c < 127 && !((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'))) r += L'\\';
    r += c;
  }
  return r;
}

bool isWordCodeUnit(wchar_t c) { return wordChar(std::wstring(1, c)); }

// 空白の連なりを [ \t]+ にする（Emacs の search-whitespace-regexp の既定 "[ \t]+"。改行は含めない。regex-emacs.c の ' ' の扱い: 逃がした空白・
// 文字クラスの中は触らず、空白の連なりの後ろが繰り返し（* + ? \{）なら字面のまま。checkRepetition=false は文字列の検索〈regexp-quote 済み〉）
std::wstring laxWhitespace(const std::wstring& pattern, bool checkRepetition = true) {
  std::wstring r;
  bool inClass = false;
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    const wchar_t c = pattern[i];
    if (c == L'\\' && i + 1 < pattern.size()) {
      r += c;
      r += pattern[++i];
      continue;
    }
    if (c == L'[') inClass = true;
    else if (c == L']') inClass = false;
    if (c == L' ' && !inClass) {
      std::size_t j = i;
      while (j + 1 < pattern.size() && pattern[j + 1] == L' ') ++j;
      const std::size_t after = j + 1;
      const bool repeat = checkRepetition && after < pattern.size() &&
                          (pattern[after] == L'*' || pattern[after] == L'+' || pattern[after] == L'?' ||
                           (pattern[after] == L'\\' && after + 1 < pattern.size() && pattern[after + 1] == L'{'));
      if (repeat) r.append(j - i + 1, L' ');
      else r += L"[ \\t]+";
      i = j;
      continue;
    }
    r += c;
  }
  return r;
}

// word-search-regexp（Emacs。語の列を非語の連なりでつなぎ、前後を語の境目にする）
std::wstring wordRegexp(const std::wstring& q) {
  if (q.empty()) return q;
  std::vector<std::wstring> words;
  std::wstring cur;
  for (wchar_t c : q) {
    if (isWordCodeUnit(c)) cur += c;
    else if (!cur.empty()) {
      words.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) words.push_back(cur);
  if (words.empty()) return L"\\W+";
  std::wstring r = isWordCodeUnit(q.front()) ? L"\\b" : L"\\W+";
  for (std::size_t i = 0; i < words.size(); ++i) {
    if (i) r += L"\\W+";
    r += quoteRegex(words[i]);
  }
  r += isWordCodeUnit(q.back()) ? L"\\b" : L"\\W+";
  return r;
}

class ISearch;
void startISearch(Editor& e, const std::shared_ptr<LastSearch>& last, bool regex, bool backward);

// isearch のキー状態（ad1-commands §5.1・§6）。キーは keymaps.isearch（bindings.js の宣言）が isearch-* のコマンドへ引く。
// この型はキーを受けない。コマンド（下の registerSearchCommands）が Editor::keyState<ISearch>() で取り出して操作する
class ISearch final : public KeyState {
 public:
  ISearch(Editor& ed, bool regex, bool backward, std::shared_ptr<LastSearch> last)
      : regex_(regex), backward_(backward), last_(std::move(last)), buffer_(ed.current().id), origin_(ed.current().point()), ed_(&ed) {}

  std::wstring keymapName() const override { return L"isearch"; }
  std::wstring printingCommand() const override { return L"isearch-printing-char"; }
  bool allowsPrefix() const override { return true; }  // isearch-allow-prefix（既定 t）
  void exitAndProcess(Editor& ed) override { finish(ed); }  // 割り当ての無いキーで終える: 結果を確定・記録してから、そのキーを普通に処理する
  void onLeave(Editor& ed) override {
    if (Buffer* b = ed.buffer(buffer_)) b->isearchMatch.reset();
  }

  std::wstring prompt() const override { return promptHead() + (incomplete_ ? L" [incomplete input]" : L""); }

  // ---- 状態のコマンドの本体（コマンドは registerSearchCommands。検索の向き・回数・文字は引数で受ける）

  // isearch-repeat-forward・isearch-repeat-backward: 次の（向きを替えたときは同じ一致から逆向きの）一致へ。count 回。負は逆向き
  void repeat(Editor& ed, bool backward, long long count) {
    if (!alive(ed)) return;
    charFoldLax_ = false;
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
      cancel(ed);
    }
    ed.dirty = true;
  }

  // isearch-cancel（ESC ESC ESC）: 検索をやめて始めた位置に戻る（成功・失敗にかかわらず。Quit）
  void cancel(Editor& ed) {
    if (Buffer* b = ed.buffer(buffer_)) {
      b->setPoint(origin_);
      b->isearchMatch.reset();
    }
    cancelled_ = true;
    ed.popKeyState(this);
    ed.message(L"Quit");
    ed.beep();
    ed.dirty = true;
  }

  // isearch-printing-char: 検索語の末尾に text を count 回足し、いまの一致の頭から探し直す
  void printingChar(Editor& ed, const std::wstring& text, long long count) {
    if (!alive(ed)) return;
    charFoldLax_ = true;
    std::wstring all;
    for (long long i = 0; i < std::max<long long>(count, 1); ++i) all += text;
    extend(ed, all);
    ed.dirty = true;
  }

  // isearch-yank-word-or-char・isearch-yank-symbol-or-char: ポイントの語（語でなければ 1 文字）を検索語へ足す。count 個分
  // （GNU Emacs の isearch--yank-char-or-syntax と同じ条件。isearch.el 2780-2795・issue #61）:
  // ポイント（後ろへの検索ではいまの一致の末尾）の文字（char-after）か、その次の文字が語の文字なら forward-word（間の非語を飛ばして語の終わりまで）、
  // そうでなければ forward-char（1 文字）。これを count 回。ポイントの直前の文字は見ない。
  // 語の文字は Emacs の語の構文 w（`_` は含めない。isearch--yank-char-or-syntax の '(?w)。features §9）。symbol=true（C-M-w の isearch-yank-symbol-or-char）は
  // 語の構文 w と記号の構文 _（'(?w ?_)）で、`_` も語の字に数える
  void yankWordOrChar(Editor& ed, long long count, bool symbol = false) {
    if (!alive(ed)) return;
    count = std::max<long long>(count, 1);
    yankFrom(ed, [count, symbol](Buffer& b, Pos p) -> std::optional<Pos> {
      const Pos n = b.size();
      auto wordAt = [&](Pos i) {
        if (i < 0 || i >= n) return false;
        const std::wstring g = b.substring(i, i + 1);
        return symbol ? wordChar(g) : wordSyntaxChar(g);  // 語の構文 w は _ を含めない（記号 _ は C-M-w だけ）
      };
      Pos e = p;
      for (long long i = 0; i < count && e < n; ++i) {
        if (wordAt(e) || wordAt(e + 1)) {
          while (e < n && !wordAt(e)) ++e;
          while (e < n && wordAt(e)) ++e;
        } else {
          ++e;
        }
      }
      return e;
    });
  }

  // isearch-yank-char: ポイントの文字を count 文字検索語へ足す
  void yankChar(Editor& ed, long long count) {
    if (!alive(ed)) return;
    count = std::max<long long>(count, 1);
    yankFrom(ed, [count](Buffer& b, Pos p) -> std::optional<Pos> { return std::min<Pos>(b.size(), p + count); });
  }

  // isearch-yank-line: ポイントから行末まで（行末にいれば次の行の末尾まで）を count 行分
  void yankLine(Editor& ed, long long count) {
    if (!alive(ed)) return;
    count = std::max<long long>(count, 1);
    yankFrom(ed, [count](Buffer& b, Pos p) -> std::optional<Pos> {
      const LineNo line = b.text.lineOf(p);
      const bool atEol = p == b.text.lineEnd(line);
      const LineNo target = std::min<LineNo>(b.text.lineCount() - 1, line + (atEol ? count : count - 1));
      return b.text.lineEnd(target);
    });
  }

  // isearch-yank-until-char: ポイントから、次の ch（count 個目）の手前までを検索語へ足す
  void yankUntilChar(Editor& ed, const std::wstring& ch, long long count) {
    if (!alive(ed)) return;
    count = std::max<long long>(count, 1);
    yankFrom(ed, [&ed, ch, count](Buffer& b, Pos p) -> std::optional<Pos> {
      const text::SearchSpec spec = makeSpec(ch, false, false);
      Pos from = p;
      std::optional<text::Match> m;
      for (long long i = 0; i < count; ++i) {
        m = findOne(b, spec, from, b.size());
        if (!m) break;
        from = m->end;
      }
      if (!m) {
        ed.message(L"`" + ch + L"' not found");
        return p;
      }
      return m->start;
    });
  }

  // isearch-yank-kill（C-y）・isearch-yank-pop-only（M-y）
  void yankKill(Editor& ed) {
    if (!alive(ed)) return;
    const auto k = ed.currentKill(0);
    if (!k) throw NemError(L"Kill ring is empty");
    yankString(ed, *k, text::graphemeCount(*k));
  }
  // 検索を一時やめてミニバッファで読み、答えを onDone に渡して検索を再開する（Emacs の with-isearch-suspended）。
  // 再開した検索は、一時やめる前の検索語・方式・向き・始めた位置をそのまま持ち、onDone が検索語を足せる。C-g は Quit（始めた位置へ戻る）
  void suspendAndRead(Editor& ed, MinibufferRequest r, std::function<void(ISearch&, const std::wstring&)> onDone) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) {
      ed.popKeyState(this);
      return;
    }
    const Pos resume = b->isearchMatch ? (backward_ ? b->isearchMatch->second : b->isearchMatch->first) : b->point();
    const std::shared_ptr<LastSearch> last = last_;
    const Flags flags = flags_();
    const bool regex = regex_, backward = backward_;
    const Pos origin = origin_;
    const BufferId buffer = buffer_;
    const std::wstring query = query_;
    const auto yanks = yanks_;
    Editor* e = &ed;
    r.done = [e, last, flags, regex, backward, resume, origin, buffer, query, yanks, onDone](const std::wstring& answer) {
      Buffer* nb = e->buffer(buffer);
      if (!nb) return;
      nb->setPoint(resume);
      auto st = std::make_shared<ISearch>(*e, regex, backward, last);
      st->applyFlags(flags);
      st->origin_ = origin;
      st->query_ = query;
      st->yanks_ = yanks;
      st->resumeFrom_ = resume;  // 足した後は、一時やめる前の一致の頭から探し直す
      e->pushKeyState(st);
      onDone(*st, answer);
      e->dirty = true;
    };
    r.cancel = [e, origin, buffer] {
      if (Buffer* nb = e->buffer(buffer)) nb->setPoint(origin);
      e->message(L"Quit");
    };
    ed.popKeyState(this);  // 検索を一時やめる（結果の確定・記録はしない）
    ed.read(std::move(r));
  }

  // isearch-yank-from-kill-ring: キルリングの 1 つをミニバッファで選んで（completing-read）検索語の末尾へ足し、検索を続ける
  // （Emacs の read-from-kill-ring。選んだ文字列は isearch-yank-string と同じに足す。RET の既定は先頭）
  void yankFromKillRing(Editor& ed) {
    if (!alive(ed)) return;
    const std::vector<std::wstring> entries = ed.killRingEntries();
    if (entries.empty()) throw NemError(L"Kill ring is empty");
    MinibufferRequest r;
    r.prompt = L"Yank from kill-ring: ";
    r.defaultToFirst = true;
    r.complete = [entries](const std::wstring& input) {
      std::vector<std::wstring> out;
      for (const std::wstring& s : entries)
        if (input.empty() || s.find(input) != std::wstring::npos) out.push_back(s);
      return out;
    };
    suspendAndRead(ed, std::move(r), [](ISearch& st, const std::wstring& chosen) {
      if (!chosen.empty()) st.yankString(*st.ed_, chosen, text::graphemeCount(chosen));
      else if (!st.query_.empty()) st.find(*st.ed_, *st.resumeFrom_);
    });
  }
  // isearch-toggle-input-method（C-\）: 入力法を切り替えて検索を続ける
  void toggleInputMethod(Editor& ed) {
    if (!alive(ed)) return;
    ed.call(L"toggle-input-method");
  }
  // isearch-toggle-specified-input-method（C-^）: 入力法（OS の入力ソース）を名前で選んで有効にし、検索を続ける
  void toggleSpecifiedInputMethod(Editor& ed) {
    if (!alive(ed)) return;
    if (!ed.platform.inputMethods || !ed.platform.selectInputMethod) throw NemError(L"No input method is available");
    const std::vector<std::wstring> names = ed.platform.inputMethods();
    if (names.empty()) throw NemError(L"No input method is available");
    MinibufferRequest r;
    r.prompt = L"Input method: ";
    r.requireMatch = true;
    r.complete = [names](const std::wstring& input) {
      std::vector<std::wstring> out;
      for (const std::wstring& s : names)
        if (input.empty() || s.find(input) != std::wstring::npos) out.push_back(s);
      return out;
    };
    suspendAndRead(ed, std::move(r), [](ISearch& st, const std::wstring& name) {
      Value args = Value::obj();
      args.set(L"method", Value::string(name));
      try {
        st.ed_->call(L"toggle-input-method", args);
      } catch (const NemError& err) {
        st.ed_->message(err.message);
      }
      if (!st.query_.empty()) st.find(*st.ed_, *st.resumeFrom_);
    });
  }  // isearch-yank-pop: 直前が yank 系でなければ isearch-yank-from-kill-ring。そうなら直前に足した分を取り消して、ひとつ前の kill を足す
  void yankPop(Editor& ed) {
    if (!alive(ed)) return;
    const std::wstring last = ed.lastCommand();
    if (last == L"isearch-yank-kill" || last == L"isearch-yank-pop" || last == L"isearch-yank-pop-only") yankPopOnly(ed, false, true);
    else yankFromKillRing(ed);
  }
  // select: C-u M-y（引数が C-u 1 つ）はキルリングから選ぶ。select でなく直前が yank 系でなければ isearch-yank-kill と同じ
  void yankPopOnly(Editor& ed, bool select = false, bool afterYank = false) {
    if (!alive(ed)) return;
    if (select) {
      yankFromKillRing(ed);
      return;
    }
    const std::wstring last = ed.lastCommand();
    if ((afterYank || last == L"isearch-yank-kill" || last == L"isearch-yank-pop" || last == L"isearch-yank-pop-only") && !yanks_.empty()) {
      // 直前に足した貼り付けを取り消し（isearch-pop-state）、前の kill を足す
      restoreTo(ed, query_.substr(0, yanks_.back().first));
      const auto k = ed.currentKill(1);
      if (!k) throw NemError(L"Kill ring is empty");
      yankString(ed, *k, text::graphemeCount(*k));
    } else {
      yankKill(ed);
    }
  }

  // isearch-del-char（C-M-d）: 検索語の最後の count 文字だけを消し（ほかの操作は取り消さない）、いまの一致の頭から探し直す
  void delChar(Editor& ed, long long count) {
    if (!alive(ed)) return;
    charFoldLax_ = true;
    Buffer* b = ed.buffer(buffer_);
    if (!b) return;
    if (query_.empty()) {
      ed.beep();
    } else {
      text::Text q(query_);
      const Pos keep = std::max<Pos>(0, q.size() - std::max<long long>(count, 1));
      query_ = q.substring(0, keep);
      while (!yanks_.empty() && yanks_.back().second > query_.size()) yanks_.pop_back();
    }
    const Pos from = b->isearchMatch ? (backward_ ? b->isearchMatch->second : b->isearchMatch->first) : b->point();
    b->isearchMatch.reset();
    failing_ = incomplete_ = false;
    repeats_ = 0;
    b->setPoint(from);
    if (!query_.empty()) find(ed, from);
    ed.dirty = true;
  }

  // isearch-quote-char（C-q）: 次の 1 打を字として検索語へ足す（read-quoted-char。8 進数 3 桁までの字コードも）
  void quoteChar(Editor& ed, long long count) {
    if (!alive(ed)) return;
    readQuoted(ed, std::max<long long>(count, 1), 0, 0);
  }

  // isearch-toggle-*（M-s c・r・w・_・'・SPC・i と M-c・M-r）
  void toggleCaseFold(Editor& ed) {
    const bool folding = fold_ ? *fold_ : !text::patternHasUppercase(query_, regex_);
    fold_ = !folding;
    ed.message(*fold_ ? L"[case insensitive]" : L"[case sensitive]");
    refind(ed);
  }
  void toggleRegexp(Editor& ed) {
    regex_ = !regex_;
    if (regex_) word_ = symbol_ = charFold_ = false;
    refind(ed);
  }
  void toggleWord(Editor& ed) {
    word_ = !word_;
    if (word_) symbol_ = charFold_ = regex_ = false;
    refind(ed);
  }
  void toggleSymbol(Editor& ed) {
    symbol_ = !symbol_;
    if (symbol_) word_ = charFold_ = regex_ = false;
    refind(ed);
  }
  void toggleCharFold(Editor& ed) {
    charFold_ = !charFold_;
    if (charFold_) word_ = symbol_ = regex_ = false;
    refind(ed);
  }
  void toggleLaxWhitespace(Editor& ed) {
    bool& lax = regex_ ? laxRegex_ : laxPlain_;
    lax = !lax;
    ed.message(lax ? L"[match spaces loosely]" : L"[match spaces literally]");
    refind(ed);
  }
  void toggleInvisible(Editor& ed) {
    invisible_ = !invisible_;  // 見えない文字（invisible 属性）は nem に無いので、状態の切り替えだけ（検索の結果は変わらない）
    ed.message(invisible_ ? L"[match also invisible text]" : L"[match only visible text]");
    ed.dirty = true;
  }

  // isearch-beginning-of-buffer・isearch-end-of-buffer（M-s M-<・M-s M->）: 先頭（末尾）から count 個目の一致へ。向きは変えない
  void jumpToEnd(Editor& ed, bool toBeginning, long long count) {
    if (!alive(ed)) return;
    if (count < 0) {
      toBeginning = !toBeginning;
      count = -count;
    }
    count = std::max<long long>(count, 1);
    Buffer* b = ed.buffer(buffer_);
    if (!b || query_.empty()) return;
    const bool original = backward_;
    backward_ = !toBeginning;
    Pos p = toBeginning ? 0 : b->size();
    failing_ = incomplete_ = false;
    b->isearchMatch.reset();
    std::optional<text::Match> m;
    try {
      bool prevEmpty = false;
      for (long long i = 0; i < count; ++i) {
        if (prevEmpty) {  // isearch-repeat: 前の一致が空なら 1 文字（後ろ向きは戻って）進めてから探す。端なら失敗
          if (backward_ ? p <= 0 : p >= b->size()) {
            m.reset();
            break;
          }
          p += backward_ ? -1 : 1;
        }
        m = findOne(*b, spec(backward_), p, backward_ ? 0 : b->size());
        if (!m) break;
        prevEmpty = m->start == m->end;
        p = backward_ ? m->start : m->end;
      }
    } catch (const NemError&) {
      incomplete_ = true;
      backward_ = original;
      return;
    }
    if (!m) {
      failing_ = true;
      ed.beep();
      b->setPoint(toBeginning ? 0 : b->size());
    } else {
      b->isearchMatch = std::make_pair(m->start, m->end);
      good_ = query_;
    }
    backward_ = original;
    if (m) b->setPoint(backward_ ? m->start : m->end);
    repeats_ = 0;
    if (Window* w = ed.windowShowing(buffer_)) w->followCursor = true;
    ed.dirty = true;
  }

  // isearch-ring-advance・isearch-ring-retreat（M-n・M-p）: 検索の履歴の次（前）の語にして、ミニバッファで編集する
  // （Emacs の search-ring-update が nil の既定: isearch-ring-adjust は isearch-edit-string を呼ぶ）
  void ringAdjust(Editor& ed, bool advance) {
    if (!alive(ed)) return;
    const std::vector<std::wstring>& ring = regex_ ? last_->regexRing : last_->ring;
    if (!ring.empty()) {
      std::optional<long long>& ptr = regex_ ? ringRegexPos_ : ringPos_;
      const long long n = static_cast<long long>(ring.size());
      const long long cur = ptr ? *ptr : (advance ? 0 : -1);
      long long idx = (cur + (advance ? -1 : 1)) % n;
      if (idx < 0) idx += n;
      ptr = idx;
      query_ = ring[static_cast<std::size_t>(idx)];
      yanks_.clear();
    }
    editString(ed);
  }

  // isearch-edit-string（M-e）: 検索を一時やめ、ミニバッファで検索語を編集する。RET で、編集した語で検索を続ける（C-g は Quit）
  void editString(Editor& ed) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) {
      ed.popKeyState(this);
      return;
    }
    const Pos resume = b->isearchMatch ? (backward_ ? b->isearchMatch->second : b->isearchMatch->first) : b->point();
    const std::shared_ptr<LastSearch> last = last_;
    const Flags flags = flags_();
    const bool regex = regex_, backward = backward_;
    const Pos origin = origin_;
    const BufferId buffer = buffer_;
    Editor* e = &ed;
    MinibufferRequest r;
    r.prompt = promptHead(false) + L": ";
    r.initial = query_;
    r.history = regex ? L"isearch-regexp" : L"isearch";
    r.done = [e, last, flags, regex, backward, resume, buffer](const std::wstring& in) {
      Buffer* nb = e->buffer(buffer);
      if (!nb) return;
      nb->setPoint(resume);
      auto st = std::make_shared<ISearch>(*e, regex, backward, last);
      st->applyFlags(flags);
      st->query_ = in;
      if (st->query_.empty()) st->query_ = regex ? last->regex : last->text;
      e->pushKeyState(st);
      if (!st->query_.empty()) st->find(*e, resume);
      e->dirty = true;
    };
    r.cancel = [e, origin, buffer] {
      if (Buffer* nb = e->buffer(buffer)) nb->setPoint(origin);
      e->message(L"Quit");
    };
    ed.popKeyState(this);  // 検索を一時やめる（結果の確定・記録はしない）
    ed.read(std::move(r));
  }

  // isearch-query-replace・isearch-query-replace-regexp（M-%・C-M-%）: 検索を終え、検索語を from にして query-replace を始める
  // （ポイントは一致の頭へ。to をミニバッファで尋ねる）
  // delimited（C-u M-%）: 語の境目に挟まれた一致だけ。backward（M-- M-%）: 後ろ向きの置換（Emacs の isearch-query-replace の arg）
  void queryReplace(Editor& ed, bool regexp, bool delimited = false, bool backwardReplace = false) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) {
      ed.popKeyState(this);
      return;
    }
    if (b->readOnly()) throw NemError(L"Buffer is read-only: " + b->name);
    if (query_.empty()) throw NemError(L"検索する文字列が空です");
    const bool asRegex = regexp || useRegex();
    std::wstring from = regexp ? query_ : effectivePattern(false);
    if (asRegex && (fold_ || word_ || symbol_ || charFold_)) from = std::wstring(foldingNow() ? L"(?i)" : L"(?-i)") + from;
    // 前向きの置換は一致の頭から、後ろ向きの置換は一致の末尾から（Emacs は isearch-other-end へ寄せる）
    const Pos other = b->isearchMatch ? (backwardReplace ? b->isearchMatch->second : (backward_ ? b->isearchMatch->second : b->isearchMatch->first)) : b->point();
    finish(ed, false);
    ed.popKeyState(this);
    b->setPoint(other);
    Editor* e = &ed;
    const std::wstring name = asRegex ? L"query-replace-regexp" : L"query-replace";
    const std::optional<long long> prefix = backwardReplace ? std::optional<long long>(-1) : delimited ? std::optional<long long>(4) : std::nullopt;
    ed.afterCommand([e, name, from, prefix] {
      queryReplacePrefill() = from;
      e->runCommand(name, prefix);
    });
  }

  // isearch-occur・isearch-highlight-regexp・isearch-highlight-lines-matching-regexp: 検索を終えて、検索語（正規表現）で occur・hi-lock を呼ぶ
  // （Emacs の isearch-occur・isearch--highlight-regexp-or-lines。askFace は hi-lock-read-face-name: 顔の名前をミニバッファで尋ねる）
  void finishThen(Editor& ed, const std::wstring& command, bool askFace) {
    if (!alive(ed)) return;
    if (query_.empty()) throw NemError(L"検索する文字列が空です");
    const std::wstring pattern = occurPattern();
    Editor* e = &ed;
    finish(ed, false);
    ed.popKeyState(this);
    ed.afterCommand([e, command, pattern, askFace] {
      Value args = Value::obj();
      args.set(L"regexp", Value::string(pattern));
      if (!askFace) {
        e->call(command, args);
        return;
      }
      MinibufferRequest r;
      r.prompt = L"Highlight using face (default hi-yellow): ";
      r.history = L"face";
      r.done = [e, command, args](const std::wstring& face) mutable {
        if (!face.empty()) args.set(L"face", Value::string(face));
        e->call(command, args);
      };
      e->read(std::move(r));
    });
  }

  bool failing() const { return failing_; }

 private:
  struct Flags {
    std::optional<bool> fold;
    bool word = false, symbol = false, charFold = false, laxPlain = true, laxRegex = false, invisible = true;
  };
  Flags flags_() const { return {fold_, word_, symbol_, charFold_, laxPlain_, laxRegex_, invisible_}; }
  void applyFlags(const Flags& f) {
    fold_ = f.fold;
    word_ = f.word;
    symbol_ = f.symbol;
    charFold_ = f.charFold;
    laxPlain_ = f.laxPlain;
    laxRegex_ = f.laxRegex;
    invisible_ = f.invisible;
  }

  // エコーの頭（失敗・方式・I-search・向き）。withColon なら「: 語」まで
  std::wstring promptHead(bool withQuery = true) const {
    // Emacs の isearch-message-prefix（isearch.el 3538）: 小文字で「failing [over]wrapped [case-sensitive ][regexp |word |symbol |char-fold ]I-search[ backward]」と
    // 並べ、最後に先頭の 1 字を大文字にする。over は回り込んだ後にポイントが始めた位置を越えたとき
    std::wstring s;
    if (failing_) s += L"failing ";
    if (wrapped_) {
      Buffer* b = ed_ ? ed_->buffer(buffer_) : nullptr;
      if (b && (backward_ ? b->point() < origin_ : b->point() > origin_)) s += L"over";
      s += L"wrapped ";
    }
    if (failing_ && !foldingNow()) s += L"case-sensitive ";
    if (regex_) s += L"regexp ";
    else if (word_) s += L"word ";
    else if (symbol_) s += L"symbol ";
    else if (charFold_) s += L"char-fold ";
    s += L"I-search";
    if (backward_) s += L" backward";
    s[0] = static_cast<wchar_t>(towupper(s[0]));
    if (!withQuery) return s;
    s += L": ";
    for (wchar_t c : query_) {  // C-w で改行・タブも足せる。エコーは 1 行なので Emacs と同じ ^J・^I で見せる
      if (c == L'\n') s += L"^J";
      else if (c == L'\t') s += L"^I";
      else if (c == L'\r') s += L"^M";
      else if (c < 32) {
        s += L'^';
        s += static_cast<wchar_t>(c + 64);
      } else s += c;
    }
    return s;
  }

  // 検索していた本文がまだあるか（無ければ状態を外す）
  bool alive(Editor& ed) {
    if (ed.buffer(buffer_)) return true;
    ed.popKeyState(this);
    return false;
  }

  // ---- 検索の方式（M-s の切り替え）。query_ は打った字のまま持ち、照合の直前に実効の検索（spec）へ直す
  bool useRegex() const { return regex_ || word_ || symbol_ || charFold_ || (laxPlain_ && query_.find(L' ') != std::wstring::npos); }
  bool foldingNow() const { return fold_ ? *fold_ : !text::patternHasUppercase(query_, regex_); }
  // lax: 文字の折り畳みで、最後の字が合字の一部にも一致する。Emacs は直前のコマンドが文字の入力・isearch-del-char か、貼り付けのとき（isearch--lax-regexp-function-p）だけ
  std::wstring effectivePattern(bool lax) const {
    if (regex_) return laxRegex_ ? laxWhitespace(query_) : query_;
    if (word_) return wordRegexp(query_);
    if (symbol_) return L"(?<!\\w)" + quoteRegex(query_) + L"(?!\\w)";
    if (charFold_) return charFoldToRegexp(query_, lax, laxPlain_);
    if (laxPlain_ && query_.find(L' ') != std::wstring::npos) return laxWhitespace(quoteRegex(query_), false);
    return query_;
  }
  std::wstring effectivePattern() const { return effectivePattern(charFoldLax_); }
  text::SearchSpec spec(bool backward) const {
    text::SearchSpec s;
    s.pattern = effectivePattern();
    s.regex = useRegex();
    s.backward = backward;
    s.caseFold = foldingNow();
    return s;
  }
  // occur・hi-lock へ渡す正規表現（Emacs の isearch-occur: 正規表現の検索はそのまま、文字列は regexp-quote、語・記号などは実効の正規表現）
  std::wstring occurPattern() const {
    std::wstring p = useRegex() ? effectivePattern(false) : quoteRegex(query_);
    if (fold_ || word_ || symbol_ || charFold_) p = std::wstring(foldingNow() ? L"(?i)" : L"(?-i)") + p;
    return p;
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
    restoreTo(ed, query_);
  }

  // 検索語を s にして、始めた位置から探し直す
  void restoreTo(Editor& ed, const std::wstring& s) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) return;
    charFoldLax_ = false;
    query_ = s;
    while (!yanks_.empty() && yanks_.back().second > query_.size()) yanks_.pop_back();
    b->setPoint(origin_);
    b->isearchMatch.reset();
    failing_ = incomplete_ = false;
    wrapped_ = false;
    repeats_ = 0;
    yankPrev_.reset();
    if (!query_.empty()) find(ed, origin_);
  }

  // 方式を切り替えた後: いまの一致の頭（後ろ向きは末尾）から探し直す
  void refind(Editor& ed) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) return;
    charFoldLax_ = false;
    const Pos from = b->isearchMatch ? (backward_ ? b->isearchMatch->second : b->isearchMatch->first) : b->point();
    b->isearchMatch.reset();
    failing_ = incomplete_ = false;
    if (!query_.empty()) find(ed, from);
    ed.dirty = true;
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
    else if (resumeFrom_) from = *resumeFrom_;  // ミニバッファから戻った直後（isearch-yank-from-kill-ring）
    else if (yank && backward_) from = origin_ + adv;  // 一致がまだ無い C-r C-w: 足した語がポイントの直後にあるので、そこまでを探す
    resumeFrom_.reset();
    find(ed, std::min(from, b->size()));
    ed.dirty = true;
  }

  // 貼り付けた文字列を検索語へ足す（Emacs の isearch-yank-string）: 検索語に大文字がまだ無ければ小文字にして足す
  // （足した語が大小の区別を持ち込まない。search-upper-case = not-yanks）。正規表現の検索では記号を逃がして足す
  void yankString(Editor& ed, std::wstring chunk, Pos advance) {
    charFoldLax_ = true;
    if (foldingNow()) {
      std::wstring lower(chunk.size() * 3 + 4, L'\0');
      UErrorCode st = U_ZERO_ERROR;
      const int32_t len = u_strToLower(reinterpret_cast<UChar*>(lower.data()), static_cast<int32_t>(lower.size()), reinterpret_cast<const UChar*>(chunk.data()),
                                       static_cast<int32_t>(chunk.size()), "", &st);
      if (U_SUCCESS(st) && len >= 0 && static_cast<std::size_t>(len) <= lower.size()) {
        lower.resize(static_cast<std::size_t>(len));
        chunk = lower;
      }
    }
    if (regex_) chunk = quoteRegex(chunk);
    const std::size_t start = query_.size();
    extend(ed, chunk, advance, true);
    yanks_.emplace_back(start, query_.size());
  }

  // isearch-yank-internal: ポイント（後ろへの検索ではいまの一致の末尾）から jump が返す位置までを検索語へ足す
  void yankFrom(Editor& ed, const std::function<std::optional<Pos>(Buffer&, Pos)>& jump) {
    Buffer* b = ed.buffer(buffer_);
    if (!b) return;
    Pos p = b->isearchMatch ? b->isearchMatch->second : b->point();
    if (failing_ && yankPrev_) p = *yankPrev_;  // 失敗している間は、前に足した所の続きから（isearch--yank-prev-point）
    const auto e = jump(*b, p);
    if (!e || *e <= p) {
      if (!e || b->size() <= p) {
        ed.message(L"End of buffer");
        ed.beep();
      }
      return;
    }
    yankPrev_ = *e;
    yankString(ed, b->substring(p, *e), *e - p);
    if (!failing_) yankPrev_.reset();
    ed.dirty = true;
  }

  // read-quoted-char（Emacs の simple.el）: 最初の打が 8 進の数字なら、8 進の数字を何桁でも読んで字コードにする。8 進でない打がそれを終える。
  // 終わりが RET なら捨て、ほかの打はその打自身をそのまま次の入力として処理する（unread-command-events）。最初の打が数字でなければ、その字。count 回足す
  void readQuoted(Editor& ed, long long count, int value, int digits) {
    Editor* e = &ed;
    const std::wstring p = promptHead() + L"^Q" + (digits ? L" " + std::to_wstring(value) : L"");
    ed.readChar(p, [e, count, value, digits](const std::wstring& k) {
      auto add = [&](const std::wstring& text) {
        if (auto st = e->keyState<ISearch>()) st->printingChar(*e, text, count);
      };
      auto codeText = [](int v) {  // 字コード → 文字列（補助面は代用対）。字として無い値は空
        if (v < 0 || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return std::wstring();
        std::wstring s;
        if (v >= 0x10000) {
          const int w = v - 0x10000;
          s += static_cast<wchar_t>(0xD800 + (w >> 10));
          s += static_cast<wchar_t>(0xDC00 + (w & 0x3FF));
        } else {
          s += static_cast<wchar_t>(v);
        }
        return s;
      };
      const int d = (k.size() == 1 && k[0] >= L'0' && k[0] <= L'7') ? k[0] - L'0' : -1;
      if (d >= 0) {
        const int v = value > 0x10FFFF ? value : value * 8 + d;  // 桁数に上限は無い（字コードの上限を超えたら、そのまま誤りにする）
        if (auto st = e->keyState<ISearch>()) st->readQuoted(*e, count, v, digits + 1);
        return;
      }
      if (digits > 0) {  // 数字の後の 8 進でない打: 字を確定する。RET は捨て、ほかの打はその打として処理する
        const std::wstring ch = codeText(value);
        if (ch.empty()) {
          e->message(L"Invalid character");
          e->beep();
        } else {
          add(ch);
        }
        if (!key::endsQuotedNumber(k)) e->unreadKey(k);  // 終わりの打が RET なら捨て、ほかはその打として処理する（unread-command-events）
        return;
      }
      if (const auto t = key::quotedCharText(k)) add(*t);
      else {
        e->message(k + L" is not a valid character");
        e->beep();
      }
    });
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
      wrapped_ = true;
      find(ed, backward_ ? b->size() : 0);  // 回り込む
      return;
    }
    // Emacs の isearch-repeat（isearch.el 1953）: 次の検索はポイントから始める（前向きの一致のポイントは一致の末尾、後ろ向きは頭）。
    // 向きを替えたときも同じ（isearch-repeat-on-direction-change は nil）。重なる一致は 1 つの一致として次へ進む（issue #82。
    // `aaaa` で `C-s aa C-s` は [0,2) の次に [2,4)）。一致が空のときだけ（ポイント＝isearch-other-end）、向きへ 1 文字（後ろ向きは 1 文字戻って）
    // 進めてから探し、端で進めなければ失敗にする（次の C-s／C-r で回り込む）。空の一致は正規表現だけに出る
    Pos from = b->point();
    if (b->isearchMatch) {
      const Pos mf = b->isearchMatch->first, ms = b->isearchMatch->second;
      if (mf == ms) {
        if (backward_ ? from <= 0 : from >= b->size()) {
          failing_ = true;
          ed.beep();
          return;
        }
        from += backward_ ? -1 : 1;
      }
    }
    find(ed, from);
  }

  void find(Editor& ed, Pos from) {
    Buffer* b = ed.buffer(buffer_);
    incomplete_ = false;
    std::optional<text::Match> m;
    try {
      m = findOne(*b, spec(backward_), from, backward_ ? 0 : b->size());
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
      const auto m = findOne(b, spec, p, spec.backward ? 0 : b.size());
      if (!m) return 0;
      const Pos q = spec.backward ? m->start : m->end;
      if (q == target) return n;
      if (q == p) return 0;  // 空の一致で進まない（本体の count は同じ位置に留まる）
      p = q;
    }
    return 0;
  }

  // 抜けたときの結果を、始めた位置から再生して同じ位置に着く呼び出しにして記録の口へ流す
  // 記録の呼び出しは、いま動いているコマンド（isearch-exit など）が戻った後に、最も外側の呼び出しとして流す（記録の口は入れ子を記録しない）
  // 切り替え（M-s w・M-s _・M-s '・M-s SPC・M-c・M-r）を使った検索は、実効の正規表現（先頭に (?i)・(?-i)）の re-search-* で記録する
  void record(Editor& ed, Buffer& b) {
    if (cancelled_ || failing_ || incomplete_ || query_.empty() || !b.isearchMatch || !ed.commands().invocationObserver) return;
    const bool switched = fold_ || word_ || symbol_ || charFold_ || (regex_ && laxRegex_);
    const bool asRegex = regex_ || switched || useRegex();
    const std::wstring pattern = switched ? std::wstring(foldingNow() ? L"(?i)" : L"(?-i)") + effectivePattern() : (useRegex() ? effectivePattern() : query_);
    auto calls = std::make_shared<std::vector<Invocation>>();
    auto emit = [&](bool backward, long long count) {
      Invocation inv;
      inv.name = std::wstring(asRegex ? L"re-search-" : L"search-") + (backward ? L"backward" : L"forward");
      inv.args = Value::obj();
      inv.args.set(asRegex ? L"regexp" : L"string", Value::string(pattern));
      if (count != 1) inv.args.set(L"count", Value::integer(count));
      calls->push_back(std::move(inv));
    };
    text::SearchSpec fwd = spec(false), back = spec(true);
    if (switched) {
      fwd.pattern = back.pattern = pattern;
      fwd.regex = back.regex = true;
      fwd.caseFold = back.caseFold = !text::patternHasUppercase(pattern, true);
    }
    const text::SearchSpec& cur = backward_ ? back : fwd;
    const text::SearchSpec& other = backward_ ? fwd : back;
    const Pos target = b.point();
    try {
      if (const long long n = stepsTo(b, cur, origin_, target)) {
        emit(backward_, n);
      } else {
        bool done = false;
        const Pos farEnd = backward_ ? b.isearchMatch->second : b.isearchMatch->first;
        if (const long long k = stepsTo(b, other, origin_, farEnd)) {
          if (stepsTo(b, cur, farEnd, target) == 1) {
            emit(!backward_, k);
            emit(backward_, 1);
            done = true;
          }
        }
        if (!done) {
          // 空の一致を重ねたとき: isearch は空の一致の次の探し始めで 1 文字進めるが（isearch-repeat）、本体の count は進めない。
          // 進める分を forward-char（後ろ向きは backward-char）の呼び出しにして、検索の呼び出しの間に挟む（始めた位置から再生して着く形）
          struct Step {
            bool move;
            long long count;
          };
          std::vector<Step> steps;
          Pos p = origin_;
          bool prevEmpty = false, ok = true;
          for (long long i = 0; i <= repeats_ && ok; ++i) {
            if (prevEmpty) {
              if (backward_ ? p <= 0 : p >= b.size()) {
                ok = false;
                break;
              }
              p += backward_ ? -1 : 1;
              steps.push_back({true, 1});
            }
            const auto m = findOne(b, cur, p, backward_ ? 0 : b.size());
            if (!m) {
              ok = false;
              break;
            }
            prevEmpty = m->start == m->end;
            p = backward_ ? m->start : m->end;
            if (!steps.empty() && !steps.back().move) ++steps.back().count;
            else steps.push_back({false, 1});
          }
          if (ok && p == target) {
            for (const Step& s : steps) {
              if (s.move) {
                Invocation inv;
                inv.name = backward_ ? L"backward-char" : L"forward-char";
                inv.args = Value::obj();
                calls->push_back(std::move(inv));
              } else {
                emit(backward_, s.count);
              }
            }
          } else {
            emit(backward_, repeats_ + 1);
          }
        }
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
    if (!query_.empty()) updateRing(*last_, query_, regex_);
    if (!b) return;
    if (recordResult) record(ed, *b);
    b->isearchMatch.reset();
    if (!cancelled_ && b->point() != origin_) {
      b->pushMark(origin_);
      ed.message(L"Mark saved where search started");
    }
  }

  bool regex_, backward_;
  std::shared_ptr<LastSearch> last_;
  BufferId buffer_;
  Pos origin_;
  std::wstring query_, good_;
  bool failing_ = false, incomplete_ = false, cancelled_ = false;
  bool wrapped_ = false;  // 失敗の後の C-s／C-r で端から探し直した（Emacs の isearch-wrapped。エコーの接頭辞。DEL で探し直すと戻る）
  Editor* ed_;            // エコーの「Overwrapped」（ポイントが始めた位置を越えたか）を引くため
  long long repeats_ = 0;
  std::vector<std::pair<std::size_t, std::size_t>> yanks_;  // 貼り付けた検索語の範囲 [始まり, 終わり)（DEL が 1 まとまりで戻す）
  std::optional<Pos> yankPrev_;                            // 検索が失敗している間の貼り付けの続き（isearch--yank-prev-point）
  bool charFoldLax_ = false;                               // 直前の操作が文字の入力・isearch-del-char・貼り付けか（文字の折り畳みの合字の部分一致）
  std::optional<Pos> resumeFrom_;                          // 一時やめた検索を再開した直後の、探し始める位置（1 回だけ使う）
  // M-s の切り替え（Emacs の isearch-case-fold-search・isearch-regexp-function・isearch-lax-whitespace・isearch-invisible）
  std::optional<bool> fold_;                // 大小の区別の強制（M-c）。nullopt は検索語から決める
  bool word_ = false, symbol_ = false, charFold_ = false;
  bool laxPlain_ = true, laxRegex_ = false, invisible_ = true;  // isearch-invisible の初期値は search-invisible（既定 open＝真。isearch.el 936）なので M-s i の 1 回目は [match only visible text]。 isearch-lax-whitespace の既定は t・isearch-regexp-lax-whitespace は nil（Emacs。isearch.el 885-897）
  std::optional<long long> ringPos_, ringRegexPos_;  // M-p・M-n の履歴の位置（検索を始めるたびに nullopt）

};

void startISearch(Editor& e, const std::shared_ptr<LastSearch>& last, bool regex, bool backward) {
  if (auto old = e.keyState<ISearch>()) {  // 検索中にもう一度始めたら、前の検索を終えて（結果を確定・記録して）新しく始める
    old->exitAndProcess(e);
    e.popKeyState(old.get());
  }
  e.pushKeyState(std::make_shared<ISearch>(e, regex, backward, last));
}

}  // namespace

namespace {
const wchar_t* const kIsearchHelp =
    L"Type a help option: [bkm] or ?\n\n"
    L"You have typed the help character.  Type a Help option:\n"
    L"(Type q to exit the Help command.)\n\n"
    L"  b\tDisplay all Isearch key bindings.\n"
    L"  k\tDisplay full documentation of Isearch key sequence.\n"
    L"  m\tDisplay documentation of Isearch mode.\n\n"
    L"You can't type here other help keys available in the global help map,\n"
    L"but outside of this help window when you type them in Isearch mode,\n"
    L"they exit Isearch mode before displaying global help.\n";

// isearch のヘルプの画面（Emacs の make-help-screen）: 一覧を出して、次の 1 打（b・k・m・?・q）を読む。
// キーは keymaps.isearch-help（bindings.js の宣言）→ コマンド。割り当ての無いキーは isearch-help-for-help（鳴らして続ける）。検索の状態は下に残る
class IsearchHelpState final : public KeyState {
 public:
  std::wstring keymapName() const override { return L"isearch-help"; }
  std::wstring defaultCommand() const override { return L"isearch-help-for-help"; }
  std::wstring prompt() const override { return L"Type a help option: [bkm] or ?"; }
};

// ヘルプの画面を閉じる（b・k・m を実行する前）
void leaveIsearchHelp(Editor& e) {
  if (const auto h = e.keyState<IsearchHelpState>()) e.popKeyState(h.get());
}

// isearch-describe-bindings: isearch のキーマップの割り当て一覧（Emacs の「Isearch Mode Bindings:」）
std::wstring isearchBindingsText(Editor& e) {
  std::wstring out = L"Isearch Mode Bindings:\n";
  auto row = [&](const std::wstring& k, const std::wstring& c) { out += k + std::wstring(k.size() < 22 ? 22 - k.size() : 1, L' ') + c + L"\n"; };
  row(L"SPC .. ~", L"isearch-printing-char");
  if (const Keymap* m = e.keymaps().find(L"isearch"))
    for (const auto& [seq, cmd] : m->bindings()) row(seq, cmd);
  return out;
}
}  // namespace

void registerSearchCommands(Editor& ed) {
  Editor* e = &ed;
  auto last = std::make_shared<LastSearch>();
  auto isearch = [e, last](const std::wstring& name, bool regex, bool backward) {
    Command& c = e->implement(name, [e, last, regex, backward](const CallContext&) {
      startISearch(*e, last, regex, backward);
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
  auto stateCommand = [e](const std::wstring& name, const std::wstring& doc, std::vector<Param> params, std::function<void(ISearch&, const CallContext&)> body) {
    implementKeyStateCommand<ISearch>(*e, name, L"isearch", doc, std::move(params), std::move(body));
  };
  // 検索中でなければ、文字列の前向きの検索を始めてから効くコマンド（Emacs の (unless isearch-mode (isearch-mode t))。isearch-yank-kill・isearch-toggle-*）
  auto startable = [e, last](const std::wstring& name, const std::wstring& doc, std::vector<Param> params, std::function<void(ISearch&, const CallContext&)> body) {
    Command& c = e->implement(name, [e, last, body](const CallContext& ctx) {
      auto s = e->keyState<ISearch>();
      if (!s) {
        startISearch(*e, last, false, false);
        s = e->keyState<ISearch>();
      }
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

  // ---- 段 7: Emacs の isearch-mode-map の残り（ad1-commands §6.1。割り当ては bindings.js）
  stateCommand(L"isearch-cancel", L"検索中だけ。検索をやめて、始めた位置に戻る（成功・失敗にかかわらず。Quit。記録しない）（isearch-mode-map の ESC ESC ESC）", {},
               [e](ISearch& s, const CallContext&) { s.cancel(*e); });
  stateCommand(L"isearch-quote-char", L"検索中だけ。次の 1 打を字としてそのまま検索語に足す（C-q C-j は改行。8 進数 3 桁までの字コードも読む）。count 回（isearch-mode-map の C-q）",
               {Param::count(1, L"足す回数")}, [e](ISearch& s, const CallContext& c) { s.quoteChar(*e, c.integer(L"count", 1)); });
  startable(L"isearch-yank-kill", L"検索語の末尾に、キルリングの先頭（直近に切り取った・コピーした文字列）を足す。検索中でなければ、文字列の前向きの検索を始める（isearch-mode-map の C-y）", {},
            [e](ISearch& s, const CallContext&) { s.yankKill(*e); });
  stateCommand(L"isearch-yank-pop-only",
               L"検索中だけ。直前に isearch-yank-kill で足した文字列を取り消し、ひとつ前に切り取った文字列を足す。直前がそうでなければ isearch-yank-kill と同じ。C-u M-y（前置引数の生の形が C-u 1 回だけ。C-u 4 M-y・count 4 の呼び出しは違う）は isearch-yank-from-kill-ring と同じ（isearch-mode-map の M-y）",
               {Param::count(1, L"数。C-u 1 回の M-y（生の形が (4)）のときだけキルリングから選ぶ（数 4 の呼び出しは選ばない）")}, [e](ISearch& s, const CallContext& c) { s.yankPopOnly(*e, e->prefixArgumentIsUniversalOnce()); });
  stateCommand(L"isearch-yank-from-kill-ring", L"検索中だけ。検索を一時やめ、キルリングの 1 つをミニバッファで選んで検索語の末尾に足す（RET の既定は先頭。C-g は Quit）（C-u M-y からも呼ばれる。Emacs の isearch-yank-from-kill-ring）", {},
               [e](ISearch& s, const CallContext&) { s.yankFromKillRing(*e); });
  stateCommand(L"isearch-yank-pop", L"検索中だけ。直前が isearch-yank-kill・isearch-yank-pop・isearch-yank-pop-only なら足した分を取り消してひとつ前の kill を足す。そうでなければ isearch-yank-from-kill-ring（Emacs の isearch-yank-pop）", {},
               [e](ISearch& s, const CallContext&) { s.yankPop(*e); });
  stateCommand(L"isearch-toggle-input-method", L"検索中だけ。入力法（OS の入力ソース。IME の開閉）を切り替えて検索を続ける（isearch-mode-map の C-\\）", {},
               [e](ISearch& s, const CallContext&) { s.toggleInputMethod(*e); });
  stateCommand(L"isearch-toggle-specified-input-method", L"検索中だけ。入力法（OS の入力ソース）を名前で選んで有効にし、検索を続ける（isearch-mode-map の C-^）", {},
               [e](ISearch& s, const CallContext&) { s.toggleSpecifiedInputMethod(*e); });
  stateCommand(L"isearch-ring-advance", L"検索中だけ。検索の履歴の次の語にして、ミニバッファで編集する（RET で検索を続ける）（isearch-mode-map の M-n）", {},
               [e](ISearch& s, const CallContext&) { s.ringAdjust(*e, true); });
  stateCommand(L"isearch-ring-retreat", L"検索中だけ。検索の履歴の前の語にして、ミニバッファで編集する（RET で検索を続ける）（isearch-mode-map の M-p）", {},
               [e](ISearch& s, const CallContext&) { s.ringAdjust(*e, false); });
  stateCommand(L"isearch-edit-string", L"検索中だけ。検索語をミニバッファで編集する。RET で、編集した語で検索を続ける（C-g は Quit）（isearch-mode-map の M-e・M-s e）", {},
               [e](ISearch& s, const CallContext&) { s.editString(*e); });
  stateCommand(L"isearch-yank-char", L"検索中だけ。ポイントの文字を検索語へ足す。count 文字（isearch-mode-map の C-M-y）", {Param::count(1, L"足す文字の数")},
               [e](ISearch& s, const CallContext& c) { s.yankChar(*e, c.integer(L"count", 1)); });
  stateCommand(L"isearch-yank-symbol-or-char",
               L"検索中だけ。ポイントの記号（語の字と _ の連なり）か 1 文字を検索語へ足す。count 個分（isearch-mode-map の C-M-w）",
               {Param::count(1, L"足す記号・文字の数")}, [e](ISearch& s, const CallContext& c) { s.yankWordOrChar(*e, c.integer(L"count", 1), true); });
  stateCommand(L"isearch-yank-line", L"検索中だけ。ポイントから行末までを検索語へ足す（行末にいれば次の行の末尾まで）。count 行分（isearch-mode-map の M-s C-e）",
               {Param::count(1, L"足す行の数")}, [e](ISearch& s, const CallContext& c) { s.yankLine(*e, c.integer(L"count", 1)); });
  stateCommand(L"isearch-yank-until-char",
               L"検索中だけ。ポイントから、次の char（count 個目）の手前までを検索語へ足す。char を省くと次の 1 打を読む（isearch-mode-map の C-M-z）",
               {Param::optional(L"char", L"string", L"この文字の手前まで（省略で次の 1 打を読む）"), Param::count(1, L"何個目の char か")},
               [e](ISearch& s, const CallContext& c) {
                 const long long count = c.integer(L"count", 1);
                 if (c.has(L"char") && !c.string(L"char").empty()) {
                   s.yankUntilChar(*e, c.string(L"char"), count);
                   return;
                 }
                 e->readChar(L"Yank until character: ", [e, count](const std::wstring& k) {
                   const auto t = key::quotedCharText(k);
                   if (!t) {
                     e->message(k + L" is not a valid character");
                     e->beep();
                     return;
                   }
                   if (auto st = e->keyState<ISearch>()) st->yankUntilChar(*e, *t, count);
                 });
               });
  stateCommand(L"isearch-del-char", L"検索中だけ。検索語の最後の count 文字だけを消して、いまの一致の頭から探し直す（isearch-delete-char と違い、ほかの操作は取り消さない）（isearch-mode-map の C-M-d）",
               {Param::count(1, L"消す文字の数")}, [e](ISearch& s, const CallContext& c) { s.delChar(*e, c.integer(L"count", 1)); });
  startable(L"isearch-toggle-case-fold", L"検索の大小の区別を切り替える（検索語から決める既定 → 区別する・しないを強制）。検索中でなければ検索を始める（isearch-mode-map の M-c・M-s c）", {},
            [e](ISearch& s, const CallContext&) { s.toggleCaseFold(*e); });
  startable(L"isearch-toggle-regexp", L"正規表現の検索と文字列の検索を切り替える。検索中でなければ検索を始める（isearch-mode-map の M-r・M-s r）", {},
            [e](ISearch& s, const CallContext&) { s.toggleRegexp(*e); });
  startable(L"isearch-toggle-word", L"語の検索（語の並びを、間の非語を無視して語の境目で探す）を切り替える。正規表現の検索は切れる。検索中でなければ検索を始める（isearch-mode-map の M-s w）", {},
            [e](ISearch& s, const CallContext&) { s.toggleWord(*e); });
  startable(L"isearch-toggle-symbol", L"記号の検索（前後が語の字でない一致だけ）を切り替える。正規表現の検索は切れる。検索中でなければ検索を始める（isearch-mode-map の M-s _）", {},
            [e](ISearch& s, const CallContext&) { s.toggleSymbol(*e); });
  startable(L"isearch-toggle-char-fold", L"文字の折り畳みの検索（e が é・è にも、' が ’ にも一致）を切り替える。正規表現の検索は切れる。検索中でなければ検索を始める（isearch-mode-map の M-s '）", {},
            [e](ISearch& s, const CallContext&) { s.toggleCharFold(*e); });
  startable(L"isearch-toggle-lax-whitespace", L"空白をゆるく照合する（検索語の空白の連なりが、空白・タブ・改行の連なりに一致）かを切り替える。検索中でなければ検索を始める（isearch-mode-map の M-s SPC）", {},
            [e](ISearch& s, const CallContext&) { s.toggleLaxWhitespace(*e); });
  startable(L"isearch-toggle-invisible", L"見えない文字も検索するかを切り替える（nem に見えない文字の属性は無いので、結果は変わらない）。検索中でなければ検索を始める（isearch-mode-map の M-s i）", {},
            [e](ISearch& s, const CallContext&) { s.toggleInvisible(*e); });
  stateCommand(L"isearch-beginning-of-buffer", L"検索中だけ。バッファの先頭から count 個目の一致へ移る（向きは変えない。負は isearch-end-of-buffer）（isearch-mode-map の M-s M-<）",
               {Param::count(1, L"先頭から何個目か")}, [e](ISearch& s, const CallContext& c) { s.jumpToEnd(*e, true, c.integer(L"count", 1)); });
  stateCommand(L"isearch-end-of-buffer", L"検索中だけ。バッファの末尾から数えて count 個目の一致へ移る（向きは変えない。負は isearch-beginning-of-buffer）（isearch-mode-map の M-s M->）",
               {Param::count(1, L"末尾から何個目か")}, [e](ISearch& s, const CallContext& c) { s.jumpToEnd(*e, false, c.integer(L"count", 1)); });
  // C-u M-%（delimited）・M-- M-%（backward）: 前置引数を、キーから呼ばれたときだけ引数にする（Emacs の isearch-query-replace の arg）
  auto replaceFlags = [e](const wchar_t* name) {
    if (Command* c = e->commands().findMutable(name))
      c->collect = [](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
        if (prefix && !args.get(L"delimited") && !args.get(L"backward")) args.set(*prefix < 0 ? L"backward" : L"delimited", Value::boolean(true));
        proceed(std::move(args));
      };
  };
  stateCommand(L"isearch-query-replace", L"検索中だけ。検索を終え、検索語を from にして query-replace を始める（ポイントは一致の頭へ。to を尋ねる）。delimited（C-u）は語の境目に挟まれた一致だけ、backward（M--）は後ろ向きに置換する（isearch-mode-map の M-%）",
               {Param::optional(L"delimited", L"boolean", L"語の境目に挟まれた一致だけ置換する（C-u）", Value::boolean(false)), Param::optional(L"backward", L"boolean", L"後ろ向きに置換する（M--。負の前置引数）", Value::boolean(false))},
               [e](ISearch& s, const CallContext& c) { s.queryReplace(*e, false, c.boolean(L"delimited"), c.boolean(L"backward")); });
  stateCommand(L"isearch-query-replace-regexp", L"検索中だけ。検索を終え、検索語を正規表現の from にして query-replace-regexp を始める。delimited・backward は isearch-query-replace と同じ（isearch-mode-map の C-M-%）",
               {Param::optional(L"delimited", L"boolean", L"語の境目に挟まれた一致だけ置換する（C-u）", Value::boolean(false)), Param::optional(L"backward", L"boolean", L"後ろ向きに置換する（M--。負の前置引数）", Value::boolean(false))},
               [e](ISearch& s, const CallContext& c) { s.queryReplace(*e, true, c.boolean(L"delimited"), c.boolean(L"backward")); });
  replaceFlags(L"isearch-query-replace");
  replaceFlags(L"isearch-query-replace-regexp");
  stateCommand(L"isearch-occur", L"検索中だけ。検索を終え、検索語に合う行の一覧を *Occur* に出す（occur。isearch-mode-map の M-s o）", {},
               [e](ISearch& s, const CallContext&) { s.finishThen(*e, L"occur", false); });
  stateCommand(L"isearch-highlight-regexp", L"検索中だけ。検索を終え、検索語に合う所を顔（既定 hi-yellow。尋ねる）で強調したままにする（highlight-regexp。isearch-mode-map の M-s h r）", {},
               [e](ISearch& s, const CallContext&) { s.finishThen(*e, L"highlight-regexp", true); });
  stateCommand(L"isearch-highlight-lines-matching-regexp",
               L"検索中だけ。検索を終え、検索語に合う行を顔（既定 hi-yellow。尋ねる）で強調したままにする（highlight-lines-matching-regexp。isearch-mode-map の M-s h l）", {},
               [e](ISearch& s, const CallContext&) { s.finishThen(*e, L"highlight-lines-matching-regexp", true); });

  // ヘルプ（isearch-help-map。検索は続く）。検索中でなくても使える
  auto helpCommand = [e](const std::wstring& name, const std::wstring& doc, std::function<void(const CallContext&)> body) {
    Command& c = e->implement(name, [body](const CallContext& ctx) {
      body(ctx);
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
  helpCommand(L"isearch-help-for-help", L"isearch のヘルプの一覧を出し、次の 1 打（b・k・m・?・q）を読む。検索は続く（isearch-mode-map の C-h C-h・<f1> <f1>・C-h ?）",
              [e](const CallContext&) {
                if (e->keyState<IsearchHelpState>()) {  // 画面を出している間に別の打: 鳴らして続ける
                  e->beep();
                  return;
                }
                e->showText(L"*Help*", kIsearchHelp);
                e->pushKeyState(std::make_shared<IsearchHelpState>());
              });
  helpCommand(L"isearch-describe-bindings", L"isearch のキーの割り当ての一覧を *Help* に出す（isearch-help-map の b）", [e](const CallContext&) {
    leaveIsearchHelp(*e);
    e->showText(L"*Help*", isearchBindingsText(*e));
  });
  helpCommand(L"isearch-describe-key", L"次に打つキー（isearch のキーマップで引く）の説明を *Help* に出す（isearch-help-map の k）", [e](const CallContext&) {
    leaveIsearchHelp(*e);
    e->call(L"describe-key");
  });
  helpCommand(L"isearch-describe-mode", L"isearch の説明（isearch-forward のコマンドの説明）を *Help* に出す（isearch-help-map の m）", [e](const CallContext&) {
    leaveIsearchHelp(*e);
    Value args = Value::obj();
    args.set(L"name", Value::string(L"isearch-forward"));
    const Value r = e->call(L"describe-command", args);
    e->showText(L"*Help*", r.isString() ? r.s : std::wstring());
  });
  implementKeyStateCommand<IsearchHelpState>(*e, L"help-quit", L"help", L"ヘルプの画面（isearch-help-for-help）の間だけ。画面を閉じて検索に戻る（isearch-help-map の q）", {},
                                             [e](IsearchHelpState& h, const CallContext&) { e->popKeyState(&h); });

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
}

}  // namespace nem::core
