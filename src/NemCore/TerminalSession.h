// NemCore: TerminalSession（端末のバッファ 1 本 = エミュレータ + ConPTY の子 + 画面の写し）の界面と、Buffer への結び付け。
//
// 層は 3 つ（AD-4・terminal.md）:
//   1. TerminalSession   エミュレータ + ConPTY + 書き戻し。Buffer・窓に依存しない。子の出力は読み取りスレッドで
//                        エミュレータへ流し、UI のスレッドが pump() で画面の写し（コールバック）を受け取る。
//   2. TerminalBuffer    1 つの Buffer への写し（terminal.md §4: 履歴行＋画面行・差分・コピーモードの位置の復元・
//                        char モードのポイント固定）と、子の終了表示（§2.7）、窓の大きさへの追従（§10）。
//   3. TerminalHost      端末のバッファの集合・開く手順（§2）・キーの振り分け（§6）。端末コマンドは TerminalCommands.cpp。
// 画面の行とスタイルはコールバックで渡す。Buffer には文字の属性を持たせる口が無いので、スタイルは TerminalBuffer が
// 行ごとに持ち、描画側が styleAt() で引く。
#pragma once

#include "NemCore/ConPtyProcess.h"
#include "NemCore/TerminalEmulator.h"
#include "NemCore/TerminalKeys.h"
#include "NemCore/Value.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nem {

class Buffer;
class Editor;
class Window;

// 画面の 1 行の写し（文字列と、UTF-16 単位ごとのスタイル番号）。
struct TerminalLine {
    std::wstring text;              // rowText の結果（全角の続きは入れない）
    std::vector<uint32_t> styles;   // text の UTF-16 単位ごとのスタイル番号（TerminalSession::styleOf で引く）
};

struct TerminalScreenSnapshot {
    std::vector<TerminalLine> lines; // rows 本。カーソル行は少なくともカーソルの桁まで空白を残す（§4.1）
    int cursorRow = 0;
    int cursorCol = 0;               // セルの桁
    int cursorTextOffset = 0;        // lines[cursorRow].text の中の UTF-16 のオフセット（カーソルの位置）
    bool cursorVisible = true;
    bool altScreen = false;
    uint64_t scrollbackDropped = 0;  // 履歴の古い行を捨てた累計（TerminalEmulator::scrollbackDropped）
    uint64_t scrollbackClearCount = 0; // ED 3 で履歴を消した回数
    size_t scrollbackCount = 0;
};

// 受け手が実装する。onWake 以外は pump() を呼んだスレッド（UI）で呼ばれる。
struct TerminalSessionCallbacks {
    // 画面が変わった。履歴に新しく積まれた行（古い順。ED 3 の直後は、残っている履歴の全部）と、今の画面。
    std::function<void(const std::vector<TerminalLine>& newScrollback, const TerminalScreenSnapshot& screen)> onScreen;
    // OSC 0/2 の題名、OSC 7 の作業ディレクトリ URI。
    std::function<void(const std::wstring& title)> onTitle;
    std::function<void(const std::string& uri)> onWorkingDirectory;
    // 子が終わった（終了コード）。screen の最後の写しの後に呼ばれる。終わった後は送信系は黙って何もしない（§7.4）。
    std::function<void(uint32_t exitCode)> onExit;
    // 読み取りスレッドから呼ばれる（どのスレッドからでも呼べること）。「写す物ができた」の合図。
    // きれい → 汚れ の変わり目の 1 回だけ。受け手は 8ms ほどまとめて UI のスレッドで pump() を呼ぶ（§4.3）。
    std::function<void()> onWake;
};

class TerminalSession {
public:
    enum class InputMode { Char, Copy }; // §6: char モード（キーを端末へ）／copy モード（普通のバッファ）

    virtual ~TerminalSession() = default;

    // 子を起こす（空の command は既定のシェル）。失敗なら false（error に文言）。
    virtual bool start(const ConPtyOptions& opts, TerminalSessionCallbacks callbacks, std::wstring* error) = 0;

    // 送信系（§7.4）。子が終わった後は黙って何もしない。
    // sendKey は送れないキーなら false（呼ぶ側が「端末へ送れないキー: <key>」を出す）。
    virtual bool sendKey(std::wstring_view key) = 0;
    virtual void sendString(std::wstring_view text) = 0;
    virtual void paste(std::wstring_view text) = 0; // §7.5（CR 化・bracketed paste の囲み）
    virtual void interrupt() = 0;
    // マウス（§8.2）。アプリが求めていれば送って true。
    virtual bool sendMouse(const TermMouseEvent& ev) = 0;

    virtual void resize(int cols, int rows) = 0; // cols は 10 以上・rows は 2 以上に丸める
    virtual int cols() const = 0;
    virtual int rows() const = 0;
    virtual void setDefaultColors(uint32_t fgRgb, uint32_t bgRgb) = 0;
    virtual void setInputMode(InputMode mode) = 0;
    virtual InputMode inputMode() const = 0;

