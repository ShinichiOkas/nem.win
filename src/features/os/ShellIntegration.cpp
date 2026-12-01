// エクスプローラーとタスクバーの連携（ShellIntegration.h）。登録の名前（ProgID・AppUserModelID・Applications\nem.exe）は作り直し前の nem.win と同じ。
#include "ShellIntegration.h"

#include <windows.h>
#include <shlobj.h>

#include "nem/core/FileIO.h"

namespace nem::os {

namespace {

constexpr wchar_t kAppUserModelId[] = L"nem.win";
constexpr wchar_t kProgId[] = L"nem.win.file";
constexpr wchar_t kExeName[] = L"nem.exe";
constexpr const wchar_t* kExtensions[] = {L".c", L".h", L".cpp", L".java", L".js", L".swift", L".md", L".txt"};

std::wstring env(const wchar_t* name) {
  wchar_t buf[2048];
  const DWORD n = GetEnvironmentVariableW(name, buf, ARRAYSIZE(buf));
  return (n > 0 && n < ARRAYSIZE(buf)) ? std::wstring(buf, n) : std::wstring();
}

std::wstring classes(const std::wstring& key) { return L"Software\\Classes\\" + key; }

// shell\open\command が、どこかに置いた nem.exe を指すか（"…\nem.exe" "%1"。名前が nem.exe で終わるだけの別の exe は数えない）
bool commandIsOurs(const std::wstring& command) { return command.find(std::wstring(L"\\") + kExeName + L"\"") != std::wstring::npos; }

bool readValue(const std::wstring& key, const std::wstring& name, std::wstring& out) {
  DWORD size = 0;
  const std::wstring full = classes(key);
  const wchar_t* valueName = name.empty() ? nullptr : name.c_str();
  if (RegGetValueW(HKEY_CURRENT_USER, full.c_str(), valueName, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS) return false;
  std::wstring buf(size / sizeof(wchar_t) + 1, L'\0');
  size = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
  if (RegGetValueW(HKEY_CURRENT_USER, full.c_str(), valueName, RRF_RT_REG_SZ, nullptr, buf.data(), &size) != ERROR_SUCCESS) return false;
  out = buf.c_str();
  return true;
}

bool writeValue(const RegistryValue& v) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, classes(v.key).c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key,
                      nullptr) != ERROR_SUCCESS)
    return false;
  const LSTATUS st = RegSetValueExW(key, v.name.empty() ? nullptr : v.name.c_str(), 0, REG_SZ,
                                    reinterpret_cast<const BYTE*>(v.data.c_str()), static_cast<DWORD>((v.data.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(key);
  return st == ERROR_SUCCESS;
}

void applyRegistration(const std::wstring& exePath) {
  // nemac: は、nem.exe でない exe が持っていれば取らない
  std::wstring owner;
  const bool schemeTaken = readValue(L"nemac\\shell\\open\\command", L"", owner) && !commandIsOurs(owner);
  bool changed = false;
  for (const auto& v : registrationPlan(exePath)) {
    if (schemeTaken && v.key.rfind(L"nemac", 0) == 0) continue;
    std::wstring current;
    if (readValue(v.key, v.name, current) && current == v.data) continue;
    if (writeValue(v)) changed = true;
  }
  if (changed) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

void dumpPlan(const std::wstring& path, const std::wstring& exePath) {
  std::wstring out = L"AppUserModelID = " + std::wstring(kAppUserModelId) + L"\n";
  for (const auto& v : registrationPlan(exePath))
    out += L"HKCU\\" + classes(v.key) + L" [" + (v.name.empty() ? L"(Default)" : v.name) + L"] = " + v.data + L"\n";
  out += L"recent files: SHAddToRecentDocs on every file opened (jump list \"recent\")\n";
  const std::string u8 = wideToUtf8(out);
  try {
    core::writeFileAtomic(core::absolutePath(path, L""), std::vector<unsigned char>(u8.begin(), u8.end()));
  } catch (const NemError&) {
  }
}

}  // namespace

std::vector<RemovalStep> removalPlan() {
  using Kind = RemovalStep::Kind;
  std::vector<RemovalStep> v;
  for (const wchar_t* ext : kExtensions) v.push_back({Kind::Value, std::wstring(ext) + L"\\OpenWithProgids", kProgId});
  v.push_back({Kind::Tree, kProgId, L""});
  v.push_back({Kind::Tree, std::wstring(L"Applications\\") + kExeName, L""});
  v.push_back({Kind::Tree, L"*\\shell\\nem", L""});
  v.push_back({Kind::Tree, L"Directory\\shell\\nem", L""});
  v.push_back({Kind::Tree, std::wstring(L"AppUserModelId\\") + kAppUserModelId, L""});
  v.push_back({Kind::TreeIfCommandIsOurs, L"nemac", L""});
  return v;
}

int unregisterShell() {
  if (const std::wstring dump = env(L"NEM_SHELL_REGISTER_DUMP"); !dump.empty()) {
    std::wstring out;
    for (const auto& s : removalPlan()) {
      if (s.kind == RemovalStep::Kind::Value) out += L"delete value HKCU\\" + classes(s.key) + L" [" + s.name + L"]\n";
      else if (s.kind == RemovalStep::Kind::Tree) out += L"delete key HKCU\\" + classes(s.key) + L"\n";
      else out += L"delete key HKCU\\" + classes(s.key) + L" (only if its command is nem.exe)\n";
    }
    out += L"jump list: remove the recent items of AppUserModelID " + std::wstring(kAppUserModelId) + L"\n";
    const std::string u8 = wideToUtf8(out);
    try {
      core::writeFileAtomic(core::absolutePath(dump, L""), std::vector<unsigned char>(u8.begin(), u8.end()));
    } catch (const NemError&) {
      return 1;
    }
    return 0;
  }
  if (!env(L"NEM_NO_SHELL_REGISTER").empty()) return 2;
  bool failed = false;
  auto check = [&failed](LSTATUS st) {
    if (st != ERROR_SUCCESS && st != ERROR_FILE_NOT_FOUND && st != ERROR_PATH_NOT_FOUND) failed = true;
  };
  for (const auto& s : removalPlan()) {
    const std::wstring key = classes(s.key);
    if (s.kind == RemovalStep::Kind::Value) {
      check(RegDeleteKeyValueW(HKEY_CURRENT_USER, key.c_str(), s.name.c_str()));
      continue;
    }
    if (s.kind == RemovalStep::Kind::TreeIfCommandIsOurs) {
      std::wstring command;
      if (!readValue(s.key + L"\\shell\\open\\command", L"", command) || !commandIsOurs(command)) continue;
    }
    check(RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str()));
  }
  // nem のジャンプリストの「最近」だけを消す（SHAddToRecentDocs に空を渡すと全部消えるので使わない）
  if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
    IApplicationDestinations* destinations = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ApplicationDestinations, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&destinations)))) {
      if (SUCCEEDED(destinations->SetAppID(kAppUserModelId))) destinations->RemoveAllDestinations();
      destinations->Release();
    }
    CoUninitialize();
  }
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  return failed ? 1 : 0;
}

