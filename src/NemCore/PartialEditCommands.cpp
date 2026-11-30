// NemCore: 部分編集と FileIO の残りのコマンド（concepts.md §13.2・features.md §21・files-state.md §3.6。台本 08・15）。
//   buffer-lines・search-lines・replace-text・apply-patch（PartialEdit の部品を Editor のバッファに結び付ける。buffer 引数はここで解く）、
//   revert-buffer・revert-buffer-with-coding-system・describe-coding-system・set-buffer-file-coding-system、
//   set-option の 2 段の対話（options.md §1.4）。insert-file・delete-by-moving-to-trash は registry.json に無いので載せない。
//   Win32 の窓・描画に依存しない。
#include "NemCore/Editor.h"
#include "NemCore/PartialEdit.h"

#include <algorithm>

namespace nem {

namespace {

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

Param bufferParam() { return Param::optional(L"buffer", L"string", L"バッファ名（省略でいまのバッファ）", Value::string(L"")); }

// ファイルの状態（path が無ければ「このバッファは読み直せません」）。
FileState& fileStateOrThrow(Editor& ed, Buffer& b) {
    FileState& st = ed.fileStateOf(b);
    if (!st.path) {
        if (!b.filePath().empty()) st.path = b.filePath();
        else throw NemError(L"このバッファは読み直せません");
    }
    return st;
}

// ファイルを読み直して本文を置き換える（編集は捨てる。ポイントは末尾で切って保つ）。読んだ coding を返す。
FileCoding reloadInto(Buffer& b, FileState& st, std::optional<Encoding> forced) {
    LoadResult lr = loadFile(*st.path, forced);
    long long p = b.point();
    b.setText(lr.text);
    b.setPoint(std::min(p, static_cast<long long>(b.length())));
    b.setModified(false);
    st.lastWrite = lr.lastWrite;
    return lr.coding;
}

Value codingValue(const FileCoding& c) {
    Value v = Value::obj();
    v.set(L"coding", Value::string(c.codingName()));
    v.set(L"eol", Value::string(c.eolName()));
    v.set(L"bom", Value::boolean(c.bom));
    v.set(L"name", Value::string(c.name()));
    return v;
}

// C-x RET f・C-x RET r の対話（nem.mac Coding.swift の askCoding）: 1 つの文字列で尋ね（補完は codingNameCandidates。requireMatch なし・
//   履歴は既定の minibuffer）、末尾の -dos／-unix を eol に、残りを coding に割る。空なら何も置かない。
//   takesEol が偽（revert-buffer-with-coding-system は引数 eol を持たない）なら eol は捨てる（改行は読み直しで判定し直す。files-state.md §3.6）。
std::function<void(const std::optional<long long>&, Value, const std::function<void(Value)>&)>
askCoding(Editor* E, const wchar_t* prompt, bool takesEol) {
    return [E, prompt, takesEol](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
        if (args.get(L"coding") || args.get(L"eol")) { proceed(args); return; }
        if (!E->askString) throw NemError(L"引数 coding が要ります（対話では集められません）");
        AskOptions opts;
        opts.candidates = codingNameCandidates();
        E->askString(prompt, L"minibuffer", [args, proceed, takesEol](const std::wstring& input) mutable {
            std::wstring n = input;
            for (wchar_t& c : n) if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
            const wchar_t* eol = nullptr;
            if (n.size() >= 4 && n.compare(n.size() - 4, 4, L"-dos") == 0) { eol = L"crlf"; n.erase(n.size() - 4); }
            else if (n.size() >= 5 && n.compare(n.size() - 5, 5, L"-unix") == 0) { eol = L"lf"; n.erase(n.size() - 5); }
            if (eol && takesEol) args.set(L"eol", Value::string(eol));
            if (!n.empty()) args.set(L"coding", Value::string(n));
            proceed(args);
        }, opts);
    };
}

} // namespace

void registerPartialEditCommands(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;

    // ---- 部分編集（§13.2。buffer 引数はここで解く。無い名前は「No such buffer: <名前>」） ----

    def(reg, L"buffer-lines", L"バッファの行を行番号（1 始まり）つきで一部だけ返す（大きなファイルを部分ごとに読む）",
        {Param::optional(L"start", L"integer", L"最初の行（1 始まり）", Value::integer(1)),
         Param::optional(L"count", L"integer", L"行の数", Value::integer(200)),
         Param::optional(L"buffer", L"string", L"バッファ名（省略でいまのバッファ）", Value::null())},
        L"string", false, L"read", false,
        [E](const CallContext& cc) -> Value {
            Buffer& b = E->resolveBuffer(cc.string(L"buffer"));
            return Value::string(bufferLines(b, cc.integer(L"start", 1), cc.integer(L"count", 200)));
        });
    if (Command* c = reg.findMutable(L"buffer-lines")) c->returns = L"「行番号| 本文」の行と、全体の行数";

    def(reg, L"search-lines", L"正規表現に合う行を行番号つきで返す（limit 件まで）",
        {Param::requiredString(L"regexp", L"正規表現（ICU）"),
         Param::optional(L"limit", L"integer", L"件数の上限", Value::integer(100)), bufferParam()},
        L"string", false, L"read", false,
        [E](const CallContext& cc) -> Value {
            Buffer& b = E->resolveBuffer(cc.string(L"buffer"));
            return Value::string(searchLines(b, cc.string(L"regexp"), cc.integer(L"limit", 100)));
        });

    def(reg, L"replace-text", L"完全一致の文字列を置き換える（all でなければ 1 か所だけ）",
        {Param::requiredString(L"old", L"置き換える前の文字列"), Param::requiredString(L"new", L"置き換えた後の文字列"),
         Param::optional(L"all", L"boolean", L"すべて置き換える", Value::boolean(false)), bufferParam()},
        L"string", true, L"write", false,
        [E](const CallContext& cc) -> Value {
            Buffer& b = E->resolveBuffer(cc.string(L"buffer"));
            if (b.readOnly() || E->modes.isReadOnly(&b)) throw NemError(L"Buffer is read-only: " + b.name());
            return Value::string(replaceText(b, cc.string(L"old"), cc.string(L"new"), cc.boolean(L"all", false)));
        });

    def(reg, L"apply-patch", L"unified diff を当てる",
        {Param::requiredString(L"patch", L"unified diff"), bufferParam()}, L"string", true, L"write", false,
        [E](const CallContext& cc) -> Value {
            Buffer& b = E->resolveBuffer(cc.string(L"buffer"));
            if (b.readOnly() || E->modes.isReadOnly(&b)) throw NemError(L"Buffer is read-only: " + b.name());
            std::wstring echo;
            std::wstring r = applyPatch(b, cc.string(L"patch"), &echo);
            if (!echo.empty()) E->echo(echo);
            return Value::string(r);
        });

    // ---- 読み直しと文字コード（files-state.md §3.6） ----

    // revert-buffer: 一覧のバッファ（Dired）はその読み直し方。ファイルのバッファは、指定して読んだ文字コードがあればそれで、無ければ判定し直す。
    def(reg, L"revert-buffer", L"ファイルから読み直す（編集は捨てる）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value {
            Buffer& b = E->currentBuffer();
            if (b.majorMode == L"dired-mode" && E->dired) { E->dired->revert(); E->syncPointToWindow(); return Value::null(); }
            // *compilation*・*grep*: 同じコマンドを同じディレクトリでもう一度
            if (E->compile && (b.majorMode == L"compilation-mode" || b.majorMode == L"grep-mode")) {
                if (CompilationState* run = E->compile->stateOf(b.name())) {
                    const std::wstring name = run->bufferName, command = run->command, directory = run->directory;
                    const bool isGrep = run->isGrep;
                    E->compile->startInBuffer(name, command, directory, isGrep);
                    return Value::null();
                }
            }
            if (b.majorMode == L"customize-mode") { E->registry.call(L"customize-refresh"); return Value::null(); }
            if (b.majorMode == L"buffer-menu-mode") { E->registry.call(L"list-buffers"); return Value::null(); }
            FileState& st = fileStateOrThrow(*E, b);
            FileCoding read = reloadInto(b, st, st.readExplicit);
            st.coding = st.saveExplicit ? *st.saveExplicit : read;
            E->syncPointToWindow();
            E->echo(L"Reverted " + fileNameOf(*st.path) + L" (" + read.name() + L")");
            return Value::null();
        });

