// UI（Shell・Input・OS）。HWND・DirectComposition＋DXGI flip model＋D3D11＋ID2D1DeviceContext・DirectWrite・TSF。
// 中核の内部を見ない: 受け取るのは描画の写し（nem/Snapshot.h）だけ、出すのは入力の列（nem/Input.h）だけ。中核を待たない。
#pragma once
#include "nem/Input.h"
#include "nem/Snapshot.h"

namespace nem::shell {

class Shell final : public view::SnapshotSink {
 public:
  explicit Shell(input::Inbox& inbox);
  ~Shell() override;
  // 窓を作る（描画の装置は裏のスレッドで並べて作る・architecture-win.md「起動の最初の描画」）。
  Status start();
  void publish(view::SnapshotPtr snapshot) override;  // どのスレッドからでも。最新の 1 つを置いて窓を起こすだけ
  int runMessageLoop();                               // 普段の GetMessage の輪（内側の輪は回さない）

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nem::shell
