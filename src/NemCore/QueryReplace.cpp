// NemCore: 置換の対話の本体（features.md §12・commands.md §9・台本 07）。
#include "NemCore/QueryReplace.h"

#include <algorithm>
#include <utility>

namespace nem::replace {

// ---- 探す・置き換える ----
std::optional<Range> QueryReplace::find(const QueryReplaceState& s, int from) {
    if (from > s.end) return std::nullopt;
    search::GraphemeText t(host_.text());
    if (s.regexp) {
        if (!re_) return std::nullopt;
        auto m = re_->find(t, from, true, Range{0, s.end});
        if (!m) return std::nullopt;
        Range r = *m;
        if (r.empty()) {
            // 空の一致は置き換えない（次の文字から探し直す）
            if (r.begin >= s.end) return std::nullopt;
            auto m2 = re_->find(t, r.begin + 1, true, Range{0, s.end});
            if (!m2) return std::nullopt;
            r = *m2;
            if (r.empty()) return std::nullopt;
        }
        return r;
    }
    auto r = search::findString(search::GraphemeText(s.from), t, from, true);
    if (!r || r->end > s.end) return std::nullopt;
    return r;
}

int QueryReplace::doReplace(QueryReplaceState& s) {
    if (!s.match) return host_.point();
    Range r = *s.match;
    std::wstring replacement = s.to;
    if (s.regexp && re_) {
        // 置換の書き方も ICU（$1・$0・\$）
        search::GraphemeText t(host_.text());
        if (auto rep = re_->replacement(t, r, s.to)) replacement = *rep;
    }
    host_.replaceRange(r, replacement);
    int newCount = search::GraphemeText(replacement).count();
    // 範囲の終わりは目印と同じに動く（削った分だけ縮み、入れた分だけ進む）
    s.end += newCount - (r.end - r.begin);
    ++s.replaced;
    s.match = Range{r.begin, r.begin + newCount};
    return r.begin + newCount;
}

// ---- 対話 ----
void QueryReplace::start(const std::wstring& from, const std::wstring& to, bool regexp, bool interactive) {
    // Emacs と同じく、読み取り専用なら尋ねる前に拒む
    if (host_.readOnly()) throw Error(L"Buffer is read-only: " + host_.bufferName());
    search::GraphemeText t(host_.text());
    // 領域が有効（強調されている）ときだけ、その中に限る
    std::optional<Range> region = host_.activeRegion();
    Range range = region ? *region : Range{host_.point(), t.count()};
    host_.deactivateMark();

    QueryReplaceState s;
    s.from = from;
    s.to = to;
    s.regexp = regexp;
    s.end = range.end;
    s.emitOnFinish = interactive;
    lastCount_ = 0;
    re_.reset();
    if (regexp) re_.emplace(from); // 読めなければ Error「正規表現が読めません: <パターン>」

    s.match = find(s, range.begin);
    if (!s.match) {
        host_.message(L"Replaced 0 occurrences");
        return;
    }
    host_.setPoint(s.match->end);
    state_ = std::move(s);
    echo();
}

void QueryReplace::echo() {
    if (!state_) return;
    const QueryReplaceState& s = *state_;
    host_.message(L"Query replacing " + std::wstring(s.regexp ? L"regexp " : L"") + s.from + L" with " + s.to + L": (? for help)");
}

void QueryReplace::advance(int from) {
    if (!state_) return;
    QueryReplaceState& s = *state_;
    if (s.match) s.history.push_back(s.match->begin);
    s.replacedHere = false;
    s.match = find(s, from);
    if (s.match) {
        host_.setPoint(s.match->end);
        echo();
    } else {
        finish();
    }
}

void QueryReplace::finish() {
    if (!state_) return;
    QueryReplaceState s = std::move(*state_);
    state_.reset();
    lastCount_ = s.replaced;
    // 記録の口へは、応答の列ごと 1 つの呼び出しとして流す（再生できる形・AD-2）
    if (s.emitOnFinish) {
        macro::Invocation inv(s.regexp ? L"query-replace-regexp" : L"query-replace",
                              {{L"from", macro::ArgValue::string(s.from)},
                               {L"to", macro::ArgValue::string(s.to)},
                               {L"answers", macro::ArgValue::string(s.answers)}});
        host_.emit(inv);
    }
    host_.message(L"Replaced " + std::to_wstring(s.replaced) + L" occurrence" + (s.replaced == 1 ? L"" : L"s"));
}

const wchar_t* QueryReplace::helpText() {
    return L"SPC/y 置換して次・, 置換して留まる・DEL/n 飛ばす・! 残りすべて・. 置換して終わる・^ 戻る・RET/q 終わる";
}

bool QueryReplace::handleKey(const std::wstring& key) {
    if (!state_) return false;
    try {
        QueryReplaceState& s = *state_;
        if (key == L"SPC" || key == L" " || key == L"y") {
            s.answers += L'y';
            int p = s.replacedHere ? (s.match ? s.match->end : host_.point()) : doReplace(s);
            // 置き換えた文字列の後ろへ（次の一致が無くて終えたときもそこに残る。Emacs と同じ）
            host_.setPoint(p);
            advance(p);
            return true;
        }
        if (key == L",") {
            s.answers += L',';
            if (!s.replacedHere) {
                host_.setPoint(doReplace(s));
                s.replacedHere = true;
            }
            host_.message(L"Query replacing " + s.from + L" with " + s.to + L": (replaced — SPC for next)");
            return true;
        }
        if (key == L"DEL" || key == L"n") {
            s.answers += L'n';
            advance(s.match ? s.match->end : host_.point());
            return true;
        }
        if (key == L"!") {
            s.answers += L'!';
            if (!s.replacedHere) doReplace(s);
            int p = s.match ? s.match->end : host_.point();
            s.replacedHere = false;
            while (auto m = find(s, p)) {
                s.match = m;
                p = doReplace(s);
            }
            host_.setPoint(p);
            finish();
            return true;
        }
        if (key == L".") {
            s.answers += L'.';
            if (!s.replacedHere) host_.setPoint(doReplace(s));
            finish();
            return true;
        }
        if (key == L"^") {
            if (s.history.empty()) {
                host_.beep();
                return true;
            }
            int prev = s.history.back();
            s.history.pop_back();
            s.answers += L'^';
            s.match = find(s, prev);
            s.replacedHere = false;
            if (s.match) host_.setPoint(s.match->end);
            echo();
            return true;
        }
        if (key == L"RET" || key == L"q") {
            s.answers += L'q';
            finish();
            return true;
        }
        if (key == L"C-g") {
            state_.reset();
            host_.message(L"Quit");
            return true;
        }
        if (key == L"?") {
            host_.message(helpText());
            return true;
        }
        if (search::GraphemeText(key).count() == 1) {
            host_.beep();
            return true;
        }
        finish();
        return false;
    } catch (...) {
        // 置換の誤りは対話を捨てて表に出す
        state_.reset();
        throw;
    }
}

// ---- 構造化の呼び出し ----
long long QueryReplace::run(const std::wstring& from, const std::wstring& to, bool regexp, const std::optional<std::wstring>& answers) {
    start(from, to, regexp, false);
    std::wstring a = answers ? *answers : std::wstring(L"!");
    for (wchar_t ch : a) {
        if (!state_) break;
        handleKey(std::wstring(1, ch));
    }
    if (state_) finish();
    return lastCount_;
}

} // namespace nem::replace
