#include "Graphemes.h"

#include <icu.h>

#include "nem/Text.h"

namespace nem::text {
namespace detail {

bool isSimple(std::wstring_view s) {
  for (wchar_t c : s) {
    if (c < 0x300) {
      if (c == L'\r') return false;
      continue;
    }
    // かな（結合する濁点 U+3099/309A と U+302A〜302F は除く）・CJK 統合漢字・全角の英数と半角カナ（FF9E/FF9F は除く）
    if (c >= 0x3000 && c <= 0x3029) continue;
    if (c >= 0x3030 && c <= 0x3098) continue;
    if (c >= 0x309B && c <= 0x30FF) continue;
    if (c >= 0x4E00 && c <= 0x9FFF) continue;
    if (c >= 0xFF00 && c <= 0xFF9D) continue;
    return false;
  }
  return true;
}

namespace {
struct Breaker {
  UBreakIterator* it = nullptr;
  Breaker() {
    UErrorCode st = U_ZERO_ERROR;
    it = ubrk_open(UBRK_CHARACTER, "", nullptr, 0, &st);
    if (U_FAILURE(st)) it = nullptr;
  }
  ~Breaker() {
    if (it) ubrk_close(it);
  }
};
}  // namespace

void boundaries(std::wstring_view s, std::vector<std::uint32_t>& out) {
  out.clear();
  out.push_back(0);
  if (s.empty()) return;
  if (!isSimple(s)) {
    thread_local Breaker breaker;
    if (breaker.it) {
      UErrorCode st = U_ZERO_ERROR;
      ubrk_setText(breaker.it, reinterpret_cast<const UChar*>(s.data()), static_cast<int32_t>(s.size()), &st);
      if (U_SUCCESS(st)) {
        ubrk_first(breaker.it);
        for (int32_t b = ubrk_next(breaker.it); b != UBRK_DONE; b = ubrk_next(breaker.it)) out.push_back(static_cast<std::uint32_t>(b));
        return;
      }
    }
  }
  for (std::size_t i = 1; i <= s.size(); ++i) out.push_back(static_cast<std::uint32_t>(i));
}

}  // namespace detail

Pos graphemeCount(std::wstring_view s) {
  if (detail::isSimple(s)) return static_cast<Pos>(s.size());
  std::vector<std::uint32_t> b;
  detail::boundaries(s, b);
  return static_cast<Pos>(b.size()) - 1;
}

}  // namespace nem::text
