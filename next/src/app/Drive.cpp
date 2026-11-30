// 窓なしの自動の打鍵（確かめ用）: nem-next --drive <台本> <出力>
// 台本は UTF-8 で 1 行 1 手: "key C-x" / "type 文字列"（1 字ずつ確定文字列）/ "dump" / "sleep ミリ秒"
// 出力は dump のたびの画面の文字（窓の行・モードライン・ミニバッファ・エコー）。
#include "Drive.h"

#include <windows.h>

#include <condition_variable>
#include <mutex>

#include "../core/Core.h"
#include "nem/core/FileIO.h"

namespace nem::app {
namespace {

struct Capture final : view::SnapshotSink {
  std::mutex m;
  std::condition_variable cv;
  view::SnapshotPtr latest;
  void publish(view::SnapshotPtr s) override {
    {
      std::lock_guard<std::mutex> g(m);
      latest = std::move(s);
    }
    cv.notify_all();
  }
  view::SnapshotPtr waitFor(input::Seq seq) {
    std::unique_lock<std::mutex> g(m);
    cv.wait_for(g, std::chrono::seconds(40), [&] { return latest && (latest->exit || latest->input.processedSeq >= seq); });
    return latest;
  }
};

std::wstring render(const view::Snapshot& s) {
  std::wstring o;
  if (s.exit) o += L"[exit]\n";
  o += L"font: " + s.fontFamily + L" " + std::to_wstring(s.fontSizePt) + L"pt\n";
  for (const auto& f : s.frames) {
    o += L"--- frame " + std::to_wstring(f.id.v) + (f.current ? L" *" : L"") + L" title=" + f.title + L"\n";
    for (const auto& w : f.windows) {
      int last = static_cast<int>(w.lines.size()) - 1;
      for (int i = 0; i <= last; ++i) {
        std::wstring t = w.lines[static_cast<std::size_t>(i)]->text;
        std::wstring faces;
        for (const auto& sp : w.lines[static_cast<std::size_t>(i)]->faces)
          if (sp.face < s.faces.size()) faces += L" " + std::to_wstring(sp.start) + L"-" + std::to_wstring(sp.end) + L":" + s.faces[sp.face].name;
        if (w.cursor.lineIndex == i && (w.selected || w.modeLineSelected)) t += L"    <cursor " + std::to_wstring(w.cursor.grapheme) + L">";
        if (w.lines[static_cast<std::size_t>(i)]->hscroll > 0) t += L"    <H " + std::to_wstring(w.lines[static_cast<std::size_t>(i)]->hscroll) + L">";
        if (w.lines[static_cast<std::size_t>(i)]->wrapped) t += L"\\";
        for (const auto& ov : w.lines[static_cast<std::size_t>(i)]->overlays)
          t += std::wstring(ov.kind == view::Overlay::Kind::Region ? L"    <region " : L"    <isearch ") + std::to_wstring(ov.start) + L"-" +
               std::to_wstring(ov.end) + L">";
        if (!faces.empty()) t += L"    {" + faces + L" }";
        o += L"| " + t + L"\n";
      }
      o += L"= " + w.modeLine + L"\n";
    }
    if (f.minibuffer.active) o += L"mb: " + f.minibuffer.prompt + f.minibuffer.input + f.minibuffer.notice + L"\n";
    o += L"echo: " + f.echo + L"\n";
  }
  return o;
}

}  // namespace

int drive(const std::wstring& script, const std::wstring& out, const core::EditorConfig& config, js::JsHost& host) {
  const std::wstring cwd = core::startupDirectory();
  auto bytes = core::readFileBytes(core::absolutePath(script, cwd));
  if (!bytes) return 1;
  const std::wstring text = utf8ToWide(std::string(bytes->begin(), bytes->end()));

  js::SystemClock clock;
  Capture sink;
  core::Core core(sink, host, clock);
  core.configure(config);
  core.editor().platform.webView2Version = js::webView2RuntimeVersion;  // 状態の画面（役 N）
  core.start();
  input::Seq seq = 0;
  std::wstring result;
  {
    input::ResizeEvent r;
    r.seq = ++seq;
    r.frame = FrameId{1};
    r.rows = 24;
    r.cols = 80;
    core.inbox().push(r);
  }
  sink.waitFor(seq);
  std::size_t pos = 0;
  while (pos < text.size()) {
    std::size_t end = text.find(L'\n', pos);
    if (end == std::wstring::npos) end = text.size();
    std::wstring line = text.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    if (!line.empty() && line.front() == 0xFEFF) line.erase(0, 1);
    auto snap = sink.waitFor(seq);
    if (snap && snap->exit) break;
    const FrameId current = [&] {
      if (snap)
        for (const auto& f : snap->frames)
          if (f.current) return f.id;
      return FrameId{1};
    }();
    if (line.rfind(L"key ", 0) == 0) {
      input::KeyEvent e;
      e.seq = ++seq;
      e.frame = current;
      e.key = line.substr(4);
      core.inbox().push(e);
    } else if (line.rfind(L"type ", 0) == 0) {
      for (std::size_t i = 5; i < line.size(); ++i) {
        input::TextEvent e;
        e.seq = ++seq;
        e.frame = current;
        e.text = line.substr(i, 1);
        core.inbox().push(e);
      }
    } else if (line.rfind(L"mouse ", 0) == 0) {  // "mouse down|drag|double|up <見える行> <書記素>"（選んでいる窓へ）
      wchar_t kind[16] = {};
      int row = 0, column = 0;
      if (snap && swscanf_s(line.c_str() + 6, L"%15s %d %d", kind, static_cast<unsigned>(_countof(kind)), &row, &column) == 3) {
        input::MouseEvent e;
        e.seq = ++seq;
        e.frame = current;
        for (const auto& f : snap->frames)
          if (f.id == current)
            for (const auto& w : f.windows)
              if (w.selected || w.modeLineSelected) e.window = w.id;
        const std::wstring k = kind;
        e.kind = k == L"drag" ? input::MouseEvent::Kind::Drag
                 : k == L"double" ? input::MouseEvent::Kind::DoubleClick
                 : k == L"up" ? input::MouseEvent::Kind::Up
                              : input::MouseEvent::Kind::Down;
        e.lineIndex = row;
        e.grapheme = column;
        core.inbox().push(e);
      }
    } else if (line.rfind(L"sleep ", 0) == 0) {
      Sleep(static_cast<DWORD>(std::wcstoul(line.c_str() + 6, nullptr, 10)));
    } else if (line.rfind(L"dump", 0) == 0) {
      auto s = sink.waitFor(seq);
      result += L"##### " + line + L"\n";
      if (s) result += render(*s);
    }
  }
  auto s = sink.waitFor(seq);
  if (s && s->exit) result += L"##### [exit]\n";
  core.inbox().push(input::Quit{});
  core.join();
  host.stop();
  const std::string u8 = wideToUtf8(result);
  core::writeFileAtomic(core::absolutePath(out, cwd), std::vector<unsigned char>(u8.begin(), u8.end()));
  return 0;
}

}  // namespace nem::app
