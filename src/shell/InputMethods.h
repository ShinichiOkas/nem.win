// 入力法（OS の入力ソース）の一覧と切り替え（実装は InputMethods.cpp。どのスレッドからでも呼べる）
#pragma once
#include <string>
#include <vector>

namespace nem::shell {

std::vector<std::wstring> listInputMethods();           // 使える入力ソースの名前（IME の説明・キーボード配列）
bool selectInputMethod(const std::wstring& name);       // 名前の入力ソースに切り替える。無い・失敗は false

}  // namespace nem::shell