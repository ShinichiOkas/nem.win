// 色付けの本体（options-modes §3）。nem.mac の Highlight.swift の規則（main の src/NemCore/Highlight.cpp から載せ替え）。
#include "nem/Highlight.h"

#include <icu.h>

#include <algorithm>
#include <atomic>
#include <cwctype>
#include <execution>
#include <future>
#include <set>
#include <unordered_map>

#include "Graphemes.h"

namespace nem::text {

namespace {

// 1 行に当てる正規表現
class LineRegex {
 public:
  static std::shared_ptr<LineRegex> compile(const std::wstring& pattern, bool multiline) {
    UErrorCode st = U_ZERO_ERROR;
    UParseError pe{};
    URegularExpression* re = uregex_open(reinterpret_cast<const UChar*>(pattern.c_str()), static_cast<int32_t>(pattern.size()),
                                         multiline ? UREGEX_MULTILINE : 0, &pe, &st);
    if (U_FAILURE(st) || !re) {
      if (re) uregex_close(re);
      return nullptr;
    }
    auto r = std::make_shared<LineRegex>();
    r->re_ = re;
    return r;
  }
  LineRegex() = default;
  LineRegex(const LineRegex&) = delete;
  LineRegex& operator=(const LineRegex&) = delete;
  ~LineRegex() {
    if (re_) uregex_close(re_);
  }
  // text に当てる準備。match を呼んでいる間、text は生きていること。
  bool bind(std::wstring_view text) {
    UErrorCode st = U_ZERO_ERROR;
    uregex_setText(re_, reinterpret_cast<const UChar*>(text.empty() ? L"" : text.data()), static_cast<int32_t>(text.size()), &st);
    // 戻り読みが爆発する式（利用者のモードの (a+)+b など）で中核が固まると、未保存を保存できなくなるので打ち切る
    // （打ち切った式はその先の色が付かないだけ。単位は ICU の step の束。長い行ほど広げる）
    uregex_setTimeLimit(re_, static_cast<int32_t>(std::min<std::size_t>(200 + text.size() / 100, 100000)), &st);
    return U_SUCCESS(st);
  }
  // 一致を探し始める位置が limit に達したら、そこで探すのをやめる（負なら最後まで）。当てる文字列は切らないので、
  // それより前から始まる一致は、最後まで探すときと同じ（閉じる記号が limit の先でも見える）。次の bind の後も効くので、
  // 使い終わりに -1 に戻す
  void stopAt(std::int64_t limit) {
    limit_ = limit;
    UErrorCode st = U_ZERO_ERROR;
    uregex_setFindProgressCallback(re_, limit < 0 ? nullptr : &LineRegex::proceed, limit < 0 ? nullptr : &limit_, &st);
  }
  bool findNext() {
    UErrorCode st = U_ZERO_ERROR;
    const bool ok = uregex_findNext(re_, &st) != 0;
    return ok && U_SUCCESS(st);
  }
  // 今の一致の組の UTF-16 の範囲。無い組は {-1,-1}
  std::pair<int, int> group(int g) {
    UErrorCode st = U_ZERO_ERROR;
    const int32_t a = uregex_start(re_, g, &st);
    const int32_t b = uregex_end(re_, g, &st);
    if (U_FAILURE(st) || a < 0) return {-1, -1};
    return {a, b};
  }

