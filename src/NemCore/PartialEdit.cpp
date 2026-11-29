// NemCore: 部分編集の実装（concepts.md §13.2。nem.mac の PartialEdit.swift と同じ規則）。
#include "NemCore/PartialEdit.h"
#include "NemCore/RegexSearch.h"
#include "NemCore/Value.h"

#include <algorithm>

namespace nem {

namespace {

bool startsWith(const std::wstring& s, const std::wstring& p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

std::wstring numStr(long long n) { return std::to_wstring(n); }

std::wstring rightAlign(long long n, size_t width) {
    std::wstring s = numStr(n);
    if (s.size() < width) s.insert(0, width - s.size(), L' ');
    return s;
}

void requireWritable(const Buffer& b) {
    if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name());
}

std::wstring joinStrings(const std::vector<std::wstring>& v, const std::wstring& sep) {
    std::wstring out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += sep;
        out += v[i];
    }
    return out;
}

std::wstring trimRight(const std::wstring& s) {
    size_t e = s.size();
    while (e > 0 && (s[e - 1] == L' ' || s[e - 1] == L'\t')) --e;
    return s.substr(0, e);
}

std::wstring trimBoth(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r' || s[b] == L'\n')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r' || s[e - 1] == L'\n')) --e;
    return s.substr(b, e - b);
}

// 数字を読む。読めなければ false。
bool readNumber(const std::wstring& s, size_t& i, long long& out) {
    size_t j = i;
    long long v = 0;
    while (j < s.size() && s[j] >= L'0' && s[j] <= L'9') {
        v = v * 10 + (s[j] - L'0');
        if (v > 1000000000000LL) v = 1000000000000LL;
        ++j;
    }
    if (j == i) return false;
    out = v;
    i = j;
    return true;
}

// `@@ -<行>[,<数>] +<行>[,<数>] @@` を読む。読めなければ false。数が省かれれば 1。
bool parseHunkHeader(const std::wstring& line, PatchHunk& h) {
    size_t i = 0;
    if (!startsWith(line, L"@@ -")) return false;
    i = 4;
    long long os = 0, oc = 1, ns = 0, nc = 1;
    if (!readNumber(line, i, os)) return false;
    if (i < line.size() && line[i] == L',') {
        ++i;
        if (!readNumber(line, i, oc)) return false;
    }
    if (line.compare(i, 2, L" +") != 0) return false;
    i += 2;
    if (!readNumber(line, i, ns)) return false;
    if (i < line.size() && line[i] == L',') {
        ++i;
        if (!readNumber(line, i, nc)) return false;
    }
    if (line.compare(i, 3, L" @@") != 0) return false;
    h.oldStart = os;
    h.newStart = ns;
    h.oldCount = oc;
    h.newCount = nc;
    return true;
}

} // namespace

// ---- 行 ----

std::vector<std::wstring> splitLines(const std::wstring& text) {
    std::vector<std::wstring> out;
    size_t start = 0;
    for (;;) {
        const size_t nl = text.find(L'\n', start);
        if (nl == std::wstring::npos) {
            out.push_back(text.substr(start));
            break;
        }
        out.push_back(text.substr(start, nl - start));
        start = nl + 1;
    }
    return out;
}

// ---- buffer-lines ----

std::wstring bufferLines(const Buffer& b, long long start, long long count) {
    const std::vector<std::wstring> lines = splitLines(b.text());
    const long long total = static_cast<long long>(lines.size());
    const long long s = std::max<long long>(1, start);
    const long long n = std::max<long long>(1, std::min<long long>(2000, count));
    if (s > total) return L"（" + b.name() + L" は全 " + numStr(total) + L" 行。" + numStr(s) + L" 行目はありません）";
    const long long last = std::min(total, s + n - 1);
    const size_t w = numStr(last).size();
    std::wstring out = b.name() + L": " + numStr(s) + L"-" + numStr(last) + L" 行目 / 全 " + numStr(total) + L" 行\n";
    for (long long l = s; l <= last; ++l) {
        out += rightAlign(l, w) + L"| " + lines[static_cast<size_t>(l - 1)] + L"\n";
    }
    return out;
}

// ---- search-lines ----

