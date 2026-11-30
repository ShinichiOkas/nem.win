// 境目 2: 描画の写し（docs/architecture-win.md「境目の固定」②）。中核が作り、UI（Shell）が描くだけ。
// 不変・版つき。中核は作ったら手放し（shared_ptr<const>）、UI は最新の 1 つだけを描く。中核は UI を待たない。
//
// 形は docs/mac-behavior.md §4 による: 比べる単位は「行ごとの文字列と、書記素の位置の区間ごとの顔」。
// **普通のバッファは格子でなくフォントの字幅で置く**（mac の CoreText と同じ。折り返さず、横のスクロールも無く、はみ出しは切る）。
// **2 桁固定の格子（マス目）は端末のバッファだけ**（Layout::Cells）。x の位置・画素は Shell が DirectWrite で決め、写しには持たない。
// 守る仕様: mac-behavior.md §4（顔の既定・色の解決・重なり・背景の順・領域・isearch・カーソル・モードライン・ミニバッファ・エコー）、
//           concepts §7〜§10、keys §7.2（wantsASCIIInput は写しで渡す）。
// Shell は ICU も Text も呼ばない。書記素 → UTF-16 の対応は中核が行ごとに付ける。
#pragma once
#include <memory>
#include <optional>
#include <vector>

#include "nem/Base.h"

