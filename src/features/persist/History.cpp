// ミニバッファの履歴を ~/.nem/history.json に残す（files-state.md §1.7・features.md §7）。
// 形: 名前 → 文字列の配列（古い順）。1 つの名前は 100 件まで。savehist-mode が nil なら書かない（読むのは常に）。
// 入れてある nem と同じファイルなので、書くときはディスクにある分を古い側に残す。読めないファイルは上書きしない。
#include <algorithm>

#include "nem/core/Editor.h"
#include "nem/core/Persist.h"

namespace nem::core {
namespace {

constexpr std::size_t kLimit = 100;
using Histories = std::map<std::wstring, std::vector<std::wstring>>;

// 配列でない値・文字列でない要素は捨てる
Histories fromValue(const Value& root) {
  Histories h;
  for (const auto& [name, v] : root.object) {
    if (!v.isList()) continue;
    for (const Value& x : v.list)
      if (x.isString() && !x.s.empty()) h[name].push_back(x.s);
  }
  return h;
}

// older の後ろに newer を足す（同じ入力は前の位置から除く）。古い方から落として 100 件まで
std::vector<std::wstring> merge(std::vector<std::wstring> older, const std::vector<std::wstring>& newer) {
  for (const auto& s : newer) std::erase(older, s);
  older.insert(older.end(), newer.begin(), newer.end());
  if (older.size() > kLimit) older.erase(older.begin(), older.end() - static_cast<std::ptrdiff_t>(kLimit));
  return older;
}

// ディスクの中身。ファイルが無ければ空。読めなければ nullopt。
std::optional<Histories> readDisk() {
  std::vector<std::wstring> unreadable;
  const std::optional<Value> v = readStateObject(StateFile::HistoryJson, &unreadable);
  if (!unreadable.empty()) return std::nullopt;
  return v ? fromValue(*v) : Histories{};
}

void write(const Histories& h) {
  Value root = Value::obj();
  for (const auto& [name, list] : h) {
    if (list.empty()) continue;
    std::vector<Value> items;
    for (const auto& s : list) items.push_back(Value::string(s));
    root.set(name, Value::array(std::move(items)));
  }
  if (root.object.empty()) removeStateFile(StateFile::HistoryJson);
  else writeStateObject(StateFile::HistoryJson, root);
}

}  // namespace

void registerHistoryPersistence(Editor& ed) {
  Editor* e = &ed;
  auto broken = std::make_shared<bool>(false);  // 起動で読めなかった（上書きしない）
  ed.onStartupLoad.push_back([e, broken](std::vector<std::wstring>& problems) {
    if (!e->config.loadUserFiles) return;  // nem-agent は利用者の状態を読まない（ai.md §7）
    const std::optional<Histories> disk = readDisk();
    if (!disk) {
      *broken = true;
      problems.push_back(L"読めなかったもの: history.json");
      return;
    }
    auto& memory = e->minibufferHistories();
    for (const auto& [name, list] : *disk) memory[name] = merge(list, memory[name]);
  });
  ed.onHistoryAdded = [e, broken] {
    if (*broken || !e->config.loadUserFiles || !e->optionBool(L"savehist-mode", true)) return;
    try {
      std::optional<Histories> disk = readDisk();
      if (!disk) return;
      for (const auto& [name, list] : e->minibufferHistories()) (*disk)[name] = merge((*disk)[name], list);
      write(*disk);
    } catch (const NemError& err) {
      e->message(err.message);
    }
  };
  Command& clear = ed.implement(L"clear-minibuffer-history", [e, broken](const CallContext& c) {
    const std::wstring name = c.string(L"name");
    auto& memory = e->minibufferHistories();
    if (name.empty()) memory.clear();
    else memory.erase(name);
    if (!*broken && e->config.loadUserFiles) {
      std::optional<Histories> disk = readDisk();
      if (disk) {
        if (name.empty()) disk->clear();
        else disk->erase(name);
        write(*disk);
      }
    }
    if (c.calledInteractively) e->message(name.empty() ? std::wstring(L"履歴をすべて消しました") : L"履歴 " + name + L" を消しました");
    return Value::null();
  });
  // 対話では名前を尋ねる（空で全部）
  clear.collect = [e](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
    if (args.get(L"name")) {
      proceed(std::move(args));
      return;
    }
    MinibufferRequest r;
    r.prompt = L"Clear history (空で全部): ";
    std::vector<std::wstring> names;
    for (const auto& [name, list] : e->minibufferHistories()) names.push_back(name);
    r.complete = Editor::listCompleter(std::move(names));
    r.done = [args, proceed](const std::wstring& input) mutable {
      if (!input.empty()) args.set(L"name", Value::string(input));
      proceed(args);
    };
    e->read(std::move(r));
  };
  ed.implement(L"minibuffer-history", [e](const CallContext& c) {
    std::vector<Value> out;
    const auto& all = e->minibufferHistories();
    const auto it = all.find(c.string(L"name", L"minibuffer"));
    if (it != all.end())
      for (const auto& s : it->second) out.push_back(Value::string(s));
    return Value::array(std::move(out));
  }).collect = nullptr;
}

}  // namespace nem::core
