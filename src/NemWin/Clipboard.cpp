// NemWin: クリップボードの実装。Clipboard.h を参照。
//   ビルド・実機は未確認（この PC に Build Tools が無い）。
#include "Clipboard.h"

#include <cstring>

namespace nem::win {

std::wstring toClipboardText(std::wstring_view text) {
    std::wstring out;
    out.reserve(text.size() + text.size() / 16);
    for (size_t i = 0; i < text.size(); ++i) {
        wchar_t ch = text[i];
        if (ch == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') {
            // すでに CRLF: そのまま写す（二重にしない）
            out += L"\r\n";
            ++i;
            continue;
        }
        if (ch == L'\n') { out += L"\r\n"; continue; }
        out += ch;
    }
    return out;
}

std::wstring fromClipboardText(std::wstring_view text) {
    std::wstring out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        wchar_t ch = text[i];
        if (ch == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') {
            out += L'\n';
            ++i;
            continue;
        }
        out += ch;   // 単独の CR はそのまま
    }
    return out;
}

namespace {

// OpenClipboard は他のアプリが握っていると失敗する。短く何度か試す。
bool openClipboardRetry(HWND owner) {
    for (int i = 0; i < 5; ++i) {
        if (OpenClipboard(owner)) return true;
        Sleep(5);
    }
    return false;
}

} // namespace

bool ClipboardBridge::writeText(std::wstring_view text) {
    std::wstring crlf = toClipboardText(text);
    size_t bytes = (crlf.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem) return false;
    void* p = GlobalLock(mem);
    if (!p) { GlobalFree(mem); return false; }
    std::memcpy(p, crlf.c_str(), bytes);
    GlobalUnlock(mem);

    if (!openClipboardRetry(owner_)) { GlobalFree(mem); return false; }
    bool ok = false;
    if (EmptyClipboard()) {
        if (SetClipboardData(CF_UNICODETEXT, mem) != nullptr) {
            ok = true;   // 所有権はクリップボードへ移る（GlobalFree しない）
            mem = nullptr;
        }
    }
    CloseClipboard();
    if (mem) GlobalFree(mem);
    return ok;
}

std::optional<std::wstring> ClipboardBridge::readText() {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return std::nullopt;
    if (!openClipboardRetry(owner_)) return std::nullopt;
    std::optional<std::wstring> result;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h));
        if (p) {
            // NUL 終端まで。GlobalSize を上限にする（終端が無い行儀の悪い書き手に備える）。
            size_t maxChars = GlobalSize(h) / sizeof(wchar_t);
            size_t n = 0;
            while (n < maxChars && p[n] != L'\0') ++n;
            result = fromClipboardText(std::wstring_view(p, n));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return result;
}

void ClipboardBridge::onKill(std::wstring_view killed) {
    if (killed.empty()) return;
    if (writeText(killed)) {
        lastSynced_.assign(killed.begin(), killed.end());
        haveSynced_ = true;
    }
}

bool ClipboardBridge::beforeYank(const std::function<void(const std::wstring&)>& push) {
    std::optional<std::wstring> text = readText();
    if (!text || text->empty()) return false;
    if (haveSynced_ && *text == lastSynced_) return false;
    lastSynced_ = *text;
    haveSynced_ = true;
    if (push) push(*text);
    return true;
}

} // namespace nem::win
