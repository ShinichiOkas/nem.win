// 起動の順（js-api §5）: コアの設定項目とモード（Registry.cpp）→ custom.json → 同梱の JS → init.js → コマンドラインのファイル。
#include "nem/core/Editor.h"
#include "nem/core/Persist.h"

namespace nem::core {

void Editor::startup() {
  std::vector<std::wstring> problems;
  // 利用者の設定
  try {
    options_.customFilePath = stateFilePath(StateFile::CustomJson);
    for (const auto& m : options_.loadCustomJsonFile()) problems.push_back(m);
  } catch (const NemError& e) {
    problems.push_back(e.message);
  }
  if (!problems.empty()) message(problems.front());
  for (const auto& f : config.openFiles) {
    try {
      findFile(f);
    } catch (const NemError& e) {
      message(e.message);
    }
  }
}

}  // namespace nem::core
