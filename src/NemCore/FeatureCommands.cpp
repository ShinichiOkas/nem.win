// NemCore: 機能群（features.md）のコマンドを Param/Value 版で登録簿へ載せる（registry.json の params・returnType・remote に一致）。
//   shell-command・compile・grep・Dired・customize・help の 40 件。本体はエンジン（ShellCommand/Compile/Grep/Dired/Customize/Help）のメソッド。
//   エンジン自身の registerCommands（引数なしの旧い define）の後に呼び、同じ名前を上書きする。list-commands は registry.json に無いので触らない。
//   Win32 の窓・描画に依存しない。
#include "NemCore/Editor.h"
#include "NemCore/KeyName.h"
#include "NemCore/SurvivalCard.h"
#include "NemCore/TerminalSession.h"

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

// collect（引数無しの対話で集める処理）付き。
void def(CommandRegistry& reg, const wchar_t* name, const wchar_t* doc, std::vector<Param> params, const wchar_t* returnType,
         bool recordable, const wchar_t* remote, bool interactive, std::function<Value(const CallContext&)> body,
         std::function<void(const std::optional<long long>&, Value, const std::function<void(Value)>&)> collect) {
    Command c;
    c.name = name;
    c.doc = doc;
    c.params = std::move(params);
    c.returnType = returnType;
    c.recordable = recordable;
    c.interactive = interactive;
    c.remote = remote;
    c.body = std::move(body);
    c.collect = std::move(collect);
    reg.define(std::move(c));
}

// 文字列の引数 1 つ（param）を、無ければミニバッファで尋ねて集める collect（set-option の 1 段目と同じ作法）。
//   history は履歴の名前（nem.mac の CompletionTable.history に合わせる）。
//   makeOptions は尋ねる時点で AskOptions（補完候補・requireMatch・asciiOnly・spaceCompletes）を作る（候補は宣言が増えても追従する）。無ければ補完なし。
std::function<void(const std::optional<long long>&, Value, const std::function<void(Value)>&)>
askOneString(Editor* E, const wchar_t* param, std::wstring prompt, std::wstring history,
             std::function<AskOptions()> makeOptions = nullptr) {
    return [E, param, prompt, history, makeOptions](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
        const Value* v = args.get(param);
        if (v && v->isString() && !v->s.empty()) { proceed(args); return; }
        if (!E->askString) throw NemError(std::wstring(L"引数 ") + param + L" が要ります（対話では集められません）");
        AskOptions opts = makeOptions ? makeOptions() : AskOptions{};
        E->askString(prompt, history, [args, param, proceed](const std::wstring& input) mutable {
            args.set(param, Value::string(input));
            proceed(args);
        }, opts);
    };
}

// M-!・M-| の対話（nem.mac ShellCommand.swift の askCmd）: 前置引数（C-u）があれば flag（insert・replace）を真にして、
//   command を履歴 shell-command で尋ねる。履歴に足すのは本体（shellCommand／shellCommandOnRegion）。
std::function<void(const std::optional<long long>&, Value, const std::function<void(Value)>&)>
askShellCommand(Editor* E, const wchar_t* prompt, const wchar_t* flag) {
    return [E, prompt, flag](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
        if (prefix) args.set(flag, Value::boolean(true));
        if (const Value* v = args.get(L"command"); v && v->isString()) { proceed(args); return; }
        if (!E->askString) throw NemError(L"引数 command が要ります（対話では集められません）");
        E->askString(prompt, L"shell-command", [args, proceed](const std::wstring& input) mutable {
            args.set(L"command", Value::string(input));
            proceed(args);
        }, AskOptions{});
    };
}

// nem.mac Options.swift の optionNames: 設定項目の名前の補完〈spaceCompletes・requireMatch・history "option"・asciiOnly〉。
AskOptions optionNameOptions(Editor* E) {
    AskOptions o;
    o.candidates = E->options.names();
    o.requireMatch = true;
    o.asciiOnly = true;
    o.spaceCompletes = true;
    return o;
}

