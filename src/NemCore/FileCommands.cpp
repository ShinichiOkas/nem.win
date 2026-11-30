// NemCore: ファイル・バッファ系コマンドの最小の本実装（files-state.md §3〜§4.1・台本 10 の一部）。
//   find-file・save-buffer・write-file・kill-buffer・switch-to-buffer・buffer-list。
//   FileIO の部品（loadFile・saveToFile・parseOpenArgs・positionForLineColumn・uniqueBufferName・notifyFileOpened）を
//   Editor のバッファに結び付ける。窓は Editor の Frames（switchToBuffer・killBuffer が窓に出す・替える）に束ねる。Win32 の窓・描画に依存しない。
#include "NemCore/Editor.h"

#include <algorithm>

namespace nem {

namespace {

std::vector<std::wstring> bufferNames(Editor& ed) {
    std::vector<std::wstring> names;
    for (Buffer* b : ed.buffers()) names.push_back(b->name());
    return names;
}

// nem.mac Completion.swift の buffers: バッファ名の補完〈requireMatch なし・history "buffer"・SPC は文字のまま〉。
//   kill-buffer は呼ぶ側で requireMatch を立てる（nem.mac の .with { requireMatch = true }）。
AskOptions bufferNameOptions(Editor& ed) {
    AskOptions o;
    o.candidates = bufferNames(ed);
    return o;
}

} // namespace

// §4.1: ファイルを開いていまのバッファにし、バッファ名を返す（find-file・find-file-other-frame・openFileOtherWindow が使う）。
std::wstring Editor::openFile(const OpenArgs& oa) {
    // 既に開いているバッファ（path で比べる）
    Buffer* existing = bufferForPath(oa.path);
    if (existing) {
        switchToBuffer(existing->name());
        existing->setPoint(positionForLineColumn(*existing, oa.line, oa.column));
        syncPointToWindow();
        return existing->name();
    }
    LoadResult lr = loadFile(oa.path);
    std::wstring name = uniqueBufferName(fileNameOf(oa.path), bufferNames(*this));
    Buffer& b = getOrCreateBuffer(name);
    b.setText(lr.text);
    b.setFilePath(oa.path);
    b.setDefaultDirectory(directoryOf(oa.path));
    FileState& st = fileStateOf(b);
    st.path = oa.path;
    st.coding = lr.coding;
    st.lastWrite = lr.lastWrite;
    switchToBuffer(name);
    // モードを決め（§2.4）、find-file-hook を走らせる
    modes.applyModeForFile(&b, oa.path);
    hooks.run(L"find-file-hook", b.name());
    b.setPoint(positionForLineColumn(b, oa.line, oa.column));
    syncPointToWindow();
    if (!lr.existed) echo(L"(New file)");
    notifyFileOpened(oa.path);
    return b.name();
}

Buffer* Editor::bufferForPath(const std::wstring& absPath) {
    for (auto& b : buffers_) {
        auto it = fileStates.find(b.get());
        if (it != fileStates.end() && it->second.path && *it->second.path == absPath) return b.get();
        if (b->filePath() == absPath && !absPath.empty()) return b.get();
    }
    return nullptr;
}

void registerFileCommands(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;

    // find-file {path, line?, column?}: ディレクトリなら Dired。戻り値はバッファ名。
    {
        Command c;
        c.name = L"find-file";
        c.doc = L"ファイルを開く（ディレクトリなら Dired）。戻り値はバッファ名";
        // path が無ければミニバッファで尋ねる（M-x find-file・C-x C-f）。RET で続きの検査→本体へ進む
        c.collect = [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            const Value* v = args.get(L"path");
            if (v && v->isString() && !v->s.empty()) { proceed(args); return; }
            if (!E->askString) throw NemError(L"find-file: 引数 path が要ります（対話では集められません）");
            E->askString(L"Find file: ", L"file", [args, proceed](const std::wstring& input) mutable {
                args.set(L"path", Value::string(input));
                proceed(args);
            });
        };
        c.params = {Param::requiredString(L"path", L"ファイルのパス（~ 可）")};
        c.returnType = L"string";
        c.returns = L"バッファ名";
        c.recordable = true;
        c.interactive = true;
        c.body = [E](const CallContext& cc) -> Value {
            OpenArgs oa = parseOpenArgs(cc.args, E->currentBuffer().defaultDirectory());
            if (isDirectory(oa.path)) {
                if (E->dired) { E->dired->dired(oa.path); return Value::string(E->currentBuffer().name()); }
                throw NemError(L"未実装: dired");
            }
            return Value::string(E->openFile(oa));
        };
        reg.define(std::move(c));
    }

    // save-buffer {path?}: 変更なしなら「(No changes need to be saved)」。ファイルの無いバッファは path が要る。
    {
        Command c;
        c.name = L"save-buffer";
        c.doc = L"いまのバッファをファイルへ保存する";
        c.params = {Param::optional(L"path", L"string", L"保存先（ファイルの無いバッファだけ）")};
        c.returnType = L"null";
        c.recordable = true;
        c.interactive = true;
        c.body = [E](const CallContext& cc) -> Value {
            Buffer& b = E->currentBuffer();
            FileState& st = E->fileStateOf(b);
            if (!st.path && cc.has(L"path")) {
                std::wstring p = absolutePath(cc.string(L"path"), b.defaultDirectory());
                st.path = p;
                b.setFilePath(p);
            }
            if (!st.path) throw NemError(L"Buffer has no file（path を与える）");
            if (!b.modified()) { E->echo(L"(No changes need to be saved)"); return Value::null(); }
            saveToFile(st, b.text());
            b.setModified(false);
            E->echo(L"Wrote " + *st.path);
            E->hooks.run(L"after-save-hook", b.name());
            return Value::null();
        };
        reg.define(std::move(c));
    }

    // write-file {path}: 保存先を替えて保存し、バッファ名をファイル名に。
    {
        Command c;
        c.name = L"write-file";
        c.doc = L"いまのバッファを別のファイルへ保存し、そのファイルのバッファにする";
        c.params = {Param::requiredString(L"path", L"ファイルのパス（~ 可）")};
        c.returnType = L"null";
        c.recordable = true;
        c.interactive = true;
        c.body = [E](const CallContext& cc) -> Value {
            Buffer& b = E->currentBuffer();
            std::wstring p = absolutePath(cc.string(L"path"), b.defaultDirectory());
            FileState& st = E->fileStateOf(b);
            st.path = p;
            b.setFilePath(p);
            b.setDefaultDirectory(directoryOf(p));
            saveToFile(st, b.text());
            b.setModified(false);
            std::vector<std::wstring> others;
            for (Buffer* o : E->buffers()) if (o != &b) others.push_back(o->name());
            std::wstring newName = uniqueBufferName(fileNameOf(p), others);
            b.setName(newName);
            E->modes.setBufferName(&b, newName);
            E->modes.applyModeForFile(&b, p);
            E->echo(L"Wrote " + p);
            E->hooks.run(L"after-save-hook", b.name());
            return Value::null();
        };
        reg.define(std::move(c));
    }

    // kill-buffer {name?}: 省略ならいまのバッファ。
    {
        Command c;
        c.name = L"kill-buffer";
        c.doc = L"バッファを閉じる（省略でいまのバッファ）";
        c.params = {Param::optional(L"name", L"string", L"バッファ名")};
        c.returnType = L"null";
        c.recordable = true;
        c.interactive = true;
        c.body = [E](const CallContext& cc) -> Value {
            std::wstring name = cc.has(L"name") ? cc.string(L"name") : E->currentBuffer().name();
            if (Buffer* b = E->findBuffer(name)) E->fileStates.erase(b);
            E->killBuffer(name);
            return Value::null();
        };
        // 引数無しの対話: nem.mac Builtins.swift は readString("Kill buffer (default <いま>): ", completion: .buffers(e).with { requireMatch = true })
        //   〈バッファ名・history "buffer"〉。空の入力ならいまのバッファ。
        c.collect = [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            if (const Value* v = args.get(L"name"); v && v->isString() && !v->s.empty()) { proceed(args); return; }
            if (!E->askString) throw NemError(L"kill-buffer: 引数 name が要ります（対話では集められません）");
            std::wstring cur = E->currentBuffer().name();
            AskOptions opts = bufferNameOptions(*E);
            opts.requireMatch = true;
            E->askString(L"Kill buffer (default " + cur + L"): ", L"buffer", [args, cur, proceed](const std::wstring& n) mutable {
                args.set(L"name", Value::string(n.empty() ? cur : n));
                proceed(args);
            }, opts);
        };
        reg.define(std::move(c));
    }

    // switch-to-buffer {name}: 無ければ作る。戻り値はバッファ名。
    {
        Command c;
        c.name = L"switch-to-buffer";
        c.doc = L"名前のバッファに切り替える（無ければ作る）。戻り値はバッファ名";
        c.params = {Param::requiredString(L"name", L"バッファ名")};
        c.returnType = L"string";
        c.returns = L"バッファ名";
        c.recordable = true;
        c.interactive = true;
        c.body = [E](const CallContext& cc) -> Value {
            std::wstring name = cc.string(L"name");
            E->getOrCreateBuffer(name);
            return Value::string(E->switchToBuffer(name).name());
        };
        // 引数無しの対話: nem.mac Builtins.swift は readString("Switch to buffer (default <他のバッファ>): ", completion: .buffers(e))
        //   〈バッファ名・requireMatch なし（無い名前は作る）・history "buffer"〉。既定は otherBuffer、無ければ *scratch*。空の入力なら既定。
        c.collect = [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            if (const Value* v = args.get(L"name"); v && v->isString() && !v->s.empty()) { proceed(args); return; }
            if (!E->askString) throw NemError(L"switch-to-buffer: 引数 name が要ります（対話では集められません）");
            Buffer* other = E->otherBufferFor(&E->currentBuffer());
            std::wstring def = other ? other->name() : std::wstring(L"*scratch*");
            E->askString(L"Switch to buffer (default " + def + L"): ", L"buffer", [args, def, proceed](const std::wstring& n) mutable {
                args.set(L"name", Value::string(n.empty() ? def : n));
                proceed(args);
            }, bufferNameOptions(*E));
        };
        reg.define(std::move(c));
    }

    // save-buffers-kill-terminal（C-x C-c）: nem.mac Builtins.swift と同じ。ファイルを持つ未保存のバッファが無ければそのまま終了、
    //   あれば "Modified buffers exist (a, b); exit anyway? (yes or no) " と尋ね、y で始まる答えなら終了、それ以外はエコーを消す。
    //   終了そのものは quitHandler（NemWin が差し込む）。外の口・AI からは呼べない（remote の never）。マクロには記録しない。
    {
        Command c;
        c.name = L"save-buffers-kill-terminal";
        c.doc = L"終了する（未保存があれば確かめる）";
        c.returnType = L"null";
        c.recordable = false;
        c.interactive = true;
        c.body = [E](const CallContext&) -> Value {
            std::wstring dirty;
            for (Buffer* b : E->buffers()) {
                auto it = E->fileStates.find(b);
                if (it == E->fileStates.end() || !it->second.path || !b->modified()) continue;
                if (!dirty.empty()) dirty += L", ";
                dirty += b->name();
            }
            if (dirty.empty()) { if (E->quitHandler) E->quitHandler(); return Value::null(); }
            if (!E->askString) throw NemError(L"save-buffers-kill-terminal: 未保存のバッファがあり、確かめを尋ねられません（対話でだけ呼べます）");
            E->askString(L"Modified buffers exist (" + dirty + L"); exit anyway? (yes or no) ", L"",
                         [E](const std::wstring& ans) {
                             if (!ans.empty() && (ans[0] == L'y' || ans[0] == L'Y')) { if (E->quitHandler) E->quitHandler(); }
                             else E->echo(L"");
                         });
            return Value::null();
        };
        reg.define(std::move(c));
    }

    // buffer-list は FrameCommands.cpp（Frames の bufferListValue。最近使っていない順・いまが末尾。台本 10）。
}

} // namespace nem
