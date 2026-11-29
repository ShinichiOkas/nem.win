// NemCore: TerminalSession（端末のバッファ 1 本 = エミュレータ + ConPTY の子 + 画面の写し）の界面。
//
// TerminalSession は中核の Buffer 完成後。
// ここには Buffer・Command・窓・描画に依存しない界面だけを置く。中身（.cpp）と端末コマンド群
//（terminal・terminal-send-key・terminal-send-string・terminal-paste・terminal-interrupt・
//  terminal-copy-mode・terminal-char-mode・terminal-screen）は Buffer の編集・属性・モードが揃ってから作る。
// 画面の行とスタイルはコールバックで渡す（受け手が Buffer へ写す。terminal.md §4）。
#pragma once

#include "NemCore/ConPtyProcess.h"
#include "NemCore/TerminalEmulator.h"
#include "NemCore/TerminalKeys.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nem {

// 画面の 1 行の写し（文字列と、桁ごとのスタイル番号）。
struct TerminalLine {
    std::wstring text;              // rowText の結果（全角の続きは入れない）
    std::vector<uint32_t> styles;   // text の UTF-16 単位ごとのスタイル番号（TerminalEmulator::style で引く）
};

struct TerminalScreenSnapshot {
    std::vector<TerminalLine> lines; // rows 本
    int cursorRow = 0;
    int cursorCol = 0;
    bool cursorVisible = true;
    bool altScreen = false;
    uint64_t scrollbackDropped = 0;  // 履歴の差分を取るため（TerminalEmulator::scrollbackDropped）
    size_t scrollbackCount = 0;
};

// 受け手（Buffer への写し・窓の再描画・題名の反映）が実装する。どれも UI のスレッドで呼ばれる前提にする
//（子の出力は読み取りスレッドから届くので、TerminalSession の中身が UI のスレッドへ回送する）。
struct TerminalSessionCallbacks {
    // 画面が変わった。履歴に新しく積まれた行（古い順）と、今の画面。
    std::function<void(const std::vector<TerminalLine>& newScrollback, const TerminalScreenSnapshot& screen)> onScreen;
    // OSC 0/2 の題名、OSC 7 の作業ディレクトリ URI。
    std::function<void(const std::wstring& title)> onTitle;
    std::function<void(const std::string& uri)> onWorkingDirectory;
    // 子が終わった（終了コード）。終わった後は送信系は黙って何もしない（§7.4）。
    std::function<void(uint32_t exitCode)> onExit;
};

class TerminalSession {
public:
    enum class InputMode { Char, Copy }; // §6: char モード（キーを端末へ）／copy モード（普通のバッファ）

    virtual ~TerminalSession() = default;

    // 子を起こす（空の command は既定のシェル）。失敗なら false（error に文言）。
    virtual bool start(const ConPtyOptions& opts, TerminalSessionCallbacks callbacks, std::wstring* error) = 0;

    // 送信系（§7.4）。子が終わった後は黙って何もしない。
    // sendKey は送れないキーなら false（呼ぶ側が「端末へ送れないキー: <key>」を出す）。
    virtual bool sendKey(std::wstring_view key) = 0;
    virtual void sendString(std::wstring_view text) = 0;
    virtual void paste(std::wstring_view text) = 0; // §7.5（CR 化・bracketed paste の囲み）
    virtual void interrupt() = 0;
    // マウス（§8.2）。アプリが求めていれば送って true。
    virtual bool sendMouse(const TermMouseEvent& ev) = 0;

    virtual void resize(int cols, int rows) = 0;
    virtual void setInputMode(InputMode mode) = 0;
    virtual InputMode inputMode() const = 0;

    // 画面の今の写し（terminal-screen・§9 の元）。
    virtual TerminalScreenSnapshot snapshot() const = 0;
    virtual const TerminalEmulator& emulator() const = 0;
    virtual bool running() const = 0;

    // 作る（中身は Buffer 完成後。今は宣言だけ）。
    static std::unique_ptr<TerminalSession> create(int cols, int rows);
};

} // namespace nem
