// NemWin: エクスプローラーからのドラッグ＆ドロップ（os-integration.md・AD-2）。
//   IDropTarget を窓に RegisterDragDrop で付け、落とされたファイル（CF_HDROP）を 1 つずつ `find-file` の
//   コマンド呼び出し（Launch.h の OpenRequest → registry.call(L"find-file", r.toArgs())）で開く。
//   ディレクトリも同じ口（files-state.md §4.1: find-file が Dired で開く）。テキスト（CF_UNICODETEXT）は次の段（未実装）。
//   留意（OS の制限・UIPI）: 管理者権限で動く nem に通常権限のエクスプローラーからは落とせない。
//
// main.cpp への配線（3 行）:
//   1. `#include "NemWin/DropTarget.h"`。wWinMain で窓を作る前に `OleInitialize(nullptr);`（終わりに OleUninitialize）
//   2. 窓を作った後に `nem::drop::DropTarget* dt = nem::drop::attach(hwnd, [&](const nem::launch::OpenRequest& r){ registry.call(L"find-file", r.toArgs()); });`
//   3. WM_DESTROY で `nem::drop::detach(hwnd, dt);`
#pragma once

#include "NemWin/Launch.h"

#include <functional>
#include <string>
#include <vector>

namespace nem::drop {

// 落とす先。実体は DropTarget.cpp の中（IDropTarget の実装。windows.h をヘッダに入れない）。
class DropTarget;

// 窓に付ける（RegisterDragDrop）。失敗したら nullptr（OLE が初期化されていない・既に付いている など）。
// open は落とされた物ごとに主スレッドで呼ばれる（Drop は窓のスレッドで来る）。
DropTarget* attach(void* hwnd, std::function<void(const launch::OpenRequest&)> open);

// 外す（RevokeDragDrop）。dt は attach の戻り。nullptr なら何もしない。
void detach(void* hwnd, DropTarget* dt);

// CF_HDROP のデータ（HDROP）をパスの列にする（検査用。DragQueryFileW）。
std::vector<std::wstring> pathsFromHDrop(void* hdrop);

} // namespace nem::drop
