// 試験の道具（製品コードではない）: scripts\conformance-cli.ps1 の試験用の偽の実行ファイル。
// 自分のファイル名（nem・nem-mcp・nem-agent）と引数の列を、同じフォルダの fake-table.txt から引き、書いてある終了コード・標準出力・標準エラーをそのまま返す。
// 表の 1 行: <exe名>\t<引数を UTF-8 の 16 進にして , でつないだもの（引数なしは -）>\t<終了コード | hang>\t<標準出力の 16 進>\t<標準エラーの 16 進>
// hang は終わらない（時間切れの試験）。一致する行が無ければ標準エラーに「fake: no entry」を出して 99。
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static std::string toUtf8(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}
static std::string hex(const std::string& s) {
  static const char* d = "0123456789abcdef";
  std::string o;
  for (unsigned char c : s) { o += d[c >> 4]; o += d[c & 15]; }
  return o;
}
static std::string unhex(const std::string& h) {
  std::string o;
  for (size_t i = 0; i + 1 < h.size(); i += 2) o += (char)std::stoi(h.substr(i, 2), nullptr, 16);
  return o;
}
static void writeAll(DWORD handle, const std::string& s) {
  HANDLE h = GetStdHandle(handle);
  DWORD w = 0;
  if (!s.empty()) WriteFile(h, s.data(), (DWORD)s.size(), &w, nullptr);
}

int main() {
  wchar_t path[MAX_PATH];
  GetModuleFileNameW(nullptr, path, MAX_PATH);
  std::wstring full = path;
  size_t slash = full.find_last_of(std::wstring(L"/") + wchar_t(92));
  std::wstring dir = full.substr(0, slash + 1);
  std::wstring base = full.substr(slash + 1);
  if (base.size() > 4) base.resize(base.size() - 4);  // .exe
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::string key;
  for (int i = 1; i < argc; ++i) { if (i > 1) key += ','; key += hex(toUtf8(argv[i])); }
  if (argc <= 1) key = "-";
  std::string name = toUtf8(base);
  std::ifstream in(toUtf8(dir) + "fake-table.txt", std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::vector<std::string> f;
    std::stringstream ss(line);
    std::string t;
    while (std::getline(ss, t, '\t')) f.push_back(t);
    while (f.size() < 5) f.push_back("");
    if (f[0] != name || f[1] != key) continue;
    if (f[2] == "hang") { Sleep(INFINITE); return 98; }
    writeAll(STD_OUTPUT_HANDLE, unhex(f[3]));
    writeAll(STD_ERROR_HANDLE, unhex(f[4]));
    return std::stoi(f[2]);
  }
  writeAll(STD_ERROR_HANDLE, "fake: no entry\n");
  return 99;
}
