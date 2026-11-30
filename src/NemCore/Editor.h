// NemCore: エディタの状態（concepts.md §2.3〜§2.5・§5・§7・§8・§12、commands.md §5.2）。Win32 の窓・描画に依存しない。
//   バッファの集合・窓とフレーム（Frames）・kill ring・前置引数・直前のコマンド・エコーのコールバック。
//   CommandRegistry に execute の差し込み（ExecuteHooks）を入れ、Builtins.cpp の本実装はここを通して状態に触る。
//   ほかの役の登録簿（設定項目・フック・モード・顔・色付け・機能群・外部操作の口・検索/マクロ）もここで束ねる（統合点）。
#pragma once

#include "NemCore/Buffer.h"
#include "NemCore/Command.h"
#include "NemCore/Compile.h"
#include "NemCore/Customize.h"
#include "NemCore/Dired.h"
#include "NemCore/ExternalTools.h"
#include "NemCore/Faces.h"
#include "NemCore/FileIO.h"
#include "NemCore/Frames.h"
#include "NemCore/Grep.h"
#include "NemCore/Help.h"
#include "NemCore/Highlight.h"
#include "NemCore/Hooks.h"
#include "NemCore/Keymap.h"
#include "NemCore/Modes.h"
#include "NemCore/Options.h"
#include "NemCore/RemoteServer.h"
#include "NemCore/ShellCommand.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace nem {

// 開いているミニバッファの読み込み 1 件（concepts.md §9.1。本文とポイントは Editor::minibufferBuffer）。
struct MinibufferRead {
    std::wstring prompt;
    std::wstring history;   // 履歴の名前（M-p・M-n。空は履歴なし）
    bool secret = false;    // 伏せ字（表示で隠し、履歴を使わない）
    std::wstring note;      // 入力の後ろに一時的に出す文言（" [No match]" など。次のキーで消す。入力には入れない）
    std::function<void(const std::wstring&)> done; // 確定で呼ぶ
    std::function<void()> cancel;                  // 中止で呼ぶ
    Frame* frame = nullptr;           // 開いたフレーム
    unsigned long long session = 0;   // 読み込みの通し番号
};

// マウスが指す、窓の本文の点（窓の側が描画と同じ格子で求める）。
struct MousePoint {
    long long position = 0; // 指している位置（書記素）
    long long row = 0;      // 窓の本文の中の画面の行（0 始まり）
    long long column = 0;   // 窓の左端からの桁（0 始まり。端末へ送る桁）
};
struct MouseModifiers {
    bool shift = false;
    bool meta = false;
    bool control = false;
};

class SearchMacroExtras; // SearchMacroCommands.h（Editor.h を含むので前方宣言。Editor.cpp で束ねる）
class TerminalHost;      // TerminalSession.h（同じく前方宣言。端末のバッファの集合。Editor.cpp で束ねる）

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

// ミニバッファで文字列を尋ねるときの選択肢（concepts.md「ミニバッファ・補完」。nem.mac の CompletionTable を運ぶ。UI は NemWin が作る）。
struct AskOptions {
    std::vector<std::wstring> candidates;  // 補完候補（空なら補完なし。絞り込みは前方一致）
    bool requireMatch = false;             // RET で候補に一致しない入力を受けない
    bool asciiOnly = false;                // 英字だけを打つ（入力の間 IME を閉じる。keys.md）
    bool spaceCompletes = false;           // SPC で単語の補完・? で候補の一覧
    std::wstring initial;                  // 入力の初期値（nem.mac の readString の initial。空なら無し。customize-set の現在値・load-file のディレクトリ）
    bool directoriesOnly = false;          // ファイル名の補完でディレクトリだけを出す（cd・dired-other-frame）
};

// askString の差し込みの包み。NemWin は 4 引数（AskOptions つき）で差し込む。3 引数の差し込み（候補と旗を捨てる）も受ける（既存の差し込み・selftest）。
//   呼ぶ側は askString(prompt, history, done) でも askString(prompt, history, done, opts) でもよい。
class AskStringHook {
public:
    using Done = std::function<void(const std::wstring&)>;
    using Fn3 = std::function<void(const std::wstring& prompt, const std::wstring& history, Done done)>;
    using Fn4 = std::function<void(const std::wstring& prompt, const std::wstring& history, Done done, const AskOptions& opts)>;

