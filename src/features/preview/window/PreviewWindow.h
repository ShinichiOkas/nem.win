// プレビューの別の窓（features.md §18。WebView2。Mac は WKWebView: Sources/nem/Preview.swift）。
// 自分の STA のスレッドと窓の輪を持ち、描画の写し（Snapshot::previews）だけを見て窓を作る・作り直す・閉じる。
// 打鍵の窓（Shell）にも中核にも触れない（中核へ返すのは「利用者が窓を閉じた」の呼び戻しだけ）。NemCore には入れない（NemPreview）。
#pragma once
#include <functional>
#include <memory>

#include "nem/Snapshot.h"

namespace nem::preview {

struct PreviewOptions {
  bool testMode = false;  // 試験の形: 窓は画面の外・非アクティブ・タスクバーに出さない・既定のブラウザを起こさない
  // 利用者が窓を閉じた（プレビューの窓のスレッドから呼ぶ）
  std::function<void(BufferId)> closedByUser;
};

class PreviewHost final : public view::SnapshotSink {
 public:
  explicit PreviewHost(PreviewOptions options);
  ~PreviewHost() override;
  void publish(view::SnapshotPtr snapshot) override;  // 中核のスレッドから。プレビューが変わった時だけ窓のスレッドを起こす
  void stop();                                        // 窓を全部閉じてスレッドを止める

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nem::preview
