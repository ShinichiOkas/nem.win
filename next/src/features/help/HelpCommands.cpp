// ヘルプ（<f1>。features.md §15・§16、commands.md §11.4）。main の src/NemCore/Help.cpp の載せ替え。
// describe-key・describe-bindings・describe-mode・where-is の骨は core/Help.cpp（役 A）。ここはその残りと、仕様の文の describe-command。
// <f1> t の一覧の中身はコアに書かない（AD-5）: 同梱の survival-card.js が nem.setSurvivalCard で渡す。コアは組み立てとキーの引き方だけ。
#include <algorithm>

#include "nem/core/Editor.h"

namespace nem::core {
namespace {

std::wstring defaultValueText(const Value& v) {
  if (v.isBool()) return v.b ? L"t" : L"nil";
  if (v.isInt()) return std::to_wstring(v.i);
  return v.jsonString();
}

std::optional<std::wstring> effectiveKey(Editor& ed, const std::wstring& command) {
  KeymapStack stack = ed.modes().keymapStack(ed.working().id, false);
  stack.global = &ed.keymaps().global;
  stack.minibuffer = &ed.keymaps().minibuffer;
  return whereIs(stack, command);
}

// commands.md §11.4 の文法（AI が読む面。一字一句）
std::wstring describeCommandText(Editor& ed, const Command& c) {
  std::wstring t = c.name;
  if (!c.implemented) t += L"（未実装）";
  t += L"\n\n" + c.doc + L"\n";
  if (const auto key = effectiveKey(ed, c.name)) t += L"\nキー: " + *key + L"\n";
  if (!c.params.empty()) {
    t += L"\n引数:\n";
    for (const Param& p : c.params) {
      t += L"  " + p.name + L" (" + p.type;
      if (p.def) {
        t += L", 省略可";
        if (!p.def->isNull()) t += L" 既定 " + defaultValueText(*p.def);
      }
      t += L") — " + p.doc + L"\n";
    }
  }
  if (!c.returns.empty()) t += L"\n戻り値: " + c.returns + L"\n";
  t += L"\nマクロに記録: " + std::wstring(c.recordable ? L"する" : L"しない") + L"\n";
  t += L"\nツール定義:\n" + ed.commands().commandSchema(c).jsonString() + L"\n";
  return t;
}

// 表示の幅（全角は 2）
long long displayWidth(const std::wstring& s) {
  long long w = 0;
  for (std::size_t i = 0; i < s.size(); ++i) {
    const wchar_t c = s[i];
    if (c >= 0xDC00 && c <= 0xDFFF) continue;
    const bool wide = (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) ||
                      (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60) ||
                      (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0xD800 && c <= 0xDBFF);
    w += wide ? 2 : 1;
  }
  return w;
}

// カードに出すキー: 好みのキーのうち割り当てがある物 → いまのモードの連なり → 全体 → ミニバッファ → M-x
std::wstring cardKey(Editor& ed, const std::wstring& command, const Value* preferred) {
  std::wstring out;
  if (preferred && preferred->isList()) {
    for (const Value& k : preferred->list) {
      if (!k.isString()) continue;
      const std::vector<std::wstring> keys = key::splitSequence(k.s);
      for (const Keymap* map : {static_cast<const Keymap*>(&ed.keymaps().global), static_cast<const Keymap*>(&ed.keymaps().minibuffer)}) {
        const Keymap::Lookup found = map->lookup(keys);
        if (found.kind == Keymap::Kind::Command && found.command == command) {
          if (!out.empty()) out += L" / ";
          out += k.s;
          break;
        }
      }
    }
  }
  if (!out.empty()) return out;
  auto firstIn = [&](const Keymap& map) -> std::optional<std::wstring> {
    for (const auto& [sequence, bound] : map.bindings())
      if (bound == command) return sequence;
    return std::nullopt;
  };
  const BufferModeState* state = ed.modes().findState(ed.working().id);
  const std::vector<std::wstring> chain = ed.modes().chain(state ? state->major : L"fundamental-mode");  // 根 → 自分
  for (auto it = chain.rbegin(); it != chain.rend(); ++it)
    if (const Keymap* map = ed.modes().majorKeymap(*it))
      if (auto k = firstIn(*map)) return *k;
  if (auto k = firstIn(ed.keymaps().global)) return *k;
  if (auto k = firstIn(ed.keymaps().minibuffer)) return *k;
  return ed.commands().find(command) ? L"M-x " + command : std::wstring(L"（なし）");
}

std::wstring survivalCardText(Editor& ed) {
  const Value& card = ed.survivalCard;
  auto str = [&](const wchar_t* k) -> std::wstring {
    const Value* v = card.get(k);
    return v && v->isString() ? v->s : std::wstring();
  };
  const Value* sections = card.get(L"sections");
  if (!sections || !sections->isList())
    return L"nem Survival Card\n\n（一覧が宣言されていません: 同梱の survival-card.js を読んでいない）\n";
  std::wstring t = str(L"title") + L"\n" + str(L"intro") + L"\n";
  const Value* preferred = card.get(L"preferredKeys");
  for (const Value& section : sections->list) {
    const Value* title = section.get(L"title");
    t += L"\n■ " + (title && title->isString() ? title->s : std::wstring()) + L"\n";
    const Value* items = section.get(L"items");
    if (!items || !items->isList()) continue;
    for (const Value& item : items->list) {
      if (!item.isList() || item.list.size() < 2 || !item.list[0].isString() || !item.list[1].isString()) continue;
      const std::wstring& command = item.list[0].s;
      std::wstring shown = cardKey(ed, command, preferred ? preferred->get(command) : nullptr);
      const long long width = displayWidth(shown);
      if (width < 22) shown.append(static_cast<std::size_t>(22 - width), L' ');
      t += L"  " + shown + L" " + item.list[1].s + L"\n";
    }
  }
  return t;
}

const wchar_t* const kHelpForHelp =
    L"ヘルプ（<f1> がヘルプの前置き。C-h は DEL のまま）\n\n"
    L"  <f1> k    describe-key          キーの説明\n"
    L"  <f1> c    describe-key-briefly  キーが呼ぶコマンドの名前だけ\n"
    L"  <f1> w    where-is              コマンドのキー\n"
    L"  <f1> x    describe-command      コマンドの説明（<f1> f も）\n"
    L"  <f1> o    describe-option       設定項目の説明（<f1> v も）\n"
    L"  <f1> a    apropos-command       名前・説明でコマンドを探す\n"
    L"  <f1> m    describe-mode         今のモードの説明\n"
    L"  <f1> b    describe-bindings     今効くキーの一覧\n"
    L"  <f1> t    help-with-tutorial    基本の操作の一覧\n"
    L"  <f1> <f1> help-for-help         この一覧（<f1> ? も）\n\n"
    L"M-x のあと TAB・SPC でコマンド名を補完できる。\n";

// describe-key の読み取り（打鍵の引き方は handleKey と同じ）。*Help* には describe-command の文を出す。
class DescribeKeyReader final : public KeyReader {
 public:
  explicit DescribeKeyReader(bool brief) : brief_(brief) { wantsASCII = true; }
  std::wstring prompt() const override {
    const std::wstring head = brief_ ? L"Describe key briefly: " : L"Describe key: ";
    return keys_.empty() ? head : head + key::joinSequence(keys_) + L"-";
  }
  bool onKey(Editor& ed, const std::wstring& k) override {
    if (k == L"C-g") {
      ed.popReader(this);
      ed.message(L"Quit");
      return true;
    }
    keys_.push_back(k);
    // ESC は次の打鍵の Meta に畳む
    std::vector<std::wstring> folded;
    for (std::size_t i = 0; i < keys_.size(); ++i) {
      if (keys_[i] == L"ESC") {
        if (i + 1 == keys_.size()) return true;
        folded.push_back(key::normalize(L"M-" + keys_[++i]));
      } else {
        folded.push_back(keys_[i]);
      }
    }
    KeymapStack stack = ed.modes().keymapStack(ed.current().id, ed.minibufferSelected());
    stack.global = &ed.keymaps().global;
    const Keymap::Lookup l = resolveKey(stack, folded);
    if (l.kind == Keymap::Kind::Prefix) return true;
    const std::wstring seq = key::joinSequence(folded);
    std::wstring command = l.kind == Keymap::Kind::Command ? l.command : L"";
    if (command.empty() && folded.size() == 1 && key::isSelfInsertable(folded[0])) command = L"self-insert-command";
    ed.popReader(this);
    if (command.empty()) {
      ed.message(seq + L" is undefined");
      return true;
    }
    ed.message(seq + L" runs the command " + command);
    if (!brief_)
      if (const Command* c = ed.commands().find(command)) ed.showText(L"*Help*", describeCommandText(ed, *c));
    return true;
  }

