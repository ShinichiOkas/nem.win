// エクスプローラーとタスクバーの連携（docs/os-integration.md・W-6・W-24）:
//   「プログラムから開く」・「nem-next で開く」の右クリック・URL スキーム nemac:・ジャンプリストの「最近」。
// 書くのは HKCU\Software\Classes だけ。名前は nem-next（入れてある nem の登録は置き換えない）。
// 試作の間は利用者が選んだ時だけ働く: exe の隣に nem-next.register がある（install.ps1 -Register が置く）か NEM_SHELL_REGISTER=1。
//   NEM_NO_SHELL_REGISTER=1 と試験の形では、レジストリにも「最近使った項目」にも一切書かない。
//   NEM_SHELL_REGISTER_DUMP=<path> は、書くはずの中身をそのファイルに出すだけ（何も書かない）。
#pragma once
#include <string>
#include <vector>

namespace nem::os {

struct RegistryValue {
  std::wstring key;   // HKCU\Software\Classes の下
  std::wstring name;  // 空は (Default)
  std::wstring data;  // REG_SZ
};

std::vector<RegistryValue> registrationPlan(const std::wstring& exePath);

// 窓を作る前に呼ぶ（AppUserModelID は窓より先に決める）。上の条件に合わなければ何もしない。
void startShellIntegration(const std::wstring& exeDirectory, const std::wstring& exePath, bool testShape);

}  // namespace nem::os
