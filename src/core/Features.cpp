// 機能の登録の一覧。機能を載せ替える役は register<機能>(Editor&) を書いてここに 1 行足す。
#include "nem/core/Editor.h"

namespace nem::core {

void registerBasicCommands(Editor& ed);
void registerHelpBasics(Editor& ed);
void registerSearchCommands(Editor& ed);
void registerQueryReplaceCommands(Editor& ed);  // query-replace とキー状態（QueryReplace.cpp）
void registerCoreCommands(Editor& ed);
void registerKeyStateCommands(Editor& ed);  // 前置引数・y-or-n-p（KeyStateCommands.cpp）
void registerDired(Editor& ed);
void registerCompile(Editor& ed);  // compile・next-error・grep（features/compile・grep）
void registerHelpFeature(Editor& ed);
void registerEditFeatures(Editor& ed);
void registerTerminal(Editor& ed);
void registerCustomizeFeature(Editor& ed);
void registerHistoryPersistence(Editor& ed);
void registerRemoteServer(Editor& ed);
void registerAiCommands(Editor& ed);
void registerGenerate(Editor& ed);  // nem.generate（features/ai/GenerateCommands.cpp）
void registerPreview(Editor& ed);
void registerOccur(Editor& ed);  // occur・hi-lock（features/occur）

void registerExternalTools(Editor& ed);
void registerDisplayCommands(Editor& ed);
void registerVersion(Editor& ed);  // M-x version（W-34）
void registerPackageCommands(Editor& ed);  // M-x describe-package（docs/spec/packages.md）
void registerEventCommands(Editor& ed);  // 窓・OS の事象が呼ぶコマンド（share-region・drag-region・mouse-*・mwheel-scroll。ad1-commands §8.1）

void registerAllFeatures(Editor& ed) {
  registerBasicCommands(ed);
  registerHelpBasics(ed);
  registerSearchCommands(ed);
  registerQueryReplaceCommands(ed);
  registerCoreCommands(ed);
  registerKeyStateCommands(ed);
  registerDired(ed);
  registerCompile(ed);
  registerHelpFeature(ed);
  registerEditFeatures(ed);
  registerTerminal(ed);
  registerCustomizeFeature(ed);
  registerHistoryPersistence(ed);
  registerRemoteServer(ed);
  registerAiCommands(ed);
  registerGenerate(ed);
  registerPreview(ed);
  registerOccur(ed);
  registerDisplayCommands(ed);  // W-32
  registerVersion(ed);
  registerPackageCommands(ed);
  registerEventCommands(ed);
  registerExternalTools(ed);  // customize のコマンドを差し替えるので customize より後
}

}  // namespace nem::core
