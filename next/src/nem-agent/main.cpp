// nem-agent: 画面なしで M-x ai を走らせる（ai.md §7。検証・自動化用）。
//   nem-agent <作業ディレクトリ> "<やってほしいこと>" [provider] [model]
// 同梱の JS だけを読む（~/.nem の custom.json・init.js は読まない・外の口は開かない）。API キーと llm.* は nem と同じ所を読む。
// 終わるか 1800 秒で、*AI* の中身・往復の回数と秒・開いているバッファを標準出力（UTF-8）に出す。
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <future>
#include <io.h>
#include <memory>
#include <string>

#include "../core/Core.h"
#include "nem/core/FileIO.h"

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
  if (argc < 3) {
    print(L"使い方: nem-agent <作業ディレクトリ> \"<やってほしいこと>\" [provider] [model]\n");
    return 2;
  }
  const std::wstring directory = nem::core::absolutePath(argv[1], nem::core::startupDirectory());
  nem::Value args = nem::Value::obj({{L"task", nem::Value::string(argv[2])},
                                     {L"provider", nem::Value::string(argc > 3 ? argv[3] : L"ollama")}});
  if (argc > 4) args.set(L"model", nem::Value::string(argv[4]));

  nem::js::SystemClock clock;
  NullSink sink;
  auto host = nem::js::createWebView2Host();
  nem::core::Core core(sink, *host, clock);
  nem::core::EditorConfig config;
  // 入れた版は nem-next-resources（同じ置き先の入れてある nem の nem-resources を読まない）
  const std::wstring own = exeDirectory() + L"\\nem-next-resources";
  config.resourceDirectory = GetFileAttributesW(own.c_str()) != INVALID_FILE_ATTRIBUTES ? own : exeDirectory() + L"\\nem-resources";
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
