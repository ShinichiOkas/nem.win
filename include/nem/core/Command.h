// NemCore: Command の登録簿（commands.md §1〜§8・AD-1）。Win32 の窓・描画に依存しない。
//   コマンドは名前・doc・引数の宣言・戻り値の型・recordable・remote を持ち、call（構造化・対話なし）と
//   run（対話。前置引数と対話の処理で引数を集める）の二つの口から同じ execute の手順を通る。
//   最小版の API（define(name, doc, function<wstring()>)・call(name) -> optional<wstring>）は互換のため残す。
#pragma once

#include "nem/Base.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem::core {

// 引数の宣言（commands.md §2）。`def` が無ければ必須。null を既定にすると「省略可・省略時は値なし」。
struct Param {
    std::wstring name;
    std::wstring type; // integer | string | boolean | array | object | any
    std::wstring doc;
    std::optional<Value> def;

    bool required() const { return !def.has_value(); }

    // よく使う宣言
    static Param count(long long dflt = 1, std::wstring doc = L"繰り返し回数。負なら逆向き（C-u の前置引数）") {
        return Param{L"count", L"integer", std::move(doc), Value::integer(dflt)};
    }
    static Param requiredInt(std::wstring name, std::wstring doc) { return Param{std::move(name), L"integer", std::move(doc), std::nullopt}; }
    static Param requiredString(std::wstring name, std::wstring doc) { return Param{std::move(name), L"string", std::move(doc), std::nullopt}; }
    static Param optional(std::wstring name, std::wstring type, std::wstring doc, Value dflt = Value::null()) {
        return Param{std::move(name), std::move(type), std::move(doc), std::move(dflt)};
    }
};

// 呼び出し `{name, args}`（マクロ・ツールコールと同じ形）。
struct Invocation {
    std::wstring name;
    Value args = Value::obj();

    Value toValue() const;
};

// 本体に渡る文脈。
struct CallContext {
    Value args = Value::obj();          // 検査を通った引数（既定値を埋めたもの。既定値が null の引数は鍵が無い）
    bool calledInteractively = false;   // run とマクロの再生は真、call・外の口・JS は偽（§5.2 の 5）

    // 引数を読む補助。無ければ nullptr（既定値 null の「値なし」）。
    const Value* arg(const std::wstring& name) const { return args.get(name); }
    bool has(const std::wstring& name) const { const Value* v = args.get(name); return v && !v->isNull(); }
    long long integer(const std::wstring& name, long long dflt = 0) const { const Value* v = args.get(name); return (v && v->isInt()) ? v->i : dflt; }
    std::wstring string(const std::wstring& name, const std::wstring& dflt = L"") const { const Value* v = args.get(name); return (v && v->isString()) ? v->s : dflt; }
    bool boolean(const std::wstring& name, bool dflt = false) const { const Value* v = args.get(name); return (v && v->isBool()) ? v->b : dflt; }
};

// 非同期の呼び出しの完了の通知（S-29）。ok が偽なら error が誤りの文。中核のスレッドで 1 回だけ呼ばれる。
using AsyncDone = std::function<void(bool ok, Value result, std::wstring error)>;

// コマンド 1 件（commands.md §2）。
struct Command {
    std::wstring name;
    std::wstring doc;
    std::vector<Param> params;          // 引数の宣言（順序つき）
    std::wstring returnType = L"null";  // registry.json の returnType（`|` 連結可。例 "object|null"）
    std::wstring returns;               // 戻り値の説明（比べない）
    bool implemented = false;
    bool recordable = true;             // マクロに記録するか
    bool interactive = false;           // 対話で引数を集める処理を持つか（registry の int 列）
    std::wstring remote = L"write";     // write | read | never
    bool modifying = false;             // 読み取り専用のバッファで本体の前に拒む（§7）

    // 本体。検査を通った引数を受けて値を返す。誤りは NemError を投げる。
    std::function<Value(const CallContext&)> body;

