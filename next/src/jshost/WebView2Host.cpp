// JsHost（WebView2。自分の STA のスレッドと見えない窓を持つ。Shell の HWND に依存しない）。段 5 の役の持ち場。
// 頁（取り次ぎ）と worker の包みの JS も同じ役が js/ に置く（proto/relay.js・proto/worker.js が出発点）。いまは骨組みだけ。
#include "nem/Input.h"
#include "nem/JsPort.h"

namespace nem::js {
namespace {

class WebView2Host final : public JsHost {
 public:
  Status start(const JsHostConfig&, input::Inbox&) override { return Status::unimplemented(L"JsHost::start"); }
  Result<std::uint64_t> newRealm() override { return Result<std::uint64_t>::unimplemented(L"JsHost::newRealm"); }
  void post(std::wstring) override {}
  void stop() override {}
};

}  // namespace

std::unique_ptr<JsHost> createWebView2Host() { return std::make_unique<WebView2Host>(); }

}  // namespace nem::js
