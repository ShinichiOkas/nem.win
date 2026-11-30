// NemCore: nem の操作一覧（<f1> t・help-with-tutorial）。features.md §16・nem.mac SurvivalCard.swift。Win32 の窓・描画に依存しない。
#pragma once

#include <string>

namespace nem {

class Editor;

// 一覧の本文。キーは実際の割り当てから引く（割り当てを変えても一覧がずれない）。
std::wstring survivalCardText(Editor& ed);

} // namespace nem
