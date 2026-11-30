// 境目の型に付く小さい実装（中核と UI の両方が使う）。いまは骨組みだけ。
#include "nem/Input.h"
#include "nem/Snapshot.h"

namespace nem::view {

std::optional<std::uint32_t> resolveColor(const Color&, bool, bool) { return std::nullopt; }  // 未実装（Shell の役）

}  // namespace nem::view

namespace nem::input {

struct Inbox::Impl {};

Inbox::Inbox() : impl_(std::make_unique<Impl>()) {}
Inbox::~Inbox() = default;
void Inbox::push(Event) {}  // 未実装（中核の役）
std::optional<Event> Inbox::take(std::optional<std::chrono::steady_clock::time_point>) { return std::nullopt; }
std::optional<JsInbound> Inbox::takeJs(std::optional<std::chrono::steady_clock::time_point>) { return std::nullopt; }

// 未実装（Shell の役。B7 の結果で変わりうる）: いまは全部 IME へ。
Route routeRawKey(const RawKey&, const ImeView&, Seq, bool) { return Route::ToIme; }

}  // namespace nem::input
