// NemCore: キーマップ（keys.md §4）。キー名 → コマンド名か前置き（下位のキーマップ）の表、引き順、前置きの処理、where-is。
// Win32 には依存しない。
#pragma once

#include "nem/core/Command.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace nem::core {

// ------------------------------------------------------------
// キーマップ 1 つ（keys.md §4.1）
// ------------------------------------------------------------
class Keymap {
public:
    enum class Kind { None, Prefix, Command, Pass };  // Pass: このキーマップでは割り当てを持たず下位へ譲る（端末の terminal-char のエディタのキー。bindPass）
    struct Lookup {
        Kind kind = Kind::None;
        std::wstring command; // kind == Command のとき
        std::wstring origin;  // kind == Command のとき、割り当てを宣言した所（"built-in: bindings.js"・"user: foo.js"・"init.js"。不明は空）
    };
    // 割り当ての 1 行（キー列・コマンド名・条件）。条件 when は閉じた語彙（keymapWhenKnown）で、空は無条件。
    struct Entry {
        std::wstring key;
        std::wstring command;
        std::wstring when;
        bool pass = false;  // 下位へ譲る印（command は空。登録簿では null）
    };
    // 条件が今成り立つか（when の語を渡す）。無ければ全部成り立つ物として引く
    using WhenFn = std::function<bool(const std::wstring&)>;

    Keymap();
    Keymap(const Keymap&) = delete;
    Keymap& operator=(const Keymap&) = delete;
    Keymap(Keymap&&) noexcept;
    Keymap& operator=(Keymap&&) noexcept;
    ~Keymap();

    // "C-c C-s b" のように割り当てる。途中のキーに前置きを作り（既にあれば使い、コマンドなら前置きで置き換え）、
    // 最後のキーにコマンド名を置く（前置きがあればコマンドで置き換え、下の割り当ては消える）。各キーは正規化する。
    // when（任意）が付いた割り当ては、条件が偽のとき割り当てが無い物として引く（ad1-commands §5.1）。
    // origin（任意）は割り当てを宣言した所（describe-key の「定義した場所」。ad1-commands §5.5 の 7）。
    void bind(const std::wstring& sequence, const std::wstring& command, const std::wstring& when = L"", const std::wstring& origin = L"");
    void bind(const std::vector<std::wstring>& keys, const std::wstring& command, const std::wstring& when = L"", const std::wstring& origin = L"");

    // 「このキーは割り当てを持たず、下位のキーマップへ譲る」印を置く（Emacs の vterm-keymap-exceptions に当たる。引きは Kind::Pass を返す。
    // 前置きの下に割り当ては置けない）。登録簿の keymaps では command が null の行。
    void bindPass(const std::vector<std::wstring>& keys, const std::wstring& origin = L"");

    // 割り当てを外す（前置きの下もまとめて消える）。無ければ何もしない。
    void unbind(const std::vector<std::wstring>& keys);

    // キー列全体を引く（各キーは正規化済みであること）。このキーマップに無ければ親（setParent）を引く。
    Lookup lookup(const std::vector<std::wstring>& keys, const WhenFn* when = nullptr) const;

    // 全部の割り当て（キー列 → コマンド名）。キー列の辞書順。親の割り当ては含めない。
    std::vector<std::pair<std::wstring, std::wstring>> bindings() const;
    // 同じ内容を条件つきで（登録簿の keymaps の行）。
    std::vector<Entry> entries() const;

    // 親のキーマップ（nem.defineKeymap の parent。引きは親へ続く。所有しない）。
    void setParent(const Keymap* parent) { parent_ = parent; }
    const Keymap* parent() const { return parent_; }

    // 仮のキー名 `<repeat-key>`（キー状態に入ったキーへの割り当て。ad1-commands §5.1・§5.2）を entryKey に解いた写し（親・条件・origin はそのまま）。
    // entryKey が空なら `<repeat-key>` はどのキーにも当たらない物にする。このキーマップに `<repeat-key>` の割り当てが無ければ nullptr
    std::unique_ptr<Keymap> withEntryKey(const std::wstring& entryKey) const;

