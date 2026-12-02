// Inbox（入力の列）。持ち主は役 A（中核）。Shell・JsHost・働き手も push で使う。
#include <condition_variable>
#include <deque>
#include <mutex>

#include "nem/Input.h"

namespace nem::input {

struct Inbox::Impl {
  std::mutex m;
  std::condition_variable cv;
  std::deque<Event> q;
};

Inbox::Inbox() : impl_(std::make_unique<Impl>()) {}
Inbox::~Inbox() = default;

void Inbox::push(Event e) {
  {
    std::lock_guard<std::mutex> g(impl_->m);
    impl_->q.push_back(std::move(e));
  }
  impl_->cv.notify_all();
}

std::optional<Event> Inbox::take(std::optional<std::chrono::steady_clock::time_point> deadline) {
  std::unique_lock<std::mutex> g(impl_->m);
  auto ready = [&] { return !impl_->q.empty(); };
  if (deadline) {
    if (!impl_->cv.wait_until(g, *deadline, ready)) return std::nullopt;
  } else {
    impl_->cv.wait(g, ready);
  }
  Event e = std::move(impl_->q.front());
  impl_->q.pop_front();
  // ドラッグとホイールは、溜まった分を 1 つに束ねる（ad1-commands §8.1・S-84「1 画面の更新に 1 回」）。中核が描画や重い処理で遅れている間に
  // 積まれた、続くドラッグ（同じフレーム・窓・ボタン・修飾）は最後の位置だけ、続くホイール（同じフレーム・窓・修飾）は刻みの合計だけを
  // 処理する。間に別の事象が挟まれば束ねない（順は崩さない）。seq は最後の事象のもの（処理済みの印は遅れない）
  if (auto* m = std::get_if<MouseEvent>(&e); m && (m->kind == MouseEvent::Kind::Drag || m->kind == MouseEvent::Kind::Wheel)) {
    while (!impl_->q.empty()) {
      auto* n = std::get_if<MouseEvent>(&impl_->q.front());
      if (!n || n->kind != m->kind || n->frame.v != m->frame.v || n->window.v != m->window.v || n->modifiers != m->modifiers) break;
      if (m->kind == MouseEvent::Kind::Drag && n->button != m->button) break;
      const int total = m->wheelDelta + n->wheelDelta;
      *m = std::move(*n);
      m->wheelDelta = m->kind == MouseEvent::Kind::Wheel ? total : 0;
      impl_->q.pop_front();
    }
  }
  return e;
}

std::optional<JsInbound> Inbox::takeJs(std::optional<std::chrono::steady_clock::time_point> deadline) {
  std::unique_lock<std::mutex> g(impl_->m);
  auto find = [&] {
    for (auto it = impl_->q.begin(); it != impl_->q.end(); ++it)
      if (std::holds_alternative<JsInbound>(*it)) return it;
    return impl_->q.end();
  };
  auto ready = [&] { return find() != impl_->q.end(); };
  if (deadline) {
    if (!impl_->cv.wait_until(g, *deadline, ready)) return std::nullopt;
  } else {
    impl_->cv.wait(g, ready);
  }
  auto it = find();
  JsInbound r = std::move(std::get<JsInbound>(*it));
  impl_->q.erase(it);
  return r;
}

std::optional<Seq> Inbox::takeKeyIf(const std::function<bool(const std::wstring&)>& isQuit) {
  std::lock_guard<std::mutex> g(impl_->m);
  for (auto it = impl_->q.begin(); it != impl_->q.end(); ++it) {
    const KeyEvent* k = std::get_if<KeyEvent>(&*it);
    if (k && isQuit(k->key)) {
      const Seq seq = k->seq;
      impl_->q.erase(it);
      return seq;
    }
  }
  return std::nullopt;
}

std::optional<ResizeEvent> Inbox::takeInitialSize() {
  std::lock_guard<std::mutex> g(impl_->m);
  std::optional<ResizeEvent> r;
  for (auto it = impl_->q.begin(); it != impl_->q.end();) {
    const ResizeEvent* e = std::get_if<ResizeEvent>(&*it);
    if (e && e->frame.v == 0) {
      r = *e;
      it = impl_->q.erase(it);
    } else {
      ++it;
    }
  }
  return r;
}

}  // namespace nem::input
