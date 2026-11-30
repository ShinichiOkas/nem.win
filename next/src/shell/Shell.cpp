// UI。段 3（窓・写しを描く・キー名）の役の持ち場。いまは骨組みだけ。
#include "Shell.h"

namespace nem::shell {

struct Shell::Impl {};

Shell::Shell(input::Inbox&) : impl_(std::make_unique<Impl>()) {}
Shell::~Shell() = default;
Status Shell::start() { return Status::unimplemented(L"Shell::start"); }
void Shell::publish(view::SnapshotPtr) {}
int Shell::runMessageLoop() { return 0; }

}  // namespace nem::shell
