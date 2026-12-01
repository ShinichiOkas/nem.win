// 中核のアクター。1 つのスレッドで Inbox の事象を 1 つずつ処理し、処理のたびに描画の写しを出す。
#include "Core.h"

#include <windows.h>

#include <thread>

#include "NemApi.h"
#include "nem/core/Persist.h"
#include "nem/StartupTrace.h"

namespace nem::core {

void setupRegistry(Editor& ed);
void enforceRegistryDeclarations(Editor& ed);

struct Core::Impl {
  view::SnapshotSink& sink;
  js::JsHost& host;
  const js::Clock& clock;
  input::Inbox inbox;
  Editor editor;
  std::unique_ptr<NemApi> api;
  std::unique_ptr<js::JsPort> port;
  std::thread thread;
  bool quit = false;
  bool built = false;
  std::optional<Status> hostStarted;  // 先に始めた立ち上げ（prestartJs）の結果

  Impl(view::SnapshotSink& s, js::JsHost& h, const js::Clock& c) : sink(s), host(h), clock(c) {}

  void build(const EditorConfig& config) {
    if (built) return;
    built = true;
    editor.config = config;
    editor.inbox = &inbox;
    setupRegistry(editor);
    auto highlighter = makeSyntaxHighlighter();
    SyntaxHighlighter* syntax = highlighter.get();
    editor.setHighlighter(std::move(highlighter));
    api = makeNemApi(editor, syntax);
    registerAllFeatures(editor);
    api->registerJsCommands();
    enforceRegistryDeclarations(editor);
    editor.makeFrame();
  }

  void publish() {
    if (!editor.dirty) return;
    editor.dirty = false;
    sink.publish(editor.buildSnapshot());
  }

  // 本体の中で待つ間の描き直し。いま処理中の入力は「処理済み」に数えない（終わった後にもう一度出す）
  void publishWhileBusy() {
    if (!editor.dirty) return;
    const auto seq = editor.processedSeq;
    if (seq > 0) editor.processedSeq = seq - 1;
    publish();
    editor.processedSeq = seq;
    editor.dirty = true;
  }

  void handle(input::Event& ev) {
    std::visit(
        [&](auto& x) {
          using T = std::decay_t<decltype(x)>;
          if constexpr (std::is_same_v<T, input::KeyEvent>) {
            editor.processedSeq = x.seq;
            editor.selectFrame(x.frame);
            editor.handleKey(x.key);
          } else if constexpr (std::is_same_v<T, input::TextEvent>) {
            editor.processedSeq = x.seq;
            editor.selectFrame(x.frame);
            editor.handleText(x.text);
          } else if constexpr (std::is_same_v<T, input::MouseEvent>) {
            editor.processedSeq = x.seq;
            editor.handleMouse(x);
          } else if constexpr (std::is_same_v<T, input::ResizeEvent>) {
            editor.processedSeq = x.seq;
            editor.handleResize(x);
          } else if constexpr (std::is_same_v<T, input::FocusEvent>) {
            editor.processedSeq = x.seq;
            if (x.active) editor.selectFrame(x.frame);
          } else if constexpr (std::is_same_v<T, input::FrameClosed>) {
            editor.processedSeq = x.seq;
            // もう無いフレームの通知（閉じるボタンを続けて押した）は捨てる。ほかのフレームがあるのに終了へ進まない
            bool exists = false;
            for (Frame* f : editor.frameList()) exists = exists || f->id == x.frame;
            if (exists && !editor.deleteFrame(x.frame)) {
              // 問いの前に対話（検索・置換・ミニバッファ）を終える。残すと、答えの y が置換の応答になって本文が変わる
              editor.leaveTransientInput();
              editor.runCommand(L"save-buffers-kill-terminal");
            }
          } else if constexpr (std::is_same_v<T, input::ThemeEvent>) {
            editor.processedSeq = x.seq;
            editor.setDark(x.dark);
          } else if constexpr (std::is_same_v<T, input::NoticeEvent>) {
            editor.processedSeq = x.seq;
            editor.message(x.text);
          } else if constexpr (std::is_same_v<T, input::OsRequestEvent>) {
            editor.processedSeq = x.seq;
            editor.selectFrame(x.frame);
            Buffer* b = editor.buffer(editor.selectedWindow().buffer);
            std::optional<std::pair<Pos, Pos>> region;
            if (b && b->markActive) region = b->region();
            if (!region || region->first >= region->second) {
              if (x.kind == input::OsRequestEvent::Kind::ShareRegion) editor.message(L"共有する範囲がありません（C-SPC で選ぶ）");
            } else {
              const std::wstring text = b->substring(region->first, region->second);
              if (x.kind == input::OsRequestEvent::Kind::DragRegion) {
                if (editor.platform.dragText) editor.platform.dragText(x.frame, text);
              } else if (editor.platform.shareText) {
                editor.platform.shareText(x.frame, b->name, text);
              }
            }
          } else if constexpr (std::is_same_v<T, input::CommandEvent>) {
            editor.processedSeq = x.seq;
            editor.selectFrame(x.frame);
            if (x.name == L"save-buffers-kill-terminal") editor.leaveTransientInput();  // メニューの終了も閉じるボタンと同じ
            if (x.interactive && (!x.args.isObject() || x.args.object.empty())) {
              editor.runCommand(x.name);
            } else {
              editor.call(x.name, x.args.isObject() ? x.args : Value::obj());
            }
          } else if constexpr (std::is_same_v<T, input::JsInbound>) {
            if (editor.js) editor.js->handleOutside(x);
          } else if constexpr (std::is_same_v<T, input::WorkerDone>) {
            if (x.task == 0 && x.payload) (*std::static_pointer_cast<std::function<void()>>(x.payload))();
          } else if constexpr (std::is_same_v<T, input::RemoteRequest>) {
            if (editor.remoteHandler) editor.remoteHandler(x);
          } else if constexpr (std::is_same_v<T, input::Quit>) {
            quit = true;
          }
        },
        ev);
    editor.dirty = true;
  }

