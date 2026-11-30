// nem-next の入口: 部品をつなぐだけ（窓 = Shell・中核 = Core・JS = JsHost）。
//   nem-next [ファイル…]
//   nem-next --dump-registry <パス>   登録簿（commands[] の name・implemented など）を JSON で書いて終わる（窓を出さない）
#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <string>
#include <vector>

#include "../core/Core.h"
#include "../features/preview/window/PreviewWindow.h"
#include "../shell/Shell.h"
#include "Drive.h"
#include "nem/core/FileIO.h"

namespace {

std::wstring exeDirectory() {
  std::wstring buf(32768, L'\0');
  const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  buf.resize(n);
  const std::size_t i = buf.find_last_of(L'\\');
  return i == std::wstring::npos ? buf : buf.substr(0, i);
}

bool hasEnv(const wchar_t* name) {
  wchar_t b[8];
  return GetEnvironmentVariableW(name, b, 8) > 0;
}

// Core は写しの行き先を先に、Shell は入力の列を先に要るので、間に取り次ぎを挟む。
struct Relay final : nem::view::SnapshotSink {
  std::atomic<nem::view::SnapshotSink*> target{nullptr};
  std::atomic<nem::view::SnapshotSink*> preview{nullptr};  // プレビューの別の窓（役 J）
  void publish(nem::view::SnapshotPtr s) override {
    if (auto* p = preview.load()) p->publish(s);
    if (auto* t = target.load()) t->publish(std::move(s));
  }
};

int dumpRegistry(const std::wstring& path) {
  nem::js::SystemClock clock;
  Relay relay;
  auto host = nem::js::createWebView2Host();
  nem::core::Core core(relay, *host, clock);
  nem::core::EditorConfig config;
  config.startDirectory = nem::core::startupDirectory();
  config.resourceDirectory = exeDirectory() + L"\\nem-resources";
  core.configure(config);
  // 同梱の JS が定義するコマンドも実装に数えるので、中核を起こして読み込みの後に書き出す
  nem::Value commands;
  core.start();
  core.editor().post([&] {
    commands = core.editor().commands().registryCommands();
    core.editor().requestExit();
  });
  core.join();
  host->stop();
  nem::Value root = nem::Value::obj();
  root.set(L"format", nem::Value::string(L"nem-registry/1"));
  root.set(L"implementation", nem::Value::string(L"nem.win-next"));
  root.set(L"commands", commands);
  try {
    const std::string u8 = nem::wideToUtf8(root.jsonString());
    nem::core::writeFileAtomic(nem::core::absolutePath(path, nem::core::startupDirectory()), std::vector<unsigned char>(u8.begin(), u8.end()));
  } catch (const nem::NemError&) {
    return 1;
  }
  return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::vector<std::wstring> args(argv + 1, argv + argc);
  LocalFree(argv);
  // 試験の起動（窓なし・画面の外）は誤りのダイアログを出さない（利用者の作業の邪魔をしない）
  const bool testRun = hasEnv(L"NEM_SHELL_OFFSCREEN") || (!args.empty() && (args[0] == L"--drive" || args[0] == L"--dump-registry"));
  if (testRun) SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  if (args.size() >= 2 && args[0] == L"--dump-registry") return dumpRegistry(args[1]);
  if (args.size() >= 3 && args[0] == L"--drive") {
    auto driven = nem::js::createWebView2Host();
    nem::core::EditorConfig c;
    c.resourceDirectory = exeDirectory() + L"\\nem-resources";
    c.startDirectory = nem::core::startupDirectory();
    return nem::app::drive(args[1], args[2], c, *driven);
  }

  nem::js::SystemClock clock;
  Relay relay;
  auto host = nem::js::createWebView2Host();
  nem::core::Core core(relay, *host, clock);

  wchar_t cwdBuf[32768];
  const DWORD cwdLen = GetCurrentDirectoryW(32768, cwdBuf);
  const std::wstring cwd(cwdBuf, cwdLen);

  nem::core::EditorConfig config;
  config.resourceDirectory = exeDirectory() + L"\\nem-resources";
  config.startDirectory = nem::core::startupDirectory();
  for (const auto& a : args)
    if (a.rfind(L"--", 0) != 0) config.openFiles.push_back(nem::core::absolutePath(a, cwd));

  nem::shell::Shell shell(core.inbox());
  if (const nem::Status s = shell.start(); !s.isOk()) {
    if (!testRun) MessageBoxW(nullptr, s.message.c_str(), L"nem-next", MB_OK | MB_ICONERROR);
    return 1;
  }
  relay.target = &shell;
  nem::preview::PreviewOptions previewOptions;
  previewOptions.testMode = shell.testMode();
  previewOptions.closedByUser = [&core](nem::BufferId id) {
    core.editor().post([&core, id] { core.editor().closePreview(id); });
  };
  nem::preview::PreviewHost previewHost(std::move(previewOptions));
  relay.preview = &previewHost;

  core.configure(config);
  auto& platform = core.editor().platform;
  if (!hasEnv(L"NEM_NO_CLIPBOARD")) {
    platform.readClipboard = [&shell] { return shell.readClipboard(); };
    platform.writeClipboard = [&shell](const std::wstring& t) { shell.writeClipboard(t); };
  }
  platform.beep = [&shell] { shell.beep(); };

  core.start();
  const int code = shell.runMessageLoop();
  relay.target = nullptr;
  core.inbox().push(nem::input::Quit{});
  core.join();
  relay.preview = nullptr;
  previewHost.stop();
  host->stop();  // 中核の Inbox を壊す前に JsHost を止める
  return code;
}
