// Editor の中だけの状態（中核の部品だけが include する）。
#pragma once
#include <deque>
#include <set>

#include "nem/core/Editor.h"

namespace nem::core {

struct Frame::Split {
  bool leaf = true;
  WindowId window;
  bool below = true;   // 真: 上下、偽: 左右
  std::shared_ptr<Split> a, b;
};

struct Editor::Impl {
  std::map<std::uint32_t, std::unique_ptr<Buffer>> buffers;
  std::vector<std::uint32_t> mru;  // 最近使った順
  std::uint32_t nextBuffer = 1;
  // *Messages*（message の履歴。Emacs の message-log-max = 1000 行）
  std::uint32_t messagesBuffer = 0;
  std::wstring lastLogged;
  int lastLoggedCount = 0;
  bool logging = false;
  std::vector<std::unique_ptr<Frame>> frames;
  std::uint32_t nextFrame = 1, nextWindow = 1;
  std::size_t currentFrame = 0;
  std::vector<std::uint32_t> workingStack;

  // ミニバッファ
  std::uint32_t minibufferId = 0;
  std::optional<MinibufferRequest> mb;
  bool mbAway = false;       // 開いたまま、C-x o でほかの窓を選んでいる（concepts.md §7: ミニバッファの窓も輪に入る）
  WindowId mbOrigin{};       // 開く前に選んでいた窓。閉じる時に戻る（§9.1）
  std::wstring mbNotice;
  int mbHistoryIndex = -1;
  std::wstring mbHistorySaved;
  std::vector<std::function<void()>> deferred;  // コマンドが戻った後に走らせる（ミニバッファの done）
  std::map<std::wstring, std::vector<std::wstring>> history;
  WindowId completionWindow{};                  // *Completions* のために分けた窓
  WindowId completionBorrowed{};                // *Completions* を出すために借りた窓と、元のバッファ
  std::uint32_t completionBorrowedFrom = 0;

  std::vector<std::shared_ptr<KeyValueReader>> valueReaders;  // 1 打を値として読む入力待ち（read-char・read-key-sequence）
  std::vector<std::shared_ptr<KeyState>> keyStates;  // キー状態のスタック（最上位が有効。ad1-commands §5.1）
  std::wstring lastEvent;                            // いまのコマンドを呼んだキー（キーから呼ばれたときだけ）
  std::size_t lastSeqLen = 0;                        // いまのコマンドを呼んだキー列の長さ（キーのキーマップ引きから呼ばれたときだけ。lastCommandKeyCount）

  // マウスの押し始めの覚え（事象の翻訳の持ち物。ad1-commands §8.1: start・click-count は事象の側が持ち、コマンドの引数に解決する）
  struct MouseTrack {
    std::optional<Pos> start;        // 押した位置
    WindowId window{};               // 押した窓
    int clicks = 0;                  // 押した回数（1・2・3）
    bool dragged = false;            // 押してから動いたか
    bool haveDouble = false;         // 直前に 2 回押しがあった（3 回目の判定）
    std::chrono::steady_clock::time_point lastDouble{};
    WindowId lastDoubleWindow{};
    Pos lastDoublePos = -1;
  } mouse;

  // 打鍵
  KeyDispatcher dispatcher;
  std::vector<std::wstring> pendingEchoKeys;
  bool prefixActive = false;
  bool prefixHasDigits = false;
  bool prefixNegative = false;
  long long prefixValue = 4;
  std::wstring prefixEcho;

  // コマンド
  Version versionBeforeBody = 0;
  bool mouseRelease = false;  // handleEvent が処理している事象はボタンを離した事象
  // 「外で書き換わった」の問いに y と答えたバッファと、そのときのディスクの最終更新時刻。同じ外の書き換えには再び問わない
  // （query-replace のように、問いの後に続く別のキーで書き換わる道も通す）。ファイルがまた書き換わって時刻が変われば、また問う
  std::uint32_t supersessionApproved = 0;
  unsigned long long supersessionApprovedTime = 0;
  // すべての書き換えの入口（Buffer の insert・erase・replace・setTextKeepingUndo）の前に呼ぶ（Emacs の prepare_to_modify_buffer。S-37）
  std::function<void(Buffer&)> prepareToModify;
  int amalgamated = 0;  // いまの取り消しの束にまとめた連続入力のコマンドの数（上限 kAmalgamatingUndoLimit）
  std::uint32_t bufferBeforeBody = 0;
  int runDepth = 0;

  // キルリング
  std::deque<std::wstring> killRing;
  std::size_t killIndex = 0;
  std::wstring lastClipboard;

  // タイマー
  struct Timer { std::chrono::steady_clock::time_point at; std::function<void()> fn; };
  std::map<std::uint64_t, Timer> timers;
  std::uint64_t nextTimerId = 1;

  // 描画の行の使い回し（窓 → 行の番号 → 前の行）
  std::map<std::uint32_t, std::map<std::pair<LineNo, int>, view::LinePtr>> lineCache;  // 窓 →（行, 何番目の見える行）
  Version snapshotVersion = 0;
};

}  // namespace nem::core