 private:
  static UBool U_CALLCONV proceed(const void* context, std::int64_t matchIndex) {
    return matchIndex < *static_cast<const std::int64_t*>(context);
  }
  URegularExpression* re_ = nullptr;
  std::int64_t limit_ = -1;
};

struct CodeBlock {
  std::shared_ptr<LineRegex> begin, end;
  int languageGroup = 0;
  std::wstring face = L"code-block";
  std::wstring fenceFace = L"markup";
  std::map<std::wstring, std::wstring> aliases;  // 言語の名前（小文字）→ モード名
};

struct Pattern {
  std::shared_ptr<LineRegex> regex;
  int group = 0;
  std::wstring face;
};

}  // namespace

struct Syntax {
  std::vector<std::wstring> lineComment;
  std::optional<std::pair<std::wstring, std::wstring>> blockComment;
  std::set<wchar_t> stringDelimiters;
  std::optional<wchar_t> escape = L'\\';
  std::unordered_map<std::wstring, std::wstring> keywords;  // 語 → 顔
  bool numbers = true;
  std::vector<Pattern> patterns;
  std::set<wchar_t> extraWordChars = {L'_'};
  bool exclusivePatterns = false;
  bool alignTables = false;
  std::optional<CodeBlock> codeBlock;
  std::wstring comment = L"comment", string = L"string", number = L"number";
};

namespace {

struct Fail {
  std::wstring message;
};

bool parseGroupNumber(const std::wstring& s, long long& out) {
  if (s.empty() || s.size() > 9) return false;
  long long v = 0;
  for (wchar_t c : s) {
    if (c < L'0' || c > L'9') return false;
    v = v * 10 + (c - L'0');
  }
  out = v;
  return true;
}

std::wstring describe(const Value& v) {
  switch (v.kind) {
    case Value::Kind::Null: return L"nil";
    case Value::Kind::Bool: return v.b ? L"t" : L"nil";
    case Value::Kind::Int: return std::to_wstring(v.i);
    case Value::Kind::String: return v.s;
    case Value::Kind::List: return L"[…]";
    default: return L"{…}";
  }
}

std::shared_ptr<Syntax> build(const Value& o) {
  auto r = std::make_shared<Syntax>();
  if (const Value* v = o.get(L"lineComment")) {
    if (v->isString()) {
      r->lineComment = {v->s};
    } else if (v->isList()) {
      std::vector<std::wstring> l;
      bool ok = true;
      for (const auto& e : v->list) {
        if (e.isString())
          l.push_back(e.s);
        else
          ok = false;
      }
      if (ok) r->lineComment = std::move(l);
    }
  }
  if (const Value* v = o.get(L"blockComment"); v && v->isList()) {
    if (std::all_of(v->list.begin(), v->list.end(), [](const Value& e) { return e.isString(); })) {
      if (v->list.size() != 2) throw Fail{L"blockComment は [開き, 閉じ] の 2 つ"};
      r->blockComment = std::make_pair(v->list[0].s, v->list[1].s);
    }
  }
  if (const Value* v = o.get(L"strings"); v && v->isString())
    for (wchar_t c : v->s) r->stringDelimiters.insert(c);
  if (const Value* v = o.get(L"escape"); v && v->isString()) {
    if (v->s.empty())
      r->escape.reset();
    else
      r->escape = v->s[0];
  }
  if (const Value* v = o.get(L"numbers"); v && v->isBool()) r->numbers = v->b;
  if (const Value* v = o.get(L"wordChars"); v && v->isString())
    for (wchar_t c : v->s) r->extraWordChars.insert(c);
  if (const Value* kw = o.get(L"keywords"); kw && !kw->isNull()) {
    if (!kw->isObject()) throw Fail{L"keywords はオブジェクト（顔の名前 → 語の配列）"};
    // 同じ語が 2 つの顔にあれば、名前の順で後の顔が勝つ
    std::vector<const std::pair<std::wstring, Value>*> faces;
    for (const auto& p : kw->object) faces.push_back(&p);
    std::sort(faces.begin(), faces.end(), [](const auto* a, const auto* b) { return a->first < b->first; });
    for (const auto* p : faces) {
      if (!p->second.isList()) throw Fail{L"keywords の値は語（文字列）の配列: " + p->first};
      for (const auto& w : p->second.list) {
        if (!w.isString()) throw Fail{L"keywords の語は文字列: " + p->first + L" の " + describe(w)};
        r->keywords[w.s] = p->first;
      }
    }
  }
  if (const Value* v = o.get(L"exclusive"); v && v->isBool()) r->exclusivePatterns = v->b;
  if (const Value* v = o.get(L"alignTables"); v && v->isBool()) r->alignTables = v->b;
  if (const Value* ps = o.get(L"patterns");
      ps && ps->isList() && std::all_of(ps->list.begin(), ps->list.end(), [](const Value& e) { return e.isObject(); })) {
    for (const auto& p : ps->list) {
      const Value* mv = p.get(L"match");
      if (!mv || !mv->isString()) throw Fail{L"patterns の各項目には match が要ります"};
      auto re = LineRegex::compile(mv->s, true);
      if (!re) throw Fail{L"正規表現が読めません: " + mv->s};
      const Value* face = p.get(L"face");
      const Value* faces = p.get(L"faces");
      if (face && face->isString()) {
        const Value* g = p.get(L"group");
        r->patterns.push_back({re, (g && g->isInt()) ? static_cast<int>(g->i) : 0, face->s});
      } else if (faces && !faces->isNull()) {
        if (!faces->isObject()) throw Fail{L"faces はオブジェクト（組の番号 → 顔の名前）: " + mv->s};
        std::vector<std::pair<long long, std::wstring>> groups;
        for (const auto& [key, name] : faces->object) {
          long long g = 0;
          if (!parseGroupNumber(key, g)) throw Fail{L"faces の鍵は組の番号: " + key};
          if (!name.isString()) throw Fail{L"faces の値は顔の名前（文字列）: " + key};
          groups.emplace_back(g, name.s);
        }
        std::stable_sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [g, name] : groups) r->patterns.push_back({re, static_cast<int>(g), name});
      } else {
        throw Fail{L"patterns の各項目には face か faces が要ります: " + mv->s};
      }
    }
  }
  if (const Value* c = o.get(L"codeBlock"); c && c->isObject()) {
    const Value* b = c->get(L"begin");
    const Value* e = c->get(L"end");
    if (!b || !b->isString() || !e || !e->isString()) throw Fail{L"codeBlock には begin と end が要ります"};
    CodeBlock cb;
    cb.begin = LineRegex::compile(b->s, false);
    cb.end = LineRegex::compile(e->s, false);
    if (!cb.begin || !cb.end) throw Fail{L"codeBlock の正規表現が読めません"};
    if (const Value* g = c->get(L"languageGroup"); g && g->isInt()) cb.languageGroup = static_cast<int>(g->i);
    if (const Value* f = c->get(L"face"); f && f->isString()) cb.face = f->s;
    if (const Value* f = c->get(L"fenceFace"); f && f->isString()) cb.fenceFace = f->s;
    if (const Value* a = c->get(L"aliases"); a && a->isObject()) {
      if (std::all_of(a->object.begin(), a->object.end(), [](const auto& p) { return p.second.isString(); }))
        for (const auto& [k, v] : a->object) cb.aliases[k] = v.s;
    }
    r->codeBlock = std::move(cb);
  }
  return r;
}

// 行の書記素の地図。色は書記素ごと、正規表現は UTF-16 の位置。
struct ClusterMap {
  std::wstring_view text;
  bool identity = true;
  std::vector<std::uint32_t> bounds;  // identity でなければ: 書記素の頭の位置（末尾を含む）
  std::size_t count = 0;

