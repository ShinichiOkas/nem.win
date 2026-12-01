// 1 行（または任意の文字列）の書記素の境界。OS の icu.dll（ubrk）で切る。ASCII・かな・漢字だけなら ICU を呼ばない。
#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

namespace nem::text::detail {

// 1 UTF-16 の単位 = 1 書記素と分かる文字列か（控えめに判定する。外れたら ICU に回す）。
bool isSimple(std::wstring_view s);
// 書記素の境界（UTF-16 の位置。先頭 0 と末尾 s.size() を含む。要素数 = 書記素の数 + 1）。
void boundaries(std::wstring_view s, std::vector<std::uint32_t>& out);

}  // namespace nem::text::detail
