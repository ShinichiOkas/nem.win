// 境目 4: JsPort（中核の側）と JsHost（WebView2 の側）（docs/architecture-win.md「境目の固定」④）。
// 段 1 の試作で通った worker の作り（proto-results.md 第 2 回・proto/worker.js・proto/relay.js）を固定する:
//  - 利用者の JS は専用の worker の大域で走る（B8: 名前の衝突 0）。ファイルは importScripts(blob)＝classic script（js-api §1.1）。
//  - 頁は取り次ぐだけ（利用者の JS を走らせない）。頁は https://nem.invalid/（COOP/COEP つき・cross-origin isolated）。
//  - JS → 中核の同期の呼び出しは SharedArrayBuffer＋Atomics.wait（待つのは worker だけ）。頁 → JsHost は chrome.webview.postMessage。
//  - **UI と JsHost は中核を待たない**（受けた物は Inbox に積むだけ。B1）。待つのは中核のスレッドだけ（Inbox::takeJs）。
//  - 入れ子（JS → nem → JS）は折り返し: 中核は答えの代わりに「この関数を呼べ」を返し、worker の inv() が呼んで結果を返す。
//    中核は自分のスタックのまま続く（中核が別スレッドなので fiber は要らない）。入れ子の中ではマイクロタスクを流さない（mac-behavior.md §2）。
//  - 一番外の入口の終わりは worker の MessageChannel の 1 手（マイクロタスクを流し切った後・js-api §1.3）。
//  - JsHost は窓（Shell の HWND）に依存しない: nem-spec の台本から窓なしで立ち上がる。台本ごとに新しい realm（worker の作り直し）。
//  - タイマー（nem.setTimeout）は中核が持ち、時計は差し替えられる（台本では仮の時計を進める）。
// 線の上の符号（文字の並べ方）は JsPort.cpp と包みの JS（js/）で閉じ、ここでは意味の型だけを固定する。
// 守る仕様: js-api §1〜§6（入口・誤りの文言・値の変換・37 個の関数・platform）、mac-behavior.md §1〜§3、AD-5。
#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <optional>

#include "nem/Base.h"

namespace nem::input { class Inbox; struct JsInbound; }

