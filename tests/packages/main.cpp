// パッケージのヘッダの解析・要求の判定・package-load-list の単体の確かめ（docs/spec/packages.md §3〜§5.3・§12 の 3・4・7）。
// Win32 も窓も JS も使わない。build.ps1 -Target nem-package-test で作り、そのまま走らせる（失敗があれば終了コード 1）。
#include <cstdio>
#include <string>
#include <vector>

#include "nem/core/Packages.h"

using namespace nem::core::packages;

namespace {

int failures = 0, checks = 0;

std::string u8(const std::wstring& w) {
  std::string out;
  for (wchar_t c : w) {
    if (c < 0x80) out += static_cast<char>(c);
    else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
    else { out += static_cast<char>(0xE0 | (c >> 12)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
  }
  return out;
}

void eq(const char* what, const std::wstring& got, const std::wstring& want) {
  ++checks;
  if (got != want) {
    ++failures;
    std::printf("FAIL %s\n  got : %s\n  want: %s\n", what, u8(got).c_str(), u8(want).c_str());
  }
}
void eqb(const char* what, bool got, bool want) { eq(what, got ? L"true" : L"false", want ? L"true" : L"false"); }

std::wstring reqs(const Header& h) {
  std::wstring s;
  for (const auto& r : h.needs) s += (s.empty() ? L"" : L",") + r.name + L" " + r.version;
  return s;
}
std::wstring join(const std::vector<std::wstring>& v) {
  std::wstring s;
  for (const auto& x : v) s += (s.empty() ? L"" : L"|") + x;
  return s;
}

}  // namespace

int main() {
  // ---- 正しいヘッダ（§4.1 の例）
  {
    const Header h = parseHeader(
        L"// doctor --- LLM とチャットする\n// Author: Claude Code\n// Version: 1.0\n// Package-Requires: nem 0.1, generate 1\n"
        L"// Keywords: ai, chat\n// URL: https://example.invalid/doctor\n//\n// Commentary: 自由な文\n(function () {})();\n");
    eqb("present", h.present, true);
    eq("declaredName", h.declaredName, L"doctor");
    eq("description", h.description.value_or(L"-"), L"LLM とチャットする");
    eq("version", h.version.value_or(L"-"), L"1.0");
    eq("needs", reqs(h), L"nem 0.1,generate 1");
    eq("keywords", join(h.keywords), L"ai|chat");
    eq("url", h.url.value_or(L"-"), L"https://example.invalid/doctor");
    eq("author", h.author.value_or(L"-"), L"Claude Code");
    eqb("requiresBroken", h.requiresBroken, false);
  }
  // ---- 鍵の大小・続きの行・知らない鍵・CRLF・BOM 後
  {
    const Header h = parseHeader(L"// foo --- 説明\r\n// version: 2.1.3\r\n// KEYWORDS: a,\r\n//    b, c\r\n// Unknown: x\r\n//    cont of unknown\r\n// Package-Requires: nem 0.1,\r\n//    generate 1.2\r\nvar x;\r\n");
    eq("v", h.version.value_or(L"-"), L"2.1.3");
    eq("kw cont", join(h.keywords), L"a|b|c");
    eq("req cont", reqs(h), L"nem 0.1,generate 1.2");
  }
  // ---- ヘッダ無し・1 行目だけ・知らない鍵だけ
  {
    eqb("none", parseHeader(L"(function(){})();\n").present, false);
    eqb("blank first", parseHeader(L"\n// Version: 1\n").present, false);
    eqb("plain comment", parseHeader(L"// ただのコメント\n// もう 1 行\nvar a;\n").present, false);
    const Header one = parseHeader(L"// bar --- だけ\nvar a;\n");
    eqb("first only present", one.present, true);
    eq("first only desc", one.description.value_or(L"-"), L"だけ");
    eqb("first only version", one.version.has_value(), false);
    const Header unknown = parseHeader(L"// Foo: bar\n// Baz: 1\n");
    eqb("unknown keys only", unknown.present, false);
    eqb("no space after //", parseHeader(L"//Version: 1\n").present, false);
    eqb("two spaces", parseHeader(L"//  Version: 1\n").present, false);
    // ヘッダの範囲は先頭の連続する // の行だけ（空行で終わる）
    eqb("after blank line ignored", parseHeader(L"// a --- b\n\n// Version: 9\n").version.has_value(), false);
    eqb("later line ignored", parseHeader(L"// a --- b\nvar x;\n// Version: 9\n").version.has_value(), false);
  }
  // ---- 壊れた Version は null で読む・壊れた Package-Requires
  {
    const Header v = parseHeader(L"// a --- b\n// Version: 1.x\n// Package-Requires: nem 0.1\n");
    eqb("broken version null", v.version.has_value(), false);
    eqb("broken version flag", v.versionBroken, true);
    eq("broken version keeps needs", reqs(v), L"nem 0.1");
    for (const wchar_t* bad : {L"nem", L"nem 0.1 extra", L"nem x", L"nem 0.1,, generate 1", L"(emacs \"27.1\")", L"nem 0.1,"}) {
      const Header h = parseHeader(std::wstring(L"// a --- b\n// Package-Requires: ") + bad + L"\n");
      ++checks;
      if (!h.requiresBroken || !h.needs.empty()) { ++failures; std::printf("FAIL broken needs accepted: %s\n", u8(bad).c_str()); }
    }
    eqb("empty needs ok", parseHeader(L"// a --- b\n// Package-Requires:\n").requiresBroken, false);
  }
  // ---- 要求の判定（§5.3・§5.6）
  {
    const auto& F = featureTable();
    eq("features count", std::to_wstring(F.size()), L"12");
    auto reason = [&](const wchar_t* text) {
      const Header h = parseHeader(std::wstring(L"// a --- b\n// Package-Requires: ") + text + L"\n");
      return unmetReason(h.needs, L"0.1", F);
    };
    eq("ok", reason(L"nem 0.1, generate 1"), L"");
    eq("ok higher nem", reason(L"nem 0.0"), L"");
    eq("ok feature 1.0", reason(L"generate 1.0"), L"");
    eq("nem too new", reason(L"nem 0.2"), L"nem 0.2 が要る・この nem は 0.1");
    eq("feature minor", reason(L"generate 1.2"), L"generate 1.2 が要る・この nem は 1.0");
    eq("feature major", reason(L"generate 2"), L"generate 2 が要る・この nem は 1.0（大版が違う）");
    eq("feature missing", reason(L"nosuch 1"), L"nosuch 1 が要る・この nem には無い");
    eq("several", reason(L"nem 9, nosuch 1"), L"nem 9 が要る・この nem は 0.1／nosuch 1 が要る・この nem には無い");
    // 大版が上がった nem（2.0）では generate 1 は満たさない
    const std::vector<std::pair<std::wstring, std::wstring>> future = {{L"generate", L"2.0"}, {L"buffer", L"1.3"}};
    const Header h = parseHeader(L"// a --- b\n// Package-Requires: generate 1, buffer 1.2, buffer 1.4\n");
    eq("future major", unmetReason(h.needs, L"0.1", future), L"generate 1 が要る・この nem は 2.0（大版が違う）／buffer 1.4 が要る・この nem は 1.3");
  }
  // ---- 共通仕様の版
  // nem の要求は 2 桁（nem 0.1）でも 3 桁でもよく、欠けた桁は 0（packages.md §4.2・§4.5）
  {
    auto nemNeed = [](const wchar_t* text) {
      const Header h = parseHeader(std::wstring(L"// a --- b\n// Package-Requires: ") + text + L"\n");
      return unmetReason(h.needs, L"0.1.1", {});
    };
    eq("spec 3 parts: nem 0.1", nemNeed(L"nem 0.1"), L"");
    eq("spec 3 parts: nem 0.1.1", nemNeed(L"nem 0.1.1"), L"");
    eq("spec 3 parts: nem 0.1.2", nemNeed(L"nem 0.1.2"), L"nem 0.1.2 が要る・この nem は 0.1.1");
    eq("spec 3 parts: nem 0.2", nemNeed(L"nem 0.2"), L"nem 0.2 が要る・この nem は 0.1.1");
  }
  // ---- package-load-list（§6.3）
  {
    std::wstring r;
    eqb("all", loadListAllows({L"all"}, L"a", r), true);
    eqb("all minus b: a", loadListAllows({L"all", L"!b"}, L"a", r), true);
    eqb("all minus b: b", loadListAllows({L"all", L"!b"}, L"b", r), false);
    eq("excluded reason", r, L"package-load-list で除外されている");
    eqb("list a: a", loadListAllows({L"a"}, L"a", r), true);
    eqb("list a: b", loadListAllows({L"a"}, L"b", r), false);
    eq("not in list reason", r, L"package-load-list に無い");
    eqb("empty list", loadListAllows({}, L"a", r), false);
    eqb("named and excluded", loadListAllows({L"a", L"!a"}, L"a", r), false);
    eqb("bang only", loadListAllows({L"!a"}, L"b", r), false);
  }
  // ---- 表の 1 行への注記
  {
    PackageEntry e;
    e.name = L"actual";
    fillFromHeader(e, parseHeader(L"// declared --- d\n// Version: oops\n"));
    eq("notes", join(e.notes), L"ヘッダの名前 declared はファイル名と違う（名前はファイル名で決まる）|Version の形が読めない（版は不明として読む）: oops");
    eqb("version null", e.version.has_value(), false);
  }
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
