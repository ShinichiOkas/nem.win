// NemWin: マウスのメッセージ（WM_MOUSEWHEEL・ボタンの上げ下げ）を、指している窓・位置にして中核の操作を呼ぶ。
//   点から場所への計算は ViewModel（描画と同じ格子）、する事は中核（Editor の mousePress・mouseWheel など）。
//   位置はメッセージの座標だけから求める（GetCursorPos は使わない）。
//   ドラッグ・ダブルクリックの語の選択は未対応（docs/survival-todo.md）。
#pragma once

#include "NemCore/Editor.h"
#include "NemWin/Renderer.h"
#include "NemWin/ViewModel.h"

#include <windows.h>

#include <string>

namespace nem::win {

class MouseInput {
public:
    // マウスのメッセージなら扱って true（呼ぶ側は IME の状態を合わせて描き直す）。それ以外は false。
    //   composition は IME の未確定文字列（ミニバッファの 1 行の形が替わるため）。
    //   frame はメッセージの届いた OS の窓のフレーム（ホイールは選んでいないフレームにも届く）。
    bool handle(nem::Editor& editor, nem::Frame& frame, const Renderer& renderer, HWND hwnd, UINT message, WPARAM wParam,
                LPARAM lParam, const std::wstring& composition);

private:
    void wheel(nem::Editor& editor, const Renderer& renderer, HWND hwnd, WPARAM wParam, LPARAM lParam);
    void press(nem::Editor& editor, const Renderer& renderer, HWND hwnd, int button, WPARAM wParam, LPARAM lParam,
               const std::wstring& composition);
    void release(nem::Editor& editor, const Renderer& renderer, HWND hwnd, int button, WPARAM wParam, LPARAM lParam);

    WheelAccumulator wheel_;
    nem::Frame* frame_ = nullptr; // handle の間だけ
    // 端末のアプリへ押下を送った窓（中核の窓の id。0 なら無し）とボタン。離したら送る。
    int forwardedWindow_ = 0;
    int forwardedButton_ = 0;
};

} // namespace nem::win
