// JsPort（中核の側）。段 5 の役の持ち場（線の符号と包みの JS も同じ役）。いまは骨組みだけ。
#include "nem/JsPort.h"

#include "nem/Input.h"

namespace nem::js {

struct JsPort::Impl {};

JsPort::JsPort(JsHost&, input::Inbox&, NemApi&, const Clock&) : impl_(std::make_unique<Impl>()) {}
JsPort::~JsPort() = default;

EntryOutcome JsPort::enter(const EntryCall&) {
  EntryOutcome o;
  o.kind = EntryOutcome::Kind::Error;
  o.error = L"未実装: JsPort::enter";
  return o;
}
void JsPort::handleOutside(const input::JsInbound&) {}
std::uint64_t JsPort::setTimeout(FnRef, std::int64_t) { return 0; }
void JsPort::clearTimeout(std::uint64_t) {}
void JsPort::clearAllTimers() {}
std::optional<std::chrono::steady_clock::time_point> JsPort::nextDeadline() const { return std::nullopt; }
void JsPort::runDueTimers() {}

}  // namespace nem::js