    def(reg, L"revert-buffer-with-coding-system", L"文字コードを指定してファイルから読み直す（C-x RET r。省略なら判定し直す）",
        {Param::optional(L"coding", L"string", L"utf-8・utf-8-with-signature・cp932（末尾に -unix・-dos を付けてよい）", Value::string(L""))},
        L"null", true, L"write", true,
        [E](const CallContext& cc) -> Value {
            Buffer& b = E->currentBuffer();
            FileState& st = fileStateOrThrow(*E, b);
            std::wstring coding = cc.string(L"coding");
            FileCoding read;
            if (coding.empty()) {
                st.readExplicit.reset();
                read = reloadInto(b, st, std::nullopt);
                st.coding = st.saveExplicit ? *st.saveExplicit : read;
            } else {
                ParsedCodingName pc = parseCodingName(coding);
                st.readExplicit = pc.encoding;
                st.saveExplicit.reset();
                read = reloadInto(b, st, pc.encoding);
                st.coding = read;
            }
            E->syncPointToWindow();
            E->echo(L"Reverted " + fileNameOf(*st.path) + L" (" + read.name() + L")");
            return Value::null();
        });

    def(reg, L"describe-coding-system", L"いまのバッファの coding {coding, eol, bom, name}", {}, L"object", false, L"read", false,
        [E](const CallContext&) -> Value {
            Buffer& b = E->currentBuffer();
            auto it = E->fileStates.find(&b);
            FileCoding c = it != E->fileStates.end() ? it->second.coding : FileCoding::defaults();
            E->echo(L"Coding system: " + c.name());
            return codingValue(c);
        });

