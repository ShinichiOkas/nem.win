// 起動の引数の解釈（cli.md §1〜§8）。
#include "CommandLine.h"

#include <cwctype>

namespace nem::os {

namespace {

enum class Opt { Help, Version, Quick, Load, Funcall, Eval, Chdir };

struct OptSpec {
  const wchar_t* name;
  Opt opt;
  bool takesValue;
};

// 受ける綴りは完全に一致する物だけ（cli.md §1。途中までの長形・束ねた短形・-version は受けない）
constexpr OptSpec kSpecs[] = {
    {L"-h", Opt::Help, false},          {L"--help", Opt::Help, false},        {L"-V", Opt::Version, false},
    {L"--version", Opt::Version, false}, {L"-q", Opt::Quick, false},           {L"--no-init-file", Opt::Quick, false},
    {L"-l", Opt::Load, true},           {L"--load", Opt::Load, true},         {L"-f", Opt::Funcall, true},
    {L"--funcall", Opt::Funcall, true}, {L"--eval", Opt::Eval, true},         {L"--execute", Opt::Eval, true},
    {L"--chdir", Opt::Chdir, true},     {L"--cwd", Opt::Chdir, true},
};

const OptSpec* findSpec(const std::wstring& name) {
  for (const auto& s : kSpecs)
    if (name == s.name) return &s;
  return nullptr;
}

std::wstring unknownOption(const std::wstring& prog, const std::wstring& arg) {
  return prog + L": 不明なオプション: " + arg + L"（" + prog + L" --help で一覧）";
}
std::wstring needsValue(const std::wstring& prog, const std::wstring& name) {
  return prog + L": オプション " + name + L" には値が必要です（" + prog + L" --help で一覧）";
}
std::wstring takesNoValue(const std::wstring& prog, const std::wstring& name) {
  return prog + L": オプション " + name + L" は値を取りません（" + prog + L" --help で一覧）";
}

// `-` で始まる引数（`--` 単独を除く）の読み
struct OptionRead {
  const OptSpec* spec = nullptr;                  // null なら不明なオプション
  std::wstring name;                              // 打った綴りのうちオプション名の部分（`--load=x` なら `--load`）
  std::optional<std::wstring> inlineValue;        // `--名前=値`
};

OptionRead readOption(const std::wstring& arg) {
  OptionRead r;
  if (arg.size() == 2 && arg[1] != L'-') {  // 短形: `-` と 1 文字（`-` 単独・`--` は入らない）
    r.name = arg;
    r.spec = findSpec(arg);
    return r;
  }
  if (arg.size() > 2 && arg[0] == L'-' && arg[1] == L'-') {  // 長形
    const std::size_t eq = arg.find(L'=');
    r.name = eq == std::wstring::npos ? arg : arg.substr(0, eq);
    if (eq != std::wstring::npos) r.inlineValue = arg.substr(eq + 1);
    r.spec = findSpec(r.name);
    if (r.spec && r.spec->name[1] != L'-') r.spec = nullptr;  // 長形の綴りだけ（`--h`・`-h=1` は別の経路で不明になる）
  }
  return r;  // 束ねた短形・`-version`・`-lFILE`・`-` 単独: 不明
}

// `+N` / `+N:M`（10 進の数字だけ）。大きすぎて収まらない数は上限に丸める（呼ぶ側が最終行・行末にする）
constexpr long long kHuge = 9007199254740991LL;

bool readDigits(const std::wstring& s, long long& out) {
  if (s.empty()) return false;
  long long v = 0;
  for (const wchar_t c : s) {
    if (c < L'0' || c > L'9') return false;
    v = v * 10 + (c - L'0');
    if (v > kHuge) v = kHuge;
  }
  out = v;
  return true;
}

bool readPosition(const std::wstring& a, long long& line, std::optional<long long>& column) {
  if (a.size() < 2 || a[0] != L'+') return false;
  const std::wstring body = a.substr(1);
  const std::size_t colon = body.find(L':');
  column.reset();
  if (colon == std::wstring::npos) return readDigits(body, line);
  long long c = 0;
  if (!readDigits(body.substr(0, colon), line) || !readDigits(body.substr(colon + 1), c)) return false;
  column = c;
  return true;
}

bool startsWithNemac(const std::wstring& a) {
  if (a.size() < 6) return false;
  static const wchar_t kScheme[] = L"nemac:";
  for (int i = 0; i < 6; ++i)
    if (std::towlower(a[i]) != kScheme[i]) return false;
  return true;
}

}  // namespace

CommandLine parseCommandLine(const std::vector<std::wstring>& args) {
  CommandLine out;
  if (!args.empty() && startsWithNemac(args.front())) {  // リンクからの起動: 先頭の 1 つだけ
    out.actions.push_back(LaunchAction{LaunchAction::Kind::Open, args.front(), std::nullopt, std::nullopt});
    return out;
  }
  const std::wstring prog = L"nem";
  bool optionsDone = false;
  std::optional<long long> pendingLine, pendingColumn;
  auto addFile = [&](const std::wstring& path) {
    out.actions.push_back(LaunchAction{LaunchAction::Kind::Open, path, pendingLine, pendingColumn});
    pendingLine.reset();
    pendingColumn.reset();
  };
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::wstring& a = args[i];
    if (a.empty()) continue;
    if (optionsDone) {
      addFile(a);
      continue;
    }
    if (a == L"--") {
      optionsDone = true;
      continue;
    }
    if (a[0] == L'-') {
      const OptionRead r = readOption(a);
      if (!r.spec) {
        out = CommandLine{};
        out.outcome = CommandLine::Outcome::Error;
        out.message = unknownOption(prog, a);
        return out;
      }
      std::wstring value;
      if (r.spec->takesValue) {
        if (r.inlineValue) {
          value = *r.inlineValue;
        } else if (i + 1 < args.size()) {
          value = args[++i];  // 次の引数は何であっても値
        } else {
          out = CommandLine{};
          out.outcome = CommandLine::Outcome::Error;
          out.message = needsValue(prog, r.name);
          return out;
        }
      } else if (r.inlineValue) {
        out = CommandLine{};
        out.outcome = CommandLine::Outcome::Error;
        out.message = takesNoValue(prog, r.name);
        return out;
      }
      switch (r.spec->opt) {
        case Opt::Help:
          out = CommandLine{};
          out.outcome = CommandLine::Outcome::Help;
          return out;
        case Opt::Version:
          out = CommandLine{};
          out.outcome = CommandLine::Outcome::Version;
          return out;
        case Opt::Quick: out.quick = true; break;
        case Opt::Chdir: out.chdir = value; break;
        case Opt::Load: out.actions.push_back(LaunchAction{LaunchAction::Kind::Load, value, std::nullopt, std::nullopt}); break;
        case Opt::Funcall: out.actions.push_back(LaunchAction{LaunchAction::Kind::Funcall, value, std::nullopt, std::nullopt}); break;
        case Opt::Eval: out.actions.push_back(LaunchAction{LaunchAction::Kind::Eval, value, std::nullopt, std::nullopt}); break;
      }
      continue;
    }
    if (a[0] == L'+') {
      long long line = 0;
      std::optional<long long> column;
      if (readPosition(a, line, column)) {  // 直後の 1 つのファイルの位置（後の物が前の物を置き換える）
        pendingLine = line;
        pendingColumn = column;
        continue;
      }
    }
    addFile(a);  // `+abc`・`+3:` などはファイル名
  }
  return out;  // 後ろにファイルが無い `+N` は捨てる
}

