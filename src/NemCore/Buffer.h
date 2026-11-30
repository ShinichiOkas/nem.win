// NemCore: バッファ（concepts.md §2〜§6）。Win32 の窓・描画に依存しない。
//   本文は UTF-16（std::wstring）。位置は書記素（拡張書記素クラスタ）単位の 0 始まり（§3.1）。
//   ポイント・マークは編集に追従する目印（§3.5）。取り消しの記録はバッファごと（§6）。
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// 書記素の境界（UAX #29 の近似。CR LF は 1 クラスタ・サロゲート・結合文字・ZWJ・異体字選択子・国旗・肌の色）。
//   W-13: OS の ICU にはリンクせず自前で数える（版の差で新しい絵文字が食い違うことはありうる）。
// 戻り値は UTF-16 のオフセットの列（先頭 0 … 末尾 size を含む。要素数 = 書記素の数 + 1）。
std::vector<size_t> graphemeBoundaries(const std::wstring& text);
// 書記素の数。
size_t graphemeCount(const std::wstring& text);
// 語の文字か（Unicode の文字 L*・数字 N*・`_`。§3.4）。c は UTF-16 の 1 単位（サロゲートは上位で判定）。
bool isWordChar(const std::wstring& text, size_t utf16Index);

// 編集に追従する目印（§3.5）。位置は書記素単位。
struct Marker {
    long long position = 0;
    bool insertionType = false; // true なら、ちょうどの位置への挿入で後ろへずれる
};

// 取り消しの記録 1 件（§6.1）。
struct UndoRecord {
    enum class Kind { Boundary, Insert, Delete };
    Kind kind = Kind::Boundary;
    long long position = 0;  // 書記素単位
    std::wstring text;       // Insert: 入れた文字列、Delete: 消した文字列
};

class Buffer {
public:
    explicit Buffer(std::wstring name = L"*scratch*");

    // ---- 名前・属性 ----
    const std::wstring& name() const { return name_; }
    void setName(std::wstring n) { name_ = std::move(n); }
    bool modified() const { return modified_; }
    void setModified(bool m) { modified_ = m; }
    bool readOnly() const { return readOnly_; }
    void setReadOnly(bool r) { readOnly_ = r; }
    const std::wstring& filePath() const { return filePath_; }
    void setFilePath(std::wstring p) { filePath_ = std::move(p); }
    const std::wstring& defaultDirectory() const { return defaultDirectory_; }
    void setDefaultDirectory(std::wstring d) { defaultDirectory_ = std::move(d); }
    std::wstring majorMode = L"fundamental-mode";

    // ---- 本文 ----
    const std::wstring& text() const { return text_; }
    // 本文を書き換えるたびに増える番号（本文を比べずに変化を知る。プレビューの追従）。
    unsigned long long changeTick() const { return changeTick_; }
    // 本文の全体を置き換える。記録を捨て、目印を丸め、modified を下ろす（§6.1「全体の置き換えは記録を捨てる」・§2.6）。
    void setText(const std::wstring& t);
    // 末尾に足す（最小版の互換。挿入として記録する）。
    void append(const std::wstring& t);
    // 書記素の数（§3.1 の size）。
    long long size() const;
    size_t length() const { return static_cast<size_t>(size()); }

    // ---- 位置の変換 ----
    long long clamp(long long position) const; // 0…size に丸める
    size_t utf16Offset(long long graphemePosition) const; // 書記素の位置 → UTF-16 のオフセット
    long long graphemePosition(size_t utf16Offset) const; // UTF-16 のオフセット → 書記素の位置（途中なら次の書記素の頭）
    std::wstring substring(long long start, long long end) const; // 書記素の範囲。start > end は入れ替える
    std::wstring graphemeAt(long long position) const; // position の書記素 1 つ（範囲外なら空）

    // ---- 行と桁（§3.3） ----
    long long lineCount() const;                  // 改行の数 + 1
    long long lineOf(long long position) const;   // 1 始まりの行番号
    long long lineStart(long long position) const; // その行の頭の位置
    long long lineEnd(long long position) const;   // その行の `\n` の前（最後の行なら size）
    long long lineStartOfLine(long long line) const; // 1 始まりの行番号 → 行の頭（1…行数に丸める）
    // first 行目から last 行目まで（1 始まり。first は 1…行数に丸め、行数を超える分は出さない）の行の頭。各行の lineStartOfLine と同じ値を、
    //   先頭を 1 回探して続けてたどる（描画で見えている行の分をまとめて引く）。
    std::vector<long long> lineStarts(long long first, long long last) const;
    long long columnOf(long long position) const;  // 0 始まりの桁（書記素の数）

    // ---- 編集（書記素の位置で。目印を追従させ、取り消しに記録し、modified を立てる） ----
    void insert(long long position, const std::wstring& t);
    std::wstring deleteRange(long long start, long long end);

    // ---- 目印 ----
    std::shared_ptr<Marker> makeMarker(long long position, bool insertionType = false);
    // ポイントとマーク（マークはバッファごとに 1 つ。§4.1）
    long long point() const { return point_->position; }
    void setPoint(long long p) { point_->position = clamp(p); }
    std::optional<long long> mark() const;
    void setMark(long long p);
    void clearMark();
    bool markActive = false;
    // 上下移動の目標の桁（§3.3 goal column）。上下以外のコマンドで忘れる。
    std::optional<long long> goalColumn;

    // 変更の通知（insert・deleteRange・setText の後に、変更の位置〈書記素〉を渡す。色付け Highlighter::noteChange の配線に使う）。
    std::function<void(const Buffer&, long long position)> onChanged;

    // ---- 取り消し（§6） ----
    void undoBoundary();          // 直前が区切りか、記録が空なら足さない
    bool canUndo() const;
    // 直近の 1 回分を戻し、ポイントを置く位置を返す。記録が尽きていれば nullopt。取り消しそのものは記録しない。
    std::optional<long long> undoOnce();
    void clearUndo() { undo_.clear(); }
    const std::vector<UndoRecord>& undoRecords() const { return undo_; }

private:
    void invalidate() { boundariesValid_ = false; lineCount_ = -1; ++changeTick_; } // text_ を書き換えたら必ず呼ぶ
    unsigned long long changeTick_ = 0;
    const std::vector<size_t>& boundaries() const;
    void adjustMarkersForInsert(long long position, long long count);
    void adjustMarkersForDelete(long long start, long long end);
    void record(UndoRecord r);

    std::wstring name_;
    std::wstring text_;
    std::wstring filePath_;
    std::wstring defaultDirectory_;
    bool modified_ = false;
    bool readOnly_ = false;

    mutable std::vector<size_t> boundaries_;
    mutable bool boundariesValid_ = false;
    mutable long long lineCount_ = -1; // 覚えた行数（-1 は未計算）

    std::vector<std::weak_ptr<Marker>> markers_;
    std::shared_ptr<Marker> point_;
    std::shared_ptr<Marker> mark_; // 無ければ nullptr

    std::vector<UndoRecord> undo_;
    bool recording_ = true; // undoOnce の間は記録しない
};

} // namespace nem
