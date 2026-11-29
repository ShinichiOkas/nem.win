// NemScript: nem.* の受け皿（js-api.md §3）。JS → ホストの invoke(kind, a, b)（文字列 3 つ・戻りは JSON 文字列）を 1 か所で
// 振り分け、NemCore の登録簿（Command・Options・Hooks・Keymap・Modes・Faces・Highlighter・AIPresets・CompileEngine）へつなぐ。
//   AD-5: 宣言（モード・設定項目・フック・顔・組・プロジェクトの型）はデータでコアへ渡す。関数（コマンドの本体・indent・
//   preview・フック・toggled・project の command・組の system）は JS 側の表に残し、ホストは id で呼び戻す
//   （ScriptHost::eval("__nemCall(kind, id, argJson)")）。打鍵ごと・描画ごとに JS を呼ばない。
//   NemCore はこのヘッダに依存しない（NemScript → NemCore の向きだけ）。
//
// 戻りの JSON の形（Bootstrap.js.h の nem.* がほどく）:
//   成功: {"ok": <nem の値>}      誤り（例外にする種類）: {"error": "<文言>"}
//   エコーだけ・黙る種類（insert・findFile・runCommand・keys・gotoChar・lineText・lineStart・readFile）は {"error"} を返さず、
//   ホスト側でエコーに出すか値を寄せる（js-api.md §3 の表）。
//
// main.cpp の配線（NemWin/main.cpp には触らない。3 行。起動時の init.js の読み込みと M-: は Keymap の既定表が結んでいる）:
//   nem::Bindings bindings(editor, scriptHost);                 // ScriptHost::invokeDelegate を構築子が入れる。eval-expression も登録
//   nem::Loader loader(scriptHost); auto r = loader.loadAll(nem::Loader::bundledModesDirectory(exeDir), nem::Loader::initJsPath());
//   if (!r.summary.empty()) editor.echo(r.summary);            // 「JS の読み込みで誤り: <ファイル名>: <文言> / …」（§5）
#pragma once

#include "NemCore/AIPresets.h"
#include "NemCore/Editor.h"
#include "NemCore/Highlight.h"
#include "NemCore/Value.h"
#include "NemScript/ScriptHost.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem {

class Bindings {
public:
    // editor: 登録簿の束ね（統合点）。host: JS の評価（呼び戻し）と invoke の受け口。
    // 構築子は host.invokeDelegate にこの invoke を入れ、highlighter.setSyntaxResolver を JS が宣言した規則の表に差し替え、
    // eval-expression を登録簿に載せる。
    Bindings(Editor& editor, ScriptHost& host);
    ~Bindings();
    Bindings(const Bindings&) = delete;
    Bindings& operator=(const Bindings&) = delete;

    // JS → ホスト。kind は Bootstrap.js.h の nem.* と 1 対 1。知らない kind は {"error":"不明な口: <kind>"}。
    std::wstring invoke(const std::wstring& kind, const std::wstring& a, const std::wstring& b);

    // eval-expression（M-: / M-ESC :）: param code（string・必須）・returnType string・recordable・remote write・interactive。
    // 本体は ScriptHost::evalDisplay。JS の誤りは戻りの文字列 "JS error: …"（コマンドの誤りにしない）。タイマーは消さない。
    void registerEvalExpression();
    // load-file（コアに無ければ仮に登録する。中核に要る API）: param path（string・必須）。読む前に JS のタイマーを全部消し、
    // 誤りは NemError「JS error（N 行目）: …」（行が取れなければ「JS error: …」）。無いファイルは「ファイルがありません: <パス>」。
    // 成功は「Loaded <表示パス>」をエコーに出して "ok" を返す（js-api.md §2.2・W-21）。
    void registerLoadFile();

    // ---- AI の組（LLM の役との統合点）。JS の defineAIPreset はここに入る。system が関数なら JS を呼び戻す ----
    AIPresets& presets() { return presets_; }
    const AIPresets& presets() const { return presets_; }
    // Assistant::presets（nem::assist::AIPresetSource{find, names}）へ束ねるための形。
    //   find(name): 組を {name, doc, tools, system(cwd, buffer)} にして返す（無ければ nullopt）。names(): 名前の順。
    //   system は組の resolveSystem を呼ぶ（関数の組は JS へ）。誤り（文字列を返さない）は NemError を投げる。
    struct PresetForAssist {
        std::wstring name;
        std::wstring doc;
        std::vector<std::wstring> tools;
        std::function<std::wstring(const std::wstring& cwd, const std::wstring& buffer)> system;
    };
    std::function<std::optional<PresetForAssist>(const std::wstring&)> presetFinder();
    std::function<std::vector<std::wstring>()> presetNames();
    // Assistant::presets への橋（NemScript は NemAssist をリンクしないので型はテンプレートで受ける。{name, doc, tools, system} の集成体なら何でも）。
    //   main.cpp の 2 行: assistant.presets.find = bindings.presetFinderAs<nem::assist::AIPreset>();
    //                     assistant.presets.names = bindings.presetNames();
    template <class AssistPreset>
    std::function<std::optional<AssistPreset>(const std::wstring&)> presetFinderAs() {
        auto f = presetFinder();
        return [f](const std::wstring& name) -> std::optional<AssistPreset> {
            auto p = f(name);
            if (!p) return std::nullopt;
            return AssistPreset{p->name, p->doc, p->tools, p->system};
        };
    }

