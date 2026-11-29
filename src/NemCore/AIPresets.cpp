#include "NemCore/AIPresets.h"

#include <algorithm>

namespace nem {

// ---- AIPreset ----

std::wstring AIPreset::resolveSystem(const AIPresetContext& ctx) const {
    if (systemText) return *systemText;
    if (systemFunction) {
        auto r = systemFunction(ctx);
        if (r) return *r;
    }
    throw NemError(name + L": system は文字列を返す");
}

AIPreset AIPreset::fallback() {
    AIPreset p;
    p.name = L"default";
    p.doc = L"組み込みの既定（default が定義されていないときに使う）";
    p.tools = {L"find-file", L"save-buffer", L"buffer-lines", L"search-lines", L"apply-patch", L"replace-text",
               L"insert", L"erase-buffer", L"shell-command", L"load-file", L"call-command"};
    p.systemFunction = [](const AIPresetContext& ctx) -> std::optional<std::wstring> {
        return L"You are an agent inside the nem editor. Act only through the tools (editor commands). "
               L"Read files partially with buffer-lines/search-lines and edit with apply-patch or replace-text. "
               L"Current directory: " + ctx.cwd + L". Reply with a short Japanese summary when done.";
    };
    return p;
}

Value AIPreset::toValue() const {
    Value o = Value::obj();
    o.set(L"name", Value::string(name));
    o.set(L"doc", Value::string(doc));
    std::vector<Value> t;
    for (const auto& x : tools) t.push_back(Value::string(x));
    o.set(L"tools", Value::array(std::move(t)));
    if (systemText) o.set(L"system", Value::string(*systemText));
    else o.set(L"system", Value::string(L"(function)"));
    return o;
}

// ---- AIPresets ----

void AIPresets::define(const Value& spec, AISystemFunction systemFunction) {
    const Value* name = spec.get(L"name");
    const Value* tools = spec.get(L"tools");
    if (!name || !name->isString() || name->s.empty() || !tools || !tools->isList()) {
        throw NemError(L"defineAIPreset: name と tools が要ります");
    }
    AIPreset p;
    p.name = name->s;
    if (const Value* d = spec.get(L"doc"); d && d->isString()) p.doc = d->s;
    for (const auto& t : tools->list) {
        if (!t.isString()) throw NemError(L"defineAIPreset: name と tools が要ります");
        p.tools.push_back(t.s);
    }
    const Value* sys = spec.get(L"system");
    if (sys && sys->isString()) {
        p.systemText = sys->s;
    } else if (systemFunction) {
        // JS の関数は JS 側が束ねて渡す（spec の system は関数なので Value には載らない）
        p.systemFunction = std::move(systemFunction);
    } else {
        throw NemError(L"defineAIPreset: system は文字列か関数");
    }
    presets_[p.name] = std::move(p);
}

void AIPresets::define(AIPreset p) {
    if (p.name.empty() || p.tools.empty()) throw NemError(L"defineAIPreset: name と tools が要ります");
    if (!p.systemText && !p.systemFunction) throw NemError(L"defineAIPreset: system は文字列か関数");
    presets_[p.name] = std::move(p);
}

const AIPreset* AIPresets::find(const std::wstring& name) const {
    auto it = presets_.find(name);
    return it == presets_.end() ? nullptr : &it->second;
}

std::vector<std::wstring> AIPresets::names() const {
    std::vector<std::wstring> out;
    out.reserve(presets_.size());
    for (const auto& [k, v] : presets_) out.push_back(k); // std::map なので名前の順
    return out;
}

AIPreset AIPresets::get(const std::wstring& nameIn, const std::wstring& optionValue) const {
    std::wstring name = nameIn;
    if (name.empty()) name = optionValue;
    if (name.empty()) name = L"default";
    if (const AIPreset* p = find(name)) return *p;
    if (name == L"default") return AIPreset::fallback();
    std::wstring list;
    for (const auto& n : names()) {
        if (!list.empty()) list += L"・";
        list += n;
    }
    throw NemError(L"AI の組がありません: " + name + L"（" + list + L"）");
}

bool AIPresets::neverCallable(const std::wstring& command) {
    return command == L"save-buffers-kill-terminal" || command == L"llm-set-api-key" ||
           command == L"ui-key-event" || command == L"ui-mouse-event";
}

std::vector<std::wstring> AIPresets::usableTools(const std::vector<std::wstring>& tools,
                                                 const std::function<bool(const std::wstring&)>& callable) {
    std::vector<std::wstring> out;
    for (const auto& t : tools) {
        if (neverCallable(t)) continue;
        if (callable && !callable(t)) continue;
        if (std::find(out.begin(), out.end(), t) != out.end()) continue;
        out.push_back(t);
    }
    return out;
}

} // namespace nem
