// 境目 3: 入力の列（docs/architecture-win.md「境目の固定」③）。中核のスレッドが 1 つずつ処理する事象の列。
// 積むのは UI・JsHost・働き手・外部の口のスレッド。積む側は決して待たない（push は即座に戻る）。
// 中核は JS の答えを待つ間、「いま走っている JS から来た物」だけを取り出し（takeJs）、ほかは順のまま列に残す
// （段 1 の B1: 打鍵・タイマー・プロセスの出力は入口の後に順に処理される）。
// 守る仕様: keys §1.2（キー名）・§2.1（一打の流れ）・§2.4（確定文字列）・§7（IME）、concepts §7・§12、remote-mcp §2（要求は中核の列へ）。
#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <variant>

#include "nem/Base.h"

namespace nem::input {

// UI から来る物には通し番号を付ける（Snapshot の InputState::processedSeq と比べて、写しが追いついたかを知る）。
using Seq = std::uint64_t;

struct KeyEvent {                 // keys §1.2 のキー名（"C-x"・"a"・"RET"・"<f5>"）。Shell が §2.1 の 2・3・5 で作る
  Seq seq = 0;
  FrameId frame;
  std::wstring key;
};
struct TextEvent {                // IME などの確定文字列（keys §2.4 の insertText）。1 文字なら前置きの途中でキーとして扱うのは中核
  Seq seq = 0;
  FrameId frame;
  std::wstring text;
};
struct MouseEvent {               // 位置は x でなく「窓・見える行・行の中の書記素」（Shell が字幅で直す。格子は端末だけ）
  enum class Kind : std::uint8_t { Down, Up, Drag, DoubleClick, Wheel };
  Seq seq = 0;
  FrameId frame;
  WindowId window;
  Kind kind = Kind::Down;
  int button = 0;                 // 0 左・1 右・2 中
  std::wstring modifiers;         // "C-"・"M-"・"S-" をつないだ物（keys §1.2 の順）
  int lineIndex = 0;              // その写しの WindowView::lines の添字（行の外は -1・モードラインは -2・
                                  // 出しているミニバッファは -3 で window は 0、grapheme は入力の中の書記素の位置〈役 K が追加・W-30〉）
  Pos grapheme = 0;               // 行の中の書記素の位置（行末より右は行末）
  int column = -1;                // 端末の格子だけ: 押したマスの桁（0 始まり。行末より右や全角の右半分もそのまま。無ければ -1）
  int wheelDelta = 0;
  Version snapshotVersion = 0;    // どの写しを見て直したか（中核は版が古ければ行の番号で引き直す）
};
struct ResizeEvent {              // Shell がフォントの寸法から出した、フレームの本文の領域の行数と桁数（'M' の幅で）
  Seq seq = 0;
  FrameId frame;
  int rows = 0, cols = 0;
};
struct FocusEvent { Seq seq = 0; FrameId frame; bool active = false; };
struct FrameClosed { Seq seq = 0; FrameId frame; };
struct ThemeEvent { Seq seq = 0; bool dark = false; };   // OS の明暗が変わった
// OS 連携（メニュー・D&D・ジャンプリスト・関連付け・共有・通知の押下）は、どれもコマンドを名前で呼ぶ（AD-1）
struct CommandEvent { Seq seq = 0; FrameId frame; std::wstring name; Value args; bool interactive = true; };

// OS からの知らせをエコー領域に出す（Windows の終了を止めた理由・W-29。役 K が追加）
struct NoticeEvent { Seq seq = 0; std::wstring text; };

// JsHost から来た物（JS → 中核の nem.*・入口の終わり・入口の外の非同期の源から来た nem.*）。
// 中身の符号は JsPort と JsHost の包みの JS で閉じる（同じ役の持ち場。ここでは開かない）。
struct JsInbound { std::uint64_t realm = 0; std::wstring wire; };
// 働き手の完了（ファイルの読み込み・プロセスの出力・ConPTY・WinHTTP）。payload の型は出した部品が決める。
struct WorkerDone { std::uint64_t task = 0; std::shared_ptr<void> payload; };
// 外部の口（AD-3。1 行 1 JSON）。答えは connection へ返す。
struct RemoteRequest { std::uint64_t connection = 0; std::wstring line; };
// 中核の外から止める（窓を閉じた・終わり）。
struct Quit {};

using Event = std::variant<KeyEvent, TextEvent, MouseEvent, ResizeEvent, FocusEvent, FrameClosed, ThemeEvent,
                           CommandEvent, NoticeEvent, JsInbound, WorkerDone, RemoteRequest, Quit>;

// 多くのスレッドが積み、中核のスレッドだけが取る列。
class Inbox {
 public:
  Inbox();
  ~Inbox();
  void push(Event e);  // どのスレッドからでも。待たない
  // 次の 1 つ（無ければ deadline まで OS の待ち）。deadline は中核のタイマーの次の期限。時間切れは nullopt。
  std::optional<Event> take(std::optional<std::chrono::steady_clock::time_point> deadline);
  // JS を待つ間だけ: JsInbound だけを取り出す。ほかの事象は順のまま残す。
  std::optional<JsInbound> takeJs(std::optional<std::chrono::steady_clock::time_point> deadline);
  // JS を待つ間の中断（C-g。S-28）: 待っているキーの事象のうち、キー名が isQuit を満たす最初の 1 つを取り出して、その seq を返す（無ければ nullopt）。
  // ほかの事象は順のまま残す（C-g の前に打たれたキーは、JS が終わった後に順に処理される）。待たない。
  std::optional<Seq> takeKeyIf(const std::function<bool(const std::wstring&)>& isQuit);  // 取り出した事象の seq
  // 起動の同梱の JS と init.js の前に使う: Shell が最初の窓を作った時に積んだ大きさ（フレームの番号は 0）だけを取る。待たない。
  std::optional<ResizeEvent> takeInitialSize();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// ---- IME の保留（keys §7.1・§7.2）。**B7 の結果で変わりうる**（段 1 で未確認: proto-results.md「B7」）。
// 中核が別スレッドなので、UI の写しが古いことがある（先に打った C-x がまだ列にある時など）。
// 案: 未処理の入力がある間（写しの processedSeq < 最後に積んだ seq）は、生の打鍵を TSF に渡さず保留し、
// 写しが追いついてから ITfKeystrokeMgr（TestKeyDown／KeyDown）で IME へ渡すか、英字配列で直して KeyEvent にする。
// UI は中核を待たない（待つと JS の待ちと互いに止まる）。この節の型と関数は B7 の結果が出るまで仮。
struct RawKey {
  std::uint32_t vk = 0;           // 仮想キー（VK_PROCESSKEY なら元の仮想キーに直した物）
  std::uint32_t scanCode = 0;
  bool shift = false, control = false, alt = false;
  bool extended = false;
};
struct ImeView {                  // Snapshot の InputState から写す
  Seq processedSeq = 0;
  bool keySequencePending = false;
  bool prefixArgPending = false;
  bool wantsASCIIInput = false;
  bool terminalCharMode = false;
};
enum class Route : std::uint8_t {
  Hold,            // 写しが追いつくまで保留（打鍵の順は崩さない）
  KeyToCore,       // キー名にして KeyEvent（修飾つき・名前キー・前置きの後の英字配列で直した 1 打）
  ToIme,           // TSF（ITfKeystrokeMgr）へ。確定文字列は TextEvent で来る
};
// 1 打の振り分け（純粋な関数。keys §2.1 の 1〜4 の順）。imeComposing は IME に未確定の文字がある時。
Route routeRawKey(const RawKey& k, const ImeView& v, Seq lastPushedSeq, bool imeComposing);

}  // namespace nem::input
