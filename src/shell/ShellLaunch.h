// 起動の口（files-state.md §4.2・W-23）: 2 つ目の起動は、起動中の nem へ要求を渡して終わる。
// 起動中の nem は名前付きミューテックスで見つけ、要求は UI のスレッドの起こし用の窓へ WM_COPYDATA で渡す。
// 名前は nem。作り直し前の nem（ミューテックス Local\nem.win.instance・窓クラス NemWinMain）とは別の口で、互いに渡さない。
// NEM_HOME を分けた起動は、別の口になる。
#pragma once
#include <string>

namespace nem::shell {

inline constexpr unsigned long long kLaunchMagic = 0x6E787431;  // 'nxt1'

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

// 起動中の nem へ渡す（相手の起動の途中なら timeoutMs まで待つ）。受け取られたら true。
bool forwardToInstance(const std::wstring& name, const std::string& payload, unsigned timeoutMs = 10000);

}  // namespace nem::shell