    AskStringHook() = default;
    AskStringHook(std::nullptr_t) {}
    template <class F, std::enable_if_t<std::is_invocable_v<F&, const std::wstring&, const std::wstring&, Done, const AskOptions&>, int> = 0>
    AskStringHook(F f) : fn4_(std::move(f)) {}
    template <class F, std::enable_if_t<!std::is_invocable_v<F&, const std::wstring&, const std::wstring&, Done, const AskOptions&>
                                        && std::is_invocable_v<F&, const std::wstring&, const std::wstring&, Done>, int> = 0>
    AskStringHook(F f) : fn3_(std::move(f)) {}
    AskStringHook& operator=(std::nullptr_t) { fn3_ = nullptr; fn4_ = nullptr; return *this; }
    template <class F, std::enable_if_t<std::is_invocable_v<F&, const std::wstring&, const std::wstring&, Done, const AskOptions&>, int> = 0>
    AskStringHook& operator=(F f) { fn3_ = nullptr; fn4_ = std::move(f); return *this; }
    template <class F, std::enable_if_t<!std::is_invocable_v<F&, const std::wstring&, const std::wstring&, Done, const AskOptions&>
                                        && std::is_invocable_v<F&, const std::wstring&, const std::wstring&, Done>, int> = 0>
    AskStringHook& operator=(F f) { fn4_ = nullptr; fn3_ = std::move(f); return *this; }

    // 尋ねる口を通る読み込みの始まりと確定。履歴はここで一括して足す（nem.mac の readString／exitMinibuffer と同じ。
    //   コマンドの本体は足さない）。Editor が差し込み、差し込み（operator=）を替えても残る。中断（C-g）は done が呼ばれないので足さない。
    std::function<void(const std::wstring& history, const AskOptions& opts)> started;
    std::function<void(const std::wstring& history, const std::wstring& answer)> answered;

    explicit operator bool() const { return static_cast<bool>(fn4_) || static_cast<bool>(fn3_); }
    void operator()(const std::wstring& prompt, const std::wstring& history, Done done, const AskOptions& opts = {}) const {
        if (!*this) return;
        if (started) started(history, opts);
        Done wrapped = [record = answered, history, inner = std::move(done)](const std::wstring& answer) {
            if (record && !history.empty()) record(history, answer); // 打ったままを残す
            // ファイル名の読み込みは、初期値の後ろに打ち足した絶対パスを採る（substituteTypedPath）
            inner(history == L"file" ? substituteTypedPath(answer) : answer);
        };
        if (fn4_) fn4_(prompt, history, std::move(wrapped), opts);
        else if (fn3_) fn3_(prompt, history, std::move(wrapped));
    }

private:
    Fn3 fn3_;
    Fn4 fn4_;
};

class Editor {
public:
    Editor();
    ~Editor();
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    // ---- バッファの集合（§2.3〜§2.5）。いまのバッファ＝いまのフレームの選んでいる窓のバッファ（§7） ----
    Buffer& currentBuffer() { return frames_->selectedWindow().buffer(); }
    const Buffer& currentBuffer() const { return frames_->selectedWindow().buffer(); }
    BufferId currentBufferId() const { return &frames_->selectedWindow().buffer(); }
    Buffer* findBuffer(const std::wstring& name);
    // 名前のバッファ（無ければ作る）。新しいバッファは「使っているバッファ」のディレクトリを受け継ぐ（§2.8）。
    Buffer& getOrCreateBuffer(const std::wstring& name);
    // いまのバッファを切り替える（最近使った順の先頭へ・いまの窓に出す）。無い名前は NemError「No such buffer: <名前>」。
    Buffer& switchToBuffer(const std::wstring& name);
    // 閉じる。*scratch* が無くなれば作る。出していた窓は代わりのバッファに替える（frames.replaceBuffer）。モード・設定・色付けの状態も忘れる。
    void killBuffer(const std::wstring& name);
    // 一覧: **最近使っていない順・いまのバッファが末尾**（台本 10 の buffer-list の順）。
    std::vector<Buffer*> buffers();
    // 最近使った順（先頭がいま。Frames の otherBuffer に渡す形）。
    std::vector<Buffer*> buffersMostRecentFirst();
    // 直前に使っていた（いま窓に出していない）バッファ。excluding を除く。無ければ nullptr。
    Buffer* otherBufferFor(const Buffer* excluding);
    // バッファを最も古い側へ回す（quit-window。C-x b の既定にならないように）。
    void buryBuffer(const Buffer& b);