  explicit ClusterMap(std::wstring_view t) : text(t) {
    identity = detail::isSimple(t);
    if (identity) {
      count = t.size();
      return;
    }
    detail::boundaries(t, bounds);
    count = bounds.size() - 1;
  }
  std::size_t off(std::size_t k) const { return identity ? k : bounds[k]; }
  std::size_t len(std::size_t k) const { return identity ? 1 : bounds[k + 1] - bounds[k]; }
  // UTF-16 の位置を含む書記素の番号（末尾は count）
  std::size_t idx(std::size_t o) const {
    if (identity) return o;
    auto it = std::upper_bound(bounds.begin(), bounds.end(), static_cast<std::uint32_t>(o));
    return static_cast<std::size_t>(it - bounds.begin()) - 1;
  }
  bool isBoundary(std::size_t o) const {
    return identity || o >= text.size() || std::binary_search(bounds.begin(), bounds.end(), static_cast<std::uint32_t>(o));
  }
  UChar32 codePoint(std::size_t k) const {
    const std::size_t o = off(k);
    const wchar_t c = text[o];
    if (c >= 0xD800 && c < 0xDC00 && o + 1 < text.size()) return 0x10000 + ((c - 0xD800) << 10) + (text[o + 1] - 0xDC00);
    return c;
  }
  bool single(std::size_t k, wchar_t w) const { return len(k) == 1 && text[off(k)] == w; }
};

bool isLetterCp(UChar32 c) {
  if (c < 128) return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  const int8_t t = u_charType(c);
  return t >= U_UPPERCASE_LETTER && t <= U_OTHER_LETTER;
}
bool isNumberCp(UChar32 c) {
  if (c < 128) return c >= '0' && c <= '9';
  const int8_t t = u_charType(c);
  return t == U_DECIMAL_DIGIT_NUMBER || t == U_LETTER_NUMBER || t == U_OTHER_NUMBER;
}

using Paint = std::vector<const std::wstring*>;  // 書記素ごとの顔（nullptr は無し）

// ---- 長い行の第 2 段: 一致を探すのを式ごとに別のコアで行う
// 一致の並びは式と当てる文字列だけで決まる（ほかの規則の塗りを見ない）ので、先に全部の式の一致を集め、
// 塗るのは規則の順に 1 本で行う。塗った結果は 1 本で順に探すときと同じ
constexpr std::size_t kParallelFrom = 32768;  // 塗る部分がこれ以上なら分ける（短い行は分ける手間の方が大きい）

using Matches = std::vector<std::pair<int, int>>;  // 塗る組の UTF-16 の範囲（見つかった順）

// 同じ式（faces で組ごとに分けた規則は 1 つの式を使う）は 1 回だけ探す。式 1 つは 1 本のスレッドだけが触る。
// 戻りは規則ごとの一致。失敗（メモリ不足）は空を返し、呼び手が 1 本で探す
std::vector<Matches> findAll(const std::vector<Pattern>& patterns, std::wstring_view text, std::wstring_view whole) noexcept {
  try {
    std::vector<Matches> found(patterns.size());
    std::vector<std::vector<std::size_t>> jobs;  // 式ごとの規則の番号
    for (std::size_t i = 0; i < patterns.size(); ++i) {
      auto it = std::find_if(jobs.begin(), jobs.end(), [&](const auto& j) { return patterns[j[0]].regex == patterns[i].regex; });
      if (it == jobs.end())
        jobs.push_back({i});
      else
        it->push_back(i);
    }
    std::atomic<bool> failed{false};
    std::for_each(std::execution::par, jobs.begin(), jobs.end(), [&](const std::vector<std::size_t>& job) noexcept {
      try {
        LineRegex& re = *patterns[job[0]].regex;
        const bool partial = whole.size() > text.size();
        if (!re.bind(partial ? whole : text)) return;
        if (partial) re.stopAt(static_cast<std::int64_t>(text.size()));
        while (re.findNext()) {
          for (const std::size_t i : job) {
            const auto g = re.group(patterns[i].group);
            if (g.first < 0 || g.second <= g.first || static_cast<std::size_t>(g.first) >= text.size()) continue;
            found[i].push_back(g);
          }
        }
        if (partial) re.stopAt(-1);
      } catch (...) {
        patterns[job[0]].regex->stopAt(-1);
        failed = true;
      }
    });
    if (failed) return {};
    return found;
  } catch (...) {
    return {};
  }
}

// 1 行を規則 r で塗る（コードブロックは見ない）。戻りはブロックコメントの中か。
// whole: 行の全部（cm がその頭の部分だけのとき）。正規表現はいつも行の全部に当てる
bool paintLine(const ClusterMap& cm, bool inComment, const Syntax& r, Paint& ids, bool stateOnly = false,
               std::wstring_view whole = {}) {
  const std::wstring_view text = cm.text;
  const std::size_t n = cm.count;
  if (!stateOnly) ids.assign(n, nullptr);
  std::vector<char> done(stateOnly ? 0 : n, 0);  // 第 1 段で塗った字（排他の規則では正規表現で塗った字も）
  bool state = inComment && r.blockComment.has_value();
  std::size_t i = 0;

  const auto at = [&](std::size_t p, const std::wstring& s) {
    if (s.empty() || p >= n) return false;
    const std::size_t o = cm.off(p);
    if (text[o] != s[0]) return false;  // ほとんどの字はここで外れる（長い行は字ごとに何度も呼ぶ）
    if (o + s.size() > text.size() || text.compare(o, s.size(), s) != 0) return false;
    return cm.isBoundary(o + s.size());
  };
  const auto after = [&](std::size_t p, const std::wstring& s) { return cm.idx(cm.off(p) + s.size() - 1) + 1; };
  const auto paint = [&](std::size_t a, std::size_t b, const std::wstring* face) {
    if (stateOnly) return;
    for (std::size_t k = a; k < std::min(b, n); ++k) {
      ids[k] = face;
      done[k] = 1;
    }
  };
  const auto isWord = [&](std::size_t k) {
    const UChar32 c = cm.codePoint(k);
    if (isLetterCp(c) || isNumberCp(c)) return true;
    return cm.len(k) == 1 && r.extraWordChars.count(text[cm.off(k)]) != 0;
  };

  // 状態だけ求めるとき: コメントと文字列を始める字がどれも語や数の字でなければ、始める字の所まで飛ばせる
  bool opens[128] = {};
  bool skip = stateOnly;
  if (skip) {
    const auto opener = [&](wchar_t c) {
      if (c >= 128 || c == L'.' || (c >= L'0' && c <= L'9') || ((c | 32) >= L'a' && (c | 32) <= L'z') || r.extraWordChars.count(c) != 0)
        skip = false;
      else
        opens[c] = true;
    };
    for (const std::wstring& lc : r.lineComment)
      if (!lc.empty()) opener(lc[0]);
    if (r.blockComment && !r.blockComment->first.empty()) opener(r.blockComment->first[0]);
    for (const wchar_t c : r.stringDelimiters) opener(c);
  }

  // 長い行は、下の第 1 段と並べて第 2 段の一致を先に探し始める
  std::future<std::vector<Matches>> ahead;
  if (!stateOnly && text.size() >= kParallelFrom && !r.patterns.empty()) {
    try {
      ahead = std::async(std::launch::async, [&r, text, whole]() noexcept { return findAll(r.patterns, text, whole); });
    } catch (...) {  // スレッドを用意できなければ 1 本で探す
    }
  }

  std::wstring word;
  while (i < n) {
    if (skip && !state) {
      while (i < n) {
        const wchar_t c = text[cm.off(i)];
        if (c < 128 && opens[c]) break;
        ++i;
      }
      if (i >= n) break;
    }
    if (state) {
      const std::wstring& close = r.blockComment->second;
      std::size_t j = i;
      while (j < n && !at(j, close)) ++j;
      if (j < n) {
        const std::size_t e = after(j, close);
        paint(i, e, &r.comment);
        i = e;
        state = false;
      } else {
        paint(i, n, &r.comment);
        i = n;
      }
      continue;
    }
    if (std::any_of(r.lineComment.begin(), r.lineComment.end(), [&](const std::wstring& lc) { return at(i, lc); })) {
      paint(i, n, &r.comment);
      break;
    }
    if (r.blockComment && at(i, r.blockComment->first)) {
      const std::size_t e = after(i, r.blockComment->first);
      paint(i, e, &r.comment);
      i = e;
      state = true;
      continue;
    }
    if (cm.len(i) == 1 && r.stringDelimiters.count(text[cm.off(i)]) != 0) {
      const wchar_t quote = text[cm.off(i)];
      std::size_t j = i + 1;
      while (j < n && !cm.single(j, quote)) {
        if (r.escape && cm.single(j, *r.escape)) ++j;
        ++j;
      }
      paint(i, j + 1, &r.string);
      i = std::min(n, j + 1);
      continue;
    }
    if (r.numbers && isNumberCp(cm.codePoint(i)) && (i == 0 || !isWord(i - 1))) {
      std::size_t j = i;
      while (j < n && (isWord(j) || cm.single(j, L'.'))) ++j;
      paint(i, j, &r.number);
      i = j;
      continue;
    }
    if (isWord(i)) {
      std::size_t j = i;
      while (j < n && isWord(j)) ++j;
      if (!stateOnly && !r.keywords.empty()) {
        const std::size_t a = cm.off(i), b = j < n ? cm.off(j) : text.size();
        word.assign(text.substr(a, b - a));
        if (auto it = r.keywords.find(word); it != r.keywords.end()) paint(i, j, &it->second);
      }
      i = j;
      continue;
    }
    ++i;
  }

  // 第 2 段: 正規表現の規則（UTF-16 の位置を書記素の位置に直して当てる）
  const auto apply = [&](const Pattern& p, std::pair<int, int> g) {
    const std::size_t a = cm.idx(static_cast<std::size_t>(g.first));
    const std::size_t b = static_cast<std::size_t>(g.second) >= text.size() ? n : cm.idx(static_cast<std::size_t>(g.second));
    for (std::size_t k = a; k < b && k < n; ++k) {
      if (done[k]) continue;
      ids[k] = &p.face;
      if (r.exclusivePatterns) done[k] = 1;
    }
  };
  if (ahead.valid()) {
    const std::vector<Matches> found = ahead.get();
    if (found.size() == r.patterns.size()) {
      for (std::size_t m = 0; m < found.size(); ++m)
        for (const auto& g : found[m]) apply(r.patterns[m], g);
      return state;
    }
  }
  for (const Pattern& p : r.patterns) {
    if (n == 0 || stateOnly) break;
    const bool partial = whole.size() > text.size();
    if (!p.regex->bind(partial ? whole : text)) continue;
    if (partial) p.regex->stopAt(static_cast<std::int64_t>(text.size()));
    while (p.regex->findNext()) {
      const auto g = p.regex->group(p.group);
      if (g.first < 0 || g.second <= g.first || static_cast<std::size_t>(g.first) >= text.size()) continue;
      apply(p, g);
    }
    if (partial) p.regex->stopAt(-1);
  }
  return state;
}

// 書記素ごとの顔を区間にまとめる
void toSpans(const Paint& ids, const std::wstring& block, std::vector<ColorSpan>& out) {
  const std::size_t n = ids.size();
  std::size_t i = 0;
  while (i < n) {
    std::size_t j = i + 1;
    while (j < n && (ids[j] == ids[i] || (ids[i] && ids[j] && *ids[i] == *ids[j]))) ++j;
    if (ids[i] || !block.empty())
      out.push_back({static_cast<Pos>(i), static_cast<Pos>(j), ids[i] ? *ids[i] : std::wstring(), block});
    i = j;
  }
}

std::wstring escapeHtml(std::wstring_view s) {
  std::wstring o;
  o.reserve(s.size());
  for (wchar_t c : s) {
    if (c == L'&')
      o += L"&amp;";
    else if (c == L'<')
      o += L"&lt;";
    else if (c == L'>')
      o += L"&gt;";
    else
      o += c;
  }
  return o;
}

std::wstring lowered(std::wstring_view s) {
  std::wstring o(s);
  for (auto& c : o) c = static_cast<wchar_t>(std::towlower(c));
  return o;
}

}  // namespace

