// UI（Shell・Input・OS）。HWND・DirectComposition＋DXGI flip model＋D3D11＋ID2D1DeviceContext・DirectWrite・TSF。
// 中核の内部を見ない: 受け取るのは描画の写し（nem/Snapshot.h）だけ、出すのは入力の列（nem/Input.h）だけ。中核を待たない。
#pragma once
#include <functional>
#include <optional>
#include <string>

#include "nem/Input.h"
#include "nem/Snapshot.h"

namespace nem::shell {

class Shell final : public view::SnapshotSink {
 public:
  explicit Shell(input::Inbox& inbox);
  ~Shell() override;
  // 窓を作る（描画の装置は裏のスレッドで並べて作る・architecture-win.md「起動の最初の描画」）。
  Status start();
  void publish(view::SnapshotPtr snapshot) override;  // どのスレッドからでも。最新の 1 つを置いて窓を起こすだけ
  int runMessageLoop();                               // 普段の GetMessage の輪（内側の輪は回さない）

  // OS の葉（app が core::Platform へ差し込む。どのスレッドからでも呼べる。start の後に呼ぶ）。
  // 改行は中で LF、クリップボードでは CRLF。NEM_NO_CLIPBOARD=1 なら OS に触れず、プロセスの中だけで持つ。
  std::optional<std::wstring> readClipboard();
  void writeClipboard(const std::wstring& text);
  void beep();
  // 通知・共有・外へのドラッグ（役 R。どのスレッドからでも。UI のスレッドで行う）。試験の形では何も出さない。
  // NEM_OS_DUMP=<file> があれば、出すはずの中身をそのファイルに足すだけで OS には何も出さない。
  void notify(const std::wstring& title, const std::wstring& body);
  void shareText(FrameId frame, const std::wstring& title, const std::wstring& text);
  void dragText(FrameId frame, const std::wstring& text);
  // 入力法（OS の入力ソース。toggle-input-method・set-input-method）。toggle は UI のスレッドで行う。list・select はどのスレッドからでも
  void toggleInputMethod();
  std::vector<std::wstring> inputMethods();
  bool selectInputMethod(const std::wstring& name);
  bool testMode() const;  // 試験の形（Shell.cpp の頭の環境変数）。前面・キー入力・音・クリップボードに触れない

  // 起動の口（役 K が追加・ShellLaunch.h）: setLaunchName は start の前、setLaunchHandler は中核を起こした後に呼ぶ。
  // handler は 2 つ目の起動が渡した中身を UI のスレッドで受ける。
  void setLaunchName(std::wstring name);
  void setLaunchHandler(std::function<void(const std::string&)> handler);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nem::shell
