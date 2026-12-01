// 起動の順（js-api §5）: コアの設定項目とモード（Registry.cpp）→ custom.json → 同梱の JS → init.js → コマンドラインのファイル。
#include <windows.h>

#include "nem/core/Editor.h"
#include "nem/core/Persist.h"
#include "nem/StartupTrace.h"


namespace nem::core {

void Editor::startup() {
  // *scratch* の初期の本文（ポイントは末尾。変更の印なし・取り消しの記録なし）
  if (Buffer* scratch = findBuffer(L"*scratch*"); scratch && scratch->size() == 0 && !config.scratchText.empty()) {
    scratch->setContent(config.scratchText);
    scratch->setPoint(scratch->size());
  }
  std::vector<std::wstring> problems;
  // 覚えている物（history.json ほか）→ 利用者の設定
  for (const auto& load : onStartupLoad) {
    try {
      load(problems);
    } catch (const NemError& e) {
      problems.push_back(e.message);
    }
  }
  // 起動の知らせは決まった順に 1 つにまとめる（files-state §1.3）:
  //   読めなかったもの → custom.json の飛ばした値 → JS の誤り → 宣言の時点で捨てた値
  const std::wstring kUnreadable = L"読めなかったもの: ";
  std::vector<std::wstring> unreadable, others;
  auto sortProblem = [&](const std::wstring& m) {
    if (m.rfind(kUnreadable, 0) == 0) unreadable.push_back(m.substr(kUnreadable.size()));
    else others.push_back(m);
  };
  for (const auto& m : problems) sortProblem(m);
  if (config.loadUserFiles) try {
    options_.customFilePath = stateFilePath(StateFile::CustomJson);
    for (const auto& m : options_.loadCustomJsonFile()) sortProblem(m);
  } catch (const NemError& e) {
    others.push_back(e.message);
  }
  startupTrace("core.state");
  // 同梱の JS → init.js（利用者の ~/.nem/init.js は読むだけ）
  if (js && config.loadStartup) {
    std::wstring init;
    try {
      // 撮影の起動は利用者の ~/.nem を読まない（files-state §1.1）。NEM_HOME で置き場を分けた撮影は、場面を作る init.js を読む
      if (config.loadUserFiles && (!isSnapshotLaunch() || GetEnvironmentVariableW(L"NEM_HOME", nullptr, 0) > 0))
        init = stateFilePath(StateFile::InitJs);
    } catch (const NemError&) {
    }
    const std::vector<std::wstring> errors = js->loadStartup(config.resourceDirectory + L"\\modes", init);
    if (!errors.empty()) {
      std::wstring m = L"JS の読み込みで誤り: ";
      for (std::size_t i = 0; i < errors.size(); ++i) m += (i ? L" / " : L"") + errors[i];
      others.push_back(m);
    }
  }
  for (const auto& after : onStartupAfterJs) after(others);
  startupTrace("core.js");
  std::vector<std::wstring> parts;
  auto join = [](const std::vector<std::wstring>& list, const wchar_t* sep) {
    std::wstring s;
    for (std::size_t i = 0; i < list.size(); ++i) s += (i ? sep : L"") + list[i];
    return s;
  };
  if (!unreadable.empty()) parts.push_back(kUnreadable + join(unreadable, L", "));
  for (auto& m : others) parts.push_back(std::move(m));
  if (!options_.droppedValues().empty()) parts.push_back(L"型の合わない設定の値を捨てました: " + join(options_.droppedValues(), L", "));
  if (!parts.empty()) message(join(parts, L"／"));
  for (const auto& f : config.openFiles) {
    try {
      findFile(f);
    } catch (const NemError& e) {
      message(e.message);
    }
  }
}

}  // namespace nem::core
