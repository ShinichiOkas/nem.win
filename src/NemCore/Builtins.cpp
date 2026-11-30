// NemCore: 台本 01〜06 が使うコマンドの本実装（movement・kill・yank・undo・mark/領域・前置引数・状態を読むもの）。
//   名前・引数・型・既定値・戻り値の型は generated/registry.json に一致させる。Win32 の窓・描画に依存しない。
//   台本に無いコマンドは SurvivalCommands.cpp の defineUnimplemented のまま。
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h" // keyboard-quit がマクロの記録をやめる

#include <algorithm>

namespace nem {

namespace {

// ---- 補助 ----

long long absll(long long v) { return v < 0 ? -v : v; }

// 位置 p の次の語の終わり（語でない文字を飛ばし、続く語の終わりへ）。見つからなければ -1。
long long forwardWordEnd(const Buffer& b, long long p) {
    long long n = b.size();
    while (p < n && !isWordChar(b.text(), b.utf16Offset(p))) ++p;
    if (p >= n) return -1;
    while (p < n && isWordChar(b.text(), b.utf16Offset(p))) ++p;
    return p;
}

// 位置 p の前の語の頭。見つからなければ -1。
long long backwardWordStart(const Buffer& b, long long p) {
    while (p > 0 && !isWordChar(b.text(), b.utf16Offset(p - 1))) --p;
    if (p <= 0) return -1;
    while (p > 0 && isWordChar(b.text(), b.utf16Offset(p - 1))) --p;
    return p;
}

// count 回 forward-word（負なら逆向き）。端に着いたら動けた所まで動いて返す。
long long wordTarget(const Buffer& b, long long from, long long count) {
    long long p = from;
    for (long long k = 0; k < absll(count); ++k) {
        long long q = (count > 0) ? forwardWordEnd(b, p) : backwardWordStart(b, p);
        if (q < 0) return (count > 0) ? b.size() : 0;
        p = q;
    }
    return p;
}

Value regionValue(Editor& ed) {
    Buffer& b = ed.currentBuffer();
    auto m = b.mark();
    if (!m) return Value::null();
    long long p = b.point();
    long long s = std::min(p, *m), e = std::max(p, *m);
    Value v = Value::obj();
    v.set(L"start", Value::integer(s));
    v.set(L"end", Value::integer(e));
    v.set(L"text", Value::string(b.substring(s, e)));
    v.set(L"active", Value::boolean(b.markActive));
    return v;
}

// 領域（マークがあれば有効でなくても使う。§4.4）。マークが無ければ誤り。
std::pair<long long, long long> requireRegion(Editor& ed) {
    Buffer& b = ed.currentBuffer();
    auto m = b.mark();
    if (!m) throw NemError(L"The mark is not set now, so there is no region");
    long long p = b.point();
    return {std::min(p, *m), std::max(p, *m)};
}

void throwIfNegative(const wchar_t* /*name*/, long long count) {
    if (count < 0) throw NemError(L"Negative repetition argument " + std::to_wstring(count));
}

// 挿入（self-insert-command・insert・yank 共通）。ポイントに入れ、ポイントを後ろへ。
void insertAtPoint(Buffer& b, const std::wstring& text) {
    if (text.empty()) return;
    long long p = b.point();
    // ポイントの目印は「ちょうどの位置への挿入でずれない」ので、入れた後に明示的に進める。
    long long before = b.size();
    b.insert(p, text);
    long long grown = b.size() - before;
    b.setPoint(p + grown);
    // 挿入の先頭と末尾が書記素にまたがって結合した場合（結合文字）も size の差で追従する。
}

// 行（1 始まり）の頭の空白を桁 col に書き換える（options-modes.md §2.9）。
//   indent-tabs-mode が真なら 桁 ÷ tab-width 個のタブ＋余りの空白、偽なら空白だけ。同じなら書き換えない。
//   ポイントが字下げの中（空白の上）にあれば字下げの直後へ、字下げより後ろにあれば同じ文字の上に保つ。負の桁は 0。
void reindentLine(Editor& e, Buffer& b, long long line1, long long col) {
    if (col < 0) col = 0;
    BufferId id = &b;
    Value tw = e.options.value(L"tab-width", id);
    Value itm = e.options.value(L"indent-tabs-mode", id);
    long long tabWidth = (tw.isInt() && tw.i > 0) ? tw.i : 8;
    bool useTabs = itm.isBool() && itm.b;
    std::wstring ws;
    if (useTabs) {
        ws.assign(static_cast<size_t>(col / tabWidth), L'\t');
        ws.append(static_cast<size_t>(col % tabWidth), L' ');
    } else {
        ws.assign(static_cast<size_t>(col), L' ');
    }
    long long start = b.lineStartOfLine(line1);
    long long end = b.lineEnd(start);
    long long wsEnd = start;
    while (wsEnd < end) {
        std::wstring g = b.graphemeAt(wsEnd);
        if (g == L" " || g == L"\t") ++wsEnd; else break;
    }
    if (b.substring(start, wsEnd) == ws) return;
    long long p = b.point();
    b.deleteRange(start, wsEnd);
    b.insert(start, ws);
    long long newEnd = start + static_cast<long long>(ws.size());   // 空白・タブは 1 書記素ずつ
    if (p >= start && p <= wsEnd) b.setPoint(newEnd);
    else if (p > wsEnd) b.setPoint(p + (newEnd - wsEnd));
    else b.setPoint(p);
}

// モードの字下げ（ModeRegistry の解決子。TAB・RET・electric のときだけ呼ぶ。AD-5）で行 line1（1 始まり）を字下げし直す。
//   字下げしたら true。列に indent が無い・数以外を返した → false。
//   JS の誤り（NemError「indent: JS error: …」）→ その文言をエコーにして false（コマンドは続ける。§2.9）。
bool indentLineByMode(Editor& e, Buffer& b, long long line1) {
    std::optional<long long> col;
    try {
        col = e.modes.indentColumn(&b, line1 - 1);   // JS の indent(line) は 0 始まり
    } catch (const NemError& err) {
        e.echo(err.message);
        return false;
    }
    if (!col) return false;
    reindentLine(e, b, line1, *col);
    return true;
}

// 前置引数の数字（digit-argument・negative-argument で使う）。
// キーの名前から数を読む。M-3 のようなキー名は Editor の外（キーの処理）が渡す。
} // namespace

void registerBuiltins(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;

    auto defCount = [&](const wchar_t* name, const wchar_t* doc, std::function<void(Editor&, long long)> fn) {
        reg.define(name, doc, {Param::count()}, L"null", true,
                   [E, fn](const CallContext& c) { fn(*E, c.integer(L"count", 1)); return Value::null(); });
    };
    auto defPlain = [&](const wchar_t* name, const wchar_t* doc, bool recordable, const wchar_t* returnType,
                        std::function<Value(Editor&, const CallContext&)> fn, std::vector<Param> params = {}) {
        reg.define(name, doc, std::move(params), returnType, recordable,
                   [E, fn](const CallContext& c) { return fn(*E, c); });
    };

    // ---- 移動 ----

    defCount(L"forward-char", L"ポイントを count 書記素だけ前へ（負なら後ろへ）。端を越えると端まで動いて誤り", [](Editor& e, long long n) {
        Buffer& b = e.currentBuffer();
        long long target = b.point() + n;
        if (target > b.size()) { b.setPoint(b.size()); throw NemError(L"End of buffer"); }
        if (target < 0) { b.setPoint(0); throw NemError(L"Beginning of buffer"); }
        b.setPoint(target);
    });
    defCount(L"backward-char", L"ポイントを count 書記素だけ後ろへ（負なら前へ）。端を越えると端まで動いて誤り", [](Editor& e, long long n) {
        Buffer& b = e.currentBuffer();
        long long target = b.point() - n;
        if (target < 0) { b.setPoint(0); throw NemError(L"Beginning of buffer"); }
        if (target > b.size()) { b.setPoint(b.size()); throw NemError(L"End of buffer"); }
        b.setPoint(target);
    });

    auto moveLines = [](Editor& e, long long n) {
        Buffer& b = e.currentBuffer();
        if (n == 0) return;
        long long col = b.goalColumn ? *b.goalColumn : b.columnOf(b.point());
        long long line = b.lineOf(b.point());
        long long lines = b.lineCount();
        long long target = line + n;
        bool hitEdge = false;
        if (target < 1) { target = 1; hitEdge = true; }
        if (target > lines) { target = lines; hitEdge = true; }
        long long start = b.lineStartOfLine(target);
        long long end = b.lineEnd(start);
        long long p = std::min(start + col, end);
        if (hitEdge && target == line) {
            // 動けなかった: 端まで行って誤り（next-line は末尾の行では行末へ）
            b.setPoint(n > 0 ? b.lineEnd(b.point()) : b.lineStart(b.point()));
            b.goalColumn = col;
            throw NemError(n > 0 ? L"End of buffer" : L"Beginning of buffer");
        }
        b.setPoint(p);
        b.goalColumn = col; // 上下を続けるあいだは元の桁を覚える（§3.3）
    };
    defCount(L"next-line", L"count 行下へ（負なら上へ）。桁を保つ", [moveLines](Editor& e, long long n) { moveLines(e, n); });
    defCount(L"previous-line", L"count 行上へ（負なら下へ）。桁を保つ", [moveLines](Editor& e, long long n) { moveLines(e, -n); });

    defPlain(L"move-beginning-of-line", L"行の頭へ", true, L"null", [](Editor& e, const CallContext&) {
        Buffer& b = e.currentBuffer();
        b.setPoint(b.lineStart(b.point()));
        return Value::null();
    });
    defPlain(L"move-end-of-line", L"行末へ", true, L"null", [](Editor& e, const CallContext&) {
        Buffer& b = e.currentBuffer();
        b.setPoint(b.lineEnd(b.point()));
        return Value::null();
    });

    defCount(L"forward-word", L"count 語だけ前へ（負なら後ろへ）", [](Editor& e, long long n) {
        Buffer& b = e.currentBuffer();
        b.setPoint(wordTarget(b, b.point(), n));
    });
    defCount(L"backward-word", L"count 語だけ後ろへ（負なら前へ）", [](Editor& e, long long n) {
        Buffer& b = e.currentBuffer();
        b.setPoint(wordTarget(b, b.point(), -n));
    });

    // beginning-of-buffer・end-of-buffer: 動く前の位置をいつもマークに置く（有効にしない。§4.2）
    defPlain(L"beginning-of-buffer", L"バッファの先頭へ（動く前の位置にマークを置く）", true, L"null", [](Editor& e, const CallContext&) {
        Buffer& b = e.currentBuffer();
        b.setMark(b.point());
        b.setPoint(0);
        return Value::null();
    });
    defPlain(L"end-of-buffer", L"バッファの末尾へ（動く前の位置にマークを置く）", true, L"null", [](Editor& e, const CallContext&) {
        Buffer& b = e.currentBuffer();
        b.setMark(b.point());
        b.setPoint(b.size());
        return Value::null();
    });

    // ---- 挿入・削除 ----

    defPlain(L"self-insert-command", L"文字 text を count 回ポイントに入れる（0 なら何もしない・負は誤り）", true, L"null",
             [](Editor& e, const CallContext& c) {
                 long long n = c.integer(L"count", 1);
                 throwIfNegative(L"self-insert-command", n);
                 std::wstring t = c.string(L"text");
                 std::wstring all;
                 for (long long k = 0; k < n; ++k) all += t;
                 Buffer& b = e.currentBuffer();
                 insertAtPoint(b, all);
                 // electric（options-modes.md §2.9・js-api.md §3.4）: 1 文字で、モードの electric の集まりに入るなら行を字下げし直す。
                 //   集まりに入るかはコアが先に見る（AD-5。入らなければ JS を呼ばない）。
                 if (!all.empty() && graphemeCount(all) == 1 && e.modes.isElectric(&b, all))
                     indentLineByMode(e, b, b.lineOf(b.point()));
                 return Value::null();
             },
             {Param::requiredString(L"text", L"入れる文字（列）"), Param::count(1, L"繰り返し回数。0 なら何もしない・負は誤り")});

    defPlain(L"newline", L"改行を count 個挿入する", true, L"null",
             [](Editor& e, const CallContext& c) {
                 long long n = c.integer(L"count", 1);
                 throwIfNegative(L"newline", n);
                 Buffer& b = e.currentBuffer();
                 insertAtPoint(b, std::wstring(static_cast<size_t>(n), L'\n'));
                 // RET（§2.9）: 改行を入れた後、列に字下げの関数があれば新しい行を字下げする。
                 if (n > 0) indentLineByMode(e, b, b.lineOf(b.point()));
                 return Value::null();
             },
             {Param::count(1, L"繰り返し回数（C-u の前置引数）。0 なら何もしない。負は誤り（Emacs と同じ）")});

    // TAB（§2.9・registry.json）: 列に字下げの関数があればその行の桁を尋ねて字下げし直す。
    //   関数が無い・数を返さない・JS の誤り（エコー「indent: JS error: …」）→ タブ文字を挿入する。
    defPlain(L"indent-for-tab-command", L"モードの規則で行を字下げする（モードに字下げが無ければタブを挿入する）", true, L"null",
             [](Editor& e, const CallContext&) {
                 Buffer& b = e.currentBuffer();
                 if (!indentLineByMode(e, b, b.lineOf(b.point()))) insertAtPoint(b, L"\t");
                 return Value::null();
             });

    // preview-buffer（features.md §18・§2.8）: 列にプレビューのあるモードなら表示側の窓に出す。戻り値 true。
    //   列に無ければ誤り「このモードにはプレビューがありません: <mode>」。表示側（Editor::showPreview）が無ければ
    //   「未実装: preview-buffer（表示側が無い）」。モードの preview の誤り（JS error・文字列でない）はコマンドの誤り。
    {
        Command pc;
        pc.name = L"preview-buffer";
        pc.doc = L"バッファのプレビューを別の窓に出す（Markdown など。打つと追従する）";
        pc.returnType = L"boolean";
        pc.returns = L"プレビューできたか";
        pc.recordable = false;
        pc.body = [E](const CallContext&) -> Value {
            Buffer& b = E->currentBuffer();
            std::optional<std::wstring> html = E->modes.previewHTML(&b, b.text(), b.defaultDirectory());
            if (!html) throw NemError(L"このモードにはプレビューがありません: " + E->modes.state(&b).major);
            if (!E->showPreview) throw NemError(L"未実装: preview-buffer（表示側が無い）");
            E->showPreview(b, *html);
            E->previewShown(b); // 追従の記録（閉じたら previewClosed で消える・バッファを消すと closePreview を呼ぶ。features.md §18）
            return Value::boolean(true);
        };
        reg.define(std::move(pc));
    }

    defPlain(L"insert", L"文字列 text をポイントに入れる。戻り値は入れた後のポイント", true, L"integer",
             [](Editor& e, const CallContext& c) {
                 Buffer& b = e.currentBuffer();
                 insertAtPoint(b, c.string(L"text"));
                 return Value::integer(b.point());
             },
             {Param::requiredString(L"text", L"入れる文字列")});
    reg.setModifying(L"insert", true);
    if (Command* ins = reg.findMutable(L"insert")) ins->interactive = true;

    auto deleteChars = [](Editor& e, long long n, bool backward) {
        Buffer& b = e.currentBuffer();
        if (backward) n = -n;
        long long p = b.point();
        long long target = p + n;
        if (target > b.size()) { b.deleteRange(p, b.size()); throw NemError(L"End of buffer"); }
        if (target < 0) { b.deleteRange(0, p); throw NemError(L"Beginning of buffer"); }
        b.deleteRange(std::min(p, target), std::max(p, target));
    };
    defCount(L"delete-char", L"ポイントの後ろの count 書記素を消す（負なら前を）", [deleteChars](Editor& e, long long n) { deleteChars(e, n, false); });
    defCount(L"delete-backward-char", L"ポイントの前の count 書記素を消す（負なら後ろを）", [deleteChars](Editor& e, long long n) { deleteChars(e, n, true); });

    defPlain(L"delete-region", L"start から end の範囲を消し、消した文字列を返す", true, L"string",
             [](Editor& e, const CallContext& c) {
                 Buffer& b = e.currentBuffer();
                 long long s = c.integer(L"start"), t = c.integer(L"end");
                 if (s > t) std::swap(s, t);
                 if (s < 0 || t > b.size()) {
                     throw NemError(L"範囲がバッファの外です: " + std::to_wstring(s) + L".." + std::to_wstring(t) +
                                    L"（長さ " + std::to_wstring(b.size()) + L"）");
                 }
                 return Value::string(b.deleteRange(s, t));
             },
             {Param::requiredInt(L"start", L"範囲の始まり"), Param::requiredInt(L"end", L"範囲の終わり")});
    defPlain(L"erase-buffer", L"いまのバッファを空にする", true, L"null", [](Editor& e, const CallContext&) {
        Buffer& b = e.currentBuffer();
        b.deleteRange(0, b.size());
        return Value::null();
    });

    // ---- kill ----

    defPlain(L"kill-line", L"行末まで切り取る（行末なら改行を）。count を与えると count 行を改行ごと", true, L"null",
             [](Editor& e, const CallContext& c) {
                 Buffer& b = e.currentBuffer();
                 long long p = b.point();
                 long long size = b.size();
                 std::wstring killed;
                 long long s = p, t = p;
                 if (!c.has(L"count")) {
                     if (p >= size) throw NemError(L"End of buffer");
                     long long le = b.lineEnd(p);
                     t = (le == p) ? p + 1 : le; // 行末なら改行 1 文字
                 } else {
                     long long n = c.integer(L"count");
                     if (n > 0) {
                         if (p >= size) throw NemError(L"End of buffer");
                         long long line = b.lineOf(p);
                         long long target = line + n;
                         t = (target > b.lineCount()) ? size : b.lineStartOfLine(target);
                     } else {
                         long long line = b.lineOf(p);
                         long long target = line + n; // n <= 0
                         s = b.lineStartOfLine(target < 1 ? 1 : target);
                         t = p;
                     }
                 }
                 killed = b.deleteRange(s, t);
                 b.setPoint(s);
                 e.kill(killed);
                 return Value::null();
             },
             {Param::optional(L"count", L"integer", L"切り取る行数（省略で行末まで）")});

    defPlain(L"kill-region", L"領域（ポイントとマークの間）を切り取って kill ring に入れる", true, L"null",
             [](Editor& e, const CallContext&) {
                 auto r = requireRegion(e);
                 Buffer& b = e.currentBuffer();
                 std::wstring killed = b.deleteRange(r.first, r.second);
                 b.setPoint(r.first);
                 e.kill(killed);
                 return Value::null();
             });

    defPlain(L"kill-ring-save", L"領域をコピーして kill ring に入れる（消さない）", true, L"null",
             [](Editor& e, const CallContext&) {
                 auto r = requireRegion(e);
                 Buffer& b = e.currentBuffer();
                 // M-w 自身は「直前」として数えない。直前が kill 系なら最新へつなぐ（§5.1）。
                 e.kill(b.substring(r.first, r.second));
                 e.echo(L"Saved text from region"); // nem.mac と同じ
                 return Value::null();
             });

    auto killWord = [](Editor& e, long long n, bool backward) {
        Buffer& b = e.currentBuffer();
        long long p = b.point();
        long long dir = backward ? -n : n;
        long long target = wordTarget(b, p, dir);
        long long s = std::min(p, target), t = std::max(p, target);
        std::wstring killed = b.deleteRange(s, t);
        b.setPoint(s);
        bool prepend = dir < 0; // 前の語は kill ring の前につなぐ
        e.kill(killed, prepend);
    };
    defCount(L"kill-word", L"count 語だけ後ろを切り取る（負なら前の語。kill ring には前に付ける）", [killWord](Editor& e, long long n) { killWord(e, n, false); });
    defCount(L"backward-kill-word", L"count 語だけ前を切り取る（負なら後ろの語）", [killWord](Editor& e, long long n) { killWord(e, n, true); });

    // ---- yank ----

    defPlain(L"yank", L"最新の kill をポイントに貼る（マークを貼った頭に置く）", true, L"null",
             [](Editor& e, const CallContext&) {
                 e.syncClipboardBeforeYank();
                 if (e.killRingEmpty()) throw NemError(L"Kill ring is empty");
                 Buffer& b = e.currentBuffer();
                 std::wstring text = *e.killRingEntry(0);
                 long long start = b.point();
                 insertAtPoint(b, text);
                 b.setMark(start);        // 貼った頭。有効にはしない（§5.2）
                 b.markActive = false;
                 e.yankIndex = 0;
                 e.lastYank = std::make_pair(start, b.point());
                 return Value::null();
             });

    defCount(L"yank-pop", L"直前に貼った範囲を kill ring の一つ古い要素で置き換える（count で飛ばす数。負なら新しい方へ）", [](Editor& e, long long n) {
        if (e.lastCommand != L"yank" && e.lastCommand != L"yank-pop") throw NemError(L"Previous command was not a yank");
        if (!e.lastYank) throw NemError(L"Previous command was not a yank");
        Buffer& b = e.currentBuffer();
        e.yankIndex += n;
        auto entry = e.killRingEntry(e.yankIndex);
        if (!entry) throw NemError(L"Kill ring is empty");
        long long s = e.lastYank->first, t = e.lastYank->second;
        b.deleteRange(s, t);
        b.setPoint(s);
        insertAtPoint(b, *entry);
        b.setMark(s);
        b.markActive = false;
        e.lastYank = std::make_pair(s, b.point());
    });
    reg.setModifying(L"yank-pop", true);

    // ---- 取り消し ----

    defCount(L"undo", L"直近の count 回分を取り消す（1 未満は 1）。記録が尽きたら誤り", [](Editor& e, long long n) {
        Buffer& b = e.currentBuffer();
        if (n < 1) n = 1;
        for (long long k = 0; k < n; ++k) {
            // 取り消しの区切りは execute が入れてある。undoOnce は末尾の区切りを捨ててから 1 回分を戻す。
            auto at = b.undoOnce();
            if (!at) throw NemError(L"No further undo information");
            // 続けて undo するときは直前の区切りを足さない（記録の順を保つ）
        }
        b.markActive = false;
        e.echo(L"Undo"); // nem.mac と同じ
    });
    reg.setModifying(L"undo", true);

    // ---- mark・領域 ----

    defPlain(L"set-mark-command", L"ポイントにマークを置き、領域を有効にする（Mark set）", true, L"null",
             [](Editor& e, const CallContext&) {
                 Buffer& b = e.currentBuffer();
                 b.setMark(b.point());
                 b.markActive = true;
                 e.echo(L"Mark set");
                 return Value::null();
             });
    defPlain(L"set-mark", L"指定の位置にマークを置き、領域を有効にする", true, L"null",
             [](Editor& e, const CallContext& c) {
                 Buffer& b = e.currentBuffer();
                 b.setMark(c.integer(L"position"));
                 b.markActive = true;
                 return Value::null();
             },
             {Param::requiredInt(L"position", L"マークを置く位置（範囲外は 0…size に丸める）")});
    defPlain(L"exchange-point-and-mark", L"ポイントとマークを入れ替える（領域を有効にする）", true, L"null",
             [](Editor& e, const CallContext&) {
                 Buffer& b = e.currentBuffer();
                 auto m = b.mark();
                 if (!m) throw NemError(L"No mark set in this buffer");
                 long long p = b.point();
                 b.setPoint(*m);
                 b.setMark(p);
                 b.markActive = true;
                 return Value::null();
             });
    defPlain(L"mark-whole-buffer", L"バッファ全体を領域にする（ポイントは先頭・マークは末尾）", true, L"null",
             [](Editor& e, const CallContext&) {
                 Buffer& b = e.currentBuffer();
                 b.setPoint(0);
                 b.setMark(b.size());
                 b.markActive = true;
                 return Value::null();
             });
    // nem.mac の paragraphLines / mark-paragraph（M-h）に揃える: 空行にいれば次の段落。領域は段落の頭から最終行の改行の後ろまで。
    defPlain(L"mark-paragraph", L"段落を領域にする（M-h）", true, L"null",
             [](Editor& e, const CallContext&) {
                 Buffer& b = e.currentBuffer();
                 const auto range = paragraphLines(b);
                 if (!range) throw NemError(L"段落がありません");
                 const long long s = range->first, t = range->second;
                 b.setPoint(b.lineStartOfLine(s));
                 b.setMark(std::min(b.size(), b.lineEnd(b.lineStartOfLine(t)) + 1));
                 b.markActive = true;
                 return Value::null();
             });
    // nem.mac: 次の描画でポイントの行を窓の中央にする（Emacs の上・下へ回す動きは無い）。
    defPlain(L"recenter-top-bottom", L"ポイントの行を窓の中央に", true, L"null",
             [](Editor& e, const CallContext&) {
                 e.frames().selectedWindow().recenterRequested = true;
                 return Value::null();
             });
    // C-v／M-v（nem.mac の scroll-up-command・scroll-down-command）: lines を省けば 1 画面（見えている行数 − 2）。
    //   前置引数は行数（C-u 3 C-v で 3 行）。ポイントは見える範囲へ寄せる（Window::scrollByLines）。
    auto defScroll = [&](const wchar_t* name, const wchar_t* doc, long long direction) {
        Command c;
        c.name = name;
        c.doc = doc;
        c.params = {Param::optional(L"lines", L"integer", L"スクロールする行数（省略で 1 画面）", Value::null())};
        c.returnType = L"null";
        c.recordable = true;
        c.interactive = true;
        c.collect = [](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
            if (prefix && !args.get(L"lines")) args.set(L"lines", Value::integer(*prefix));
            proceed(args);
        };
        c.body = [E, direction](const CallContext& cc) -> Value {
            E->syncPointToWindow();
            Window& w = E->frames().selectedWindow();
            const long long page = std::max<long long>(1, w.visibleLines - 2);
            w.scrollByLines(direction * (cc.has(L"lines") ? cc.integer(L"lines") : page));
            E->syncPointFromWindow(); // 窓で動いたポイントを作業のポイントへ（本体の後は逆向きに写される）
            return Value::null();
        };
        reg.define(std::move(c));
    };
    defScroll(L"scroll-up-command", L"下へスクロールする（C-v）", 1);
    defScroll(L"scroll-down-command", L"上へスクロールする（M-v）", -1);

    defPlain(L"region", L"領域 {start, end, text, active}。マークが無ければ null", false, L"object|null",
             [](Editor& e, const CallContext&) { return regionValue(e); });
    reg.setRemote(L"region", L"read");

    // ---- 前置引数・keyboard-quit（記録しない・直前のコマンドを変えない） ----

    defPlain(L"universal-argument", L"前置引数を 4 倍にする（C-u）", false, L"null",
             [](Editor& e, const CallContext&) {
                 if (e.prefix.value && !e.prefix.minusOnly) *e.prefix.value *= 4;
                 else { e.prefix.value = 4; }
                 e.prefix.minusOnly = false;
                 return Value::null();
             });
    defPlain(L"digit-argument", L"前置引数に数字を足す（M-0〜M-9）", false, L"null",
             [](Editor&, const CallContext&) { return Value::null(); });
    defPlain(L"negative-argument", L"前置引数を負にする（M--）", false, L"null",
             [](Editor& e, const CallContext&) {
                 e.prefix.minusOnly = !e.prefix.minusOnly;
                 return Value::null();
             });
    defPlain(L"keyboard-quit", L"打ちかけの操作・前置引数・領域の強調をやめる（C-g）", false, L"null",
             [](Editor& e, const CallContext&) {
                 e.prefix.clear();
                 e.currentBuffer().markActive = false;
                 // ミニバッファの窓を選んでいれば抜ける（入力は捨て、履歴に足さない。keys.md §8.1）
                 if (e.minibufferOpen() && e.minibufferSelected()) e.abortMinibuffer();
                 // マクロの記録中なら記録をやめる（nem.mac Builtins.swift keyboard-quit）。最後のマクロは前のまま
                 else if (e.extras && e.extras->macros.defining()) e.extras->macros.abortDefining();
                 else e.echo(L"Quit");
                 return Value::null();
             });

    // ---- 状態を読む（remote: read・記録しない） ----

    auto defRead = [&](const wchar_t* name, const wchar_t* doc, const wchar_t* ret,
                       std::function<Value(Editor&, const CallContext&)> fn, std::vector<Param> params = {}) {
        defPlain(name, doc, false, ret, std::move(fn), std::move(params));
        reg.setRemote(name, L"read");
    };

    defRead(L"point", L"ポイントの位置（0 始まり・書記素）", L"integer",
            [](Editor& e, const CallContext&) { return Value::integer(e.currentBuffer().point()); });
    defRead(L"buffer-string", L"いまのバッファの本文全体", L"string",
            [](Editor& e, const CallContext&) { return Value::string(e.currentBuffer().text()); });
    defRead(L"buffer-name", L"いまのバッファの名前", L"string",
            [](Editor& e, const CallContext&) { return Value::string(e.currentBuffer().name()); });
    defRead(L"current-message", L"エコー領域の今のメッセージ", L"string",
            [](Editor& e, const CallContext&) { return Value::string(e.currentMessage()); });
    defRead(L"buffer-substring", L"start から end の本文を返す", L"string",
            [](Editor& e, const CallContext& c) {
                Buffer& b = e.currentBuffer();
                long long s = c.integer(L"start"), t = c.integer(L"end");
                if (s > t) std::swap(s, t);
                if (s < 0 || t > b.size()) {
                    throw NemError(L"範囲がバッファの外です: " + std::to_wstring(s) + L".." + std::to_wstring(t) +
                                   L"（長さ " + std::to_wstring(b.size()) + L"）");
                }
                return Value::string(b.substring(s, t));
            },
            {Param::requiredInt(L"start", L"範囲の始まり"), Param::requiredInt(L"end", L"範囲の終わり")});
    defRead(L"buffer-info", L"いまのバッファの状態を返す", L"object",
            [](Editor& e, const CallContext&) {
                Buffer& b = e.currentBuffer();
                Value v = Value::obj();
                v.set(L"name", Value::string(b.name()));
                v.set(L"file", b.filePath().empty() ? Value::null() : Value::string(b.filePath()));
                v.set(L"modified", Value::boolean(b.modified()));
                v.set(L"size", Value::integer(b.size()));
                v.set(L"point", Value::integer(b.point()));
                auto m = b.mark();
                v.set(L"mark", m ? Value::integer(*m) : Value::null());
                v.set(L"line", Value::integer(b.lineOf(b.point())));
                v.set(L"column", Value::integer(b.columnOf(b.point())));
                v.set(L"lines", Value::integer(b.lineCount()));
                return v;
            });
    reg.findMutable(L"buffer-info")->returns = L"{name, file, modified, size, point, mark, line, column, lines}";

    // ---- goto-char・goto-line（interactive。前置引数があれば尋ねずに使う） ----

    {
        Command c;
        c.name = L"goto-char";
        c.doc = L"指定の位置へ移る（範囲外は 0…size に丸める）。戻り値は移った位置";
        c.params = {Param::requiredInt(L"position", L"移る位置")};
        c.returnType = L"integer";
        c.recordable = true;
        c.interactive = true;
        c.body = [E](const CallContext& cc) {
            Buffer& b = E->currentBuffer();
            b.setPoint(cc.integer(L"position"));
            return Value::integer(b.point());
        };
        // 前置引数があれば尋ねずにその位置へ。無ければミニバッファで尋ねる口（未接続なら必須の欠けの誤り）。
        c.collect = [E](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
            if (prefix) { args.set(L"position", Value::integer(*prefix)); proceed(args); return; }
            if (E->askNumber) {
                E->askNumber(L"Goto char: ", [args, proceed](long long n) mutable { args.set(L"position", Value::integer(n)); proceed(args); });
                return;
            }
            throw NemError(L"goto-char: 引数 position が要ります（対話では集められません）");
        };
        reg.define(std::move(c));
    }
    {
        Command c;
        c.name = L"goto-line";
        c.doc = L"指定の行（1 始まり）の頭へ移る（1…行数に丸める）。戻り値は移った位置";
        c.params = {Param::requiredInt(L"line", L"行番号（1 始まり）")};
        c.returnType = L"integer";
        c.recordable = true;
        c.interactive = true;
        c.body = [E](const CallContext& cc) {
            Buffer& b = E->currentBuffer();
            b.setPoint(b.lineStartOfLine(cc.integer(L"line")));
            return Value::integer(b.point());
        };
        c.collect = [E](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
            if (prefix) { args.set(L"line", Value::integer(*prefix)); proceed(args); return; }
            if (E->askNumber) {
                E->askNumber(L"Goto line: ", [args, proceed](long long n) mutable { args.set(L"line", Value::integer(n)); proceed(args); });
                return;
            }
            throw NemError(L"goto-line: 引数 line が要ります（対話では集められません）");
        };
        reg.define(std::move(c));
    }

    // ---- execute-extended-command（M-x）。nem.mac Builtins.swift: params [command, prefix?]・recordable false・
    //      対話は readString(prefix ? "<prefix> M-x " : "M-x ", completion: .commands(e))〈実装済みのコマンド名・spaceCompletes・requireMatch・
    //      history "command"・asciiOnly〉。本体は名前が空でなければ run(name, prefix) ----
    {
        Command c;
        c.name = L"execute-extended-command";
        c.doc = L"名前でコマンドを実行する（M-x）";
        c.params = {Param::requiredString(L"command", L"コマンド名"), Param::optional(L"prefix", L"integer", L"前置引数", Value::null())};
        c.returnType = L"null";
        c.recordable = false;
        c.interactive = true;
        c.body = [E](const CallContext& cc) -> Value {
            std::wstring n = cc.string(L"command");
            if (!n.empty()) {
                std::optional<long long> p;
                if (cc.has(L"prefix")) p = cc.integer(L"prefix");
                E->registry.run(n, p);
            }
            return Value::null();
        };
        c.collect = [E](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
            if (const Value* v = args.get(L"command"); v && v->isString() && !v->s.empty()) { proceed(args); return; }
            if (!E->askString) throw NemError(L"execute-extended-command: 引数 command が要ります（対話では集められません）");
            AskOptions opts;
            for (const std::wstring& n : E->registry.names()) {
                const Command* cmd = E->registry.find(n);
                if (cmd && cmd->implemented) opts.candidates.push_back(n);
            }
            opts.requireMatch = true;
            opts.asciiOnly = true;
            opts.spaceCompletes = true;
            std::wstring prompt = prefix ? std::to_wstring(*prefix) + L" M-x " : std::wstring(L"M-x ");
            E->askString(prompt, L"command", [args, prefix, proceed](const std::wstring& input) mutable {
                std::wstring n = input;
                while (!n.empty() && (n.front() == L' ' || n.front() == L'\t')) n.erase(n.begin());
                while (!n.empty() && (n.back() == L' ' || n.back() == L'\t')) n.pop_back();
                args.set(L"command", Value::string(n));
                if (prefix) args.set(L"prefix", Value::integer(*prefix));
                proceed(args);
            }, opts);
        };
        reg.define(std::move(c));
    }

    // ---- call-command（名前で構造化して呼ぶ。入れ子にできない） ----

    defPlain(L"call-command", L"名前 name のコマンドを引数 args で呼び、戻り値を返す（ツールの一覧に無いコマンドを呼ぶとき）", false, L"any",
             [](Editor& e, const CallContext& c) {
                 std::wstring n = c.string(L"name");
                 if (n == L"call-command") throw NemError(L"call-command は入れ子にできません");
                 const Command* target = e.registry.find(n);
                 if (!target) throw NemError(n + L" は定義されていません（M-x apropos-command で探す）");
                 if (!target->implemented) throw NemError(L"未実装: " + n);
                 const Value* a = c.arg(L"args");
                 return e.registry.call(n, a && a->isObject() ? *a : Value::obj());
             },
             {Param::requiredString(L"name", L"コマンド名"), Param::optional(L"args", L"object", L"引数（コマンドの宣言どおり）", Value::obj())});

    // 本実装にした名前の remote を write のままにする（read の宣言だけ上で直した）。
    // 読み取り専用で本体の前に拒むもの（commands.md §7）
    for (const wchar_t* n : {L"self-insert-command", L"insert", L"newline", L"indent-for-tab-command", L"delete-char", L"delete-backward-char",
                             L"delete-region", L"erase-buffer", L"kill-line", L"kill-word", L"backward-kill-word", L"kill-region",
                             L"undo", L"yank-pop"}) {
        reg.setModifying(n, true);
    }
}

} // namespace nem