std::wstring searchLines(const Buffer& b, const std::wstring& regexp, long long limit) {
    std::unique_ptr<search::Regex> re;
    try {
        re = std::make_unique<search::Regex>(regexp);
    } catch (const search::Error& e) {
        throw NemError(e.message);
    }
    const std::vector<std::wstring> lines = splitLines(b.text());
    const long long total = static_cast<long long>(lines.size());
    const long long lim = std::max<long long>(1, limit);
    std::vector<std::wstring> out;
    long long hits = 0;
    for (long long l = 0; l < total; ++l) {
        search::GraphemeText gt(lines[static_cast<size_t>(l)]);
        std::optional<search::Range> m;
        try {
            m = re->find(gt, 0, true);
        } catch (const search::Error& e) {
            throw NemError(e.message);
        }
        if (!m.has_value()) continue;
        ++hits;
        if (static_cast<long long>(out.size()) < lim) out.push_back(numStr(l + 1) + L"| " + lines[static_cast<size_t>(l)]);
    }
    if (hits == 0) return L"（合う行はありません。全 " + numStr(total) + L" 行）";
    std::wstring s = joinStrings(out, L"\n");
    if (hits > lim) s += L"\n…ほか " + numStr(hits - lim) + L" 件";
    s += L"\n（" + numStr(hits) + L" 件 / 全 " + numStr(total) + L" 行）";
    return s;
}

// ---- replace-text ----

std::wstring replaceText(Buffer& b, const std::wstring& oldText, const std::wstring& newText, bool all) {
    requireWritable(b);
    if (oldText.empty()) throw NemError(L"old が空です");

    // 書記素の境界に揃った一致だけを、頭から重ならないように数える（UTF-16 の位置）。
    const std::wstring& text = b.text();
    const std::vector<size_t> bounds = graphemeBoundaries(text);
    auto onBoundary = [&](size_t off) { return std::binary_search(bounds.begin(), bounds.end(), off); };
    std::vector<size_t> found; // UTF-16 のオフセット
    size_t i = 0;
    while (i + oldText.size() <= text.size()) {
        const size_t p = text.find(oldText, i);
        if (p == std::wstring::npos) break;
        if (onBoundary(p) && onBoundary(p + oldText.size())) {
            found.push_back(p);
            i = p + oldText.size();
        } else {
            i = p + 1;
        }
    }
    if (found.empty()) {
        throw NemError(L"old に合う所がありません（空白・字下げまで同じに。buffer-lines で今の中身を確かめる）");
    }
    // 書記素の位置（元のバッファ）
    std::vector<long long> pos;
    pos.reserve(found.size());
    for (size_t off : found) pos.push_back(b.graphemePosition(off));

    if (found.size() > 1 && !all) {
        std::vector<std::wstring> ls;
        for (size_t k = 0; k < pos.size() && k < 10; ++k) ls.push_back(numStr(b.lineOf(pos[k])) + L" 行目");
        throw NemError(L"old に合う所が " + numStr(static_cast<long long>(found.size())) + L" か所あります（" +
                       joinStrings(ls, L"・") + L"）。前後の行を含めて 1 か所に絞るか、all: true");
    }

    const long long oldG = static_cast<long long>(graphemeCount(oldText));
    const long long newG = static_cast<long long>(graphemeCount(newText));
    b.undoBoundary();
    for (size_t k = pos.size(); k-- > 0;) {
        b.deleteRange(pos[k], pos[k] + oldG);
        b.insert(pos[k], newText);
    }
    b.undoBoundary();

    // 行番号は置き換えた後のバッファでの、各置き換えの頭の行（k 番目の頭は元の位置に k × (new − old) を足す）
    const long long delta = newG - oldG;
    std::vector<std::wstring> ls;
    for (size_t k = 0; k < pos.size() && k < 10; ++k) {
        ls.push_back(numStr(b.lineOf(pos[k] + static_cast<long long>(k) * delta)) + L" 行目");
    }
    return L"ok: " + numStr(static_cast<long long>(pos.size())) + L" か所（" + joinStrings(ls, L"・") + L"）";
}

// ---- apply-patch ----

