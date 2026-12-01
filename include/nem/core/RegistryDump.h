// 登録簿（nem-registry/1）の組み立て。中核のスレッドで呼ぶ。
#pragma once
#include "nem/Base.h"

namespace nem::core {
class Editor;
Value fullRegistry(Editor& ed);
}  // namespace nem::core