  void guard(const std::function<void()>& f) {
    try {
      f();
    } catch (const NemError& e) {
      editor.message(e.message);
      editor.beep();
    } catch (const std::exception& e) {
      editor.message(utf8ToWide(e.what()));
      editor.beep();
    }
  }

  // JS の場（WebView2 の worker）を立ち上げる。立ち上がらなくても中核は動く。
  Status startHost() {
    js::JsHostConfig c;  // ユーザーデータは既定（%LOCALAPPDATA%\nem\WebView2-host。~/.nem ではない）
    return host.start(c, inbox);
  }

  void startJs() {
    const Status s = hostStarted ? *hostStarted : startHost();
    if (!s.isOk()) {
      editor.message(s.message);
      return;
    }
    port = std::make_unique<js::JsPort>(host, inbox, *api, clock);
    editor.js = port.get();
  }

  void run() {
    SetThreadDescription(GetCurrentThread(), L"nem-core");
    editor.redisplay = [this] { publishWhileBusy(); };
    publish();
    startupTrace("core.run");
    if (editor.config.loadStartup) guard([&] { startJs(); });
    // 画面があれば、init.js も実の窓の大きさで走らせる（nem.mac は窓を作ってから読み込む）。仮の 22 行のままだと、
    // init.js で開いて分けた窓の先頭が、最初の描画でずれる
    if (auto size = inbox.takeInitialSize()) {
      size->frame = editor.currentFrame().id;
      guard([&] { editor.handleResize(*size); });
    }
    guard([&] { editor.startup(); });
    startupTrace("core.ready");
    editor.dirty = true;
    publish();
    while (!quit && !editor.exitRequested()) {
      std::optional<std::chrono::steady_clock::time_point> deadline = editor.nextTimer();
      if (editor.js) {
        const auto d = editor.js->nextDeadline();
        if (d && (!deadline || *d < *deadline)) deadline = d;
      }
      auto ev = inbox.take(deadline);
      if (ev) guard([&] { handle(*ev); });
      guard([&] { editor.runDueTimers(std::chrono::steady_clock::now()); });
      if (editor.js) {
        const auto d = editor.js->nextDeadline();
        if (d && *d <= clock.now()) {
          guard([&] { editor.js->runDueTimers(); });
          editor.dirty = true;
        }
      }
      publish();
    }
    for (auto& f : editor.onShutdown) guard(f);
    editor.js = nullptr;
    port.reset();
    editor.requestExit();
    editor.dirty = true;
    publish();
  }
};

Core::Core(view::SnapshotSink& sink, js::JsHost& host, const js::Clock& clock) : impl_(std::make_unique<Impl>(sink, host, clock)) {}
Core::~Core() = default;
input::Inbox& Core::inbox() { return impl_->inbox; }
Editor& Core::editor() { return impl_->editor; }
void Core::configure(const EditorConfig& config) { impl_->build(config); }

void Core::prestartJs() {
  if (!impl_->hostStarted) impl_->hostStarted = impl_->startHost();
}

Status Core::start() {
  impl_->build(impl_->editor.config);
  impl_->thread = std::thread([this] { impl_->run(); });
  return Status::ok();
}
void Core::join() {
  if (impl_->thread.joinable()) impl_->thread.join();
}

Result<Value> Core::callCommand(std::wstring_view name, const Value& args) {
  impl_->build(impl_->editor.config);
  Result<Value> r;
  try {
    r.value = impl_->editor.call(std::wstring(name), args);
  } catch (const NemError& e) {
    r.status = Status::error(e.message);
  }
  return r;
}

}  // namespace nem::core
