// NemCore: Editor の実装（concepts.md §2.3〜§2.5・§4.3・§5・§6.1・§7・§8・§12、commands.md §5.2）と、他の役の登録簿の束ね（統合点）。
#include "NemCore/Editor.h"
#include "NemCore/KeyName.h"
#include "NemCore/Perf.h"
#include "NemCore/Persist.h"
#include "NemCore/SearchMacroCommands.h"
#include "NemCore/TerminalSession.h"

#include <windows.h>

#include <algorithm>

namespace nem {

namespace {

// §4.3 の 2・3: 本文が変わらなくても領域が無効になるコマンド。
bool deactivatesMark(const std::wstring& name) {
    static const wchar_t* names[] = {
        L"self-insert-command", L"newline", L"delete-char", L"delete-backward-char", L"yank", L"insert",
        L"kill-line", L"kill-word", L"backward-kill-word", L"undo", L"open-line", L"delete-region",
        L"kill-region", L"kill-ring-save", L"copy-to-register", // keyboard-quit は本体で下ろす（ミニバッファを抜けた先の領域は残す）
    };
    for (const wchar_t* n : names) if (name == n) return true;
    return false;
}

// §6.1 の例外: 直前のコマンドが同じ名前なら取り消しの区切りを入れない。
bool mergesUndo(const std::wstring& name) {
    return name == L"self-insert-command" || name == L"delete-char" || name == L"delete-backward-char";
}

} // namespace

Editor::Editor() : modes(options, hooks, keymaps), highlighter(faces) {
    auto scratch = std::make_unique<Buffer>(L"*scratch*");
    Buffer* raw = scratch.get();
    raw->setDefaultDirectory(startupDirectory()); // §2.8。後で作るバッファはこれを受け継ぐ
    buffers_.push_back(std::move(scratch));
    frames_ = std::make_unique<Frames>(*raw); // 最初のフレーム・最初の窓は *scratch*（§7）
    minibufferBuffer_ = std::make_unique<Buffer>(L" *Minibuf*"); // バッファの一覧には入れない（§3）
    minibufferWindow_ = std::make_unique<Window>(*minibufferBuffer_);
    minibufferWindow_->visibleLines = 1;
    installHooks();
    installRegistries();
    installEditorHost();
    installExtras();
    installTerminalHost(); // 登録簿が揃った後に 1 回
    registerMinibufferCompletionCommands(*this);
    registerInteractiveCommands(*this); // 全部の登録の後（ほかの役が載せたコマンドに collect を付ける）
    attachBuffer(*raw);
}

Editor::~Editor() {
    externalTools.reset(); // 裏の調べを待ってから、ほかのメンバを消す
    stopRemote();
    terminalHost_.reset(); // 端末の子を Buffer より先に終わらせる（メンバの破棄順に頼らない）
}

void Editor::installHooks() {
    // 2: 読み取り専用（書き換えるコマンドだけ見る。見張りを外している間は拒まない）。Buffer の印とモード（special-mode・read-only-mode）の両方。
    registry.hooks.readOnlyBufferName = [this]() -> std::optional<std::wstring> {
        if (inhibitReadOnly > 0) return std::nullopt;
        if (currentBuffer().readOnly() || modes.isReadOnly(currentBufferId())) return currentBuffer().name();
        return std::nullopt;
    };
    // 3: 取り消しの区切り（連続入力の結合を除く）。いちばん外側なら本文の写しも取る（6 で比べる）。
    registry.hooks.undoBoundary = [this](const std::wstring& name) {
        if (registry.depth() == 0) {
            const perf::Span span("cmd.textSnapshot");
            textBeforeCommand = currentBuffer().text();
            bufferBeforeCommand_ = &currentBuffer();
            thisCommand = name;
        }
        if (mergesUndo(name) && lastCommand == name && registry.depth() == 0) return;
        currentBuffer().undoBoundary();
    };
    // 6: 本体の後。本文が変わっていれば領域を無効に（§4.3 の 1）。一覧のコマンドは変わらなくても無効に（2・3）。
    registry.hooks.afterBody = [this](const std::wstring& name) {
        // 領域を下ろす決まりのコマンドは、呼ばれた深さに関係なく（M-x・JS の中から呼ばれた kill-ring-save など。nem.mac は本体で下ろす）
        if (deactivatesMark(name)) currentBuffer().markActive = false;
        if (registry.depth() != 0) return;
        Buffer& b = currentBuffer();
        bool changed = false;
        { const perf::Span span("cmd.textCompare"); changed = (b.text() != textBeforeCommand); }
        // ミニバッファで打ったコマンドがミニバッファを閉じたときは、戻った先の本文は変わっていない
        if (bufferBeforeCommand_ == minibufferBuffer_.get() && &b != minibufferBuffer_.get()) changed = false;
        if (changed && name != L"set-mark-command" && name != L"exchange-point-and-mark" &&
            b.majorMode != L"terminal-mode") {
            b.markActive = false;
        }
        // 上下移動以外のコマンドで goal column を忘れる（§3.3）
        if (name != L"next-line" && name != L"previous-line") b.goalColumn.reset();
        // 作業のポイント（Buffer::point）を選んでいる窓の目印へ写す（描画・window-list が窓のポイントを読む。§7）
        syncPointToWindow();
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
    auto currentId = [this]() -> BufferId { return currentBufferId(); };

    // 設定項目・フック・モード（キー系統・設定・モード・フックの役）
    registerCoreOptions(options);
    registerBundledModeOptions(options);
    declareCoreHooks(hooks);
    hooks.message = [this](const std::wstring& m) { echo(m); };
    registerCoreModes(modes);
    registerBundledModes(modes);
    // ミニバッファの窓を選んでいる間は、ミニバッファのキーマップ → 全体の順で引く（モードは飛ばす）。
    keymaps.currentStack = [this]() { return modes.keymapStack(currentBufferId(), minibufferSelected()); };
    keymaps.currentLocalKeymap = [this]() -> Keymap* { return modes.majorKeymap(modes.state(currentBufferId()).major); };

    // 色付け（色付けの役）: モードの API を呼び戻しで束ねる。規則（SyntaxRules）の表はコアに無い（JS が宣言する・AD-5）ので、
    // 解決は nullptr（規則の無いモード＝色を付けない）。JS の口がそろったら差し替える。
    highlighter.setModeForFileName([this](const std::wstring& f) { return modes.modeForFileName(f); });
    highlighter.setHasMode([this](const std::wstring& m) { return modes.findMajor(m) != nullptr; });
    highlighter.setSyntaxResolver([](const std::wstring&) -> const SyntaxRules* { return nullptr; });
    // メジャーモードが変わるたびに呼ばれる。色付けと revert-buffer が読む Buffer::majorMode もここでそろえる
    //   （そろえないと find-file・set のモードが fundamental-mode のままに見えて、開いたファイルに色が付かない）。
    modes.invalidateHighlight = [this](BufferId b) {
        for (auto& buf : buffers_)
            if (buf.get() == b) {
                buf->majorMode = modes.state(b).major;
                highlighter.noteChange(*buf, 0);
            }
    };

    // 登録簿: まず Survival Card の全部を未実装で載せ、他の役のコマンド、最後に台本 01〜06 の本実装（同じ名前は後が勝つ）。
    registerSurvivalCommands(registry);
    keymaps.registerCommands(registry);
    options.registerCommands(registry, currentId);
    modes.registerCommands(registry, currentId);
    registerBuiltins(*this);
}

void Editor::installEditorHost() {
    host.currentDirectory = [this]() { return workingBuffer().defaultDirectory(); };
    host.echo = [this](const std::wstring& m) { echo(m); };
    host.getOption = [this](const std::wstring& n) -> std::optional<Value> {
        Value v = options.value(n, currentBufferId());
        if (v.isNull() && !options.find(n)) return std::nullopt;
        return v;
    };
    host.setOption = [this](const std::wstring& n, const Value& v) { options.setOption(n, v, false, nullptr); };
    host.currentBufferName = [this]() { return currentBuffer().name(); };
    host.currentBufferReadOnly = [this]() { return currentBuffer().readOnly() || modes.isReadOnly(currentBufferId()); };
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
    // 本文に直接付ける顔（*Customize*）。番号に直して Highlighter に持たせる。
    host.setBufferFaces = [this](const std::wstring& name, const std::vector<TextFaceSpan>& spans) {
        Buffer* b = findBuffer(name);
        if (!b) return;
        std::vector<std::vector<StyleId>> lines;
        for (const TextFaceSpan& s : spans) {
            if (s.line < 0 || s.column < 0 || s.length <= 0) continue;
            if (static_cast<size_t>(s.line) >= lines.size()) lines.resize(static_cast<size_t>(s.line) + 1);
            std::vector<StyleId>& ids = lines[static_cast<size_t>(s.line)];
            const size_t end = static_cast<size_t>(s.column + s.length);
            if (ids.size() < end) ids.resize(end, 0);
            std::fill(ids.begin() + static_cast<std::ptrdiff_t>(s.column), ids.begin() + static_cast<std::ptrdiff_t>(end),
                      faces.styles().id(s.style));
        }
        highlighter.setOwnStyles(*b, std::move(lines));
    };
    // compile・grep の出力を足す口。利用者の変更ではないので、書くたびに変更の印を下ろす（nem.mac の Compile.swift。モードラインは %%）。
    host.appendToBuffer = [this](const std::wstring& name, const std::wstring& text) {
        Buffer& b = getOrCreateBuffer(name);
        b.append(text);
        b.setModified(false);
    };
    // 別の窓に出す（窓が 1 つなら上下に分けてから。選んでいる窓は変えない。features.md §20）。
    host.showSpecialBuffer = [this](const std::wstring& name, const std::wstring& text, const std::wstring& mode) {
        host.setBufferText(name, text, mode);
        showInOtherWindow(getOrCreateBuffer(name));
    };
    host.displayBufferOtherWindow = [this](const std::wstring& name) {
        Buffer& b = getOrCreateBuffer(name);
        for (Window* w : frames_->current().windows()) if (&w->buffer() == &b) return; // 既に出ていれば何もしない
        showInOtherWindow(b);
    };
    host.switchToBuffer = [this](const std::wstring& name) { getOrCreateBuffer(name); switchToBuffer(name); };
    // ファイルを別の窓に開き、1 始まりの行・桁へポイントを置く。
    host.openFileOtherWindow = [this](const std::wstring& path, long long line, long long column) {
        std::wstring abs = absolutePath(path, currentBuffer().defaultDirectory());
        Buffer* keep = &currentBuffer();
        long long keepPoint = keep->point();
        OpenArgs oa;
        oa.path = abs;
        oa.line = line;
        oa.column = column;
        std::wstring name = openFile(oa);     // いまの窓に開く
        Buffer* opened = findBuffer(name);
        if (opened && opened != keep) {
            // いまの窓は元のバッファへ戻し、開いたバッファを他の窓に出す
            Window& sel = frames_->selectedWindow();
            sel.show(*opened);                 // （同じなので何もしない。窓のポイントは開いた位置）
            long long where = opened->point();
            sel.show(*keep);
            keep->setPoint(keepPoint);
            syncPointFromWindow();
            showInOtherWindow(*opened);
            for (Window* w : frames_->current().windows()) {
                if (&w->buffer() == opened && w != &frames_->selectedWindow()) w->gotoPoint(where);
            }
            // 使った順は「開いたもの」を先頭に（find-file-other-window の流儀）
            auto it = std::find_if(buffers_.begin(), buffers_.end(), [&](const std::unique_ptr<Buffer>& p) { return p.get() == opened; });
            if (it != buffers_.end()) { std::unique_ptr<Buffer> p = std::move(*it); buffers_.erase(it); buffers_.insert(buffers_.begin(), std::move(p)); }
        }
    };
    // 名前のバッファの、1 始まりの行へ窓を動かす（*compilation* の窓）。
    host.moveBufferWindowToLine = [this](const std::wstring& name, long long line) {
        Buffer* b = findBuffer(name);
        if (!b) return;
        const long long p = b->lineStartOfLine(line);
        bool moved = false;
        for (Window* w : frames_->current().windows()) {
            if (&w->buffer() != b) continue;
            w->gotoPoint(p);
            if (w == &frames_->selectedWindow()) b->setPoint(p);
            moved = true;
        }
        if (!moved) b->setPoint(p);
    };
    host.currentLine = [this]() { return currentBuffer().lineOf(currentBuffer().point()); };
    // Dired が使う口
    host.bufferExists = [this](const std::wstring& name) { return findBuffer(name) != nullptr; };
    host.setBufferDirectory = [this](const std::wstring& name, const std::wstring& dir) { getOrCreateBuffer(name).setDefaultDirectory(dir); };
    host.moveBufferPoint = [this](const std::wstring& name, long long line, long long column) {
        Buffer* b = findBuffer(name);
        if (!b) return;
        const long long start = b->lineStartOfLine(line);
        const long long p = std::min(b->lineEnd(start), start + column);
        b->setPoint(p);
        for (Window* w : frames_->allWindows()) if (&w->buffer() == b) w->gotoPoint(p);
    };
    host.openFileHere = [this](const std::wstring& path) {
        // 開いていれば切り替えるだけ（ポイントは変えない）。無ければ開く
        if (Buffer* open = bufferForPath(path)) { switchToBuffer(open->name()); return; }
        OpenArgs oa;
        oa.path = path;
        openFile(oa);
    };
    host.setModeLineSuffix = [this](const std::wstring& name, const std::wstring& suffix) {
        if (Buffer* b = findBuffer(name)) modes.setLighterSuffix(b, suffix);
    };
    host.bufferLine = [this](const std::wstring& name) -> std::optional<long long> {
        Buffer* b = findBuffer(name);
        if (!b) return std::nullopt;
        if (b != &currentBuffer()) {
            for (Window* w : frames_->allWindows()) if (&w->buffer() == b) return b->lineOf(w->point());
        }
        return b->lineOf(b->point());
    };
    // 状態の置き場は %USERPROFILE%\.nem（NEM_HOME があればそれ。Persist.h）
    host.stateDirectory = [] { return nemDirectory(); };
    host.optionHasUserValue = [this](const std::wstring& name) { return options.globalValue(name).has_value(); };
    // startTerminal は端末の役（TerminalSession）が差し込む。addHistory は installExtras（SearchMacroExtras）が埋める。

    compile = std::make_unique<CompileEngine>(host);
    grep = std::make_unique<GrepEngine>(host, *compile);
    dired = std::make_unique<DiredEngine>(host);
    // customize は Editor の options（OptionRegistry）を正として読む・書く。custom.json の置き場は %USERPROFILE%\.nem\custom.json。
    if (!options.customFilePath && !isSnapshotLaunch()) options.customFilePath = host.stateDirectory() + L"\\custom.json";
    customize = std::make_unique<CustomizeEngine>(host, options, faces);
    externalTools = std::make_unique<ExternalTools>();
    externalTools->poster = [this]() { return runOnMain; }; // NemWin が差すまで（台本・検査）は、その場で調べる
    externalTools->onChanged = [this]() {
        customize->refreshToolsView();
        if (redisplay) redisplay();
    };
    customize->setExternalTools(externalTools.get());
    registerExternalToolProbes(*this);
    if (isSnapshotLaunch()) customize->disablePersistence();
    // 読み込みの順（options-modes.md §1.6）: 既定値（登録時）→ custom.json → 同梱のモード → init.js。文言は起動のまとめへ。
    for (const auto& m : customize->loadCustomJson()) startupWarnings.push_back(m);
    help = std::make_unique<HelpEngine>(host, customize.get());
    registerShellCommands(registry, host);
    compile->registerCommands(registry);
    grep->registerCommands(registry);
    dired->registerCommands(registry);
    customize->registerCommands(registry);
    help->registerCommands(registry);
    // ファイル・バッファ系・窓とフレーム・部分編集・機能群の本実装（Param/Value 版。エンジンの登録の上書き）
    registerFileCommands(*this);
    registerFrameCommands(*this);
    registerPartialEditCommands(*this);
    registerFeatureCommands(*this);
    registerEditingCommands(*this);
    // 機能群の登録の後にも本実装を載せ直す（同じ名前の上書きを防ぐ。台本 01〜06 のコマンドが正）。
    registerBuiltins(*this);
}

void Editor::installExtras() {
    // 検索・置換・マクロ・レジスタ・履歴。登録簿の観測者は SearchMacroExtras が連鎖して差し替える（上書きしない）。
    extras = std::make_unique<SearchMacroExtras>(*this);
    extras->currentHistoryName_ = [this]() -> std::optional<std::wstring> {
        if (minibufferRead_ && minibufferRead_->secret) return std::nullopt; // 伏せ字は履歴を使わない（M-p は [No history]）
        return currentHistoryName ? currentHistoryName() : std::nullopt;
    };
    extras->minibufferText_ = [this]() -> std::wstring { return minibufferText ? minibufferText() : std::wstring(); };
    extras->setMinibufferText_ = [this](const std::wstring& s) { if (setMinibufferText) setMinibufferText(s); };
    // 窓の口は文字列をそのまま入力欄の後ろに出すので、Emacs の minibuffer-message の形「 [text]」にして渡す
    extras->flash_ = [this](const std::wstring& s) { if (flash) flash(L" [" + s + L"]"); else echo(s); };
    // 履歴は尋ねる口で一括して足す。読み始めでたどる位置と書きかけの退避を捨てる。
    askString.started = [this](const std::wstring& name, const AskOptions& opts) { beginAsking(name, opts); };
    askString.answered = [this](const std::wstring& name, const std::wstring& answer) { extras->history.add(name, answer); };
    for (const auto& m : extras->loadState()) startupWarnings.push_back(m); // custom.json の文言（installEditorHost）に続けて足す
}

void Editor::installTerminalHost() {
    // 端末のバッファの集合。窓は「選んでいる窓が先頭」（Frames::allWindows はフレーム順なので並べ替える）。
    // wake／redraw／defaultColors・pumpAll・modeLineName・styleAt は NemWin が差し込む（terminalHost() を公開するだけ）。
    TerminalHostHooks th;
    th.windows = [this]() -> std::vector<Window*> {
        std::vector<Window*> ws = frames_->allWindows();
        Window* sel = &frames_->selectedWindow();
        auto it = std::find(ws.begin(), ws.end(), sel);
        if (it != ws.end() && it != ws.begin()) std::rotate(ws.begin(), it, it + 1);
        return ws;
    };
    terminalHost_ = std::make_unique<TerminalHost>(*this, std::move(th));
    // 端末コマンド（terminal・shell・terminal-*）と host.startTerminal（shell-command … &）を結ぶ。登録簿が揃った後に 1 回。
    registerTerminalCommands(*this, *terminalHost_);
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

Buffer& Editor::resolveBuffer(const std::wstring& name) {
    if (name.empty()) return currentBuffer();
    if (Buffer* b = findBuffer(name)) return *b;
    throw NemError(L"No such buffer: " + name);
}

Buffer& Editor::getOrCreateBuffer(const std::wstring& name) {
    if (Buffer* b = findBuffer(name)) return *b;
    auto nb = std::make_unique<Buffer>(name);
    nb->setDefaultDirectory(workingBuffer().defaultDirectory()); // §2.8: 使っているバッファのディレクトリを受け継ぐ
    Buffer* raw = nb.get();
    buffers_.push_back(std::move(nb));
    attachBuffer(*raw);
    return *raw;
}

void Editor::syncPointToWindow() {
    frames_->selectedWindow().gotoPoint(currentBuffer().point());
}

void Editor::syncPointFromWindow() {
    currentBuffer().setPoint(frames_->selectedWindow().point());
}

void Editor::selectWindow(Window& w) {
    syncPointToWindow();
    Frame* f = frames_->frameOf(&w);
    if (!f) return;
    frames_->selectFrame(*f);
    f->selectWindow(w);
    syncPointFromWindow();
}

Buffer& Editor::switchToBuffer(const std::wstring& name) {
    auto it = std::find_if(buffers_.begin(), buffers_.end(),
                           [&](const std::unique_ptr<Buffer>& b) { return b->name() == name; });
    if (it == buffers_.end()) throw NemError(L"No such buffer: " + name);
    // ミニバッファの窓にはバッファを出さない。作業の窓へ移ってから出す（ミニバッファは開いたまま。C-x o で戻る）
    if (frames_->current().minibufferSelected()) selectWindow(workingWindow());
    syncPointToWindow();
    std::unique_ptr<Buffer> b = std::move(*it);
    buffers_.erase(it);
    Buffer* raw = b.get();
    buffers_.insert(buffers_.begin(), std::move(b)); // 最近使った順の先頭へ（§2.4）
    frames_->selectedWindow().show(*raw);            // いまの窓に出す（前のバッファへ窓のポイントを書き戻す）
    syncPointFromWindow();
    return *raw;
}

void Editor::showInOtherWindow(Buffer& b) {
    syncPointToWindow();
    Frame& f = frames_->current();
    Window& base = f.workingWindow();
    if (f.windows().size() == 1) f.splitWindow(base, false);
    Window* target = nullptr;
    for (Window* w : f.windows()) if (w != &base) { target = w; break; }
    if (!target) target = &base;
    target->show(b);
    syncPointFromWindow();
}

void Editor::buryBuffer(const Buffer& b) {
    auto it = std::find_if(buffers_.begin(), buffers_.end(), [&](const std::unique_ptr<Buffer>& p) { return p.get() == &b; });
    if (it == buffers_.end()) return;
    std::rotate(it, it + 1, buffers_.end()); // 内部は最近使った順（末尾が最も古い）
}

Buffer* Editor::otherBufferFor(const Buffer* excluding) {
    std::vector<Buffer*> rest;
    for (auto& b : buffers_) if (b.get() != excluding) rest.push_back(b.get());
    return otherBuffer(rest, *frames_, excluding);
}

void Editor::killBuffer(const std::wstring& name) {
    auto it = std::find_if(buffers_.begin(), buffers_.end(),
                           [&](const std::unique_ptr<Buffer>& b) { return b->name() == name; });
    if (it == buffers_.end()) throw NemError(L"No such buffer: " + name);
    Buffer* raw = it->get();
    syncPointToWindow();
    // 端末のバッファなら、消す前に子を終わらせる（terminal.md §2.8。TerminalHost に hook が無いので呼ぶ側が先に呼ぶ）。
    if (terminalHost_) terminalHost_->bufferKilled(*raw);
    // 代わりのバッファ（出していなかった最近のもの）。無ければ *scratch* を作る（§2.5）。
    Buffer* fallback = otherBufferFor(raw);
    if (!fallback) {
        buffers_.push_back(std::make_unique<Buffer>(L"*scratch*"));
        fallback = buffers_.back().get();
        attachBuffer(*fallback);
        it = std::find_if(buffers_.begin(), buffers_.end(),
                          [&](const std::unique_ptr<Buffer>& b) { return b.get() == raw; });
    }
    frames_->replaceBuffer(*raw, *fallback); // 出していた窓を替える（消す前に。窓のポイントを元のバッファへ書き戻すため）
    // プレビューが追従しているバッファなら、消す前に窓を閉じる（features.md §18「バッファを閉じたらプレビューの窓も閉じる」）。
    //   closePreview（NemWin）は中で previewClosed を呼び返してもよい。無くても記録はここで消す。
    if (isPreviewing(*raw)) {
        if (closePreview) {
            try { closePreview(*raw); } catch (...) {}
        }
        previewClosed(*raw); // closePreview が呼び返していなくても記録を消す
    }
    if (dired) dired->forget(raw->name());
    modes.forgetBuffer(raw);
    options.clearBufferValues(raw);
    highlighter.forget(*raw);
    lineItems.erase(raw);
    buffers_.erase(it);
    syncPointFromWindow();
}

// プレビューの追従の記録（features.md §18）。窓はバッファごとに 1 つなので記録もバッファごと（同じバッファで再び preview-buffer しても 1 つのまま）。
void Editor::previewShown(Buffer& buffer) {
    if (!isPreviewing(buffer)) previewBuffers_.push_back(&buffer);
}

// 表示側が窓を閉じた。そのバッファの記録だけ消す（閉じたら追従をやめる。別のバッファの記録は触らない）。
void Editor::previewClosed(Buffer& buffer) {
    previewBuffers_.erase(std::remove(previewBuffers_.begin(), previewBuffers_.end(), &buffer), previewBuffers_.end());
}

bool Editor::isPreviewing(const Buffer& buffer) const {
    return std::find(previewBuffers_.begin(), previewBuffers_.end(), &buffer) != previewBuffers_.end();
}

std::vector<Buffer*> Editor::buffers() {
    // 内部は最近使った順（先頭がいま）。一覧は逆（最近使っていない順・いまが末尾。台本 10）。
    std::vector<Buffer*> out;
    out.reserve(buffers_.size());
    for (auto it = buffers_.rbegin(); it != buffers_.rend(); ++it) out.push_back(it->get());
    return out;
}

std::vector<Buffer*> Editor::buffersMostRecentFirst() {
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
    // ミニバッファに居る間の文言（誤り・Mark set・C-x-）は、下の 1 行がふさがっているので入力の後ろに一時的に出す
    if (minibufferRead_ && !message.empty() && minibufferSelected()) {
        minibufferRead_->note = L" [" + message + L"]";
        if (minibufferStateChanged) minibufferStateChanged();
    }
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
    const perf::Span span("command");
    const std::wstring k = key::normalize(rawKey);

    clearMinibufferNote(); // 一時の文言は次のキーで消す
    // 順は「端末 → 検索の対話 → 通常」。char モードの端末のバッファなら打鍵は端末へ（キー列の途中では渡さない）。
    //   ミニバッファの窓を選んでいる間の打鍵は端末へ渡さない。
    if (terminalHost_ && !dispatcher.pending() && !minibufferSelected() && terminalHost_->handleKey(k)) return;
    // isearch・query-replace の対話中のキーは、キーの処理より先に渡す（消費されたらここで終わり）。
    if (extras && extras->interacting() && extras->handleKey(k)) return;

    // 前置引数の途中: 修飾なしの数字は桁を足し、`-`（数字の前）は負にする（C-u 3 → 3、C-u - → -1）。
    if (prefix.present() && !dispatcher.pending()) {
        if (auto d = bareDigit(k)) { prefix.digit(*d); return; }
        if (k == L"-" && !prefix.digits) { prefix.negative(); return; }
    }

    KeyDispatcher::Outcome out = dispatcher.feed(k, keymaps.stack());
    // コマンドに確定したら、前のエコー（前置きの途中の "C-x-" を含む）を消してから走らせる（nem.mac Editor.handleKey）。
    if (out.kind == KeyDispatcher::Kind::Command || out.kind == KeyDispatcher::Kind::SelfInsert ||
        out.kind == KeyDispatcher::Kind::KeyboardQuit) echo(L"");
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

    const bool inCoreMinibuffer = minibufferOpen() && minibufferSelected();
    if (inCoreMinibuffer && out.kind == KeyDispatcher::Kind::SelfInsert) {
        typeInMinibuffer(out.text);
        return;
    }

    try {
        // RET・C-j・C-m は中身を直接呼ぶ（コマンドを経ると、確定の続きが exit-minibuffer の内側で走り、
        //   続きのコマンドが「いちばん外側」でなくなるため）
        if (inCoreMinibuffer && out.kind == KeyDispatcher::Kind::Command && out.command == L"exit-minibuffer") {
            prefix.clear();
            minibufferCompleteAndExit();
        } else if (out.kind == KeyDispatcher::Kind::SelfInsert) {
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
    const perf::Span span("command");
    clearMinibufferNote();
    // 順は「端末 → 検索の対話 → 通常」。char モードの端末のバッファなら確定文字列は端末へ（terminal-send-string）。
    if (terminalHost_ && !dispatcher.pending() && !minibufferSelected() && terminalHost_->handleText(text)) return;
    // 対話中（isearch・query-replace）の文字は対話へ先に渡す。
    if (extras && extras->interacting() && extras->handleText(text)) return;
    // ミニバッファの窓: モードの 1 文字の割り当ては引かない
    if (minibufferOpen() && minibufferSelected()) {
        if (graphemeCount(text) == 1 && (dispatcher.pending() || prefix.present())) {
            feedKey(text == L" " ? std::wstring(L"SPC") : text);
            return;
        }
        echo(L"");
        typeInMinibuffer(text);
        return;
    }
    if (graphemeCount(text) == 1) {
        const std::wstring keyName = text == L" " ? std::wstring(L"SPC") : text;
        // 前置き・前置引数の途中の 1 文字はキーとして扱う（C-x b・C-u 5 0 C-n。conformance.md の 4・nem.mac Editor.insertText）。
        if (dispatcher.pending() || prefix.present()) { feedKey(keyName); return; }
        // モードが割り当てを持つ 1 文字（Dired の d・special-mode の q）はキーマップを引く。窓の普通の文字は
        //   ここ（insertText）へ来るため。全体の割り当ては引かない（nem.mac の modeLookup と同じ）。
        KeymapStack modeOnly = keymaps.stack();
        modeOnly.global = nullptr;
        if (resolveKey(modeOnly, {keyName}).kind != Keymap::Kind::None) { feedKey(keyName); return; }
    }
    echo(L"");
    try {
        registry.run(L"self-insert-command", std::nullopt, text);
    } catch (const NemError& e) {
        prefix.clear();
        echo(e.message);
    }
}

} // namespace nem
