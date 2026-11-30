// nem-next の入口: 部品をつなぐだけ。いまは仮の窓と固定の写し（最初の起動版）。
#include <windows.h>

#include "TempShell.h"

namespace {

nem::view::SnapshotPtr staticSnapshot() {
  auto s = std::make_shared<nem::view::Snapshot>();
  s->version = 1;
  nem::view::FrameView f;
  f.id = nem::FrameId{1};
  f.title = L"nem-next";
  nem::view::WindowView w;
  w.id = nem::WindowId{1};
  w.rect = {0, 0, 20, 90};
  w.selected = true;
  w.modeLineSelected = true;
  w.cursor.style = nem::view::Cursor::Style::Hidden;
  w.modeLine = L" U:--  *scratch*    All  L1  C0    (Fundamental)";
  const wchar_t* text[] = {L"nem-next（作り直し）の最初の起動版です。窓が出るところまで。", L"文字の入力はこの次の版で入ります。"};
  for (int i = 0; i < 2; ++i) {
    auto l = std::make_shared<nem::view::Line>();
    l->number = i;
    l->text = text[i];
    for (std::uint32_t u = 0; u <= l->text.size(); ++u) l->graphemeU16.push_back(u);
    w.lines.push_back(std::move(l));
  }
  f.windows.push_back(std::move(w));
  f.current = true;
  s->frames.push_back(std::move(f));
  return s;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  nem::input::Inbox inbox;
  nem::tempshell::TempShell shell(inbox);
  if (!shell.start().isOk()) return 1;
  shell.publish(staticSnapshot());
  // 中核がまだ無いので、閉じるはここで受ける
  HANDLE closer = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
    auto* in = static_cast<nem::input::Inbox*>(p);
    for (;;) {
      auto e = in->take(std::nullopt);
      if (e && std::holds_alternative<nem::input::FrameClosed>(*e)) ExitProcess(0);
    }
  }, &inbox, 0, nullptr);
  const int r = shell.runMessageLoop();
  if (closer) CloseHandle(closer);
  ExitProcess(static_cast<UINT>(r));
}
