// M-x version（nem.win の追加。docs/decisions.md の W-34。nem.mac には無い）: 動いている実行ファイルの版と、
// 起動した後に同じ場所の実行ファイルが置き換えられていないかを出す。置かれた物は実行せず、版の情報のリソースだけを読む。
// 分かるのは「起動した場所に置かれている版」まで。それより後に作られた版は分からないので、最新とは言わない。
#include <windows.h>

#include <cstddef>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "build_info.h"
#include "nem/core/Editor.h"
#include "nem/core/VersionText.h"
#include "nem_version.h"

namespace nem::core {

namespace {

#define NEM_WIDE2(s) L##s
#define NEM_WIDE(s) NEM_WIDE2(s)

struct BuildStamp {
  std::wstring version;  // 根の version.txt の番号 "0.1.1"
  std::wstring spec;     // 準拠している共通仕様の版（docs/spec/VERSION）"0.1.1"。仕様の版を持たない旧い版は空
  std::wstring commit;  // "7f92415"・"7f92415-dirty"・"unknown"
  std::wstring time;    // "2026-12-02 10:11:12"（ビルドした PC の時刻）
};

// 起動した時の場所（実行中に名前を変えて退けられても、元の場所のまま返る）
std::wstring runningExePath() {
  std::wstring buf(32768, L'\0');
  const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  buf.resize(n);
  return buf;
}

// ---- ディスクのファイルから版の情報を読む
// GetFileVersionInfo は使わない: 自分の起動した場所を渡すと、置き換えた後も読み込み済みの自分の版を返す（scripts\version-test.ps1 で確認）。
// ファイルのバイトを読み、PE のリソースの RT_VERSION を取り出して VerQueryValueW に渡す。実行もローダーへの読み込みもしない。

// 置き換え（名前の変更・削除・上書き）の邪魔をしないで全部読む
std::optional<std::vector<unsigned char>> readWhole(const std::wstring& path) {
  const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return std::nullopt;
  std::optional<std::vector<unsigned char>> bytes;
  LARGE_INTEGER size{};
  if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= 256 * 1024 * 1024) {
    std::vector<unsigned char> data(static_cast<std::size_t>(size.QuadPart));
    DWORD got = 0;
    if (ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &got, nullptr) && got == data.size()) bytes = std::move(data);
  }
  CloseHandle(file);
  return bytes;
}

template <class T>
bool readAt(const std::vector<unsigned char>& file, std::size_t at, T& out) {
  if (at > file.size() || file.size() - at < sizeof(T)) return false;
  std::memcpy(&out, file.data() + at, sizeof(T));
  return true;
}

// x64 の PE の版のリソース（VS_VERSIONINFO のバイト列）。形が違う・途中で切れているなら nullopt
std::optional<std::vector<unsigned char>> versionResource(const std::vector<unsigned char>& file) {
  IMAGE_DOS_HEADER dos{};
  if (!readAt(file, 0, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0) return std::nullopt;
  const std::size_t ntAt = static_cast<std::size_t>(dos.e_lfanew);
  IMAGE_NT_HEADERS64 nt{};
  if (!readAt(file, ntAt, nt) || nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
      nt.OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_RESOURCE)
    return std::nullopt;
  const std::size_t sectionsAt = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
  auto offsetOf = [&](DWORD rva) -> std::optional<std::size_t> {
    for (WORD i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
      IMAGE_SECTION_HEADER section{};
      if (!readAt(file, sectionsAt + i * sizeof(section), section)) break;
      if (rva >= section.VirtualAddress && rva - section.VirtualAddress < section.SizeOfRawData)
        return static_cast<std::size_t>(section.PointerToRawData) + (rva - section.VirtualAddress);
    }
    return std::nullopt;
  };
  const auto root = offsetOf(nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_RESOURCE].VirtualAddress);
  if (!root) return std::nullopt;
  // 木は 種類 → 名前 → 言語 の 3 段。種類は RT_VERSION、下の 2 段は最初の物
  DWORD at = 0;
  for (int level = 0; level < 3; ++level) {
    IMAGE_RESOURCE_DIRECTORY directory{};
    if (!readAt(file, *root + at, directory)) return std::nullopt;
    const int count = directory.NumberOfNamedEntries + directory.NumberOfIdEntries;
    bool found = false;
    for (int i = 0; i < count && !found; ++i) {
      IMAGE_RESOURCE_DIRECTORY_ENTRY entry{};
      if (!readAt(file, *root + at + sizeof(directory) + static_cast<std::size_t>(i) * sizeof(entry), entry)) return std::nullopt;
      if (level == 0 && (entry.NameIsString || entry.Id != 16)) continue;  // 16 = RT_VERSION
      if ((level < 2) != (entry.DataIsDirectory != 0)) return std::nullopt;
      at = level < 2 ? entry.OffsetToDirectory : entry.OffsetToData;
      found = true;
    }
    if (!found) return std::nullopt;
  }
  IMAGE_RESOURCE_DATA_ENTRY data{};
  if (!readAt(file, *root + at, data) || data.Size == 0) return std::nullopt;
  const auto begin = offsetOf(data.OffsetToData);
  if (!begin || *begin > file.size() || file.size() - *begin < data.Size) return std::nullopt;
  return std::vector<unsigned char>(file.begin() + static_cast<std::ptrdiff_t>(*begin),
                                    file.begin() + static_cast<std::ptrdiff_t>(*begin + data.Size));
}