    // ---- 窓とフレーム（§7・§8。Frames の部品を束ねる） ----
    //   作業のポイントは Buffer::point（Builtins はこれを使う）。窓の切り替えのたびに窓の目印と同期する:
    //   syncPointToWindow（バッファ → 選んでいる窓の目印）／syncPointFromWindow（選んだ窓の目印 → バッファ）。
    Frames& frames() { return *frames_; }
    const Frames& frames() const { return *frames_; }
    void syncPointToWindow();
    void syncPointFromWindow();
    // 窓を選ぶ（ポイントの同期つき）。
    void selectWindow(Window& w);
    // OS の窓の焦点・入力が別のフレームに移ったとき（表示側が呼ぶ。concepts.md §8）: 別のフレームのミニバッファは中止し、
    //   検索・置換の対話と打ちかけのキー列を捨てる。同じフレームなら何もしない。
    void selectFrame(Frame& f);
    // マウスで窓を選ぶ: 替わるなら先に検索・置換の対話と前置きを終える。
    void selectWindowByMouse(Window& w);
    // b を「他の窓」に出す（窓が 1 つなら上下に分けてから。選んでいる窓は変えない）。features.md §20・nem.mac の showInOtherWindow。
    void showInOtherWindow(Buffer& b);
    // *Buffer List* の「行番号（1 始まり）→ バッファ名」（list-buffers が書き、buffer-menu-this-window が引く）。
    std::map<const Buffer*, std::vector<std::pair<long long, std::wstring>>> lineItems;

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

    // ---- ミニバッファで尋ねる口（§6.1。collect が使う。Win32 側が差し込む） ----
    //   無ければ（台本・外の口）、前置引数の無い対話の呼び出しは「引数 … が要ります（対話では集められません）」。
    std::function<void(const std::wstring& prompt, std::function<void(long long)> done)> askNumber;
    //   文字列を尋ねる（set-option の 2 段の対話・features の対話。history は履歴の名前。空なら履歴に足さない）。
    //   第 4 引数 AskOptions（補完候補・requireMatch・asciiOnly・spaceCompletes。nem.mac の CompletionTable）は省ける。
    //   差し込みは 3 引数（候補と旗を捨てる）でも 4 引数でもよい（AskStringHook が見分ける）。NemWin は 4 引数で差し込むこと。
    AskStringHook askString;
    //   ミニバッファで読んでいる最中か（NemWin が currentHistoryName を差し込む。読んでいなければ nullopt）。
    bool minibufferReading() const { return currentHistoryName && currentHistoryName().has_value(); }
    //   いま（直前に）尋ねた読み込みの履歴の名前と補完の指定（補完のコマンドが読む）。
    std::wstring askingHistory;
    AskOptions askingOptions;
    //   尋ねる口を通らずに窓がミニバッファを開くとき（数・伏せ字・AI の問い）も、開くたびに呼ぶ。前の問いの補完が残らない。
    void beginAsking(const std::wstring& history, const AskOptions& opts);
    //   いまの入力のままで確定する口（NemWin が差し込む）。一致の確かめはしない。無ければ exit-minibuffer は誤り。
    std::function<void()> confirmMinibuffer;
    //   RET・C-j（exit-minibuffer）。一致を要る読み込みでは候補を確かめてから confirmMinibuffer（nem.mac の minibufferCompleteAndExit）。
    void minibufferCompleteAndExit();
    //   ミニバッファを閉じた。確定でも中止でも、続きの処理より先に窓が呼ぶ。*Completions* を出す前の形に戻す。
    void minibufferClosed();
    //   *Completions* を出す前の形（出している間だけ持つ）。作った窓なら閉じ、借りた窓なら元のバッファを出し直す。
    //   手を付ける窓（借りた窓、または分けた元の窓）のポイントと先頭行は目印で覚えて戻す。
    struct CompletionsView {
        int createdWindow = 0;            // 分けて作った窓の id（0 なら無し）
        int borrowedWindow = 0;           // 借りた窓の id（0 なら無し）
        int splitWindow = 0;              // 分けた元の窓の id（0 なら無し）
        const Buffer* previousBuffer = nullptr; // 借りた窓（分けたなら元の窓）が出していたバッファ
        std::shared_ptr<Marker> point;    // その窓のポイント
        std::shared_ptr<Marker> start;    // その窓の先頭行の頭
    };
    std::optional<CompletionsView> completionsView;
    //   キー列を 1 打ずつ読んで束縛に届いたら止まる（nem.mac Help.swift の readKeySequence。describe-key／describe-key-briefly）。
    //   done にはキー名の列（"C-x C-f" など）。NemWin が差し込む。無ければ askString に落として文字列で受ける（台本・selftest の従来の経路）。
    std::function<void(const std::wstring& prompt, std::function<void(const std::wstring&)> done)> readKeySequence;
    //   1 文字を読んで即確定する（nem.mac EditingExtras.swift の readChar。レジスタの名前）。補完なし・履歴に足さない。
    //   NemWin が差し込む。無ければ askString に落とす。
    std::function<void(const std::wstring& prompt, std::function<void(const std::wstring&)> done)> readChar;
    //   ミニバッファの履歴（M-p/M-n）の口。NemWin が差し込む。SearchMacroExtras へ取り次ぐ。
    std::function<std::optional<std::wstring>()> currentHistoryName; // 読んでいなければ nullopt
    std::function<std::wstring()> minibufferText;
    std::function<void(const std::wstring&)> setMinibufferText;
    std::function<void(const std::wstring&)> flash;

