// NemWin: OS のクリップボードとキルリングの橋（W-20・concepts.md §5.3）。
//   - 形式は CF_UNICODETEXT だけ。書くときは LF → CRLF、読むときは CRLF → LF（Windows の他のアプリと行末を揃える）。
//   - キル（kill-line など）が起きるたびに、キルリングの先頭をクリップボードへ書く → onKill(text)。
//   - ヤンクの前にクリップボードを読み、空でなく・最後に書いた／読んだ文字列と違えばキルリングへ足す → beforeYank(push)。
//     足した文字列は覚えておく（同じ物を何度も足さない）。
//
// main.cpp への配線（別の役が触るのでここに書くだけ）:
//   1. App に `nem::win::ClipboardBridge clipboard;` を持たせる（hwnd は init で渡す。OpenClipboard の所有者）。
//   2. キルリングに積む処理の直後に `app.clipboard.onKill(killRing.front())`。
//   3. yank／yank-pop の直前に `app.clipboard.beforeYank([&](const std::wstring& s){ killRing.push(s); })`。
#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace nem::win {

// 行末の変換（純粋な計算。窓無しで検査できる）。
std::wstring toClipboardText(std::wstring_view text);    // LF → CRLF（すでに CRLF の所は二重にしない）
std::wstring fromClipboardText(std::wstring_view text);  // CRLF → LF（単独の CR はそのまま）

class ClipboardBridge {
public:
    void init(HWND owner) { owner_ = owner; }

    // CF_UNICODETEXT を書く／読む。失敗（他のアプリが開いている等）なら false／nullopt。
    bool writeText(std::wstring_view text);
    std::optional<std::wstring> readText();

    // キルのたびに呼ぶ: キルリングの先頭をクリップボードへ。
    void onKill(std::wstring_view killed);

    // ヤンクの前に呼ぶ: クリップボードが空でなく、最後に書いた／読んだ物と違えば push で足して true。
    bool beforeYank(const std::function<void(const std::wstring&)>& push);

    const std::wstring& lastSynced() const { return lastSynced_; }

private:
    HWND owner_ = nullptr;
    std::wstring lastSynced_;   // 最後にクリップボードと行き来した文字列（LF 形）
    bool haveSynced_ = false;
};

} // namespace nem::win
