// 動いている実行ファイルの版の表記（features.md §22・cli.md §5）。M-x version の先頭と --version が同じ値の元を使う。
#pragma once
#include <string>

namespace nem::core {

// "nem 0.1.3 (spec 0.1.1, 9e8d507, 2026-12-06 13:30)"（日時は分まで）
std::wstring runningVersionLine();

}  // namespace nem::core