std::vector<RegistryValue> registrationPlan(const std::wstring& exePath) {
  const std::wstring open = L"\"" + exePath + L"\" \"%1\"";
  const std::wstring icon = L"\"" + exePath + L"\",0";
  const std::wstring app = std::wstring(L"Applications\\") + kExeName;
  std::vector<RegistryValue> v = {
      {kProgId, L"", L"nem テキスト"},
      {kProgId, L"AppUserModelID", kAppUserModelId},
      {std::wstring(kProgId) + L"\\DefaultIcon", L"", icon},
      {std::wstring(kProgId) + L"\\shell\\open\\command", L"", open},
      // 「プログラムから開く」の一覧
      {app, L"FriendlyAppName", L"nem"},
      {app + L"\\shell\\open\\command", L"", open},
      // パッケージ ID の無い exe の通知（トースト）は、この登録の名前で出る
      {std::wstring(L"AppUserModelId\\") + kAppUserModelId, L"DisplayName", L"nem"},
  };
  for (const wchar_t* ext : kExtensions) {  // 既定のアプリは奪わない（候補に足すだけ）
    v.push_back({std::wstring(ext) + L"\\OpenWithProgids", kProgId, L""});
    v.push_back({app + L"\\SupportedTypes", ext, L""});
  }
  // 右クリックの「nem で開く」（ファイル・フォルダー。フォルダーは Dired）
  for (const wchar_t* target : {L"*", L"Directory"}) {
    const std::wstring verb = std::wstring(target) + L"\\shell\\nem";
    v.push_back({verb, L"", L"nem で開く"});
    v.push_back({verb, L"Icon", icon});
    v.push_back({verb + L"\\command", L"", open});
  }
  // URL スキーム nemac:（開くだけ・files-state §4.3）
  v.push_back({L"nemac", L"", L"URL:nem"});
  v.push_back({L"nemac", L"URL Protocol", L""});
  v.push_back({L"nemac\\DefaultIcon", L"", icon});
  v.push_back({L"nemac\\shell\\open\\command", L"", open});
  return v;
}

void startShellIntegration(const std::wstring& exeDirectory, const std::wstring& exePath, bool testShape) {
  if (const std::wstring dump = env(L"NEM_SHELL_REGISTER_DUMP"); !dump.empty()) {
    dumpPlan(dump, exePath);
    return;
  }
  if (testShape || !env(L"NEM_NO_SHELL_REGISTER").empty()) return;
  const bool chosen = env(L"NEM_SHELL_REGISTER") == L"1" ||
                      GetFileAttributesW((exeDirectory + L"\\nem.register").c_str()) != INVALID_FILE_ATTRIBUTES;
  if (!chosen) return;
  SetCurrentProcessExplicitAppUserModelID(kAppUserModelId);
  applyRegistration(exePath);
  core::fileEvents().opened = [](const std::wstring& path) { SHAddToRecentDocs(SHARD_PATHW, path.c_str()); };
}

}  // namespace nem::os