// その場所に今あるファイルの版の情報。読めなければ nullopt と理由
std::optional<BuildStamp> placedStamp(const std::wstring& path, std::wstring& why) {
  if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
    const DWORD error = GetLastError();
    why = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? L"起動した場所に実行ファイルがありません"
                                                                          : L"起動した場所を調べられません";
    return std::nullopt;
  }
  const auto file = readWhole(path);
  auto data = file ? versionResource(*file) : std::nullopt;
  if (!data) {
    why = L"版の情報を読めません";
    return std::nullopt;
  }
  auto value = [&data](const wchar_t* name) -> std::wstring {
    const std::wstring key = std::wstring(L"\\StringFileInfo\\040904b0\\") + name;
    void* text = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(data->data(), key.c_str(), &text, &length) || !text || length == 0) return L"";
    const std::wstring s(static_cast<const wchar_t*>(text), length);
    return s.substr(0, s.find(L'\0'));
  };
  BuildStamp stamp{value(L"NemVersion"), value(L"NemSpec"), value(L"NemCommit"), value(L"NemBuildTime")};
  if (stamp.version.empty() || stamp.commit.empty() || stamp.time.empty()) {
    why = L"版の番号・commit・日時の情報がありません";
    return std::nullopt;
  }
  return stamp;
}

std::wstring commitText(const std::wstring& commit) {
  if (commit == L"unknown") return L"commit 不明";
  const std::wstring mark = L"-dirty";
  if (commit.size() > mark.size() && commit.compare(commit.size() - mark.size(), mark.size(), mark) == 0)
    return commit.substr(0, commit.size() - mark.size()) + L"（未コミットの変更あり）";
  return commit;
}

// 版の表記: "0.1.3 (spec 0.1.1, 9e8d507, 2026-12-06 13:30)"（features.md §22）。日時は分まで出す（置き換えの検知は仕様の版・秒まで比べる）
std::wstring stampText(const BuildStamp& stamp) {
  return stamp.version + L" (spec " + (stamp.spec.empty() ? L"不明" : stamp.spec) + L", " + commitText(stamp.commit) + L", " + stamp.time.substr(0, 16) + L")";
}

BuildStamp runningStamp() {
  return BuildStamp{NEM_WIDE(NEM_VERSION), NEM_WIDE(NEM_SPEC_VERSION), NEM_WIDE(NEM_BUILD_COMMIT), NEM_WIDE(NEM_BUILD_TIME)};
}

// エコーは 1 行で右が切れるので、版と状態を前に、場所を後ろに置く
std::wstring versionText() {
  const BuildStamp running = runningStamp();
  const std::wstring path = runningExePath();
  const std::wstring own = L"nem " + stampText(running);
  std::wstring why;
  const std::optional<BuildStamp> placed = placedStamp(path, why);
  if (!placed) return own + L"・置かれている版は読めません（" + why + L"） " + path;
  if (placed->version == running.version && placed->spec == running.spec && placed->commit == running.commit && placed->time == running.time) return own + L" 置かれた版と同じ " + path;
  const std::wstring other = L"（" + stampText(*placed) + L"）";
  const std::wstring tail = L" 起動中: " + stampText(running) + L" " + path;
  if (placed->time > running.time) return L"この起動より新しい版が置かれています" + other + L"。閉じて起動し直してください" + tail;
  return L"この起動と違う版（起動中より前のビルド）が置かれています" + other + L"。閉じて起動し直してください" + tail;
}

}  // namespace

std::wstring runningVersionLine() { return L"nem " + stampText(runningStamp()); }

void registerVersion(Editor& ed) {
  Editor* e = &ed;
  Command& c = ed.implement(L"version", [e](const CallContext& call) {
    const std::wstring text = versionText();
    if (call.calledInteractively) e->message(text);
    return Value::string(text);
  });
  c.doc = L"動いている nem の版（版の番号・準拠する共通仕様の版・ビルドした commit と日時・実行ファイルの場所）と、起動の後に同じ場所の実行ファイルが"
          L"置き換えられていないかを出す。置かれている版より後に作られた版があるかは分からない。";
  c.returnType = L"string";
  c.returns = L"版の文面（版の番号・ビルドした commit と日時・実行ファイルの場所・置き換えの有無）";
}

}  // namespace nem::core
