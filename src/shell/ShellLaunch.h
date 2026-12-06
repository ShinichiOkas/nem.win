// 起動の口（files-state.md §4.2・cli.md §7・W-23）: 2 つ目の起動は、起動中の nem へ要求の列を渡して終わる。
// 起動中の nem は名前付きミューテックスで見つけ、要求は **打った本人（この利用者のアカウント）だけが開ける名前付きパイプ**で渡す
// （cli.md §7 の 4: nemac:// の URL に載せない・本人だけが送れる口・外の口の remote-allow-write に関係なく実行する）。
// パイプの DACL は本人の SID だけ・遠隔のクライアントは拒む。繋ぐ側は、サーバーのプロセスが同じ利用者か確かめる。
// 名前は nem。作り直し前の nem（ミューテックス Local\nem.win.instance・窓クラス NemWinMain）とは別の口で、互いに渡さない。
// NEM_HOME を分けた起動は、別の口になる。
#pragma once
#include <functional>
#include <memory>
#include <string>

namespace nem::shell {

// この起動の口の名前（起こし用の窓の題にもする）
std::wstring instanceName();

class InstanceClaim {
 public:
  explicit InstanceClaim(const std::wstring& name);
  ~InstanceClaim();
  InstanceClaim(const InstanceClaim&) = delete;
  InstanceClaim& operator=(const InstanceClaim&) = delete;
  bool first() const { return first_; }

 private:
  void* handle_ = nullptr;
  bool first_ = true;
};

// 起動中の nem が開く受け口（自分のスレッドで 1 件ずつ受ける）。deliver は受けた要求の列（UTF-8・1 行 1 JSON）を渡され、
// 受け取れたら true・まだ受けられない（起動の途中）なら false を返す。deliver は任意のスレッドから呼ばれる。
class LaunchServer {
 public:
  using Deliver = std::function<bool(const std::string& payload)>;
  LaunchServer(const std::wstring& name, Deliver deliver);
  ~LaunchServer();
  LaunchServer(const LaunchServer&) = delete;
  LaunchServer& operator=(const LaunchServer&) = delete;
  bool ok() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// 起動中の nem へ渡す（相手の起動の途中なら timeoutMs まで待つ）。受け取られたら true。
bool forwardToInstance(const std::wstring& name, const std::string& payload, unsigned timeoutMs = 10000);

}  // namespace nem::shell
