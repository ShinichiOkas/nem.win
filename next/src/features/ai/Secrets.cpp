// NemAssist: 資格情報マネージャーの読み書き（ai.md §2.3）。
#include "Secrets.h"

#include <windows.h>
#include <wincred.h>

#include <map>
#include <mutex>

namespace nem::assist {

namespace {

// 試験の形の鍵（資格情報マネージャーの代わり）
std::mutex testKeysMutex;
std::map<std::wstring, std::string> testKeys;

} // namespace

std::optional<std::wstring> testAiEndpoint() {
    if (!environmentVariable(L"NEM_HOME")) return std::nullopt;
    return environmentVariable(L"NEM_TEST_AI_ENDPOINT");
}

std::optional<std::wstring> environmentVariable(const std::wstring& name) {
    DWORD n = GetEnvironmentVariableW(name.c_str(), nullptr, 0);
    if (n == 0) return std::nullopt;
    std::wstring buf(n, L'\0');
    DWORD got = GetEnvironmentVariableW(name.c_str(), buf.data(), n);
    if (got == 0 || got >= n) return std::nullopt;
    buf.resize(got);
    if (buf.empty()) return std::nullopt;
    return buf;
}

std::optional<std::string> Secrets::read(const std::wstring& provider) const {
    PCREDENTIALW cred = nullptr;
    const std::wstring target = targetName(provider);
    if (testAiEndpoint()) {
        std::lock_guard<std::mutex> g(testKeysMutex);
        auto it = testKeys.find(target);
        if (it == testKeys.end()) return std::nullopt;
        return it->second;
    }
    if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred)) return std::nullopt;
    std::string key;
    if (cred->CredentialBlob && cred->CredentialBlobSize > 0) {
        key.assign(reinterpret_cast<const char*>(cred->CredentialBlob), cred->CredentialBlobSize);
    }
    CredFree(cred);
    if (key.empty()) return std::nullopt;
    return key;
}

bool Secrets::write(const std::wstring& provider, const std::string& keyUtf8) const {
    if (keyUtf8.empty()) return erase(provider);
    const std::wstring target = targetName(provider);
    if (testAiEndpoint()) {
        std::lock_guard<std::mutex> g(testKeysMutex);
        testKeys[target] = keyUtf8;
        return true;
    }
    std::wstring user = provider;
    std::wstring comment = L"nem LLM API key (" + provider + L")";
    CREDENTIALW cred{};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR>(target.c_str());
    cred.UserName = const_cast<LPWSTR>(user.c_str());
    cred.Comment = const_cast<LPWSTR>(comment.c_str());
    cred.CredentialBlobSize = static_cast<DWORD>(keyUtf8.size());
    cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(keyUtf8.data()));
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    return CredWriteW(&cred, 0) != FALSE;
}

bool Secrets::erase(const std::wstring& provider) const {
    const std::wstring target = targetName(provider);
    if (testAiEndpoint()) {
        std::lock_guard<std::mutex> g(testKeysMutex);
        testKeys.erase(target);
        return true;
    }
    if (CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0)) return true;
    return GetLastError() == ERROR_NOT_FOUND;
}

std::optional<std::string> Secrets::apiKey(const std::wstring& provider, const std::vector<std::wstring>& envNames) const {
    if (auto k = read(provider)) return k;
    for (const auto& e : envNames) {
        if (auto v = environmentVariable(e)) {
            // UTF-16 -> UTF-8
            int n = WideCharToMultiByte(CP_UTF8, 0, v->c_str(), -1, nullptr, 0, nullptr, nullptr);
            if (n <= 1) continue;
            std::string out(static_cast<size_t>(n - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, v->c_str(), -1, out.data(), n, nullptr, nullptr);
            if (!out.empty()) return out;
        }
    }
    return std::nullopt;
}

} // namespace nem::assist
