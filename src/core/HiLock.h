// hi-lock（highlight-regexp・highlight-lines-matching-regexp・unhighlight-regexp）の状態と、行の色付けへの差し込み。
// 状態はバッファごと（Buffer::data の "hi-lock"）。描画（View.cpp）が見える行の区間へ顔を足す。
#pragma once

#include <string>
#include <vector>

#include "nem/core/Editor.h"

namespace nem::core {

struct HiLockRule {
  std::wstring regexp;
  std::wstring face;
  bool lines = false;  // 合う行を丸ごと強調する（highlight-lines-matching-regexp）
};
struct HiLockData {
  std::vector<HiLockRule> rules;
};

// 窓に見える行 [top, top+count) の spans に、b の hi-lock の規則の区間を足す
void addHiLockSpans(Editor& ed, Buffer& b, LineNo top, LineNo count, std::vector<std::vector<HighlightSpan>>& spans);

}  // namespace nem::core
