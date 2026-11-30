// NemCore: 外部ツールの状態の登録簿（W-28）。行の調べ方（probe）は ExternalToolProbes.cpp ほか、依存を知っている層が差す。
#include "NemCore/ExternalTools.h"

#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace nem {

std::wstring toolStateText(ToolState s) {
    switch (s) {
    case ToolState::Checking: return L"[確認中]";
    case ToolState::Ok: return L"[使える]";
    case ToolState::Partial: return L"[一部使えない]";
    case ToolState::Missing: return L"[使えない]";
    default: return L"[未確認]";
    }
}

ToolLine& ToolReport::add(std::wstring label, std::wstring value) {
    ToolLine l;
    l.label = std::move(label);
    l.value = std::move(value);
    lines.push_back(std::move(l));
    return lines.back();
}

ToolLine& ToolReport::addOption(std::wstring option, std::wstring value) {
    ToolLine& l = add(L"設定 " + option, std::move(value));
    l.option = std::move(option);
    return l;
}

namespace {

int severity(ToolState s) {
    switch (s) {
    case ToolState::Missing: return 3;
    case ToolState::Partial: return 2;
    case ToolState::Ok: return 1;
    default: return 0;
    }
}

// 裏の調べの鍵。仮の表示（調べる相手を含む）が違えば別の調べ。
std::wstring laterKey(const std::wstring& id, const ToolLine& l) { return id + L"\n" + l.label + L"\n" + l.value; }

} // namespace

struct ExternalTools::Shared {
    bool alive = true;                         // 主スレッドだけが読み書きする
    unsigned epoch = 0;                        // refresh のたびに進む。古い結果は捨てる（主スレッドだけ）
    std::map<std::wstring, ToolReport> base;   // probe が返したままの結果（主スレッドだけ）
    std::map<std::wstring, ToolLater> done;    // 届いた裏の結果（主スレッドだけ）
    std::set<std::wstring> inFlight;           // 走っている裏の調べ（主スレッドだけ）
    std::vector<std::thread> threads;

    // probe の結果に、届いた裏の結果を重ねる。
    ToolReport compose(const std::wstring& id) const {
        auto b = base.find(id);
        if (b == base.end()) return ToolReport{};
        ToolReport r = b->second;
        bool waiting = false;
        for (ToolLine& l : r.lines) {
            if (!l.deferred) continue;
            const std::wstring key = laterKey(id, l);
            l.deferred = nullptr;
            auto d = done.find(key);
            if (d == done.end()) { waiting = true; continue; }
            l.value = d->second.value;
            if (d->second.state && severity(*d->second.state) > severity(r.state)) r.state = *d->second.state;
            r.fixes.insert(r.fixes.end(), d->second.fixes.begin(), d->second.fixes.end());
        }
        if (waiting && r.state != ToolState::Missing) r.state = ToolState::Checking;
        return r;
    }
};

ExternalTools::ExternalTools() : shared_(std::make_shared<Shared>()) {}

ExternalTools::~ExternalTools() {
    shared_->alive = false;
    // 裏の調べは自分の時間切れ（版 5 秒・接続 3 秒）で終わる。終わるのを待ってから消える
    for (std::thread& t : shared_->threads)
        if (t.joinable()) t.join();
}

void ExternalTools::declare(const std::wstring& id, const std::wstring& title, const std::wstring& commands) {
    for (ToolEntry& e : entries_) {
        if (e.id == id) { e.title = title; e.commands = commands; return; }
    }
    ToolEntry e;
    e.id = id;
    e.title = title;
    e.commands = commands;
    entries_.push_back(std::move(e));
}

void ExternalTools::setProbe(const std::wstring& id, ToolProbe probe) {
    for (ToolEntry& e : entries_) {
        if (e.id == id) { e.probe = std::move(probe); return; }
    }
    declare(id, id, L"");
    entries_.back().probe = std::move(probe);
}

const ToolEntry* ExternalTools::find(const std::wstring& id) const {
    for (const ToolEntry& e : entries_)
        if (e.id == id) return &e;
    return nullptr;
}

int ExternalTools::pending() const { return static_cast<int>(shared_->inFlight.size()); }

void ExternalTools::refresh(const std::wstring& directory) {
    directory_ = directory;
    checked_ = true;
    ++shared_->epoch;
    shared_->done.clear();
    shared_->inFlight.clear();
    run(false);
}

void ExternalTools::reevaluate() {
    if (checked_) run(true);
}

void ExternalTools::run(bool keepResults) {
    const ToolContext context{directory_};
    shared_->base.clear();
    for (ToolEntry& e : entries_) {
        if (!e.probe) { e.report = ToolReport{}; continue; }
        try {
            shared_->base[e.id] = e.probe(context);
        } catch (...) {
            ToolReport r;
            r.add(L"状態", L"調べる途中で誤りが起きました");
            shared_->base[e.id] = std::move(r);
        }
    }
    // 裏の調べを起こす。作り直し（keepResults）では、届いた物と走っている物は起こし直さない
    struct Job { std::wstring key; std::function<ToolLater()> work; };
    std::vector<Job> jobs;
    for (ToolEntry& e : entries_) {
        auto b = shared_->base.find(e.id);
        if (b == shared_->base.end()) continue;
        for (const ToolLine& l : b->second.lines) {
            if (!l.deferred) continue;
            const std::wstring key = laterKey(e.id, l);
            if (keepResults && (shared_->done.count(key) || shared_->inFlight.count(key))) continue;
            shared_->inFlight.insert(key);
            jobs.push_back(Job{key, l.deferred});
        }
        e.report = shared_->compose(e.id);
    }

    const unsigned epoch = shared_->epoch;
    for (Job& job : jobs) {
        // 結果を受けて画面に反映する（主スレッドで走る）。ExternalTools が消えた後なら何もしない
        std::shared_ptr<Shared> shared = shared_;
        auto apply = [this, shared, epoch, key = job.key](ToolLater result) {
            if (!shared->alive || shared->epoch != epoch) return;
            shared->inFlight.erase(key);
            shared->done[key] = std::move(result);
            const std::wstring id = key.substr(0, key.find(L'\n'));
            for (ToolEntry& e : entries_)
                if (e.id == id) e.report = shared->compose(id);
            if (onChanged) onChanged();
        };
        auto work = [w = std::move(job.work)]() -> ToolLater {
            try { return w(); }
            catch (...) { return ToolLater{L"調べる途中で誤りが起きました", std::nullopt, {}}; }
        };
        std::function<void(std::function<void()>)> post = poster ? poster() : nullptr;
        if (!post) { apply(work()); continue; }
        shared_->threads.emplace_back([work = std::move(work), apply = std::move(apply), post = std::move(post)]() mutable {
            ToolLater result = work();
            post([apply, result]() { apply(result); });
        });
    }
}

} // namespace nem