AttachedLine parseAttachedLine(Program program, const std::vector<std::wstring>& args) {
  AttachedLine out;
  const std::wstring prog = programName(program);
  bool optionsDone = false;
  for (const std::wstring& a : args) {
    if (a.empty()) continue;
    if (optionsDone || a[0] != L'-' || a == L"--") {
      if (a == L"--" && !optionsDone) {
        optionsDone = true;
        continue;
      }
      out.positional.push_back(a);
      continue;
    }
    const OptionRead r = readOption(a);
    if (!r.spec || (r.spec->opt != Opt::Help && r.spec->opt != Opt::Version)) {
      out.outcome = CommandLine::Outcome::Error;
      out.message = unknownOption(prog, a);
      out.positional.clear();
      return out;
    }
    if (r.inlineValue) {
      out.outcome = CommandLine::Outcome::Error;
      out.message = takesNoValue(prog, r.name);
      out.positional.clear();
      return out;
    }
    out.outcome = r.spec->opt == Opt::Help ? CommandLine::Outcome::Help : CommandLine::Outcome::Version;
    out.positional.clear();
    return out;
  }
  return out;
}

const wchar_t* programName(Program program) {
  switch (program) {
    case Program::Mcp: return L"nem-mcp";
    case Program::Agent: return L"nem-agent";
    default: return L"nem";
  }
}

