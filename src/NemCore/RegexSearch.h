// NemCore: 検索（文字列・正規表現〈OS 同梱の ICU〉・isearch）。Win32 の窓・描画に依存しない。
// 仕様: features.md §9〜§12、commands.md §9.3、台本 07・20・21。
// 位置の単位は書記素（concepts.md §3.1）。UTF-16 の文字列を ICU の ubrk で書記素に切って番号を付ける。
#pragma once

#include "NemCore/Macros.h"

#include <exception>
#include <optional>
#include <string>
#include <vector>

struct URegularExpression; // icu.h（実装の中だけで使う）

namespace nem::search {

// 検索の誤り。文言は台本と一字一句同じ（中核の NemError に接続したら置き換える）。
struct Error : std::exception {
    std::wstring message;
    std::string utf8;
    explicit Error(std::wstring m);
    const char* what() const noexcept override { return utf8.c_str(); }
};

// 半開区間 [begin, end)（書記素の番号）。
struct Range {
    int begin = 0;
    int end = 0;
    bool empty() const { return begin == end; }
    bool operator==(const Range& o) const { return begin == o.begin && end == o.end; }
};

// UTF-16 の本文を書記素の番号で扱う（nem.mac の RegexText に当たる）。
class GraphemeText {
public:
    GraphemeText() = default;
    explicit GraphemeText(std::wstring text);

    const std::wstring& text() const { return text_; }
    // 書記素の数（位置の最大値）。
    int count() const { return static_cast<int>(u16_.size()) - 1; }
    // 書記素の番号 → UTF-16 の位置（count() なら全体の長さ）。
    int u16Offset(int charIndex) const;
    // UTF-16 の位置 → 書記素の番号（書記素の途中なら次の書記素。features.md §10）。
    int charIndex(int u16Offset) const;
    // 書記素 i の UTF-16 の文字列。
    std::wstring_view grapheme(int i) const;
    // 書記素の範囲の文字列。
    std::wstring substr(Range r) const;

private:
    std::wstring text_;
    std::vector<int> u16_; // 大きさは count()+1
};

// 文字列に大文字（Unicode の uppercase）があるか（文字列の検索。\ は普通の文字）。
bool stringHasUppercase(const std::wstring& s);
// 正規表現に大文字があるか。エスケープの文字（\S・\W・\p{..}・\x{..}・\uXXXX ほか）は数えない。\Q…\E の中は数える。
bool regexHasUppercase(const std::wstring& pattern);

// ICU の正規表現（複数行モード。大文字が無ければ大小を区別しない）。
class Regex {
public:
    // 読めなければ Error「正規表現が読めません: <パターン>」。
    explicit Regex(const std::wstring& pattern);
    ~Regex();
    Regex(const Regex&) = delete;
    Regex& operator=(const Regex&) = delete;

    const std::wstring& pattern() const { return pattern_; }

    // from から前（後ろ）へ探す。後ろへは「頭が from より前にある一致のうち最も後ろのもの」。
    // limit があればその範囲（書記素）の中だけ。
    std::optional<Range> find(const GraphemeText& t, int from, bool forward, std::optional<Range> limit = std::nullopt) const;

    // r にちょうど一致していれば、ICU の置換の書き方（$0・$1・\$）で template を展開した文字列を返す。
    std::optional<std::wstring> replacement(const GraphemeText& t, Range r, const std::wstring& tmpl) const;

private:
    std::wstring pattern_;
    URegularExpression* re_ = nullptr;
};

// 書記素の並びで query を探す（小文字だけなら大小を区別しない）。features.md §9「重なる一致」の規則。
std::optional<Range> findString(const GraphemeText& query, const GraphemeText& text, int from, bool forward);

// search-forward／search-backward の本体。移った位置を返す。count が負なら逆向き、0 なら動かない。
// 見つからなければ Error「Search failed: "<語>"」、空なら「検索する文字列が空です」。
int searchString(const GraphemeText& text, int point, const std::wstring& str, bool forward, long long count = 1);
// re-search-forward／re-search-backward の本体。空の一致はポイントにちょうど空なら 1 文字進める。
int searchRegex(const GraphemeText& text, int point, const std::wstring& regexp, bool forward, long long count = 1);

// ---- isearch（対話）。中核の Editor がまだ無いので、ホストを仮の抽象で切る ----
struct ISearchHost {
    virtual ~ISearchHost() = default;
    virtual std::wstring text() = 0;
    virtual int point() = 0;
    virtual void setPoint(int p) = 0;
    virtual void setMark(int p) = 0;
    virtual void message(const std::wstring& s) = 0;
    virtual void beep() = 0;
    // 記録の口（抜けたときの結果を search-forward などとして流す。commands.md §9.3）。
    virtual void emit(const macro::Invocation& inv) = 0;
};

struct ISearchState {
    bool forward = true;
    bool regexp = false;
    std::wstring query;
    int origin = 0;
    std::optional<Range> match;
    bool failing = false;
    bool incomplete = false;
    int steps = 0; // C-s／C-r で同じ向きに進んだ回数
};

class ISearch {
public:
    explicit ISearch(ISearchHost& host) : host_(host) {}

    bool active() const { return state_.has_value(); }
    const ISearchState* state() const { return state_ ? &*state_ : nullptr; }

    void start(bool forward, bool regexp = false);
    // 検索中のキー（"C-s"・"C-r"・"DEL"・"RET"・"C-g"・1 文字 ほか）。処理したら true。
    // false のときは検索を終えてあり、呼ぶ側がそのキーを普通に処理する。
    bool handleKey(const std::wstring& key);
    // 文字入力（IME の確定など）を検索語に足す。
    void append(const std::wstring& text);
    // 終える（RET と同じ）。記録の口へ結果を流す。
    void exit();

    // 始めた位置から再生していまのポイントに着く呼び出しの列（commands.md §9.3）。
    static std::vector<macro::Invocation> replayInvocations(const ISearchState& s, const GraphemeText& t, int target);

    // 前回の検索語（文字列と正規表現で別々）。
    std::wstring lastSearch;
    std::wstring lastRegexpSearch;

private:
    void echo();
    void searchFrom(int from);

    ISearchHost& host_;
    std::optional<ISearchState> state_;
};

} // namespace nem::search
