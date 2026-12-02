// NemCore: パッケージ（external/nem.mac/docs/spec/packages.md）。ヘッダの解析・要求の判定・package-load-list の判定。
// Win32 に依存しない（AD-5: 読み込みの処理・ヘッダの解析・要求の判定はコア。同じ入力から同じ出力が出る関数。tests\packages で単体に確かめる）。
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nem::core::packages {

struct Requirement {
  std::wstring name;     // nem か機能名
  std::wstring version;  // 書かれた文字列のまま（"1"・"0.1"）
};

// ファイル先頭のヘッダ（§4.1）。
struct Header {
  bool present = false;                       // ヘッダがあるか（知っている鍵が 1 つ以上、か、1 行目が「名前 --- 説明」）
  std::wstring declaredName;                  // 1 行目の名前（飾り。ファイル名と食い違えば注記）
  std::optional<std::wstring> description;    // 1 行目の説明
  std::optional<std::wstring> version;        // 正しい Version だけ（壊れていれば nullopt）
  bool versionBroken = false;
  std::wstring versionRaw;
  std::vector<Requirement> needs;
  bool requiresBroken = false;                // 壊れた Package-Requires は読まない
  std::wstring requiresRaw;
  std::vector<std::wstring> keywords;
  std::optional<std::wstring> url;
  std::optional<std::wstring> author;         // Author（無ければ Maintainer）
};

// ファイルの中身（BOM は外してある）の先頭のヘッダを読む。
Header parseHeader(std::wstring_view source);

// 本体が持つ機能の版の表（§5.4。順は表のとおり）。
const std::vector<std::pair<std::wstring, std::wstring>>& featureTable();

// 実行ファイルの版 "0.1.7" から共通仕様の版 "0.1" を取る。
std::wstring specVersionOf(std::wstring_view executableVersion);

// 要求を満たさない理由（§5.6）。全部満たせば空。複数は「／」でつなぐ。
std::wstring unmetReason(const std::vector<Requirement>& needs, const std::wstring& specVersion,
                         const std::vector<std::pair<std::wstring, std::wstring>>& features);

// package-load-list（§6.3）。読まないなら理由を入れて false。
bool loadListAllows(const std::vector<std::wstring>& list, const std::wstring& name, std::wstring& reason);

// nem.packages() の 1 行（§4.2。notes はヘッダの注記）。
struct PackageEntry {
  std::wstring name;
  std::wstring file;    // 絶対パス（/ 区切り）
  std::wstring origin;  // built-in | user
  std::optional<std::wstring> version;
  std::optional<std::wstring> description;
  std::vector<Requirement> needs;
  std::vector<std::wstring> keywords;
  std::optional<std::wstring> url;
  std::optional<std::wstring> author;
  std::wstring status;  // loaded | skipped | error | disabled
  std::wstring reason;
  std::vector<std::wstring> notes;
};

// ヘッダ・要求から表の 1 行の中身を埋める（status・reason・file・origin・name は呼び手）。
void fillFromHeader(PackageEntry& e, const Header& h);

}  // namespace nem::core::packages
