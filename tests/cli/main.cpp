// 起動の引数の解釈の単体の確かめ（docs/spec/cli.md §1〜§3・§6・§8・§12.2）。Win32 も窓も要らない。
// build.ps1 -Target nem-cli-test で作り、そのまま走らせる（失敗があれば終了コード 1）。
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/features/os/CommandLine.h"

using namespace nem::os;
using Outcome = CommandLine::Outcome;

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

void eq(const std::string& what, const std::wstring& got, const std::wstring& want) {
  ++checks;
  if (got != want) {
    ++failures;
    std::printf("FAIL %s\n  got : %s\n  want: %s\n", what.c_str(), u8(got).c_str(), u8(want).c_str());
  }
}

std::wstring show(const CommandLine& c) {
  switch (c.outcome) {
    case Outcome::Help: return L"help";
    case Outcome::Version: return L"version";
    case Outcome::Error: return L"error:" + c.message;
    default: break;
  }
  std::wstring s = c.quick ? L"q " : L"";
  if (c.chdir) s += L"chdir=" + *c.chdir + L" ";
  for (const auto& a : c.actions) {
    switch (a.kind) {
      case LaunchAction::Kind::Open: s += L"open(" + a.text; if (a.line) s += L"@" + std::to_wstring(*a.line); if (a.column) s += L":" + std::to_wstring(*a.column); s += L") "; break;
      case LaunchAction::Kind::Load: s += L"load(" + a.text + L") "; break;
      case LaunchAction::Kind::Funcall: s += L"funcall(" + a.text + L") "; break;
      case LaunchAction::Kind::Eval: s += L"eval(" + a.text + L") "; break;
    }
  }
  if (!s.empty() && s.back() == L' ') s.pop_back();
  return s;
}

void t(const std::vector<std::wstring>& args, const std::wstring& want) {
  std::string name = "nem";
  for (const auto& a : args) name += " " + u8(a);
  eq(name, show(parseCommandLine(args)), want);
}

const std::wstring kHint = L"（nem --help で一覧）";

}  // namespace

