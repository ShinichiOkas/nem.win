// 外部の実行ファイルの見つけ方・版（W-28）。main の src/NemCore/ExternalPrograms.cpp の載せ替え。
#include <windows.h>

#include <algorithm>
#include <cwctype>

#include "../compile/NativeGrep.h"
#include "../terminal/ProcessRunner.h"
#include "ExternalTools.h"

namespace nem::core::tools {
namespace {

std::wstring envValue(const wchar_t* name) {
  const DWORD need = GetEnvironmentVariableW(name, nullptr, 0);
  if (need == 0) return L"";
  std::wstring v(need, L'\0');
  const DWORD n = GetEnvironmentVariableW(name, v.data(), need);
  v.resize(n < need ? n : 0);
  return v;
}

std::wstring lowerCase(std::wstring s) {
  for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
  return s;
}

std::vector<std::wstring> splitList(const std::wstring& s) {
  std::vector<std::wstring> out;
  std::wstring cur;
  bool quoted = false;
  for (wchar_t c : s) {
    if (c == L'"') {
      quoted = !quoted;
      continue;
    }
    if (c == L';' && !quoted) {
      if (!cur.empty()) out.push_back(cur);
      cur.clear();
      continue;
    }
    cur += c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

bool isFile(const std::wstring& path) {
  const DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool isAbsolute(const std::wstring& p) {
  return (p.size() >= 3 && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) || (p.size() >= 2 && p[0] == L'\\' && p[1] == L'\\');
}

std::wstring join(const std::wstring& dir, const std::wstring& name) {
  if (dir.empty()) return name;
  return dir.back() == L'\\' || dir.back() == L'/' ? dir + name : dir + L"\\" + name;
}

std::wstring fullPath(const std::wstring& p) {
  wchar_t buf[MAX_PATH * 4];
  const DWORD n = GetFullPathNameW(p.c_str(), static_cast<DWORD>(std::size(buf)), buf, nullptr);
  return n > 0 && n < std::size(buf) ? std::wstring(buf, n) : p;
}

std::optional<std::wstring> tryBase(const std::wstring& base, const std::vector<std::wstring>& extensions) {
  const size_t slash = base.find_last_of(L'\\');
  const size_t dot = base.find_last_of(L'.');
  if (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash) && isFile(base)) return fullPath(base);
  for (const std::wstring& e : extensions)
    if (isFile(base + e)) return fullPath(base + e);
  return std::nullopt;
}

bool isCmdBuiltin(const std::wstring& word) {
  static const wchar_t* const names[] = {
      L"assoc", L"break", L"call",   L"cd",     L"chcp",   L"chdir", L"cls",    L"color",    L"copy",   L"date",
      L"del",   L"dir",   L"echo",   L"endlocal", L"erase", L"exit",  L"for",    L"ftype",    L"goto",   L"if",
      L"md",    L"mkdir", L"mklink", L"move",   L"path",   L"pause", L"popd",   L"prompt",   L"pushd",  L"rd",
      L"rem",   L"ren",   L"rename", L"rmdir",  L"set",    L"setlocal", L"shift", L"start",  L"time",   L"title",
      L"type",  L"ver",   L"verify", L"vol"};
  const std::wstring head = word.substr(0, word.find_first_of(L"/.:,;="));
  for (const wchar_t* n : names)
    if (head == n) return true;
  return false;
}

std::wstring baseNameLower(const std::wstring& path) { return lowerCase(path.substr(path.find_last_of(L"\\/") + 1)); }

// "cd …"・"pushd …" の後に居るディレクトリ。素の道だけを読み、分からなければ空（nullopt）
std::optional<std::wstring> changedDirectory(const std::wstring& part, const std::wstring& verb, const std::wstring& current) {
  size_t i = lowerCase(part).find(verb);
  if (i == std::wstring::npos) return std::nullopt;
  std::wstring rest = part.substr(i + verb.size());
  auto trimSpaces = [](std::wstring& s) {
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    while (!s.empty() && iswspace(s.back())) s.pop_back();
  };
  trimSpaces(rest);
  bool drive = verb == L"pushd";  // cd は /d が無いと別のドライブへ移らない
  if (lowerCase(rest).starts_with(L"/d")) {
    drive = true;
    rest.erase(0, 2);
    trimSpaces(rest);
  }
  if (rest.size() >= 2 && rest.front() == L'"' && rest.back() == L'"') rest = rest.substr(1, rest.size() - 2);
  if (rest.empty()) return current;  // 場所を出すだけ
  if (rest.front() == L'/' || rest.find_first_of(L"\"%!^*?<>()") != std::wstring::npos || current.size() < 2) return std::nullopt;
  std::replace(rest.begin(), rest.end(), L'/', L'\\');
  std::wstring target;
  if (isAbsolute(rest)) target = rest;
  else if (rest.size() >= 2 && rest[1] == L':') return std::nullopt;
  else if (rest.front() == L'\\') target = current.substr(0, 2) + rest;
  else target = join(current, rest);
  target = fullPath(target);
  const DWORD a = GetFileAttributesW(target.c_str());
  if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return std::nullopt;
  if (!drive && towlower(target[0]) != towlower(current[0])) return current;
  return target;
}

// 版を尋ねても利用者の外へ出ない（通信・取り寄せをしない）と分かっている道具と、その引数。
const wchar_t* versionArgument(const std::wstring& exeName) {
  if (exeName == L"go.exe") return L"version";
  for (const wchar_t* n : {L"git.exe", L"rg.exe", L"cmake.exe", L"cargo.exe", L"make.exe", L"swift.exe", L"gmake.exe"})
    if (exeName == n) return L"--version";
  return nullptr;
}

std::wstring fileVersion(const std::wstring& path) {
  DWORD ignored = 0;
  const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
  if (size == 0) return L"";
  std::vector<unsigned char> data(size);
  if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return L"";
  VS_FIXEDFILEINFO* info = nullptr;
  UINT length = 0;
  if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<LPVOID*>(&info), &length) || !info || length < sizeof(*info)) return L"";
  if (info->dwFileVersionMS == 0 && info->dwFileVersionLS == 0) return L"";
  return std::to_wstring(HIWORD(info->dwFileVersionMS)) + L"." + std::to_wstring(LOWORD(info->dwFileVersionMS)) + L"." +
         std::to_wstring(HIWORD(info->dwFileVersionLS)) + L"." + std::to_wstring(LOWORD(info->dwFileVersionLS));
}

}  // namespace

std::optional<std::wstring> findProgram(const std::wstring& nameIn, const std::wstring& directory) {
  std::wstring name = nameIn;
  std::replace(name.begin(), name.end(), L'/', L'\\');
  if (name.empty()) return std::nullopt;
  std::wstring pathExt = envValue(L"PATHEXT");
  if (pathExt.empty()) pathExt = L".COM;.EXE;.BAT;.CMD";
  const std::vector<std::wstring> extensions = splitList(lowerCase(pathExt));
  if (name.find(L'\\') != std::wstring::npos || name.find(L':') != std::wstring::npos)
    return tryBase(isAbsolute(name) || directory.empty() ? name : join(directory, name), extensions);
  if (!directory.empty())
    if (auto found = tryBase(join(directory, name), extensions)) return found;
  for (const std::wstring& entry : splitList(envValue(L"PATH"))) {
    if (!isAbsolute(entry)) continue;
    if (auto found = tryBase(join(entry, name), extensions)) return found;
  }
  return std::nullopt;
}

std::wstring firstCommandWord(const std::wstring& line) {
  size_t i = 0;
  while (i < line.size() && (iswspace(line[i]) || line[i] == L'@' || line[i] == L'(')) ++i;
  if (i >= line.size()) return L"";
  if (line[i] == L'"') {
    const size_t end = line.find(L'"', i + 1);
    return line.substr(i + 1, end == std::wstring::npos ? std::wstring::npos : end - i - 1);
  }
  size_t e = i;
  while (e < line.size() && !iswspace(line[e]) && std::wstring(L"&|<>()\"").find(line[e]) == std::wstring::npos) ++e;
  return line.substr(i, e - i);
}

std::optional<std::wstring> missingProgram(const std::wstring& commandLine, const std::wstring& directory) {
  // 標準の grep が無い OS: grep の命令は nem 自身の grep が走らせる（NativeGrep.h）ので、無いと言わない
  if (nem::proc::GrepPlan plan; nem::proc::parseGrepCommand(commandLine, plan) && !nem::proc::grepOnPath()) return std::nullopt;
  // cmd の連結（&& || & |）は区切りごとの先頭の語を順に見る。引用の中・^ の直後・向け直しの >& は区切りでない
  std::vector<std::wstring> parts(1);
  bool quoted = false;
  for (size_t i = 0; i < commandLine.size(); ++i) {
    const wchar_t c = commandLine[i];
    if (c == L'"') quoted = !quoted;
    const bool redirect = i > 0 && (commandLine[i - 1] == L'>' || commandLine[i - 1] == L'<');
    if (!quoted && c == L'^' && i + 1 < commandLine.size()) {
      parts.back() += c;
      parts.back() += commandLine[++i];
    } else if (!quoted && (c == L'&' || c == L'|') && !(c == L'&' && redirect)) {
      if (!parts.back().empty()) parts.emplace_back();
    } else {
      parts.back() += c;
    }
  }
  // cd・pushd の行き先を追い、そこの道具も探す。行き先が分からなくなった後は「無い」と言わない
  std::wstring current = directory;
  bool known = true;
  for (const std::wstring& part : parts) {
    const std::wstring word = firstCommandWord(part);
    if (word.empty()) continue;
    if (word.find_first_of(L"%!^*?") != std::wstring::npos) return std::nullopt;
    const std::wstring lower = lowerCase(word);
    if (lower == L"set" || lower == L"path" || lower == L"call") return std::nullopt;  // この後は PATH が変わりうる
    if (lower == L"cd" || lower == L"chdir" || lower == L"pushd") {
      if (const auto next = changedDirectory(part, lower, current)) current = *next;
      else known = false;
    } else if (lower == L"popd" || lower.starts_with(L"cd.") || lower.starts_with(L"cd\\") || lower.starts_with(L"cd/")) {
      known = false;
    }
    if (isCmdBuiltin(lower)) continue;
    if (!findProgram(word, current)) {
      if (!known) return std::nullopt;
      return word;
    }
  }
  return std::nullopt;
}

ToolLine programLine(const std::wstring& label, const std::wstring& path) {
  ToolLine line;
  line.label = label;
  const std::wstring name = baseNameLower(path);
  const bool image = name.size() > 4 && (name.ends_with(L".exe") || name.ends_with(L".com"));
  if (image) {
    if (nem::isAppExecutionAlias(path)) {
      line.value = path + L"（アプリの実行エイリアス。版は調べない）";
      return line;
    }
    const std::wstring problem = nem::executableProblem(path);
    if (!problem.empty()) {
      line.value = path + L"（壊れている／この PC で動かない: " + problem + L"。起こさない）";
      line.unusable = true;
      return line;
    }
  }
  const std::wstring version = fileVersion(path);
  if (!version.empty()) {
    line.value = path + L"（版 " + version + L"）";
    return line;
  }
  const wchar_t* argument = versionArgument(name);
  if (!argument || path.find_first_of(L"%\"") != std::wstring::npos) {
    line.value = path;
    return line;
  }
  line.value = path + L"（版を確認中…）";
  line.deferred = [path, argument = std::wstring(argument)]() -> ToolLater {
    wchar_t system[MAX_PATH] = {};
    GetSystemDirectoryW(system, MAX_PATH);  // 利用者のプロジェクトの設定に引かれない場所で走らせる
    nem::EnvPairs env = nem::toolEnv();
    env.emplace_back(L"GOTOOLCHAIN", L"local");     // go: 別の版を取り寄せない
    env.emplace_back(L"RUSTUP_AUTO_INSTALL", L"0");  // rustup: 道具の組を取り寄せない
    const nem::ProcessResult r = nem::runProgram(path, argument, system, 5, env);
    if (!r.error.empty()) return ToolLater{path + L"（版を取れません: " + r.error + L"）", ToolState::Partial, {}};
    std::wstring first = r.output.substr(0, r.output.find(L'\n'));
    if (first.size() > 80) first = first.substr(0, 80) + L"…";
    ToolLater later;
    if (r.timedOut) later.value = path + L"（版を取れません: 5 秒で時間切れ）";
    else if (r.status != 0 || first.empty())
      later.value = path + L"（版を取れません: 終了コード " + std::to_wstring(r.status) + (first.empty() ? L"" : L"・" + first) + L"）";
    else later.value = path + L"（" + first + L"）";
    if (r.timedOut || r.status != 0) later.state = ToolState::Partial;
    return later;
  };
  return line;
}

}  // namespace nem::core::tools

namespace nem::core {

std::wstring missingToolNote(const std::wstring& commandLine, const std::wstring& directory) {
  const auto missing = tools::missingProgram(commandLine, directory);
  if (!missing) return L"";
  return *missing + L" が見つかりません（PATH）。M-x customize-external-tools";
}

}  // namespace nem::core
