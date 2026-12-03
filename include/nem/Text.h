// 境目 1: 本文の API（docs/architecture-win.md「境目の固定」①）。
// 行を葉にまとめた平衡木。節に UTF-16 の長さ・書記素の数・行の数の合計を持ち、位置の変換は O(log n)。
// 書記素の境界は編集した行だけを OS の icu.dll（ubrk）で切り直す。全文を 1 本で返す口は置かない。
//
// 守る仕様: concepts §2.6（変更の印は持ち主の Buffer）・§3.1〜§3.3（書記素・範囲の外・行と桁）・§3.5（目印）・§6（取り消し）、
//           js-api §3.0・§3.1（lineText・lineStart は範囲の外を端の行に寄せる・charCount）。
// 使う側: 中核（Editor・Commands・Highlight・Search・Terminal の写し）と、大きいファイルを読む働き手のスレッド（組み立ててから中核へ渡す）。
// スレッド: 1 つの Text は 1 つのスレッドだけが触る（中核のスレッド）。UI は Text を見ない（描画の写し Snapshot.h を見る）。
#pragma once
#include <memory>
#include <optional>
#include <span>

#include "nem/Base.h"

namespace nem::text {

// UText（ICU の正規表現を木に直接当てる口）に渡す塊。木の葉の UTF-16 をそのまま指す（写さない）。
// 指す先は次の書き換えまで有効。
struct Chunk {
  const wchar_t* data = nullptr;
  std::size_t length = 0;  // UTF-16 の単位
  U16 start = 0;           // 本文の先頭からの UTF-16 の位置
};

// 書記素の途中に落ちた UTF-16 の位置の寄せ方（concepts §3.1: 一致の端は次の書記素の頭へ）。
enum class Snap : std::uint8_t { Next, Previous };

// 目印（concepts §3.5）。ポイント・マーク・レジスタ・応答待ちの範囲はこれで持つ。
struct MarkerId { std::uint32_t v = 0; };
enum class InsertionType : std::uint8_t {
  Stay,     // ちょうど目印の位置に挿入してもずれない（既定）
  Advance,  // 挿入した分だけ後ろへずれる
};

// 書き換え 1 回の差分。色付け（行ごとの状態）・描画の行のキャッシュ・JS の読み取りの写しがこれで追う。
struct Change {
  Version version = 0;   // この書き換えの後の版
  Pos start = 0;         // 書き換えた所（書記素）
  Pos removed = 0;       // 消した書記素の数
  Pos inserted = 0;      // 入れた書記素の数
  LineNo firstLine = 0;  // 影響の最初の行
  // 前の本文の行 [firstLine, firstLine+linesRemoved) が、新しい本文の行 [firstLine, firstLine+linesInserted) に置き換わった
  // （行の中の 1 字の挿入なら両方 1）。行ごとの覚え（色付け・描画の行）はこの差し替えで追える。
  LineNo linesRemoved = 0;
  LineNo linesInserted = 0;
};

class Text {
 public:
  Text();
  explicit Text(std::wstring_view initial);  // 改行は LF（CRLF は Files が読む時に LF にする・concepts §3.3。W-20 は未決）
  ~Text();
  Text(Text&&) noexcept;
  Text& operator=(Text&&) noexcept;
  Text(const Text&) = delete;
  Text& operator=(const Text&) = delete;

  // ---- 大きさと版
  Pos size() const;            // 書記素の数（buffer-info の size）
  U16 sizeU16() const;
  LineNo lineCount() const;    // 改行の数 + 1（空は 1、"a\n" は 2）
  Version version() const;     // 書き換えのたびに 1 増える

  // ---- 位置の変換（O(log n)）
  LineNo lineOf(Pos p) const;              // p を 0…size に寄せてから
  Pos lineStart(LineNo line) const;        // 範囲の外は端の行に寄せる（js-api §3.1）
  Pos lineEnd(LineNo line) const;          // 改行の前
  Pos column(Pos p) const;                 // 行頭からの書記素の数（タブも全角も 1・concepts §3.3）
  U16 toU16(Pos p) const;
  Pos fromU16(U16 u, Snap snap = Snap::Next) const;
  Pos clamp(Pos p) const;                  // 0…size（goto-char の丸め・concepts §3.2）

  // ---- 読み出し
  std::wstring lineText(LineNo line) const;           // 改行を含まない。範囲の外は端の行に寄せる
  std::wstring_view lineView(LineNo line) const;      // lineText と同じ中身を写さずに見る。次の書き換えまで有効
  // 行の中の書記素 i の頭の UTF-16 の位置（行頭 0・改行を含まない。大きさは書記素の数 + 1）。1 書記素ずつ toU16 を引くより速い
  void lineOffsets(LineNo line, std::vector<std::uint32_t>& out) const;
  std::wstring substring(Pos start, Pos end) const;   // start > end は入れ替える。範囲の外の検査は呼び手（concepts §3.2 の文言は Commands）
  Chunk chunkAt(U16 u) const;                         // u を含む葉の塊（UText の access）
  // 行 [first, first+count) の文字と行頭の位置をまとめて返す（描画の写し・JS の読み取りの写しが 1 回で取る）
  void lines(LineNo first, LineNo count, std::vector<std::wstring>& texts, std::vector<Pos>& starts) const;