namespace {
std::wstring join(const wchar_t* const* lines, std::size_t n) {
  std::wstring s;
  for (std::size_t i = 0; i < n; ++i) {
    s += lines[i];
    s += L'\n';
  }
  return s;
}
}  // namespace

// 本文は cli.md §4・§8 の一字一句（docs/spec/conformance/cli/ との照合は scripts\cli-test.ps1）。改行は LF（源ファイルの改行に依らないよう 1 行ずつ並べる）
std::wstring usageText(Program program) {
  static const wchar_t* const kNem[] = {
      L"使い方: nem [オプション] [+行[:桁]] [ファイル]...",
      L"",
      L"ファイルを開く。起動中の nem があればそこで開き、無ければ起動する。",
      L"ファイルを与えなければ、nem を起動する（か前に出す）だけ。",
      L"",
      L"オプション:",
      L"  -h, --help             この説明を出して終わる",
      L"  -V, --version          版を出して終わる",
      L"  -q, --no-init-file     custom.json・user package・init.js を読まずに、新しい nem を起動する",
      L"  -l, --load FILE        JS のファイルを読む（load-file）",
      L"  -f, --funcall COMMAND  コマンドを引数なしで実行する",
      L"      --eval JS          JS の式を評価する（eval-expression）。別名 --execute",
      L"      --chdir DIR        DIR を打ったディレクトリとして扱う。別名 --cwd",
      L"  --                     これより後ろは、- や + で始まるものもすべてファイル名",
      L"",
      L"位置:",
      L"  +N                     直後のファイルの N 行目（1 始まり）を開く",
      L"  +N:M                   直後のファイルの N 行目・M 桁目（1 始まり）を開く",
      L"",
      L"-l・-f・--eval とファイルは、並べた順に実行する。",
      L"終了コード: 0 正常・1 実行できなかった・2 使い方の誤り",
  };
  static const wchar_t* const kMcp[] = {
      L"使い方: nem-mcp [オプション]",
      L"",
      L"標準入出力で MCP（JSON-RPC・1 行 1 メッセージ）を話し、起動中の nem へ取り次ぐ。",
      L"引数なしで起動して、MCP クライアントにつなぐ。",
      L"",
      L"オプション:",
      L"  -h, --help     この説明を出して終わる",
      L"  -V, --version  版を出して終わる",
      L"",
      L"つなぎ先: 環境変数 NEM_SOCKET（無ければ既定の場所。files-state.md §1.8）",
      L"終了コード: 0 正常・2 使い方の誤り",
  };
  static const wchar_t* const kAgent[] = {
      L"使い方: nem-agent [オプション] <作業ディレクトリ> \"<やってほしいこと>\" [提供元] [モデル]",
      L"",
      L"画面なしで M-x ai を走らせ、終わったら *AI* の中身・往復の回数と秒・開いているバッファを出す。",
      L"同梱の JS だけを読む（custom.json・init.js は読まず、外の口は開かない）。",
      L"",
      L"オプション:",
      L"  -h, --help     この説明を出して終わる",
      L"  -V, --version  版を出して終わる",
      L"",
      L"終了コード: 0 正常・1 実行の誤り・2 使い方の誤り",
  };
  switch (program) {
    case Program::Mcp: return join(kMcp, sizeof(kMcp) / sizeof(kMcp[0]));
    case Program::Agent: return join(kAgent, sizeof(kAgent) / sizeof(kAgent[0]));
    default: return join(kNem, sizeof(kNem) / sizeof(kNem[0]));
  }
}

}  // namespace nem::os
