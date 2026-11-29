// NemCore: キーマップ（keys.md §4）。キー名 → コマンド名か前置き（下位のキーマップ）の表、引き順、前置きの処理、where-is。
// Win32 には依存しない。
#pragma once

#include "NemCore/Command.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace nem {

// ------------------------------------------------------------
// キーマップ 1 つ（keys.md §4.1）
// ------------------------------------------------------------
class Keymap {
public:
    enum class Kind { None, Prefix, Command };
    struct Lookup {
        Kind kind = Kind::None;
        std::wstring command; // kind == Command のとき
    };

    Keymap();
    Keymap(const Keymap&) = delete;
    Keymap& operator=(const Keymap&) = delete;
    Keymap(Keymap&&) noexcept;
    Keymap& operator=(Keymap&&) noexcept;
    ~Keymap();

    // "C-c C-s b" のように割り当てる。途中のキーに前置きを作り（既にあれば使い、コマンドなら前置きで置き換え）、
    // 最後のキーにコマンド名を置く（前置きがあればコマンドで置き換え、下の割り当ては消える）。各キーは正規化する。
    void bind(const std::wstring& sequence, const std::wstring& command);
    void bind(const std::vector<std::wstring>& keys, const std::wstring& command);

    // 割り当てを外す（前置きの下もまとめて消える）。無ければ何もしない。
    void unbind(const std::vector<std::wstring>& keys);

    // キー列全体を引く（各キーは正規化済みであること）。
    Lookup lookup(const std::vector<std::wstring>& keys) const;

    // 全部の割り当て（キー列 → コマンド名）。キー列の辞書順。
    std::vector<std::pair<std::wstring, std::wstring>> bindings() const;

    // 全部消す。
    void clear();

    bool empty() const;

    // 前置きの木の節（実装の都合で公開。外からは触らない）。
    struct Node;

private:
    std::unique_ptr<Node> root_;
};

// ------------------------------------------------------------
// 引き順（keys.md §4.2）: ミニバッファ → 端末 → マイナー → メジャー（子 → 親）→ 全体
// ------------------------------------------------------------
struct KeymapStack {
    bool minibufferSelected = false;       // ミニバッファの窓を選んでいるか（真なら minor・major は飛ばす）
    const Keymap* minibuffer = nullptr;    // ミニバッファのキーマップ（selected のときだけ引く）
    const Keymap* terminal = nullptr;      // いまのバッファが端末のときだけ非 null にする
    std::vector<const Keymap*> minor;      // §4.2.1 の順（バッファごと → 全体 → 導出）
    std::vector<const Keymap*> major;      // 子 → 親 → … → fundamental-mode
    const Keymap* global = nullptr;
};

// 最初に何か（コマンドか前置き）を返したキーマップの結果を採る。
Keymap::Lookup resolveKey(const KeymapStack& stack, const std::vector<std::wstring>& keys);

// where-is: コマンドに割り当てられたキー列を、引き順で候補を集めて引き直し、同じコマンドになるものだけ返す（辞書順）。
std::vector<std::wstring> whereIsAll(const KeymapStack& stack, const std::wstring& command);
// 最初の 1 つ（無ければ nullopt）。
std::optional<std::wstring> whereIs(const KeymapStack& stack, const std::wstring& command);

// ------------------------------------------------------------
// 前置きの処理（keys.md §4.3 の 6〜8 と §5 の表示）。1 打ずつ feed する。
// 前置引数（C-u）・1 文字の読み取り・インクリメンタル検索は中核の役の範囲なので、ここでは扱わない。
// ------------------------------------------------------------
class KeyDispatcher {
public:
    enum class Kind {
        Prefix,       // 前置き。echo に "C-x-" のような途中表示
        Command,      // コマンドを対話で実行する（command に名前、sequence に列）
        SelfInsert,   // 割り当て無しの 1 文字（text に挿入する文字列）
        KeyboardQuit, // 列がちょうど C-g（keyboard-quit を実行する）
        Quit,         // 前置きの途中の C-g（列を捨て、echo "Quit"、ビープ。keyboard-quit は走らせない）
        Undefined,    // echo "<列> is undefined"、ビープ
    };
    struct Outcome {
        Kind kind = Kind::Undefined;
        std::wstring command;
        std::wstring text;
        std::wstring echo;                 // Prefix / Quit / Undefined で出す文言
        std::vector<std::wstring> sequence; // Command / Undefined のときの列（ESC を Meta に畳んだ後）
        bool beep = false;
    };

    // キー名（正規化前でよい）を 1 つ受ける。
    Outcome feed(const std::wstring& keyName, const KeymapStack& stack);

    // 前置きの途中か（表示側が IME を迂回するかの判断に使う）。
    bool pending() const { return !pending_.empty() || escPending_; }
    const std::vector<std::wstring>& pendingKeys() const { return pending_; }
    // 途中表示の文言（"C-x-"・"ESC-"・"C-x ESC-"。前置きが無ければ空）。
    std::wstring echoText() const;
    void reset();

private:
    std::vector<std::wstring> pending_;
    bool escPending_ = false;
};

// ------------------------------------------------------------
// 既定の割り当て（generated/keys.md の全体・ミニバッファ・端末）
// ------------------------------------------------------------
void installDefaultGlobalKeymap(Keymap& global);
void installDefaultMinibufferKeymap(Keymap& minibuffer);
void installDefaultTerminalKeymap(Keymap& terminal);

// ------------------------------------------------------------
// キーのコマンド（global-set-key・local-set-key・define-key・where-is・describe-key・describe-key-briefly・describe-bindings）
// Command.h の run は引数を取れないので、呼ぶ前に setArg で引数を置く（中核に「引数つきの call」が入ったら差し替える）。
// ------------------------------------------------------------
class KeymapService {
public:
    Keymap global;
    Keymap minibuffer;
    Keymap terminal;

    // 引き順に使う「いまの」情報。モードの役（Modes.h）が設定する。
    std::function<KeymapStack()> currentStack;      // 無ければ global だけ
    std::function<Keymap*()> currentLocalKeymap;    // local-set-key の先（いまのメジャーモードのキーマップ）。無ければ誤り

    KeymapService();

    // 引数の置き場（run が引数を取れない間の補助）。
    void setArg(const std::wstring& name, const std::wstring& value) { args_[name] = value; }
    void clearArgs() { args_.clear(); }
    std::optional<std::wstring> arg(const std::wstring& name) const;

    KeymapStack stack() const;

    // 中身（テストから直接呼べる）
    std::wstring globalSetKey(const std::wstring& sequence, const std::wstring& command);
    std::wstring localSetKey(const std::wstring& sequence, const std::wstring& command);
    std::optional<std::wstring> whereIsCommand(const std::wstring& command) const;
    // describe-key: キー列を 1 打ずつ handleKey と同じ引き方で引く（ESC を Meta に畳む）。"<列> runs the command <名前>"・"<列> is undefined"・
    // 割り当ての無い 1 文字は "<文字> runs the command self-insert-command"。
    std::wstring describeKeyBriefly(const std::wstring& sequence) const;
    std::wstring describeBindings() const;

    // 登録簿へ define する。
    void registerCommands(CommandRegistry& reg);

private:
    std::map<std::wstring, std::wstring> args_;
};

} // namespace nem