  // ---- 書き換え（取り消しの記録と目印の追従を同じ所で行う）。読み取り専用の検査は呼び手（Buffer）。
  Status insert(Pos at, std::wstring_view s);
  Status erase(Pos start, Pos end);
  Status replace(Pos start, Pos end, std::wstring_view s);
  // 本文の全体の置き換え（読み直し・特別なバッファの作り直し）。取り消しの記録を捨てる（concepts §6.1）。
  void resetContent(std::wstring_view s);

  // ---- 目印
  MarkerId addMarker(Pos p, InsertionType type = InsertionType::Stay);
  void removeMarker(MarkerId m);
  Pos markerPos(MarkerId m) const;
  void setMarker(MarkerId m, Pos p);

  // ---- 取り消し（concepts §6。差分だけを記録し、本文を写して比べない）
  void undoBoundary();                // 区切り（コマンドの前に Commands が入れる。連続入力の結合も Commands が決める）
  void setUndoRecording(bool on);     // 端末のバッファは記録しない
  bool canUndo() const;
  Result<Pos> undoOnce();             // 1 回分を戻し、ポイントの行き先を返す。尽きたら "No further undo information"
  // 取り消しの記録の「いまの状態の印」。同じ印なら同じ本文（取り消しで保存した状態まで戻ったかを知る。Emacs の primitive-undo の `(t . TIME)`）。
  // 記録を捨てた（resetContent・記録しない書き換え）後は新しい印になり、前の印とは決して一致しない。
  std::uint64_t undoMark() const;

  // ---- 差分の購読
  // since より後の差分。古すぎて捨てた差分を含むなら空で、truncated が真（読み手は全部を作り直す）。
  std::span<const Change> changesSince(Version since, bool& truncated) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// 文字列を位置の単位（書記素）で数える（nem.charCount・js-api §3.1）。本文と同じ icu.dll で数える（V8 の Intl.Segmenter は ICU の版が違うので使わない）。
Pos graphemeCount(std::wstring_view s);

// ---- 検索の口（ICU の uregex を UText で木に直接当てる。本文を写さない）
struct SearchSpec {
  std::wstring pattern;
  bool regex = false;      // ICU の書き方（Emacs 流は保留）
  bool caseFold = false;   // 大文字小文字の扱いは呼び手（case-fold-search と smart case）が決めて渡す
  bool backward = false;
};
struct Match {
  Pos start = 0;
  Pos end = 0;
  std::vector<std::pair<Pos, Pos>> groups;  // 組。添字 = 組の番号（[0] は一致の全体）。無い組は {-1,-1}
};
// from から limit（含まない）までで最初の一致。端が書記素の途中なら次の書記素の頭へ寄せる（concepts §3.1）。
// 前へ: from <= 頭、終わり <= limit。無ければ value は nullopt（誤りではない）。
// 後ろへ（spec.backward）: from がポイント、limit は下の端（limit <= from。ふつうは 0）。
//   文字列も正規表現も「終わりが from 以下」（from を越える一致は採らない。Emacs の re-search-backward。features §9）の一致のうち、頭が最も後ろのもの。
//   頭が from（空の一致）でもよい。
// 文字列の検索は両端が書記素の境目の一致だけ。空のパターン・読めないパターンは誤り（文言は features §9・§12）。
Result<std::optional<Match>> search(const Text& t, const SearchSpec& spec, Pos from, Pos limit);
// 大小の区別の規則（features §11）: パターンに大文字があるか。正規表現ではエスケープの文字を数えない。
// caseFold には !patternHasUppercase(pattern, regex) を渡す（case-fold-search が入っているとき）。
bool patternHasUppercase(std::wstring_view pattern, bool regex);
// ICU の置換の書き方（$0・$1・${名前}・\ で次の 1 字）を、一致の組で展開する（query-replace-regexp。置き換える前の本文に対して呼ぶ）。
std::wstring expandReplacement(const Text& t, const SearchSpec& spec, const Match& match, std::wstring_view tmpl);
// 全置換用: 一致を 1 回の走査で全部集める（新しい本文は呼び手が 1 回で組み、取り消しは 1 件の束）。
Result<std::vector<Match>> searchAll(const Text& t, const SearchSpec& spec, Pos from, Pos limit);

}  // namespace nem::text
