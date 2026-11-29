// NemCore: 置換の対話（query-replace・query-replace-regexp。M-% / C-M-%）。Win32 の窓・描画に依存しない。
// 仕様: features.md §12、commands.md §9、台本 07。
// 中核の Editor・Marker が main にまだ無いので、ホストを仮の抽象で切る（接続の段で Editor に合わせる）。
#pragma once

#include "NemCore/Macros.h"
#include "NemCore/RegexSearch.h"

#include <optional>
#include <string>
#include <vector>

namespace nem::replace {

using Error = search::Error;
using Range = search::Range;

// 中核への口（仮）。
struct QueryReplaceHost {
    virtual ~QueryReplaceHost() = default;
    virtual std::wstring text() = 0;
    virtual int point() = 0;
    virtual void setPoint(int p) = 0;
    // 領域が有効（強調されている）ならその範囲（小さい方が begin）。無ければ nullopt。
    virtual std::optional<Range> activeRegion() = 0;
    virtual void deactivateMark() = 0;
    virtual bool readOnly() = 0;
    virtual std::wstring bufferName() = 0;
    // r（書記素の範囲）を text で置き換える（削って入れる）。取り消しの区切りは対話の全体で 1 回（呼ぶ側が囲む）。
    virtual void replaceRange(Range r, const std::wstring& text) = 0;
    virtual void message(const std::wstring& s) = 0;
    virtual void beep() = 0;
    // 記録の口（対話で終えたとき {from,to,answers} を 1 つの呼び出しとして流す。AD-2）。
    virtual void emit(const macro::Invocation& inv) = 0;
};

struct QueryReplaceState {
    std::wstring from;
    std::wstring to;
    bool regexp = false;
    // いまの一致（書記素の番号）。
    std::optional<Range> match;
    // 置換する範囲の終わり（領域があれば領域の終わり）。置換のたびに差分でずらす（目印の代わり）。
    int end = 0;
    // 「,」で置き換えたが、まだ次へ動いていない。
    bool replacedHere = false;
    // 応答の記録（y n ! . , ^ q）。マクロ・ツールではこの列で再生する。
    std::wstring answers;
    long long replaced = 0;
    // 「^」で戻るための、通った一致の頭。
    std::vector<int> history;
    // 終えたときに記録の口へ流す（対話のときだけ。構造化の呼び出しは呼び出し自体が記録される）。
    bool emitOnFinish = true;
};

class QueryReplace {
public:
    explicit QueryReplace(QueryReplaceHost& host) : host_(host) {}

    bool active() const { return state_.has_value(); }
    const QueryReplaceState* state() const { return state_ ? &*state_ : nullptr; }
    // 最後に終えた置換の数（構造化の呼び出しの戻り値）。
    long long lastCount() const { return lastCount_; }

    // 対話を始める。読み取り専用なら Error「Buffer is read-only: <名前>」。読めない正規表現は Error。
    // 一致が無ければ「Replaced 0 occurrences」と出して始めない。
    void start(const std::wstring& from, const std::wstring& to, bool regexp, bool interactive = true);
    // 対話中の応答（"y"・"SPC"・","・"n"・"DEL"・"!"・"."・"^"・"q"・"RET"・"C-g"・"?"）。
    // 処理したら true。false のときは置換を終えてあり、呼ぶ側がそのキーを普通に処理する。
    // 置換の誤りは対話を捨てて Error を投げる。
    bool handleKey(const std::wstring& key);
    // 終える（「Replaced N occurrence(s)」。対話なら記録の口へ流す）。
    void finish();

    // 構造化の呼び出し・マクロの再生: answers の列を流す（省略は "!"）。置き換えた数を返す。
    long long run(const std::wstring& from, const std::wstring& to, bool regexp, const std::optional<std::wstring>& answers);

    // 「?」の案内の文。
    static const wchar_t* helpText();

private:
    // from 以降の次の一致（範囲の終わりまで）。正規表現の空の一致は置き換えない（次の文字から探し直す）。
    std::optional<Range> find(const QueryReplaceState& s, int from);
    // いまの一致を置き換える。置き換えた後の位置を返す。
    int doReplace(QueryReplaceState& s);
    // 次の一致へ。無ければ終える。
    void advance(int from);
    void echo();

    QueryReplaceHost& host_;
    std::optional<QueryReplaceState> state_;
    std::optional<search::Regex> re_; // regexp のとき、from のコンパイル結果
    long long lastCount_ = 0;
};

} // namespace nem::replace
