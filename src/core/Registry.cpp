// 起動の土台: 宣言の表（Declarations.cpp。実装が持つ正）から全コマンドを「未実装」で登録し、
// 設定項目・コアのモードをそろえる。共通仕様の登録簿（registry.json）はビルドに埋め込まない（#74）。
#include <algorithm>

#include <map>

#include "Declarations.h"
#include "nem/core/Editor.h"
#include "nem/core/Persist.h"

namespace nem::core {

void setupRegistry(Editor& ed) {
  // 1. 全コマンドを「未実装」で登録する
  for (const CommandDecl& e : commandDecls()) {
    Command c;
    c.name = e.name;
    c.doc = e.doc;
    c.returnType = e.returnType;
    c.returns = e.returns;
    c.recordable = e.recordable;
    c.interactive = e.interactive;
    c.remote = e.remote;
    c.implemented = false;
    for (const ParamDecl& p : e.params) {
      Param q{p.name, p.type, p.doc, std::nullopt};
      if (!p.required) q.def = Value::parseJson(p.defaultJson);
      c.params.push_back(std::move(q));
    }
    ed.commands().define(std::move(c));  // 本体なし → implemented が偽 → 呼ぶと「未実装: 名前」
  }

  // 2. 設定項目・フック・コアのモード（options-modes）
  registerCoreOptions(ed.options());
  std::wstring duplicated;
  for (const OptionRow& o : optionDecls()) {
    const std::wstring name = o.name;
    // 同梱の JS が宣言する設定はコアで宣言しない（AD-5・README の変更の記録: 指示・既定モデル・エラーの行の正規表現をコアに書かない）
    if (name == L"c-basic-offset" || name == L"llm-instructions" || name == L"llm-default-models" || name == L"compilation-error-regexp" ||
        name == L"grep-result-regexp")
      continue;
    // 設定項目の宣言の正は 1 か所（registerCoreOptions が持つ物は Declarations.cpp に書かない）。二重なら起動で気付く（片方にしか効かない写しを作らない）
    if (ed.options().find(name)) {
      duplicated += (duplicated.empty() ? L"" : L"・") + name;
      continue;
    }
    OptionDecl decl{name, o.type, Value::parseJson(o.defaultJson), o.doc,
                    std::wstring(o.scope) == L"buffer" ? OptionScope::Buffer : OptionScope::Global, o.group};
    try {
      ed.options().define(std::move(decl));
    } catch (const NemError&) {
    }
  }
  if (!duplicated.empty()) throw NemError(L"設定項目の宣言が二重（Declarations.cpp と registerCoreOptions）: " + duplicated);
  declareCoreHooks(ed.hooks());
  registerCoreModes(ed.modes());

  // 3. 中核の部品が持つコマンドの本体（キー・設定・モード）
  Editor* e = &ed;
  ed.hooks().add(L"auto-revert-buffer-mode-hook", L"core.auto-revert", [e](const std::wstring&) { e->scheduleAutoRevert(); });
  ed.keymaps().currentStack = [e] { return e->modes().keymapStack(e->working().id, e->minibufferActive()); };
  ed.keymaps().currentLocalKeymap = [e]() -> Keymap* {
    const BufferModeState* s = e->modes().findState(e->working().id);
    return e->modes().majorKeymap(s ? s->major : L"fundamental-mode");
  };
  ed.keymaps().keyWhen = [e](const std::wstring& when) { return e->keyWhenHolds(when); };
  ed.keymaps().activeKeyState = [e]() -> std::pair<std::wstring, std::wstring> {
    const auto s = e->topKeyState();
    if (!s) return {};
    return {s->keymapName(), s->printingCommand()};
  };
  ed.keymaps().terminalCharKeymap = [e](BufferId id) -> std::wstring {
    Buffer* b = e->buffer(id);
    if (!b || !b->cells) return {};
    const auto in = b->cells->charInput();
    return in ? in->keymap : std::wstring();
  };
  ed.keymaps().minibufferKeymapName = [e]() -> std::wstring { return e->minibufferSpaceCompletes() ? L"minibuffer-completion" : L""; };
  ed.keymaps().registerCommands(ed.commands());
  ed.options().registerCommands(ed.commands(), [e] { return e->workingBuffer().id; });
  ed.modes().registerCommands(ed.commands(), [e] { return e->working().id; });
  ed.modes().echoText = [e] { return e->currentMessage(); };
  ed.modes().setEcho = [e](const std::wstring& m) {
    if (m.empty()) e->clearMessage();
    else e->message(m);
  };
  // 宣言の時点で捨てた設定の値は、その場でもエコーに出す（files-state §1.3・Options.swift defineOption）
  ed.options().onDropped = [e](const std::wstring& note) { e->message(L"型の合わない設定の値を捨てました: " + note); };

  // 4. 全体・ミニバッファ・端末のキーの既定の割り当ては、コアに持たない（ad1-commands §5.5）。built-in の JS（bindings.js）の宣言が入れる
  // 4b. モードのキーも JS の宣言（bindings.js の nem.defineKeymap("<モード名>", …)。ad1-commands §5.5 の 3）が出どころ。コアの機能のモードの表は無く、登録簿を読んでもう 1 度入れる経路も持たない
  // 5. 顔の既定の値は built-in の JS（faces.js）の宣言。コアは顔の名前付き登録簿と描画だけを持つ（ad1-commands §5.5 の 2。AD-5 保留 E の解除）

  // 6. 実行の手順の差し込み（Run の状態は Editor が持つ）
  ed.installExecuteHooks();
}

// 宣言の表にある名前の戻り値の型（無ければ nullopt）。JS の defineCommand が既存の宣言を変えないために引く（S-56）
std::optional<std::wstring> registryReturnType(const std::wstring& name) {
  static const std::map<std::wstring, std::wstring> types = [] {
    std::map<std::wstring, std::wstring> m;
    for (const CommandDecl& e : commandDecls()) m[e.name] = e.returnType;
    return m;
  }();
  const auto it = types.find(name);
  if (it == types.end()) return std::nullopt;
  return it->second;
}

// 本体を入れた定義が宣言（戻り値の型・外の口の区分）を変えていても、宣言の表にそろえる。
void enforceRegistryDeclarations(Editor& ed) {
  // 読み取り専用のバッファでは本体の前に拒むもの（commands §7。kill ring などの副作用を起こさない）。
  // llm は領域の検査の後に本体で拒む（features・ai の順）
  for (const wchar_t* name : {L"self-insert-command", L"insert", L"newline", L"open-line", L"indent-for-tab-command", L"delete-char",
                              L"delete-backward-char", L"delete-region", L"kill-line", L"kill-word", L"backward-kill-word", L"kill-region",
                              L"undo", L"query-replace", L"query-replace-regexp", L"yank-pop", L"insert-register", L"fill-paragraph",
                              L"comment-line", L"comment-dwim", L"dabbrev-expand", L"erase-buffer"})
    ed.commands().setModifying(name, true);
  for (const CommandDecl& e : commandDecls()) {
    Command* c = ed.commands().findMutable(e.name);
    if (!c) continue;
    c->doc = e.doc;  // 外の口と AI のツールの説明は宣言の文（K-MCP-1）
    if (e.returns && *e.returns) c->returns = e.returns;  // 説明の「戻り値:」の行（remote-mcp.md §2.3）。宣言が空のときは実装側の説明を消さない
    for (const ParamDecl& q : e.params)
      for (Param& mine : c->params)
        if (mine.name == q.name) mine.doc = q.doc;
    c->returnType = e.returnType;
    c->remote = e.remote;
    c->recordable = e.recordable;
    if (c->returnType == L"null" && c->body) {
      // 本体が返した値は外へ出さない
      c->body = [body = c->body](const CallContext& ctx) -> Value {
        body(ctx);
        return Value::null();
      };
    }
  }
}

}  // namespace nem::core
