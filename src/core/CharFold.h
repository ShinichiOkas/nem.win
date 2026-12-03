// char-fold（Emacs の char-fold-to-regexp。実装は CharFold.cpp）
#pragma once
#include <string>

namespace nem::core {

// string を文字の折り畳みで読んだときに一致する ICU の正規表現。lax: 最後の字が合字の一部にも一致する（isearch）。
// laxSpace: 空白の連なりを [ \t]+ にする（isearch の lax whitespace）
std::wstring charFoldToRegexp(const std::wstring& string, bool lax, bool laxSpace);

}  // namespace nem::core