Status compileSyntax(const Value& spec, std::shared_ptr<const Syntax>& out) {
  try {
    out = build(spec);
    return Status::ok();
  } catch (const Fail& f) {
    return Status::error(f.message);
  }
}

std::shared_ptr<const Syntax> HighlightEngine::embedded(const std::wstring& lang,
                                                       const std::map<std::wstring, std::wstring>* aliases) const {
  if (lang.empty() || !lookup_.syntaxOf) return nullptr;
  std::wstring mode;
  if (aliases) {
    if (auto it = aliases->find(lang); it != aliases->end()) mode = it->second;
  }
  if (mode.empty() && lookup_.modeForFileName) {
    const std::wstring m = lookup_.modeForFileName(L"x." + lang);
    if (!m.empty() && m != L"fundamental-mode") mode = m;
  }
  if (mode.empty() && lookup_.hasMode && lookup_.hasMode(lang + L"-mode")) mode = lang + L"-mode";
  if (mode.empty()) return nullptr;
  return lookup_.syntaxOf(mode);
}

std::shared_ptr<const Syntax> HighlightEngine::embeddedSeen(const std::wstring& lang,
                                                           const std::map<std::wstring, std::wstring>* aliases) {
  for (const Embedded& e : embeddedSeen_)
    if (e.aliases == aliases && e.lang == lang) return e.syntax;
  auto found = embedded(lang, aliases);
  embeddedSeen_.push_back({aliases, lang, found});
  return found;
}

