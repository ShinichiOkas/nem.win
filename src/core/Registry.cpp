// 起動の土台: registry.json（docs/spec/generated。ビルドのときに埋め込む）から全コマンドを「未実装」で登録し、
// 設定項目・コアのモードをそろえる。
#include <algorithm>

#include "nem/core/Editor.h"
#include "nem/core/Persist.h"

namespace nem::core {

namespace {
const unsigned char kRegistryBytes[] = {
#include "registry_data.inc"
    0};

std::wstring str(const Value& v, const wchar_t* key, const std::wstring& dflt = L"") {
  const Value* x = v.get(key);
  return x && x->isString() ? x->s : dflt;
}
bool flag(const Value& v, const wchar_t* key) {
  const Value* x = v.get(key);
  return x && x->isBool() && x->b;
}

}  // namespace

void setupRegistry(Editor& ed) {
  const Value reg = Value::parseJson(utf8ToWide(std::string(reinterpret_cast<const char*>(kRegistryBytes), sizeof(kRegistryBytes) - 1)));

  // 1. 全コマンドを「未実装」で登録する
  if (const Value* commands = reg.get(L"commands")) {
    for (const Value& e : commands->list) {
      Command c;
      c.name = str(e, L"name");
      c.doc = str(e, L"doc");
      c.returnType = str(e, L"returnType", L"null");
      c.returns = str(e, L"returns");
      c.recordable = flag(e, L"recordable");
      c.interactive = flag(e, L"interactive");
      c.remote = str(e, L"remote", L"write");
      c.implemented = false;
      if (const Value* ps = e.get(L"params")) {
        for (const Value& p : ps->list) {
          Param q{str(p, L"name"), str(p, L"type", L"any"), str(p, L"doc"), std::nullopt};
          if (!flag(p, L"required")) {
            const Value* d = p.get(L"default");
            q.def = d ? *d : Value::null();
          }
          c.params.push_back(std::move(q));
        }
      }
      ed.commands().define(std::move(c));  // 本体なし → implemented が偽 → 呼ぶと「未実装: 名前」
    }
  }

  // 2. 設定項目・フック・コアのモード（options-modes）
  registerCoreOptions(ed.options());
  if (const Value* opts = reg.get(L"options")) {
    for (const Value& o : opts->list) {
      const std::wstring name = str(o, L"name");
      // 同梱の JS が宣言する設定はコアで宣言しない（AD-5・README の変更の記録: 指示・既定モデル・エラーの行の正規表現をコアに書かない）
      if (ed.options().find(name) || name == L"c-basic-offset" || name == L"llm-instructions" || name == L"llm-default-models" ||
          name == L"compilation-error-regexp" || name == L"grep-result-regexp")
        continue;
      const Value* d = o.get(L"default");
      OptionDecl decl{name, str(o, L"type", L"any"), d ? *d : Value::null(), str(o, L"doc"),
                      str(o, L"scope") == L"buffer" ? OptionScope::Buffer : OptionScope::Global, str(o, L"group", L"editing")};
      try {
        ed.options().define(std::move(decl));
      } catch (const NemError&) {
      }
    }
  }
  declareCoreHooks(ed.hooks());
  registerCoreModes(ed.modes());

  // 3. 中核の部品が持つコマンドの本体（キー・設定・モード）
  Editor* e = &ed;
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

// 登録簿（共通仕様の registry.json）にある名前の戻り値の型（無ければ nullopt）。JS の defineCommand が既存の宣言を変えないために引く（S-56）
std::optional<std::wstring> registryReturnType(const std::wstring& name) {
  static const std::map<std::wstring, std::wstring> types = [] {
    std::map<std::wstring, std::wstring> m;
    const Value reg = Value::parseJson(utf8ToWide(std::string(reinterpret_cast<const char*>(kRegistryBytes), sizeof(kRegistryBytes) - 1)));
    if (const Value* commands = reg.get(L"commands"))
      for (const Value& e : commands->list) m[str(e, L"name")] = str(e, L"returnType", L"null");
    return m;
  }();
  const auto it = types.find(name);
  if (it == types.end()) return std::nullopt;
  return it->second;
}

// 本体を入れた定義が宣言（戻り値の型・外の口の区分）を変えていても、registry.json の宣言にそろえる。
void enforceRegistryDeclarations(Editor& ed) {
  // 読み取り専用のバッファでは本体の前に拒むもの（commands §7。kill ring などの副作用を起こさない）。
  // llm は領域の検査の後に本体で拒む（features・ai の順）
  for (const wchar_t* name : {L"self-insert-command", L"insert", L"newline", L"open-line", L"indent-for-tab-command", L"delete-char",
                              L"delete-backward-char", L"delete-region", L"kill-line", L"kill-word", L"backward-kill-word", L"kill-region",
                              L"undo", L"query-replace", L"query-replace-regexp", L"yank-pop", L"insert-register", L"fill-paragraph",
                              L"comment-line", L"comment-dwim", L"dabbrev-expand", L"erase-buffer"})
    ed.commands().setModifying(name, true);
  const Value reg = Value::parseJson(utf8ToWide(std::string(reinterpret_cast<const char*>(kRegistryBytes), sizeof(kRegistryBytes) - 1)));
  const Value* commands = reg.get(L"commands");
  if (!commands) return;
  for (const Value& e : commands->list) {
    Command* c = ed.commands().findMutable(str(e, L"name"));
    if (!c) continue;
    c->doc = str(e, L"doc", c->doc);  // 外の口と AI のツールの説明は仕様の文（K-MCP-1）
    if (const std::wstring r = str(e, L"returns"); !r.empty()) c->returns = r;  // 説明の「戻り値:」の行（remote-mcp.md §2.3）。仕様が空のときは実装側の説明を消さない
    if (const Value* params = e.get(L"params"))
      for (const Value& q : params->list)
        for (Param& mine : c->params)
          if (mine.name == str(q, L"name")) mine.doc = str(q, L"doc", mine.doc);
    c->returnType = str(e, L"returnType", L"null");
    c->remote = str(e, L"remote", L"write");
    c->recordable = flag(e, L"recordable");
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
