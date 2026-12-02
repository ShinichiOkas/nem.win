// 語の文字の判定（forward-word・isearch の C-w が共有する。concepts §3.4）。
#pragma once
#include <string>

namespace nem::core {
// 書記素 1 つが語の文字か（Unicode の文字・数字・_）
bool wordChar(const std::wstring& g);
}  // namespace nem::core