int HighlightEngine::languageIndex(const std::wstring& lang) {
  for (std::size_t i = 0; i < languages_.size(); ++i)
    if (languages_[i] == lang) return static_cast<int>(i);
  if (languages_.size() >= 126) return 0;
  languages_.push_back(lang);
  return static_cast<int>(languages_.size() - 1);
}

LineState HighlightEngine::line(std::wstring_view whole, LineState entry, const Syntax& r, std::vector<ColorSpan>& out,
                                std::size_t paintLength) {
  out.clear();
  const std::wstring_view text = whole.substr(0, std::min(paintLength, whole.size()));  // 色を塗る部分
  const ClusterMap cm(text);
  const Pos n = static_cast<Pos>(cm.count);
  Paint ids;
  if (r.codeBlock) {
    const CodeBlock& cb = *r.codeBlock;
    const auto fill = [&](const std::wstring& face) {
      if (n > 0) out.push_back({0, n, face, cb.face});
    };
    if (entry >= 2) {
      const int v = entry - 2, li = v >> 1;
      if (cb.end->bind(whole) && cb.end->findNext()) {
        fill(cb.fenceFace);
        return 0;
      }
      const std::wstring lang = li < static_cast<int>(languages_.size()) ? languages_[static_cast<std::size_t>(li)] : std::wstring();
      const auto inner = embeddedSeen(lang, &cb.aliases);
      if (!inner) {
        fill(std::wstring());
        return entry;
      }
      const bool exit = paintLine(cm, (v & 1) != 0, *inner, ids, false, whole);
      toSpans(ids, cb.face, out);
      return static_cast<LineState>(2 + li * 2 + (exit ? 1 : 0));
    }
    // コードブロックの始まりの判定はブロックコメントの状態より先（§6）
    if (cb.begin->bind(whole) && cb.begin->findNext()) {
      std::wstring lang;
      if (cb.languageGroup > 0) {
        const auto g = cb.begin->group(cb.languageGroup);
        if (g.first >= 0) lang = lowered(whole.substr(static_cast<std::size_t>(g.first), static_cast<std::size_t>(g.second - g.first)));
      }
      fill(cb.fenceFace);
      return static_cast<LineState>(2 + languageIndex(lang) * 2);
    }
  }
  const bool exit = paintLine(cm, entry == 1, r, ids, false, whole);
  toSpans(ids, std::wstring(), out);
  return exit ? 1 : 0;
}

