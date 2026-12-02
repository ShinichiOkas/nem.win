// 窓・OS の事象が呼ぶコマンド（AD-1・ad1-commands §8.1）。窓の層（Shell・OS 連携・マウス）は事象を名前付きコマンドに引いて呼ぶだけで、
// バッファ・窓・領域を直接変えない。本体はここ。引数の宣言と doc は registry.json（docs/spec/generated）で登録済み。
//   マウス: 事象名（<down-mouse-1> など）→ コマンドの割り当ては bindings.js の宣言（keymaps.global）。事象の持ち物（window・position・start・
//   click-count・rows・columns）は、Editor::handleEvent が引数に解決して渡す（AD-2: 解決済みの引数）。rec: false（位置・窓の id は再生で安定しない）。
#include "../../core/Display.h"
#include "../../core/Words.h"
#include "nem/core/Editor.h"

namespace nem::core {

namespace {

// 引数 window の窓（省略は選んでいる窓）。無い窓は誤り
Window& windowArg(Editor& e, const CallContext& c) {
  if (!c.has(L"window")) return e.selectedWindow();
  Window* w = e.window(WindowId{static_cast<std::uint32_t>(c.integer(L"window"))});
  if (!w) throw NemError(L"No such window: " + std::to_wstring(c.integer(L"window")));
  return *w;
}

// window 0 はミニバッファの窓
bool isMinibufferWindow(const CallContext& c) { return c.has(L"window") && c.integer(L"window") == 0; }

// ミニバッファの入力を押した: ポイントを置いて、ミニバッファの窓を選ぶ（W-30。開いていなければ何もしない）
Value clickInMinibuffer(Editor& e, Pos position) {
  if (!e.minibufferActive()) return Value::null();
  e.selectMinibuffer();
  Buffer& m = e.current();
  m.setPoint(position);
  m.markActive = false;
  return Value::integer(m.point());
}

// 2 回押し: 押した所の語（forward-word と同じ語の定義）、3 回押し: 押した行（改行を含む）を領域にする
void selectByClicks(Buffer& b, Pos position, long long clicks) {
  Pos from = position, to = position;
  if (clicks == 2) {
    auto isWord = [&](Pos p) { return p >= 0 && p < b.size() && wordChar(b.substring(p, p + 1)); };
    const Pos at = isWord(position) ? position : (isWord(position - 1) ? position - 1 : -1);
    if (at >= 0) {
      to = wordForward(b, at);
      from = wordBackward(b, to);
    }
  } else {
    const LineNo line = b.text.lineOf(position);
    from = b.text.lineStart(line);
    to = line + 1 < b.text.lineCount() ? b.text.lineStart(line + 1) : b.text.lineEnd(line);
  }
  if (from < to) {
    b.setMark(from);
    b.markActive = true;
    b.setPoint(to);
  }
}

}  // namespace

void registerEventCommands(Editor& ed) {
  Editor* e = &ed;
  // 範囲の中を押した（mouse-drag-and-drop-region が真のとき）: 引いて離すまで範囲を覚える（S-33）
  auto dndSource = std::make_shared<std::optional<std::pair<Pos, Pos>>>();

  // メニューの共有（領域の文字を OS の共有の画面へ）。範囲が無ければ知らせる
  ed.implement(L"share-region", [e](const CallContext&) {
    Buffer& b = e->working();
    std::optional<std::pair<Pos, Pos>> region;
    if (b.markActive) region = b.region();
    if (!region || region->first >= region->second) {
      e->message(L"共有する範囲がありません（C-SPC で選ぶ）");
      return Value::null();
    }
    if (e->platform.shareText) e->platform.shareText(e->currentFrame().id, b.name, b.substring(region->first, region->second));
    return Value::null();
  });

  // 領域の中を左ボタンで押して引いた: 領域の文字を OS のドラッグで外へ出す
  ed.implement(L"drag-region", [e](const CallContext&) {
    Buffer& b = e->working();
    std::optional<std::pair<Pos, Pos>> region;
    if (b.markActive) region = b.region();
    if (region && region->first < region->second && e->platform.dragText)
      e->platform.dragText(e->currentFrame().id, b.substring(region->first, region->second));
    return Value::null();
  });

  // ---------------------------------------------------------------- マウス（<down-mouse-1> など。割り当ては bindings.js）

  // 押した: 窓を選び、ポイントを置き、マークを外す。2・3 回押しは語・行を選ぶ（引き始めの位置は事象の持ち物 start）
  ed.implement(L"mouse-drag-region", [e, dndSource](const CallContext& c) -> Value {
    const Pos position = c.integer(L"position");
    if (isMinibufferWindow(c)) return clickInMinibuffer(*e, position);
    Window& w = windowArg(*e, c);
    Buffer* b = e->buffer(w.buffer);
    if (!b) return Value::null();
    if (e->minibufferActive()) e->leaveMinibuffer(w.id);  // 開いている間に押した窓は選べる（concepts.md §7）
    e->selectWindow(w.id);
    dndSource->reset();
    const long long clicks = c.integer(L"click-count", 1);
    if (clicks == 1 && e->optionBool(L"mouse-drag-and-drop-region") && b->markActive) {
      const auto r = b->region();
      if (r && position >= r->first && position < r->second) {  // 範囲の中: 範囲を消さずに覚える（引けば動かす。動かずに離せば mouse-set-point が外す）
        *dndSource = r;
        return Value::integer(b->point());
      }
    }
    b->markActive = false;
    b->setPoint(position);
    if (clicks >= 2) selectByClicks(*b, position, clicks);
    e->message(L"");
    return Value::integer(b->point());
  });

  // 動かずに離した: ポイントをその位置へ（窓を選ぶ）
  ed.implement(L"mouse-set-point", [e, dndSource](const CallContext& c) -> Value {
    const Pos position = c.integer(L"position");
    if (isMinibufferWindow(c)) return clickInMinibuffer(*e, position);
    if (e->minibufferSelected()) return Value::null();  // ミニバッファを選んでいる間の離した事象は窓へ移さない
    Window& w = windowArg(*e, c);
    Buffer* b = e->buffer(w.buffer);
    if (!b) return Value::null();
    e->selectWindow(w.id);
    if (dndSource->has_value()) {  // 範囲の中を押して動かずに離した: 範囲を外す（Emacs と同じ）
      dndSource->reset();
      b->markActive = false;
    }
    b->setPoint(position);
    return Value::integer(b->point());
  });

  // 範囲の文字を position へ動かす（挿入してから元を消す。範囲は動かした文字に移る）
  ed.implement(L"mouse-drag-and-drop-region", [e](const CallContext& c) -> Value {
    Window& w = windowArg(*e, c);
    Buffer* b = e->buffer(w.buffer);
    if (!b || !b->markActive) return Value::null();
    const auto r = b->region();
    const Pos position = std::max<Pos>(0, std::min<Pos>(c.integer(L"position"), b->size()));
    if (!r || r->first >= r->second || (position >= r->first && position < r->second)) return Value::null();
    const std::wstring moved = b->substring(r->first, r->second);
    const Pos length = r->second - r->first;
    Pos start;
    if (position >= r->second) {
      b->insert(position, moved);
      b->erase(r->first, r->second);
      start = position - length;
    } else {
      b->erase(r->first, r->second);
      b->insert(position, moved);
      start = position;
    }
    b->setMark(start);
    b->markActive = true;
    b->setPoint(start + length);
    return Value::integer(start);
  });

  // 押したまま動いた・動いてから離した: 引き始め start から今の位置 position までを領域にする（選んでいる窓の中だけ）
  ed.implement(L"mouse-set-region", [e, dndSource](const CallContext& c) -> Value {
    if (isMinibufferWindow(c) || e->minibufferSelected()) return Value::null();
    Window& w = windowArg(*e, c);
    if (!(w.id == e->selectedWindow().id)) return Value::null();
    Buffer* b = e->buffer(w.buffer);
    if (!b) return Value::null();
    if (dndSource->has_value()) {  // 範囲を引いている: 動いている間は何もせず、離したとき（<drag-mouse-1>）に動かす
      if (e->lastCommandEvent() != L"<drag-mouse-1>") return Value::null();
      dndSource->reset();
      Value args = Value::obj();
      args.set(L"position", Value::integer(c.integer(L"position")));
      return e->call(L"mouse-drag-and-drop-region", args);
    }
    const Pos start = c.integer(L"start"), position = c.integer(L"position");
    if (start == position) return Value::null();
    b->setMark(start);
    b->markActive = true;
    b->setPoint(position);
    return Value::integer(b->point());
  });

  // モードライン・左でないボタンを押した: 窓を選ぶだけ（ミニバッファが開いていればそこから出る）
  ed.implement(L"mouse-select-window", [e](const CallContext& c) {
    if (isMinibufferWindow(c)) return Value::null();
    Window& w = windowArg(*e, c);
    if (e->minibufferActive()) e->leaveMinibuffer(w.id);
    e->selectWindow(w.id);
    return Value::null();
  });

  // ホイール: rows（表示行。負は前・上へ）か columns（桁。手の横スクロール）。窓を選ばない（見ている窓を動かす）。display.md §8
  ed.implement(L"mwheel-scroll", [e](const CallContext& c) {
    Window& w = windowArg(*e, c);
    Buffer* b = e->buffer(w.buffer);
    if (!b) return Value::null();
    const Pos p = e->windowPoint(w);
    if (c.has(L"columns")) {
      scrollColumns(*e, w, *b, p, c.integer(L"columns"));
    } else {  // 縦は表示行の単位。ポイントは窓の中へ寄せる
      const Pos to = scrollRows(*e, w, *b, p, c.integer(L"rows", 3));
      if (to != p) e->setWindowPoint(w, to);
    }
    return Value::null();
  });
}

}  // namespace nem::core
