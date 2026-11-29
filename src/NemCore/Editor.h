// NemCore: エディタの状態（concepts.md §2.3〜§2.5・§5・§12、commands.md §5.2）。Win32 の窓・描画に依存しない。
//   バッファの集合・いまのバッファ・kill ring・前置引数・直前のコマンド・エコーのコールバック。
//   CommandRegistry に execute の差し込み（ExecuteHooks）を入れ、Builtins.cpp の本実装はここを通して状態に触る。
#pragma once

#include "NemCore/Buffer.h"
#include "NemCore/Command.h"
#include "NemCore/Keymap.h"

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// 前置引数（concepts.md §12）。C-u = 4、C-u C-u = 16、数字、`-`。
struct PrefixArgument {
    std::optional<long long> value;   // 数（C-u の回数は 4^n）
    bool minusOnly = false;           // `-` だけ（数が続かなければ -1）
    bool digits = false;              // 数字を打ち始めた（C-u 3 → 4 を捨てて 3。続く数字は 10 倍して足す）
    bool present() const { return value.has_value() || minusOnly; }
    long long numeric() const { if (value) return minusOnly ? -*value : *value; return minusOnly ? -1 : 1; }
    void clear() { value.reset(); minusOnly = false; digits = false; }
    void universal() { if (value && !digits) *value *= 4; else value = 4; digits = false; }
    void digit(long long d) { value = digits && value ? *value * 10 + d : d; digits = true; }
    void negative() { minusOnly = !minusOnly; }
};

class Editor {
public:
    Editor();

    // ---- バッファの集合（§2.3〜§2.5） ----
    Buffer& currentBuffer() { return *current_; }
    const Buffer& currentBuffer() const { return *current_; }
    Buffer* findBuffer(const std::wstring& name);
    // 名前のバッファ（無ければ作る）。新しいバッファは「使っているバッファ」のディレクトリを受け継ぐ（§2.8）。
    Buffer& getOrCreateBuffer(const std::wstring& name);
    // いまのバッファを切り替える（最近使った順の先頭へ）。無い名前は NemError「No such buffer: <名前>」。
    Buffer& switchToBuffer(const std::wstring& name);
    // 閉じる。*scratch* が無くなれば作る。いまのバッファなら次のバッファへ。
    void killBuffer(const std::wstring& name);
    // 最近使った順の一覧。
    std::vector<Buffer*> buffers();

    // ---- kill ring（§5） ----
    // 文字列を足す（直前のコマンドが kill 系なら最新へつなぐ。prepend は backward-kill-word）。クリップボードへも書く。
    void kill(const std::wstring& text, bool prepend = false, bool forceAppend = false);
    const std::deque<std::wstring>& killRing() const { return killRing_; }
    bool killRingEmpty() const { return killRing_.empty(); }
    // 最新から n 個古い要素（輪）。空なら nullopt。
    std::optional<std::wstring> killRingEntry(long long back) const;
    long long yankIndex = 0;                 // yank-pop の回る位置（最新 = 0）
    std::optional<std::pair<long long, long long>> lastYank; // 直前に貼った範囲（yank-pop が置き換える）
    static constexpr size_t kKillRingMax = 60;
    // OS のクリップボード（Editor は Win32 に依存しないので差し込む。無ければ kill ring だけ）。
    std::function<void(const std::wstring&)> clipboardWrite;
    std::function<std::optional<std::wstring>()> clipboardRead;
    // yank の前に呼ぶ: クリップボードが nem の覚えと違えば kill ring の最新に足す（§5.3）。
    void syncClipboardBeforeYank();

    // ---- 前置引数（§12）・直前のコマンド ----
    PrefixArgument prefix;
    std::wstring lastCommand;      // いちばん外側で実行した直前のコマンド（keyboard-quit・universal-argument 系は変えない）
    std::wstring thisCommand;      // いま実行中（いちばん外側）
    bool lastCommandWasKill() const;

    // ---- エコー領域（§10） ----
    std::function<void(const std::wstring&)> echoCallback;
    void echo(const std::wstring& message);
    const std::wstring& currentMessage() const { return currentMessage_; }

    // ---- ミニバッファで尋ねる口（§6.1。goto-char・goto-line の collect が使う。Win32 側が差し込む） ----
    //   無ければ（台本・外の口）、前置引数の無い対話の呼び出しは「引数 … が要ります（対話では集められません）」。
    std::function<void(const std::wstring& prompt, std::function<void(long long)> done)> askNumber;

    // ---- キーの処理（keys.md §4.3 ＋ 前置引数 §12） ----
    //   1 打ずつ feedKey に渡す。割り当てのコマンドは run（対話）で実行し、誤り（NemError）はエコー領域に出して
    //   投げない（利用者の操作と同じ）。C-u・M-数字・M-- と、前置引数の途中の修飾なしの数字・`-` はここで前置引数に畳む。
    KeymapService keymaps;
    KeyDispatcher dispatcher;
    void feedKey(const std::wstring& keyName);
    void feedKeys(const std::wstring& sequence); // "C-u 3 x" を空白で割って順に
    // IME などで確定した文字列（台本の type）。前置きの途中で 1 文字なら、キーとして扱う。
    void insertText(const std::wstring& text);

    // ---- 登録簿（AD-1）。ExecuteHooks を差し込み済み ----
    CommandRegistry registry;

    // 本体の実行中に本文が変わったかを見るための印（commands.md §5.2 の 6）。
    std::wstring textBeforeCommand;

    // 読み取り専用の見張り（§5.2 の 5a）を一時的に外す（withInhibitReadOnly）。
    int inhibitReadOnly = 0;

private:
    void installHooks();

    std::vector<std::unique_ptr<Buffer>> buffers_; // 最近使った順（先頭がいま）
    Buffer* current_ = nullptr;
    std::deque<std::wstring> killRing_;           // 末尾が最新
    std::wstring lastClipboard_;                   // 最後に書いた／読んだクリップボードの文字列
    std::wstring currentMessage_;
};

// 台本 01〜06 のコマンドの本実装を登録簿に載せる（Builtins.cpp）。
void registerBuiltins(Editor& ed);

} // namespace nem
