// NemCore: ミニバッファの本体（concepts.md §9.1。nem.mac Editor.swift の readString・exitMinibuffer と同じ作り）。Win32 に依存しない。
//   ミニバッファは専用のバッファ（" *Minibuf*"）と専用の窓。開いている間はいまのフレームの選んでいる窓になるので、
//   編集のコマンド（C-a・C-k・C-y・M-b・C-_ …）はいつもの経路でこのバッファに効く。補完は MinibufferCompletion.cpp、
//   履歴は MinibufferHistory.cpp。窓の側（NemWin）は 1 行を描くだけで、入力欄は持たない。
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h"

namespace nem {

void Editor::useCoreMinibuffer() {
    askString = [this](const std::wstring& prompt, const std::wstring& history, AskStringHook::Done done, const AskOptions& opts) {
        readString(prompt, history, std::move(done), opts);
    };
    askNumber = [this](const std::wstring& prompt, std::function<void(long long)> done) {
        readString(prompt, L"", [this, done](const std::wstring& s) {
            long long value = 0;
            try { value = std::stoll(s); }
            catch (const std::exception&) { echo(L"数ではありません: " + s); return; }
            done(value);
        });
    };
    confirmMinibuffer = [this]() { confirmCoreMinibuffer(); };
    currentHistoryName = [this]() -> std::optional<std::wstring> {
        if (!minibufferRead_) return std::nullopt;
        return minibufferRead_->history;
    };
    minibufferText = [this]() { return minibufferRead_ ? minibufferBuffer_->text() : std::wstring(); };
    // 補完・履歴が入力を置き換える。ポイントは末尾（nem.mac の setMinibufferText）
    setMinibufferText = [this](const std::wstring& s) {
        if (!minibufferRead_) return;
        minibufferBuffer_->setText(s);
        minibufferBuffer_->setModified(false);
        minibufferBuffer_->setPoint(minibufferBuffer_->size());
        minibufferWindow_->gotoPoint(minibufferBuffer_->size());
        if (minibufferStateChanged) minibufferStateChanged();
    };
    flash = [this](const std::wstring& s) {
        if (!minibufferRead_) return;
        minibufferRead_->note = s;
        if (minibufferStateChanged) minibufferStateChanged();
    };
}

bool Editor::minibufferSelected() const {
    if (minibufferRead_) return &frames_->selectedWindow() == minibufferWindow_.get();
    return minibufferReading();
}

void Editor::readString(const std::wstring& prompt, const std::wstring& history, std::function<void(const std::wstring&)> done,
                        const AskOptions& opts, bool secret, std::function<void()> cancel) {
    if (minibufferRead_) throw NemError(L"Command attempted to use minibuffer while in minibuffer");
    minibufferClosed(); // 前の問いの *Completions* を残さない
    beginAsking(history, opts);
    echo(L"");
    syncPointToWindow();
    Buffer& mb = *minibufferBuffer_;
    mb.setDefaultDirectory(currentBuffer().defaultDirectory()); // 相対のパスは開く前のバッファから解く
    mb.setText(opts.initial);
    mb.setModified(false);
    mb.clearMark();
    mb.markActive = false;
    mb.goalColumn.reset();
    mb.setPoint(mb.size());
    modes.setBufferName(&mb, mb.name());

    MinibufferRead read;
    read.prompt = prompt;
    read.history = history;
    read.secret = secret;
    read.done = std::move(done);
    read.cancel = std::move(cancel);
    read.frame = &frames_->current();
    read.session = ++minibufferSession_;
    minibufferWindow_->gotoPoint(mb.size());
    minibufferWindow_->setStartLine(1);
    read.frame->enterMinibuffer(*minibufferWindow_);
    minibufferRead_ = std::move(read);

    prefix.clear();
    dispatcher.reset();
    lastCommand.clear(); // 開く前の kill や yank に、ミニバッファの編集をつながない
    if (minibufferStateChanged) minibufferStateChanged();
}

std::optional<MinibufferRead> Editor::closeMinibuffer() {
    if (!minibufferRead_) return std::nullopt;
    MinibufferRead read = std::move(*minibufferRead_);
    minibufferRead_.reset();
    syncPointToWindow();
    for (const auto& f : frames_->all()) {
        if (f.get() == read.frame) f->leaveMinibuffer(); // 開く前の窓（無くなっていれば最初の窓）へ
    }
    syncPointFromWindow();
    minibufferBuffer_->setText(L""); // 入力（伏せ字も）と取り消しの記録を残さない
    minibufferBuffer_->setModified(false);
    minibufferBuffer_->clearMark();
    minibufferBuffer_->markActive = false;
    prefix.clear();
    dispatcher.reset();
    lastCommand.clear(); // ミニバッファの中の kill・yank・入力を、戻った先の操作につながない
    echo(L"");
    minibufferClosed(); // 続きの処理より先に *Completions* を片付ける（続きが他の窓に出す物を消さないため）
    if (minibufferStateChanged) minibufferStateChanged();
    return read;
}

void Editor::confirmCoreMinibuffer() {
    if (!minibufferRead_) return;
    const std::wstring input = minibufferBuffer_->text();
    std::optional<MinibufferRead> read = closeMinibuffer();
    if (!read || !read->done) return;
    try { read->done(input); }
    catch (const NemError& e) { echo(e.message); }
}

void Editor::abortMinibuffer() {
    std::optional<MinibufferRead> read = closeMinibuffer();
    if (!read) return;
    echo(L"Quit");
    if (read->cancel) read->cancel();
}

void Editor::clearMinibufferNote() {
    if (minibufferRead_) minibufferRead_->note.clear();
}

void Editor::typeInMinibuffer(const std::wstring& text) {
    try {
        // 空白で補完する問い（コマンド名など）では SPC と ? を補完に使う（keys.md §2.4 の 4）
        if (askingOptions.spaceCompletes && !askingOptions.candidates.empty() && (text == L" " || text == L"?")) {
            registry.run(text == L" " ? L"minibuffer-complete-word" : L"minibuffer-completion-help");
            return;
        }
        registry.run(L"self-insert-command", std::nullopt, text);
    } catch (const NemError& e) {
        prefix.clear();
        echo(e.message);
    }
}

void Editor::withWorkingWindow(const std::function<void()>& fn) {
    if (!minibufferRead_ || !frames_->current().minibufferSelected()) {
        fn();
        return;
    }
    const unsigned long long session = minibufferRead_->session;
    Frame* frame = &frames_->current();
    selectWindow(frame->workingWindow());
    // 同じ読み込みが続いていれば、ミニバッファを選び直す（fn が別の窓を選んでいたら、そこが戻り先になる）
    auto restore = [this, session, frame]() {
        if (!minibufferRead_ || minibufferRead_->session != session || &frames_->current() != frame) return;
        syncPointToWindow();
        frame->reselectMinibuffer();
        syncPointFromWindow();
    };
    try { fn(); }
    catch (...) { restore(); throw; }
    restore();
}

} // namespace nem
