// NemCore: 窓とフレームのコマンド（features.md §20・concepts.md §7〜§8・台本 10）。Frames の部品を Editor に束ねる。
//   list-buffers・buffer-menu-this-window・buffer-list・window-list・frame-list・split-window-below/right・delete-window・
//   delete-other-windows・other-window・make-frame・delete-frame・delete-other-frames・other-frame・
//   find-file-other-frame・switch-to-buffer-other-frame・dired-other-frame。Win32 の窓・描画に依存しない。
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h" // 閉じるボタンの前に対話（isearch・query-replace）を終える

namespace nem {

namespace {

// 窓・フレームを動かす前後でポイントを同期する（作業のポイントは Buffer::point。§7）。
template <class F>
Value withSync(Editor& ed, F&& f) {
    ed.syncPointToWindow();
    Value v = f();
    ed.syncPointFromWindow();
    return v;
}

void def(CommandRegistry& reg, const wchar_t* name, const wchar_t* doc, std::vector<Param> params, const wchar_t* returnType,
         bool recordable, const wchar_t* remote, bool interactive, std::function<Value(const CallContext&)> body) {
    Command c;
    c.name = name;
    c.doc = doc;
    c.params = std::move(params);
    c.returnType = returnType;
    c.recordable = recordable;
    c.interactive = interactive;
    c.remote = remote;
    c.body = std::move(body);
    reg.define(std::move(c));
}

// フレームを作る・閉じる・移る前に、ミニバッファが開いていれば中止する（concepts.md §8）。
//   onlyIfOtherFrame が真なら、いまのフレーム以外で開いたもの（これから閉じるフレームのもの）だけを中止する。
void quitMinibufferForFrame(Editor& ed, bool onlyIfOtherFrame = false) {
    if (!ed.minibufferOpen()) return;
    if (onlyIfOtherFrame && ed.minibufferState()->frame == &ed.frames().current()) return;
    ed.abortMinibuffer();
}

// 新しいフレームを作って選ぶ（いまのバッファを出す）。
void newFrame(Editor& ed) {
    quitMinibufferForFrame(ed);
    ed.syncPointToWindow();
    ed.frames().makeFrame(ed.currentBuffer());
    ed.syncPointFromWindow();
}

} // namespace

std::vector<std::wstring> Editor::unsavedFileBuffers() {
    std::vector<std::wstring> out;
    for (Buffer* b : buffers()) {
        auto it = fileStates.find(b);
        if (it != fileStates.end() && it->second.path && b->modified()) out.push_back(b->name());
    }
    return out;
}

std::wstring Editor::sessionEndBlockReason() {
    const std::vector<std::wstring> names = unsavedFileBuffers();
    if (names.empty()) return L"";
    constexpr size_t kMax = 255; // OS の MAX_STR_BLOCKREASON（256）から終端の 1 を引いた数
    std::wstring out = L"保存していないファイルが " + std::to_wstring(names.size()) + L" 件あります: ";
    for (size_t i = 0; i < names.size(); ++i) {
        if (i) out += L", ";
        out += names[i];
    }
    if (out.size() > kMax) {
        size_t cut = kMax - 1;
        if (out[cut - 1] >= 0xD800 && out[cut - 1] <= 0xDBFF) --cut; // サロゲートの組を割らない
        out = out.substr(0, cut) + L"…";
    }
    return out;
}

void Editor::endSearchInteraction() {
    if (!extras || (!extras->isearch.active() && !extras->queryReplace.active())) return;
    try {
        if (extras->isearch.active()) extras->isearch.exit();
        if (extras->queryReplace.active()) extras->queryReplace.finish();
    } catch (const NemError& e) {
        echo(e.message);
    }
    syncPointToWindow();
}

void Editor::selectFrame(Frame& f) {
    if (&f == &frames_->current()) return;
    if (minibufferOpen() && minibufferState()->frame != &f) abortMinibuffer();
    endSearchInteraction();
    dispatcher.reset();
    prefix.clear();
    lastCommand.clear();
    syncPointToWindow();
    frames_->selectFrame(f);
    syncPointFromWindow();
}

void Editor::requestCloseFrame(Frame* frame) {
    // いまでないフレームを閉じるだけなら、いまのフレームの対話と問いには触れない（nem.mac の windowShouldClose）
    if (frames_->count() > 1 && frame && frame != &frames_->current()) {
        if (minibufferOpen() && minibufferState()->frame == frame) abortMinibuffer();
        syncPointToWindow();
        frames_->deleteFrame(*frame);
        syncPointFromWindow();
        return;
    }
    // 対話は打鍵をミニバッファより先に取るので、残したままだと終了の問いに答えられない。
    endSearchInteraction();
    dispatcher.reset();
    prefix.clear();
    try {
        registry.run(frames_->count() > 1 ? L"delete-frame" : L"save-buffers-kill-terminal");
    } catch (const NemError& e) {
        // 別の問いの最中は尋ねられない。その問いを選び直して、文言を問いの後ろに見せる（C-x o で離れていても見える）
        if (minibufferOpen() && !minibufferSelected() && minibufferState()->frame == &frames_->current()) {
            syncPointToWindow();
            frames_->current().reselectMinibuffer();
            syncPointFromWindow();
        }
        echo(e.message);
    }
}

void registerFrameCommands(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;

    // ---- バッファの一覧（§20） ----

    // list-buffers: *Buffer List* を作って buffer-menu-mode にし、他の窓に出す（窓が 1 つなら上下に分けてから）。
    def(reg, L"list-buffers", L"バッファの一覧 *Buffer List* を他の窓に出す（C-x C-b）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value {
            std::vector<std::pair<long long, std::wstring>> items;
            std::wstring text = bufferListText(E->buffersMostRecentFirst(), &E->workingBuffer(), &items);
            Buffer& lb = E->getOrCreateBuffer(L"*Buffer List*");
            lb.setText(text);
            lb.setModified(false);
            lb.setPoint(0);
            try { E->modes.setMajorMode(&lb, L"buffer-menu-mode"); } catch (const NemError&) { /* モードが無ければ fundamental のまま */ }
            lb.majorMode = L"buffer-menu-mode";
            E->lineItems[&lb] = std::move(items);
            E->showInOtherWindow(lb);
            return Value::null();
        });