namespace nem::view {

// ---- 顔と色（mac-behavior.md §4「色の解決」）
struct Color {
  enum class Kind : std::uint8_t { Default, Indexed, Rgb, Named };
  Kind kind = Kind::Default;
  std::uint8_t index = 0;   // Indexed: 0〜255
  std::uint32_t rgb = 0;    // Rgb: 0xRRGGBB（sRGB）
  std::wstring name;        // Named: secondary・tertiary・pink・link・blue … （実際の値は OS の色・固有）
};
struct FaceStyle {
  std::wstring name;        // 顔の名前（comment・string …）
  Color fg, bg;
  bool bold = false, italic = false, underline = false, inverse = false, dim = false;
  bool strike = false;      // 打ち消し線
};
using FaceId = std::uint16_t;  // 写しの faces 表の添字

// 色の解決（純粋な関数・Win32 に依らない）。indexed 0〜15 の表と 0・7・15 の明暗の切り替え、太字かつ 0〜7 は +8、
// 16〜231 は 6×6×6、232〜255 は灰。Named と Default は OS の色なので Shell が引く（戻り値 nullopt）。
std::optional<std::uint32_t> resolveColor(const Color& c, bool dark, bool bold);

// ---- 行
struct FaceSpan {
  Pos start = 0, end = 0;  // 行の中の書記素の位置（行頭 0）。[start, end)
  FaceId face = 0;
};
// 背景の上に重ねる物。重ね順は 色付けの bg → 領域 → isearch（後が上・mac-behavior.md §4）
struct Overlay {
  enum class Kind : std::uint8_t { Region, IsearchMatch };
  Kind kind = Kind::Region;
  Pos start = 0, end = 0;  // 行の中の書記素の位置。行末を越える領域は end = 書記素の数 + 1（改行の分を塗る）
};
// ---- Markdown の表の列をそろえて描く（decisions.md W-31。表示だけで本文は変えない。役 J が追加・役 V が文字の格子の形に直した）
// 端末と同じ「桁」で置く: 1 桁は 'M' の幅・全角は 2 桁。縦の区切りは本文の | をそのまま、足りない分は空白。
// 中核が桁を決め（幅の勘定は端末と同じ）、Shell はその桁の位置に字を置くだけ。ポイントのある行と重ね（領域・isearch）のある行には付けない。
enum class CellAlign : std::uint8_t { None, Left, Center, Right };
struct TableBlock {  // 表 1 つ分（本文の版が同じ間は同じものを指す）
  std::vector<int> widths;        // 列ごとの中身の桁の数（表の全部の行の最大）
  std::vector<CellAlign> aligns;  // 区切りの行の寄せ
  bool leadingBar = false;        // どれかの行が行頭の | を持つ（持たない行はそこを空白にする）
};
struct TableCellSpan {
  Pos start = 0, end = 0;             // 行の中の書記素の位置（升の中身。前後の空白を除く）
  std::vector<std::uint8_t> columns;  // 中身の書記素ごとの桁の数（0・1・2）
};
struct TableRow {
  std::shared_ptr<const TableBlock> block;
  int row = 0;  // 表の中の行の番号。0 は見出し・1 は区切りの行
  std::vector<TableCellSpan> cells;
};
struct Line {
  LineNo number = 0;                 // バッファの行の番号（0 始まり）
  Pos offset = 0;                    // 折り返しの続きの行なら、本文の行の中の始まり（書記素）。0 でなければ行番号を出さない（W-32）
  bool wrapped = false;              // 次の見える行へ折り返して続く（折り返しの印。W-32）
  std::wstring text;                 // 改行を含まない
  std::vector<std::uint32_t> graphemeU16;  // 書記素 i の頭の UTF-16 の位置。大きさは書記素の数 + 1（最後は text.size()）
  std::vector<FaceSpan> faces;       // 書記素の位置で。重ならない・昇順
  std::vector<Overlay> overlays;
  std::shared_ptr<const TableRow> table;  // あれば表の行としてそろえて描く
};
// 行は版をまたいで共有する（変わらない行は同じ shared_ptr）。Shell はポインタを鍵にグリフの並びをキャッシュし、変わった行だけ整形する。
using LinePtr = std::shared_ptr<const Line>;

// ---- 窓
enum class Layout : std::uint8_t {
  Proportional,  // 普通のバッファ: フォントの字幅で置く
  Cells,         // 端末のバッファ: 2 桁固定の格子（terminal 章）
};
// 窓の配置の単位は「行の高さ × 既定のフォントの 'M' の幅」（窓を分ける割合のためだけ。中の文字の x とは関係しない）。
// フレームの行の割り方（役 A）: ResizeEvent の rows の最後の 1 行はミニバッファ／エコー（rect の外）。窓の rect は 0…rows-2 を分け、
// 各 rect の最後の 1 行がモードライン（lines は rect.rows - 1 行まで）。最初のフレームの FrameId は中核が作る（1）。
struct Rect { int row = 0, col = 0, rows = 0, cols = 0; };

struct Cursor {
  enum class Style : std::uint8_t { Box /*選んでいる窓・今のフレーム: 塗りの箱、下の字は白*/, Hollow /*他: 枠だけ*/, Hidden };
  Style style = Style::Box;
  int lineIndex = 0;   // lines の添字
  Pos grapheme = 0;    // 行の中の書記素の位置（幅は字形 1 つ。タブなら 1 字幅）
};

struct WindowView {
  WindowId id;
  BufferId buffer;
  Rect rect;
  // 打鍵が向いている窓。ミニバッファの窓を選んでいる間はどの窓も偽（開いたまま C-x o でほかの窓へ移れば、その窓が真）（カーソルの塗りと IME の位置はミニバッファ側・役 M の 8b0190e）
  bool selected = false;
  Layout layout = Layout::Proportional;
  std::vector<LinePtr> lines;   // 見える行（上から）
  Cursor cursor;
  std::wstring modeLine;        // 文字列そのもの（形は mac-behavior.md §4。組み立ては中核）
  bool modeLineSelected = false;  // 選んでいる窓は semibold・文字色、他は副の文字色
  int tabWidth = 8;               // そのバッファの tab-width（'M' の幅の何個分か。役 B が追加）
  int wrapColumns = 0;            // 0 でなければ折り返している（本文の桁数。印はこの桁に出す・W-32・役 W が追加）
  int hscroll = 0;                // 利用者が横に送った量（'M' の幅の個数。折り返さない窓だけ・W-32・役 W が追加）
  int lineNumberDigits = 0;       // 0 でなければ左に行番号の欄（'M' の幅の digits + 1 個分）を取る（W-32・役 W が追加）
};

struct MinibufferView {
  bool active = false;
  std::wstring prompt;          // 青で描く
  std::wstring input;           // 秘密の入力は中核が • に置き換えて渡す
  std::wstring notice;          // " [No match]" など
  Pos cursor = 0;               // input の中の書記素の位置
  std::vector<std::uint32_t> inputGraphemeU16;
};

struct PreviewView {            // mac-behavior.md §5（別の窓・HTML はそのまま・0.25 秒の待ちは中核）
  BufferId buffer;
  std::wstring title;           // "Preview: <バッファ名>"
  std::wstring html;
  std::wstring baseDirectory;
  std::uint64_t changeTick = 0;
  std::uint64_t showSerial = 0;  // preview-buffer を呼ぶたびに変わる（既にある窓を前に出す。役 J が追加）
};

struct FrameView {
  FrameId id;
  std::wstring title;
  std::vector<WindowView> windows;
  MinibufferView minibuffer;
  std::wstring echo;            // 最後の message 1 つ（ミニバッファを出している間は出さない）
  bool current = false;         // 今のフレーム（前面）
};

// ---- 入力の振り分けに要る中核の状態（keys §2.1・§7。IME の保留は Input.h。B7 の結果で変わりうる）
struct InputState {
  std::uint64_t processedSeq = 0;   // 中核が処理し終えた入力の通し番号（Input.h の seq）。UI はこれで写しが追いついたかを知る
  bool keySequencePending = false;  // 前置きの途中（C-x・ESC・C-c の後）
  bool prefixArgPending = false;    // C-u の途中
  bool wantsASCIIInput = false;     // 英字だけの問い（keys §7.2。再描画のたびに見る）
  bool terminalCharMode = false;    // 端末の char モード（keys §6）
};

struct Snapshot {
  Version version = 0;          // 中核が出すたびに増える
  InputState input;
  std::vector<FaceStyle> faces; // FaceId の表
  std::vector<FrameView> frames;
  std::vector<PreviewView> previews;
  // 中核が終わった（save-buffers-kill-terminal・Quit）。Shell は窓を閉じてメッセージの輪を抜ける（役 A が追加）
  bool exit = false;
  // 保存していないファイルがある時の、Windows の終了（シャットダウン・サインアウト・更新の再起動）を止める理由の文（W-29・255 字以内）。
  // 無ければ空。Shell は中核を待たずに、この写しで WM_QUERYENDSESSION に答える（役 K が追加）
  std::wstring sessionEndBlockReason;
  bool dark = false;            // 明暗（中核の設定。OS の明暗に従う既定は Shell が中核へ知らせる）
  std::wstring fontFamily;      // font-family・font-size（設定項目）。空は既定（等幅のシステムフォント）
  int fontSizePt = 0;
};
using SnapshotPtr = std::shared_ptr<const Snapshot>;

// 中核 → UI の口。中核は publish を呼んで戻る（待たない）。UI は最新の 1 つだけを描く。
class SnapshotSink {
 public:
  virtual ~SnapshotSink() = default;
  virtual void publish(SnapshotPtr snapshot) = 0;
};

}  // namespace nem::view
