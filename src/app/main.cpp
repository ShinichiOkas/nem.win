// nem の入口: 部品をつなぐだけ（窓 = Shell・中核 = Core・JS = JsHost）。
//   nem [オプション | +行[:桁] | ファイル]...   引数は cli.md（-h・-V・-q・-l・-f・--eval・--chdir・--）。解釈は src/features/os/CommandLine.cpp
//   nem --conformance <出力> <台本.json…>  共通仕様の振る舞いの台本を流す（窓を出さない。scripts\conformance.ps1）
//   nem --dump-registry <パス>   登録簿（commands[] の name・implemented など）を JSON で書いて終わる（窓を出さない）
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "../core/Core.h"
#include "../features/preview/window/PreviewWindow.h"
#include "../features/os/CommandLine.h"
#include "../features/os/OpenRequest.h"
#include "../features/os/StdOutput.h"
#include "../features/os/ShellIntegration.h"
#include "../shell/Shell.h"
#include "../shell/ShellLaunch.h"
#include "Conformance.h"
#include "Drive.h"
#include "nem/core/FileIO.h"
#include "nem/core/RegistryDump.h"
#include "nem/core/VersionText.h"
#include "nem/FakeProcess.h"
#include "nem/StartupTrace.h"

namespace {

std::wstring exePath() {
  std::wstring buf(32768, L'\0');
  const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  buf.resize(n);
  return buf;
}

std::wstring exeDirectory() {
  const std::wstring buf = exePath();
  const std::size_t i = buf.find_last_of(L'\\');
  return i == std::wstring::npos ? buf : buf.substr(0, i);
}

bool hasEnv(const wchar_t* name) {
  wchar_t b[8];
  return GetEnvironmentVariableW(name, b, 8) > 0;
}

// 同梱の資源の場所（exe の隣）
std::wstring resourceDirectory() { return exeDirectory() + L"\\nem-resources"; }

// Core は写しの行き先を先に、Shell は入力の列を先に要るので、間に取り次ぎを挟む。
struct Relay final : nem::view::SnapshotSink {
  std::atomic<nem::view::SnapshotSink*> target{nullptr};
  std::atomic<nem::view::SnapshotSink*> preview{nullptr};  // プレビューの別の窓（役 J）
  void publish(nem::view::SnapshotPtr s) override {
    if (auto* p = preview.load()) p->publish(s);
    if (auto* t = target.load()) t->publish(std::move(s));
  }
};

// 偽の子を入れる（nem/FakeProcess.h）。ファイルが読めなくても偽のままにする（本物は起こさない）
void installFakeTerminal(const wchar_t* variable, const std::wstring& cwd) {
  nem::fakeproc::handler() = [](const std::wstring&, const std::wstring&, const std::string&) {
    nem::fakeproc::Run r;
    r.error = L"偽の実行の間は子を起こしません";
    return r;
  };
  // 子へ書くはずのバイト列は捨てる。NEM_TEST_PTY_LOG=<ファイル> があれば追記する（端末のキー処理の前後を実機で比べる確かめ。試験の形だけ）
  nem::fakeproc::ptyWrite() = [](const std::string& bytes) {
    wchar_t path[32768];
    const DWORD n = GetEnvironmentVariableW(L"NEM_TEST_PTY_LOG", path, 32768);
    if (n == 0 || n >= 32768) return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"ab") == 0 && f) {
      fwrite(bytes.data(), 1, bytes.size(), f);
      fclose(f);
    }
  };
  wchar_t path[32768];
  const DWORD n = GetEnvironmentVariableW(variable, path, 32768);
  if (n == 0 || n >= 32768) return;
  if (auto bytes = nem::core::readFileBytes(nem::core::absolutePath(std::wstring(path, n), cwd)))
    nem::fakeproc::ptyOutput().assign(bytes->begin(), bytes->end());
}