std::vector<PatchHunk> parseUnifiedDiff(const std::wstring& patch) {
    std::vector<PatchHunk> hunks;
    std::optional<PatchHunk> cur;
    long long gotOld = 0, gotNew = 0;

    std::vector<std::wstring> all = splitLines(patch);
    for (auto& l : all) {
        if (!l.empty() && l.back() == L'\r') l.pop_back();
    }
    static const wchar_t* const headerWords[] = {L"diff ", L"index ", L"new file", L"deleted file", L"similarity ",
                                                  L"rename ", L"old mode", L"new mode", L"Binary files", L"Only in "};
    auto endHunk = [&]() {
        if (cur.has_value()) hunks.push_back(std::move(*cur));
        cur.reset();
    };

    for (size_t i = 0; i < all.size(); ++i) {
        const std::wstring& line = all[i];
        if (startsWith(line, L"@@")) {
            endHunk();
            PatchHunk h;
            h.oldStart = 0; // 読めない @@ は頭 0・行数なし（Swift 版に揃える）
            if (!parseHunkHeader(line, h)) {
                h.oldStart = 0;
                h.newStart = 0;
                h.oldCount.reset();
                h.newCount.reset();
            }
            gotOld = gotNew = 0;
            cur = std::move(h);
            continue;
        }
        if (!cur.has_value()) continue; // 塊の外の見出し（diff・---・+++・index）は飛ばす
        bool isHeader = false;
        for (const wchar_t* w : headerWords) {
            if (startsWith(line, w)) { isHeader = true; break; }
        }
        if (isHeader) { endHunk(); continue; }
        if (startsWith(line, L"--- ") && i + 2 < all.size() && startsWith(all[i + 1], L"+++ ") && startsWith(all[i + 2], L"@@")) {
            const bool counted = (cur->oldCount.has_value() && cur->newCount.has_value())
                                     ? (gotOld >= *cur->oldCount && gotNew >= *cur->newCount)
                                     : true;
            if (counted) { endHunk(); continue; } // 次のファイルの見出し
        }
        if (!line.empty() && line[0] == L'\\') continue; // \ No newline at end of file
        if (!line.empty() && line[0] == L'+') {
            const std::wstring t = line.substr(1);
            cur->newLines.push_back(t);
            cur->ops.push_back({L'+', t});
            ++gotNew;
        } else if (!line.empty() && line[0] == L'-') {
            const std::wstring t = line.substr(1);
            cur->oldLines.push_back(t);
            cur->ops.push_back({L'-', t});
            ++gotOld;
        } else if (line.empty() || line[0] == L' ') { // 空の行は先頭の空白が落ちた文脈行
            const std::wstring t = line.empty() ? std::wstring() : line.substr(1);
            cur->oldLines.push_back(t);
            cur->newLines.push_back(t);
            cur->ops.push_back({L' ', t});
            ++gotOld;
            ++gotNew;
        } else {
            throw NemError(L"パッチの行が読めません（行頭は空白・+・- のどれか）: " + line);
        }
    }
    endHunk();

    // 末尾の空の文脈行（パッチの最後の改行で生じたもの）は捨てる
    for (auto& h : hunks) {
        while (!h.oldLines.empty() && h.oldLines.back().empty() && !h.newLines.empty() && h.newLines.back().empty() &&
               !h.ops.empty() && h.ops.back().kind == L' ') {
            h.oldLines.pop_back();
            h.newLines.pop_back();
            h.ops.pop_back();
        }
    }
    if (hunks.empty()) throw NemError(L"パッチに @@ の塊がありません（unified diff で書く）");
    return hunks;
}

std::optional<long long> locateHunk(const PatchHunk& h, const std::vector<std::wstring>& lines, long long hint) {
    const long long n = static_cast<long long>(h.oldLines.size());
    const long long total = static_cast<long long>(lines.size());
    if (n == 0) return std::min(std::max<long long>(0, hint), total);
    if (n > total) return std::nullopt;
    for (int loose = 0; loose < 2; ++loose) {
        std::vector<std::wstring> old = h.oldLines;
        if (loose) for (auto& s : old) s = trimRight(s);
        auto at = [&](long long i) {
            for (long long k = 0; k < n; ++k) {
                const std::wstring& l = lines[static_cast<size_t>(i + k)];
                if ((loose ? trimRight(l) : l) != old[static_cast<size_t>(k)]) return false;
            }
            return true;
        };
        const long long last = total - n;
        const long long h0 = std::min(std::max<long long>(0, hint), last);
        const long long maxD = std::max(h0, last - h0);
        for (long long d = 0; d <= maxD; ++d) {
            if (h0 - d >= 0 && at(h0 - d)) return h0 - d;
            if (d > 0 && h0 + d <= last && at(h0 + d)) return h0 + d;
        }
    }
    return std::nullopt;
}