LineState HighlightEngine::state(std::wstring_view text, LineState entry, const Syntax& r) {
  // 状態を変えうるのはブロックコメントの開き・閉じとコードブロックの境だけ。開き（閉じ）の字が無い行は走査しない。
  const auto commentExit = [&](bool inComment, const Syntax& rules) {
    if (!rules.blockComment) return false;
    const std::wstring& mark = inComment ? rules.blockComment->second : rules.blockComment->first;
    if (mark.empty() || text.find(mark) == std::wstring_view::npos) return inComment;
    std::vector<ColorSpan> unused;
    const ClusterMap cm(text);
    Paint ids;
    return paintLine(cm, inComment, rules, ids, true);
  };
  if (r.codeBlock) {
    const CodeBlock& cb = *r.codeBlock;
    if (entry >= 2) {
      const int v = entry - 2, li = v >> 1;
      if (cb.end->bind(text) && cb.end->findNext()) return 0;
      const std::wstring lang = li < static_cast<int>(languages_.size()) ? languages_[static_cast<std::size_t>(li)] : std::wstring();
      const auto inner = embeddedSeen(lang, &cb.aliases);
      if (!inner) return entry;
      return static_cast<LineState>(2 + li * 2 + (commentExit((v & 1) != 0, *inner) ? 1 : 0));
    }
    if (cb.begin->bind(text) && cb.begin->findNext()) {
      std::wstring lang;
      if (cb.languageGroup > 0) {
        const auto g = cb.begin->group(cb.languageGroup);
        if (g.first >= 0) lang = lowered(text.substr(static_cast<std::size_t>(g.first), static_cast<std::size_t>(g.second - g.first)));
      }
      return static_cast<LineState>(2 + languageIndex(lang) * 2);
    }
  }
  return commentExit(entry == 1, r) ? 1 : 0;
}

