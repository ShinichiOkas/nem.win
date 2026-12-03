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
// 外から呼ばせない（never）と仕様が予約する名前のうち、登録されないもの（検証用の事象の合成。remote-mcp.md §5）。
// 外の口が効かせる read／never の集合は、commandDecls() の remote 区分とこの名前の 1 か所から作る（RemoteServer::readCommands・neverCommands）
const std::vector<const wchar_t*>& reservedNeverNames();

}  // namespace nem::core