// nem.mac Completion.swift の commands: 実装済みのコマンド名の補完〈spaceCompletes・requireMatch・history "command"・asciiOnly〉。
AskOptions commandNameOptions(Editor* E) {
    AskOptions o;
    for (const std::wstring& n : E->registry.names()) {
        const Command* c = E->registry.find(n);
        if (c && c->implemented) o.candidates.push_back(n);
    }
    o.requireMatch = true;
    o.asciiOnly = true;
    o.spaceCompletes = true;
    return o;
}

// nem.mac Customize.swift の customize-group: 群の一覧 + "faces"〈requireMatch。履歴は既定の minibuffer〉。
AskOptions groupNameOptions(Editor* E) {
    AskOptions o;
    for (const std::wstring& n : E->options.names()) {
        const OptionDecl* d = E->options.find(n);
        if (!d) continue;
        if (std::find(o.candidates.begin(), o.candidates.end(), d->group) == o.candidates.end()) o.candidates.push_back(d->group);
    }
    o.candidates.push_back(L"faces");
    o.requireMatch = true;
    return o;
}

// 省略可の文字列（既定 null＝値なし）。
Param optStr(const wchar_t* name, const wchar_t* doc) { return Param::optional(name, L"string", doc, Value::null()); }

std::optional<std::wstring> optArg(const CallContext& cc, const wchar_t* name) {
    if (!cc.has(name)) return std::nullopt;
    return cc.string(name);
}

// 引数なしの対話のコマンドで、ミニバッファの口が無いとき（台本・外の口）。
[[noreturn]] void cannotAsk(const wchar_t* what) {
    throw NemError(std::wstring(L"引数 ") + what + L" が要ります（対話では集められません）");
}

} // namespace

