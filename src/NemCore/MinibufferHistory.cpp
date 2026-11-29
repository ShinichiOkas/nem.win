// NemCore: ミニバッファの履歴の本体（features.md §7・files-state.md history.json）。
#include "NemCore/MinibufferHistory.h"

#include <algorithm>
#include <filesystem>

namespace nem::history {

std::vector<std::wstring> MinibufferHistory::history(const std::wstring& name) const {
    auto it = histories_.find(name);
    return it == histories_.end() ? std::vector<std::wstring>{} : it->second;
}

void MinibufferHistory::add(const std::wstring& name, const std::wstring& s) {
    if (s.empty()) return;
    std::vector<std::wstring>& h = histories_[name];
    // 同じものは前から除いて末尾へ
    h.erase(std::remove(h.begin(), h.end(), s), h.end());
    h.push_back(s);
    if (h.size() > limit) h.erase(h.begin(), h.begin() + static_cast<std::ptrdiff_t>(h.size() - limit));
    save();
}

void MinibufferHistory::move(int d) {
    std::optional<std::wstring> name = host_.currentHistoryName();
    if (!name) { host_.flash(L"No history"); return; }
    std::vector<std::wstring> h = history(*name);
    long long cur = index_ ? static_cast<long long>(*index_) : static_cast<long long>(h.size());
    long long next = cur + d;
    if (next < 0 || (h.empty() && d < 0)) { host_.flash(L"Beginning of history; no preceding item"); return; }
    if (next > static_cast<long long>(h.size())) { host_.flash(L"End of history; no default available"); return; }
    if (!index_) stash_ = host_.minibufferText();
    if (next == static_cast<long long>(h.size())) {
        host_.setMinibufferText(stash_);
        index_.reset();
    } else {
        host_.setMinibufferText(h[static_cast<size_t>(next)]);
        index_ = static_cast<size_t>(next);
    }
}

void MinibufferHistory::resetCursor() {
    index_.reset();
    stash_.clear();
}

void MinibufferHistory::clear(const std::optional<std::wstring>& name) {
    if (name) histories_.erase(*name); else histories_.clear();
    std::wstring f = host_.historyFile();
    if (!f.empty()) {
        if (histories_.empty()) {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::path(f), ec);
        } else {
            save();
        }
    }
    host_.message(name ? L"履歴 " + *name + L" を消しました" : std::wstring(L"履歴をすべて消しました"));
}

// ---- 保存 ----
std::wstring MinibufferHistory::historiesJson(const std::map<std::wstring, std::vector<std::wstring>>& h) {
    std::wstring o = L"{";
    bool first = true;
    for (const auto& [name, items] : h) {
        if (!first) o += L',';
        first = false;
        o += macro::json::quote(name) + L":[";
        for (size_t i = 0; i < items.size(); ++i) {
            if (i) o += L',';
            o += macro::json::quote(items[i]);
        }
        o += L"]";
    }
    return o + L"}";
}

std::map<std::wstring, std::vector<std::wstring>> MinibufferHistory::parseHistoriesJson(const std::wstring& text) {
    std::map<std::wstring, std::vector<std::wstring>> out;
    macro::json::Node root = macro::json::parse(text);
    if (root.kind != macro::json::Node::Kind::Object) throw Error(L"history.json はオブジェクトではありません");
    for (const auto& [name, v] : root.object) {
        if (v.kind != macro::json::Node::Kind::Array) continue; // 配列でない値は捨てる
        std::vector<std::wstring> items;
        for (const macro::json::Node& e : v.list) {
            if (e.kind == macro::json::Node::Kind::String) items.push_back(e.s); // 文字列でない要素は捨てる
        }
        if (items.size() > limit) items.erase(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(items.size() - limit));
        out[name] = std::move(items);
    }
    return out;
}

bool MinibufferHistory::load() {
    std::wstring f = host_.historyFile();
    if (f.empty()) return true;
    auto text = macro::readUtf8File(f);
    if (!text) return true; // 無いのは誤りではない（初回）
    try {
        histories_ = parseHistoriesJson(*text);
    } catch (const Error&) {
        return false;
    }
    return true;
}

void MinibufferHistory::save() {
    if (!host_.savehistMode()) return;
    std::wstring f = host_.historyFile();
    if (f.empty()) return;
    macro::writeUtf8File(f, historiesJson(histories_));
}

} // namespace nem::history
