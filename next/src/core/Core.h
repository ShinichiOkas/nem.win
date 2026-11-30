// 中核のアクター（UI に依存しない。1 つのスレッドで Inbox の事象を 1 つずつ処理する）。
// Win32 の窓・描画・WebView2 のヘッダーを include しない（境目は nem/*.h だけ）。
#pragma once
#include "nem/Input.h"
#include "nem/JsPort.h"
#include "nem/Snapshot.h"
#include "nem/Text.h"

namespace nem::core {

class Core {
 public:
  Core(view::SnapshotSink& sink, js::JsHost& host, const js::Clock& clock);
  ~Core();
  input::Inbox& inbox();
  // 中核のスレッドを起こして輪を回す（Quit で終わる）。
  Status start();
  void join();
  // 窓なし（nem-spec の台本）: 同じ中核を呼び手のスレッドで 1 つずつ回す。
  Result<Value> callCommand(std::wstring_view name, const Value& args);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nem::core