void registerFeatureCommands(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;

    // help の where-is はいまのバッファで実際に効くキー（commands.md §11.5）。端末の char モードでは C-x・M-x・C-c で始まる列だけが効く。
    if (E->help) E->help->keysFor = [E](const std::wstring& cmd) -> std::optional<std::wstring> {
        const TerminalBuffer* t = E->terminalHost_ ? E->terminalHost().find(&E->currentBuffer()) : nullptr;
        const bool charMode = t && t->modeName() == L"Term:char";
        for (const std::wstring& sequence : whereIsAll(E->keymaps.stack(), cmd)) {
            if (charMode) {
                const std::vector<std::wstring> keys = key::splitSequence(sequence);
                if (keys.empty() || (keys[0] != L"C-x" && keys[0] != L"M-x" && keys[0] != L"C-c")) continue;
            }
            return sequence;
        }
        return std::nullopt;
    };

    // ---- shell-command（§4） ----
    def(reg, L"shell-command", L"シェルのコマンドを走らせる（M-!）。& で終われば端末で。戻り値 {status, output, timedOut} か端末のバッファ名",
        {Param::requiredString(L"command", L"コマンド行"), Param::optional(L"insert", L"boolean", L"出力をポイントに挿す（C-u）", Value::boolean(false))},
        L"object|string", true, L"write", true,
        [E](const CallContext& cc) -> Value { return shellCommand(E->host, cc.string(L"command"), cc.boolean(L"insert", false)); },
        askShellCommand(E, L"Shell command: ", L"insert"));

    def(reg, L"shell-command-on-region", L"領域をシェルのコマンドの標準入力に渡す（M-|）。戻り値 {status, output, timedOut}",
        {Param::requiredString(L"command", L"コマンド行"), Param::optional(L"replace", L"boolean", L"領域を出力で置き換える（C-u）", Value::boolean(false))},
        L"object", true, L"write", true,
        [E](const CallContext& cc) -> Value { return shellCommandOnRegion(E->host, cc.string(L"command"), cc.boolean(L"replace", false)); },
        askShellCommand(E, L"Shell command on region: ", L"replace"));

    // ---- compile（§5） ----
    def(reg, L"compile", L"ビルドする（*compilation*。裏で走る）。command・directory を省けばプロジェクトの既定",
        {optStr(L"command", L"コマンド行（省略でプロジェクトの既定）"), optStr(L"directory", L"走らせるディレクトリ（省略でプロジェクトの根）")},
        L"object", true, L"write", true,
        [E](const CallContext& cc) -> Value { return E->compile->compile(cc.string(L"command"), cc.string(L"directory")); },
        // M-x compile は「Compile command: 」と尋ねる（既定のコマンドを入力欄に入れて。nem.mac Compile.swift）。
        //   尋ねる口が無ければ（台本・検査）既定のまま走らせる。
        [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            const Value* given = args.get(L"command");
            if ((given && given->isString() && !given->s.empty()) || !E->askString) { proceed(args); return; }
            const auto defaults = E->compile->defaultCompileCommand(E->currentBuffer().defaultDirectory());
            const Value* dir = args.get(L"directory");
            if (!dir || !dir->isString() || dir->s.empty()) args.set(L"directory", Value::string(defaults.second));
            AskOptions opts;
            opts.initial = defaults.first;
            E->askString(L"Compile command: ", L"compile", [args, proceed](const std::wstring& input) mutable {
                args.set(L"command", Value::string(input));
                proceed(args);
            }, opts);
        });
    def(reg, L"recompile", L"最後のコンパイルを同じディレクトリでもう一度（g）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->compile->recompile(); return Value::null(); });
    def(reg, L"kill-compilation", L"走っているコンパイルを止める", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->compile->killCompilation(); return Value::null(); });
    def(reg, L"next-error", L"次のエラーの場所へ（M-g n）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value { E->compile->nextError(cc.integer(L"count", 1)); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"previous-error", L"前のエラーの場所へ（M-g p）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value { E->compile->previousError(cc.integer(L"count", 1)); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"compile-goto-error", L"ポイントの行のエラーへ（RET）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->compile->compileGotoError(); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"compilation-next-error", L"*compilation* の中で次のエラーの行へ（n）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->compile->compilationNextError(1); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"compilation-previous-error", L"*compilation* の中で前のエラーの行へ（p）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->compile->compilationPreviousError(1); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"project-info", L"プロジェクトの根・種類・既定のコマンド（無ければ null）", {}, L"object|null", false, L"read", false,
        [E](const CallContext&) -> Value { return E->compile->projectInfo(); });

    // ---- grep（§6） ----
    def(reg, L"grep", L"grep を走らせる（*grep*）。pattern を与えれば待って結果を返す。command だけなら裏で走らせ null",
        {optStr(L"pattern", L"検索の正規表現"), optStr(L"directory", L"ディレクトリ（省略でいまのバッファのもの）"),
         optStr(L"command", L"コマンド行（grep-command の代わり）"), Param::optional(L"limit", L"integer", L"結果の行数の上限", Value::integer(200))},
        L"string|null", true, L"write", true,
        [E](const CallContext& cc) -> Value {
            return E->grep->grep(optArg(cc, L"pattern"), optArg(cc, L"directory"), optArg(cc, L"command"), cc.integer(L"limit", 200));
        },
        // M-x grep は「Run grep (like this): 」と尋ねる（grep-command を入力欄に入れて。nem.mac Grep.swift）。
        [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            const auto given = [&args](const wchar_t* key) { const Value* v = args.get(key); return v && v->isString() && !v->s.empty(); };
            if (given(L"pattern") || given(L"command") || !E->askString) { proceed(args); return; }
            AskOptions opts;
            opts.initial = E->grep->grepCommand() + L" ";
            E->askString(L"Run grep (like this): ", L"grep", [args, proceed](const std::wstring& input) mutable {
                args.set(L"command", Value::string(completeInteractiveGrepInput(input)));
                proceed(args);
            }, opts);
        });

    // ---- Dired（§7） ----
    def(reg, L"dired", L"ディレクトリを Dired で開く（C-x d）。戻り値はバッファ名",
        {Param::requiredString(L"directory", L"ディレクトリ（~ 可）")}, L"string", true, L"write", true,
        [E](const CallContext& cc) -> Value { return E->dired->dired(cc.string(L"directory")); },
        // 引数無しの対話: nem.mac は ask("Dired (directory): "、初期値はいまのディレクトリ)。
        askOneString(E, L"directory", L"Dired (directory): ", L"file", [E] {
            AskOptions o;
            o.initial = displayPath(E->currentBuffer().defaultDirectory());
            if (!o.initial.empty() && o.initial.back() != L'\\' && o.initial.back() != L'/') o.initial += o.initial == L"~" ? L"/" : L"\\";
            return o;
        }));
    def(reg, L"dired-list", L"Dired の中身 {directory, entries}", {}, L"object", false, L"read", false,
        [E](const CallContext&) -> Value { return E->dired->diredList(); });
    def(reg, L"dired-flag-file-deletion", L"削除の印 D を付ける（d）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value { E->dired->flagFileDeletion(cc.integer(L"count", 1)); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"dired-unmark", L"印を外す（u）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value { E->dired->unmark(cc.integer(L"count", 1)); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"dired-do-flagged-delete", L"D の印のファイルを削除する（x）。戻り値は消した数",
        {Param::optional(L"confirm", L"boolean", L"確認せずに消す", Value::boolean(false))}, L"integer", true, L"write", true,
        [E](const CallContext& cc) -> Value { return E->dired->doFlaggedDelete(cc.boolean(L"confirm", false)); },
        // 引数無しの対話（nem.mac Dired.swift の interactive）: 印が無ければ echo だけ。あれば「Move to Trash <名前>? (yes or no) 」と尋ね、y で始まれば confirm: true で消す。
        [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            if (const Value* c = args.get(L"confirm"); c && c->isBool() && c->b) { proceed(args); return; }
            std::vector<std::wstring> names = E->dired->flaggedNames();
            if (names.empty()) { E->dired->doFlaggedDelete(false); return; } // 「(No deletions requested)」を echo して 0 を返す
            if (!E->askString) throw NemError(L"dired-do-flagged-delete: confirm が要ります（対話では集められません）");
            std::sort(names.begin(), names.end());
            const std::wstring verb = E->dired->movesToTrash() ? L"Move to Trash " : L"Delete ";
            const std::wstring what = names.size() == 1 ? names[0] : std::to_wstring(names.size()) + L" files";
            E->askString(verb + what + L"? (yes or no) ", L"minibuffer", [E, args, proceed](const std::wstring& input) mutable {
                if (!input.empty() && (input[0] == L'y' || input[0] == L'Y')) { args.set(L"confirm", Value::boolean(true)); proceed(args); }
                else E->echo(L"");
            });
        });
    def(reg, L"dired-find-file", L"ポイントの行のファイル・ディレクトリを開く（RET）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->dired->findFile(); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"dired-up-directory", L"親のディレクトリへ（^）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->dired->upDirectory(); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"dired-sort-toggle-or-edit", L"名前順と日付順を切り替える（s）", {}, L"null", true, L"write", false,
        [E](const CallContext&) -> Value { E->dired->sortToggle(); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"dired-next-line", L"次の項目へ（n）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value { E->dired->nextLine(cc.integer(L"count", 1)); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"dired-previous-line", L"前の項目へ（p）", {Param::count()}, L"null", true, L"write", false,
        [E](const CallContext& cc) -> Value { E->dired->previousLine(cc.integer(L"count", 1)); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"dired-do-copy", L"ポイントの行のファイルを写す（C）", {Param::requiredString(L"to", L"写す先（~ 可）")}, L"null", true, L"write", true,
        [E](const CallContext& cc) -> Value { E->dired->doCopy(cc.string(L"to")); return Value::null(); },
        // 引数無しの対話: nem.mac は「Copy <名前> to: 」（初期値はいまのディレクトリ）。ファイルの行でなければ尋ねる前に誤り。
        [E](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
            const Value* v = args.get(L"to");
            if (v && v->isString() && !v->s.empty()) { proceed(args); return; }
            const std::wstring name = E->dired->copySourceName();
            if (!E->askString) throw NemError(L"引数 to が要ります（対話では集められません）");
            AskOptions o;
            o.initial = displayPath(E->currentBuffer().defaultDirectory());
            if (!o.initial.empty() && o.initial.back() != L'\\' && o.initial.back() != L'/') o.initial += o.initial == L"~" ? L"/" : L"\\";
            E->askString(L"Copy " + name + L" to: ", L"file", [args, proceed](const std::wstring& input) mutable {
                args.set(L"to", Value::string(input));
                proceed(args);
            }, o);
        });

    // ---- customize（§17） ----
    def(reg, L"customize", L"設定項目と顔を *Customize* に並べる", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value { E->customize->customize(); return Value::null(); });
    // 引数無しの対話: nem.mac Customize.swift は readString("Customize group: ", .list(群の一覧 + "faces", requireMatch: true))（履歴は既定の minibuffer）。
    def(reg, L"customize-group", L"群の設定項目を並べる", {Param::requiredString(L"group", L"群の名前")}, L"null", false, L"write", true,
        [E](const CallContext& cc) -> Value { E->customize->customizeGroup(cc.string(L"group")); return Value::null(); },
        askOneString(E, L"group", L"Customize group: ", L"minibuffer", [E] { return groupNameOptions(E); }));
    // 引数無しの対話: nem.mac は readString("Customize option: ", 設定項目の名前の補完〈spaceCompletes・requireMatch・history "option"・asciiOnly〉)。
    def(reg, L"customize-option", L"1 つの設定項目を出す", {Param::requiredString(L"name", L"設定項目の名前")}, L"null", false, L"write", true,
        [E](const CallContext& cc) -> Value { E->customize->customizeOption(cc.string(L"name")); return Value::null(); },
        askOneString(E, L"name", L"Customize option: ", L"option", [E] { return optionNameOptions(E); }));
    def(reg, L"save-options", L"変えた設定項目と顔を custom.json へ保存する。戻り値は保存先", {}, L"string", true, L"write", false,
        [E](const CallContext&) -> Value {
            const std::wstring path = E->customize->saveOptions();
            E->echo(L"Wrote " + path);
            return Value::string(path);
        });
    def(reg, L"customize-set", L"ポイントの項目の値を変える（RET。真偽値は切り替え、ほかはミニバッファで尋ねる）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value {
            Value q = E->customize->customizeSet(std::nullopt);
            if (q.isObject()) {
                // 問い {prompt, initial} が返った（真偽値でない項目）。nem.mac Customize.swift は readString("Set <名> (<型>): ", initial: 現在値)・
                //   readString("Face <名> (例: …): ", initial: 顔の文言)〈補完なし・履歴は既定の minibuffer〉。ミニバッファで尋ねる。無ければエコーに出す。
                const Value* p = q.get(L"prompt");
                const Value* ini = q.get(L"initial");
                std::wstring prompt = (p && p->isString()) ? p->s : L"";
                AskOptions opts;
                opts.initial = (ini && ini->isString()) ? ini->s : L"";
                if (E->askString) E->askString(prompt, L"minibuffer", [E](const std::wstring& input) { E->customize->customizeSet(input); }, opts);
                else E->echo(prompt + opts.initial);
            }
            return Value::null();
        });
    def(reg, L"customize-save", L"ポイントの項目を保存する（s）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value { E->customize->customizeSave(); return Value::null(); });
    def(reg, L"customize-reset", L"ポイントの項目を既定に戻す（r）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value { E->customize->customizeReset(); return Value::null(); });
    def(reg, L"customize-next", L"次の項目へ（n・TAB）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value { E->customize->customizeNext(1); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"customize-previous", L"前の項目へ（p・S-TAB）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value { E->customize->customizePrevious(1); E->syncPointToWindow(); return Value::null(); });
    def(reg, L"customize-refresh", L"*Customize* を作り直す（g）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value { E->customize->customizeRefresh(); return Value::null(); });

    // ---- help（§11。<f1>） ----
    // 引数無しの対話: nem.mac Builtins.swift は ask("name", "Describe command: ", completion: .commands)〈実装済みのコマンド名・spaceCompletes・requireMatch・history "command"・asciiOnly〉。
    def(reg, L"describe-command", L"コマンドの説明（<f1> f）。対話なら *Help* にも出す", {Param::requiredString(L"name", L"コマンド名")},
        L"string", false, L"read", true,
        [E](const CallContext& cc) -> Value { return E->help->describeCommand(cc.string(L"name"), cc.calledInteractively); },
        askOneString(E, L"name", L"Describe command: ", L"command", [E] { return commandNameOptions(E); }));
    // describe-key・describe-key-briefly は引数なし（registry.json）。
    //   nem.mac Help.swift は readKeySequence("Describe the following key: ")・readKeySequence("Describe key briefly: ")（キーを 1 つずつ読み、
    //   束縛に届いたら止まる）。中核の口は Editor::readKeySequence（NemWin が差し込む。キーを押して読む作り）。
    //   未差し込み（台本・selftest）なら askString に落とし、キー列を文字列（"C-x C-f" など）で受ける（補完なし・履歴に足さない）。
    auto readKeys = [E](const wchar_t* prompt, std::function<void(const std::wstring&)> done) {
        if (E->readKeySequence) { E->readKeySequence(prompt, std::move(done)); return; }
        if (!E->askString) cannotAsk(L"key");
        E->askString(prompt, L"", std::move(done));
    };
    def(reg, L"describe-key", L"キー列が走らせるコマンドとその説明を示す（<f1> k）", {}, L"null", false, L"write", false,
        [E, readKeys](const CallContext&) -> Value {
            readKeys(L"Describe the following key: ", [E](const std::wstring& seq) {
                std::wstring brief = E->keymaps.describeKeyBriefly(seq);
                std::optional<std::wstring> cmd;
                const std::wstring tag = L" runs the command ";
                size_t p = brief.find(tag);
                if (p != std::wstring::npos) cmd = brief.substr(p + tag.size());
                E->help->describeKey(seq, cmd, false);
            });
            return Value::null();
        });
    def(reg, L"describe-key-briefly", L"キー列が走らせるコマンドの名前だけ示す（<f1> c）", {}, L"null", false, L"write", false,
        [E, readKeys](const CallContext&) -> Value {
            readKeys(L"Describe key briefly: ", [E](const std::wstring& seq) { E->echo(E->keymaps.describeKeyBriefly(seq)); });
            return Value::null();
        });
    // describe-option の本文は OptionRegistry::describeOption（Options.cpp）が正（バッファごとの値を知れる側）。*Help* に出し null を返す（registry.json）。
    //   引数無しの対話: nem.mac Options.swift は readString("Describe option: ", 設定項目の名前の補完〈spaceCompletes・requireMatch・history "option"・asciiOnly〉)。
    def(reg, L"describe-option", L"設定項目の説明を *Help* に出す", {Param::requiredString(L"name", L"設定項目の名前")}, L"null", false, L"write", true,
        [E](const CallContext& cc) -> Value {
            std::wstring text = E->options.describeOption(cc.string(L"name"), E->currentBufferId());
            if (E->host.showSpecialBuffer) E->host.showSpecialBuffer(L"*Help*", text, L"help-mode");
            return Value::null();
        },
        askOneString(E, L"name", L"Describe option: ", L"option", [E] { return optionNameOptions(E); }));
    // 引数無しの対話: nem.mac Help.swift は ask("pattern", "Search for a command (word or regexp): ")（補完なし・履歴は既定の minibuffer）。
    def(reg, L"apropos-command", L"名前・説明が合うコマンドを *Apropos* に並べる（<f1> a）。戻り値は名前の配列",
        {Param::requiredString(L"pattern", L"正規表現")}, L"array", false, L"write", true,
        [E](const CallContext& cc) -> Value { return E->help->aproposCommand(cc.string(L"pattern")); },
        askOneString(E, L"pattern", L"Search for a command (word or regexp): ", L"minibuffer"));
    // 引数無しの対話: nem.mac Help.swift は ask("name", "Where is command: ", completion: .commands)〈実装済みのコマンド名・spaceCompletes・requireMatch・history "command"・asciiOnly〉。
    def(reg, L"where-is", L"コマンドに割り当てられたキーを示す（<f1> w）。無ければ null", {Param::requiredString(L"name", L"コマンド名")},
        L"string|null", false, L"write", true,
        [E](const CallContext& cc) -> Value {
            std::wstring name = cc.string(L"name");
            Value r = E->help->whereIs(name);
            if (cc.calledInteractively) E->echo(r.isString() ? name + L" is on " + r.s : name + L" is not on any key");
            return r;
        },
        askOneString(E, L"name", L"Where is command: ", L"command", [E] { return commandNameOptions(E); }));
    def(reg, L"help-for-help", L"ヘルプの一覧を *Help* に出す（<f1> <f1>）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value { E->help->helpForHelp(); return Value::null(); });

    // describe-mode・describe-bindings は *Help* に出して null を返す（registry.json・features.md §15）。
    //   キーの役・モードの役の登録（文字列を返すだけ）を上書きする。
    def(reg, L"describe-mode", L"いまのバッファのモードの説明とキーを *Help* に出す", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value {
            const std::wstring text = E->modes.describeMode(E->currentBufferId());
            if (E->host.showSpecialBuffer) E->host.showSpecialBuffer(L"*Help*", text, L"help-mode");
            return Value::null();
        });
    // 並びは nem.mac Help.swift: マイナーモード → メジャーモードの子 → 親 → 全体。
    def(reg, L"describe-bindings", L"いまのバッファで効くキーの一覧を *Help* に出す（<f1> b）", {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value {
            const BufferId id = E->currentBufferId();
            auto lines = [](const Keymap& map) {
                std::wstring t;
                for (const auto& [sequence, command] : map.bindings()) {
                    std::wstring k = sequence;
                    if (k.size() < 16) k.append(16 - k.size(), L' ');
                    t += L"  " + k + L" " + command + L"\n";
                }
                return t;
            };
            std::wstring t;
            const std::vector<std::wstring> minors = E->modes.enabledMinorModes(id);
            for (auto it = minors.rbegin(); it != minors.rend(); ++it) {
                const Keymap* map = E->modes.minorKeymap(*it);
                if (map && !map->empty()) t += L"マイナーモード " + *it + L":\n" + lines(*map) + L"\n";
            }
            const std::vector<std::wstring> chain = E->modes.chain(E->modes.state(id).major);
            for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
                const Keymap* map = E->modes.majorKeymap(*it);
                if (map && !map->empty()) t += *it + L":\n" + lines(*map) + L"\n";
            }
            t += L"全体:\n" + lines(E->keymaps.global);
            if (E->host.showSpecialBuffer) E->host.showSpecialBuffer(L"*Help*", t, L"help-mode");
            return Value::null();
        });
    // <f1> t（features.md §16）: *nem Survival Card* をいまの窓に出し、ポイントを先頭へ。
    def(reg, L"help-with-tutorial", L"nem の基本の操作の一覧（Survival Card と同じ粒度・<f1> t。本格的なチュートリアルは後で）",
        {}, L"null", false, L"write", false,
        [E](const CallContext&) -> Value {
            const std::wstring text = survivalCardText(*E); // 切り替える前の（いまの）バッファのキーで引く
            const wchar_t* name = L"*nem Survival Card*";
            E->host.setBufferText(name, text, L"help-mode");
            Buffer& b = E->getOrCreateBuffer(name);
            b.setReadOnly(true);
            E->switchToBuffer(name);
            E->host.moveBufferPoint(name, 1, 0);
            return Value::null();
        });

    // describe-command・apropos-command は呼ばれた時点の登録簿を引く（後から登録するコマンドも載る）。
    E->help->bindRegistry(reg);
}

} // namespace nem
