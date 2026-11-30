// UI が使う純粋な規則（色の解決・1 打の振り分け）。持ち主は役 B（Shell）。Win32 に依らない（単体で試せる）。いまは骨組みだけ。
#include "nem/Input.h"
#include "nem/Snapshot.h"

namespace nem::view {

std::optional<std::uint32_t> resolveColor(const Color&, bool, bool) { return std::nullopt; }  // 未実装

}  // namespace nem::view

namespace nem::input {

// 未実装（B7 の結果で変わりうる）: いまは全部 IME へ。
Route routeRawKey(const RawKey&, const ImeView&, Seq, bool) { return Route::ToIme; }

}  // namespace nem::input
