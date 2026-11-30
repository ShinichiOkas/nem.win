// NemCore: 対話の引数収集（commands.md §6）。ほかの役の登録簿に載ったコマンドへ、nem.mac の interactive に当たる collect を付ける。
//   正は external/nem.mac/Sources/NemCore の interactive（Builtins.swift・Frames.swift・Grep.swift）: 問いの文言・初期値・履歴・
//   前置引数の渡し先。履歴に足すのは尋ねる口（AskStringHook）。cd・pwd の本実装もここ。
//   全コマンドに抜けが無いことは nem-selftest の InteractiveTests.cpp が機械で見る。
#include "NemCore/Editor.h"

namespace nem {

namespace {

using Proceed = std::function<void(Value)>;
using Collect = std::function<void(const std::optional<long long>&, Value, const Proceed&)>;

bool hasText(const Value& args, const wchar_t* key) {
    const Value* v = args.get(key);
    return v && v->isString() && !v->s.empty();
}

void requireAsk(Editor* E, const std::wstring& command, const wchar_t* param) {
    if (!E->askString) throw NemError(command + L": 引数 " + param + L" が要ります（対話では集められません）");
}

// ファイル名・ディレクトリを尋ねる初期値: いまのバッファのディレクトリ（ホームの下は ~/）に区切りを付けたもの（C-x d と同じ形）。
AskOptions directoryInitial(Editor* E) {
    AskOptions o;
    o.initial = displayPath(E->currentBuffer().defaultDirectory());
    if (!o.initial.empty() && o.initial.back() != L'\\' && o.initial.back() != L'/') o.initial += o.initial == L"~" ? L"/" : L"\\";
    return o;
}

// ミニバッファで 1 つの文字列を尋ねて param にする（nem.mac の ask）。prefixTo があれば、前置引数をその引数へ渡す。
Collect askText(Editor* E, std::wstring command, const wchar_t* param, const wchar_t* prompt, const wchar_t* history,
                std::function<AskOptions()> options = nullptr, const wchar_t* prefixTo = nullptr) {
    return [E, command, param, prompt, history, options, prefixTo](const std::optional<long long>& prefix, Value args, const Proceed& proceed) {
        if (prefix && prefixTo) args.set(prefixTo, Value::integer(*prefix));
        if (hasText(args, param)) { proceed(args); return; }
        requireAsk(E, command, param);
        const AskOptions o = options ? options() : AskOptions{};
        E->askString(prompt, history, [args, param, proceed](const std::wstring& input) mutable {
            args.set(param, Value::string(input));
            proceed(args);
        }, o);
    };
}

// goto-char・goto-line: 前置引数があればそれを、無ければ尋ねる（nem.mac の prefixOrAsk。履歴は既定の minibuffer）。
Collect prefixOrAskNumber(Editor* E, std::wstring command, const wchar_t* param, const wchar_t* prompt) {
    return [E, command, param, prompt](const std::optional<long long>& prefix, Value args, const Proceed& proceed) {
        if (prefix) { args.set(param, Value::integer(*prefix)); proceed(args); return; }
        auto take = [args, param, proceed](long long n) mutable { args.set(param, Value::integer(n)); proceed(args); };
        if (E->askString) {
            E->askString(prompt, L"minibuffer", [take](const std::wstring& input) mutable {
                const size_t a = input.find_first_not_of(L" \t");
                const size_t z = input.find_last_not_of(L" \t");
                const std::wstring t = a == std::wstring::npos ? std::wstring() : input.substr(a, z - a + 1);
                size_t used = 0;
                long long n = 0;
                try { n = std::stoll(t, &used); } catch (const std::exception&) { used = 0; }
                if (t.empty() || used != t.size()) throw NemError(L"数ではありません: " + input);
                take(n);
            });
            return;
        }
        if (E->askNumber) { E->askNumber(prompt, take); return; }
        requireAsk(E, command, param);
    };
}

void attach(CommandRegistry& reg, const wchar_t* name, Collect collect) {
    if (Command* c = reg.findMutable(name)) {
        c->collect = std::move(collect);
        c->interactive = true;
    }
}

} // namespace

void registerInteractiveCommands(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;
    auto inDirectory = [E] { return directoryInitial(E); };
    auto onlyDirectories = [E] { AskOptions o = directoryInitial(E); o.directoriesOnly = true; return o; };

    // ---- cd・pwd（nem.mac Builtins.swift「ディレクトリ」） ----
    {
        Command c;
        c.name = L"cd";
        c.doc = L"いまのバッファのカレントディレクトリ（default-directory）を directory にする";
        c.params = {Param::requiredString(L"directory", L"ディレクトリ（~ 可・相対ならいまのディレクトリから）")};
        c.returnType = L"string";
        c.returns = L"新しいディレクトリ";
        c.recordable = true;
        c.interactive = true;
        c.remote = L"write";
        c.body = [E](const CallContext& cc) -> Value {
            Buffer& b = E->currentBuffer();
            const std::wstring d = absolutePath(cc.string(L"directory"), b.defaultDirectory());
            if (!isDirectory(d)) throw NemError(cc.string(L"directory") + L" is not a directory");
            b.setDefaultDirectory(d);
            E->echo(L"Directory " + displayPath(d) + (d.back() == L'\\' ? L"" : L"/"));
            return Value::string(d);
        };
        c.collect = askText(E, L"cd", L"directory", L"Change default directory: ", L"file", onlyDirectories);
        reg.define(std::move(c));
    }
    {
        Command c;
        c.name = L"pwd";
        c.doc = L"いまのバッファのカレントディレクトリを示す";
        c.returnType = L"string";
        c.returns = L"ディレクトリ";
        c.recordable = false;
        c.interactive = false;
        c.remote = L"read";
        c.body = [E](const CallContext&) -> Value {
            const std::wstring d = E->currentBuffer().defaultDirectory();
            E->echo(L"Directory " + displayPath(d) + (!d.empty() && d.back() == L'\\' ? L"" : L"/"));
            return Value::string(d);
        };
        reg.define(std::move(c));
    }

    // ---- ファイル ----
    attach(reg, L"find-file", askText(E, L"find-file", L"path", L"Find file: ", L"file", inDirectory));
    attach(reg, L"write-file", askText(E, L"write-file", L"path", L"Write file: ", L"file", inDirectory));
    attach(reg, L"find-file-other-frame",
           askText(E, L"find-file-other-frame", L"path", L"Find file in other frame: ", L"file", inDirectory));
    attach(reg, L"dired-other-frame",
           askText(E, L"dired-other-frame", L"directory", L"Dired in other frame (directory): ", L"file", onlyDirectories));
    // save-buffer: ファイルのあるバッファはそのまま、無ければ保存先を尋ねる（C-x C-s）。
    {
        Collect ask = askText(E, L"save-buffer", L"path", L"File to save in: ", L"file", inDirectory);
        attach(reg, L"save-buffer", [E, ask](const std::optional<long long>& prefix, Value args, const Proceed& proceed) {
            if (E->fileStateOf(E->currentBuffer()).path || !E->askString) { proceed(args); return; }
            ask(prefix, args, proceed);
        });
    }

    // ---- 挿入・移動・検索（M-x。検索の前置引数は count） ----
    attach(reg, L"insert", askText(E, L"insert", L"text", L"Insert: ", L"minibuffer"));
    attach(reg, L"goto-char", prefixOrAskNumber(E, L"goto-char", L"position", L"Goto char: "));
    attach(reg, L"goto-line", prefixOrAskNumber(E, L"goto-line", L"line", L"Goto line: "));
    struct Search { const wchar_t* name; const wchar_t* param; const wchar_t* prompt; };
    for (const Search& s : {Search{L"search-forward", L"string", L"Search: "},
                            Search{L"search-backward", L"string", L"Search backward: "},
                            Search{L"re-search-forward", L"regexp", L"RE search: "},
                            Search{L"re-search-backward", L"regexp", L"RE search backward: "}}) {
        attach(reg, s.name, askText(E, s.name, s.param, s.prompt, L"minibuffer", nullptr, L"count"));
    }

    // ---- grep: 「Run grep (like this): 」にコマンドを入れて尋ねる（nem.mac Grep.swift）。対象が無ければ足す ----
    attach(reg, L"grep", [E](const std::optional<long long>&, Value args, const Proceed& proceed) {
        // 尋ねる口が無いとき（台本・検査）は本体が「pattern か command が要ります」と答える
        if (hasText(args, L"pattern") || hasText(args, L"command") || !E->askString) { proceed(args); return; }
        AskOptions o;
        o.initial = E->grep->grepCommand() + L" ";
        E->askString(L"Run grep (like this): ", L"grep", [args, proceed](const std::wstring& input) mutable {
            args.set(L"command", Value::string(completeInteractiveGrepInput(input)));
            proceed(args);
        }, o);
    });
}

} // namespace nem
