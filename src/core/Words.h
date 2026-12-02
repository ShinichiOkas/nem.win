// 語の文字の判定（forward-word・isearch の C-w が共有する。concepts §3.4）。
#pragma once
#include <string>

#include "nem/core/Editor.h"

namespace nem::core {
// 書記素 1 つが語の文字か（Unicode の文字・数字・_）
bool wordChar(const std::wstring& g);
// Emacs の語の構文（w）: 文字と数字だけ（_ を含めない）。isearch の C-w が使う
bool wordSyntaxChar(const std::wstring& g);
// forward-word・backward-word の 1 語分（語でない字を飛ばして、語の字を飛ばす）。マウスの 2 回押しの語の選択も同じ定義を使う（ad1-commands §8.1）
Pos wordForward(const Buffer& b, Pos p);
Pos wordBackward(const Buffer& b, Pos p);
}  // namespace nem::core
