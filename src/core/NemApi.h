#pragma once
#include <memory>

#include "nem/core/Editor.h"
#include "nem/core/SyntaxHighlighter.h"

namespace nem::core {

class NemApi : public js::NemApi {
 public:
  // eval-expression・load-file を登録簿に入れる
  virtual void registerJsCommands() = 0;
};
std::unique_ptr<NemApi> makeNemApi(Editor& ed, SyntaxHighlighter* syntax);

}  // namespace nem::core