std::wstring applyPatch(Buffer& b, const std::wstring& patch, std::wstring* echo) {
    requireWritable(b);
    const std::vector<PatchHunk> hunks = parseUnifiedDiff(patch);
    const std::vector<std::wstring> lines = splitLines(b.text());
    const long long total = static_cast<long long>(lines.size());

    struct Placed { long long start; const PatchHunk* hunk; };
    std::vector<Placed> placed;
    long long shift = 0;
    for (size_t i = 0; i < hunks.size(); ++i) {
        const PatchHunk& h = hunks[i];
        const long long hint = std::max<long long>(0, h.oldStart - 1 + shift);
        const std::optional<long long> at = locateHunk(h, lines, hint);
        if (!at.has_value()) {
            // 近い所を添えて返す（直し方の手がかり）
            std::wstring first;
            for (const auto& s : h.oldLines) {
                if (!trimBoth(s).empty()) { first = s; break; }
            }
            std::vector<std::wstring> near;
            if (!first.empty()) {
                const std::wstring key = trimBoth(first);
                for (long long l = 0; l < total && near.size() < 5; ++l) {
                    if (lines[static_cast<size_t>(l)].find(key) != std::wstring::npos) {
                        near.push_back(numStr(l + 1) + L": " + lines[static_cast<size_t>(l)]);
                    }
                }
            }
            throw NemError(L"塊 " + numStr(static_cast<long long>(i + 1)) + L"（@@ -" + numStr(h.oldStart) +
                           L"）が当たりません。文脈の行がバッファと一致しません" +
                           (near.empty() ? std::wstring() : L"。似た行: " + joinStrings(near, L" / ")) +
                           L"（buffer-lines で今の中身を読み直す）");
        }
        if (!placed.empty() && *at < placed.back().start + static_cast<long long>(placed.back().hunk->oldLines.size())) {
            throw NemError(L"塊 " + numStr(static_cast<long long>(i + 1)) + L" が前の塊と重なります（@@ の順に、重ならないように）");
        }
        placed.push_back({*at, &h});
        // 照合は元の行に対して行うので、ずれは「見つけた位置 − 書かれた位置」だけ（新旧の行数の差は足さない）
        shift = *at - (h.oldStart - 1);
    }

    // 下から当てる（上の位置がずれないように）。全体で 1 回の取り消し。
    b.undoBoundary();
    std::vector<std::wstring> notes;
    for (size_t k = placed.size(); k-- > 0;) {
        const long long at = placed[k].start;
        const PatchHunk& h = *placed[k].hunk;
        const long long lineCount = b.lineCount();
        const long long oldN = static_cast<long long>(h.oldLines.size());
        const long long startPos = at < lineCount ? b.lineStartOfLine(at + 1) : b.size();
        const long long endLine = at + oldN;
        long long endPos;
        if (h.oldLines.empty()) endPos = startPos;
        else if (endLine < lineCount) endPos = b.lineStartOfLine(endLine + 1);
        else endPos = b.size();

        // 新しい行: 文脈の行はバッファの元の行（行末の空白の違いを許して当てたときも元のまま）
        std::vector<std::wstring> newLines;
        long long idx = at;
        for (const PatchOp& op : h.ops) {
            if (op.kind == L' ') {
                newLines.push_back(idx < total ? lines[static_cast<size_t>(idx)] : op.text);
                ++idx;
            } else if (op.kind == L'-') {
                ++idx;
            } else {
                newLines.push_back(op.text);
            }
        }
        std::wstring ins = joinStrings(newLines, L"\n");
        // 置き換える範囲が改行で終わる（次の行がある）なら改行を付ける
        const bool endsWithNewline = h.oldLines.empty() ? true : endLine < lineCount;
        if (!h.newLines.empty() && endsWithNewline) ins += L"\n";
        if (h.oldLines.empty() && startPos == b.size() && b.size() > 0 && b.graphemeAt(b.size() - 1) != L"\n") {
            ins = L"\n" + ins;
        }
        if (endPos > startPos) b.deleteRange(startPos, endPos);
        if (!ins.empty()) b.insert(startPos, ins);
        notes.insert(notes.begin(), numStr(at + 1) + L" 行目: -" + numStr(oldN) + L" +" +
                                        numStr(static_cast<long long>(h.newLines.size())));
    }
    b.undoBoundary();

    if (echo) *echo = L"パッチを当てました: " + joinStrings(notes, L"、");
    return L"ok: " + joinStrings(notes, L", ") + L"（全 " + numStr(b.lineCount()) + L" 行）";
}

} // namespace nem
