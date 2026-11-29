// nem-agent: コンソールから M-x ai を 1 回走らせる（ai.md §7）。窓・WebView2 は持たない。
//   nem-agent <cwd> "<task>" [provider] [model]
//   - 引数が 2 つ未満なら使い方を出して 2 で終わる
//   - provider の既定は ollama。組は fallback（default）だけ（JS の組の読み込みは WebView2 の ScriptHost の層。ここでは束ねない）
//   - cwd へ移って ai を始め、終わるか 1800 秒まで回す。*AI* の本文・`--- <往復> 往復・<秒> 秒`・`buffers: …` を出す
//   - 始められなければ `error: <文>` で 1。時間切れは 0
#include "NemAssist/Agent.h"
#include "NemAssist/Http.h"
#include "NemAssist/LLM.h"
#include "NemAssist/Secrets.h"
#include "NemCore/Editor.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

using Clock = std::chrono::steady_clock;

// メインスレッドへの渡し口（Dispatcher）とタイマー。WinHTTP の完了は別スレッドから post される。
struct Loop {
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::function<void()>> queue;
    struct Timer { Clock::time_point due; std::function<void()> f; };
    std::vector<Timer> timers;

    void post(std::function<void()> f) {
        { std::lock_guard<std::mutex> g(m); queue.push_back(std::move(f)); }
        cv.notify_one();
    }
    void after(unsigned ms, std::function<void()> f) {
        { std::lock_guard<std::mutex> g(m); timers.push_back({Clock::now() + std::chrono::milliseconds(ms), std::move(f)}); }
        cv.notify_one();
    }
    // 1 つ取り出して走らせる。無ければ deadline まで待つ。走らせたら true。
    bool runOne(Clock::time_point deadline) {
        std::function<void()> f;
        {
            std::unique_lock<std::mutex> lk(m);
            auto pickTimer = [&]() -> bool {
                auto now = Clock::now();
                for (auto it = timers.begin(); it != timers.end(); ++it) {
                    if (it->due <= now) { f = std::move(it->f); timers.erase(it); return true; }
                }
                return false;
            };
            while (queue.empty() && !pickTimer()) {
                Clock::time_point until = deadline;
                for (const auto& t : timers) until = std::min(until, t.due);
                if (cv.wait_until(lk, until) == std::cv_status::timeout && Clock::now() >= deadline) return false;
            }
            if (!f) { f = std::move(queue.front()); queue.pop_front(); }
        }
        if (f) f();
        return true;
    }
};

void writeUtf8(FILE* out, const std::wstring& s) {
    std::string u = nem::wideToUtf8(s);
    fwrite(u.data(), 1, u.size(), out);
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc < 3) {
        writeUtf8(stderr, L"usage: nem-agent <cwd> \"<task>\" [provider] [model]\n");
        return 2;
    }
    const std::wstring cwd = argv[1];
    const std::wstring task = argv[2];
    const std::wstring provider = argc > 3 ? argv[3] : L"ollama";
    const std::optional<std::wstring> model = argc > 4 ? std::optional<std::wstring>(argv[4]) : std::nullopt;

    if (!SetCurrentDirectoryW(cwd.c_str())) {
        writeUtf8(stderr, L"error: ディレクトリに移れません: " + cwd + L"\n");
        return 1;
    }

    Loop loop;
    nem::Editor ed;
    ed.runOnMain = [&loop](std::function<void()> f) { loop.post(std::move(f)); };
    {
        std::wstring dir = cwd;
        if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
        ed.currentBuffer().setDefaultDirectory(dir);
    }

    nem::assist::LLMSettings settings;
    nem::assist::Secrets secrets;
    nem::assist::Http http([&loop](std::function<void()> f) { loop.post(std::move(f)); });
    nem::assist::LLMClient llm(settings, secrets, http);

    nem::assist::AssistHost host;
    host.setTimer = [&loop](unsigned ms, std::function<void()> f) { loop.after(ms, std::move(f)); };
    nem::assist::Assistant assistant(ed, &ed.options, llm, host);
    assistant.install();

    bool finished = false;
    assistant.onAgentFinished = [&finished]() { finished = true; };

    const auto started = Clock::now();
    try {
        assistant.startAgent(task, provider, model, std::nullopt);
    } catch (const nem::NemError& e) {
        writeUtf8(stderr, L"error: " + e.message + L"\n");
        return 1;
    }

    const auto deadline = started + std::chrono::seconds(1800);
    while (!finished && Clock::now() < deadline) {
        if (!loop.runOne(deadline)) break;
    }
    if (!finished) {
        try { assistant.stopAgent(); } catch (const nem::NemError&) {}
    }

    const double seconds = std::chrono::duration<double>(Clock::now() - started).count();
    if (nem::Buffer* ai = ed.findBuffer(L"*AI*")) writeUtf8(stdout, ai->text());
    wchar_t sec[32];
    swprintf_s(sec, L"%.1f", seconds);
    writeUtf8(stdout, L"--- " + std::to_wstring(assistant.agentSteps()) + L" 往復・" + sec + L" 秒\n");
    std::wstring names;
    for (nem::Buffer* b : ed.buffers()) { if (!names.empty()) names += L", "; names += b->name(); }
    writeUtf8(stdout, L"buffers: " + names + L"\n");
    return 0;
}
