// テキストとファイルのドラッグ＆ドロップ（OS の葉・役 R）。受ける: IDropTarget（CF_HDROP・CF_UNICODETEXT）。出す: DoDragDrop（コピーだけ）。
// 窓に IDropTarget を登録すると WM_DROPFILES は来なくなるので、ファイルもここで受ける。呼ぶスレッドは OleInitialize が要る。
#pragma once
#include <windows.h>
#include <objidl.h>
#include <oleidl.h>

#include <functional>
#include <string>
#include <vector>

namespace nem::shell {

struct DropCallbacks {
  std::function<void(const std::vector<std::wstring>&)> files;
  std::function<void(POINT /*画面の座標*/, const std::wstring& /*改行は LF*/)> text;
};

// 参照数 1 の受け口。RegisterDragDrop に渡したら Release してよい
IDropTarget* createDropTarget(DropCallbacks callbacks);
// テキスト 1 つのデータ（CF_UNICODETEXT。改行は CRLF にする）。失敗は nullptr
IDataObject* createTextData(const std::wstring& text);
// ファイル・フォルダのパス（CF_HDROP）のデータ（試験の差し込み用。本物のドラッグの元は OS のエクスプローラー）。失敗は nullptr
IDataObject* createFilesData(const std::vector<std::wstring>& paths);
// 左ボタンを押している間の、OS のドラッグの輪（戻るのは落とすか取りやめた後）
void dragTextOut(const std::wstring& text);

}  // namespace nem::shell
