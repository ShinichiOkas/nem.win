// 共通仕様の振る舞いの台本（external/nem.mac/docs/spec/conformance/*.json・conformance.md §2）の実行器。窓を出さない。
#pragma once
#include <string>
#include <vector>

namespace nem::app {
// out に PASS／FAIL の行と集計を書く。全部通れば 0。
int conformance(const std::wstring& out, const std::vector<std::wstring>& scripts, const std::wstring& resourceDirectory);
}  // namespace nem::app
