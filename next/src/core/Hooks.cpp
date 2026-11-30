// NemCore: フック（options-modes.md §2.5）の実装。
#include "nem/core/Hooks.h"
#include "nem/Base.h"

#include <algorithm>
#include <exception>

namespace nem::core {

void HookRegistry::declare(const std::wstring& hook) { declared_[hook] = true; }

std::vector<std::wstring> HookRegistry::declaredNames() const {
    std::vector<std::wstring> v;
    for (const auto& [k, _] : declared_) v.push_back(k);
    for (const auto& [k, fns] : hooks_) if (!fns.empty() && !declared_.count(k)) v.push_back(k);
    std::sort(v.begin(), v.end());
    return v;
}

void HookRegistry::add(const std::wstring& hook, const std::wstring& id, Fn fn) {
    auto& list = hooks_[hook];
    for (auto& [existing, f] : list) {
        if (existing == id) { f = std::move(fn); return; } // 同じ id は置き換え（位置はそのまま）
    }
    list.emplace_back(id, std::move(fn));
}

void HookRegistry::remove(const std::wstring& hook, const std::wstring& id) {
    auto it = hooks_.find(hook);
    if (it == hooks_.end()) return;
    auto& list = it->second;
    for (auto li = list.begin(); li != list.end(); ++li) {
        if (li->first == id) { list.erase(li); break; }
    }
}

bool HookRegistry::has(const std::wstring& hook, const std::wstring& id) const {
    auto it = hooks_.find(hook);
    if (it == hooks_.end()) return false;
    for (const auto& [existing, _] : it->second) if (existing == id) return true;
    return false;
}

size_t HookRegistry::count(const std::wstring& hook) const {
    auto it = hooks_.find(hook);
    return it == hooks_.end() ? 0 : it->second.size();
}

std::vector<std::wstring> HookRegistry::ids(const std::wstring& hook) const {
    std::vector<std::wstring> v;
    auto it = hooks_.find(hook);
    if (it == hooks_.end()) return v;
    for (const auto& [id, _] : it->second) v.push_back(id);
    return v;
}

std::vector<std::wstring> HookRegistry::run(const std::wstring& hook, const std::wstring& bufferName) {
    std::vector<std::wstring> out;
    auto it = hooks_.find(hook);
    if (it == hooks_.end()) return out;
    // 走らせている間に add/remove されても壊れないよう、id の並びを写してから順に引く。
    std::vector<std::wstring> order;
    for (const auto& [id, _] : it->second) order.push_back(id);
    for (const auto& id : order) {
        Fn fn;
        {
            auto cur = hooks_.find(hook);
            if (cur == hooks_.end()) break;
            bool found = false;
            for (const auto& [eid, f] : cur->second) if (eid == id) { fn = f; found = true; break; }
            if (!found || !fn) continue; // 走らせる前に外された
        }
        std::wstring error;
        bool failed = false;
        try {
            fn(bufferName);
        } catch (const NemError& e) {
            failed = true; error = e.message;
        } catch (const std::exception& e) {
            failed = true; error = utf8ToWide(e.what());
        } catch (...) {
            failed = true; error = L"不明な誤り";
        }
        if (failed) {
            remove(hook, id); // 誤りを出した関数はその場で外す
            std::wstring m = hook + L" のフック " + id + L" を外しました: " + error;
            out.push_back(m);
            if (message) message(m);
        }
    }
    return out;
}

void declareCoreHooks(HookRegistry& h) {
    static const wchar_t* const kHooks[] = {
        L"after-change-major-mode-hook", L"after-save-hook", L"auto-fill-mode-hook", L"buffer-menu-mode-hook", L"display-line-numbers-mode-hook",
        L"c++-mode-hook", L"c-mode-hook", L"compilation-mode-hook", L"completion-list-mode-hook",
        L"customize-mode-hook", L"dired-mode-hook", L"find-file-hook", L"fundamental-mode-hook",
        L"grep-mode-hook", L"help-mode-hook", L"java-mode-hook", L"js-mode-hook",
        L"markdown-mode-hook", L"prog-mode-hook", L"read-only-mode-hook", L"special-mode-hook",
        L"swift-mode-hook", L"text-mode-hook",
    };
    for (auto n : kHooks) h.declare(n);
}

} // namespace nem::core
