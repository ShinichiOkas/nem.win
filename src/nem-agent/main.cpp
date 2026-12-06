// nem-agent: 画面なしで M-x ai を走らせる（ai.md §7。検証・自動化用）。
//   nem-agent [-h|--help] [-V|--version] <作業ディレクトリ> "<やってほしいこと>" [provider] [model]（cli.md §8）
// 同梱の JS だけを読む（~/.nem の custom.json・init.js は読まない・外の口は開かない）。API キーと llm.* は nem と同じ所を読む。
// 終わるか 1800 秒で、*AI* の中身・往復の回数と秒・開いているバッファを標準出力（UTF-8）に出す。
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <future>
#include <io.h>
#include <memory>
#include <vector>
#include <string>

#include "../core/Core.h"
#include "../features/os/CommandLine.h"
#include "../features/os/StdOutput.h"
#include "nem/core/FileIO.h"
#include "nem/core/VersionText.h"

namespace {

struct NullSink final : nem::view::SnapshotSink {
  void publish(nem::view::SnapshotPtr) override {}
};

void print(const std::wstring& s) {
  const std::string u8 = nem::wideToUtf8(s);
  std::fwrite(u8.data(), 1, u8.size(), stdout);
  std::fflush(stdout);
}

std::wstring exeDirectory() {
  std::wstring buf(32768, L'\0');
  buf.resize(GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size())));
  const std::size_t i = buf.find_last_of(L'\\');
  return i == std::wstring::npos ? buf : buf.substr(0, i);
}

// 中核のスレッドで f を走らせて答えを待つ
template <class T>
T onCore(nem::core::Core& core, std::function<T(nem::core::Editor&)> f) {
  auto promise = std::make_shared<std::promise<T>>();
  auto future = promise->get_future();
  nem::core::Editor* ed = &core.editor();
  ed->post([promise, f, ed] {
    try {
      promise->set_value(f(*ed));
    } catch (...) {
      promise->set_exception(std::current_exception());
    }
  });
  return future.get();
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  _setmode(_fileno(stdout), _O_BINARY);
  // --help・--version と誤り（cli.md §8）
  const nem::os::AttachedLine line = nem::os::parseAttachedLine(nem::os::Program::Agent, std::vector<std::wstring>(argv + 1, argv + argc));
  using Outcome = nem::os::CommandLine::Outcome;
  if (line.outcome == Outcome::Help) {
    nem::os::writeStd(nem::os::StdStream::Out, nem::os::usageText(nem::os::Program::Agent));
    return 0;
  }
  if (line.outcome == Outcome::Version) {  // 版の表記の先頭の "nem " を除いた形
    nem::os::writeStd(nem::os::StdStream::Out, L"nem-agent " + nem::core::runningVersionLine().substr(4) + L"\n");
    return 0;
  }
  if (line.outcome == Outcome::Error) {
    nem::os::writeStd(nem::os::StdStream::Err, line.message + L"\n");
    return 2;
  }
  const std::vector<std::wstring>& pos = line.positional;
  if (pos.size() < 2) {  // 引数が足りない: --help と同じ文を標準エラーに
    nem::os::writeStd(nem::os::StdStream::Err, nem::os::usageText(nem::os::Program::Agent));
    return 2;
  }
  const std::wstring directory = nem::core::absolutePath(pos[0], nem::core::startupDirectory());
  nem::Value args = nem::Value::obj({{L"task", nem::Value::string(pos[1])},
                                     {L"provider", nem::Value::string(pos.size() > 2 ? pos[2] : L"ollama")}});
  if (pos.size() > 3) args.set(L"model", nem::Value::string(pos[3]));

  nem::js::SystemClock clock;
  NullSink sink;
  auto host = nem::js::createWebView2Host();
  nem::core::Core core(sink, *host, clock);
  nem::core::EditorConfig config;
  config.resourceDirectory = exeDirectory() + L"\\nem-resources";
  config.startDirectory = directory;
  config.loadUserFiles = false;
  core.configure(config);
  core.start();

  const auto began = std::chrono::steady_clock::now();
  const std::wstring startError = onCore<std::wstring>(core, [directory, args](nem::core::Editor& ed) -> std::wstring {
    try {
      ed.call(L"cd", nem::Value::obj({{L"directory", nem::Value::string(directory)}}));
    } catch (const nem::NemError&) {
      ed.working().directory = directory;
    }
    try {
      ed.call(L"ai", args);
    } catch (const nem::NemError& e) {
      return e.message;
    }
    return L"";
  });

  int code = 0;
  if (!startError.empty()) {
    print(L"error: " + startError + L"\n");
    code = 1;
  } else {
    for (;;) {
      Sleep(200);
      const bool running = onCore<bool>(core, [](nem::core::Editor& ed) {
        const nem::Value s = ed.call(L"ai-status");
        const nem::Value* r = s.get(L"running");
        return r && r->isBool() && r->b;
      });
      if (!running || std::chrono::steady_clock::now() - began > std::chrono::seconds(1800)) break;
    }
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - began).count();
    print(onCore<std::wstring>(core, [seconds](nem::core::Editor& ed) {
      std::wstring out;
      if (nem::core::Buffer* b = ed.findBuffer(L"*AI*")) out = b->allText();
      const nem::Value s = ed.call(L"ai-status");
      const nem::Value* steps = s.get(L"steps");
      out += L"\n--- " + std::to_wstring(steps && steps->isInt() ? steps->i : 0) + L" 往復・" + std::to_wstring(seconds) + L" 秒\n";
      out += L"buffers: ";
      bool first = true;
      for (nem::core::Buffer* b : ed.bufferList()) {
        out += (first ? L"" : L", ") + b->name;
        first = false;
      }
      return out + L"\n";
    }));
  }

  core.inbox().push(nem::input::Quit{});
  core.join();
  host->stop();
  return code;
}
