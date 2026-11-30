// 色付けの本体（options-modes §3・AD-5）。規則は JS が渡すデータ（nem.defineMajorMode の syntax の形）で、
// 行に当てる処理はここ。描画のたびに JS を呼ばない。Win32 の窓・中核（Editor）に依存しない（NemText の部品）。
// 結果は顔の「名前」の区間。見た目（色）への解決と、コードブロックの背景の重ねは呼び手が行う。
// 位置は行の中の書記素の位置（行頭 0）。スレッド: 中核のスレッドだけが使う。
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "nem/Base.h"
#include "nem/Text.h"

namespace nem::text {

// 組み立てた規則（中身は Highlight.cpp）
struct Syntax;

// syntax の宣言を組み立てる。誤りは §3.1 の文言（「正規表現が読めません: …」ほか。モード名の接頭辞は呼び手が付ける）。
Status compileSyntax(const Value& spec, std::shared_ptr<const Syntax>& out);

// 規則のうち編集コマンドが読む分（コメントの書き方・語の記号。features §7・§14）
struct SyntaxInfo {
  std::vector<std::wstring> lineComment;
  std::wstring blockOpen, blockClose;  // ブロックコメントが無ければ空
  std::wstring extraWordChars;
  bool alignTables = false;  // 表の桁を揃えて見せる（display.md §6）
  bool codeBlock = false;    // 他の言語を埋め込むコードブロックがある
};
SyntaxInfo syntaxInfo(const Syntax& syntax);

// 色の区間 1 つ。face は空でありうる（コードブロックの背景だけ）。
// block が空でなければコードブロックの中: face の見た目に、block の顔の背景を重ね（背景があれば置き換え）、
// face の前景が既定なら block の前景を使う（§3.5）。
struct ColorSpan {
  Pos start = 0, end = 0;  // [start, end)
  std::wstring face;
  std::wstring block;
};

// 行の頭の状態: 0 普通・1 ブロックコメントの中・2 以上 コードブロックの中（2 + 言語の番号 × 2 + 中のブロックコメントか）
using LineState = std::uint16_t;

// 埋め込みの言語（コードブロック・nem.highlight）の規則を引く口。呼び手（中核のモードの登録簿）が入れる。
struct ModeLookup {
  // モードの規則（親をたどった結果）。無ければ nullptr。
  std::function<std::shared_ptr<const Syntax>(const std::wstring& mode)> syntaxOf;
  // ファイル名 → モード名（options-modes §2.4。無ければ空か "fundamental-mode"）
  std::function<std::wstring(const std::wstring& fileName)> modeForFileName;
  std::function<bool(const std::wstring& mode)> hasMode;
};

class HighlightEngine {
 public:
  HighlightEngine() = default;
  explicit HighlightEngine(ModeLookup lookup) : lookup_(std::move(lookup)) {}
  void setLookup(ModeLookup lookup) {
    lookup_ = std::move(lookup);
    embeddedSeen_.clear();  // モードの表は呼びの間にだけ変わらないと見なす
  }

  // 1 行（改行を含まない）を色付けする（コードブロックを含む）。out は重ならない・昇順。戻りは次の行の頭の状態。
  // paintLength: 行の頭からこの長さ（UTF-16・書記素の境目）だけを塗る。正規表現は行の全部に当てるので、塗った所の色は
  // 全部を塗るときと同じ。このとき戻り値（次の行の頭の状態）は塗った部分の終わりのもので、使わない
  LineState line(std::wstring_view text, LineState entry, const Syntax& syntax, std::vector<ColorSpan>& out,
                 std::size_t paintLength = std::wstring_view::npos);

  // line と同じ次の行の頭の状態だけを求める（色の区間は作らない。画面より前の行に使う）。
  LineState state(std::wstring_view text, LineState entry, const Syntax& syntax);

  // nem.highlight(code, lang)。各区間を <span class="f-<名前>"> で囲み、& < > をエスケープする。
  // classNameOf: 顔の名前 → クラスに使う名前（同じ見た目の顔は名前の順で最初の名前・§3.5）。空を返せば span を付けない。
  std::wstring toHtml(std::wstring_view code, std::wstring_view lang,
                      const std::function<std::wstring(const std::wstring& face)>& classNameOf);

 private:
  std::shared_ptr<const Syntax> embedded(const std::wstring& lang, const std::map<std::wstring, std::wstring>* aliases) const;
  // 行ごとに引くので覚える（引き直すと、コードブロックの 1 行ごとに言語の名前からモードを探し、ファイル名の正規表現を組み立てる）。
  std::shared_ptr<const Syntax> embeddedSeen(const std::wstring& lang, const std::map<std::wstring, std::wstring>* aliases);
  int languageIndex(const std::wstring& lang);

  ModeLookup lookup_;
  std::vector<std::wstring> languages_{std::wstring()};
  struct Embedded {
    const std::map<std::wstring, std::wstring>* aliases;
    std::wstring lang;
    std::shared_ptr<const Syntax> syntax;
  };
  std::vector<Embedded> embeddedSeen_;  // setLookup で捨てる
};

// バッファ 1 つの行ごとの状態と結果の覚え（jit-lock）。Text の差分（changesSince）を見て、直した行から付け直し、
// 行の頭の状態が前と同じになった直していない行は覚えを使う。
class HighlightCache {
 public:
  // 行 [first, first+count) の区間を返す（out の大きさは count。無い行は空）。syntax が nullptr なら全部空。
  // clip（あれば大きさ count）: second が 0 以上の行は [first, second) に掛かる区間だけを写す（とても長い行の区間は十万を超える）
  void lines(HighlightEngine& engine, const Text& text, const std::shared_ptr<const Syntax>& syntax, LineNo first, LineNo count,
             std::vector<std::vector<ColorSpan>>& out, const std::vector<std::pair<Pos, Pos>>* clip = nullptr);
  // 行 line の頭の状態（2 以上はコードブロックの中）
  LineState entryState(HighlightEngine& engine, const Text& text, const std::shared_ptr<const Syntax>& syntax, LineNo line);
  // 最初からやり直す（モードの定義し直し・埋め込みの言語の規則が変わった・本文を持ち替えた）
  void reset();

 private:
  struct Entry {
    LineState entry = 0, exit = 0;
    bool dirty = true;
    bool painted = false;  // spans が今の内容と entry に合っている（画面より前の行は状態だけ求める）
    bool exitKnown = false;  // exit が今の内容と entry に合っている（とても長い行は、後ろの行が要るまで求めない）
    Pos paintedTo = -1;      // 0 以上: 行の頭からこの書記素の前までだけを塗った（とても長い行）。-1 は行の全部
    std::vector<ColorSpan> spans;
  };
  void sync(const Text& text);

  std::vector<Entry> entries_;
  std::size_t valid_ = 0;  // 行 [0, valid_) は今の版で正しい
  Version seen_ = 0;
  std::shared_ptr<const Syntax> syntax_;
};

// モード名 → 規則の表（defineMajorMode の syntax を置く）。
class SyntaxTable {
 public:
  // spec が null なら外す。誤りなら表は変えない。
  Status define(const std::wstring& mode, const Value& spec);
  std::shared_ptr<const Syntax> find(const std::wstring& mode) const;
  // 定義のたびに増える（覚えを捨てる判定に使う）
  std::uint64_t generation() const { return generation_; }

 private:
  std::map<std::wstring, std::shared_ptr<const Syntax>> table_;
  std::uint64_t generation_ = 0;
};

}  // namespace nem::text
