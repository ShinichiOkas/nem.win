// NemCore: Command の登録簿（最小）の実装。
#include "NemCore/Command.h"

namespace nem {

void CommandRegistry::define(const std::wstring& name, const std::wstring& doc,
                             std::function<std::wstring()> run) {
    Command c;
    c.name = name;
    c.doc = doc;
    c.implemented = true;
    c.run = std::move(run);
    commands_[name] = std::move(c);
}

void CommandRegistry::defineUnimplemented(const std::wstring& name, const std::wstring& doc) {
    Command c;
    c.name = name;
    c.doc = doc;
    c.implemented = false;
    // UI ファースト: 中身が無いことを落とさず・黙らず「未実装: <name>」と答える。
    c.run = [name]() { return L"未実装: " + name; };
    commands_[name] = std::move(c);
}

const Command* CommandRegistry::find(const std::wstring& name) const {
    auto it = commands_.find(name);
    if (it == commands_.end()) return nullptr;
    return &it->second;
}

std::optional<std::wstring> CommandRegistry::call(const std::wstring& name) const {
    const Command* c = find(name);
    if (!c) return std::nullopt;
    if (!c->run) return L"未実装: " + name;
    return c->run();
}

std::vector<std::wstring> CommandRegistry::names() const {
    std::vector<std::wstring> out;
    out.reserve(commands_.size());
    for (const auto& kv : commands_) out.push_back(kv.first);
    return out; // std::map なので辞書順
}

} // namespace nem
