// 編集コマンドの残り（役 I）の登録の入口。中身は同じフォルダの部品。
#include "EditCommon.h"

namespace nem::core {

void registerEditFeatures(Editor& ed) {
  registerRegisterCommands(ed);
  registerFillCommands(ed);
  registerDabbrevCommands(ed);
  registerMacroCommands(ed);
  registerCommentCommands(ed);
  registerGotoCommands(ed);  // goto-line・goto-char は基本のコマンドの本体を置き換える（対話で尋ねる）
}

}  // namespace nem::core
