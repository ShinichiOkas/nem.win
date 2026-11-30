// NemCore: 速度の計測点の実装（Perf.h）。
#include "NemCore/Perf.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

namespace nem::perf {

namespace detail {
bool g_enabled = false;
} // namespace detail

namespace {

struct Accumulator {
    long long ticks = 0;
    long long calls = 0;
};

struct Frame {
    int id = 0;
    long long start = 0;
    long long child = 0; // 中の区間の時間
};

struct State {
    DWORD thread = 0;
    std::wstring path;
    long long frequency = 1;
    long long processStart = 0; // プロセスを作った時刻を QPC の目盛りに直した値
    unsigned testDelayMs = 0;
    bool noFlush = false;

    std::vector<const char*> names;
    std::vector<Accumulator> sample; // いまの記録の分（書き出すと 0 に戻る）
    std::vector<Accumulator> total;  // 起動からの累計（mark が載せる）
    std::vector<Frame> stack;
    std::map<std::string, long long> counts;

    // 打鍵: 受けた数・処理を終えた数・記録に閉じた数（どれも累計）
    long long received = 0;
    long long handled = 0;
    long long closed = 0;
    long long firstReceive = 0;
    long long lastHandled = 0;
    long long paintStart = 0;
    long long drawStart = 0;
    long long paints = 0; // いまの記録の中で終わった描画の数
    long long nestedDraw = 0; // 打鍵の処理の途中で割り込んだ描画の、描き始めから終わりまでの合計

    std::string pending; // 書き出していない行
};

State* g = nullptr; // 無効なら作らない。プロセスの終わりまで残す

long long ticksNow() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return c.QuadPart;
}

double toMs(long long ticks) { return static_cast<double>(ticks) * 1000.0 / static_cast<double>(g->frequency); }
double sinceStartMs(long long ticks) { return toMs(ticks - g->processStart); }

bool onRecordingThread() { return GetCurrentThreadId() == g->thread; }

int idOf(const char* name) {
    for (size_t i = 0; i < g->names.size(); ++i)
        if (g->names[i] == name || std::strcmp(g->names[i], name) == 0) return static_cast<int>(i);
    g->names.push_back(name);
    g->sample.emplace_back();
    g->total.emplace_back();
    return static_cast<int>(g->names.size() - 1);
}

std::string number(double v) {
    char b[48];
    std::snprintf(b, sizeof(b), "%.4f", v);
    return b;
}

std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) < 0x20) continue;
        out += c;
    }
    out += '"';
    return out;
}

// {"名前":[ミリ秒,回数],…}
std::string spansJson(const std::vector<Accumulator>& a) {
    std::string out = "{";
    bool first = true;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].calls == 0) continue;
        if (!first) out += ',';
        first = false;
        out += quoted(g->names[i]) + ":[" + number(toMs(a[i].ticks)) + "," + std::to_string(a[i].calls) + "]";
    }
    out += '}';
    return out;
}

void resetSample() {
    for (Accumulator& a : g->sample) a = Accumulator{};
    g->paints = 0;
    g->nestedDraw = 0;
}

// いまの記録を 1 行にして閉じる。keys はこの記録で閉じる打鍵の数。
void emitSample(long long keys, bool painted, bool occluded, long long end) {
    std::string line = "{\"ev\":\"sample\",\"keys\":" + std::to_string(keys) +
                       ",\"closed\":" + std::to_string(g->closed + keys) +
                       ",\"painted\":" + (painted ? "true" : "false") + ",\"occluded\":" + (occluded ? "true" : "false") +
                       ",\"paints\":" + std::to_string(g->paints);
    if (keys > 0) {
        line += ",\"recvQpc\":" + std::to_string(g->firstReceive) + ",\"endQpc\":" + std::to_string(end) +
                ",\"handleMs\":" + number(toMs(g->lastHandled - g->firstReceive)) +
                ",\"totalMs\":" + number(toMs((painted ? end : g->lastHandled) - g->firstReceive));
    }
    if (g->nestedDraw > 0) line += ",\"nestedDrawMs\":" + number(toMs(g->nestedDraw));
    if (painted) {
        line += ",\"paintMs\":" + number(toMs(end - g->paintStart));
        // 打鍵の受信から描き始めまで（コマンドの処理と描画の準備）。画面が隠れていても意味がある
        if (keys > 0 && g->drawStart >= g->firstReceive) line += ",\"toDrawMs\":" + number(toMs(g->drawStart - g->firstReceive));
    }
    line += ",\"atMs\":" + number(sinceStartMs(end)) + ",\"spans\":" + spansJson(g->sample) + "}\n";
    g->pending += line;
    g->closed += keys;
    resetSample();
}

unsigned long long fileTimeValue(const FILETIME& f) {
    return (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
}

} // namespace

namespace detail {

void enter(const char* name, bool& active) {
    if (!onRecordingThread()) return;
    Frame f;
    f.id = idOf(name);
    f.start = ticksNow();
    g->stack.push_back(f);
    active = true;
}

void leave() {
    const long long end = ticksNow();
    if (g->stack.empty()) return;
    const Frame f = g->stack.back();
    g->stack.pop_back();
    const long long whole = end - f.start;
    const size_t i = static_cast<size_t>(f.id);
    for (std::vector<Accumulator>* a : { &g->sample, &g->total }) {
        (*a)[i].ticks += whole - f.child;
        ++(*a)[i].calls;
    }
    if (!g->stack.empty()) g->stack.back().child += whole;
}

} // namespace detail