    // 全部消す。
    void clear();

    bool empty() const;
    // M-…・C-M-… で始まる割り当てがあるか（ESC を Meta の前置きとして引くかの判断。keys §4.3）
    bool hasMetaBindings() const;

    // 前置きの木の節（実装の都合で公開。外からは触らない）。
    struct Node;

private:
    std::unique_ptr<Node> root_;
    const Keymap* parent_ = nullptr;
};

// when の語彙（閉じている。ad1-commands §5.1）。いまは prefix-not-integer だけ。
bool keymapWhenKnown(const std::wstring& when);

// ------------------------------------------------------------
// 引き順（keys.md §4.2）: ミニバッファ → 端末 → マイナー → メジャー（子 → 親）→ 全体
// ------------------------------------------------------------
struct KeymapStack {
    // 有効なキー状態（isearch など）のキーマップ。あれば最優先（引き順の 0 番。ad1-commands §5.1）。無ければ null
    const Keymap* keyState = nullptr;
    // キー状態の「文字のコマンド」（isearch-printing-char）。状態のキーマップに無い文字キーを暗黙にこれへ引く（§5.1）。無ければ空
    std::wstring keyStatePrinting;
    bool minibufferSelected = false;       // ミニバッファの窓を選んでいるか（真なら minor・major は飛ばす）
    const Keymap* minibuffer = nullptr;    // ミニバッファのキーマップ（selected のときだけ引く）
    // いまのバッファが端末の char モードのときだけ非 null（引き順では terminal の前。ad1-commands §8・段 4）。ここに無いキーは
    // 端末へ送る（terminalChar の未割り当ての規則。Editor::handleCharModeKey）。Pass の印のキーはエディタが取る
    const Keymap* terminalChar = nullptr;
    const Keymap* terminal = nullptr;      // いまのバッファが端末のときだけ非 null にする
    std::vector<const Keymap*> minor;      // §4.2.1 の順（バッファごと → 全体 → 導出）
    std::vector<const Keymap*> major;      // 子 → 親 → … → fundamental-mode
    const Keymap* global = nullptr;
    Keymap::WhenFn when;                   // 割り当ての条件（when）の判定。無ければ全部成り立つ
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
        SelfInsert,   // 割り当て無しの 1 文字（text に挿入する文字列。command は self-insert-command か、キー状態の文字のコマンド）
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
// キーのコマンド（global-set-key・local-set-key・where-is・describe-key・describe-key-briefly・describe-bindings）
// 引数つきの define（Param / Value / CallContext）で登録簿へ載せる。
// ------------------------------------------------------------
class KeymapService {
public:
    Keymap global;
    Keymap minibuffer;
    Keymap terminal;

    // 引き順に使う「いまの」情報。モードの役（Modes.h）が設定する。
    std::function<KeymapStack()> currentStack;      // 無ければ global だけ
    std::function<Keymap*()> currentLocalKeymap;    // local-set-key の先（いまのメジャーモードのキーマップ）。無ければ誤り
    std::function<bool(const std::wstring&)> keyWhen;  // キーマップの when の判定（Editor が入れる）。KeymapStack へ渡る
    // 有効なキー状態のキーマップ名と、文字のコマンド（Editor が入れる。状態が無ければ空の名前）。KeymapStack へ渡る
    std::function<std::pair<std::wstring, std::wstring>()> activeKeyState;
    // 起動で JS を読んでいる間だけ入る「いま宣言している所」（nem.defineKeymap・nem.bindKey が割り当てに付ける。describe-key の「定義した場所」）
    std::wstring declaringOrigin;
    // バッファが端末の char モードなら、そのキーマップの名前（Editor が入れる。違えば空）。KeymapStack の terminalChar になる
    std::function<std::wstring(BufferId)> terminalCharKeymap;
    // ミニバッファの要求が選ぶキーマップの名前（空白で補完する問いは minibuffer-completion。そうでなければ空で、minibuffer を使う）。Editor が入れる。
    // 状態ではなく、ミニバッファを開いたコマンドの要求が決める（Emacs の minibuffer-local-completion-map）
    std::function<std::wstring()> minibufferKeymapName;

