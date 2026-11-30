// NemWin: 速度の計測の道具（scripts/perf.ps1）との口（docs/performance.md）。NEM_PERF_LOG があるときだけ呼ばれる。
#pragma once

#include <windows.h>

namespace nem {
class ScriptHost;
}

namespace nem::win {

class Renderer;

// 登録メッセージ "nem.perf" の wParam。
enum class PerfCommand : WPARAM {
    Sync = 1,    // 戻り: 閉じた打鍵の累計。受けた打鍵が処理済みで描くものが無ければ、描かずに閉じる
    Flush = 2,   // 貯めた記録を NEM_PERF_LOG に書く
    JsBench = 3, // JS の往復を測る（lParam は回数）
    Environment = 4, // DPI・格子・画面を記録する
};

LRESULT perfMessage(HWND hwnd, WPARAM wParam, LPARAM lParam, nem::ScriptHost* script, const Renderer& renderer);
// 描画の後に呼ぶ: 最初の描画と、起動を終えた後の最初の描画に印を付ける（無効なら何もしない）。
void perfAfterPaint(bool startupDone);
// 主窓が受けたメッセージを数える（待機中に何が回っているかを見る）。
void perfCountMessage(UINT message);

} // namespace nem::win
