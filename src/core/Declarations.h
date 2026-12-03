// コマンドと設定項目の宣言の表（実装は Declarations.cpp）
#pragma once
#include <vector>

namespace nem::core {

struct ParamDecl {
  const wchar_t* name;
  const wchar_t* type;
  const wchar_t* doc;
  bool required;
  const wchar_t* defaultJson;  // required でないときの既定値（JSON）
};

struct CommandDecl {
  const wchar_t* name;
  const wchar_t* doc;
  const wchar_t* returnType;
  const wchar_t* returns;
  bool recordable;
  bool interactive;
  const wchar_t* remote;  // read・write・never
  std::vector<ParamDecl> params;
};

struct OptionRow {
  const wchar_t* name;
  const wchar_t* type;
  const wchar_t* defaultJson;
  const wchar_t* doc;
  const wchar_t* scope;  // global・buffer
  const wchar_t* group;
};

const std::vector<CommandDecl>& commandDecls();
const std::vector<OptionRow>& optionDecls();

}  // namespace nem::core
