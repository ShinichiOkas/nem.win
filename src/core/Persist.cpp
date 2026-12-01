// NemCore: 状態の置き場 `%USERPROFILE%\.nem` の実装（files-state.md §1・W-23）。
#include "nem/core/Persist.h"
#include "nem/core/FileIO.h"
#include "nem/Base.h"

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#pragma comment(lib, "advapi32.lib")

namespace nem::core {

namespace {

std::wstring envVar(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetEnvironmentVariableW(name, buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0 || n >= std::size(buf)) return L"";
    return std::wstring(buf, n);
}

// 利用者だけの ACL（0700 相当）: 利用者・SYSTEM・Administrators に完全な権限、継承あり。
// 作れなければ nullptr（ACL なしで作る。ディレクトリ作成を止めない）。
PSECURITY_DESCRIPTOR buildOwnerOnlyDescriptor() {
    // OW = Owner Rights、SY = SYSTEM、BA = Administrators。OI/CI で子へ継承。
    // 既定 DACL の代わりに、所有者だけに絞る: (A;OICI;FA;;;OW) を先に書くと所有者が主語になる。
    // 現在の利用者の SID を直接書くために取り出す。
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return nullptr;
    DWORD need = 0;
    GetTokenInformation(tok, TokenUser, nullptr, 0, &need);
    std::vector<unsigned char> buf(need);
    if (!GetTokenInformation(tok, TokenUser, buf.data(), need, &need)) { CloseHandle(tok); return nullptr; }
    CloseHandle(tok);
    auto* tu = reinterpret_cast<TOKEN_USER*>(buf.data());
    LPWSTR sidStr = nullptr;
    if (!ConvertSidToStringSidW(tu->User.Sid, &sidStr)) return nullptr;
    std::wstring sddl = L"D:PAI(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FA;;;" + std::wstring(sidStr) + L")";
    LocalFree(sidStr);
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr)) return nullptr;
    return sd;
}

} // namespace

// ---- 置き場 ----

std::wstring nemDirectory() {
    std::wstring h = envVar(L"NEM_HOME");
    if (!h.empty()) return absolutePath(h, L"");
    std::wstring home = homeDirectory();
    if (home.empty()) return L"";
    return home + L"\\.nem";
}

bool isSnapshotLaunch() {
    return !envVar(L"NEM_SNAPSHOT").empty();
}

std::wstring stateFileName(StateFile f) {
    switch (f) {
    case StateFile::InitJs: return L"init.js";
    case StateFile::CustomJson: return L"custom.json";
    case StateFile::MacrosJson: return L"macros.json";
    case StateFile::CompileCommandsJson: return L"compile-commands.json";
    case StateFile::HistoryJson: return L"history.json";
    case StateFile::LlmJson: return L"llm.json";
    case StateFile::Socket: return L"nem.sock";
    }
    return L"";
}

std::wstring stateFilePath(StateFile f) {
    return nemDirectory() + L"\\" + stateFileName(f);
}

// ---- ディレクトリ ----

void ensureNemDirectory() {
    const std::wstring dir = nemDirectory();
    if (dir.empty()) throw NemError(L"~/.nem に書けません: USERPROFILE が無い");
    if (isDirectory(dir)) return;
    PSECURITY_DESCRIPTOR sd = buildOwnerOnlyDescriptor();
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    sa.bInheritHandle = FALSE;
    const BOOL ok = CreateDirectoryW(dir.c_str(), sd ? &sa : nullptr);
    const DWORD e = ok ? 0 : GetLastError();
    if (sd) LocalFree(sd);
    if (!ok && e != ERROR_ALREADY_EXISTS) throw NemError(dir + L" に書けません: " + win32ErrorMessage(e));
}

// ---- 読み書き ----

std::optional<std::wstring> readStateText(StateFile f) {
    if (isSnapshotLaunch()) return std::nullopt;
    auto bytes = readFileBytes(stateFilePath(f));
    if (!bytes.has_value()) return std::nullopt;
    // UTF-8 として読む（BOM は読み飛ばす W-20）。
    DecodeResult d = decodeFileBytes(*bytes, Encoding::Utf8);
    return d.text;
}

std::optional<Value> readStateObject(StateFile f, std::vector<std::wstring>* unreadable) {
    std::optional<std::wstring> text;
    try {
        text = readStateText(f);
    } catch (const NemError&) {
        if (unreadable) unreadable->push_back(stateFileName(f));
        return std::nullopt;
    }
    if (!text.has_value()) return std::nullopt; // 無いのは誤りではない
    try {
        Value v = Value::parseJson(*text);
        if (!v.isObject()) {
            if (unreadable) unreadable->push_back(stateFileName(f));
            return std::nullopt;
        }
        return v;
    } catch (const NemError&) {
        if (unreadable) unreadable->push_back(stateFileName(f));
        return std::nullopt;
    }
}

void writeStateText(StateFile f, const std::wstring& text) {
    if (isSnapshotLaunch()) return;
    try {
        ensureNemDirectory();
        FileCoding c; // utf-8・lf・BOM なし
        writeFileAtomic(stateFilePath(f), encodeFileBytes(text, c));
    } catch (const NemError& e) {
        // 文言は「<ファイル名> に書けません: <理由>」に揃える（絶対パスでなくファイル名）
        const std::wstring name = stateFileName(f);
        const std::wstring prefix = stateFilePath(f) + L" に書けません: ";
        if (e.message.compare(0, prefix.size(), prefix) == 0) {
            throw NemError(name + L" に書けません: " + e.message.substr(prefix.size()));
        }
        throw NemError(name + L" に書けません: " + e.message);
    }
}

void writeStateObject(StateFile f, const Value& obj) {
    writeStateText(f, obj.jsonString());
}

void removeStateFile(StateFile f) {
    if (isSnapshotLaunch()) return;
    DeleteFileW(stateFilePath(f).c_str());
}

} // namespace nem::core