    // 非同期の本体（任意。S-29）。引数の検査の後、外の口（MCP）・M-x ai のツールの呼び出しが、値が要る呼び出しをここへ渡す。
    //   真を返したら、値は後で done で届ける（待つあいだも中核は止めない）。偽なら同期の本体で走らせる。
    //   誤りは done を呼ぶ前なら投げてよい（done を呼んだ後は投げない）。同期の本体は、同じ呼び出しを待ちながら主ループを回して返す。
    std::function<bool(const CallContext&, AsyncDone)> startAsync;

    // 対話の処理（§6.1）。前置引数と「いま集まっている引数」を受け、集め終えたら proceed(args) を呼ぶ。
    //   同期で集められるものは中で proceed を呼んで返る。尋ねる必要があれば Editor 側の口（ミニバッファ）に預けて返る。
    std::function<void(const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed)> collect;

    // 最小版の互換: 引数なし・文字列を返す本体（define(name, doc, function<wstring()>) で登録したもの）。
    std::function<std::wstring()> run;
};

// execute の共通手順（§5.2）のうち、エディタの状態に触れる部分を差し込む口。NemCore の登録簿は
// バッファ・エディタを知らないので、Editor がここに自分の処理を入れる。無ければその段は何もしない。
struct ExecuteHooks {
    // 2: いまのバッファが読み取り専用なら、そのバッファ名を返す（拒むのは modifying のコマンドだけ）。
    std::function<std::optional<std::wstring>()> readOnlyBufferName;
    // 2.5: 書き換えるコマンドの前に、外で書き換わったファイルの最初の編集を確かめる（Emacs の ask-user-about-supersession-threat。S-37 第 2 段）。
    // 問える呼び出し（対話）なら問いを出して true を返す（本体は答えの後に resume で走り直す）。問えない呼び出しは誤りを投げる。false なら続ける。
    std::function<bool(const Command&, bool askable, std::function<void()> resume)> supersession;
    // 3: 取り消しの区切りを入れる。
    std::function<void(const std::wstring& name)> undoBoundary;
    // 6: 本体の後（本文が変わっていれば領域を無効にする など）。
    std::function<void(const std::wstring& name)> afterBody;
    // 6: 本体が誤りなく終わった後だけ（名前の並んだ編集のコマンドは、本文が変わらなくても領域を無効にする。concepts §4.3 の 2）
    std::function<void(const std::wstring& name)> afterSuccess;
    // 7: いちばん外側なら「直前のコマンド」を更新する。
    std::function<void(const std::wstring& name)> setLastCommand;
    // 6.2 の 1・2: run で引数を補う（前置引数を count に、self-insert-command の text）。
    std::function<std::optional<long long>()> prefixArgument;
};

// 登録簿。名前で引く。
class CommandRegistry {
public:
    // ---- 定義（§2.1） ----

    // 構造化の定義。引数の宣言・戻り値の型・recordable を持つ。
    void define(const std::wstring& name, const std::wstring& doc, std::vector<Param> params,
                const std::wstring& returnType, bool recordable,
                std::function<Value(const CallContext&)> body);

    // Command をそのまま登録する（remote・interactive・modifying・collect などを全部指定したいとき）。
    void define(Command c);

    // 登録を消す（delete-kbd-macro）。無ければ何もしない。
    void remove(const std::wstring& name) { commands_.erase(name); }

    // 最小版の互換: 引数も戻り値も無い簡易版（defineCommand(name, doc, run)）。recordable は true。
    void define(const std::wstring& name, const std::wstring& doc, std::function<std::wstring()> run);

    // 未実装として登録する（UI ファースト）。呼ぶと「未実装: <name>」。引数を持たない・記録しない。
    void defineUnimplemented(const std::wstring& name, const std::wstring& doc = L"");

    // 既存の登録の属性を直す（remote・modifying・interactive）。無い名前なら何もしない。
    void setRemote(const std::wstring& name, const std::wstring& remote);
    void setModifying(const std::wstring& name, bool modifying);

    // ---- 引く ----

    const Command* find(const std::wstring& name) const;
    Command* findMutable(const std::wstring& name);
    std::vector<std::wstring> names() const;   // 辞書順
    size_t size() const { return commands_.size(); }

