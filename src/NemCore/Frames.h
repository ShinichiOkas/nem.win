// NemCore: フレーム（Emacs の frame = Windows のトップレベル窓 1 つ。features.md §20・台本 10）。Win32 に依存しない。
//   フレームは窓の並び（Layout）と選んでいる窓を持つ。フレームの id は 1 から振り、閉じても振り直さない。
//   Editor にまだ窓・フレームが無いので（2026-11-30）、ここは Frames（フレームの集合）として独立させ、
//   Editor が持つ「バッファの集合（最近使った順）」を Buffer* の列で受け取る。接続点は末尾の「中核に要る API」。
#pragma once

#include "NemCore/Buffer.h"
#include "NemCore/Value.h"
#include "NemCore/Window.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nem {

class Frame {
public:
    // id は Frames が振る（Frames ごとに 1 から。閉じても振り直さない）
    Frame(Buffer& b, int id);

    int id() const { return id_; }
    const Layout& layout() const { return layout_; }
    Window& selectedWindow() const { return *selected_; }
    std::vector<Window*> windows() const { return layout_.windows(); }
    bool contains(const Window* w) const { return layout_.contains(w); }

    // 窓を分ける（選んでいる窓が元のまま、新しい窓を下／右に置く。新しい窓は同じバッファ・同じポイント）。
    //   ミニバッファの窓を選んでいるときは何もしない（nem.mac と同じ）。
    Window& split(bool sideBySide);
    // 並びの中の窓 w を分ける（選んでいる窓は変えない）。
    Window& splitWindow(Window& w, bool sideBySide);
    // 窓を閉じる。最後の 1 つ・ミニバッファの窓なら NemError「Attempt to delete minibuffer or sole ordinary window」。
    // 選んでいた窓を閉じたら、同じ index（末尾なら最後）の窓を選ぶ。
    void deleteWindow(Window& w);
    // 選んでいる窓だけにする（ミニバッファの窓を選んでいるときは、戻り先の窓だけにする）。
    void deleteOtherWindows();
    // count 個先の窓を選ぶ（輪。負は逆）。ミニバッファが開いていれば、その窓も輪の最後に入る（concepts.md §7）。
    void otherWindow(long long count = 1);
    // 窓を選ぶ。ミニバッファの窓から並びの窓へ移ったら、閉じたときの戻り先もその窓になる（concepts.md §7）。
    void selectWindow(Window& w);

    // ---- ミニバッファの窓（Editor が持つ。並び layout には入らない。開いている間だけ付ける） ----
    // 付けて選ぶ。それまで選んでいた窓を戻り先に覚える。
    void enterMinibuffer(Window& mini);
    // 外して戻り先の窓（無くなっていれば最初の窓）を選ぶ。
    void leaveMinibuffer();
    // いま選んでいる窓を戻り先にして、ミニバッファの窓を選び直す。
    void reselectMinibuffer();
    bool minibufferSelected() const { return minibuffer_ && selected_ == minibuffer_; }
    // 作業の窓: ミニバッファの窓を選んでいれば戻り先の窓、それ以外は選んでいる窓。
    Window& workingWindow() const;

private:
    int id_;
    std::vector<std::unique_ptr<Window>> owned_;
    Layout layout_;
    Window* selected_ = nullptr;
    Window* minibuffer_ = nullptr;   // 開いているミニバッファの窓（無ければ nullptr）
    Window* returnWindow_ = nullptr; // ミニバッファを閉じたときに戻る窓（閉じられたら nullptr）
};

// フレームの集合といまのフレーム（C-x 5）。
class Frames {
public:
    // 最初のフレームを 1 つ作る（b を出す）。
    explicit Frames(Buffer& b);

    Frame& current() const { return *current_; }
    const std::vector<std::unique_ptr<Frame>>& all() const { return frames_; }
    size_t count() const { return frames_.size(); }
    // すべてのフレームのすべての窓（バッファを閉じるときに差し替える）。
    std::vector<Window*> allWindows() const;
    Frame* frameOf(const Window* w) const;

    // 新しいフレームを作って選ぶ（b を出す。ポイントは b のポイント）。
    Frame& makeFrame(Buffer& b);
    // 閉じる。最後の 1 つなら NemError「Attempt to delete the sole visible or iconified frame」。
    // いまのフレームを閉じたら同じ index（末尾なら最後）のフレームを選ぶ。
    void deleteFrame(Frame& f);
    void deleteOtherFrames();
    void otherFrame(long long count = 1);
    void selectFrame(Frame& f);

    // いまのフレームの選んでいる窓（＝いまの窓）。
    Window& selectedWindow() const { return current_->selectedWindow(); }

    // バッファ b を出していた窓を、代わりの fallback に替える（kill-buffer の後）。
    void replaceBuffer(Buffer& b, Buffer& fallback);

    // 表示側へ知らせる（NemWin が差し込む。無ければ何もしない）。
    std::function<void(Frame&)> frameCreated;
    std::function<void(Frame&)> frameDeleted;
    std::function<void(Frame&)> frameRaised;

private:
    std::vector<std::unique_ptr<Frame>> frames_;
    Frame* current_ = nullptr;
    int nextFrameId_ = 1; // フレームの id は 1 から振り、閉じても振り直さない（Frames ごと）
};

// ---- コマンドの戻り値（台本 10 の形。Value で返す） ----

// buffer-list: [{name, file, modified, size}]（file は無ければ null。size は書記素の数）。順は渡した列の順（最近使った順）。
Value bufferListValue(const std::vector<Buffer*>& buffers);
// window-list: いまのフレームの窓 [{index, buffer, point, selected}]。
Value windowListValue(const Frame& f);
// frame-list: [{id, buffer, windows, selected}]。
Value frameListValue(const Frames& fs);

// list-buffers の *Buffer List* の本文（features.md §20「 MR Buffer  Size  File」。列の幅は最も長い名前に合わせ、20 字より短くしない）。
//   lineItems に「行番号（1 始まり）→ バッファ名」を返す（RET・f の buffer-menu-this-window が引く）。
std::wstring bufferListText(const std::vector<Buffer*>& buffers, const Buffer* current,
                            std::vector<std::pair<long long, std::wstring>>* lineItems = nullptr);

// 直前に使っていた（いま窓に出していない）バッファ。無ければ current 以外の最近のもの、それも無ければ nullptr。
//   buffers は最近使った順（先頭がいま）。
Buffer* otherBuffer(const std::vector<Buffer*>& buffers, const Frames& fs, const Buffer* current);

} // namespace nem

// ---- 中核に要る API（Editor がこのファイルを使うときの接続点。2026-11-30） ----
// - Editor に `Frames frames` を持たせ、`currentBuffer()` を `frames.selectedWindow().buffer()` に、
//   ポイントを `frames.selectedWindow().point()` に寄せる（concepts.md §7: ポイントは窓ごと）。
// - switchToBuffer: 最近使った順を直してから `frames.selectedWindow().show(b)`。
// - killBuffer: 一覧から外し、*scratch* が無くなれば作り、`frames.replaceBuffer(b, otherBufferFor(b))`。
// - list-buffers: `bufferListText` で *Buffer List* を作り buffer-menu-mode にして「他の窓」に出す（窓が 1 つなら split してから）。
// - 登録簿へ: split-window-below/right・delete-window・delete-other-windows・other-window(count)・window-list・buffer-list・
//   make-frame・delete-frame・delete-other-frames・other-frame(count)・frame-list・find-file-other-frame(path)・
//   switch-to-buffer-other-frame(name)・dired-other-frame(directory)（dired の本体は別の役）。
