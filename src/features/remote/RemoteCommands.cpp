// 外部操作の口を中核につなぐ（AD-3・remote-mcp.md §2）。持ち主は役 G。
// 受け付け・読み書きは RemoteServer の自分のスレッド。登録簿を触る 1 件ずつの処理は Editor::post で中核のスレッドに渡す。
// 開くのは起動の読み込み（custom.json → 同梱の JS → init.js）の後（登録のときに post した仕事は startup の後に走る）。
#include <windows.h>

#include <memory>
#include <mutex>
#include <string>

#include "RemoteServer.h"
#include "nem/core/Editor.h"
#include "nem/core/Persist.h"

namespace nem::core {
namespace {

// 別のスレッドから中核へ渡す口。中核が終わり始めたら（editor が空）何も渡さない。
struct Gate {
  std::mutex m;
  Editor* editor = nullptr;
};

struct RemoteState {
  std::shared_ptr<Gate> gate = std::make_shared<Gate>();
  std::unique_ptr<nem::RemoteServer> server;
};

nem::RemoteHost makeHost(Editor& ed, std::shared_ptr<Gate> gate) {
  Editor* e = &ed;
  nem::RemoteHost h;
  h.exists = [e](const std::wstring& n) { return e->commands().find(n) != nullptr; };
  h.implemented = [e](const std::wstring& n) {
    const Command* c = e->commands().find(n);
    return c && c->implemented;
  };
  h.names = [e] { return e->commands().names(); };
  h.schema = [e](const std::wstring& n) {
    const Command* c = e->commands().find(n);
    return c ? e->commands().commandSchema(*c) : Value::obj();
  };
  h.call = [e](const std::wstring& n, const Value& args) { return e->call(n, args); };
  h.callAsync = [e](const std::wstring& n, const Value& args, std::function<void(bool, Value, std::wstring)> done) {
    return e->callAsync(n, args, std::move(done));
  };
  h.allowWrite = [e] { return e->optionBool(L"remote-allow-write", false); };
  h.redisplay = [e] { e->dirty = true; };
  h.runOnMain = [gate](std::function<void()> task) {
    std::lock_guard<std::mutex> g(gate->m);
    if (gate->editor) gate->editor->post(std::move(task));
  };
  return h;
}

// 窓なしの確かめの起動（--drive・--dump-registry・--conformance）は利用者の口を開けない（NEM_SOCKET を与えたときだけ）。
bool isHeadlessLaunch() {
  const std::wstring line = GetCommandLineW();
  return line.find(L"--drive") != std::wstring::npos || line.find(L"--dump-registry") != std::wstring::npos ||
         line.find(L"--conformance") != std::wstring::npos;
}

void openSocket(Editor& ed, const std::shared_ptr<RemoteState>& st) {
  // nem-agent・台本の実行器・登録簿の出力は、NEM_SOCKET があっても口を開かない（ai.md §7）
  if (!ed.config.loadUserFiles) return;
  std::wstring path;
  if (!nem::RemoteServer::socketPathFromEnvironment(path)) {
    if (isSnapshotLaunch() || isHeadlessLaunch()) return;
    if (!ed.optionBool(L"remote-enabled", true)) return;
    path = nem::RemoteServer::defaultSocketPath();
  }
  try {
    auto server = std::make_unique<nem::RemoteServer>(makeHost(ed, st->gate), path);
    server->start();
    st->server = std::move(server);
  } catch (const NemError& x) {
    ed.message(L"外からの口を開けません: " + x.message);  // 起動は止めない（§2.1 の 5）
  }
}

}  // namespace

// 台本の実行器（app/Conformance.cpp・conformance.md の remote の段）: ソケットを通さず口の処理へ 1 行を渡す。中核のスレッドで呼ぶ。
std::string handleRemoteLine(Editor& ed, const std::string& lineUtf8) {
  auto gate = std::make_shared<Gate>();
  nem::RemoteServer server(makeHost(ed, gate), L"");
  return server.handle(lineUtf8);
}

void registerRemoteServer(Editor& ed) {
  auto st = std::make_shared<RemoteState>();
  st->gate->editor = &ed;
  Editor* e = &ed;
  ed.onShutdown.push_back([st] {
    {
      std::lock_guard<std::mutex> g(st->gate->m);
      st->gate->editor = nullptr;
    }
    if (st->server) st->server->stop();
    st->server.reset();
  });
  ed.remoteStatus = [st] { return st->server && st->server->running() ? st->server->path() : std::wstring(); };
  ed.post([e, st] { openSocket(*e, st); });

  // sleep-for の本体（キー・M-x・JS・call-command から呼ぶとき）は、タイマーを回しながら待つ（remote-mcp.md §2.5）。
  // 外の口と M-x ai はここを通らず、中核を止めずに待つ。本体が無いと外の口の一覧に sleep-for が出ない。
  ed.implement(L"sleep-for", [e](const CallContext& c) {
    long long seconds = c.integer(L"seconds", 1);
    seconds = seconds < 0 ? 0 : (seconds > 10 ? 10 : seconds);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    e->dirty = true;
    auto drawn = std::chrono::steady_clock::time_point{};
    while (std::chrono::steady_clock::now() < until) {
      e->runDueTimers(std::chrono::steady_clock::now());
      if (e->js) e->js->runDueTimers();
      for (auto& poll : e->idlePollers) poll();  // nem.generate の完了もタイマーと同じく届ける（js-api §3.11）
      // その間も画面の処理は回す（features §21）。描き直しは 50 ms に 1 回まで
      if (e->redisplay && e->dirty && std::chrono::steady_clock::now() - drawn >= std::chrono::milliseconds(50)) {
        e->redisplay();
        e->dirty = false;
        drawn = std::chrono::steady_clock::now();
      }
      Sleep(10);
    }
    e->dirty = true;
    return Value::null();
  });
}

}  // namespace nem::core
