// 検索と置換の口。ICU の uregex を、行の木をそのまま指す UText に当てる（本文を写さない）。
// 守る仕様: features §10〜§12、concepts §3.1。
#include <icu.h>

#include <algorithm>

#include "nem/Text.h"

namespace nem::text {
namespace {

const UChar* u16c(std::wstring_view s) { return reinterpret_cast<const UChar*>(s.data()); }

// ---- UText の提供者（塊 = 行 1 つ。native の位置は本文の UTF-16 の位置）

const Text& textOf(const UText* ut) { return *static_cast<const Text*>(ut->context); }

UText* U_CALLCONV utClone(UText* dest, const UText* src, UBool deep, UErrorCode* status) {
  if (U_FAILURE(*status)) return dest;
  if (deep) {
    *status = U_UNSUPPORTED_ERROR;
    return dest;
  }
  dest = utext_setup(dest, 0, status);
  if (U_FAILURE(*status)) return dest;
  dest->providerProperties = src->providerProperties;
  dest->pFuncs = src->pFuncs;
  dest->context = src->context;
  dest->chunkContents = src->chunkContents;
  dest->chunkNativeStart = src->chunkNativeStart;
  dest->chunkNativeLimit = src->chunkNativeLimit;
  dest->chunkLength = src->chunkLength;
  dest->chunkOffset = src->chunkOffset;
  dest->nativeIndexingLimit = src->nativeIndexingLimit;
  return dest;
}

int64_t U_CALLCONV utLength(UText* ut) { return textOf(ut).sizeU16(); }

UBool U_CALLCONV utAccess(UText* ut, int64_t index, UBool forward) {
  const int64_t length = textOf(ut).sizeU16();
  index = std::clamp<int64_t>(index, 0, length);
  if (length == 0) {
    ut->chunkContents = reinterpret_cast<const UChar*>(L"");
    ut->chunkNativeStart = ut->chunkNativeLimit = 0;
    ut->chunkLength = ut->chunkOffset = ut->nativeIndexingLimit = 0;
    return false;
  }
  int64_t target = forward ? index : index - 1;
  target = std::clamp<int64_t>(target, 0, length - 1);
  if (!(ut->chunkLength > 0 && target >= ut->chunkNativeStart && target < ut->chunkNativeLimit)) {
    const Chunk c = textOf(ut).chunkAt(target);
    ut->chunkContents = reinterpret_cast<const UChar*>(c.data);
    ut->chunkNativeStart = c.start;
    ut->chunkNativeLimit = c.start + static_cast<int64_t>(c.length);
    ut->chunkLength = static_cast<int32_t>(c.length);
    ut->nativeIndexingLimit = ut->chunkLength;
  }
  ut->chunkOffset = static_cast<int32_t>(index - ut->chunkNativeStart);
  return forward ? index < length : index > 0;
}

int32_t U_CALLCONV utExtract(UText* ut, int64_t start, int64_t limit, UChar* dest, int32_t capacity, UErrorCode* status) {
  if (U_FAILURE(*status)) return 0;
  const Text& t = textOf(ut);
  const int64_t length = t.sizeU16();
  start = std::clamp<int64_t>(start, 0, length);
  limit = std::clamp<int64_t>(limit, start, length);
  const int32_t need = static_cast<int32_t>(limit - start);
  int32_t done = 0;
  for (int64_t at = start; at < limit && done < capacity;) {
    const Chunk c = t.chunkAt(at);
    const int64_t off = at - c.start;
    const int64_t n = std::min<int64_t>({static_cast<int64_t>(c.length) - off, limit - at, capacity - done});
    if (n <= 0) break;
    std::copy_n(reinterpret_cast<const UChar*>(c.data) + off, n, dest + done);
    done += static_cast<int32_t>(n);
    at += n;
  }
  if (need < capacity)
    dest[need] = 0;
  else if (need == capacity)
    *status = U_STRING_NOT_TERMINATED_WARNING;
  else
    *status = U_BUFFER_OVERFLOW_ERROR;
  utAccess(ut, limit, true);
  return need;
}

int64_t U_CALLCONV utMapOffsetToNative(const UText* ut) { return ut->chunkNativeStart + ut->chunkOffset; }
int32_t U_CALLCONV utMapNativeToUTF16(const UText* ut, int64_t index) { return static_cast<int32_t>(index - ut->chunkNativeStart); }
void U_CALLCONV utCloseText(UText*) {}

const UTextFuncs kTextFuncs = {static_cast<int32_t>(sizeof(UTextFuncs)), 0, 0, 0, utClone, utLength, utAccess, utExtract,
                               nullptr, nullptr, utMapOffsetToNative, utMapNativeToUTF16, utCloseText, nullptr, nullptr, nullptr};

struct RegexHandle {
  URegularExpression* re = nullptr;
  UText ut = UTEXT_INITIALIZER;
  bool utOpen = false;
  ~RegexHandle() {
    if (re) uregex_close(re);
    if (utOpen) utext_close(&ut);
  }
};

Status openRegex(RegexHandle& h, const SearchSpec& spec) {
  if (spec.pattern.empty()) return Status::error(L"検索する文字列が空です");
  std::uint32_t flags = UREGEX_MULTILINE;
  if (spec.caseFold) flags |= UREGEX_CASE_INSENSITIVE;
  if (!spec.regex) flags |= UREGEX_LITERAL;
  UErrorCode st = U_ZERO_ERROR;
  UParseError pe{};
  h.re = uregex_open(u16c(spec.pattern), static_cast<int32_t>(spec.pattern.size()), flags, &pe, &st);
  if (U_FAILURE(st) || !h.re) return Status::error(L"正規表現が読めません: " + spec.pattern);
  return Status::ok();
}

Status attach(RegexHandle& h, const Text& t) {
  UErrorCode st = U_ZERO_ERROR;
  utext_setup(&h.ut, 0, &st);
  if (U_FAILURE(st)) return Status::error(L"検索を始められません");
  h.utOpen = true;
  h.ut.pFuncs = &kTextFuncs;
  h.ut.context = &t;
  uregex_setUText(h.re, &h.ut, &st);
  // 戻り読みが爆発する式（(a+)+b など）で中核が固まると、未保存を保存できなくなるので打ち切る（単位は ICU の step）。
  // 上限は 1 回の走査の全体に積もるので、普通の式が大きい本文で切れないように長さに比べて広げる
  uregex_setTimeLimit(h.re, static_cast<int32_t>(std::min<std::int64_t>(5000 + static_cast<std::int64_t>(t.sizeU16()) / 100, 2000000)), &st);
  uregex_useTransparentBounds(h.re, true, &st);  // 後読み・\b は範囲の外も見る
  uregex_useAnchoringBounds(h.re, false, &st);   // ^・$ は行の頭・末尾だけ（範囲の端ではない）
  if (U_FAILURE(st)) return Status::error(L"検索を始められません");
  return Status::ok();
}

bool isBoundary(const Text& t, U16 u) { return t.toU16(t.fromU16(u, Snap::Previous)) == u; }

// u より後ろにある最初の書記素の境目（UTF-16 の位置。u が書記素の途中でも境目でも、その次の境目を返す）。本文の末尾を越えたら u + 1
U16 nextBoundary(const Text& t, U16 u) {
  if (u >= t.sizeU16()) return u + 1;
  const Pos g = t.fromU16(u, Snap::Previous);
  return t.toU16(g + 1);
}

Match readMatch(const Text& t, URegularExpression* re, int64_t s, int64_t e) {
  Match m;
  m.start = t.fromU16(s, Snap::Next);
  m.end = t.fromU16(e, Snap::Next);
  UErrorCode st = U_ZERO_ERROR;
  const int32_t n = uregex_groupCount(re, &st);
  m.groups.emplace_back(m.start, m.end);
  for (int32_t g = 1; g <= n; ++g) {
    UErrorCode gs = U_ZERO_ERROR;
    const int64_t a = uregex_start64(re, g, &gs);
    const int64_t b = uregex_end64(re, g, &gs);
    if (U_FAILURE(gs) || a < 0)
      m.groups.emplace_back(-1, -1);
    else
      m.groups.emplace_back(t.fromU16(a, Snap::Next), t.fromU16(b, Snap::Next));
  }
  return m;
}

// 領域 [regionStart, regionEnd] の中を前へ走査し、一致ごとに f(開始, 終わり)。f が false なら止める。
// 文字列の検索（正規表現でないもの）は、両端が書記素の境目の一致だけを数える。
// startsAtBoundary: 頭が書記素の境目の一致だけを数える（後ろ向きの正規表現。字の途中〈サロゲートの後半・結合文字〉から始まる一致は、字の頭へ寄せると
// ポイントの位置の空の一致に化けるので採らない）。1 字先は書記素の境目で数える（サロゲートの途中を探し始めにしない）
template <class F>
Status scan(const Text& t, RegexHandle& h, bool regex, U16 regionStart, U16 regionEnd, bool overlapping, F&& f, bool startsAtBoundary = false) {
  UErrorCode st = U_ZERO_ERROR;
  uregex_setRegion64(h.re, regionStart, regionEnd, &st);
  while (U_SUCCESS(st) && uregex_findNext(h.re, &st) && U_SUCCESS(st)) {
    const int64_t s = uregex_start64(h.re, 0, &st);
    const int64_t e = uregex_end64(h.re, 0, &st);
    if (U_FAILURE(st)) break;
    const bool aligned = (regex ? !startsAtBoundary || isBoundary(t, s) : (isBoundary(t, s) && isBoundary(t, e)));
    if (aligned && !f(s, e)) return Status::ok();
    if (overlapping || (!regex && !aligned)) {  // 1 字先から探し直す
      const int64_t next = (startsAtBoundary || !regex) ? nextBoundary(t, static_cast<U16>(s)) : s + 1;
      if (next > regionEnd) break;
      uregex_setRegionAndStart(h.re, regionStart, regionEnd, next, &st);
    }
  }
  if (U_FAILURE(st))
    return Status::error(L"検索に失敗しました: " +
                         std::wstring(st == U_REGEX_STACK_OVERFLOW ? L"stack overflow" : st == U_REGEX_TIME_OUT ? L"時間がかかりすぎます" : L"ICU"));
  return Status::ok();
}

bool isUpperCp(UChar32 c) { return u_isUUppercase(c) != 0; }

bool isHexCp(wchar_t c) { return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F'); }

}  // namespace

bool patternHasUppercase(std::wstring_view p, bool regex) {
  const std::size_t n = p.size();
  // i の位置の符号点を読んで進める
  auto next = [&](std::size_t& i) {
    UChar32 c = p[i++];
    if (c >= 0xD800 && c < 0xDC00 && i < n && p[i] >= 0xDC00 && p[i] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (p[i++] - 0xDC00);
    return c;
  };
  bool quoted = false;
  std::size_t i = 0;
  while (i < n) {
    if (!regex) {
      if (isUpperCp(next(i))) return true;
      continue;
    }
    if (quoted) {
      if (p[i] == L'\\' && i + 1 < n && p[i + 1] == L'E') {
        quoted = false;
        i += 2;
        continue;
      }
      if (isUpperCp(next(i))) return true;
      continue;
    }
    if (!(p[i] == L'\\' && i + 1 < n)) {
      if (isUpperCp(next(i))) return true;
      continue;
    }
    const wchar_t e = p[i + 1];
    i += 2;
    auto skipHex = [&](int count) {
      for (int k = 0; k < count && i < n && isHexCp(p[i]); ++k) ++i;
    };
    switch (e) {
      case L'Q': quoted = true; break;
      case L'p':
      case L'P':
      case L'N':
      case L'x':
        if (i < n && p[i] == L'{') {
          while (i < n && p[i] != L'}') ++i;
          if (i < n) ++i;
        } else if (e == L'x') {
          skipHex(2);
        } else if ((e == L'p' || e == L'P') && i < n) {
          ++i;
        }
        break;
      case L'u': skipHex(4); break;
      case L'U': skipHex(8); break;
      case L'c':
        if (i < n) ++i;
        break;
      default: break;
    }
  }
  return false;
}

Result<std::optional<Match>> search(const Text& t, const SearchSpec& spec, Pos from, Pos limit) {
  RegexHandle h;
  if (Status s = openRegex(h, spec); !s.isOk()) return {s, std::nullopt};
  if (Status s = attach(h, t); !s.isOk()) return {s, std::nullopt};
  from = t.clamp(from);
  limit = t.clamp(limit);
  std::optional<Match> found;

  if (!spec.backward) {
    if (limit < from) return {Status::ok(), std::nullopt};
    Status s = scan(t, h, spec.regex, t.toU16(from), t.toU16(limit), false, [&](int64_t a, int64_t b) {
      found = readMatch(t, h.re, a, b);
      return false;
    });
    return {s, std::move(found)};
  }

  // 後ろ向き（from がポイント、limit は下の端）。文字列も正規表現も「終わりが from 以下」の一致のうち、頭が最も後ろのもの
  // （Emacs の re-search-backward〈search.c の search_buffer_re: re_search_2 の stop にポイントを渡す〉）。
  // 正規表現は、領域の終わりを from にして（ポイントをまたぐ・越える一致を採らない）、頭を 1 つずつ進めながら全部の一致を調べ、最後のものを採る。
  // 後読み・\b・$ は領域の外も見る（transparent bounds）ので、ポイントの先の字も照合の手掛かりになる（Emacs の PREFETCH_NOLIMIT と同じ）。
  // ポイントの行から始め、見つからなければ調べる範囲を倍に広げて前へ戻る。
  if (limit > from) return {Status::ok(), std::nullopt};
  const U16 lowU = t.toU16(limit);
  const U16 fromU = t.toU16(from);
  const LineNo fromLine = t.lineOf(from);
  U16 upper = fromU;  // 文字列: 頭がこれより前の一致を探す
  U16 scanned = fromU + 1;  // 正規表現: 頭がこれ以上の所は調べ済み
  if (spec.regex) {
    // ポイントの近くに一致が詰まっていれば（`a` を `aaaa…` の末尾から探すなど）、頭を 1 つずつ戻して照合を直接試すほうが、全部の一致を数えるより速い。
    // 後ろへ戻る順に試すので、最初に当たったものが頭の最も後ろの一致（Emacs の re_search_2 と同じ）
    constexpr U16 kProbe = 48;
    // 頭にするのは書記素の境目だけ（UTF-16 の単位で戻すと、サロゲートペアの後半・結合文字から始まる照合が、字の頭へ寄せられてポイントの位置になる。#102）
    for (Pos p = from, n = 0; n < kProbe && p >= limit; ++n, --p) {
      const U16 s = t.toU16(p);
      UErrorCode st = U_ZERO_ERROR;
      uregex_setRegion64(h.re, s, fromU, &st);
      const UBool hit = U_SUCCESS(st) && uregex_lookingAt64(h.re, -1, &st);
      if (U_FAILURE(st))
        return {Status::error(L"検索に失敗しました: " + std::wstring(st == U_REGEX_STACK_OVERFLOW ? L"stack overflow" : st == U_REGEX_TIME_OUT ? L"時間がかかりすぎます" : L"ICU")),
                std::nullopt};
      if (hit) return {Status::ok(), readMatch(t, h.re, uregex_start64(h.re, 0, &st), uregex_end64(h.re, 0, &st))};
      if (p == 0) break;
    }
  }
  for (LineNo back = 0;; back = back * 2 + 1) {
    const LineNo line = std::max<LineNo>(0, fromLine - back);
    const U16 start = std::max(lowU, t.toU16(t.lineStart(line)));
    if (spec.regex) {
      if (start < scanned || start == lowU) {
        Status s = scan(t, h, true, start, fromU, true, [&](int64_t a, int64_t b) {
          found = readMatch(t, h.re, a, b);
          return true;  // 頭の小さい順に全部。最後のものが採る一致
        }, true);
        if (!s.isOk() || found) return {s, std::move(found)};
        if (start == lowU) return {Status::ok(), std::nullopt};
        scanned = start;
      }
      continue;
    }
    if (start < upper || start == lowU) {
      Status s = scan(t, h, false, start, fromU, true, [&](int64_t a, int64_t b) {
        if (a >= upper) return false;
        found = readMatch(t, h.re, a, b);
        return true;
      });
      if (!s.isOk() || found) return {s, std::move(found)};
      if (start == lowU) return {Status::ok(), std::nullopt};
      upper = start;
    }
  }
}

Result<std::vector<Match>> searchAll(const Text& t, const SearchSpec& spec, Pos from, Pos limit) {
  RegexHandle h;
  std::vector<Match> out;
  if (Status s = openRegex(h, spec); !s.isOk()) return {s, std::move(out)};
  if (Status s = attach(h, t); !s.isOk()) return {s, std::move(out)};
  from = t.clamp(from);
  limit = t.clamp(limit);
  if (limit < from) return {Status::ok(), std::move(out)};
  Status s = scan(t, h, spec.regex, t.toU16(from), t.toU16(limit), false, [&](int64_t a, int64_t b) {
    out.push_back(readMatch(t, h.re, a, b));
    return true;
  });
  return {s, std::move(out)};
}

std::wstring expandReplacement(const Text& t, const SearchSpec& spec, const Match& match, std::wstring_view tmpl) {
  const int groups = static_cast<int>(match.groups.size()) - 1;
  auto group = [&](int n) -> std::wstring {
    if (n < 0 || n > groups || match.groups[static_cast<std::size_t>(n)].first < 0) return {};
    return t.substring(match.groups[static_cast<std::size_t>(n)].first, match.groups[static_cast<std::size_t>(n)].second);
  };
  auto digit = [&](std::size_t i) { return i < tmpl.size() && tmpl[i] >= L'0' && tmpl[i] <= L'9'; };
  std::wstring out;
  std::size_t i = 0;
  while (i < tmpl.size()) {
    const wchar_t c = tmpl[i];
    if (c == L'\\') {
      if (i + 1 < tmpl.size()) {
        out += tmpl[i + 1];
        i += 2;
      } else {
        out += c;
        ++i;
      }
      continue;
    }
    if (c == L'$') {
      if (digit(i + 1)) {
        int n = tmpl[i + 1] - L'0';
        i += 2;
        while (digit(i) && n * 10 + (tmpl[i] - L'0') <= groups) n = n * 10 + (tmpl[i++] - L'0');
        out += group(n);
        continue;
      }
      if (i + 1 < tmpl.size() && tmpl[i + 1] == L'{') {
        const std::size_t close = tmpl.find(L'}', i + 2);
        if (close != std::wstring_view::npos) {
          const std::wstring_view name = tmpl.substr(i + 2, close - (i + 2));
          RegexHandle h;
          if (openRegex(h, spec).isOk()) {
            UErrorCode st = U_ZERO_ERROR;
            const int32_t n = uregex_groupNumberFromName(h.re, u16c(name), static_cast<int32_t>(name.size()), &st);
            if (U_SUCCESS(st)) out += group(n);
          }
          i = close + 1;
          continue;
        }
      }
    }
    out += c;
    ++i;
  }
  return out;
}

}  // namespace nem::text