namespace nem::js {

// ---- 入口（js-api §1.3。nem から JS へ入る口。どれも同期に走り切る）
enum class Entry : std::uint8_t {
  LoadStartup,     // 起動時の読み込み（同梱 6 本 → init.js。1 本の誤りで次を止めない・§2.2）
  LoadFile,        // load-file（評価の前にタイマーを全部止める・§3.8）
  EvalExpression,  // eval-expression（結果は String(結果)）
  Command,         // defineCommand の本体（引数は args 1 つ・既定 {}）
  Indent,          // モードの indent
  Preview,         // モードの preview（第 2 引数 directory）
  Toggled,         // マイナーモードの toggled
  Hook,            // addHook のフック
  ProjectCommand,  // defineProjectType の command
  AiSystem,        // defineAIPreset の system
  Timer,           // nem.setTimeout のコールバック
  Generate,        // nem.generate の完了（js-api §3.11。引数は ok と応答の JSON の文字列。1 回きりの札）
  Revert,          // モードの revert（revert-buffer。Emacs の revert-buffer-function。引数はバッファの名前）
};

// JS の関数の札（worker の中の関数の表の番号）。defineCommand・defineMajorMode などで JS が渡した関数を中核はこれで持つ。
struct FnRef { std::uint32_t id = 0; };

struct EntryCall {
  Entry entry = Entry::Command;
  FnRef fn;                       // Load*・EvalExpression では使わない
  std::vector<Value> args;
  std::wstring source;            // Load*・EvalExpression の本文
  std::wstring sourceName;        // ファイルのパス（誤りの行と「<ファイル名>: <例外>」に使う）
};

struct EntryOutcome {
  enum class Kind : std::uint8_t {
    Ok,
    Error,        // 同期の例外: "JS error: " + String(e)（入口ごとの扱いは §2.2 の表で呼び手が決める）
    AsyncError,   // 返した Promise が戻る時点で失敗: "JS error（async）: " + 理由
  };
  Kind kind = Kind::Ok;
  Value value;                    // 戻り値（§3.0.1。defineCommand の戻り値の小数は黙って null）
  std::wstring error;             // 接頭辞つきの文言
  std::optional<int> line;        // load-file の「N 行目」（1 始まり。取れなければ無い）
};

// ---- 読み取りの写し（docs/architecture-win.md「段 1 の外れ 2 つの解き方」）
// 実装（js/worker.js）: 写しを捨てる時機は包みが決める（読むだけでない nem.* と折り返しの前後・入口の終わり）ので、
// StateStamp は線に載せていない。中核が書くのは lineBlock(around) だけ: around を含む行の塊（数千行まで。texts と starts は同じ数）。
// 空の LineBlock を返せば写しは使われず、全部 lineText・lineStart・lineCount で聞く。
// 中核から JS への答え（戻り値・誤り・折り返し・入口の始まり）には、必ずこの印を載せる。
// worker は印が変わったら読み取りの写しを捨てる。印が変わらない間は、lineText・lineStart・lineCount を写しから答える。
struct StateStamp {
  BufferId workingBuffer;         // 作業のバッファ（js-api §3.0）
  Version textVersion = 0;        // そのバッファの Text::version
  Version stateVersion = 0;       // 中核の観測できる状態（ポイント・選んでいる窓・ミニバッファ・設定）が変わるたびに増える
};
// 写しの 1 塊。lineText(l) が写しに無ければ、l を含む塊を 1 回で取る。
struct LineBlock {
  StateStamp stamp;
  LineNo first = 0;
  LineNo lineCount = 0;           // バッファ全体の行の数
  std::vector<std::wstring> texts;
  std::vector<Pos> starts;        // 各行の lineStart
};

// ---- 時計（タイマーの期限の判定に使う。台本では仮の時計に差し替える）
class Clock {
 public:
  virtual ~Clock() = default;
  virtual std::chrono::steady_clock::time_point now() const = 0;
};
class SystemClock final : public Clock {
 public:
  std::chrono::steady_clock::time_point now() const override { return std::chrono::steady_clock::now(); }
};
class ManualClock final : public Clock {  // 台本の `timers` 段で進める
 public:
  std::chrono::steady_clock::time_point now() const override { return t_; }
  void advance(std::chrono::milliseconds d) { t_ += d; }
 private:
  std::chrono::steady_clock::time_point t_{};
};

// ---- JsHost（WebView2 の側）。中核はこの口だけを見る。
struct JsHostConfig {
  std::wstring userDataFolder;    // WebView2 のユーザーデータ（利用者の ~/.nem ではない。台本では一時ディレクトリ）
  std::wstring platform = L"win"; // nem.platform（js-api §3.10。書き換え・消せない値）
};
class JsHost {
 public:
  virtual ~JsHost() = default;
  // 自分のスレッド（STA＋メッセージの輪）と見えない窓を持って立ち上がる。Shell の HWND に依存しない。
  // JS から来た物は inbox に積むだけ（中核を待たない）。
  virtual Status start(const JsHostConfig& config, input::Inbox& inbox) = 0;
  // realm を作り直す（worker を作り直す。台本ごと・時間切れの後）。番号は JsInbound::realm に入る。
  virtual Result<std::uint64_t> newRealm() = 0;
  // 中核 → JS（非同期に送るだけ。答えは inbox に JsInbound で来る）。wire の符号は JsPort と包みの JS が決める。
  virtual void post(std::wstring wire) = 0;
  virtual void stop() = 0;
};
std::unique_ptr<JsHost> createWebView2Host();
std::wstring webView2RuntimeVersion();  // 入っている WebView2 ランタイムの版。無ければ空（役 N が追加）

// ---- JsPort（中核の側）。中核のスレッドだけが使う。
// nem.* の受け皿（37 個の関数の意味）は中核の Commands・Editor が NemApi として渡す。JsPort は線と待ちと折り返しだけを持つ。
//
// 包みの JS（js/worker.js）が型を揃えてから渡す引数の形（中核は種類を前提にしてよい。S=String・I=Int・F=Function の札）:
//  message(S) insert(S) point() gotoChar(I) bufferString() bufferName() lineText(I) lineCount() currentLine() charCount(S)
//  lineStart(I) setBufferText(S,S) findFile(S) call(S 名前, Object 引数〈小数などは JS の側で例外にした後〉) commands()
//  runCommand(S) keys(S) bindKey(S,S,Object {keymap?,when?}) defineKeymap(S 名前, Object {parent?,keys}) defineCommand(S 名前, F か Null, S doc〈省略は "JavaScript で定義"〉)
//  defineOption(Object spec) setOption(S, 値〈変換できない値は Null〉, Bool local) getOption(S)
//  defineMajorMode(Object spec: indent・preview は F。options は鍵ごとに変換〈変換できない値は Null〉) defineMinorMode(Object spec: toggled は F)
//  highlight(S code, S lang) addHook(S hook, S id, F か Null) removeHook(S,S) setFace(S, Object spec) setModeSyntax(S, 値)
//  setSurvivalCard(Object) defineProjectType(Object spec: command は S か F) fileExists(S) readFile(S) defineAIPreset(Object spec: system は S か F)
//  spec のオブジェクトでない引数は空の Object になる。spec の直下の変換できない数（1.5 など）は文字列 "1.5" で来る（型の検査に回す）。
//  setTimeout・clearTimeout・clearAllTimers は JsPort が自分で持つので来ない。platform は JS の値。
//  捕まえられなかった例外のエコー "JS error: …" は JsPort が message で出す（どの入口でも・§2.2）。入口ごとの続きの扱いは呼び手。
class NemApi {
 public:
  virtual ~NemApi() = default;
  // JS から来た nem.* 1 回。op は js-api §3 の関数の名前そのもの（"insert"・"call"・"lineText"・"defineCommand" …）。
  // args は JS の引数の順。JS の関数は Value::Kind::Function（札）で来る。値の変換（§3.0.1。nem.call の引数の小数は誤り）は包みで済んでいる。
  // 答えは値か、nem の誤りの文言（JS で new Error(文言) になる）。
  // 処理の途中で JS を要したら JsPort::enter を呼ぶ（線の上では折り返しになる）。
  virtual Result<Value> call(std::wstring_view op, const std::vector<Value>& args) = 0;
  virtual StateStamp stamp() const = 0;
  virtual LineBlock lineBlock(LineNo around) const = 0;
};

class JsPort {
 public:
  JsPort(JsHost& host, input::Inbox& inbox, NemApi& api, const Clock& clock);
  ~JsPort();
  // 入口を 1 回走らせ、答えまで中核のスレッドで待つ（Inbox::takeJs）。待つ間は、いま走っている JS から来た nem.* だけを処理する。
  // 入れ子（NemApi::call の中から enter）は折り返しとして線に出る。
  // Load* の誤りは error = "JS error: " + String(e)、line は取れた時だけ。eval-expression の成功の value は String(結果)。
  // LoadFile は評価の前にタイマーを全部止める。Command の引数は args[0]（Object でなければ {} を渡す）。
  EntryOutcome enter(const EntryCall& call);
  // 起動時の読み込み 1 本（js-api §5・packages §2.2）。ファイルの中身は呼び手が読んで渡す（ヘッダの解析と要求の判定が先にあるため）。
  // 成功なら error は空。誤りは例外の文言（呼び手が "<ファイル名>: <誤り>" にまとめ、"JS の読み込みで誤り: a / b" にする・§2.2）。
  // dead が真なら JS の場が使えなくなった（続きを読まない）。
  struct StartupLoad {
    std::wstring error;
    bool dead = false;
  };
  StartupLoad loadStartupSource(const std::wstring& path, const std::wstring& source);
  // realm を作り直す（関数の札とタイマーは無効になる。台本ごと・時間切れの後）。JsHost::newRealm を直に呼ばずにこれを使う。
  Status resetRealm();
  // JS の場が使えないならその理由（立ち上げの失敗・時間切れ）。使えるなら空。状態の画面と eval-expression の誤りが使う（役 N が追加）
  std::wstring unusableReason() const;
  // 使えなくなった理由が時間切れか C-g の中断（S-28）。真なら resetRealm して読み直せば回復する（WebView2 の落ちなどは偽）
  bool recoverable() const;
  // 答えを待つ間に 100 ミリ秒ごとに呼ぶ。真なら（C-g が打たれていた）走っている JS を打ち切る（S-28）。中核が入れる
  void setInterruptPoll(std::function<bool()> poll);
  // 入口の外（JS の非同期の源）から来た nem.* を中核の列で処理する（その中で JS を要しても同じ折り返し）。
  void handleOutside(const input::JsInbound& m);
  // 中核のタイマー（nem.setTimeout。番号は 1 から増え、読み直しでも戻らない）。期限は clock で判定する。
  std::uint64_t setTimeout(FnRef fn, std::int64_t ms);
  void clearTimeout(std::uint64_t id);
  void clearAllTimers();
  std::optional<std::chrono::steady_clock::time_point> nextDeadline() const;
  void runDueTimers();            // 期限の来たタイマーを Entry::Timer で走らせる（走った後の描き直しは呼び手）

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nem::js