    // ---- ミニバッファの本体（concepts.md §9.1。nem.mac の readString／exitMinibuffer と同じ作り） ----
    //   ミニバッファは専用のバッファ（" *Minibuf*"。buffers には入れない）と専用の窓。開いている間はその窓を選ぶので、
    //   打鍵はいつもの経路（feedKey・insertText）でこのバッファを編集する。引くキーマップはミニバッファ → 全体。
    //   窓の側が useCoreMinibuffer を呼ぶと、上の口（askString・askNumber・confirmMinibuffer・currentHistoryName・
    //   minibufferText・setMinibufferText・flash）がここにつながる。呼ばなければ差し込んだ口（台本・検査の偽の口）のまま。
    void useCoreMinibuffer();
    // 読み始める。開いていれば誤り「Command attempted to use minibuffer while in minibuffer」（入れ子は無い）。
    void readString(const std::wstring& prompt, const std::wstring& history, std::function<void(const std::wstring&)> done,
                    const AskOptions& opts = {}, bool secret = false, std::function<void()> cancel = nullptr);
    void confirmCoreMinibuffer(); // いまの入力で確定する（開く前の窓へ戻ってから done）
    void abortMinibuffer();       // 中止する（C-g）。エコー「Quit」。開いていなければ何もしない
    bool minibufferOpen() const { return minibufferRead_.has_value(); }
    // ミニバッファの窓を選んでいるか（C-x o で他の窓に居れば偽。中核を使わない偽の口では「読んでいる最中」）。
    bool minibufferSelected() const;
    const MinibufferRead* minibufferState() const { return minibufferRead_ ? &*minibufferRead_ : nullptr; }
    const Buffer& minibufferBuffer() const { return *minibufferBuffer_; }
    const Window& minibufferWindow() const { return *minibufferWindow_; }
    // 英字だけを打つ入力の最中か（表示側は IME を閉じる。keys.md §7.2）。
    bool wantsAsciiInput() const { return minibufferOpen() && minibufferSelected() && askingOptions.asciiOnly; }
    // 作業の窓とバッファ: ミニバッファの窓を選んでいれば開く前の窓のもの（ディレクトリ・補完の基準。concepts.md §3）。
    Window& workingWindow() { return frames_->current().workingWindow(); }
    Buffer& workingBuffer() { return workingWindow().buffer(); }
    // 打鍵でない仕事（外の口・AI・タイマー・ドロップ・2 つ目の起動からの要求）を作業の窓で走らせ、終わったらミニバッファを選び直す。
    //   打ちかけのミニバッファに書き込まない。
    void withWorkingWindow(const std::function<void()>& fn);
    // ミニバッファの開閉・文言の変化を表示側へ知らせる（IME の切り替えと再描画）。
    std::function<void()> minibufferStateChanged;

