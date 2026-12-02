// 中核のアクター。1 つのスレッドで Inbox の事象を 1 つずつ処理し、処理のたびに描画の写しを出す。
#include "Core.h"

#include <windows.h>

#include <algorithm>
#include <thread>

#include "NemApi.h"
#include "nem/core/KeyName.h"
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
            // マウスは「事象名＋事象の持ち物」に翻訳して、キー事象と同じキーマップ引きでコマンドを呼ぶ（AD-1。ad1-commands §8.1）
            if (auto ev = editor.mouseEvent(x)) {
              // 束ねたホイール（Inbox::take）の刻みの数。端末のアプリへ送る事象は 1 刻みずつなので、刻みの数だけ送る
              const int repeat = x.kind == input::MouseEvent::Kind::Wheel && ev->context.get(L"event") ? std::max(1, std::abs(x.wheelDelta) / 120) : 1;
              for (int i = 0; i < repeat; ++i) editor.handleEvent(*ev);
            } else {
              editor.dirty = true;
            }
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
            // 閉じる → delete-frame {frame}。最後の 1 つなら save-buffers-kill-terminal（終了の問いを含む）。どちらも名前で呼ぶ（AD-1。ad1-commands §8.1）
            if (exists) {
              if (editor.frameList().size() > 1) editor.call(L"delete-frame", Value::obj({{L"frame", Value::integer(x.frame.v)}}));
              else editor.runCommand(L"save-buffers-kill-terminal");
            }
          } else if constexpr (std::is_same_v<T, input::ThemeEvent>) {
            editor.processedSeq = x.seq;
            editor.setDark(x.dark);
          } else if constexpr (std::is_same_v<T, input::NoticeEvent>) {
            editor.processedSeq = x.seq;
            editor.message(x.text);
          } else if constexpr (std::is_same_v<T, input::CommandEvent>) {
            editor.processedSeq = x.seq;
            editor.selectFrame(x.frame);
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
    // JS の答えを待つ間の C-g（keyboard-quit）の検出（S-28）。打たれていれば取り出して、走っている JS を打ち切らせる
    port->setInterruptPoll([this] { return takeQuitKey(); });
  }

  // 待っているキーの列に C-g（keyboard-quit に当たるキー）があれば取り出して真（JS の答えを待つ間・同期の grep の待ち。S-28・S-29）
  bool takeQuitKey() {
    const auto seq = inbox.takeKeyIf([](const std::wstring& k) { return key::isQuitKey(k); });
    if (!seq) return false;
    editor.processedSeq = std::max(editor.processedSeq, *seq);  // 取り出した C-g も処理済みに数える（写しの processedSeq を待つ側が止まらないように）
    return true;
  }

  void run() {
    SetThreadDescription(GetCurrentThread(), L"nem-core");
    editor.redisplay = [this] { publishWhileBusy(); };
    editor.quitKeyPoll = [this] { return takeQuitKey(); };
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
      if (editor.js) guard([&] { editor.recoverJs(); });  // JS が時間切れ・C-g の中断で使えなくなっていたら、読み直して回復する（S-28）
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
