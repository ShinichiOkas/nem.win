// NemCore: Editor の実装（concepts.md §2.3〜§2.5・§4.3・§5・§6.1・§12、commands.md §5.2）と、他の役の登録簿の束ね（統合点）。
#include "NemCore/Editor.h"
#include "NemCore/KeyName.h"

#include <windows.h>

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

std::wstring envVar(const wchar_t* name) {
    wchar_t buf[32768];
    DWORD n = GetEnvironmentVariableW(name, buf, 32768);
    if (n == 0 || n >= 32768) return L"";
    return std::wstring(buf, n);
}

} // namespace

Editor::Editor() : modes(options, hooks, keymaps), highlighter(faces) {
    auto scratch = std::make_unique<Buffer>(L"*scratch*");
    current_ = scratch.get();
    buffers_.push_back(std::move(scratch));
    installHooks();
    installRegistries();
    installEditorHost();
    attachBuffer(*current_);
}

Editor::~Editor() {
    stopRemote();
}

void Editor::installHooks() {
    // 2: 読み取り専用（書き換えるコマンドだけ見る。見張りを外している間は拒まない）。Buffer の印とモード（special-mode・read-only-mode）の両方。
    registry.hooks.readOnlyBufferName = [this]() -> std::optional<std::wstring> {
        if (inhibitReadOnly > 0) return std::nullopt;
        if (currentBuffer().readOnly() || modes.isReadOnly(current_)) return currentBuffer().name();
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

void Editor::installRegistries() {
    auto currentId = [this]() -> BufferId { return current_; };

    // 設定項目・フック・モード（キー系統・設定・モード・フックの役）
    registerCoreOptions(options);
    registerBundledModeOptions(options);
    declareCoreHooks(hooks);
    hooks.message = [this](const std::wstring& m) { echo(m); };
    registerCoreModes(modes);
    registerBundledModes(modes);
    keymaps.currentStack = [this]() { return modes.keymapStack(current_, false); };
    keymaps.currentLocalKeymap = [this]() -> Keymap* { return modes.majorKeymap(modes.state(current_).major); };

    // 色付け（色付けの役）: モードの API を呼び戻しで束ねる。規則（SyntaxRules）の表はコアに無い（JS が宣言する・AD-5）ので、
    // 解決は nullptr（規則の無いモード＝色を付けない）。JS の口がそろったら差し替える。
    highlighter.setModeForFileName([this](const std::wstring& f) { return modes.modeForFileName(f); });
    highlighter.setHasMode([this](const std::wstring& m) { return modes.findMajor(m) != nullptr; });
    highlighter.setSyntaxResolver([](const std::wstring&) -> const SyntaxRules* { return nullptr; });
    modes.invalidateHighlight = [this](BufferId b) {
        for (auto& buf : buffers_) if (buf.get() == b) highlighter.noteChange(*buf, 0);
    };

    // 登録簿: まず Survival Card の全部を未実装で載せ、他の役のコマンド、最後に台本 01〜06 の本実装（同じ名前は後が勝つ）。
    registerSurvivalCommands(registry);
    keymaps.registerCommands(registry);
    options.registerCommands(registry, currentId);
    modes.registerCommands(registry, currentId);
    registerBuiltins(*this);
}

void Editor::installEditorHost() {
    host.currentDirectory = [this]() { return currentBuffer().defaultDirectory(); };
    host.echo = [this](const std::wstring& m) { echo(m); };
    host.getOption = [this](const std::wstring& n) -> std::optional<Value> {
        Value v = options.value(n, current_);
        if (v.isNull() && !options.find(n)) return std::nullopt;
        return v;
    };
    host.setOption = [this](const std::wstring& n, const Value& v) { options.setOption(n, v, false, nullptr); };
    host.currentBufferName = [this]() { return currentBuffer().name(); };
    host.currentBufferReadOnly = [this]() { return currentBuffer().readOnly() || modes.isReadOnly(current_); };
    host.insertAtPointMarkEnd = [this](const std::wstring& t) {
        Buffer& b = currentBuffer();
        long long p = b.point();
        b.insert(p, t);
        long long end = p + graphemeCount(t);
        b.setMark(end);
        b.markActive = false;
        b.setPoint(p);
    };
    host.regionText = [this]() -> std::optional<std::wstring> {
        Buffer& b = currentBuffer();
        auto m = b.mark();
        if (!m) return std::nullopt;
        return b.substring(std::min(b.point(), *m), std::max(b.point(), *m));
    };
    host.replaceRegion = [this](const std::wstring& t) {
        Buffer& b = currentBuffer();
        auto m = b.mark();
        long long s = m ? std::min(b.point(), *m) : b.point();
        long long e = m ? std::max(b.point(), *m) : b.point();
        b.deleteRange(s, e);
        b.insert(s, t);
        b.setMark(s);
        b.markActive = false;
        b.setPoint(s + graphemeCount(t));
    };
    host.setBufferText = [this](const std::wstring& name, const std::wstring& text, const std::wstring& mode) {
        Buffer& b = getOrCreateBuffer(name);
        b.setText(text);
        if (!mode.empty()) {
            try { modes.setMajorMode(&b, mode); } catch (const NemError&) { /* 未登録のモードは fundamental のまま */ }
            b.majorMode = mode;
        }
    };
    host.appendToBuffer = [this](const std::wstring& name, const std::wstring& text) { getOrCreateBuffer(name).append(text); };
    // 窓はコアに束ねていない（Frames の配線は未）。別の窓に出す＝いまのバッファにする、で最小の振る舞い。表示側が上書きする。
    host.showSpecialBuffer = [this](const std::wstring& name, const std::wstring& text, const std::wstring& mode) {
        host.setBufferText(name, text, mode);
        switchToBuffer(name);
    };
    host.displayBufferOtherWindow = [this](const std::wstring& name) { getOrCreateBuffer(name); switchToBuffer(name); };
    host.switchToBuffer = [this](const std::wstring& name) { getOrCreateBuffer(name); switchToBuffer(name); };
    host.currentLine = [this]() { return currentBuffer().lineOf(currentBuffer().point()); };
    host.stateDirectory = [this]() {
        std::wstring home = envVar(L"USERPROFILE");
        return home + L"\\.nem";
    };
    // startTerminal・addHistory・openFileOtherWindow・moveBufferWindowToLine は未接続（nullptr。機能は最小の振る舞いに落ちる）。

    compile = std::make_unique<CompileEngine>(host);
    grep = std::make_unique<GrepEngine>(host, *compile);
    dired = std::make_unique<DiredEngine>(host);
    customize = std::make_unique<CustomizeEngine>(host);
    help = std::make_unique<HelpEngine>(host, customize.get());
    registerShellCommands(registry, host);
    compile->registerCommands(registry);
    grep->registerCommands(registry);
    dired->registerCommands(registry);
    customize->registerCommands(registry);
    help->registerCommands(registry);
    // ファイル・バッファ系の最小の本実装（find-file・save-buffer・write-file・kill-buffer・switch-to-buffer・buffer-list）
    registerFileCommands(*this);
    // 機能群の登録の後にも本実装を載せ直す（同じ名前の上書きを防ぐ。台本 01〜06 のコマンドが正）。
    registerBuiltins(*this);
}

void Editor::attachBuffer(Buffer& b) {
    b.onChanged = [this](const Buffer& buf, long long pos) { highlighter.noteChange(buf, pos); };
    modes.setBufferName(&b, b.name());
    modes.state(&b); // fundamental-mode の状態を作る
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
    attachBuffer(*raw);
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
    Buffer* raw = it->get();
    modes.forgetBuffer(raw);
    options.clearBufferValues(raw);
    highlighter.forget(*raw);
    buffers_.erase(it);
    if (buffers_.empty()) {
        buffers_.push_back(std::make_unique<Buffer>(L"*scratch*")); // §2.5: *scratch* が無くなれば作る
        attachBuffer(*buffers_.front());
    }
    if (wasCurrent) current_ = buffers_.front().get();
}

std::vector<Buffer*> Editor::buffers() {
    // 内部は最近使った順（先頭がいま）。一覧は逆（最近使っていない順・いまが末尾。台本 10）。
    std::vector<Buffer*> out;
    out.reserve(buffers_.size());
    for (auto it = buffers_.rbegin(); it != buffers_.rend(); ++it) out.push_back(it->get());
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

// ---- 外部操作の口（AD-3） ----

RemoteHost Editor::remoteHost() {
    RemoteHost h;
    h.exists = [this](const std::wstring& n) { return registry.find(n) != nullptr; };
    h.implemented = [this](const std::wstring& n) { const Command* c = registry.find(n); return c && c->implemented; };
    h.names = [this]() { return registry.names(); };
    h.schema = [this](const std::wstring& n) -> Value {
        const Command* c = registry.find(n);
        return c ? registry.commandSchema(*c) : Value::null();
    };
    h.call = [this](const std::wstring& n, const Value& args) { return registry.call(n, args); };
    h.allowWrite = [this]() { Value v = options.value(L"remote-allow-write", nullptr); return v.isBool() && v.b; };
    h.redisplay = [this]() { if (redisplay) redisplay(); };
    h.runOnMain = [this](std::function<void()> f) { if (runOnMain) runOnMain(std::move(f)); else f(); };
    return h;
}

bool Editor::startRemoteIfEnabled() {
    std::wstring fromEnv;
    bool env = RemoteServer::socketPathFromEnvironment(fromEnv);
    Value enabled = options.value(L"remote-enabled", nullptr);
    if (!env && !(enabled.isBool() && enabled.b)) return false;
    try {
        remote_ = std::make_unique<RemoteServer>(remoteHost(), RemoteServer::resolveSocketPath());
        remote_->start();
        return true;
    } catch (const NemError& e) {
        remote_.reset();
        echo(e.message);
        return false;
    }
}

void Editor::stopRemote() {
    if (remote_) { remote_->stop(); remote_.reset(); }
}

// ---- キーの処理（keys.md §4.3 ＋ concepts.md §12） ----

namespace {

// 修飾なしの 1 桁の数字なら その値。
std::optional<long long> bareDigit(const std::wstring& keyName) {
    if (keyName.size() == 1 && keyName[0] >= L'0' && keyName[0] <= L'9') return keyName[0] - L'0';
    return std::nullopt;
}

// "M-3" のようなキー名の基の数字。
std::optional<long long> metaDigit(const std::wstring& keyName) {
    auto k = key::parse(keyName);
    if (!k || k->base.size() != 1) return std::nullopt;
    if (k->base[0] >= L'0' && k->base[0] <= L'9') return k->base[0] - L'0';
    return std::nullopt;
}

} // namespace

void Editor::feedKey(const std::wstring& rawKey) {
    const std::wstring k = key::normalize(rawKey);

    // 前置引数の途中: 修飾なしの数字は桁を足し、`-`（数字の前）は負にする（C-u 3 → 3、C-u - → -1）。
    if (prefix.present() && !dispatcher.pending()) {
        if (auto d = bareDigit(k)) { prefix.digit(*d); return; }
        if (k == L"-" && !prefix.digits) { prefix.negative(); return; }
    }

    KeyDispatcher::Outcome out = dispatcher.feed(k, keymaps.stack());
    switch (out.kind) {
    case KeyDispatcher::Kind::Prefix:
        echo(out.echo);
        return;
    case KeyDispatcher::Kind::Quit:
    case KeyDispatcher::Kind::Undefined:
        prefix.clear();
        echo(out.echo);
        return;
    case KeyDispatcher::Kind::KeyboardQuit:
        out.command = L"keyboard-quit";
        break;
    case KeyDispatcher::Kind::Command:
    case KeyDispatcher::Kind::SelfInsert:
        break;
    }

    // 前置引数を作るコマンドは run を通さない（run は前置引数を使って消すため。直前のコマンドも変えない §5.2 の 7）。
    if (out.kind == KeyDispatcher::Kind::Command) {
        if (out.command == L"universal-argument") { prefix.universal(); return; }
        if (out.command == L"negative-argument") { prefix.negative(); return; }
        if (out.command == L"digit-argument") {
            if (!out.sequence.empty()) if (auto d = metaDigit(out.sequence.back())) prefix.digit(*d);
            return;
        }
    }

    try {
        if (out.kind == KeyDispatcher::Kind::SelfInsert) {
            registry.run(L"self-insert-command", std::nullopt, out.text);
        } else {
            registry.run(out.command);
        }
    } catch (const NemError& e) {
        prefix.clear();
        echo(e.message); // 利用者の操作では誤りはエコー領域に出し、投げない
    }
}

void Editor::feedKeys(const std::wstring& sequence) {
    for (const std::wstring& k : key::splitSequence(sequence)) feedKey(k);
}

void Editor::insertText(const std::wstring& text) {
    if (text.empty()) return;
    // 前置きの途中の 1 文字はキーとして扱う（conformance.md の 4）。
    if (dispatcher.pending() && graphemeCount(text) == 1) { feedKey(text); return; }
    try {
        registry.run(L"self-insert-command", std::nullopt, text);
    } catch (const NemError& e) {
        prefix.clear();
        echo(e.message);
    }
}

} // namespace nem
