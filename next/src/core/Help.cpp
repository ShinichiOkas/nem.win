// ヘルプの基本（describe-key・describe-key-briefly・describe-bindings・describe-mode・describe-command・describe-option・where-is）。
// ほかのヘルプ（apropos・help-for-help・Survival Card）は後の役が足す。
#include <algorithm>

#include "nem/core/Editor.h"

namespace nem::core {
namespace {

class DescribeKey final : public KeyReader {
 public:
  explicit DescribeKey(bool brief) : brief_(brief) { wantsASCII = true; }
  std::wstring prompt() const override { return L"Describe key: " + key::joinSequence(keys_); }
  bool onKey(Editor& ed, const std::wstring& k) override {
    keys_.push_back(k);
    KeymapStack stack = ed.modes().keymapStack(ed.current().id, false);
    stack.global = &ed.keymaps().global;
    const Keymap::Lookup l = resolveKey(stack, keys_);
    if (l.kind == Keymap::Kind::Prefix) return true;
    const std::wstring seq = key::joinSequence(keys_);
    const bool brief = brief_;
    std::wstring command = l.kind == Keymap::Kind::Command ? l.command : L"";
    if (command.empty() && keys_.size() == 1 && key::isSelfInsertable(k)) command = L"self-insert-command";
    ed.popReader(this);
    if (command.empty()) {
      ed.message(seq + L" is undefined");
      return true;
    }
    const std::wstring line = seq + L" runs the command " + command;
    if (brief) {
      ed.message(line);
    } else {
      const Command* c = ed.commands().find(command);
      ed.showText(L"*Help*", line + L"\n\n" + (c ? c->doc : L"") + (c && !c->implemented ? L"\n\n（未実装）" : L"") + L"\n");
    }
    return true;
  }

 private:
  bool brief_;
  std::vector<std::wstring> keys_;
};

}  // namespace

void registerHelpBasics(Editor& ed) {
  Editor* e = &ed;
  // 載せ替えた KeymapService の定義は引数でキー列を受ける形なので、registry の形（引数なし・打って読む）に直す
  auto readsKey = [e](const std::wstring& name, bool brief) {
    Command& c = e->implement(name, [e, brief](const CallContext&) {
      e->pushReader(std::make_shared<DescribeKey>(brief));
      return Value::null();
    });
    c.params.clear();
    c.collect = nullptr;
  };
  readsKey(L"describe-key", false);
  readsKey(L"describe-key-briefly", true);
  ed.implement(L"describe-bindings", [e](const CallContext&) {
    const std::wstring text = e->keymaps().describeBindings();
    e->showText(L"*Help*", text + L"\n");
    return Value::string(text);
  });
  ed.implement(L"describe-mode", [e](const CallContext&) {
    const std::wstring text = e->modes().describeMode(e->working().id);
    e->showText(L"*Help*", text + L"\n");
    return Value::string(text);
  });
  auto askName = [e](const std::wstring& prompt) {
    return e->askString(L"name", [e, prompt] {
      MinibufferRequest r;
      r.prompt = prompt;
      r.history = L"command";
      r.complete = e->commandCompleter();
      r.asciiOnly = r.spaceCompletes = r.requireMatch = true;
      return r;
    });
  };
  Command& dc = ed.implement(L"describe-command", [e](const CallContext& c) {
    const std::wstring name = c.string(L"name");
    const Command* cmd = e->commands().find(name);
    if (!cmd) throw NemError(name + L" は定義されていません");
    std::wstring text = name + (cmd->implemented ? L"" : L"（未実装）") + L"\n\n" + cmd->doc + L"\n";
    if (!cmd->params.empty()) {
      text += L"\n引数:\n";
      for (const Param& p : cmd->params) text += L"  " + p.name + L" (" + p.type + (p.required() ? L"" : L"・省略可") + L") " + p.doc + L"\n";
    }
    KeymapStack stack = e->modes().keymapStack(e->working().id, false);
    stack.global = &e->keymaps().global;
    const auto keys = whereIsAll(stack, name);
    if (!keys.empty()) {
      text += L"\nキー:";
      for (const auto& k : keys) text += L" " + k;
      text += L"\n";
    }
    if (c.calledInteractively) e->showText(L"*Help*", text);
    return Value::string(text);
  });
  dc.collect = askName(L"Describe command: ");
  Command& wi = ed.implement(L"where-is", [e](const CallContext& c) {
    const std::wstring name = c.string(L"name");
    if (!e->commands().find(name)) throw NemError(name + L" は定義されていません");
    KeymapStack stack = e->modes().keymapStack(e->working().id, false);
    stack.global = &e->keymaps().global;
    const auto k = whereIs(stack, name);
    if (c.calledInteractively) e->message(k ? name + L" is on " + *k : name + L" is not on any key");
    return k ? Value::string(*k) : Value::null();
  });
  wi.collect = askName(L"Where is command: ");
}

}  // namespace nem::core