    def(reg, L"set-buffer-file-coding-system", L"保存のときの coding を変える（C-x RET f。どちらも省略可＝変えない）",
        {Param::optional(L"coding", L"string", L"utf-8・utf-8-with-signature・cp932（末尾に -unix・-dos を付けてよい）", Value::string(L"")),
         Param::optional(L"eol", L"string", L"lf・crlf（unix・dos も可）", Value::string(L""))},
        L"null", true, L"write", true,
        [E](const CallContext& cc) -> Value {
            Buffer& b = E->currentBuffer();
            FileState& st = E->fileStateOf(b);
            std::wstring coding = cc.string(L"coding");
            std::wstring eol = cc.string(L"eol");
            FileCoding c = st.coding;
            if (!coding.empty()) {
                ParsedCodingName pc = parseCodingName(coding);
                c.encoding = pc.encoding;
                c.bom = pc.bom; // 名前で決まる（utf-8-with-signature なら付け、ほかは外す）
                if (pc.lineEnding) c.lineEnding = *pc.lineEnding;
            }
            if (!eol.empty()) c.lineEnding = parseEolName(eol);
            st.coding = c;
            st.saveExplicit = c;
            b.setModified(true);
            E->echo(L"Coding system: " + c.name());
            return Value::null();
        });

    reg.findMutable(L"revert-buffer-with-coding-system")->collect =
        askCoding(E, L"Coding system for visited file (utf-8, cp932): ", false);
    reg.findMutable(L"set-buffer-file-coding-system")->collect =
        askCoding(E, L"Coding system for saving file (utf-8, utf-8-with-signature, cp932, -unix/-dos): ", true);

    // ---- set-option の 2 段の対話（options.md §1.4）。本体は OptionRegistry::setOption ----
    {
        Command c;
        c.name = L"set-option";
        c.doc = L"設定項目に値を入れる（C-u で バッファごと）";
        c.params = {Param::requiredString(L"name", L"設定項目の名前"),
                    Param{L"value", L"any", L"値（型は項目の宣言どおり）", std::nullopt}, // 必須（type any）
                    Param::optional(L"local", L"boolean", L"バッファごとの値にする（C-u）", Value::boolean(false))};
        c.returnType = L"null";
        c.recordable = true;
        c.interactive = true;
        c.remote = L"write";
        c.body = [E](const CallContext& cc) -> Value {
            std::wstring name = cc.string(L"name");
            const Value* v = cc.arg(L"value");
            Value val = v ? *v : Value::null();
            bool local = cc.boolean(L"local", false);
            E->options.setOption(name, val, local, local ? E->currentBufferId() : nullptr);
            E->echo(name + L" = " + val.description());
            return Value::null();
        };
        // 対話: 1 段目「Set option: 」で名前、2 段目「Set <name> to (<type>, now <value>): 」で値（読み方は parseInput）。C-u は local。
        //   nem.mac Options.swift: 1 段目は optionNames の補完〈設定項目名・spaceCompletes・requireMatch・history "option"・asciiOnly〉、
        //   2 段目は補完なし（履歴は既定の minibuffer）。
        c.collect = [E](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
            if (prefix) args.set(L"local", Value::boolean(true));
            auto askValue = [E, proceed](Value a) {
                const Value* n = a.get(L"name");
                std::wstring name = (n && n->isString()) ? n->s : L"";
                const Value* v = a.get(L"value");
                if (v && !v->isNull()) { proceed(a); return; }
                const OptionDecl* decl = E->options.find(name);
                if (!decl) throw NemError(L"設定項目がありません: " + name);
                if (!E->askString) throw NemError(L"引数 value が要ります（対話では集められません）");
                std::wstring now = E->options.value(name, E->currentBufferId()).description();
                E->askString(L"Set " + name + L" to (" + decl->type + L", now " + now + L"): ", L"minibuffer",
                             [E, a, proceed, decl](const std::wstring& input) mutable {
                                 a.set(L"value", E->options.parseInput(*decl, input));
                                 proceed(a);
                             });
            };
            const Value* n = args.get(L"name");
            if (n && n->isString() && !n->s.empty()) { askValue(args); return; }
            if (!E->askString) throw NemError(L"引数 name が要ります（対話では集められません）");
            AskOptions opts;
            opts.candidates = E->options.names();
            opts.requireMatch = true;
            opts.asciiOnly = true;
            opts.spaceCompletes = true;
            E->askString(L"Set option: ", L"option", [args, askValue](const std::wstring& input) mutable {
                args.set(L"name", Value::string(input));
                askValue(args);
            }, opts);
        };
        reg.define(std::move(c));
    }
}

} // namespace nem