    // ---- 他の役の登録簿（統合点）。宣言の順＝初期化の順（Modes は Options・Hooks・Keymaps を、Highlighter は Faces を参照する） ----
    OptionRegistry options;
    HookRegistry hooks;
    KeymapService keymaps;
    ModeRegistry modes;
    Faces faces;
    Highlighter highlighter;
    // 機能群（features.md）がエディタに頼むことの口。Editor が埋める（startTerminal は端末の役が差し込む）。
    EditorHost host;
    std::unique_ptr<CompileEngine> compile;
    std::unique_ptr<GrepEngine> grep;
    std::unique_ptr<DiredEngine> dired;
    std::unique_ptr<CustomizeEngine> customize;
    // 外部ツールの状態（W-28）。行は ExternalToolProbes.cpp が宣言し、調べ方は依存を知る層が差す。裏の結果は runOnMain で受ける。
    std::unique_ptr<ExternalTools> externalTools;
    std::unique_ptr<HelpEngine> help;
    // 検索・置換・マクロ・レジスタ・ミニバッファ履歴（SearchMacroCommands.cpp）。起動時に loadState を呼ぶ。
    std::unique_ptr<SearchMacroExtras> extras;
    // 端末のバッファの集合（TerminalSession.cpp・TerminalCommands.cpp）。hooks.wake／redraw／defaultColors・pumpAll・modeLineName・styleAt は NemWin が差し込む。
    std::unique_ptr<TerminalHost> terminalHost_;
    TerminalHost& terminalHost() { return *terminalHost_; }
    // 起動時に読めなかったもの（macros.json・history.json）の文言（起動のまとめ用）。
    std::vector<std::wstring> startupWarnings;

    // ---- キーの処理（keys.md §4.3 ＋ 前置引数 §12） ----
    //   1 打ずつ feedKey に渡す。割り当てのコマンドは run（対話）で実行し、誤り（NemError）はエコー領域に出して
    //   投げない（利用者の操作と同じ）。C-u・M-数字・M-- と、前置引数の途中の修飾なしの数字・`-` はここで前置引数に畳む。
    //   順は「端末（char モードのバッファ: terminalHost_->handleKey）→ 検索の対話（extras->handleKey）→ 通常」。
    KeyDispatcher dispatcher;
    void feedKey(const std::wstring& keyName);
    void feedKeys(const std::wstring& sequence); // "C-u 3 x" を空白で割って順に
    // IME などで確定した文字列（台本の type）。前置きの途中で 1 文字なら、キーとして扱う。
    void insertText(const std::wstring& text);

    // ---- 登録簿（AD-1）。ExecuteHooks を差し込み済み ----
    CommandRegistry registry;

