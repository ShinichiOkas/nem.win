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
#include <utility>
#include <vector>

namespace nem {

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

    // ---- 窓とフレーム（§7・§8。Frames の部品を束ねる） ----
    //   作業のポイントは Buffer::point（Builtins はこれを使う）。窓の切り替えのたびに窓の目印と同期する:
    //   syncPointToWindow（バッファ → 選んでいる窓の目印）／syncPointFromWindow（選んだ窓の目印 → バッファ）。
    Frames& frames() { return *frames_; }
    const Frames& frames() const { return *frames_; }
    void syncPointToWindow();
    void syncPointFromWindow();
    // 窓を選ぶ（ポイントの同期つき）。
    void selectWindow(Window& w);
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
    std::function<void(const std::wstring& prompt, const std::wstring& history, std::function<void(const std::wstring&)> done)> askString;
    //   ミニバッファの履歴（M-p/M-n）の口。NemWin が差し込む。SearchMacroExtras へ取り次ぐ。
    std::function<std::optional<std::wstring>()> currentHistoryName; // 読んでいなければ nullopt
    std::function<std::wstring()> minibufferText;
    std::function<void(const std::wstring&)> setMinibufferText;
    std::function<void(const std::wstring&)> flash;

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
    // プレビューの窓（features.md §18）。NemWin（WebView2）が差し込む。無ければ preview-buffer は「未実装: preview-buffer（表示側が無い）」。
    //   html はモードの preview が返した完全な HTML 文書。基準の場所（baseURL）はバッファのディレクトリ。
    std::function<void(Buffer& buffer, const std::wstring& html)> showPreview;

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

    std::vector<std::unique_ptr<Buffer>> buffers_; // 最近使った順（先頭がいま）
    std::unique_ptr<Frames> frames_;               // 窓とフレーム（最初のフレームは *scratch*）
    std::deque<std::wstring> killRing_;           // 末尾が最新
    std::wstring lastClipboard_;                   // 最後に書いた／読んだクリップボードの文字列
    std::wstring currentMessage_;
    std::unique_ptr<RemoteServer> remote_;
};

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

} // namespace nem