std::wstring HighlightEngine::toHtml(std::wstring_view code, std::wstring_view lang,
                                     const std::function<std::wstring(const std::wstring&)>& classNameOf) {
  const auto rules = embedded(lowered(lang), nullptr);
  if (!rules) return escapeHtml(code);
  std::wstring out;
  bool inComment = false;
  std::size_t pos = 0;
  Paint ids;
  std::unordered_map<std::wstring, std::wstring> cache;
  const auto classOf = [&](const std::wstring* face) -> std::wstring {
    if (!face) return {};
    if (auto it = cache.find(*face); it != cache.end()) return it->second;
    return cache[*face] = classNameOf ? classNameOf(*face) : *face;
  };
  for (;;) {
    std::size_t e = code.find(L'\n', pos);
    const bool more = e != std::wstring_view::npos;
    if (!more) e = code.size();
    const std::wstring_view text = code.substr(pos, e - pos);
    const ClusterMap cm(text);
    inComment = paintLine(cm, inComment, *rules, ids);
    std::size_t i = 0;
    std::wstring name = cm.count ? classOf(ids[0]) : std::wstring();
    while (i < cm.count) {
      std::size_t j = i + 1;
      std::wstring nextName;
      while (j < cm.count && (nextName = classOf(ids[j])) == name) ++j;
      const std::size_t a = cm.off(i), b = j < cm.count ? cm.off(j) : text.size();
      const std::wstring segment = escapeHtml(text.substr(a, b - a));
      if (name.empty())
        out += segment;
      else
        out += L"<span class=\"f-" + name + L"\">" + segment + L"</span>";
      name = std::move(nextName);
      i = j;
    }
    if (!more) break;
    out += L'\n';
    pos = e + 1;
  }
  return out;
}

// ---- 行ごとの覚え

namespace {
constexpr Pos kLongLine = 4096;    // これより長い行は、要る所まで塗る
constexpr Pos kPaintSlack = 4096;  // 見える所より先に塗る書記素の数
}  // namespace

void HighlightCache::reset() {
  entries_.clear();
  valid_ = 0;
  seen_ = 0;
  syntax_.reset();
}

void HighlightCache::sync(const Text& text) {
  if (text.version() == seen_) return;
  bool truncated = false;
  const auto changes = text.changesSince(seen_, truncated);
  if (truncated || text.version() < seen_) {
    entries_.clear();
    valid_ = 0;
  } else {
    for (const Change& c : changes) {
      const std::size_t first = static_cast<std::size_t>(c.firstLine);
      valid_ = std::min(valid_, first);
      if (first >= entries_.size()) continue;
      const std::size_t removed = static_cast<std::size_t>(c.linesRemoved);
      const std::size_t inserted = static_cast<std::size_t>(c.linesInserted);
      if (first + removed > entries_.size()) {
        entries_.resize(first);
        continue;
      }
      const std::size_t keep = std::min(removed, inserted);
      for (std::size_t i = 0; i < keep; ++i) entries_[first + i].dirty = true;
      const auto mid = entries_.begin() + static_cast<std::ptrdiff_t>(first + keep);
      if (removed > keep)
        entries_.erase(mid, mid + static_cast<std::ptrdiff_t>(removed - keep));
      else if (inserted > keep)
        entries_.insert(mid, inserted - keep, Entry{});
    }
  }
  seen_ = text.version();
}