    // ---- 外部操作の口（AD-3）。台本・selftest では開かない（隔離）。NemWin が起動時に startRemoteIfEnabled を呼ぶ ----
    RemoteHost remoteHost();
    // remote-enabled が t か NEM_SOCKET があれば開く。開けなければエコーに出して false。
    bool startRemoteIfEnabled();
    void stopRemote();
    RemoteServer* remote() { return remote_.get(); }
    // 主スレッドへの渡し口（NemWin が入れる。無ければ受けたスレッドで処理する）。
    std::function<void(std::function<void()>)> runOnMain;
    std::function<void()> redisplay;
    // 終了の口（save-buffers-kill-terminal が確かめの後に呼ぶ。nem.mac の quitHandler）。NemWin が差し込む（窓を閉じて PostQuitMessage）。無ければ何もしない。
    std::function<void()> quitHandler;
    // ファイルを持つ未保存のバッファの名前（buffers() の順）。終了の確かめ（C-x C-c・閉じるボタン・OS の終了）が引く。
    std::vector<std::wstring> unsavedFileBuffers();
    // OS の窓の閉じるボタン（concepts.md §8 の必須。nem.mac の windowShouldClose）。フレームが 2 つ以上なら delete-frame、
    //   最後の 1 つなら save-buffers-kill-terminal を対話で呼ぶ（終了するときは quitHandler が呼ばれる）。
    //   打鍵を先に取る対話（isearch・query-replace）と前置きは終えてから尋ねる。ミニバッファで別の問いの最中なら、
    //   尋ねられない誤りを出してその問いを残す（nem.mac の readString と同じ）。
    //   frame は閉じるボタンを押された窓のフレーム（省略はいまのフレーム）。
    void requestCloseFrame(Frame* frame = nullptr);
    // 対話中の isearch・query-replace を、いまの位置のまま終える（打鍵でない操作で問いや窓が替わる前）。
    void endSearchInteraction();
    // Windows のシャットダウン・サインアウト（W-29）を止める理由の文。未保存のファイルが無ければ空（止めない）。
    //   あれば OS の「このアプリが終了を妨げています」の画面に出す 1 つの文（OS の上限の 255 字以内）。
    std::wstring sessionEndBlockReason();
    // ---- マウス（MouseInput.cpp。nem.mac の FrameView.swift の mouseDown・mouseUp・scrollWheel） ----
    // 本文の上の押下（button: 0 左・1 中・2 右）。押した窓を選び、左ボタンならポイントを置いて領域をやめる。at が無ければ
    //   モードライン（選ぶだけ）。端末の char モードはポイントを動かさず、アプリがマウスを求めていれば送って true
    //   （呼ぶ側は離したときに mouseRelease を呼ぶ）。
    bool mousePress(Window& w, const std::optional<MousePoint>& at, int button, const MouseModifiers& mods);
    void mouseRelease(Window& w, const MousePoint& at, int button, const MouseModifiers& mods);
    // 開いているミニバッファの入力の上の左ボタン（inputOffset は入力の UTF-16 の位置）。ミニバッファを選んでポイントを置く。
    void mouseClickMinibuffer(size_t inputOffset);
    // ホイール（lines は下へが正）。指している窓を送る。選ぶ窓は替えない。端末の char モードはアプリへの事象か矢印。
    void mouseWheel(Window& w, const MousePoint& at, long long lines, const MouseModifiers& mods);
    // プレビューの窓（features.md §18）。NemWin（WebView2）が差し込む。無ければ preview-buffer は「未実装: preview-buffer（表示側が無い）」。
    //   html はモードの preview が返した完全な HTML 文書。基準の場所（baseURL）はバッファのディレクトリ。
    std::function<void(Buffer& buffer, const std::wstring& html)> showPreview;
    // プレビューの追従の記録（中核側。features.md §18）。
    //   previewShown: preview-buffer が showPreview を呼んだ直後に「このバッファを追従している」と記録する（Builtins.cpp）。
    //   previewClosed: 表示側（NemWin）が窓を閉じたときに呼ぶ。追従の記録を消す（閉じたら追従をやめる）。
    //   closePreview: 追従しているバッファが killBuffer で消えるときに中核が呼ぶ口（「バッファを閉じたらプレビューの窓も閉じる」）。NemWin が差し込む。
    //   記録はバッファごと（窓はバッファごとに 1 つ。features.md §18）。previewBuffer() は互換の口で、最初の 1 つか nullptr。
    void previewShown(Buffer& buffer);
    void previewClosed(Buffer& buffer);
    bool isPreviewing(const Buffer& buffer) const;
    Buffer* previewBuffer() const { return previewBuffers_.empty() ? nullptr : previewBuffers_.front(); }
    const std::vector<Buffer*>& previewBuffers() const { return previewBuffers_; }
    std::function<void(Buffer& buffer)> closePreview;

    // ---- バッファのファイルの状態（files-state.md §3。FileIO の FileState を Buffer に結び付ける表） ----
    std::map<const Buffer*, FileState> fileStates;
    FileState& fileStateOf(Buffer& b) { return fileStates[&b]; }
    // path（絶対パス）を結び付けているバッファ。無ければ nullptr。
    Buffer* bufferForPath(const std::wstring& absPath);
    // ファイルを開いていまのバッファにし、バッファ名を返す（find-file の本体。FileCommands.cpp）。
    std::wstring openFile(const OpenArgs& oa);
    // 名前でバッファを引く（空ならいまのバッファ）。無ければ NemError「No such buffer: <名前>」（部分編集の buffer 引数）。
    Buffer& resolveBuffer(const std::wstring& name);

    // 本体の実行中に本文が変わったかを見るための印（commands.md §5.2 の 6）。
    std::wstring textBeforeCommand;

