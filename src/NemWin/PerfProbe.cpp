// NemWin: 速度の計測の道具との口の実装（PerfProbe.h）。
#include "NemWin/PerfProbe.h"

#include "NemCore/Perf.h"
#include "NemScript/ScriptHost.h"
#include "NemWin/Renderer.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace nem::win {

namespace {

std::string milliseconds(double v) {
    char b[48];
    std::snprintf(b, sizeof(b), "%.4f", v);
    return b;
}

// ホスト → V8 → ホスト（ExecuteScript）を count 回。V8 → ホスト（nem.point の同期の呼び出し）は 100 回の束を 5 回。
void benchmarkScript(nem::ScriptHost& script, int count) {
    std::string samples;
    for (int i = 0; i < count; ++i) {
        const double t = perf::nowMs();
        script.eval(L"0");
        samples += (i ? "," : "") + milliseconds(perf::nowMs() - t);
    }
    perf::record("\"ev\":\"bench\",\"name\":\"js.hostToV8\",\"samplesMs\":[" + samples + "]");
    constexpr int kCalls = 100;
    samples.clear();
    for (int i = 0; i < 5; ++i) {
        const double t = perf::nowMs();
        script.eval(L"(function(){for(var i=0;i<100;i++)nem.point();return 0})()");
        samples += (i ? "," : "") + milliseconds((perf::nowMs() - t) / kCalls);
    }
    perf::record("\"ev\":\"bench\",\"name\":\"js.v8ToHost\",\"samplesMs\":[" + samples + "]");
}

void recordEnvironment(HWND hwnd, const Renderer& renderer) {
    const GridSize grid = renderer.gridSize(hwnd);
    RECT client{};
    GetClientRect(hwnd, &client);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor))
        EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode);
    perf::record("\"ev\":\"env\",\"dpi\":" + std::to_string(GetDpiForWindow(hwnd)) + ",\"cols\":" + std::to_string(grid.cols) +
                 ",\"rows\":" + std::to_string(grid.rows) + ",\"clientWidth\":" + std::to_string(client.right) +
                 ",\"clientHeight\":" + std::to_string(client.bottom) + ",\"monitorWidth\":" + std::to_string(mode.dmPelsWidth) +
                 ",\"monitorHeight\":" + std::to_string(mode.dmPelsHeight) +
                 ",\"monitorHz\":" + std::to_string(mode.dmDisplayFrequency) +
                 ",\"occluded\":" + (renderer.lastPaintOccluded() ? "true" : "false"));
}

} // namespace

LRESULT perfMessage(HWND hwnd, WPARAM wParam, LPARAM lParam, nem::ScriptHost* script, const Renderer& renderer) {
    switch (static_cast<PerfCommand>(wParam)) {
    case PerfCommand::Sync:
        return static_cast<LRESULT>(perf::sync(!GetUpdateRect(hwnd, nullptr, FALSE)));
    case PerfCommand::Flush:
        perf::flush();
        return 1;
    case PerfCommand::JsBench:
        if (!script || !script->ready()) return 0;
        benchmarkScript(*script, static_cast<int>(std::clamp<LPARAM>(lParam, 1, 10000)));
        return 1;
    case PerfCommand::Environment:
        recordEnvironment(hwnd, renderer);
        return 1;
    }
    return 0;
}

void perfAfterPaint(bool startupDone) {
    if (!perf::enabled()) return;
    static bool first = false;
    static bool afterReady = false;
    if (!first) {
        first = true;
        perf::mark("paint.first");
    }
    if (startupDone && !afterReady) {
        afterReady = true;
        perf::mark("paint.firstAfterStartup");
    }
}

void perfCountMessage(UINT message) {
    if (message == WM_TIMER) perf::count("msg.WM_TIMER");
    else if (message == WM_PAINT) perf::count("msg.WM_PAINT");
    else {
        char name[24];
        std::snprintf(name, sizeof(name), "msg.0x%04X", message);
        perf::count(name);
    }
}

} // namespace nem::win
