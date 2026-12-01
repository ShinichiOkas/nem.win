// エクスプローラーとタスクバーの連携（docs/os-integration.md・W-6・W-24）:
//   「プログラムから開く」・「nem で開く」の右クリック・URL スキーム nemac:・ジャンプリストの「最近」。
// 書くのは HKCU\Software\Classes だけ。名前は作り直し前の nem.win と同じ（ProgID nem.win.file・AppUserModelID nem.win・Applications\nem.exe）。
// 起動するたびに自分で登録する（W-24。2 つ目の起動は渡して終わるので登録しない。同じ値なら書かない。作り直し前の nem.win と同じ）。
// 最後に起こした nem.exe を指す。nemac: は、nem.exe でない exe が持っていれば取らない。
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

// 登録を消す手（HKCU\Software\Classes の下）。nem の名前の物だけ。
struct RemovalStep {
  enum class Kind {
    Tree,                 // キーを下ごと消す（nem の名前のキーだけ）
    Value,                // 値 1 つだけを消す（.txt などのキーは残す）
    TreeIfCommandIsOurs,  // shell\open\command が nem.exe を指す時だけ下ごと消す（nemac:）
  };
  Kind kind = Kind::Tree;
  std::wstring key;
  std::wstring name;
};
std::vector<RemovalStep> removalPlan();
// `nem --unregister-shell`。NEM_SHELL_REGISTER_DUMP=<file> は消すはずの中身を書き出すだけ（何も消さない）。
// NEM_NO_SHELL_REGISTER=1 なら何もしない。戻り値: 0 済（書き出しを含む）・2 何もしなかった・1 失敗がある
int unregisterShell();

// 窓を作る前に呼ぶ（AppUserModelID は窓より先に決める）。NEM_NO_SHELL_REGISTER と試験の形では何もしない。
void startShellIntegration(const std::wstring& exePath, bool testShape);

}  // namespace nem::os