    // 読み取り専用の見張り（§5.2 の 5a）を一時的に外す（withInhibitReadOnly）。
    int inhibitReadOnly = 0;

private:
    void installHooks();
    void installRegistries();
    void installEditorHost();
    void installExtras();
    void installTerminalHost();  // TerminalHost を作り、登録簿が揃った後に registerTerminalCommands を 1 回呼ぶ
    void attachBuffer(Buffer& b);   // 変更の通知（色付け）・モードの状態を結び付ける

    std::optional<MinibufferRead> closeMinibuffer(); // 確定・中止の共通部分（開く前の窓へ戻し、入力を消す）
    void clearMinibufferNote();
    // ミニバッファの窓で打った文字（SPC・? の補完か挿入）。
    void typeInMinibuffer(const std::wstring& text);

    std::vector<std::unique_ptr<Buffer>> buffers_; // 最近使った順（先頭がいま）
    // ミニバッファのバッファと窓（窓はバッファの目印を持つので、バッファを先に宣言する＝後に消える）
    std::unique_ptr<Buffer> minibufferBuffer_;
    std::unique_ptr<Window> minibufferWindow_;
    std::optional<MinibufferRead> minibufferRead_;
    unsigned long long minibufferSession_ = 0;
    const Buffer* bufferBeforeCommand_ = nullptr; // textBeforeCommand を取ったバッファ
    std::unique_ptr<Frames> frames_;               // 窓とフレーム（最初のフレームは *scratch*）
    std::deque<std::wstring> killRing_;           // 末尾が最新
    std::wstring lastClipboard_;                   // 最後に書いた／読んだクリップボードの文字列
    std::wstring currentMessage_;
    std::unique_ptr<RemoteServer> remote_;
    std::vector<Buffer*> previewBuffers_;         // プレビューが追従しているバッファ（バッファごとに 1 窓。空なら無し。features.md §18）
};

// 外部ツールの状態の行を宣言し、中核が知る依存の調べ方を差す（ExternalToolProbes.cpp）。
void registerExternalToolProbes(Editor& ed);

// 台本 01〜06 のコマンドの本実装を登録簿に載せる（Builtins.cpp）。
void registerBuiltins(Editor& ed);

// ファイル・バッファ系の本実装（FileCommands.cpp・files-state.md §3〜§4.1・台本 10）:
//   find-file・save-buffer・write-file・kill-buffer・switch-to-buffer・buffer-list。窓は Frames に束ねる。
void registerFileCommands(Editor& ed);

// 窓とフレーム（FrameCommands.cpp・features.md §20・concepts.md §7〜§8・台本 10）:
//   list-buffers・buffer-menu-this-window・window-list・frame-list・split-window-below/right・delete-window・
//   delete-other-windows・other-window・make-frame・delete-frame・delete-other-frames・other-frame・
//   find-file-other-frame・switch-to-buffer-other-frame・dired-other-frame。
void registerFrameCommands(Editor& ed);

// 部分編集と FileIO の残り（PartialEditCommands.cpp・files-state.md §3.6・台本 08/15）:
//   buffer-lines・search-lines・replace-text・apply-patch・revert-buffer・revert-buffer-with-coding-system・
//   describe-coding-system・set-buffer-file-coding-system。set-option の 2 段の対話もここ。
void registerPartialEditCommands(Editor& ed);

// 機能群（FeatureCommands.cpp・features.md）: shell-command・compile・grep・Dired・customize・help の 40 コマンドを
//   Param/Value 版で登録簿に載せる（registry.json の params・returnType・remote に一致）。
void registerFeatureCommands(Editor& ed);

// 対話の引数収集（InteractiveCommands.cpp）: ほかの役の登録簿に載ったコマンドへ、nem.mac の interactive に当たる collect を付ける。
//   cd・pwd の本実装もここ。ほかの登録の後に呼ぶ。
void registerInteractiveCommands(Editor& ed);

// ミニバッファの補完のコマンドと exit-minibuffer（MinibufferCompletion.cpp）。
void registerMinibufferCompletionCommands(Editor& ed);

// quit-window（features.md §1）・fill-paragraph（§13）・dabbrev-expand（M-/）（EditingCommands.cpp）。
void registerEditingCommands(Editor& ed);

// ポイントのある段落の行の範囲（1 始まり。空白だけの行で区切る。空の行に居れば次の段落。無ければ nullopt）。M-q・M-h が使う。
std::optional<std::pair<long long, long long>> paragraphLines(const Buffer& b);

} // namespace nem
