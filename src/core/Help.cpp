// ヘルプの基本（describe-key・describe-key-briefly・describe-bindings・describe-mode・describe-command・describe-option・where-is）。
// ほかのヘルプ（apropos・help-for-help・Survival Card）は後の役が足す。
#include <algorithm>

#include "nem/core/Editor.h"

namespace nem::core {
namespace {

// キー列を 1 打ずつ読み、handleKey と同じ引き方で引く（正規化・ESC を Meta に畳む・引き順。keys §8.2）
// read-key-sequence: キーの意味は決めない（引くだけ）。何打目の C-g でもやめるのは Editor が鍵の層の判定（key::isQuitKey）で扱う
class KeySequenceReader final : public KeyValueReader {
 public:
  KeySequenceReader(std::wstring prompt, KeySequenceDone done) : prompt_(std::move(prompt)), done_(std::move(done)) {}
  std::wstring prompt() const override { return prompt_ + dispatcher_.echoText(); }
  void take(Editor& ed, const std::wstring& k) override {
    const bool inMinibuffer = ed.minibufferSelected();
    KeymapStack stack = ed.modes().keymapStack(ed.current().id, inMinibuffer);
    stack.global = &ed.keymaps().global;
    stack.minibufferSelected = inMinibuffer;
    const KeyDispatcher::Outcome o = dispatcher_.feed(k, stack);
    if (o.kind == KeyDispatcher::Kind::Prefix) return;
    std::wstring command;
    if (o.kind == KeyDispatcher::Kind::Command || o.kind == KeyDispatcher::Kind::KeyboardQuit) command = o.command;
    if (o.kind == KeyDispatcher::Kind::SelfInsert) command = o.command.empty() ? L"self-insert-command" : o.command;  // 検索中は状態の文字のコマンド（isearch-printing-char）
    const std::wstring seq = key::joinSequence(o.sequence);
    // 割り当てを宣言した所（引いた結果の節が持つ。文字の自己挿入・キーボードの C-g は空）
    std::wstring origin;
    if (o.kind == KeyDispatcher::Kind::Command) origin = resolveKey(stack, o.sequence).origin;
    auto done = done_;
    ed.popKeyValueReader(this);
    if (command.empty()) ed.message(seq + L" is undefined");
    else done(ed, seq, command, origin);
  }

 private:
  std::wstring prompt_;
  KeySequenceDone done_;
  KeyDispatcher dispatcher_;
};

}  // namespace

// いまのバッファで実際に効くキー（commands §11.5）: ミニバッファに居ればその引き順。端末の char モードは、先頭のキーをキーマップ terminal-char が
// 取る（割り当て・Pass の印を持つ）列だけ。エディタが取るキーの表はコアに持たず、実行時の振り分け（handleCharModeKey）と同じ terminal-char の引きで決める
std::vector<std::wstring> Editor::effectiveKeys(const std::wstring& command) {
  const bool inMinibuffer = minibufferSelected();
  KeymapStack stack = modes().keymapStack(inMinibuffer ? current().id : working().id, inMinibuffer);
  stack.global = &keymaps().global;
  std::vector<std::wstring> all = whereIsAll(stack, command);
  if (!inMinibuffer && stack.terminalChar && working().cells && working().cells->charMode()) {
    const Keymap::WhenFn* when = stack.when ? &stack.when : nullptr;
    std::erase_if(all, [&](const std::wstring& s) {
      return stack.terminalChar->lookup({s.substr(0, s.find(L' '))}, when).kind == Keymap::Kind::None;
    });
  }
  return all;
}

std::shared_ptr<KeyValueReader> makeKeySequenceReader(std::wstring prompt, KeySequenceDone done) {
  return std::make_shared<KeySequenceReader>(std::move(prompt), std::move(done));
}

void registerHelpBasics(Editor& ed) {
  Editor* e = &ed;
  // 載せ替えた KeymapService の定義は引数でキー列を受ける形なので、registry の形（引数なし・打って読む）に直す
  auto readsKey = [e](const std::wstring& name, bool brief) {
    Command& c = e->implement(name, [e, brief](const CallContext&) {
      e->pushKeyValueReader(makeKeySequenceReader(brief ? L"Describe key briefly: " : L"Describe the following key: ", [brief](Editor& ed, const std::wstring& seq, const std::wstring& command, const std::wstring& origin) {
        const std::wstring line = seq + L" runs the command " + command;
        ed.message(line);
        if (!brief) {
          const Command* c = ed.commands().find(command);
          ed.showText(L"*Help*", line + L"\n\n" + (c ? c->doc : L"") + (c && !c->implemented ? L"\n\n（未実装）" : L"") +
                                     (origin.empty() ? L"" : L"\n\n定義した場所: " + origin) + L"\n");
        }
      }));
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
    const auto keys = e->effectiveKeys(name);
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
    const auto all = e->effectiveKeys(name);
    const std::optional<std::wstring> k = all.empty() ? std::nullopt : std::optional<std::wstring>(all.front());
    if (c.calledInteractively) e->message(k ? name + L" is on " + *k : name + L" is not on any key");
    return k ? Value::string(*k) : Value::null();
  });
  wi.collect = askName(L"Where is command: ");
}

}  // namespace nem::core