    // UI のスレッドで、たまった写し（画面・題名・作業ディレクトリ・終了）をコールバックで渡す。何か渡したら true。
    virtual bool pump() = 0;

    // 画面の今の写し（TerminalBuffer が使う形）。
    virtual TerminalScreenSnapshot snapshot() const = 0;
    // terminal-screen（§9）の lines: 各行の末尾の使っていないセルを落とす（カーソル行も）。
    virtual std::vector<std::wstring> screenLines() const = 0;
    virtual std::wstring title() const = 0;
    virtual TermStyle styleOf(uint32_t id) const = 0; // スタイル番号 → 見た目（読み取りスレッドと競合しない）
    virtual const TerminalEmulator& emulator() const = 0; // 検査用（UI スレッドで子が動いていないときだけ）
    virtual bool running() const = 0;
    virtual std::optional<uint32_t> exitCode() const = 0;

    // ---- 窓なし・子なしの検査のための口（TerminalSessionTests）。ConPTY を起こさず、出力と終了を注入する ----
    //   writeSink は「子へ書くはずのバイト列」の受け皿（キー・貼り付け・エミュレータの返事）。
    virtual void startDetached(TerminalSessionCallbacks callbacks, std::function<void(std::string_view)> writeSink) = 0;
    virtual void injectOutput(std::string_view bytes) = 0; // 読み取りスレッドの経路と同じ
    virtual void injectExit(uint32_t exitCode) = 0;

    static std::unique_ptr<TerminalSession> create(int cols, int rows);
};

// ---- 子の終了行（§2.7）・OSC 7（§2.6）・キーの振り分け（§6）: 検査できる純粋な関数 ----

// "\n\n[Process exited <終了コード>]\n"。Windows にシグナルは無い（killed by signal の行は出ない）。終了コードは符号なしの 10 進。
std::wstring terminalExitText(uint32_t exitCode);

// OSC 7 の URI → default-directory。file: 以外は nullopt。ホストは見ない・%XX を解く・末尾の / は落とす。
//   file:///C:/Users/a → C:\Users\a（W-10）。ドライブ文字が無い path（WSL の /home/a など）はそのまま。
std::optional<std::wstring> terminalDirectoryFromUri(const std::string& uri);

enum class TerminalKeyRoute {
    Editor,    // エディタのキーとして扱う（キーマップへ）
    Terminal,  // terminal-send-key で端末へ
    Paste,     // terminal-paste（char モードの yank。W-8: Shift+Insert と C-y）
};
// key はキー列の先頭の 1 打。char モードでは C-x・M-x・C-c と W-15 のキー（<f10>）だけがエディタに残り、
// C-y・S-<insert> は貼り付け、それ以外は全部端末へ（C-v も C-v のまま端末へ。W-8。C-S-… は char モードだけが持つ。W-22）。
// copy モード・終了後は全部エディタ。
TerminalKeyRoute routeTerminalKey(std::wstring_view key, TerminalSession::InputMode mode, bool exited);

// ---- Buffer への結び付け ----

struct TerminalHostHooks {
    // 窓（選んでいる窓が先頭）。端末のバッファを出している窓の大きさ・ポイント・表示の先頭に使う。Editor に窓が入るまでは空でよい。
    std::function<std::vector<Window*>()> windows;
    // 再描画の依頼（まとめて 1 回でよい）。
    std::function<void()> redraw;
    // 「写す物ができた」（読み取りスレッドから呼ばれる。UI のスレッドへ回して 8ms まとめて pumpAll を呼ぶ）。
    std::function<void()> wake;
    // 既定の前景・背景（0xRRGGBB）。無ければ暗い配色（CCCCCC / 000000）。
    std::function<std::pair<uint32_t, uint32_t>()> defaultColors;
    // 検査用: セッションを作る・起こす口を差し替える。無ければ TerminalSession::create と start。
    std::function<std::unique_ptr<TerminalSession>(int cols, int rows)> makeSession;
    std::function<bool(TerminalSession&, const ConPtyOptions&, TerminalSessionCallbacks, std::wstring* error)> startSession;
};

class TerminalHost;

// 端末のバッファ 1 本（Buffer と TerminalSession の結び付け）。TerminalHost が持つ。
class TerminalBuffer {
public:
    TerminalBuffer(TerminalHost& host, Buffer& buffer, std::unique_ptr<TerminalSession> session);
    ~TerminalBuffer();
    TerminalBuffer(const TerminalBuffer&) = delete;
    TerminalBuffer& operator=(const TerminalBuffer&) = delete;

