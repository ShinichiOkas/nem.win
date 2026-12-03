// TSF（日本語入力）。スレッドの打鍵の供給を止め（DisableSystemKeystrokeFeed）、打鍵は Shell が ITfKeystrokeMgr で渡す。
// 文書は未確定の文字だけ（確定した字は onCommit で出て、文書からは消える）。テキストストアは proto/ime.cpp から。
#pragma once
#include <windows.h>

#include <functional>
#include <memory>
#include <string>

namespace nem::shell {

class Ime {
 public:
  struct Callbacks {
    std::function<void(const std::wstring&)> commit;                 // 確定した文字列
    // 未確定（空は終わり）。caret と変換中の文節 [targetStart, targetEnd)（無ければ同じ値）は UTF-16 の位置
    std::function<void(const std::wstring&, int caret, int targetStart, int targetEnd)> composition;
    std::function<RECT()> caretRect;                                 // 候補窓を出す所（画面の座標）
    std::function<HWND()> window;                                    // いま打っている窓
  };
  Ime();
  ~Ime();
  bool start(Callbacks cb);  // 失敗しても打鍵は素の文字として通る
  void stop();
  void attach(HWND hwnd);    // この窓の打鍵を同じ文書へ
  void focus();              // 窓がフォーカスを得た
  bool composing() const;
  bool feedDisabled() const;  // システムの打鍵の供給を止められたか（止められないと IME が前置きの後の字を先に取る）
  // 打鍵 1 つを IME へ。食べたら true（TestKeyDown → KeyDown）
  bool keyDown(WPARAM vk, LPARAM lp);
  bool keyUp(WPARAM vk, LPARAM lp);
  void commitComposition();  // 未確定を確定して終える（マウスで場所が移る時など）
  void layoutChanged();      // 候補窓の位置が変わった
  // keys §7.2: 英字だけの問いの間は IME を閉じ、終われば元に戻す。
  void setAsciiOnly(bool asciiOnly);
  // toggle-input-method（C-\）: IME の開閉（TSF の GUID_COMPARTMENT_KEYBOARD_OPENCLOSE）を切り替える。UI のスレッドで呼ぶ。切り替えた後の開閉（開いていれば真）
  bool toggleOpen();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nem::shell