int dumpRegistry(const std::wstring& path) {
  nem::js::SystemClock clock;
  Relay relay;
  auto host = nem::js::createWebView2Host();
  nem::core::Core core(relay, *host, clock);
  nem::core::EditorConfig config;
  config.startDirectory = nem::core::startupDirectory();
  config.resourceDirectory = resourceDirectory();
  config.loadUserFiles = false;  // 利用者の init.js・custom.json・macros.json を読まない（conformance.md §1）
  core.configure(config);
  // 同梱の JS が定義するコマンドも実装に数えるので、中核を起こして読み込みの後に書き出す
  nem::Value root;
  core.start();
  core.editor().post([&] {
    root = nem::core::fullRegistry(core.editor());
    core.editor().requestExit();
  });
  core.join();
  host->stop();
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
  nem::startupTrace("main");
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::vector<std::wstring> args(argv + 1, argv + argc);
  LocalFree(argv);
  // 試験の起動（窓なし・画面の外）は誤りのダイアログを出さない（利用者の作業の邪魔をしない）
  const bool testRun = hasEnv(L"NEM_SHELL_OFFSCREEN") || (!args.empty() && (args[0] == L"--drive" || args[0] == L"--dump-registry" || args[0] == L"--conformance" || args[0] == L"--unregister-shell"));
  if (testRun) SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  if (args.size() >= 2 && args[0] == L"--dump-registry") return dumpRegistry(args[1]);
  if (!args.empty() && args[0] == L"--unregister-shell") return nem::os::unregisterShell();
  if (args.size() >= 3 && args[0] == L"--conformance")
    return nem::app::conformance(args[1], std::vector<std::wstring>(args.begin() + 2, args.end()), resourceDirectory());
  // 引数の足りない確かめの口は、ここで誤りで終わる（普通の起動に落ちて、画面に窓を出さない）
  if (!args.empty() && (args[0] == L"--conformance" || args[0] == L"--dump-registry" || (args[0] == L"--drive" && args.size() < 3))) return 2;
  if (args.size() >= 3 && args[0] == L"--drive") {
    auto driven = nem::js::createWebView2Host();
    nem::core::EditorConfig c;
    c.quick = std::any_of(args.begin(), args.end(), [](const std::wstring& a) { return a == L"-q" || a == L"--no-init-file"; });
    c.resourceDirectory = resourceDirectory();
    c.startDirectory = nem::core::startupDirectory();
    return nem::app::drive(args[1], args[2], c, *driven);
  }

  // 起動の引数（cli.md）。--help・--version・誤りは、窓・取り次ぎ・設定の読み込みの前に済ませて終わる（出会った順。§6.1）
  const nem::os::CommandLine line = nem::os::parseCommandLine(args);
  switch (line.outcome) {
    case nem::os::CommandLine::Outcome::Help: nem::os::writeStd(nem::os::StdStream::Out, nem::os::usageText(nem::os::Program::Nem)); return 0;
    case nem::os::CommandLine::Outcome::Version: nem::os::writeStd(nem::os::StdStream::Out, nem::core::runningVersionLine() + L"\n"); return 0;
    case nem::os::CommandLine::Outcome::Error: nem::os::writeStd(nem::os::StdStream::Err, line.message + L"\n"); return 2;
    default: break;
  }
  wchar_t cwdBuf[32768];
  const DWORD cwdLen = GetCurrentDirectoryW(32768, cwdBuf);
  std::wstring cwd(cwdBuf, cwdLen);
  // --chdir・--cwd: 打ったディレクトリとして扱う（相対パスの基準・新しい nem の *scratch* のディレクトリ）。行全体に効く
  std::wstring chdirBase;
  if (line.chdir) {
    chdirBase = nem::core::absolutePath(*line.chdir, cwd);
    const DWORD attr = GetFileAttributesW(chdirBase.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
      nem::os::writeStd(nem::os::StdStream::Err, L"nem: --chdir のディレクトリがありません: " + chdirBase + L"\n");
      return 1;
    }
    cwd = chdirBase;
  }
  if (std::any_of(line.actions.begin(), line.actions.end(), [](const nem::os::LaunchAction& a) { return a.kind != nem::os::LaunchAction::Kind::Open; })) {
    nem::os::writeStd(nem::os::StdStream::Err, L"nem: 未実装: -l・-f・--eval（#135）\n");
    return 1;
  }
  const bool quick = line.quick;  // -q・--no-init-file（packages §5.2）: custom.json・user package・init.js を読まずに起動する
  const std::vector<nem::os::OpenRequest> requests = nem::os::resolveOpenActions(line.actions, cwd);

  // 起動の口（files-state §4.2）: nem が起動していれば、そこへ渡して終わる。
  // 試験の形では受け渡しをしない（ほかの試験の窓に渡さない）。確かめる時は NEM_HOME を分けて NEM_TEST_HANDOFF=1。
  const bool testShape = hasEnv(L"NEM_SHELL_OFFSCREEN") || hasEnv(L"NEM_NO_ACTIVATE") || hasEnv(L"NEM_SNAPSHOT");
  // -q は切り分けの起動なので、動いている nem へ渡さず自分で起動する
  const bool handoff = !quick && (!testShape || (hasEnv(L"NEM_TEST_HANDOFF") && hasEnv(L"NEM_HOME")));
  // 試験の形だけ: NEM_TEST_FAKE_PTY=<ファイル> で、子プロセスを 1 つも起こさない偽の端末にする（端末の描画の撮影）
  if (testShape && hasEnv(L"NEM_TEST_FAKE_PTY")) installFakeTerminal(L"NEM_TEST_FAKE_PTY", cwd);
  const std::wstring launchName = nem::shell::instanceName();
  std::optional<nem::shell::InstanceClaim> claim;
  if (handoff) {
    claim.emplace(launchName);
    if (!claim->first() && nem::shell::forwardToInstance(launchName, nem::os::encodeRequests(requests))) return 0;
  }

  nem::js::SystemClock clock;
  Relay relay;
  auto host = nem::js::createWebView2Host();
  nem::core::Core core(relay, *host, clock);

  nem::core::EditorConfig config;
  config.resourceDirectory = resourceDirectory();
  config.startDirectory = line.chdir ? chdirBase : nem::core::startupDirectory();
  config.quick = quick;
  config.scratchText = L"// nem — Windows ネイティブの Emacs 系エディタ\n// M-x でコマンド、M-: で JavaScript を評価します。\n\n";

  // エクスプローラー・タスクバーの連携（起動の時に登録する。窓を作る前に呼ぶ。NEM_NO_SHELL_REGISTER と試験の形では何もしない）
  nem::os::startShellIntegration(exePath(), testShape);

  nem::startupTrace("shellintegration");
  // WebView2 の準備は起動の中で一番長いので、窓を作るのと並べて先に始める（打鍵は列に残り、同梱の JS と init.js の後に順に処理する）。
  // 拡大率の扱いは、どの窓よりも先に決める（Shell::start の同じ呼び出しより前に JsHost のスレッドが窓を作るので）
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  core.prestartJs();
  nem::shell::Shell shell(core.inbox());
  if (handoff) shell.setLaunchName(launchName);
  if (const nem::Status s = shell.start(); !s.isOk()) {
    host->stop();  // 先に始めた JsHost は Core の inbox へ積むので、Core より先に止める
    if (!testRun) MessageBoxW(nullptr, s.message.c_str(), L"nem", MB_OK | MB_ICONERROR);
    return 1;
  }
  nem::startupTrace("window");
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
  // 起動の誤りのダイアログ（試験の起動は出さない）。中核のスレッドを止めないよう別のスレッドで出す
  if (!testRun && !testShape) {
    platform.showError = [](const std::wstring& title, const std::wstring& text) {
      std::thread([title, text] { MessageBoxW(nullptr, text.c_str(), title.c_str(), MB_OK | MB_ICONERROR); }).detach();
    };
  }
  platform.previewWindows = true;
  platform.notify = [&shell](const std::wstring& title, const std::wstring& body) { shell.notify(title, body); };
  platform.shareText = [&shell](nem::FrameId f, const std::wstring& title, const std::wstring& text) { shell.shareText(f, title, text); };
  platform.toggleInputMethod = [&shell] { shell.toggleInputMethod(); };
  platform.inputMethods = [&shell] { return shell.inputMethods(); };
  platform.selectInputMethod = [&shell](const std::wstring& name) { return shell.selectInputMethod(name); };
  platform.dragText = [&shell](nem::FrameId f, const std::wstring& text) { shell.dragText(f, text); };
  platform.webView2Version = nem::js::webView2RuntimeVersion;  // 状態の画面（役 N）

  nem::startupTrace("configured");
  core.start();
  // 引数のファイルは起動の最後（JS の読み込みの後）に開く。中核の列は起動の後に順に処理される。
  auto open = [&core](std::vector<nem::os::OpenRequest> list) {
    if (list.empty()) return;
    core.editor().post([&core, list = std::move(list)] { nem::os::openRequests(core.editor(), list); });
  };
  open(requests);
  shell.setLaunchHandler([open](const std::string& payload) { open(nem::os::decodeRequests(payload)); });
  const int code = shell.runMessageLoop();
  shell.setLaunchHandler(nullptr);
  relay.target = nullptr;
  core.inbox().push(nem::input::Quit{});
  core.join();
  relay.preview = nullptr;
  previewHost.stop();
  host->stop();  // 中核の Inbox を壊す前に JsHost を止める
  return code;
}