    // buffer-menu-this-window: *Buffer List* のいまの行のバッファをこの窓に出す（RET・f）。戻り値はバッファ名。
    def(reg, L"buffer-menu-this-window", L"*Buffer List* のいまの行のバッファをこの窓に出す（RET）。戻り値はバッファ名", {}, L"string",
        true, L"write", false,
        [E](const CallContext&) -> Value {
            Buffer& lb = E->currentBuffer();
            auto it = E->lineItems.find(&lb);
            if (it == E->lineItems.end()) throw NemError(L"この行にバッファはありません");
            long long line = lb.lineOf(lb.point());
            std::wstring name;
            for (const auto& li : it->second) if (li.first == line) { name = li.second; break; }
            if (name.empty() || !E->findBuffer(name)) throw NemError(L"この行にバッファはありません");
            return Value::string(E->switchToBuffer(name).name());
        });

    // buffer-list: [{name, file, modified, size}]（最近使っていない順・いまが末尾。台本 10）
    def(reg, L"buffer-list", L"バッファの一覧 [{name, file, modified, size}]", {}, L"array", false, L"read", false,
        [E](const CallContext&) -> Value { return bufferListValue(E->buffers()); });
    if (Command* c = reg.findMutable(L"buffer-list")) c->returns = L"[{name, file, modified, size}]";

    // window-list: いまのフレームの窓 [{index, buffer, point, selected}]
    def(reg, L"window-list", L"いまのフレームの窓の一覧 [{index, buffer, point, selected}]", {}, L"array", false, L"read", false,
        [E](const CallContext&) -> Value {
            E->syncPointToWindow();
            return windowListValue(E->frames().current());
        });

    // frame-list: [{id, buffer, windows, selected}]
    def(reg, L"frame-list", L"フレームの一覧 [{id, buffer, windows, selected}]", {}, L"array", false, L"read", false,
        [E](const CallContext&) -> Value {
            E->syncPointToWindow();
            return frameListValue(E->frames());
        });

    // ---- 窓（C-x 2・C-x 3・C-x 0・C-x 1・C-x o） ----

    def(reg, L"split-window-below", L"窓を上下に分ける（C-x 2）。選んでいる窓は元のまま", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { return withSync(*E, [&] { E->frames().current().split(false); return Value::null(); }); });

    def(reg, L"split-window-right", L"窓を左右に分ける（C-x 3）。選んでいる窓は元のまま", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { return withSync(*E, [&] { E->frames().current().split(true); return Value::null(); }); });

    def(reg, L"delete-window", L"選んでいる窓を閉じる（C-x 0）。最後の 1 つは閉じられない", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value {
            return withSync(*E, [&] { Frame& f = E->frames().current(); f.deleteWindow(f.selectedWindow()); return Value::null(); });
        });

    def(reg, L"delete-other-windows", L"選んでいる窓だけにする（C-x 1）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { return withSync(*E, [&] { E->frames().current().deleteOtherWindows(); return Value::null(); }); });

    def(reg, L"other-window", L"count 個先の窓を選ぶ（C-x o。輪。負は逆）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value {
            return withSync(*E, [&] { E->frames().current().otherWindow(cc.integer(L"count", 1)); return Value::null(); });
        });

    // ---- フレーム（C-x 5） ----

