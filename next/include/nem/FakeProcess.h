// 確かめの差し込み口: 子プロセスを起こさずに、compile・grep・shell-command の出力の扱いを確かめる。
// 使うのは窓なしの自動の打鍵（nem-next --drive）で、台本に fake の行があるときだけ。
// 入れている間は、ProcessRunner の spawn と端末の ConPTY は CreateProcess の前に誤りを返す（本物は 1 つも起きない）。
// 中核のスレッドを起こす前に 1 回だけ入れる。
#pragma once
#include <functional>
#include <string>

namespace nem::fakeproc {

struct Run {
  std::string output;     // 子が出すバイト列（読み方の判定と CR LF の扱いは本物と同じ関数を通す）
  int status = 0;
  bool timedOut = false;  // 同期の実行が時間切れになった扱い
  bool hold = false;      // 非同期の実行が、止める（kill）まで終わらない扱い
  std::wstring error;     // 空でなければ起こせなかった扱い
};

using Handler = std::function<Run(const std::wstring& command, const std::wstring& directory, const std::string& stdinUtf8)>;

inline Handler& handler() {
  static Handler h;
  return h;
}
inline bool active() { return static_cast<bool>(handler()); }

// 偽の端末: 偽の間は M-x terminal・shell が ConPTY を起こさず、子へ書くはずのバイト列をここへ渡す（keys §6 の確かめ）
// 偽の端末の子の出力を入れる口（最後に開いた偽の端末へ。--drive の ptyout の行）
inline std::function<void(const std::string&)>& ptyFeed() {
  static std::function<void(const std::string&)> h;
  return h;
}

// 偽の端末の子を終わらせる口（最後に開いた偽の端末へ。--drive の ptyexit の行）
inline std::function<void(unsigned)>& ptyExit() {
  static std::function<void(unsigned)> h;
  return h;
}

inline std::function<void(const std::string&)>& ptyWrite() {
  static std::function<void(const std::string&)> h;
  return h;
}

// 偽の端末を開いた直後に流す出力（画面の外の窓で端末の描画を撮る確かめ。nem-next の試験の形の NEM_TEST_FAKE_PTY）
inline std::string& ptyOutput() {
  static std::string s;
  return s;
}

}  // namespace nem::fakeproc