    // ---- JS が宣言したモードの付属（コアの ModeRegistry に置き場が無い物。中核に要る API） ----
    // 色付けの規則（子 → 親の順で最初の物。無ければ nullptr）。highlighter.setSyntaxResolver に入れてある。
    const SyntaxRules* syntaxFor(const std::wstring& mode) const;
    // indent(line) を JS で呼ぶ（TAB・RET・electric のときだけ呼ぶ想定。描画では呼ばない）。
    //   モード（または親）に indent が無ければ nullopt。JS の誤りは NemError「indent: JS error: …」。
    std::optional<long long> indentColumn(const std::wstring& mode, long long line);
    // electric の文字（モード → 親の順で最初の物。無ければ空）。
    std::wstring electricChars(const std::wstring& mode) const;
    // preview(text, directory) を JS で呼ぶ。無ければ nullopt。文字列を返さなければ NemError「<mode>: preview は文字列（HTML）を返す」。
    std::optional<std::wstring> preview(const std::wstring& mode, const std::wstring& text, const std::wstring& directory);
    // そのモード自身の宣言の付属（親は辿らない。nem-spec の registry.json 用: nem.mac の nem-spec と同じく宣言の項を出す）。
    //   JS が宣言していないモード（コアの仮の宣言だけ）は nullopt。
    struct ModeDeclInfo {
        bool hasIndent = false;
        bool hasPreview = false;
        bool hasSyntax = false;
        std::wstring electric;   // electric の文字（宣言の値そのまま。空なら無し）
    };
    std::optional<ModeDeclInfo> modeDeclInfo(const std::wstring& mode) const;

    // タイマーの呼び戻しの後の描き直し（Bootstrap が kind "redraw" で呼ぶ）。editor.redisplay へ。
    // load-file の前に JS のタイマーを全部消す（nem.clearAllTimers と同じ）。
    void clearAllTimers();

    // 同梱の JS を読む前に、コアが仮に宣言していたモード・設定項目を JS が宣言し直すことを許す（置き換え）。
    // 今はコアの define が置き換えを受けるのでここでは何もしない（置き換えで誤りが出れば報告の対象）。

private:
    // 1 つの kind の処理。a・b は JSON 文字列（Bootstrap が JSON.stringify して渡す）か生の文字列。
    using Handler = std::function<std::wstring(const std::wstring& a, const std::wstring& b)>;
    void installHandlers();

    // JS の関数を呼び戻す。kind は Bootstrap の __nemCall の種類（"command"・"hook"・"indent"・"preview"・"toggled"・
    // "projectCommand"・"system"）。戻りは ExecuteScript の結果 JSON（{"ok":…}／{"error":…} を JS 側が包む）。
    std::wstring callBack(const std::wstring& kind, const std::wstring& id, const std::wstring& argJson);
    // callBack の結果をほどく。{"error": msg} なら NemError(prefix + msg)。{"ok": v} なら v。
    Value unwrap(const std::wstring& resultJson, const std::wstring& errorPrefix);

    // 宣言の受け口
    std::wstring defineCommand(const Value& spec);
    std::wstring defineMajorMode(const Value& spec);
    std::wstring defineMinorMode(const Value& spec);
    std::wstring defineOption(const Value& spec);
    std::wstring defineProjectType(const Value& spec);
    std::wstring defineAIPreset(const Value& spec);
    // keys（オブジェクト: キー → コマンド名）を検める。誤りの文言は options-modes.md §2.1 と同じ。
    static std::vector<std::pair<std::wstring, std::wstring>> parseModeKeys(const std::wstring& mode, const Value* keys);
    // keywords の形（顔 → 語の配列）を検める。
    static void checkKeywords(const std::wstring& mode, const Value* syntax);

    // ファイルのパス（~ → %USERPROFILE%、/ → \、相対は作業のバッファのディレクトリから）。
    std::wstring resolvePath(const std::wstring& path) const;

    Editor& editor_;
    ScriptHost& host_;
    AIPresets presets_;
    std::map<std::wstring, Handler> handlers_;

    // JS が宣言したモードの付属（モード名 → 規則・indent/preview の有無・electric）
    struct ModeExtras {
        std::unique_ptr<SyntaxRules> rules;   // 無ければ nullptr。BufferHighlight が指すので置き換えは新しい物を作る
        bool hasIndent = false;
        bool hasPreview = false;
        std::wstring electric;
    };
    std::map<std::wstring, ModeExtras> modeExtras_;
    // 置き換えられた規則（BufferHighlight が生のポインタで指しているかもしれないので捨てずに保つ）
    std::vector<std::unique_ptr<SyntaxRules>> retiredRules_;
    // プロジェクトの型（command が関数の物。CompileEngine に関数の口が無ければここで保つ）
    std::map<std::wstring, Value> projectTypes_;
};

} // namespace nem
