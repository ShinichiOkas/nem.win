// nem.exe（作り直し）の入口: 部品をつなぐだけ。いまは骨組みで、各部品は「未実装」を返す。
#include <cstdio>
#include <string>

#include "../core/Core.h"
#include "../shell/Shell.h"

namespace {

void report(const nem::Status& s) {
  if (s.isOk()) return;
  // 文言は UTF-16。端末へは UTF-8 で出す（ソースは /utf-8）
  std::string u8;
  for (wchar_t c : s.message) {
    if (c < 0x80) {
      u8 += static_cast<char>(c);
    } else if (c < 0x800) {
      u8 += static_cast<char>(0xC0 | (c >> 6));
      u8 += static_cast<char>(0x80 | (c & 0x3F));
    } else {
      u8 += static_cast<char>(0xE0 | (c >> 12));
      u8 += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
      u8 += static_cast<char>(0x80 | (c & 0x3F));
    }
  }
  std::fprintf(stderr, "%s\n", u8.c_str());
}

}  // namespace

int main() {
  nem::js::SystemClock clock;
  auto host = nem::js::createWebView2Host();
  // Shell と Core は互いの内部を見ない: Shell は Inbox へ積み、Core は SnapshotSink へ出す。
  // 骨組みの間は写しの行き先を空にしておく（段 3 で Shell を SnapshotSink として渡す）。
  struct NullSink final : nem::view::SnapshotSink {
    void publish(nem::view::SnapshotPtr) override {}
  } nullSink;
  nem::core::Core core(nullSink, *host, clock);
  nem::shell::Shell shell(core.inbox());
  report(shell.start());
  report(core.start());
  report(host->start(nem::js::JsHostConfig{}, core.inbox()));
  return 0;
}