void HighlightCache::lines(HighlightEngine& engine, const Text& text, const std::shared_ptr<const Syntax>& syntax, LineNo first,
                           LineNo count, std::vector<std::vector<ColorSpan>>& out, const std::vector<std::pair<Pos, Pos>>* clip) {
  out.assign(static_cast<std::size_t>(std::max<LineNo>(count, 0)), {});
  if (!syntax) {
    reset();
    return;
  }
  if (syntax != syntax_) {
    reset();
    syntax_ = syntax;
    seen_ = text.version();
  } else {
    sync(text);
  }
  const LineNo end = std::min(first + count, text.lineCount());
  if (end <= 0) return;
  const std::size_t need = static_cast<std::size_t>(end);
  if (entries_.size() < need) entries_.resize(need);
  // 行 l を塗る。upTo が 0 以上でとても長い行なら、その少し先までの頭の部分だけを塗る（頭から塗るので色は同じ。
  // 先読みする規則のために余りを持つ）。次の行の頭の状態は行の全部を塗ったときだけ分かる
  const auto paint = [&](LineNo l, Entry& e, Pos upTo) {
    const std::wstring_view whole = text.lineView(l);
    std::size_t length16 = whole.size();
    const Pos start = text.lineStart(l), length = text.lineEnd(l) - start;
    Pos to = -1;
    if (upTo >= 0 && length > kLongLine && upTo + kPaintSlack < length) {
      to = upTo + kPaintSlack;
      length16 = static_cast<std::size_t>(text.toU16(start + to) - text.toU16(start));
    }
    const LineState exit = engine.line(whole, e.entry, *syntax, e.spans, length16);
    e.painted = true;
    e.paintedTo = to;
    if (to < 0) {
      e.exit = exit;
      e.exitKnown = true;
    }
  };
  LineState state = valid_ > 0 ? entries_[valid_ - 1].exit : 0;
  for (; valid_ < need; ++valid_) {
    const LineNo l = static_cast<LineNo>(valid_);
    Entry& e = entries_[valid_];
    if (e.dirty || e.entry != state) {
      e.entry = state;
      e.spans = {};
      e.painted = false;
      e.exitKnown = false;
      e.dirty = false;
      if (l >= first && text.lineEnd(l) - text.lineStart(l) <= kLongLine) paint(l, e, -1);
    }
    if (!e.exitKnown) {
      // 後ろの行が要らなければ、次の行の頭の状態はまだ求めない（とても長い行は打つたびに行の全部を読むことになる）
      if (valid_ + 1 == need) break;
      e.exit = engine.state(text.lineView(l), e.entry, *syntax);
      e.exitKnown = true;
    }
    state = e.exit;
  }
  for (LineNo l = std::max<LineNo>(first, 0); l < end; ++l) {
    Entry& e = entries_[static_cast<std::size_t>(l)];
    const std::size_t i = static_cast<std::size_t>(l - first);
    const bool clipped = clip && i < clip->size() && (*clip)[i].second >= 0;
    const Pos upTo = clipped ? (*clip)[i].second : -1;
    if (!e.painted || (e.paintedTo >= 0 && (upTo < 0 || upTo + kPaintSlack / 2 > e.paintedTo))) paint(l, e, upTo);
    if (clipped) {
      // 区間は重ならない・昇順
      auto it = std::partition_point(e.spans.begin(), e.spans.end(), [&](const ColorSpan& s) { return s.end <= (*clip)[i].first; });
      for (; it != e.spans.end() && it->start < (*clip)[i].second; ++it) out[i].push_back(*it);
    } else {
      out[i] = e.spans;
    }
  }
}

LineState HighlightCache::entryState(HighlightEngine& engine, const Text& text, const std::shared_ptr<const Syntax>& syntax,
                                     LineNo line) {
  std::vector<std::vector<ColorSpan>> unused;
  const std::vector<std::pair<Pos, Pos>> head{{0, 0}};  // 状態だけが要るので、とても長い行は頭だけ塗る
  lines(engine, text, syntax, line, 1, unused, &head);
  return line >= 0 && static_cast<std::size_t>(line) < entries_.size() ? entries_[static_cast<std::size_t>(line)].entry : 0;
}

// ---- 表

Status SyntaxTable::define(const std::wstring& mode, const Value& spec) {
  if (spec.isNull()) {
    if (table_.erase(mode)) ++generation_;
    return Status::ok();
  }
  std::shared_ptr<const Syntax> s;
  if (Status st = compileSyntax(spec, s); !st.isOk()) return st;
  table_[mode] = std::move(s);
  ++generation_;
  return Status::ok();
}

std::shared_ptr<const Syntax> SyntaxTable::find(const std::wstring& mode) const {
  const auto it = table_.find(mode);
  return it == table_.end() ? nullptr : it->second;
}

SyntaxInfo syntaxInfo(const Syntax& syntax) {
  SyntaxInfo r;
  r.lineComment = syntax.lineComment;
  if (syntax.blockComment) {
    r.blockOpen = syntax.blockComment->first;
    r.blockClose = syntax.blockComment->second;
  }
  r.extraWordChars.assign(syntax.extraWordChars.begin(), syntax.extraWordChars.end());
  r.alignTables = syntax.alignTables;
  r.codeBlock = syntax.codeBlock.has_value();
  return r;
}

}  // namespace nem::text
