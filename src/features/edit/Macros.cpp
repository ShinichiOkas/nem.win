// キーボードマクロ（features §5・commands §9・AD-2）。キー列ではなく {コマンド名, 既定値でない引数} の列で記録する。
// 記録の口は CommandRegistry::invocationObserver（対話で実行された recordable のコマンドが本体の前に流れる）。
// 名前を付けたマクロは ~/.nem/macros.json（files-state §1.5）。書く前に読み直し、知らない項目も残す。
#include <algorithm>
#include <map>
#include <optional>

#include "EditCommon.h"
#include "nem/core/Persist.h"

namespace nem::core {
namespace {

using Calls = std::vector<Invocation>;

struct MacroState {
  bool recording = false;
  Calls current, last;
  std::map<std::wstring, Calls> named;
  int replaying = 0;
  int mxDepth = -1;  // M-x の本体の中の深さ（そこで run したコマンドは「いちばん外側」として記録する）
  // 直前の記録（誤りで終わったら捨てる。Emacs の cancel-kbd-macro-events）。serial は記録した runCommand の通し番号
  struct Undo {
    unsigned long long serial = 0;
    std::size_t size = 0;                // 記録の前の件数
    std::optional<Invocation> lastCopy;  // 記録の前の最後の 1 件（1 字ずつの結合で書き換わるので）
  } lastRecord;
};
using StatePtr = std::shared_ptr<MacroState>;

struct Counter {
  int& n;
  explicit Counter(int& v) : n(v) { ++n; }
  ~Counter() { --n; }
};

void append(Calls& calls, Invocation inv) {
  // 続けて打った 1 字ずつ（どちらも count が 1）は 1 つにまとめる
  if (inv.name == L"self-insert-command" && !calls.empty() && calls.back().name == inv.name && !calls.back().args.get(L"count") &&
      !inv.args.get(L"count")) {
    const Value* a = calls.back().args.get(L"text");
    const Value* b = inv.args.get(L"text");
    if (a && b) {
      const std::wstring joined = a->s + b->s;
      calls.back().args.set(L"text", Value::string(joined));
      return;
    }
  }
  calls.push_back(std::move(inv));
}

void replay(Editor& ed, MacroState& s, const Calls& source, long long count) {
  const Calls calls = source;  // 再生の中で定義し直されても壊れないように写す
  if (s.replaying >= 50) throw NemError(L"マクロの入れ子が深すぎます");
  Counter guard(s.replaying);
  const bool forever = count <= 0;
  const long long limit = forever ? 100000 : count;
  for (long long i = 0; i < limit; ++i) {
    for (const Invocation& c : calls) {
      try {
        ed.commands().callReplaying(c.name, c.args);
      } catch (const NemError&) {
        if (forever) return;
        throw;
      }
    }
  }
}

Value toArray(const Calls& calls) {
  Value r = Value::array();
  for (const auto& c : calls) r.list.push_back(c.toValue());
  return r;
}

std::wstring lines(const Calls& calls) {
  std::wstring t;
  for (std::size_t i = 0; i < calls.size(); ++i) {
    t += std::to_wstring(i + 1) + L". " + calls[i].name;
    if (calls[i].args.isObject() && !calls[i].args.object.empty()) t += L" " + calls[i].args.jsonString();
    t += L"\n";
  }
  return t;
}

// 名前のマクロを普通のコマンドとして登録簿に載せる
void defineNamed(Editor& ed, const StatePtr& s, const std::wstring& name) {
  const Calls& calls = s->named[name];
  std::wstring doc = L"キーボードマクロ（" + std::to_wstring(calls.size()) + L" 個のコマンド）: ";
  for (std::size_t i = 0; i < calls.size(); ++i) doc += (i ? L" → " : L"") + calls[i].name;
  Command c;
  c.name = name;
  c.doc = doc;
  c.params = {Param::count(1, L"繰り返し回数")};
  c.returnType = L"null";
  c.recordable = true;
  c.implemented = true;
  c.remote = L"write";
  Editor* e = &ed;
  std::weak_ptr<MacroState> weak = s;
  c.body = [e, weak, name](const CallContext& ctx) {
    if (auto st = weak.lock()) {
      auto it = st->named.find(name);
      if (it != st->named.end()) replay(*e, *st, it->second, ctx.integer(L"count", 1));
    }
    return Value::null();
  };
  ed.commands().define(std::move(c));
}

bool takenByCommand(Editor& ed, const MacroState& s, const std::wstring& name) {
  const Command* c = ed.commands().find(name);
  return c && c->implemented && !s.named.count(name);
}

// 読めなかった物は起動の知らせの「読めなかったもの:」に入れる（commands §9.6・files-state §1.3）
void loadNamed(Editor& ed, const StatePtr& s, std::vector<std::wstring>& problems) {
  if (isSnapshotLaunch() || !ed.config.loadUserFiles) return;  // 状態の置き場を使わない起動（nem-agent・台本）
  try {
    std::vector<std::wstring> unreadable;  // JSON でない・オブジェクトでない（files-state §1.3 の 18）
    const auto object = readStateObject(StateFile::MacrosJson, &unreadable);
    if (!unreadable.empty()) {
      problems.push_back(L"読めなかったもの: macros.json");
      return;
    }
    if (!object) return;
    for (const auto& [name, list] : object->object) {
      if (!list.isList()) {
        problems.push_back(L"読めなかったもの: macros.json: " + name);
        continue;
      }
      if (takenByCommand(ed, *s, name)) {
        problems.push_back(L"読めなかったもの: macros.json: " + name + L"（既にあるコマンド）");
        continue;
      }
      Calls calls;
      for (const Value& v : list.list) {
        const Value* n = v.get(L"name");
        if (!n || !n->isString()) continue;
        Invocation inv;
        inv.name = n->s;
        if (const Value* a = v.get(L"args"); a && a->isObject()) inv.args = *a;
        calls.push_back(std::move(inv));
      }
      s->named[name] = std::move(calls);
      defineNamed(ed, s, name);
    }
  } catch (const NemError&) {
    problems.push_back(L"読めなかったもの: macros.json");
  }
}

// 1 件を書き足す（calls が無ければ消す）。書く直前にファイルを読み直し、読めないファイルは上書きしない。
bool persist(Editor& ed, const std::wstring& name, const Calls* calls) {
  if (isSnapshotLaunch() || !ed.config.loadUserFiles) return false;
  Value root = Value::obj();
  if (const auto existing = readStateText(StateFile::MacrosJson)) {
    Value parsed;
    try {
      parsed = Value::parseJson(*existing);
    } catch (const NemError&) {
      throw NemError(L"macros.json が読めないので書きません");
    }
    if (!parsed.isObject()) throw NemError(L"macros.json が読めないので書きません");
    root = std::move(parsed);
  }
  if (calls) root.set(name, toArray(*calls));
  else std::erase_if(root.object, [&](const auto& p) { return p.first == name; });
  writeStateObject(StateFile::MacrosJson, root);
  return true;
}

}  // namespace

void registerMacroCommands(Editor& ed) {
  Editor* e = &ed;
  auto s = std::make_shared<MacroState>();
  auto nothing = [](std::function<void(const CallContext&)> f) {
    return [f](const CallContext& c) {
      f(c);
      return Value::null();
    };
  };

  // ---------------------------------------------------------------- 記録の口
  auto previous = ed.commands().invocationObserver;
  ed.commands().invocationObserver = [e, s, previous](const Invocation& inv) {
    if (previous) previous(inv);
    if (!s->recording || s->replaying || e->minibufferSelected()) return;
    const int depth = e->commands().depth();
    if (depth > 0 && depth != s->mxDepth) return;
    s->lastRecord.serial = e->runSerial();
    s->lastRecord.size = s->current.size();
    s->lastRecord.lastCopy = s->current.empty() ? std::nullopt : std::optional<Invocation>(s->current.back());
    append(s->current, inv);
  };
  // 対話で走らせたコマンドが誤りで終わったら、そのコマンドを記録から捨てて定義を終える（W-16 の 5・S-90。Emacs の
  // command-error-default-function → discard-input → cancel-kbd-macro-events と end_kbd_macro）。最後のマクロは、捨てた後の記録になる
  ed.onCommandError = [e, s](unsigned long long serial) {
    if (!s->recording || e->minibufferSelected()) return;
    if (s->lastRecord.serial == serial && s->lastRecord.serial != 0) {
      if (s->current.size() > s->lastRecord.size) s->current.erase(s->current.begin() + static_cast<std::ptrdiff_t>(s->lastRecord.size), s->current.end());
      if (s->lastRecord.lastCopy && !s->current.empty()) s->current.back() = *s->lastRecord.lastCopy;
    }
    s->lastRecord.serial = 0;
    s->recording = false;
    s->last = std::move(s->current);
    s->current.clear();
  };
  if (Command* c = ed.commands().findMutable(L"execute-extended-command")) {
    if (auto body = c->body) {
      c->body = [e, s, body](const CallContext& ctx) {
        struct Restore {
          int& v;
          int saved;
          ~Restore() { v = saved; }
        } restore{s->mxDepth, s->mxDepth};
        if (e->commands().depth() == 1) s->mxDepth = 1;
        return body(ctx);
      };
    }
  }
  auto suffix = ed.modes().modeLineSuffix;
  ed.modes().modeLineSuffix = [s, suffix] {
    std::wstring r = suffix ? suffix() : std::wstring();
    if (s->recording) r += r.empty() ? L"Def" : L" Def";
    return r;
  };
  // ミニバッファの外の C-g は記録をやめる（最後のマクロは前のまま）
  if (Command* c = ed.commands().findMutable(L"keyboard-quit")) {
    if (auto body = c->body) {
      c->body = [e, s, body](const CallContext& ctx) {
        const bool abort = s->recording && !e->minibufferSelected();
        Value r = body(ctx);
        if (abort) {
          s->recording = false;
          s->current.clear();
          e->message(L"Keyboard macro aborted");
        }
        return r;
      };
    }
  }

  // ---------------------------------------------------------------- 記録
  auto start = [e, s](bool appending) {
    if (s->recording) throw NemError(L"Already defining keyboard macro");
    s->recording = true;
    s->current = appending ? s->last : Calls{};
    e->message(appending ? L"Appending to kbd macro..." : L"Defining kbd macro...");
  };
  auto finish = [e, s]() -> Value {
    if (!s->recording) throw NemError(L"Not defining kbd macro");
    s->recording = false;
    s->last = std::move(s->current);
    s->current.clear();
    e->message(L"Keyboard macro defined");
    return Value::integer(static_cast<long long>(s->last.size()));
  };
  auto callLast = [e, s](long long count) {
    if (s->recording) throw NemError(L"Can't execute anonymous macro while defining one");
    if (s->last.empty()) throw NemError(L"No kbd macro has been defined");
    replay(*e, *s, s->last, count);
  };

  Command& sk = ed.implement(L"start-kbd-macro", nothing([start](const CallContext& c) { start(c.boolean(L"append", false)); }));
  sk.collect = [](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (prefix) args.set(L"append", Value::boolean(true));
    proceed(std::move(args));
  };
  ed.implement(L"end-kbd-macro", [finish](const CallContext&) { return finish(); });

  // 直後に繰り返しのキーでもう一度（対話で呼んだときだけ）。1 回限りの状態 kmacro-repeat（keymaps.kmacro-repeat: `<repeat-key>` →
  // call-last-kbd-macro。Emacs の kmacro-call-macro が繰り返しのたびに積み直す set-transient-map）。繰り返しのキーは、呼んだキー列の最後のキー
  // （Emacs の repeat-key = last-input-event。キー列が 2 打以上のときだけ。C-x e なら e。1 打の呼び出し〈F4 など〉は、その打を何度打っても
  // 全体の割り当てが同じ働きをするので状態を作らない）。キー名はコアに書かない（issue #78）。繰り返しの中の 1 打は状態のキーなので同じキーを続ける。
  // ほかのキーが来たら外して普通に処理する（exit-and-process）
  class KmacroRepeatState final : public KeyState {
   public:
    std::wstring keymapName() const override { return L"kmacro-repeat"; }
  };
  // 繰り返しの状態に入る（call-last-kbd-macro と kmacro-end-or-call-macro が共通に使う。Emacs はどちらも kmacro-call-macro へ行く）。
  // 繰り返しのキーは、マクロを流す前に決める（流すと「いまのコマンドを呼んだキー」が変わる）。決めたら直前の繰り返しの状態を外す
  // 引数は kmacro.el の kmacro-call-macro と同じ: `(or (null arg) (> arg 0))` のときだけ繰り返しの状態を作る（C-u 0・負の数では作らない。
  // 状態の外し〈直前の繰り返しを置き換える〉はどの引数でも行う）。引数なし（count が無い）は 1 回
  auto repeatKeyBeforeRun = [e](const CallContext& c) {
    const auto again = e->keyState<KmacroRepeatState>();
    std::wstring repeatKey;
    if (c.calledInteractively && (again || e->lastCommandKeyCount() >= 2) && (!c.has(L"count") || c.integer(L"count", 1) > 0))
      repeatKey = e->lastCommandEvent();
    if (again) e->popKeyState(again.get());  // 直前の繰り返しは、この呼び出しが置き換える
    return repeatKey;
  };
  // 出ている文言があれば手掛かりは出さない（Emacs は (unless (current-message) (message …))。call-last-kbd-macro・kmacro-end-or-call-macro とも）
  auto enterRepeat = [e](const std::wstring& repeatKey) {
    if (repeatKey.empty()) return;
    if (e->currentMessage().empty()) e->message(L"(Type " + repeatKey + L" to repeat macro)");
    e->pushKeyState(std::make_shared<KmacroRepeatState>(), repeatKey);
  };
  ed.implement(L"call-last-kbd-macro", nothing([callLast, repeatKeyBeforeRun, enterRepeat](const CallContext& c) {
                 const std::wstring repeatKey = repeatKeyBeforeRun(c);
                 callLast(c.integer(L"count", 1));
                 enterRepeat(repeatKey);
               }));
  ed.implement(L"kmacro-start-or-end", nothing([s, start, finish](const CallContext&) {
                 if (s->recording) finish();
                 else start(false);
               }));
  // 記録中なら終える・そうでなければ流す。どちらも、キー列（2 打以上）で呼ばれたときは繰り返しのキーを作る（kmacro-call-macro。1 打の F4 は作らない）
  ed.implement(L"kmacro-end-or-call-macro", nothing([s, finish, callLast, repeatKeyBeforeRun, enterRepeat](const CallContext& c) {
                 const std::wstring repeatKey = repeatKeyBeforeRun(c);
                 const bool ending = s->recording;
                 if (ending) finish();
                 else callLast(c.integer(L"count", 1));
                 enterRepeat(repeatKey);
               }));

  // ---------------------------------------------------------------- 見る
  ed.implement(L"kbd-macro-contents", [s](const CallContext& c) {
    if (!c.has(L"name")) return toArray(s->last);
    auto it = s->named.find(c.string(L"name"));
    if (it == s->named.end()) throw NemError(L"そのマクロはありません: " + c.string(L"name"));
    return toArray(it->second);
  });
  ed.implement(L"describe-kbd-macro", nothing([e, s](const CallContext&) {
                 if (s->last.empty()) throw NemError(L"No kbd macro has been defined");
                 e->showText(L"*Help*", L"最後のキーボードマクロ（" + std::to_wstring(s->last.size()) +
                                            L" 個のコマンド。AI のツールコールと同じ形・AD-2）\n\n" + lines(s->last) +
                                            L"\nM-x name-last-kbd-macro で名前を付けるとコマンドになる。\n");
               }));
  ed.implement(L"list-kbd-macros", [e, s](const CallContext&) {
    Value r = Value::obj();
    // *Help* の形は nem.mac と同じ（Persist.swift list-kbd-macros）: 保存先・名前（キー）・字下げした呼び出し
    std::wstring where = L"保存しない";
    try {
      where = displayPath(stateFilePath(StateFile::MacrosJson));
    } catch (const NemError&) {
    }
    std::wstring t = L"名前を付けたキーボードマクロ（" + where + L"）\n\n";
    for (const auto& [name, calls] : s->named) {
      r.set(name, toArray(calls));
      const auto keys = e->effectiveKeys(name);
      t += name + (keys.empty() ? std::wstring() : L"  (" + keys.front() + L")") + L"\n";
      for (const Invocation& c : calls) {
        t += L"    " + c.name;
        if (c.args.isObject() && !c.args.object.empty()) t += L" " + c.args.jsonString();
        t += L"\n";
      }
      t += L"\n";
    }
    if (s->named.empty()) t += L"（まだありません。C-x ( … C-x ) の後に M-x name-last-kbd-macro）\n";
    e->showText(L"*Help*", t);
    return r;
  });

  // ---------------------------------------------------------------- 名前
  auto askName = [e, s](const std::wstring& prompt, bool existing) {
    return e->askString(L"name", [s, prompt, existing] {
      MinibufferRequest r;
      r.prompt = prompt;
      r.history = L"minibuffer";  // nem.mac の履歴の名前（files-state §1.7）
      if (existing) {
        std::vector<std::wstring> names;
        for (const auto& [name, calls] : s->named) names.push_back(name);
        r.complete = Editor::listCompleter(std::move(names));
        r.requireMatch = true;
      }
      return r;
    });
  };
  Command& nm = ed.implement(L"name-last-kbd-macro", nothing([e, s](const CallContext& c) {
                              std::wstring name = c.string(L"name");
                              while (!name.empty() && iswspace(name.back())) name.pop_back();
                              while (!name.empty() && iswspace(name.front())) name.erase(name.begin());
                              if (name.empty() || std::any_of(name.begin(), name.end(), [](wchar_t ch) { return iswspace(ch) != 0; }))
                                throw NemError(L"名前に空白は使えません: " + name);
                              if (s->last.empty()) throw NemError(L"No kbd macro has been defined");
                              if (takenByCommand(*e, *s, name)) throw NemError(name + L" は既にあるコマンドです");
                              s->named[name] = s->last;
                              defineNamed(*e, s, name);
                              const bool saved = persist(*e, name, &s->last);
                              e->message(L"Macro named " + name + (saved ? L"（保存しました）" : L""));
                            }));
  nm.collect = askName(L"Name for last kbd macro: ", false);
  Command& del = ed.implement(L"delete-kbd-macro", nothing([e, s](const CallContext& c) {
                               const std::wstring name = c.string(L"name");
                               if (!s->named.erase(name)) throw NemError(L"そのマクロはありません: " + name);
                               e->commands().remove(name);
                               persist(*e, name, nullptr);
                               e->message(L"Deleted macro " + name);
                             }));
  del.collect = askName(L"Delete kbd macro: ", true);

  ed.onStartupLoad.push_back([e, s](std::vector<std::wstring>& problems) { loadNamed(*e, s, problems); });
  // JS の定義は後勝ち。macros.json のマクロを置き換えたことは黙らない（W-21）
  ed.onStartupAfterJs.push_back([e, s](std::vector<std::wstring>& notes) {
    for (const auto& entry : s->named) {
      const Command* c = e->commands().find(entry.first);
      if (c && c->doc.rfind(L"キーボードマクロ（", 0) != 0) notes.push_back(L"マクロ " + entry.first + L" を JS のコマンドが置き換えました");
    }
  });
}

}  // namespace nem::core