void startFromEnvironment() {
    wchar_t buf[MAX_PATH * 4] = {};
    const DWORD n = GetEnvironmentVariableW(L"NEM_PERF_LOG", buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0 || n >= std::size(buf) || g) return;
    g = new State();
    g->path.assign(buf, n);
    g->thread = GetCurrentThreadId();
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g->frequency = f.QuadPart;
    // プロセスを作った時刻（FILETIME）と、いまの時刻・QPC から、作った時刻の QPC を出す
    FILETIME created{}, exited{}, kernel{}, user{}, now{};
    const long long qpc = ticksNow();
    GetSystemTimePreciseAsFileTime(&now);
    g->processStart = qpc;
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        const double seconds = static_cast<double>(fileTimeValue(now) - fileTimeValue(created)) / 1e7;
        g->processStart = qpc - static_cast<long long>(seconds * static_cast<double>(g->frequency));
    }
    wchar_t delay[16] = {};
    if (GetEnvironmentVariableW(L"NEM_PERF_TEST_DELAY_MS", delay, static_cast<DWORD>(std::size(delay))) > 0)
        g->testDelayMs = static_cast<unsigned>(std::wcstoul(delay, nullptr, 10));
    g->noFlush = GetEnvironmentVariableW(L"NEM_PERF_NO_FLUSH", nullptr, 0) > 0;
    g->stack.reserve(64);
    g->pending.reserve(1 << 20);
    g->pending += "{\"ev\":\"start\",\"qpcFrequency\":" + std::to_string(g->frequency) +
                  ",\"processStartQpc\":" + std::to_string(g->processStart) + ",\"pid\":" + std::to_string(GetCurrentProcessId()) + "}\n";
    detail::g_enabled = true;
}

void mark(const std::string& name) {
    if (!detail::g_enabled || !onRecordingThread()) return;
    const double at = sinceStartMs(ticksNow());
    g->pending += "{\"ev\":\"mark\",\"name\":" + quoted(name) + ",\"atMs\":" + number(at) + ",\"totals\":" + spansJson(g->total) + "}\n";
}

void count(const std::string& name) {
    if (!detail::g_enabled || !onRecordingThread()) return;
    ++g->counts[name];
}

KeyScope::KeyScope(bool isKey) {
    if (!detail::g_enabled || !isKey || !onRecordingThread()) return;
    // 別の打鍵の処理の途中で配られた打鍵（JS の完了を待つ間に回すメッセージ）は数えず、回数だけ残す
    if (g->received != g->handled) {
        ++g->counts["key.nested"];
        return;
    }
    active_ = true;
    if (g->received == g->closed) { // 前の記録は閉じ終わっている。打鍵の間の区間を混ぜない
        g->firstReceive = ticksNow();
        resetSample();
    }
    ++g->received;
}

KeyScope::~KeyScope() {
    if (!active_) return;
    ++g->handled;
    g->lastHandled = ticksNow();
}

void paintBegin() {
    if (!detail::g_enabled || !onRecordingThread()) return;
    g->paintStart = ticksNow();
}

void drawBegin() {
    if (!detail::g_enabled || !onRecordingThread()) return;
    g->drawStart = ticksNow();
}

void paintEnd(bool occluded) {
    if (!detail::g_enabled || !onRecordingThread()) return;
    const long long end = ticksNow();
    ++g->paints;
    // 打鍵の処理の途中（JS の完了を待つ間など）の描画は、記録を閉じない
    if (g->received != g->handled) {
        if (g->drawStart >= g->paintStart) g->nestedDraw += end - g->drawStart;
        return;
    }
    emitSample(g->handled - g->closed, true, occluded, end);
}

long long sync(bool nothingToPaint) {
    if (!detail::g_enabled) return 0;
    if (nothingToPaint && g->received == g->handled && g->handled > g->closed)
        emitSample(g->handled - g->closed, false, false, ticksNow());
    return g->closed;
}

void record(const std::string& jsonFields) {
    if (!detail::g_enabled || !onRecordingThread()) return;
    g->pending += "{" + jsonFields + "}\n";
}

void flush() {
    if (!detail::g_enabled) return;
    if (!g->counts.empty()) {
        std::string line = "{\"ev\":\"counts\",\"atMs\":" + number(sinceStartMs(ticksNow())) + ",\"counts\":{";
        bool first = true;
        for (const auto& [name, n] : g->counts) {
            if (!first) line += ',';
            first = false;
            line += quoted(name) + ":" + std::to_string(n);
        }
        g->pending += line + "}}\n";
        g->counts.clear();
    }
    if (g->pending.empty()) return;
    HANDLE h = CreateFileW(g->path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, g->pending.data(), static_cast<DWORD>(g->pending.size()), &written, nullptr);
    CloseHandle(h);
    g->pending.clear();
}

double nowMs() { return detail::g_enabled ? sinceStartMs(ticksNow()) : 0.0; }

bool noFlush() { return detail::g_enabled && g->noFlush; }

void testDelay() {
    if (!detail::g_enabled || g->testDelayMs == 0) return;
    const Span span("perf.testDelay");
    // Sleep はタイマーの粒度（既定 15.6 ms）の分ずれるので、QPC を見て回って正確な長さだけ待つ
    const long long until = ticksNow() + static_cast<long long>(g->testDelayMs) * g->frequency / 1000;
    while (ticksNow() < until) YieldProcessor();
}

} // namespace nem::perf
