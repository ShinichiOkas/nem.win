// 起動の順（js-api §5）: コアの設定項目とモード（Registry.cpp）→ custom.json → 同梱の JS → init.js → コマンドラインのファイル。
#include "nem/core/Editor.h"
#include "nem/core/Persist.h"
#include "nem/StartupTrace.h"

#include <algorithm>

namespace nem::core {

void Editor::startup() {
  std::vector<std::wstring> problems;
  // 覚えている物（history.json ほか）→ 利用者の設定
  for (const auto& load : onStartupLoad) {
    try {
      load(problems);
    } catch (const NemError& e) {
      problems.push_back(e.message);
    }
  }
  if (config.loadUserFiles) try {
    options_.customFilePath = stateFilePath(StateFile::CustomJson);
    for (const auto& m : options_.loadCustomJsonFile()) problems.push_back(m);
  } catch (const NemError& e) {
    problems.push_back(e.message);
  }
  startupTrace("core.state");
  // 同梱の JS → init.js（利用者の ~/.nem/init.js は読むだけ）
  if (js && config.loadStartup) {
    std::wstring init;
    try {
      if (config.loadUserFiles) init = stateFilePath(StateFile::InitJs);
    } catch (const NemError&) {
    }
    const std::vector<std::wstring> errors = js->loadStartup(config.resourceDirectory + L"\\modes", init);
    if (!errors.empty()) {
      std::wstring m = L"JS の読み込みで誤り: ";
      for (std::size_t i = 0; i < errors.size(); ++i) m += (i ? L" / " : L"") + errors[i];
      problems.push_back(m);
    }
  }
  startupTrace("core.js");
  // 起動の知らせは 1 つにまとめて出す（files-state §1.3）
  for (const auto& m : options_.startupMessages())
    if (std::find(problems.begin(), problems.end(), m) == problems.end()) problems.push_back(m);
  if (!problems.empty()) {
    std::wstring all;
    for (std::size_t i = 0; i < problems.size(); ++i) all += (i ? L"／" : L"") + problems[i];
    message(all);
  }
  for (const auto& f : config.openFiles) {
    try {
      findFile(f);
    } catch (const NemError& e) {
      message(e.message);
    }
  }
}

}  // namespace nem::core