    def(reg, L"make-frame", L"新しいフレームを作って選ぶ（C-x 5 2）。戻り値はフレームの数", {}, L"integer", true, L"write", false,
        [E](const CallContext&) -> Value {
            quitMinibufferForFrame(*E);
            return withSync(*E, [&] {
                E->frames().makeFrame(E->currentBuffer());
                return Value::integer(static_cast<long long>(E->frames().count())); // 仕様: 戻り値はフレームの数
            });
        });

    def(reg, L"delete-frame", L"いまのフレームを閉じる（C-x 5 0）。最後の 1 つは閉じられない", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value {
            if (E->frames().count() > 1) quitMinibufferForFrame(*E);
            return withSync(*E, [&] { E->frames().deleteFrame(E->frames().current()); return Value::null(); });
        });

    def(reg, L"delete-other-frames", L"いまのフレームだけにする（C-x 5 1）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value {
            quitMinibufferForFrame(*E, true);
            return withSync(*E, [&] { E->frames().deleteOtherFrames(); return Value::null(); });
        });

    def(reg, L"other-frame", L"count 個先のフレームを選ぶ（C-x 5 o。輪。負は逆）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value {
            const long long n = static_cast<long long>(E->frames().count());
            if (n > 1 && cc.integer(L"count", 1) % n != 0) quitMinibufferForFrame(*E);
            return withSync(*E, [&] { E->frames().otherFrame(cc.integer(L"count", 1)); return Value::null(); });
        });

    // find-file-other-frame {path}: 新しいフレームでファイルを開く（C-x 5 f）。ディレクトリなら Dired。戻り値はバッファ名。
    def(reg, L"find-file-other-frame", L"新しいフレームでファイルを開く（C-x 5 f）。戻り値はバッファ名",
        {Param::requiredString(L"path", L"ファイルのパス（~ 可）")}, L"string", true, L"write", true,
        [E](const CallContext& cc) -> Value {
            OpenArgs oa = parseOpenArgs(cc.args, E->currentBuffer().defaultDirectory());
            newFrame(*E);
            if (isDirectory(oa.path)) {
                if (!E->dired) throw NemError(L"未実装: dired");
                E->dired->dired(oa.path);
                return Value::string(E->currentBuffer().name());
            }
            return Value::string(E->openFile(oa));
        });

    // switch-to-buffer-other-frame {name}: 新しいフレームでバッファに切り替える（C-x 5 b）。無ければ作る。
    def(reg, L"switch-to-buffer-other-frame", L"新しいフレームでバッファに切り替える（C-x 5 b）。戻り値はバッファ名",
        {Param::requiredString(L"name", L"バッファ名")}, L"string", true, L"write", true,
        [E](const CallContext& cc) -> Value {
            std::wstring name = cc.string(L"name");
            E->getOrCreateBuffer(name);
            newFrame(*E);
            return Value::string(E->switchToBuffer(name).name());
        });
    // 引数無しの対話: nem.mac Frames.swift は readString("Switch to buffer in other frame (default <他のバッファ>): ", completion: .buffers(e))
    //   〈バッファ名・requireMatch なし・history "buffer"〉。既定は otherBuffer、無ければ *scratch*。空の入力なら既定。
    if (Command* c = reg.findMutable(L"switch-to-buffer-other-frame")) {
        c->collect = [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            if (const Value* v = args.get(L"name"); v && v->isString() && !v->s.empty()) { proceed(args); return; }
            if (!E->askString) throw NemError(L"switch-to-buffer-other-frame: 引数 name が要ります（対話では集められません）");
            Buffer* other = E->otherBufferFor(&E->currentBuffer());
            std::wstring def = other ? other->name() : std::wstring(L"*scratch*");
            AskOptions opts;
            for (Buffer* b : E->buffers()) opts.candidates.push_back(b->name());
            E->askString(L"Switch to buffer in other frame (default " + def + L"): ", L"buffer", [args, def, proceed](const std::wstring& n) mutable {
                args.set(L"name", Value::string(n.empty() ? def : n));
                proceed(args);
            }, opts);
        };
    }

    // dired-other-frame {directory}: 新しいフレームで Dired（C-x 5 d）。戻り値はバッファ名。
    def(reg, L"dired-other-frame", L"新しいフレームで Dired を開く（C-x 5 d）。戻り値はバッファ名",
        {Param::requiredString(L"directory", L"ディレクトリ（~ 可）")}, L"string", true, L"write", true,
        [E](const CallContext& cc) -> Value {
            if (!E->dired) throw NemError(L"未実装: dired");
            std::wstring dir = absolutePath(cc.string(L"directory"), E->currentBuffer().defaultDirectory());
            newFrame(*E);
            E->dired->dired(dir);
            return Value::string(E->currentBuffer().name());
        });
}

} // namespace nem
