// NemCore: マウスの操作が中核でする事（nem.mac FrameView.swift の mouseDown・mouseUp・scrollWheel）。Win32 に依存しない。
//   画面の点がどの窓のどの位置かは窓の側が決めて渡す（NemWin の ViewModel: hitFrame・positionAtCell）。
//   端末の char モードは、アプリがマウスを求めていればアプリへ送り、求めていなければポイントを動かさない。
//   端末の操作は指している窓の端末へ直接送る（nem.mac はいまのバッファのコマンドを通すので、選んでいない窓の
//   ホイールが届かない。nem.win は指している窓に効かせる）。
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h"
#include "NemCore/TerminalSession.h"

#include <algorithm>
#include <cstdlib>

namespace nem {

namespace {

// 窓の端末がキーを端末へ送る状態（char モード・子が動いている）ならその端末。
TerminalBuffer* charModeTerminal(TerminalHost& host, const Window& w) {
    TerminalBuffer* t = host.find(&w.buffer());
    if (!t || t->exited() || t->session().inputMode() != TerminalSession::InputMode::Char) return nullptr;
    return t;
}

// 窓の本文の画面の行・桁を、端末の画面の行・桁にした事象。履歴の行を指していれば行は負（送る側が 0 に丸める）。
TermMouseEvent terminalEvent(TermMouseEvent::Type type, const Window& w, const TerminalBuffer& t, const MousePoint& at,
                             int button, const MouseModifiers& mods) {
    TermMouseEvent e;
    e.type = type;
    e.col = static_cast<int>(at.column);
    e.row = static_cast<int>(w.startLine() - 1 + at.row - t.scrollbackLines());
    e.button = button;
    e.shift = mods.shift;
    e.meta = mods.meta;
    e.control = mods.control;
    return e;
}

} // namespace

void Editor::selectWindowByMouse(Window& w) {
    clearMinibufferNote();
    if (&frames_->selectedWindow() == &w) return;
    endSearchInteraction(); // 検索・置換はいまの窓のバッファに対するもの。窓を替える前に終える
    dispatcher.reset();
    lastCommand.clear(); // 前の kill や yank に、移った先の操作をつながない
    selectWindow(w);
    if (minibufferStateChanged) minibufferStateChanged(); // ミニバッファへの出入りで IME の開閉が替わる
}

bool Editor::mousePress(Window& w, const std::optional<MousePoint>& at, int button, const MouseModifiers& mods) {
    if (!frames_->current().contains(&w)) return false;
    selectWindowByMouse(w);
    if (!at) return false; // モードライン
    if (terminalHost_) {
        if (TerminalBuffer* t = charModeTerminal(*terminalHost_, w)) {
            // char モードの画面はカーソルに縛られるので、アプリが求めていなくてもポイントは動かさない
            return t->session().sendMouse(terminalEvent(TermMouseEvent::Press, w, *t, *at, button, mods));
        }
    }
    if (button != 0) return false;
    endSearchInteraction();
    dispatcher.reset();
    Buffer& b = w.buffer();
    b.markActive = false;
    b.goalColumn.reset();
    b.setPoint(at->position);
    syncPointToWindow();
    lastCommand.clear();
    lastYank.reset();
    return false;
}

void Editor::mouseRelease(Window& w, const MousePoint& at, int button, const MouseModifiers& mods) {
    if (!terminalHost_) return;
    if (TerminalBuffer* t = charModeTerminal(*terminalHost_, w))
        t->session().sendMouse(terminalEvent(TermMouseEvent::Release, w, *t, at, button, mods));
}

void Editor::mouseClickMinibuffer(size_t inputOffset) {
    if (!minibufferRead_ || minibufferRead_->frame != &frames_->current()) return;
    clearMinibufferNote();
    if (!minibufferSelected()) {
        endSearchInteraction();
        syncPointToWindow();
        frames_->current().reselectMinibuffer();
        syncPointFromWindow();
    }
    Buffer& b = *minibufferBuffer_;
    b.markActive = false;
    b.goalColumn.reset();
    b.setPoint(b.graphemePosition(std::min(inputOffset, b.text().size())));
    syncPointToWindow();
    dispatcher.reset();
    lastCommand.clear();
    if (minibufferStateChanged) minibufferStateChanged();
}

void Editor::mouseWheel(Window& w, const MousePoint& at, long long lines, const MouseModifiers& mods) {
    if (lines == 0 || !frames_->frameOf(&w)) return; // 選んでいないフレームの窓も、指していれば送る
    if (terminalHost_) {
        if (TerminalBuffer* t = charModeTerminal(*terminalHost_, w)) {
            const bool up = lines < 0;
            const long long times = std::min<long long>(std::llabs(lines), 10);
            const TermMouseEvent e = terminalEvent(up ? TermMouseEvent::WheelUp : TermMouseEvent::WheelDown, w, *t, at, 0, mods);
            if (t->session().sendMouse(e)) { // アプリがマウスを求めている
                for (long long i = 1; i < times; ++i) t->session().sendMouse(e);
                return;
            }
            if (t->session().snapshot().altScreen) { // 代替画面（less・vim など）では上下の矢印として送る
                for (long long i = 0; i < times; ++i) t->session().sendKey(up ? L"<up>" : L"<down>");
                return;
            }
        }
    }
    syncPointToWindow();
    const long long before = w.point();
    w.scrollByLines(lines); // 見えなくなるときはポイントが付いて来る
    const bool moved = w.point() != before;
    syncPointFromWindow();
    if (moved && &w == &frames_->selectedWindow()) {
        currentBuffer().goalColumn.reset();
        lastCommand.clear();
    }
}

} // namespace nem