 private:
  bool brief_;
  std::vector<std::wstring> keys_;
};

// describe-bindings（features §15）: マイナーモード → メジャーモードの連なり（子 → 親）→ 全体の順で、キーとコマンド
std::wstring bindingsText(Editor& ed) {
  const BufferId id = ed.working().id;
  std::wstring out;
  auto section = [&out](const std::wstring& title, const Keymap& map) {
    const auto rows = map.bindings();
    if (rows.empty()) return;
    if (!out.empty()) out += L"\n";
    out += title + L":\n";
    for (const auto& [sequence, command] : rows) {
      out += L"  " + sequence;
      out.append(sequence.size() < 16 ? 16 - sequence.size() : 0, L' ');
      out += L" " + command + L"\n";
    }
  };
  const BufferModeState* state = ed.modes().findState(id);
  if (state && state->terminal) section(L"端末", ed.keymaps().terminal);
  for (const std::wstring& name : ed.modes().enabledMinorModes(id))
    if (const Keymap* map = ed.modes().minorKeymap(name)) section(L"マイナーモード " + name, *map);
  std::vector<std::wstring> chain = ed.modes().chain(state ? state->major : L"fundamental-mode");  // 根 → 自分
  for (auto it = chain.rbegin(); it != chain.rend(); ++it)
    if (const Keymap* map = ed.modes().majorKeymap(*it)) section(*it, *map);
  section(L"全体", ed.keymaps().global);
  return out;
}

}  // namespace

void registerHelpFeature(Editor& ed) {
  Editor* e = &ed;
  auto plain = [e](const std::wstring& name, std::function<Value(const CallContext&)> body) {
    Command& c = e->implement(name, std::move(body));
    c.collect = nullptr;
    return &c;
  };
  plain(L"help-for-help", [e](const CallContext&) {
    e->showText(L"*Help*", kHelpForHelp);
    return Value::null();
  });
  plain(L"help-with-tutorial", [e](const CallContext&) {
    const std::wstring text = survivalCardText(*e);
    Buffer& b = e->getOrCreate(L"*nem Survival Card*");
    b.setContent(text);
    e->setMajorMode(b, L"help-mode");
    e->switchToBuffer(b);
    b.setPoint(0);
    e->setWindowPoint(e->selectedWindow(), 0);
    return Value::null();
  });

  Command& dk = *plain(L"describe-key", [e](const CallContext&) {
    e->pushReader(std::make_shared<DescribeKeyReader>(false));
    return Value::null();
  });
  dk.params.clear();
  Command& dkb = *plain(L"describe-key-briefly", [e](const CallContext&) {
    e->pushReader(std::make_shared<DescribeKeyReader>(true));
    return Value::null();
  });
  dkb.params.clear();
  plain(L"describe-bindings", [e](const CallContext&) {
    const std::wstring text = bindingsText(*e);
    e->showText(L"*Help*", text);
    return Value::string(text);
  });

  Command& dc = ed.implement(L"describe-command", [e](const CallContext& c) {
    const std::wstring name = c.string(L"name");
    const Command* cmd = e->commands().find(name);
    if (!cmd) throw NemError(name + L" は定義されていません");
    const std::wstring text = describeCommandText(*e, *cmd);
    if (c.calledInteractively) e->showText(L"*Help*", text);
    return Value::string(text);
  });
  (void)dc;  // 尋ね方（collect）は core/Help.cpp の物をそのまま使う

  Command& ap = ed.implement(L"apropos-command", [e](const CallContext& c) {
    const std::wstring pattern = c.string(L"pattern");
    text::SearchSpec spec;
    spec.pattern = pattern;
    spec.regex = true;
    spec.caseFold = !text::patternHasUppercase(pattern, true);
    auto hit = [&](const std::wstring& s) {
      const text::Text t{s};
      const auto r = text::search(t, spec, 0, t.size());
      if (!r.status.isOk()) throw NemError(r.status.message);
      return r.value.has_value();
    };
    std::wstring body;
    std::vector<Value> out;
    for (const std::wstring& name : e->commands().names()) {  // 名前の順
      const Command* cmd = e->commands().find(name);
      if (!cmd || !cmd->implemented || !(hit(name) || hit(cmd->doc))) continue;
      const auto key = effectiveKey(*e, name);
      body += name + (key ? L"  (" + *key + L")" : std::wstring()) + L"\n    " + cmd->doc.substr(0, cmd->doc.find(L'\n')) + L"\n";
      out.push_back(Value::string(name));
    }
    e->showText(L"*Apropos*", L"「" + pattern + L"」に合うコマンド: " + std::to_wstring(out.size()) + L" 件\n\n" + body);
    return Value::array(std::move(out));
  });
  ap.collect = ed.askString(L"pattern", [] {
    MinibufferRequest r;
    r.prompt = L"Apropos command (regexp): ";
    return r;
  });

  Command& dop = ed.implement(L"describe-option", [e](const CallContext& c) {
    const std::wstring text = e->options().describeOption(c.string(L"name"), e->working().id);
    e->showText(L"*Help*", text + L"\n");
    return Value::null();
  });
  dop.collect = ed.askString(L"name", [e] {
    MinibufferRequest r;
    r.prompt = L"Describe option: ";
    r.history = L"option";
    r.asciiOnly = r.spaceCompletes = r.requireMatch = true;
    r.complete = Editor::listCompleter(e->options().names());
    return r;
  });
}

}  // namespace nem::core
