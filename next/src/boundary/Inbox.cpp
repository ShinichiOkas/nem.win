// Inbox（入力の列）。持ち主は役 A（中核）。Shell・JsHost・働き手も push で使う。いまは骨組みだけ。
#include "nem/Input.h"

namespace nem::input {

struct Inbox::Impl {};

Inbox::Inbox() : impl_(std::make_unique<Impl>()) {}
Inbox::~Inbox() = default;
void Inbox::push(Event) {}  // 未実装
std::optional<Event> Inbox::take(std::optional<std::chrono::steady_clock::time_point>) { return std::nullopt; }
std::optional<JsInbound> Inbox::takeJs(std::optional<std::chrono::steady_clock::time_point>) { return std::nullopt; }

}  // namespace nem::input