int main() {
  // §6.1 出会った順
  t({L"--help"}, L"help");
  t({L"-h"}, L"help");
  t({L"--version"}, L"version");
  t({L"-V"}, L"version");
  t({L"-q", L"--version"}, L"version");
  t({L"--help", L"--bogus"}, L"help");
  t({L"-l", L"a.js", L"-h"}, L"help");
  t({L"--bogus", L"--help"}, L"error:nem: 不明なオプション: --bogus" + kHint);
  t({L"--bogus", L"--version"}, L"error:nem: 不明なオプション: --bogus" + kHint);
  t({L"--", L"--help"}, L"open(--help)");
  // §6.2 誤り
  t({L"-x"}, L"error:nem: 不明なオプション: -x" + kHint);
  t({L"-qV"}, L"error:nem: 不明なオプション: -qV" + kHint);
  t({L"-"}, L"error:nem: 不明なオプション: -" + kHint);
  t({L"--vers"}, L"error:nem: 不明なオプション: --vers" + kHint);
  t({L"-version"}, L"error:nem: 不明なオプション: -version" + kHint);
  t({L"--foo=bar"}, L"error:nem: 不明なオプション: --foo=bar" + kHint);
  t({L"-q=1"}, L"error:nem: 不明なオプション: -q=1" + kHint);
  t({L"-lFILE"}, L"error:nem: 不明なオプション: -lFILE" + kHint);
  t({L"-v"}, L"error:nem: 不明なオプション: -v" + kHint);
  t({L"--load"}, L"error:nem: オプション --load には値が必要です" + kHint);
  t({L"-f"}, L"error:nem: オプション -f には値が必要です" + kHint);
  t({L"--eval"}, L"error:nem: オプション --eval には値が必要です" + kHint);
  t({L"--execute"}, L"error:nem: オプション --execute には値が必要です" + kHint);
  t({L"--chdir"}, L"error:nem: オプション --chdir には値が必要です" + kHint);
  t({L"a.txt", L"--cwd"}, L"error:nem: オプション --cwd には値が必要です" + kHint);
  t({L"--help=1"}, L"error:nem: オプション --help は値を取りません" + kHint);
  t({L"--version=x"}, L"error:nem: オプション --version は値を取りません" + kHint);
  t({L"--no-init-file=1"}, L"error:nem: オプション --no-init-file は値を取りません" + kHint);
  // §1 値
  t({L"--eval", L"-1"}, L"eval(-1)");
  t({L"--eval", L"+1"}, L"eval(+1)");
  t({L"--eval", L""}, L"eval()");
  t({L"-l", L"--help"}, L"load(--help)");
  t({L"--load=a.js"}, L"load(a.js)");
  t({L"--load", L"a.js"}, L"load(a.js)");
  t({L"--load=x=y"}, L"load(x=y)");
  t({L"--eval=1+1", L"--execute", L"2"}, L"eval(1+1) eval(2)");
  t({L"-f", L"save-buffer", L"--funcall=undo"}, L"funcall(save-buffer) funcall(undo)");
  t({L"--chdir", L"d1", L"--cwd=d2", L"a"}, L"chdir=d2 open(a)");
  t({L"-q", L"-q", L"a"}, L"q open(a)");
  t({L"--no-init-file"}, L"q");
  // 空の引数・--・ファイル
  t({L"", L"a", L""}, L"open(a)");
  t({}, L"");
  t({L"a", L"b"}, L"open(a) open(b)");
  t({L"--", L"-", L"-x", L"+3", L"a"}, L"open(-) open(-x) open(+3) open(a)");
  t({L"a", L"--", L"--", L"b"}, L"open(a) open(--) open(b)");
  // §3 位置
  t({L"+3", L"a", L"b"}, L"open(a@3) open(b)");
  t({L"+3:5", L"a"}, L"open(a@3:5)");
  t({L"+3", L"a", L"+7:2", L"b"}, L"open(a@3) open(b@7:2)");
  t({L"+3", L"+4", L"a"}, L"open(a@4)");
  t({L"+3:5", L"+4", L"a"}, L"open(a@4)");
  t({L"+3", L"-l", L"x.js", L"-q", L"a"}, L"q load(x.js) open(a@3)");
  t({L"+3", L"--", L"a"}, L"open(a@3)");
  t({L"--", L"+3", L"a"}, L"open(+3) open(a)");
  t({L"a", L"+9"}, L"open(a)");
  t({L"+abc"}, L"open(+abc)");
  t({L"+:5"}, L"open(+:5)");
  t({L"+3:"}, L"open(+3:)");
  t({L"+"}, L"open(+)");
  t({L"+3:4:5"}, L"open(+3:4:5)");
  t({L"+0", L"a"}, L"open(a@0)");
  t({L"+99999999999999999999999", L"a"}, L"open(a@9007199254740991)");
  // §7 並べた順（ファイルと -l・-f・--eval は 1 本の列）
  t({L"a.txt", L"--eval", L"x", L"b.txt"}, L"open(a.txt) eval(x) open(b.txt)");
  // 日本語・空白を含む引数
  t({L"日本語 ファイル.txt"}, L"open(日本語 ファイル.txt)");
  // リンクからの起動: 先頭の 1 つだけ
  t({L"nemac://open?path=C%3A%5Ca.txt", L"--help", L"-l", L"x.js"}, L"open(nemac://open?path=C%3A%5Ca.txt)");
  t({L"NEMAC://open?path=x", L"-q"}, L"open(NEMAC://open?path=x)");

  // §8 付属の実行ファイル
  auto attached = [](Program p, const std::vector<std::wstring>& args, const std::wstring& want) {
    const AttachedLine l = parseAttachedLine(p, args);
    std::wstring got = l.outcome == Outcome::Help ? L"help" : l.outcome == Outcome::Version ? L"version" : l.outcome == Outcome::Error ? L"error:" + l.message : L"run";
    for (const auto& a : l.positional) got += L" [" + a + L"]";
    eq("attached", got, want);
  };
  attached(Program::Mcp, {}, L"run");
  attached(Program::Mcp, {L"--help"}, L"help");
  attached(Program::Mcp, {L"-V"}, L"version");
  attached(Program::Mcp, {L"--bogus"}, L"error:nem-mcp: 不明なオプション: --bogus（nem-mcp --help で一覧）");
  attached(Program::Mcp, {L"-q"}, L"error:nem-mcp: 不明なオプション: -q（nem-mcp --help で一覧）");
  attached(Program::Mcp, {L"--version=1"}, L"error:nem-mcp: オプション --version は値を取りません（nem-mcp --help で一覧）");
  attached(Program::Agent, {L"--bogus"}, L"error:nem-agent: 不明なオプション: --bogus（nem-agent --help で一覧）");
  attached(Program::Agent, {L"dir", L"do it", L"ollama"}, L"run [dir] [do it] [ollama]");
  attached(Program::Agent, {L"dir", L"-V"}, L"version");
  attached(Program::Agent, {L"--", L"-x", L"task"}, L"run [-x] [task]");

  // --help の本文の形（一字一句の照合は scripts\cli-test.ps1 が docs/spec/conformance/cli/ と行う）
  for (Program p : {Program::Nem, Program::Mcp, Program::Agent}) {
    const std::wstring u = usageText(p);
    eq("usage ends with LF", u.substr(u.size() - 1), L"\n");
    ++checks;
    if (u.find(L'\r') != std::wstring::npos || u.find(L"\n\n\n") != std::wstring::npos) { ++failures; std::printf("FAIL usage has CR or blank run\n"); }
  }

  std::printf("%s: %d checks, %d failures\n", failures ? "FAIL" : "OK", checks, failures);
  return failures ? 1 : 0;
}
