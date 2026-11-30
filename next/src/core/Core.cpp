// 中核のアクター。段 3 の役の持ち場。いまは骨組みだけ。
#include "Core.h"

namespace nem::core {

struct Core::Impl {
  input::Inbox inbox;
};

Core::Core(view::SnapshotSink&, js::JsHost&, const js::Clock&) : impl_(std::make_unique<Impl>()) {}
Core::~Core() = default;
input::Inbox& Core::inbox() { return impl_->inbox; }
Status Core::start() { return Status::unimplemented(L"Core::start"); }
void Core::join() {}
Result<Value> Core::callCommand(std::wstring_view name, const Value&) { return Result<Value>::unimplemented(name); }

}  // namespace nem::core