    // ---- 呼ぶ ----

    // call（§5.1）: 引数を object で全部渡す。検査（§4）→ execute の手順 → 本体。誤りは NemError。
    //   無い名前は `<name> は定義されていません`。
    Value call(const std::wstring& name, const Value& args = Value::obj());

    // マクロの再生（nem.mac の callReplaying）: call と同じ構造化の呼び出し（記録の口は通らない）だが、
    //   本体には対話で呼ばれたように見せる（calledInteractively が真。検索のマーク・describe-command の *Help* など）。
    Value callReplaying(const std::wstring& name, const Value& args = Value::obj());

    // 最小版の互換: 引数なしで呼び、結果を文字列（ミニバッファに出すもの）で返す。無い名前は nullopt。
    //   誤り（未実装を含む）は投げずに文言を返す。
    std::optional<std::wstring> call(const std::wstring& name) const;

    // run（§5.1・§6）: 対話で引数を集めて実行する。集め終えたら（同期なら戻る前に）onDone(戻り値) を呼ぶ。
    //   対話の処理が無ければ §6.2 の手順（前置引数→count、self-insert-command の text、欠けていれば誤り）。
    //   誤りは NemError。結果が同期で出たときはその値を返す（非同期なら null）。
    Value run(const std::wstring& name, const std::optional<long long>& prefix = std::nullopt,
              const std::optional<std::wstring>& typedText = std::nullopt,
              const std::function<void(const Value&)>& onDone = nullptr,
              const std::optional<std::wstring>& eventKey = std::nullopt);
    // eventKey: 呼んだキー（Emacs の last-command-event）。引数 key を持つコマンドが、キーから呼ばれたときの key に使う
    // （端末の char モードの terminal-send-key。ad1-commands 段 4）。

    // ---- 検査（§4）。本体を呼ばずに引数だけ検める。戻りは既定値を埋めた引数。誤りは NemError。 ----
    Value checkArguments(const Command& c, const Value& args) const;

    // ---- 宣言（§3.2）。名前の順・未実装は含めない ----
    Value commandSchemas(bool includeUnimplemented = false) const;
    Value commandSchema(const Command& c) const;

    // ---- registry.json（nem-registry/1）の commands 配列の 1 件 ----
    Value registryEntry(const Command& c) const;
    Value registryCommands() const;

    // ---- 差し込み ----
    ExecuteHooks hooks;

    // 記録の口（§9.2）。run で・recordable・実装済み のときに、既定値と等しい引数を除いた呼び出しを渡す。
    //   本体の前に呼ぶ。
    std::function<void(const Invocation&)> invocationObserver;

    // 本体に入るコマンドの名前を渡す（台本の実行器が「どの台本からも呼ばれないコマンド」を数える。scripts\script-coverage.ps1）。
    //   経路（キー・call・JS・外の口・マクロ）によらず execute を通るので、1 か所で全部見える。
    std::function<void(const std::wstring&)> executeObserver;

    // いま本体の中か（入れ子の深さ）。0 なら「いちばん外側」。
    int depth() const { return depth_; }

    // 対話でない・記録しない・書き換えない呼び出しでは取り消しの区切りを入れない（§5.2 の 3）。
    // 直前のコマンドを変えないもの（§5.2 の 7）。
    static bool keepsLastCommand(const std::wstring& name);
    // 前置引数のコマンド（universal-argument・universal-argument-more・digit-argument・negative-argument）。打ちかけの前置引数を消費せず、直前のコマンドも変えない
    static bool isPrefixCommand(const std::wstring& name);

private:
    Value execute(const Command& c, Value checkedArgs, bool interactive, bool replaying = false);
    Invocation recordedInvocation(const Command& c, const Value& checkedArgs) const;

    std::map<std::wstring, Command> commands_;
    int depth_ = 0;
};

// Survival Card の基本コマンドを全部 defineUnimplemented で登録する（中身は作らない）。
void registerSurvivalCommands(CommandRegistry& reg);

} // namespace nem::core