    Buffer& buffer() { return buffer_; }
    TerminalSession& session() { return *session_; }
    bool exited() const { return exited_; }
    // Term:char・Term:copy・Term:exited（§6）
    std::wstring modeName() const;
    // copy → char（C-c C-k）。終了後は NemError「プロセスは終了しています」。ポイントを端末のカーソルへ・窓の先頭を画面の頭へ。
    void setCharMode();
    // char → copy（C-c C-j）。
    void setCopyMode();
    // UI のスレッドで: セッションの pump → 写し。何か変わったら true。
    bool pump();
    // 窓の大きさに端末を合わせる（§10）。変えたら即写して true。
    bool syncSize();
    // 描画用: バッファの行（1 始まり）と UTF-16 の桁のスタイル。範囲外・改行は 0（既定）。
    uint32_t styleAt(long long line, size_t utf16Column) const;
    // 履歴の行数（バッファの先頭からこの数の行が履歴。その次の行が画面の 1 行目）
    long long scrollbackLines() const { return static_cast<long long>(histCount_); }
    const std::wstring& title() const { return title_; }

private:
    friend class TerminalHost;
    void applyScreen(const std::vector<TerminalLine>& news, const TerminalScreenSnapshot& snap);
    void applyExit(uint32_t code);
    void placeCursor();                 // char モード: ポイント＝カーソル・窓の先頭＝画面の頭
    std::vector<Window*> myWindows() const;

    TerminalHost& host_;
    Buffer& buffer_;
    std::unique_ptr<TerminalSession> session_;
    bool exited_ = false;
    std::wstring title_;

    // バッファ内の履歴と画面の簿記
    uint64_t histStart_ = 0;            // バッファの先頭の履歴行の絶対番号（捨てた数）
    size_t histCount_ = 0;              // バッファが持つ履歴行の数
    uint64_t clearSeen_ = 0;
    std::deque<std::vector<uint32_t>> histStyles_;
    std::vector<std::wstring> screenText_;
    std::vector<std::vector<uint32_t>> screenStyles_;
    int cursorRow_ = 0;
    int cursorTextOffset_ = 0;
};

// 端末のバッファの集合・開く手順・キーの振り分け。端末コマンド（TerminalCommands.cpp）が使う。
class TerminalHost {
public:
    explicit TerminalHost(Editor& editor, TerminalHostHooks hooks = {});
    ~TerminalHost();

    Editor& editor() { return editor_; }
    TerminalHostHooks hooks;

    // buffer が端末のバッファならその結び付け（生きていなければ nullptr）。
    TerminalBuffer* find(const Buffer* buffer);
    TerminalBuffer* current();
    // 端末を開く（§2.3）: base はバッファ名（`*terminal*` など。重なれば <2>）、command は空ならログインシェル（既定のシェル）。
    // 起動に失敗したらバッファを消して NemError。戻り値はバッファ名。
    //   command はシェルに渡す（terminal.md §12.3）。commandLine を与えると、それを子のコマンド行にする（`&` は cmd.exe。W-11）。
    std::wstring open(const std::wstring& baseName, const std::wstring& command, const std::wstring& commandLine = L"");
    // バッファを消す前に呼ぶ（子を終わらせる。§2.8）。Editor::killBuffer に hook が無いので、呼ぶ側が先に呼ぶ。
    void bufferKilled(Buffer& buffer);
    // UI のスレッドで 8ms ほどに 1 回: 全部の端末を pump して、窓の大きさに追従させる（§10）。
    bool pumpAll();
    // char モードの端末に打鍵を渡す。端末が受けたら true（エディタは何もしない）。
    // Editor::feedKey の先頭から呼ぶ（キー列の途中では呼ばない）。
    bool handleKey(const std::wstring& key);
    // IME などの確定文字列（char モードの端末へ terminal-send-string）。
    bool handleText(const std::wstring& text);
    // モードラインの端末の表示名（Term:char など）。端末でなければ空。
    std::wstring modeLineName(const Buffer& buffer);

    // 送信系コマンド（terminal-send-key・terminal-send-string・terminal-paste）を registry.run で走らせる（マクロに記録される）。
    // run は引数を渡せないので、collect が takePendingArgs で受け取る。
    void runCommand(const std::wstring& name, Value args);
    Value takePendingArgs();

private:
    friend class TerminalBuffer;
    // Editor::killBuffer に hook が無いので、Editor の一覧に居なくなった Buffer の端末を片付ける（find・pumpAll の先頭で呼ぶ）。
    void sweep();
    Value pendingArgs_ = Value::obj();
    Editor& editor_;
    std::vector<std::pair<Buffer*, std::unique_ptr<TerminalBuffer>>> terms_;
};

// 端末コマンド（terminal・shell・terminal-*）を登録簿に載せる（TerminalCommands.cpp）。
// ed.host.startTerminal（shell-command … &）も host.open へ結ぶ。host は registry より長く生きること。
void registerTerminalCommands(Editor& ed, TerminalHost& host);

} // namespace nem
