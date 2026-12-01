// 中核のアクター（UI に依存しない。1 つのスレッドで Inbox の事象を 1 つずつ処理する）。
// Win32 の窓・描画・WebView2 のヘッダーを include しない（境目は nem/*.h だけ）。
#pragma once
#include "nem/Input.h"
#include "nem/JsPort.h"
#include "nem/Snapshot.h"
#include "nem/core/Editor.h"

namespace nem::core {

class Core {
 public:
  Core(view::SnapshotSink& sink, js::JsHost& host, const js::Clock& clock);
  ~Core();
  input::Inbox& inbox();
  Editor& editor();
  // 登録簿と最初のフレームを作る（start の前・呼び手のスレッドで）。
  void configure(const EditorConfig& config);
  // JS の場（WebView2）の立ち上げを先に始める（窓を作るのと並べる）。呼ばなければ中核のスレッドが起こす。
  // 呼んだ後に start せずに終わる時は、呼び手が Core より先に JsHost::stop を呼ぶ（JsHost は inbox へ積む）。
  void prestartJs();
  // 中核のスレッドを起こして輪を回す（Quit か終了のコマンドで終わる）。
  Status start();
  void join();
  // 窓なし（nem-spec の台本）: 同じ中核を呼び手のスレッドで 1 つずつ回す。
  Result<Value> callCommand(std::wstring_view name, const Value& args);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nem::core
