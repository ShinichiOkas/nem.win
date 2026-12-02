// M-x describe-package（external/nem.mac/docs/spec/packages.md §7.2）。名前を尋ねる（補完つき）・知らない名前の誤りは中核が持ち、
// 表示は同梱の packages.js（built-in package）の package-describe が *Help* に出す（AD-5: 宣言と表示は JS・読み込みの記録は本体）。
#include <algorithm>

#include "nem/core/Editor.h"

namespace nem::core {

void registerPackageCommands(Editor& ed) {
  Editor* e = &ed;
  Command& c = ed.implement(L"describe-package", [e](const CallContext& call) {
    const std::wstring name = call.string(L"name");
    bool known = false;
    for (const auto& p : e->packages) known = known || p.name == name;
    if (!known) throw NemError(L"describe-package: 知らないパッケージ: " + name);
    Value args = Value::obj();
    args.set(L"args", Value::obj({{L"name", Value::string(name)}}));
    e->call(L"package-describe", args);  // 無ければ（packages.js が読まれていなければ）「未実装」の誤り
    return Value::null();
  });
  c.doc = L"パッケージの名前・版・由来・状態・理由・要求などを *Help* に出す。同名が 2 つ（built-in と user）あれば両方";
  c.params = {Param::requiredString(L"name", L"パッケージの名前（list-packages の名前の列）")};
  c.returnType = L"null";
  c.collect = ed.askString(L"name", [e] {
    std::vector<std::wstring> names;
    for (const auto& p : e->packages)
      if (std::find(names.begin(), names.end(), p.name) == names.end()) names.push_back(p.name);
    MinibufferRequest r;
    r.prompt = L"Describe package: ";
    r.history = L"package";
    r.complete = Editor::listCompleter(std::move(names));
    return r;
  });

  // *Packages* の予約のキー（Emacs の package-menu-mode-map の i・d・x・U）。パッケージ管理は v1 の範囲外（packages §9）なので、
  // 口だけ登録して「未実装: 名前」と答える（登録簿には implemented: false で載る。中身が無いコマンドは defineUnimplemented）
  ed.commands().defineUnimplemented(L"package-menu-mark-install", L"未実装（パッケージ管理は予約）: インストールの印を付ける（i）");
  ed.commands().defineUnimplemented(L"package-menu-mark-delete", L"未実装（パッケージ管理は予約）: 削除の印を付ける（d）");
  ed.commands().defineUnimplemented(L"package-menu-execute", L"未実装（パッケージ管理は予約）: 印の付いた操作を実行する（x）");
  ed.commands().defineUnimplemented(L"package-menu-mark-upgrades", L"未実装（パッケージ管理は予約）: 更新できるものに印を付ける（U）");

  // list-packages が置き場を 1 行出すための問い合わせ（読むだけ。フォルダは作らない）
  Command& d = ed.implement(L"package-user-directory", [e](const CallContext&) { return Value::string(e->userScriptsDirectory()); });
  d.doc = L"user package の置き場（user-scripts-directory を絶対パスにした物）を返す。フォルダは作らない";
  d.returnType = L"string";
  d.returns = L"user-scripts-directory を絶対パスにした文字列";
}

}  // namespace nem::core
