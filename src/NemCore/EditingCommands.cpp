// NemCore: quit-window（q）・fill-paragraph（M-q）・dabbrev-expand（M-/）と、段落の範囲。
//   nem.mac の Dired.swift `quit-window`・EditingExtras.swift `paragraphLines`／`fillParagraph`・Dabbrev.swift に揃える
//   （features.md §1・§13、commands.md §5.2）。Win32 の窓・描画に依存しない。
#include "NemCore/Editor.h"
#include "NemCore/TerminalSession.h"

#include <algorithm>
#include <memory>
#include <set>

namespace nem {

namespace {

// Swift の CharacterSet.whitespaces（Unicode の Zs とタブ）。
bool isHorizontalSpace(wchar_t c) {
    return c == L' ' || c == L'\t' || c == 0x00A0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x202F ||
           c == 0x205F || c == 0x3000;
}

std::wstring trimSpaces(const std::wstring& s) {
    size_t a = 0, z = s.size();
    while (a < z && isHorizontalSpace(s[a])) ++a;
    while (z > a && isHorizontalSpace(s[z - 1])) --z;
    return s.substr(a, z - a);
}

// 書記素の並び。
std::vector<std::wstring> graphemes(const std::wstring& s) {
    std::vector<std::wstring> out;
    const std::vector<size_t> b = graphemeBoundaries(s);
    for (size_t i = 0; i + 1 < b.size(); ++i) out.push_back(s.substr(b[i], b[i + 1] - b[i]));
    return out;
}

// 全角（features.md §13: 最初の Unicode スカラー値が U+1100 以上。幅 2 として数える）。
bool isWide(const std::wstring& grapheme) {
    if (grapheme.empty()) return false;
    unsigned int c = grapheme[0];
    if (c >= 0xD800 && c <= 0xDBFF && grapheme.size() > 1) c = 0x10000 + ((c - 0xD800) << 10) + (grapheme[1] - 0xDC00);
    return c >= 0x1100;
}

long long columnsOf(const std::wstring& s) {
    long long n = 0;
    for (const auto& g : graphemes(s)) n += isWide(g) ? 2 : 1;
    return n;
}

// 行の頭の接頭辞: ^[ \t]*(?:(?://+|#+|;+|>+|\*|--)[ \t]?)?
std::wstring fillPrefix(const std::wstring& line) {
    auto blank = [](wchar_t c) { return c == L' ' || c == L'\t'; };
    size_t i = 0;
    while (i < line.size() && blank(line[i])) ++i;
    auto run = [&](wchar_t c) { size_t j = i; while (j < line.size() && line[j] == c) ++j; return j; };
    size_t end = i;
    if (line.compare(i, 2, L"//") == 0) end = run(L'/');
    else if (i < line.size() && (line[i] == L'#' || line[i] == L';' || line[i] == L'>')) end = run(line[i]);
    else if (i < line.size() && line[i] == L'*') end = i + 1;
    else if (line.compare(i, 2, L"--") == 0) end = i + 2;
    if (end > i && end < line.size() && blank(line[end])) ++end;
    return line.substr(0, end);
}

std::wstring lineText(const Buffer& b, long long line1) {
    const long long s = b.lineStartOfLine(line1);
    return b.substring(s, b.lineEnd(s));
}

void fillParagraph(Editor& e) {
    Buffer& b = e.currentBuffer();
    auto range = paragraphLines(b);
    if (!range) return;
    const Value opt = e.options.value(L"fill-column", e.currentBufferId());
    const long long width = std::max<long long>(10, opt.isInt() ? opt.i : 70);
    std::vector<std::wstring> lines;
    for (long long l = range->first; l <= range->second; ++l) lines.push_back(lineText(b, l));

    // 接頭辞: 1 行目は自分のもの。続きの行は 2 行目のもの（その印が 1 行目の印の頭と合わなければ、1 行目と 2 行目の共通の頭）
    const std::wstring first = fillPrefix(lines[0]);
    std::wstring prefix = first;
    if (lines.size() >= 2) {
        const std::wstring second = fillPrefix(lines[1]);
        auto marks = [](std::wstring p) {
            p.erase(std::remove_if(p.begin(), p.end(), [](wchar_t c) { return c == L' ' || c == L'\t'; }), p.end());
            return p;
        };
        if (marks(first).rfind(marks(second), 0) == 0) {
            prefix = second;
        } else {
            size_t n = 0;
            while (n < first.size() && n < second.size() && first[n] == second[n]) ++n;
            prefix = first.substr(0, n);
        }
    }

    // 行をつなぐ（全角どうしの境は空白を入れない）
    std::wstring joined;
    for (const auto& l : lines) {
        const std::wstring body = trimSpaces(l.substr(fillPrefix(l).size()));
        if (body.empty()) continue;
        if (!joined.empty()) {
            const auto before = graphemes(joined);
            const auto after = graphemes(body);
            if (!(isWide(before.back()) && isWide(after.front()))) joined += L" ";
        }
        joined += body;
    }

    // 語に割る（全角の文字は 1 字ずつ）
    std::vector<std::pair<std::wstring, bool>> tokens; // {語, 前に空白}
    std::wstring word;
    bool space = false;
    auto flush = [&] { if (!word.empty()) { tokens.emplace_back(word, space); word.clear(); space = false; } };
    for (const auto& g : graphemes(joined)) {
        if (g == L" ") { flush(); space = true; continue; }
        if (isWide(g)) { flush(); tokens.emplace_back(g, space); space = false; continue; }
        word += g;
    }
    flush();

    // 印だけの段落（`//` だけなど）は詰める語が無い。消さずにそのままにする
    if (tokens.empty()) {
        b.setPoint(b.lineEnd(b.lineStartOfLine(range->second)));
        return;
    }
    std::wstring out;
    std::wstring cur = first;
    bool empty = true;
    for (const auto& [text, spaceBefore] : tokens) {
        const std::wstring add = (empty || !spaceBefore ? std::wstring() : std::wstring(L" ")) + text;
        if (!empty && columnsOf(cur) + columnsOf(add) > width) {
            out += cur + L"\n";
            cur = prefix + text;
        } else {
            cur += add;
        }
        empty = false;
    }
    out += cur;

    const long long start = b.lineStartOfLine(range->first);
    const long long end = b.lineEnd(b.lineStartOfLine(range->second));
    if (b.substring(start, end) != out) {
        b.deleteRange(start, end);
        b.insert(start, out);
    }
    b.setPoint(start + static_cast<long long>(graphemeCount(out)));
}

// ---- M-/ ----

struct DabbrevState {
    long long start = 0;                  // 語の頭の位置
    std::wstring prefix;                  // 打ってあった頭
    std::vector<std::wstring> candidates; // 近い順・重複なし
    size_t index = 0;                     // いま入れている候補
};

// 1 書記素が語の文字か（文字・数字・_。モードの規則に語の記号があれば足す）。
bool isDabbrevChar(const std::wstring& grapheme, const std::set<wchar_t>& extra) {
    if (grapheme.empty()) return false;
    if (isWordChar(grapheme, 0)) return true;
    return grapheme.size() == 1 && extra.count(grapheme[0]) != 0;
}

struct Word { long long position; std::wstring text; };

std::vector<Word> wordsOf(const std::vector<std::wstring>& gs, const std::set<wchar_t>& extra) {
    std::vector<Word> out;
    size_t i = 0;
    while (i < gs.size()) {
        if (!isDabbrevChar(gs[i], extra)) { ++i; continue; }
        size_t j = i;
        std::wstring w;
        while (j < gs.size() && isDabbrevChar(gs[j], extra)) w += gs[j++];
        out.push_back({static_cast<long long>(i), w});
        i = j;
    }
    return out;
}

void dabbrevExpand(Editor& e, std::optional<DabbrevState>& state) {
    Buffer& b = e.currentBuffer();
    // 続けて押したら次の候補へ
    if (state && e.lastCommand == L"dabbrev-expand") {
        DabbrevState s = *state;
        const std::wstring cur = s.candidates[s.index];
        const long long curEnd = s.start + static_cast<long long>(graphemeCount(cur));
        if (b.substring(s.start, std::min(curEnd, b.size())) == cur && b.point() == curEnd) {
            ++s.index;
            const bool spent = s.index >= s.candidates.size();
            const std::wstring next = spent ? s.prefix : s.candidates[s.index];
            b.deleteRange(s.start, curEnd);
            b.insert(s.start, next);
            b.setPoint(s.start + static_cast<long long>(graphemeCount(next)));
            if (spent) { // 候補が尽きたら打ってあった頭に戻す
                state.reset();
                throw NemError(L"No further dynamic expansion for ‘" + s.prefix + L"’ found");
            }
            state = s;
            return;
        }
    }
    state.reset();

    std::set<wchar_t> extra;
    if (const SyntaxRules* rules = e.highlighter.rulesFor(e.modes.state(e.currentBufferId()).major)) extra = rules->extraWordChars;
    const std::vector<std::wstring> here = graphemes(b.text());
    const long long point = b.point();
    long long start = point;
    while (start > 0 && isDabbrevChar(here[static_cast<size_t>(start - 1)], extra)) --start;
    const std::wstring prefix = b.substring(start, point);
    if (prefix.empty()) throw NemError(L"No dynamic expansion for “” found");

    std::set<std::wstring> seen = {prefix};
    std::vector<std::wstring> candidates;
    auto take = [&](const std::wstring& w) {
        if (w.rfind(prefix, 0) == 0 && seen.insert(w).second) candidates.push_back(w);
    };
    // いまのバッファ: 打っている語は除き、前は近い順・後ろは近い順
    std::vector<Word> before, after;
    for (const Word& w : wordsOf(here, extra)) {
        const long long end = w.position + static_cast<long long>(graphemeCount(w.text));
        if ((w.position < point && end > start) || w.position == start) continue;
        (w.position < start ? before : after).push_back(w);
    }
    for (auto it = before.rbegin(); it != before.rend(); ++it) take(it->text);
    for (const Word& w : after) take(w.text);
    // ほかのバッファ: 最近使った順。端末と内部のバッファ（名前が空白で始まる）は見ない
    for (Buffer* other : e.buffersMostRecentFirst()) {
        if (other == &b || other->majorMode == L"terminal-mode" || e.terminalHost().find(other) != nullptr) continue;
        if (!other->name().empty() && other->name()[0] == L' ') continue;
        for (const Word& w : wordsOf(graphemes(other->text()), extra)) take(w.text);
    }
    if (candidates.empty()) throw NemError(L"No dynamic expansion for ‘" + prefix + L"’ found");

    b.deleteRange(start, point);
    b.insert(start, candidates[0]);
    b.setPoint(start + static_cast<long long>(graphemeCount(candidates[0])));
    state = DabbrevState{start, prefix, std::move(candidates), 0};
}

void def(CommandRegistry& reg, const wchar_t* name, const wchar_t* doc, bool modifying, std::function<Value(const CallContext&)> body) {
    Command c;
    c.name = name;
    c.doc = doc;
    c.returnType = L"null";
    c.recordable = true;
    c.remote = L"write";
    c.modifying = modifying;
    c.body = std::move(body);
    reg.define(std::move(c));
}

} // namespace

std::optional<std::pair<long long, long long>> paragraphLines(const Buffer& b) {
    auto blank = [&](long long line1) { return trimSpaces(lineText(b, line1)).empty(); };
    const long long count = b.lineCount();
    long long l = b.lineOf(b.point());
    while (l <= count && blank(l)) ++l; // 空の行に居るときは次の段落
    if (l > count) return std::nullopt;
    long long s = l, t = l;
    while (s > 1 && !blank(s - 1)) --s;
    while (t < count && !blank(t + 1)) ++t;
    return std::make_pair(s, t);
}

void registerEditingCommands(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;

    def(reg, L"quit-window", L"この窓から今のバッファを外し、前のバッファを出す（q）", false,
        [E](const CallContext&) -> Value {
            Buffer& b = E->currentBuffer();
            Buffer* other = E->otherBufferFor(&b);
            if (other && other != &b) E->switchToBuffer(other->name());
            E->buryBuffer(b); // 外したバッファは最も古い側へ（C-x b の既定にならないように）
            return Value::null();
        });

    def(reg, L"fill-paragraph", L"段落を fill-column の幅に詰め直す（M-q。行頭の // や # はそろえる）", true,
        [E](const CallContext&) -> Value { fillParagraph(*E); return Value::null(); });

    auto state = std::make_shared<std::optional<DabbrevState>>();
    def(reg, L"dabbrev-expand", L"ポイントの前の語を、バッファにある語で補う（M-/。続けて押すと次の候補。近い順: 前 → 後ろ → ほかのバッファ）", true,
        [E, state](const CallContext&) -> Value { dabbrevExpand(*E, *state); return Value::null(); });
}

} // namespace nem
