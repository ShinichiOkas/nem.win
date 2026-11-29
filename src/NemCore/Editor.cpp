// NemCore: Editor の実装（concepts.md §2.3〜§2.5・§4.3・§5・§6.1・§12、commands.md §5.2）。
#include "NemCore/Editor.h"

#include <algorithm>

namespace nem {

namespace {

// §4.3 の 2・3: 本文が変わらなくても領域が無効になるコマンド。
bool deactivatesMark(const std::wstring& name) {
    static const wchar_t* names[] = {
        L"self-insert-command", L"newline", L"delete-char", L"delete-backward-char", L"yank", L"insert",
        L"kill-line", L"kill-word", L"backward-kill-word", L"undo", L"open-line", L"delete-region",
        L"kill-region", L"kill-ring-save", L"copy-to-register", L"keyboard-quit",
    };
    for (const wchar_t* n : names) if (name == n) return true;
    return false;
}

// §6.1 の例外: 直前のコマンドが同じ名前なら取り消しの区切りを入れない。
bool mergesUndo(const std::wstring& name) {
    return name == L"self-insert-command" || name == L"delete-char" || name == L"delete-backward-char";
}

} // namespace

Editor::Editor() {
    auto scratch = std::make_unique<Buffer>(L"*scratch*");
    current_ = scratch.get();
    buffers_.push_back(std::move(scratch));
    installHooks();
    // 登録簿: まず Survival Card の全部を未実装で載せ、台本 01〜06 のコマンドを本実装で置き換える（同じ名前は後が勝つ）。
    registerSurvivalCommands(registry);
    registerBuiltins(*this);
}

void Editor::installHooks() {
    // 2: 読み取り専用（書き換えるコマンドだけ見る。見張りを外している間は拒まない）
    registry.hooks.readOnlyBufferName = [this]() -> std::optional<std::wstring> {
        if (inhibitReadOnly > 0) return std::nullopt;
        if (currentBuffer().readOnly()) return currentBuffer().name();
        return std::nullopt;
    };
    // 3: 取り消しの区切り（連続入力の結合を除く）。いちばん外側なら本文の写しも取る（6 で比べる）。
    registry.hooks.undoBoundary = [this](const std::wstring& name) {
        if (registry.depth() == 0) {
            textBeforeCommand = currentBuffer().text();
            thisCommand = name;
        }
        if (mergesUndo(name) && lastCommand == name && registry.depth() == 0) return;
        currentBuffer().undoBoundary();
    };
    // 6: 本体の後。本文が変わっていれば領域を無効に（§4.3 の 1）。一覧のコマンドは変わらなくても無効に（2・3）。
    registry.hooks.afterBody = [this](const std::wstring& name) {
        if (registry.depth() != 0) return;
        Buffer& b = currentBuffer();
        bool changed = (b.text() != textBeforeCommand);
        if (changed && name != L"set-mark-command" && name != L"exchange-point-and-mark" &&
            b.majorMode != L"terminal-mode") {
            b.markActive = false;
        }
        if (deactivatesMark(name)) b.markActive = false;
        // 上下移動以外のコマンドで goal column を忘れる（§3.3）
        if (name != L"next-line" && name != L"previous-line") b.goalColumn.reset();
    };
    // 7: 直前のコマンド（いちばん外側だけ。keyboard-quit・universal-argument 系は Command 側で除く）
    registry.hooks.setLastCommand = [this](const std::wstring& name) {
        lastCommand = name;
        thisCommand.clear();
    };
    // 6.2 の 1: run で前置引数を count へ（使ったら消す）
    registry.hooks.prefixArgument = [this]() -> std::optional<long long> {
        if (!prefix.present()) return std::nullopt;
        long long v = prefix.numeric();
        prefix.clear();
        return v;
    };
}

// ---- バッファの集合 ----

Buffer* Editor::findBuffer(const std::wstring& name) {
    for (auto& b : buffers_) if (b->name() == name) return b.get();
    return nullptr;
}

Buffer& Editor::getOrCreateBuffer(const std::wstring& name) {
    if (Buffer* b = findBuffer(name)) return *b;
    auto nb = std::make_unique<Buffer>(name);
    nb->setDefaultDirectory(currentBuffer().defaultDirectory()); // §2.8: 使っているバッファのディレクトリを受け継ぐ
    Buffer* raw = nb.get();
    buffers_.push_back(std::move(nb));
    return *raw;
}

Buffer& Editor::switchToBuffer(const std::wstring& name) {
    auto it = std::find_if(buffers_.begin(), buffers_.end(),
                           [&](const std::unique_ptr<Buffer>& b) { return b->name() == name; });
    if (it == buffers_.end()) throw NemError(L"No such buffer: " + name);
    std::unique_ptr<Buffer> b = std::move(*it);
    buffers_.erase(it);
    current_ = b.get();
    buffers_.insert(buffers_.begin(), std::move(b)); // 最近使った順の先頭へ（§2.4）
    return *current_;
}

void Editor::killBuffer(const std::wstring& name) {
    auto it = std::find_if(buffers_.begin(), buffers_.end(),
                           [&](const std::unique_ptr<Buffer>& b) { return b->name() == name; });
    if (it == buffers_.end()) throw NemError(L"No such buffer: " + name);
    bool wasCurrent = (it->get() == current_);
    buffers_.erase(it);
    if (buffers_.empty()) {
        buffers_.push_back(std::make_unique<Buffer>(L"*scratch*")); // §2.5: *scratch* が無くなれば作る
    }
    if (wasCurrent) current_ = buffers_.front().get();
}

std::vector<Buffer*> Editor::buffers() {
    std::vector<Buffer*> out;
    out.reserve(buffers_.size());
    for (auto& b : buffers_) out.push_back(b.get());
    return out;
}

// ---- kill ring ----

bool Editor::lastCommandWasKill() const {
    return lastCommand == L"kill-line" || lastCommand == L"kill-region" ||
           lastCommand == L"kill-word" || lastCommand == L"backward-kill-word";
}

void Editor::kill(const std::wstring& text, bool prepend, bool forceAppend) {
    if ((forceAppend || lastCommandWasKill()) && !killRing_.empty()) {
        if (prepend) killRing_.back() = text + killRing_.back();   // backward-kill-word は前へつなぐ（§5.1）
        else killRing_.back() = killRing_.back() + text;
    } else {
        killRing_.push_back(text);
        while (killRing_.size() > kKillRingMax) killRing_.pop_front();
    }
    yankIndex = 0;
    lastClipboard_ = killRing_.back();
    if (clipboardWrite) clipboardWrite(killRing_.back()); // 最新の要素の全体を書く（§5.3）
}

std::optional<std::wstring> Editor::killRingEntry(long long back) const {
    if (killRing_.empty()) return std::nullopt;
    long long n = static_cast<long long>(killRing_.size());
    long long idx = ((back % n) + n) % n; // 輪
    return killRing_[static_cast<size_t>(n - 1 - idx)];
}

void Editor::syncClipboardBeforeYank() {
    if (!clipboardRead) return;
    std::optional<std::wstring> clip = clipboardRead();
    if (!clip || clip->empty()) return;
    if (*clip == lastClipboard_) return;
    killRing_.push_back(*clip);
    while (killRing_.size() > kKillRingMax) killRing_.pop_front();
    yankIndex = 0;
    lastClipboard_ = *clip;
}

// ---- エコー ----

void Editor::echo(const std::wstring& message) {
    currentMessage_ = message;
    if (echoCallback) echoCallback(message);
}

} // namespace nem
