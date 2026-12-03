// char-fold（Emacs の lisp/char-fold.el の char-fold--make-table と char-fold-to-regexp。S-37 の外の決定: isearch の文字の折り畳みの完全版）。
// 表は Unicode の分解（ICU の生の分解〈1 段〉。Emacs の `decomposition` 文字プロパティと同じ）から、Emacs と同じ手順で作る:
//   ⑴ 書式タグの無い分解は、その字が分解の列にも一致する  ⑵ 分解の列がその字に一致する（1 字なら表、複数字なら multi の表）
//   ⑶ 分解の最初の字がさらに分解されるなら、その字からも元の字へ  ⑷ 結合記号を除いた列（a に対する ä）もその字に一致する
//   ⑸ 既定の追加（引用符・ß ほか）。除外（и に й）。char-fold-symmetric は nil（既定）
// 照合は ICU の正規表現へ。regexp-opt の代わりに、長い列を先にした選択（先頭一致の ICU でも最長で当たる）にする。
#include <icu.h>

#include <algorithm>
#include <cwchar>
#include <initializer_list>
#include <map>
#include <mutex>
#include <unordered_map>

#include "CharFold.h"

namespace nem::core {
namespace {

using U32 = std::u32string;

std::wstring toW(const U32& s) {
  std::wstring w;
  for (char32_t c : s) {
    if (c >= 0x10000) {
      const char32_t v = c - 0x10000;
      w += static_cast<wchar_t>(0xD800 + (v >> 10));
      w += static_cast<wchar_t>(0xDC00 + (v & 0x3FF));
    } else {
      w += static_cast<wchar_t>(c);
    }
  }
  return w;
}

U32 toU32(const std::wstring& w) {
  U32 s;
  for (std::size_t i = 0; i < w.size(); ++i) {
    const wchar_t c = w[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) {
      s += static_cast<char32_t>(0x10000 + ((c - 0xD800) << 10) + (w[i + 1] - 0xDC00));
      ++i;
    } else {
      s += static_cast<char32_t>(c);
    }
  }
  return s;
}

// ICU の正規表現で字面の文字にする（regexp-quote）
std::wstring quote(const U32& s) {
  std::wstring r;
  for (char32_t c : s) {
    if (c < 128) {
      if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) r += static_cast<wchar_t>(c);
      else if (c > 32 && c < 127) {
        r += L'\\';
        r += static_cast<wchar_t>(c);
      } else {
        wchar_t buf[16];
        swprintf(buf, 16, L"\\x{%X}", static_cast<unsigned>(c));
        r += buf;
      }
    } else {
      r += toW(U32(1, c));
    }
  }
  return r;
}

struct Table {
  std::unordered_map<char32_t, std::vector<U32>> equiv;                        // 字 → それに一致する列（字そのものは含めない）
  std::unordered_map<char32_t, std::vector<std::pair<U32, U32>>> multi;        // 字 → (続きの列, 一致する 1 字)
  std::unordered_map<char32_t, std::wstring> regexCache;                        // 字 → 正規表現（キャッシュ）
  std::mutex mu;
};

// Unicode の生の分解（1 段）。UnicodeData.txt の分解の欄と同じ。tagged は <互換> などの書式タグつき。無ければ空
U32 rawDecomposition(char32_t c, bool& tagged) {
  tagged = false;
  if (c >= 0xAC00 && c <= 0xD7A3) return {};  // ハングルの音節は表に無い（式で決まる）
  if (c >= 0xD800 && c <= 0xDFFF) return {};
  static const UNormalizer2* nfc = [] {
    UErrorCode st = U_ZERO_ERROR;
    const UNormalizer2* n = unorm2_getNFCInstance(&st);
    return U_SUCCESS(st) ? n : nullptr;
  }();
  static const UNormalizer2* nfkc = [] {
    UErrorCode st = U_ZERO_ERROR;
    const UNormalizer2* n = unorm2_getNFKCInstance(&st);
    return U_SUCCESS(st) ? n : nullptr;
  }();
  const int32_t type = u_getIntPropertyValue(static_cast<UChar32>(c), UCHAR_DECOMPOSITION_TYPE);
  if (type == U_DT_NONE) return {};
  const UNormalizer2* norm = type == U_DT_CANONICAL ? nfc : nfkc;  // 1 段の分解の表（UnicodeData.txt の分解の欄）
  if (!norm) return {};
  UChar buf[64];
  UErrorCode st = U_ZERO_ERROR;
  const int32_t n = unorm2_getRawDecomposition(norm, static_cast<UChar32>(c), buf, 64, &st);
  if (U_FAILURE(st) || n <= 0) return {};
  U32 out;
  for (int32_t i = 0; i < n;) {
    UChar32 cp;
    U16_NEXT(buf, i, n, cp);
    out += static_cast<char32_t>(cp);
  }
  if (out.size() == 1 && out[0] == c) return {};
  tagged = type != U_DT_CANONICAL;
  return out;
}

void build(Table& t) {
  auto make = [&t](const U32& d, char32_t ch) {
    if (d.size() > 1) t.multi[d[0]].push_back({d.substr(1), U32(1, ch)});
    else t.equiv[d[0]].push_back(U32(1, ch));
  };
  for (char32_t c = 0xA0; c <= 0x10FFFF; ++c) {
    bool tagged = false;
    const U32 decomp = rawDecomposition(c, tagged);
    if (decomp.empty()) continue;
    if (!tagged) t.equiv[c].push_back(decomp);  // ä は a＋¨ に一致する。¹ は 1 に一致させない（書式タグつきは逆向きだけ）
    make(decomp, c);
    // 分解の最初の字がさらに分解されるなら、その字からも元の字へ
    U32 dec = decomp;
    for (int guard = 0; !dec.empty() && guard < 8; ++guard) {
      bool t2 = false;
      const U32 nd = rawDecomposition(dec[0], t2);
      if (nd.empty()) break;
      if (dec[0] != nd[0]) make(U32(1, nd[0]), c);
      dec = nd;
    }
    // 結合記号を除いた列（a に対する ä）。Emacs の push は並びを逆にする
    U32 simpler;
    bool foundOne = false;
    for (char32_t d : decomp) {
      if (u_getCombiningClass(static_cast<UChar32>(d)) > 0) foundOne = true;
      else simpler.insert(simpler.begin(), d);
    }
    if (!simpler.empty() && foundOne) {
      make(simpler, c);
      if (simpler.size() == 1) t.equiv[simpler[0]].push_back(decomp);
    }
  }
  // 既定の追加（char-fold--default-include）
  auto include = [&t](char32_t idx, std::initializer_list<const char32_t*> chars) {
    auto& v = t.equiv[idx];
    for (const char32_t* s : chars) v.insert(v.begin(), U32(s));
  };
  include(U'"', {U"＂", U"“", U"”", U"”", U"„", U"⹂", U"〞", U"‟", U"‟", U"❞", U"❝",
                 U"❠", U"“", U"„", U"〝", U"〟", U"\U0001F677", U"\U0001F676", U"\U0001F678", U"«", U"»"});
  include(U'\'', {U"❟", U"❛", U"❜", U"‘", U"’", U"‚", U"‛", U"‚", U"\U000E0022", U"❮", U"❯",
                  U"‹", U"›"});
  include(U'`', {U"❛", U"‘", U"‛", U"\U000E0022", U"❮", U"‹"});
  include(U'ß', {U"ss"});
  include(U'ι', {U"ΐ"});
  include(U'υ', {U"ΰ"});
  // 除外（char-fold--default-exclude）: и は й に一致させない
  if (auto it = t.equiv.find(U'и'); it != t.equiv.end())
    it->second.erase(std::remove(it->second.begin(), it->second.end(), U32(U"й")), it->second.end());
}

Table& table() {
  static Table* t = [] {
    auto* x = new Table();
    build(*x);
    return x;
  }();
  return *t;
}

// 字 c が一致する物の正規表現（Emacs の (aref char-fold-table c)。無ければ nullptr）
const std::wstring* entry(char32_t c) {
  Table& t = table();
  std::lock_guard<std::mutex> lock(t.mu);
  if (auto it = t.regexCache.find(c); it != t.regexCache.end()) return &it->second;
  auto it = t.equiv.find(c);
  if (it == t.equiv.end()) return nullptr;
  std::vector<U32> all = it->second;
  all.push_back(U32(1, c));
  std::sort(all.begin(), all.end());
  all.erase(std::unique(all.begin(), all.end()), all.end());
  std::stable_sort(all.begin(), all.end(), [](const U32& a, const U32& b) { return a.size() > b.size(); });  // 長い列を先に
  std::wstring re = L"(?:";
  std::wstring cls;
  bool first = true;
  for (const U32& s : all) {
    if (s.size() == 1) {
      wchar_t buf[24];
      swprintf(buf, 24, L"\\x{%X}", static_cast<unsigned>(s[0]));
      cls += buf;
      continue;
    }
    if (!first) re += L'|';
    re += quote(s);
    first = false;
  }
  if (!cls.empty()) {
    if (!first) re += L'|';
    re += L"[" + cls + L"]";
  }
  re += L")";
  return &(t.regexCache[c] = re);
}

const std::vector<std::pair<U32, U32>>* multiOf(char32_t c) {
  Table& t = table();
  auto it = t.multi.find(c);
  return it == t.multi.end() ? nullptr : &it->second;
}

// 空白 n 個に一致する正規表現（char-fold--make-space-string）
std::wstring spaceString(std::size_t n) {
  const std::wstring* sp = entry(U' ');
  std::wstring r = L"(?:" + std::wstring(n, L' ') + L"|";
  for (std::size_t i = 0; i < n; ++i) r += sp ? *sp : std::wstring(L" ");
  return r + L")";
}

// char-fold-to-regexp（lax: 最後の字が合字の一部にも一致する。from: 文字列の開始位置。laxSpace: 空白の連なりを [ \t]+ にする〔isearch の lax whitespace〕）
std::wstring fold(const U32& s, bool lax, std::size_t from, bool laxSpace) {
  std::size_t spaces = 0;
  const std::size_t end = s.size();
  std::wstring out;
  auto flushSpaces = [&] {
    if (spaces == 0) return;
    out += laxSpace ? std::wstring(L"[ \\t]+") : spaceString(spaces);
    spaces = 0;
  };
  for (std::size_t i = from; i < end; ++i) {
    const char32_t c = s[i];
    if (c == U' ') {
      ++spaces;
      continue;
    }
    flushSpaces();
    const std::wstring* e = entry(c);
    const std::wstring regexp = e ? *e : quote(U32(1, c));
    const auto* alist = end > 50 ? nullptr : multiOf(c);
    if (lax && alist && i + 1 == end) {
      std::wstring r = L"(?:" + regexp;
      for (const auto& entryPair : *alist) r += L"|" + quote(entryPair.second);
      out += r + L")";
      continue;
    }
    std::vector<std::pair<std::size_t, U32>> matched;  // (続きの長さ, 一致する字)
    std::size_t maxLength = 0;
    if (alist) {
      for (const auto& [suffix, other] : *alist) {
        if (i + 1 + suffix.size() <= end && s.compare(i + 1, suffix.size(), suffix) == 0) {
          matched.push_back({suffix.size(), other});
          maxLength = std::max(maxLength, suffix.size());
        }
      }
    }
    if (matched.empty()) {
      out += regexp;
      continue;
    }
    const U32 subs = s.substr(i + 1, maxLength);
    // Emacs: `((0 . ,regexp) . ,matched-entries)`。先頭の選択肢（字そのもの）にも、続きの折り畳みを付ける（長さ 0 から）
    std::wstring r = L"(?:" + regexp + fold(subs, false, 0, laxSpace);
    for (const auto& [len, other] : matched) r += L"|" + quote(other) + fold(subs, false, len, laxSpace);
    out += r + L")";
    i += maxLength;
  }
  flushSpaces();
  return out;
}

}  // namespace

std::wstring charFoldToRegexp(const std::wstring& string, bool lax, bool laxSpace) { return fold(toU32(string), lax, 0, laxSpace); }

}  // namespace nem::core
