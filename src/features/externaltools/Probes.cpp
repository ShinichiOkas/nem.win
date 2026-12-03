// 依存の行（H-D1〜D9）の調べ方（W-28）。値はコマンド自身が使う解決の関数から取る（画面と実際をずらさない）。
// 調べるためにファイルを書かない・外へ送らない（ollama はこの PC を指す接続先の /api/tags だけ）。鍵の値は表示しない。
#include <windows.h>

#include <algorithm>
#include <cwctype>

#include "../ai/LLM.h"
#include "../ai/Secrets.h"
#include "../compile/Compile.h"
#include "../terminal/ConPtyProcess.h"
#include "../terminal/ProcessRunner.h"
#include "../compile/NativeGrep.h"
#include "ExternalTools.h"
#include "nem/core/FileIO.h"
#include "nem/core/Persist.h"

namespace nem::core::tools {
namespace {

namespace ai = nem::assist;

std::wstring lowerCase(std::wstring s) {
  for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
  return s;
}

std::wstring systemProgram(const wchar_t* name) {
  wchar_t dir[MAX_PATH] = {};
  GetSystemDirectoryW(dir, MAX_PATH);
  return std::wstring(dir) + L"\\" + name;
}

std::wstring exeDirectory() {
  wchar_t buf[MAX_PATH * 4] = {};
  const DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
  const std::wstring path(buf, n);
  return path.substr(0, path.find_last_of(L'\\'));
}

std::wstring valueText(const Value& v) {
  if (v.isBool()) return v.b ? L"t" : L"nil";
  if (v.isInt()) return std::to_wstring(v.i);
  if (v.isNull()) return L"nil";
  return v.jsonString();
}

// 設定の行: `設定 <名前>: <値>（利用者の値・既定）<note>`。RET で customize-option が開く。
void optionLine(Editor& ed, ToolReport& r, const std::wstring& name, const std::wstring& note) {
  const OptionDecl* d = ed.options().find(name);
  if (!d) return;
  const auto user = ed.options().globalValue(name);
  ToolLine& l = r.add(L"設定 " + name, valueText(user ? *user : d->def) + (user ? L"（利用者の値）" : L"（既定）") + note);
  l.option = name;
}

bool foundLine(ToolReport& r, const std::wstring& label, const std::optional<std::wstring>& path) {
  if (!path) {
    r.add(label, L"見つかりません（PATH）");
    return false;
  }
  r.lines.push_back(programLine(label, *path));
  return r.lines.back().unusable;
}

void brokenFix(ToolReport& r, ToolState state, const std::wstring& name) {
  r.state = state;
  r.fixes.push_back(name + L" は壊れているか、この PC で動かない形式。x64 版を入れ直すか、PATH から外す（入れた後は nem を起こし直す）");
}

// 参考に出すだけの行: 版を取れなくても、行の持ち主の状態は変えない。
ToolLine informational(ToolLine line) {
  if (line.deferred) {
    line.deferred = [inner = std::move(line.deferred)]() {
      ToolLater later = inner();
      later.state.reset();
      later.fixes.clear();
      return later;
    };
  }
  return line;
}

std::wstring installSource(const std::wstring& tool) {
  static const std::pair<const wchar_t*, const wchar_t*> sources[] = {
      {L"git", L"https://git-scm.com/download/win"}, {L"rg", L"https://github.com/BurntSushi/ripgrep/releases"},
      {L"cmake", L"https://cmake.org/download/"},    {L"cargo", L"https://rustup.rs/"},
      {L"go", L"https://go.dev/dl/"},                {L"npm", L"https://nodejs.org/"},
      {L"pnpm", L"https://pnpm.io/installation"},    {L"yarn", L"https://yarnpkg.com/getting-started/install"},
      {L"swift", L"https://www.swift.org/install/windows/"}};
  for (const auto& s : sources)
    if (tool == s.first) return s.second;
  return L"";
}

const wchar_t* const kPathNote = L"PATH は nem を起こしたときの環境。入れた後は nem を起こし直す";

bool insideGit(const std::wstring& directory) {
  std::wstring dir = directory;
  while (!dir.empty()) {
    const std::wstring probe = dir + (dir.back() == L'\\' ? L".git" : L"\\.git");
    if (GetFileAttributesW(probe.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const size_t pos = dir.find_last_of(L"\\/");
    if (pos == std::wstring::npos || dir.size() <= 3) break;
    dir = pos <= 2 ? dir.substr(0, 3) : dir.substr(0, pos);
  }
  return false;
}

// ---------------------------------------------------------------- H-D1 grep
ToolReport probeGrep(Editor& ed, const std::wstring& directory, const std::wstring& coreDefault) {
  ToolReport r;
  const std::wstring command = grepCommandFor(ed, coreDefault, directory);
  const bool user = ed.options().globalValue(L"grep-command").has_value();
  const std::wstring value = ed.optionString(L"grep-command");
  std::wstring note, chosen;
  if (user) {
    note = L"。そのまま使う";
    chosen = L"利用者の値";
  } else if (!value.empty() && value != coreDefault) {
    note = L"。built-in の grep.js などが替えた値をそのまま使う";
    chosen = L"置き換えた既定値";
  } else {
    note = L"。既定は仕様の既定（grep -rnHI --exclude-dir=.git -e）。PATH に grep が無ければ nem 内蔵の grep が走らせる（外部の道具に頼らない）";
    chosen = proc::grepOnPath() ? L"PATH の grep" : L"nem 内蔵の grep";
  }
  optionLine(ed, r, L"grep-command", note);
  r.add(L"この場所で使うコマンド", command + L"（" + chosen + L"）");

  const std::wstring word = firstCommandWord(command);
  std::wstring tool = lowerCase(word);
  if (tool.ends_with(L".exe")) tool.resize(tool.size() - 4);
  const bool usesGit = tool == L"git";
  const bool usesFindstr = tool == L"findstr";
  bool broken = false;
  if (const auto git = findProgram(L"git")) {
    r.lines.push_back(usesGit ? programLine(L"git", *git) : informational(programLine(L"git", *git)));
    broken = usesGit && r.lines.back().unusable;
  } else {
    r.add(L"git", L"見つかりません（PATH）");
  }
  if (foundLine(r, L"findstr", findProgram(L"findstr")) && usesFindstr) broken = true;
  const bool builtin = tool == L"grep" && !proc::grepOnPath();
  if (builtin) r.add(L"grep", L"nem 内蔵（PATH に grep は無い。UTF-8 の日本語も探せる）");
  if (!usesGit && !usesFindstr && !builtin && foundLine(r, L"grep-command のプログラム", findProgram(word, directory))) broken = true;
  optionLine(ed, r, L"shell-command-timeout", L"。pattern を渡す grep（AI・MCP）が終わりを待つ秒数");

  r.state = ToolState::Ok;
  if (broken) {
    brokenFix(r, ToolState::Missing, word);
  } else if (const auto missing = missingProgram(command, directory)) {
    r.state = ToolState::Missing;
    r.fixes.push_back(*missing + L" が見つかりません（PATH）。grep-command の行で RET を押して値を変える（その画面の r で既定に戻る）");
    const std::wstring source = installSource(tool);
    if (!source.empty()) r.fixes.push_back(*missing + L" の入手先: " + source + L"（" + kPathNote + L"）");
  } else if (usesGit && command.find(L"grep") != std::wstring::npos && command.find(L"--no-index") == std::wstring::npos &&
             !insideGit(directory)) {
    r.state = ToolState::Partial;
    r.fixes.push_back(L"この場所は git の管理外なので git grep は失敗する。grep-command の行で RET を押し、r で既定に戻すと場所に合わせて git grep --no-index になる");
  } else if (usesFindstr) {
    r.state = ToolState::Partial;
    r.fixes.push_back(L"findstr は UTF-8 の日本語を見つけられず（0 件になる）、空白を含む語は語ごとの OR になる。git（git の管理外でも git grep --no-index を使う）か ripgrep を入れる");
  }
  return r;
}

// ---------------------------------------------------------------- H-D2 シェル
ToolReport probeShell(Editor& ed, const std::wstring&) {
  ToolReport r;
  const std::wstring cmd = systemProgram(L"cmd.exe");
  const bool found = fileExists(cmd);
  if (found) r.lines.push_back(programLine(L"cmd.exe", cmd));
  else r.add(L"cmd.exe", L"見つかりません: " + cmd);
  r.add(L"起こし方", L"cmd.exe /d /s /c（変える設定項目はありません。出力は UTF-8、読めなければ CP932）");
  optionLine(ed, r, L"shell-command-timeout", L"。M-!・M-| が終わりを待つ秒数");
  const bool broken = found && !r.lines.front().value.empty() && r.lines.front().unusable;
  r.state = found && !broken ? ToolState::Ok : ToolState::Missing;
  if (!found || broken) r.fixes.push_back(L"cmd.exe は Windows の一部。システムのファイルを修復する（sfc /scannow）");
  return r;
}

// ---------------------------------------------------------------- H-D3 端末
ToolReport probeTerminal(Editor&, const std::wstring&) {
  ToolReport r;
  r.add(L"ConPTY", L"Windows に組み込み（CreatePseudoConsole）");
  const std::wstring shell = nem::defaultShellPath();
  const bool found = fileExists(shell) || findProgram(shell).has_value();
  if (found) r.lines.push_back(programLine(L"シェル", shell));
  else r.add(L"シェル", L"見つかりません: " + shell);
  r.add(L"シェルの選び方", L"pwsh.exe → powershell.exe → %ComSpec% の順（変える設定項目はありません）");
  if (!findProgram(L"pwsh.exe"))
    r.add(L"pwsh（PowerShell 7）", L"見つかりません（入れると既定のシェルになる: https://aka.ms/powershell-release?tag=stable）");
  r.state = found ? ToolState::Ok : ToolState::Missing;
  if (!found) r.fixes.push_back(L"PowerShell か cmd.exe を PATH か %ComSpec% に置く");
  for (const ToolLine& line : r.lines)
    if (line.unusable) {
      brokenFix(r, ToolState::Missing, shell);
      break;
    }
  return r;
}

// ---------------------------------------------------------------- H-D4 ビルド
ToolReport probeCompile(Editor& ed, const std::wstring& directory) {
  ToolReport r;
  const DefaultCompile d = describeDefaultCompile(ed, directory);
  std::wstring why = d.projectType.empty() ? std::wstring(L"目印のファイルが無いので make") : L"プロジェクトの種類 " + d.projectType;
  if (d.remembered) why = L"この場所で前に使って覚えたコマンド（compile-commands.json）";
  r.add(L"この場所の既定のコマンド", d.command + L"（" + why + L"）");
  r.add(L"走らせる場所", displayPath(d.directory));
  const std::wstring cmd = systemProgram(L"cmd.exe");
  const bool shell = fileExists(cmd);
  r.add(L"シェル", shell ? cmd : L"見つかりません: " + cmd);

  r.state = shell ? ToolState::Ok : ToolState::Missing;
  const std::wstring word = firstCommandWord(d.command);
  if (const auto missing = missingProgram(d.command, d.directory)) {
    r.add(L"既定の先頭の道具", *missing + L" が見つかりません（PATH）");
    if (shell) r.state = ToolState::Partial;  // M-x compile の問いで別のコマンドは打てる
    if (lowerCase(*missing) == L"make")
      r.fixes.push_back(L"make は Windows に入っていない。M-x compile の問いで使うコマンドを打つ（次からこの場所の既定になる）か、make を入れる");
    else
      r.fixes.push_back(*missing + L" を入れて PATH に置くか、M-x compile の問いで別のコマンドを打つ");
    const std::wstring source = installSource(lowerCase(*missing));
    r.fixes.push_back(source.empty() ? std::wstring(kPathNote) : *missing + L" の入手先: " + source + L"（" + kPathNote + L"）");
  } else if (const auto path = findProgram(word, d.directory)) {
    r.lines.push_back(programLine(L"既定の先頭の道具", *path));
    if (r.lines.back().unusable) brokenFix(r, shell ? ToolState::Partial : ToolState::Missing, word);
  } else {
    r.add(L"既定の先頭の道具", word + L"（cmd の内部コマンドか、実行の時に決まる語）");
  }

  std::wstring types;
  for (const Value& t : ed.projectTypes)
    if (const Value* n = t.get(L"name"); n && n->isString()) types += (types.empty() ? L"" : L"・") + n->s;
  r.add(L"登録されたプロジェクトの種類", types.empty() ? L"無し（built-in の project-types.js は JavaScript が動くと入る）" : types);
  for (const wchar_t* tool : {L"cmake", L"make", L"cargo", L"go", L"npm", L"pnpm", L"yarn", L"swift"}) {
    const std::wstring label = std::wstring(L"道具 ") + tool;
    if (const auto path = findProgram(tool)) {
      r.lines.push_back(informational(programLine(label, *path)));
      continue;
    }
    const std::wstring source = installSource(tool);
    r.add(label, L"見つかりません（PATH。" + (source.empty() ? std::wstring(L"Windows には同梱されない") : L"入手先: " + source) + L"）");
  }
  return r;
}

// ---------------------------------------------------------------- H-D5 WebView2
ToolReport probeWebView2(Editor& ed, const std::wstring&) {
  ToolReport r;
  const std::wstring version = ed.platform.webView2Version ? ed.platform.webView2Version() : std::wstring();
  const std::wstring dead = ed.js ? ed.js->unusableReason() : std::wstring();
  const bool running = ed.js != nullptr && dead.empty();
  r.add(L"ランタイム", version.empty() ? std::wstring(L"見つかりません") : L"版 " + version);
  r.add(L"JavaScript", running ? std::wstring(L"動いている")
                                : L"起こせていない（色付け・字下げ・init.js・eval-expression・preview-buffer が使えない）" +
                                      (dead.empty() ? std::wstring() : L": " + dead));
  const std::wstring scripts = ed.config.resourceDirectory + L"\\scripts";
  int files = 0;
  if (isDirectory(scripts))
    for (const auto& entry : listDirectory(scripts))
      if (lowerCase(entry.first).ends_with(L".js")) ++files;
  r.add(L"built-in の JS", files ? displayPath(scripts) + L"（" + std::to_wstring(files) + L" 本）" : L"見つかりません（exe の隣の nem-resources\\scripts）");
  const std::wstring init = stateFilePath(StateFile::InitJs);
  r.add(L"init.js", displayPath(init) + (fileExists(init) ? L"" : L"（無し。無くてよい）"));
  r.add(L"設定", L"変える設定項目はありません");
  r.state = ToolState::Ok;
  if (version.empty() || !running) {
    r.state = ToolState::Missing;
    r.fixes.push_back(L"WebView2 Runtime（Evergreen）を入れるか修復して、nem を起こし直す: https://developer.microsoft.com/microsoft-edge/webview2/");
  } else if (!files) {
    r.state = ToolState::Partial;
    r.fixes.push_back(L"built-in の JS を exe の隣の nem-resources\\scripts に置いて、nem を起こし直す（install.bat が置く）");
  }
  return r;
}

// ---------------------------------------------------------------- H-D6〜D8 AI
bool hasEnvironment(const wchar_t* name) { return GetEnvironmentVariableW(name, nullptr, 0) > 0; }

// 試験の起動（窓なしの打鍵・画面の外・撮影）は、利用者の資格情報マネージャーを読まない。
bool credentialsAllowed() {
  if (hasEnvironment(L"NEM_NO_CREDENTIALS") || hasEnvironment(L"NEM_SHELL_OFFSCREEN") || hasEnvironment(L"NEM_NO_ACTIVATE") ||
      isSnapshotLaunch())
    return false;
  return std::wstring(GetCommandLineW()).find(L"--drive") == std::wstring::npos;
}

std::wstring envNameList(ai::Provider p) {
  std::wstring out;
  for (const std::wstring& n : ai::envKeyNames(p)) out += (out.empty() ? L"" : L"・") + n;
  return out;
}

// 鍵がどこにあるか（置き場の名前だけ。値は持ち出さない）。無ければ空。
std::wstring keySource(ai::Provider p) {
  if (credentialsAllowed()) {
    ai::Secrets secrets;
    if (secrets.read(ai::providerName(p))) return L"資格情報マネージャー";
  }
  for (const std::wstring& name : ai::envKeyNames(p))
    if (ai::environmentVariable(name)) return L"環境変数 " + name;
  return L"";
}

std::wstring keyMissingText(ai::Provider p) {
  if (!credentialsAllowed()) return L"環境変数 " + envNameList(p) + L" は無い（試験の起動なので資格情報マネージャーは読まない）";
  return L"設定されていない（環境変数 " + envNameList(p) + L" も無い）";
}

std::wstring keyFix(ai::Provider p) {
  return ai::providerName(p) + L" の鍵は M-x llm-set-api-key（資格情報マネージャーに保存）か、環境変数 " + envNameList(p) +
         L" を設定して nem を起こし直す";
}

void loadSettings(Editor& ed, ai::LLMSettings& s) {
  Editor* e = &ed;
  s.defaultModelFor = [e](ai::Provider p) {
    const Value v = e->option(L"llm-default-models");
    const Value* m = v.get(ai::providerName(p));
    return m && m->isString() ? m->s : std::wstring();
  };
}

bool isLoopbackHost(const std::wstring& hostIn) {
  const std::wstring host = lowerCase(hostIn);
  if (host == L"localhost" || host == L"::1" || host == L"[::1]" || host == L"0.0.0.0") return true;
  if (host.rfind(L"127.", 0) != 0) return false;
  int dots = 0, digits = 0;
  for (const wchar_t c : host) {
    if (c == L'.') {
      if (!digits) return false;
      ++dots;
      digits = 0;
    } else if (iswdigit(c)) {
      ++digits;
    } else {
      return false;  // 127.example.com は外
    }
  }
  return dots == 3 && digits > 0;
}

// 画面に出す URL: 利用者名と合言葉・問い合わせは伏せる
std::wstring displayUrl(const std::wstring& url) {
  std::wstring out = url.substr(0, url.find_first_of(L"?#"));
  const size_t scheme = out.find(L"://");
  const size_t from = scheme == std::wstring::npos ? 0 : scheme + 3;
  const size_t slash = out.find(L'/', from);
  const size_t at = out.rfind(L'@', slash == std::wstring::npos ? std::wstring::npos : slash);
  if (at != std::wstring::npos && at >= from) out = out.substr(0, from) + L"***@" + out.substr(at + 1);
  return out;
}

// ローカルの ollama に GET /api/tags を 1 回送る（本文は送らない・クラウドは呼ばない）行。wanted は有無を見るモデル。
ToolLine connectionLine(const std::wstring& host, const std::wstring& wanted) {
  ToolLine line;
  line.label = L"接続";
  ai::UrlParts parts;
  if (!ai::parseUrl(host, parts)) {
    line.value = L"接続先の URL が読めないので調べない";
    return line;
  }
  if (!isLoopbackHost(parts.host)) {
    line.value = L"この PC の外の接続先なので調べない（何も送らない）";
    return line;
  }
  const std::wstring shown = displayUrl(host);
  line.value = L"確認中…（" + shown + L" の /api/tags）";
  line.deferred = [host, shown, wanted]() -> ToolLater {
    ai::HttpRequest request;
    request.method = L"GET";
    std::wstring base = host;
    while (!base.empty() && base.back() == L'/') base.pop_back();
    request.url = base + L"/api/tags";
    request.timeoutSeconds = 3;
    ai::Http http;  // この裏の調べだけで使う（ai-stop の中断に巻き込まれない）
    const ai::JsonResult result = ai::toJsonResult(http.send(request));
    ToolLater later;
    if (!result.ok) {
      const std::wstring why = utf8ToWide(result.error);
      later.value = L"つながらない（" + shown + L"）: " + (why.size() > 160 ? why.substr(0, 160) + L"…" : why);
      later.state = ToolState::Missing;
      later.fixes.push_back(L"ollama を起こす（アプリか ollama serve）。入手先: https://ollama.com/download 。接続先は ~/.nem/llm.json の llm.ollama.host か環境変数 OLLAMA_HOST");
      return later;
    }
    const std::vector<std::wstring> models = ai::parseModelList(ai::Provider::Ollama, result.value);
    later.value = L"つながる（" + shown + L"・モデル " + std::to_wstring(models.size()) + L" 件）";
    if (!wanted.empty()) {
      const bool listed = std::any_of(models.begin(), models.end(), [&](const std::wstring& m) {
        return m == wanted || (wanted.find(L':') == std::wstring::npos && m == wanted + L":latest");
      });
      later.value += L"。モデル " + wanted + (listed ? L" は一覧にある" : L" は一覧に無い");
      if (!listed) {
        later.state = ToolState::Partial;
        later.fixes.push_back(L"ollama pull " + wanted + L" で入れるか、M-x llm-set-model で一覧にあるモデルを選ぶ");
      }
    }
    return later;
  };
  return line;
}

ToolReport probeProvider(Editor& ed, const std::wstring&) {
  ToolReport r;
  ai::LLMSettings settings;
  loadSettings(ed, settings);
  const ai::Provider p = settings.provider();
  const std::wstring name = ai::providerName(p);
  const std::wstring model = settings.model(p);
  r.add(L"提供元", name);
  r.add(L"モデル", (model.empty() ? std::wstring(L"（一覧の最初のモデル）") : model) +
                       (settings.hasExplicitModel(p) ? L"（llm.json の値）" : L"（既定）"));
  r.add(L"置き場", displayPath(settings.path()) + L"（M-x llm-select-provider・llm-set-model・llm-set-api-key で変える）");
  r.state = ToolState::Ok;
  if (p == ai::Provider::Apple) {
    r.add(L"llm・ai", L"使えない（Windows には端末内モデルの口が無い）");
    r.state = ToolState::Missing;
    r.fixes.push_back(L"M-x llm-select-provider で ollama・anthropic・openai・gemini・grok を選ぶ（apple は提供元が未設定のときの既定）");
  } else {
    r.add(L"ai（ツール呼び出し）", ai::supportsToolCalls(p) ? L"この提供元で使える" : L"この提供元ではまだ使えない（llm は使える）");
    if (!ai::supportsToolCalls(p)) {
      r.state = ToolState::Partial;
      r.fixes.push_back(L"M-x ai を使うときは M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ");
    }
  }
  if (ai::needsKey(p)) {
    const std::wstring source = keySource(p);
    r.add(L"API キー", source.empty() ? keyMissingText(p) : L"設定されている（" + source + L"）");
    r.add(L"接続", L"確かめない（クラウドの API は呼ばない）");
    if (source.empty()) {
      r.state = credentialsAllowed() ? ToolState::Missing : ToolState::Unchecked;
      r.fixes.push_back(keyFix(p));
    }
  }
  if (p == ai::Provider::Ollama) r.lines.push_back(connectionLine(settings.ollamaHost(), model));
  optionLine(ed, r, L"ai-preset", L"");
  optionLine(ed, r, L"ai-max-steps", L"");
  return r;
}

ToolReport probeOllama(Editor& ed, const std::wstring&) {
  ToolReport r;
  ai::LLMSettings settings;
  loadSettings(ed, settings);
  const std::wstring host = settings.ollamaHost();
  r.add(L"接続先", displayUrl(host) + L"（~/.nem/llm.json の llm.ollama.host → 環境変数 OLLAMA_HOST → http://localhost:11434）");
  if (const auto cli = findProgram(L"ollama")) r.add(L"ollama のコマンド", *cli);
  else r.add(L"ollama のコマンド", L"PATH に無い（nem は接続先へ直接つなぐので、無くても使える）");
  const bool selected = settings.provider() == ai::Provider::Ollama;
  r.lines.push_back(connectionLine(host, selected ? settings.model(ai::Provider::Ollama) : std::wstring()));
  ai::UrlParts parts;
  if (!ai::parseUrl(host, parts)) {
    r.state = ToolState::Missing;
    r.fixes.push_back(L"llm.ollama.host か OLLAMA_HOST を http://<ホスト>:<ポート> の形にする");
  } else {
    r.state = isLoopbackHost(parts.host) ? ToolState::Ok : ToolState::Unchecked;  // ローカルは裏の調べの結果で悪くなる
  }
  return r;
}

ToolReport probeKeys(Editor&, const std::wstring&) {
  ToolReport r;
  int found = 0, total = 0;
  for (const ai::Provider p : {ai::Provider::Anthropic, ai::Provider::OpenAI, ai::Provider::Gemini, ai::Provider::Grok}) {
    ++total;
    const std::wstring source = keySource(p);
    if (!source.empty()) ++found;
    r.add(ai::providerName(p) + L" の API キー", source.empty() ? keyMissingText(p) : L"設定されている（" + source + L"）");
  }
  r.add(L"接続", L"確かめない（クラウドの API は呼ばない。鍵の値は表示しない）");
  r.state = found == total ? ToolState::Ok : (found ? ToolState::Partial : ToolState::Missing);
  if (!credentialsAllowed() && found < total) r.state = ToolState::Unchecked;
  if (found < total)
    r.fixes.push_back(L"使う提供元の鍵だけでよい。M-x llm-set-api-key（資格情報マネージャーに保存）か、上の環境変数を設定して nem を起こし直す");
  return r;
}

// ---------------------------------------------------------------- H-D9 外からの口
ToolReport probeRemote(Editor& ed, const std::wstring&) {
  ToolReport r;
  const std::wstring dir = exeDirectory();
  bool mcp = false, agent = false;
  for (const wchar_t* name : {L"nem-mcp.exe", L"nem-agent.exe"}) {
    std::optional<std::wstring> path;
    if (fileExists(dir + L"\\" + name)) path = dir + L"\\" + name;
    else path = findProgram(name);
    r.add(name, path ? *path : std::wstring(L"見つかりません（nem の exe と同じ場所と PATH）"));
    (std::wstring(name) == L"nem-mcp.exe" ? mcp : agent) = path.has_value();
  }
  const std::wstring socket = ed.remoteStatus ? ed.remoteStatus() : std::wstring();
  const bool open = !socket.empty();
  r.add(L"この nem の口（nem-mcp がつなぐ先）", open ? L"開いています: " + socket : std::wstring(L"開いていません"));
  optionLine(ed, r, L"remote-enabled", L"。nil なら起動時に口を開かない（変えたら nem を起こし直す）");
  optionLine(ed, r, L"remote-allow-write", L"。nil なら外からは読むだけ");
  r.state = mcp && agent && open ? ToolState::Ok : (!mcp && !agent && !open ? ToolState::Missing : ToolState::Partial);
  if (!mcp || !agent) r.fixes.push_back(L"nem-mcp.exe・nem-agent.exe を nem の exe と同じ場所に置く（install.bat が置く）");
  if (!open) r.fixes.push_back(L"口は起動のときに開く。remote-enabled が t で、ほかの nem が同じ口で受けていないかを確かめて起こし直す（nem-agent は口が無くても使える）");
  return r;
}

}  // namespace

std::vector<ToolEntry> toolEntries(const std::wstring& coreGrepDefault) {
  return {
      {L"grep", L"grep（git grep／findstr）", L"grep、*grep* の g、AI と MCP の grep",
       [coreGrepDefault](Editor& ed, const std::wstring& d) { return probeGrep(ed, d, coreGrepDefault); }},
      {L"shell", L"シェルのコマンド（cmd.exe）", L"shell-command（M-!）、shell-command-on-region（M-|）", probeShell},
      {L"terminal", L"端末（ConPTY とシェル）", L"terminal、shell、shell-command の末尾 &、terminal-*", probeTerminal},
      {L"compile", L"ビルド（compile の既定コマンドと道具）", L"compile、recompile、next-error", probeCompile},
      {L"js-engine", L"WebView2 ランタイム（JavaScript）", L"init.js と built-in の JS（色付け・字下げ・AI の組）、eval-expression、load-file、preview-buffer",
       probeWebView2},
      {L"llm", L"AI の提供元（選択中）", L"llm、ai、llm-select-provider、llm-set-model、llm-list-models", probeProvider},
      {L"ollama", L"ollama（ローカルの LLM）", L"提供元を ollama にした llm、ai", probeOllama},
      {L"llm-keys", L"クラウドの AI の API キー", L"llm-set-api-key、提供元を anthropic・openai・gemini・grok にした llm、ai", probeKeys},
      {L"remote", L"外からの口（nem-mcp・nem-agent）", L"nem-mcp（Claude Code などの MCP）、nem-agent", probeRemote},
  };
}

}  // namespace nem::core::tools