    KeymapService();

    KeymapStack stack() const;

    // メジャーモードの名前から、そのモードのキーマップを返す（ModeRegistry が入れる。無い名前は nullptr）。モードの定義（名前・親・説明・フック）は
    // コアが持ち、キーの割り当ては JS の宣言（bindings.js の nem.defineKeymap("dired-mode", …)）が持つ（AD-1・AD-5。ad1-commands §5.5 の 3）
    std::function<Keymap*(const std::wstring&)> modeKeymap;

    // 名前つきのキーマップ（nem.defineKeymap）。global・minibuffer・terminal は組み込みの名前。メジャーモードの名前はそのモードのキーマップ
    // （modeKeymap）。無ければ nullptr
    Keymap* find(const std::wstring& name);
    const Keymap* find(const std::wstring& name) const;
    // キー状態が入っている間だけ、その名前のキーマップを差し替える（`<repeat-key>` を状態に入ったキーに解いた物。ad1-commands §5.2）。
    // find(name) は差し替えがあればそれを返す。差し替えは状態が外れたら clearStateKeymap で戻す（登録簿のキーマップ自体は変えない）
    void setStateKeymap(const std::wstring& name, std::unique_ptr<Keymap> m);
    void clearStateKeymap(const std::wstring& name);
    // 作る（あれば同じ物を返す）。parent（任意）は既にある名前。輪になる・無い親は誤り
    Keymap& define(const std::wstring& name, const std::wstring& parent = L"");
    // 登録簿の keymaps に出す名前の順（global・minibuffer・terminal・あとは名前の順）
    std::vector<std::wstring> names() const;
    // nem.bindKey: keymap（空は global）へ割り当てる。無いキーマップ・知らない when は誤り。キー列が空なら文言を返す
    std::wstring bindKey(const std::wstring& sequence, const std::wstring& command, const std::wstring& keymap = L"",
                         const std::wstring& when = L"");

    // 中身（テストから直接呼べる）
    std::wstring globalSetKey(const std::wstring& sequence, const std::wstring& command);
    std::wstring localSetKey(const std::wstring& sequence, const std::wstring& command);
    std::optional<std::wstring> whereIsCommand(const std::wstring& command) const;
    // describe-key: キー列を 1 打ずつ handleKey と同じ引き方で引く（ESC を Meta に畳む）。"<列> runs the command <名前>"・"<列> is undefined"・
    // 割り当ての無い 1 文字は "<文字> runs the command self-insert-command"。
    std::wstring describeKeyBriefly(const std::wstring& sequence) const;
    std::wstring describeBindings() const;
    // 有効なキー状態（isearch など。引き順の 0 番）の、いま実際に効く割り当ての行（キー列の順。文字キーは範囲の 1 行 "SPC .. ~"）。
    // 状態が無ければ空。name にその状態のキーマップ名を返す。describe-bindings（help 側の節の一覧）が使う（ad1-commands §5.2・features §9）
    std::vector<std::pair<std::wstring, std::wstring>> keyStateBindings(std::wstring* name = nullptr) const;

    // 登録簿へ define する。
    void registerCommands(CommandRegistry& reg);

private:
    std::map<std::wstring, std::unique_ptr<Keymap>> extra_;  // nem.defineKeymap で作った物（組み込みの 3 つ以外）
    std::map<std::wstring, std::unique_ptr<Keymap>> stateMaps_;  // キー状態の間だけの差し替え（setStateKeymap）
};

} // namespace nem::core
