// occur・hi-lock（Emacs の replace.el の occur・hi-lock.el の highlight-regexp など）。isearch-occur・isearch-highlight-regexp が呼ぶ（ad1-commands §6.1）。
//   occur: 正規表現に合う行を *Occur* に一覧する（occur-mode。RET・C-c C-c でその場所へ）
//   highlight-regexp・highlight-lines-matching-regexp・unhighlight-regexp: 合う所・行を顔で強調したままにする（バッファごと）
#include <windows.h>

#include <algorithm>

#include "../../core/HiLock.h"
#include "../../core/SearchCommon.h"

namespace nem::core {

namespace {

struct OccurData {
  BufferId source{};
  struct Row {
    LineNo outLine = 0;   // *Occur* の行
    LineNo srcLine = 0;   // 元のバッファの行
    Pos column = 0;       // 最初の一致の桁（行頭から）
  };
  std::vector<Row> rows;
};

std::wstring padLeft(long long n, std::size_t width) {
  std::wstring s = std::to_wstring(n);
  return s.size() >= width ? s : std::wstring(width - s.size(), L' ') + s;
}

}  // namespace

void addHiLockSpans(Editor& ed, Buffer& b, LineNo top, LineNo count, std::vector<std::vector<HighlightSpan>>& spans) {
  const HiLockData* hl = b.get<HiLockData>(L"hi-lock");
  if (!hl || hl->rules.empty()) return;
  for (const HiLockRule& r : hl->rules) {
    text::SearchSpec spec;
    spec.pattern = r.regexp;
    spec.regex = true;
    spec.caseFold = !text::patternHasUppercase(r.regexp, true);
    for (LineNo i = 0; i < count && static_cast<std::size_t>(i) < spans.size(); ++i) {
      const LineNo n = top + i;
      if (n < 0 || n >= b.text.lineCount()) continue;
      const std::wstring line = b.lineText(n);
      const text::Text t(line);
      Pos from = 0;
      for (int guard = 0; guard < 500; ++guard) {
        const auto res = text::search(t, spec, from, t.size());
        if (!res.status.isOk() || !res.value) break;
        const text::Match& m = *res.value;
        if (r.lines) {
          spans[static_cast<std::size_t>(i)].push_back(HighlightSpan{0, std::max<Pos>(1, t.size()), r.face});
          break;
        }
        if (m.end > m.start) spans[static_cast<std::size_t>(i)].push_back(HighlightSpan{m.start, m.end, r.face});
        from = std::max(m.end, m.start + 1);
        if (from > t.size()) break;
      }
    }
  }
  (void)ed;
}

void registerOccur(Editor& ed) {
  Editor* e = &ed;

  // hi-lock の顔（hi-yellow・hi-pink・hi-green・hi-blue）の既定は built-in の JS（faces.js）が宣言する（AD-5）

  // ---- occur
  Command& oc = ed.implement(L"occur", [e](const CallContext& c) {
    const std::wstring regexp = c.string(L"regexp");
    if (regexp.empty()) throw NemError(L"検索する文字列が空です");
    const long long nlines = c.integer(L"nlines", 0);
    Buffer& src = e->working();
    text::SearchSpec spec;
    spec.pattern = regexp;
    spec.regex = true;
    spec.caseFold = !text::patternHasUppercase(regexp, true);
    long long matches = 0, lines = 0;
    std::vector<std::wstring> out;
    OccurData data;
    data.source = src.id;
    const LineNo total = src.text.lineCount();
    std::vector<char> hit(static_cast<std::size_t>(total), 0);
    std::vector<Pos> firstCol(static_cast<std::size_t>(total), 0);
    for (LineNo n = 0; n < total; ++n) {
      const std::wstring line = src.lineText(n);
      const text::Text t(line);
      Pos from = 0;
      bool any = false;
      for (int guard = 0; guard < 10000; ++guard) {
        const auto r = text::search(t, spec, from, t.size());
        if (!r.status.isOk()) throw NemError(r.status.message);
        if (!r.value) break;
        if (!any) firstCol[static_cast<std::size_t>(n)] = r.value->start;
        any = true;
        ++matches;
        from = std::max(r.value->end, r.value->start + 1);
        if (from > t.size()) break;
      }
      if (any) {
        hit[static_cast<std::size_t>(n)] = 1;
        ++lines;
      }
    }
    if (matches == 0) {
      e->message(L"No matches for `" + regexp + L"'");
      return Value::integer(0);
    }
    std::wstring head = std::to_wstring(matches) + (matches == 1 ? L" match" : L" matches");
    if (matches != lines) head += L" in " + std::to_wstring(lines) + (lines == 1 ? L" line" : L" lines");
    std::wstring text = head + L" for \"" + regexp + L"\" in buffer: " + src.name + L"\n";
    LineNo outLine = 1;
    LineNo lastShown = -1;
    for (LineNo n = 0; n < total; ++n) {
      if (!hit[static_cast<std::size_t>(n)]) continue;
      const LineNo lo = std::max<LineNo>(0, n - nlines), hi = std::min<LineNo>(total - 1, n + nlines);
      if (nlines > 0 && lastShown >= 0 && lo > lastShown + 1) {
        text += L"--------\n";
        ++outLine;
      }
      for (LineNo k = std::max(lo, lastShown + 1); k <= hi; ++k) {
        const bool isHit = hit[static_cast<std::size_t>(k)] != 0;
        text += padLeft(k + 1, 7) + (isHit ? L":" : L"-") + src.lineText(k) + L"\n";
        data.rows.push_back({outLine, k, isHit ? firstCol[static_cast<std::size_t>(k)] : 0});
        ++outLine;
        lastShown = k;
      }
    }
    Buffer& b = e->showText(L"*Occur*", text, L"occur-mode");
    b.ensure<OccurData>(L"occur") = data;
    return Value::integer(matches);
  });
  oc.params = {Param::requiredString(L"regexp", L"行を選ぶ正規表現（ICU）"), Param::optional(L"nlines", L"integer", L"合う行の前後に添える行数（省略で 0）")};
  oc.doc = L"正規表現に合う行を *Occur* に一覧する（行番号つき。RET・C-c C-c でその場所へ）。nlines で前後の行も添える。合う行が無ければ何も作らない。戻り値は一致の数";
  oc.returnType = L"integer";
  oc.returns = L"一致の数";
  oc.collect = ed.askString(L"regexp", [] {
    MinibufferRequest r;
    r.prompt = L"List lines matching regexp: ";
    r.history = L"occur";
    return r;
  });

  Command& go = ed.implement(L"occur-mode-goto-occurrence", [e](const CallContext&) {
    Buffer& b = e->working();
    const OccurData* d = b.get<OccurData>(L"occur");
    if (!d) throw NemError(L"*Occur* の中で使います");
    const LineNo line = b.currentLine();
    const OccurData::Row* row = nullptr;
    for (const auto& r : d->rows)
      if (r.outLine == line) row = &r;
    if (!row) throw NemError(L"No occurrence on this line");
    Buffer* src = e->buffer(d->source);
    if (!src) throw NemError(L"Buffer was killed");
    const BufferId occurId = b.id;
    const LineNo sl = std::clamp<LineNo>(row->srcLine, 0, src->text.lineCount() - 1);
    const Pos p = std::min<Pos>(src->text.lineStart(sl) + row->column, src->text.lineEnd(sl));
    // 一覧の窓のままなら、別の窓（無ければ分けて）に元のバッファを出す
    if (e->selectedWindow().buffer == occurId) {
      Window* other = nullptr;
      for (auto& w : e->currentFrame().windows)
        if (w->buffer != occurId) {
          other = w.get();
          break;
        }
      if (!other) {
        try {
          other = &e->splitWindow(e->selectedWindow(), true);
        } catch (const NemError&) {
        }
      }
      if (other) e->selectWindow(other->id);
    }
    e->switchToBuffer(*src);
    e->setWindowPoint(e->selectedWindow(), p);
    return Value::null();
  });
  go.params.clear();
  go.doc = L"*Occur* の、カーソルの行の一致の場所へ移る（別の窓に元のバッファを出す）（occur-mode の RET・C-c C-c）";
  go.collect = nullptr;

  // ---- hi-lock
  auto face = [](const CallContext& c) {
    const std::wstring f = c.string(L"face");
    return f.empty() ? std::wstring(L"hi-yellow") : f;
  };
  auto hl = [e, face](bool lines) {
    return [e, face, lines](const CallContext& c) {
      const std::wstring regexp = c.string(L"regexp");
      if (regexp.empty()) throw NemError(L"検索する文字列が空です");
      text::SearchSpec spec;
      spec.pattern = regexp;
      spec.regex = true;
      const text::Text probe(L"");
      const auto r = text::search(probe, spec, 0, 0);  // 読めない正規表現は先に誤りにする
      if (!r.status.isOk()) throw NemError(r.status.message);
      Buffer& b = e->working();
      auto& d = b.ensure<HiLockData>(L"hi-lock");
      const std::wstring f = face(c);
      e->faceId(f);
      d.rules.erase(std::remove_if(d.rules.begin(), d.rules.end(), [&](const HiLockRule& x) { return x.regexp == regexp && x.lines == lines; }), d.rules.end());
      d.rules.push_back({regexp, f, lines});
      e->dirty = true;
      return Value::string(regexp);
    };
  };
  auto askRegexAndFace = [e](const std::wstring& prompt, const std::wstring& history) {
    return [e, prompt, history](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"regexp")) {
        proceed(std::move(args));
        return;
      }
      MinibufferRequest r;
      r.prompt = prompt;
      r.history = history;
      auto cont = proceed;
      r.done = [e, args, cont](const std::wstring& regexp) mutable {
        if (regexp.empty()) return;
        args.set(L"regexp", Value::string(regexp));
        if (args.get(L"face")) {
          cont(args);
          return;
        }
        MinibufferRequest f;
        f.prompt = L"Highlight using face (default hi-yellow): ";
        f.history = L"face";
        f.done = [args, cont](const std::wstring& face) mutable {
          if (!face.empty()) args.set(L"face", Value::string(face));
          cont(args);
        };
        e->read(std::move(f));
      };
      e->read(std::move(r));
    };
  };
  Command& hr = ed.implement(L"highlight-regexp", hl(false));
  hr.params = {Param::requiredString(L"regexp", L"強調する正規表現（ICU）"), Param::optional(L"face", L"string", L"顔の名前（省略で hi-yellow）")};
  hr.doc = L"正規表現に合う所を顔（既定 hi-yellow）で強調したままにする（バッファごと。unhighlight-regexp で外す）。戻り値は正規表現";
  hr.returnType = L"string";
  hr.returns = L"強調した正規表現";
  hr.collect = askRegexAndFace(L"Regexp to highlight: ", L"highlight");
  Command& hlm = ed.implement(L"highlight-lines-matching-regexp", hl(true));
  hlm.params = hr.params;
  hlm.doc = L"正規表現に合う行を丸ごと顔（既定 hi-yellow）で強調したままにする（バッファごと。unhighlight-regexp で外す）。戻り値は正規表現";
  hlm.returnType = L"string";
  hlm.returns = L"強調した正規表現";
  hlm.collect = askRegexAndFace(L"Regexp of lines to highlight: ", L"highlight");
  Command& un = ed.implement(L"unhighlight-regexp", [e](const CallContext& c) {
    Buffer& b = e->working();
    auto* d = b.get<HiLockData>(L"hi-lock");
    long long n = 0;
    if (d) {
      if (c.has(L"regexp")) {
        const std::wstring regexp = c.string(L"regexp");
        const auto before = d->rules.size();
        d->rules.erase(std::remove_if(d->rules.begin(), d->rules.end(), [&](const HiLockRule& x) { return x.regexp == regexp; }), d->rules.end());
        n = static_cast<long long>(before - d->rules.size());
      } else {
        n = static_cast<long long>(d->rules.size());
        d->rules.clear();
      }
    }
    e->dirty = true;
    return Value::integer(n);
  });
  un.params = {Param::optional(L"regexp", L"string", L"外す正規表現（省略で全部）")};
  un.doc = L"highlight-regexp・highlight-lines-matching-regexp の強調を外す（regexp を省くと全部）。戻り値は外した数";
  un.returnType = L"integer";
  un.returns = L"外した数";
  un.collect = nullptr;
}

}  // namespace nem::core
