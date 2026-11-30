// NemCore: ミニバッファの補完（nem.mac Completion.swift・concepts.md §9.2）。補完の実装はここ 1 本。
//   minibuffer-complete（TAB）・minibuffer-complete-word（SPC）・minibuffer-completion-help（?）・exit-minibuffer（RET）・
//   completing-read-candidates。窓（NemWin）の打鍵もこのコマンドを通る。RET だけは minibufferCompleteAndExit を直接呼ぶ
//   （コマンドを経ると、確定の続きが exit-minibuffer の内側で走り、続きのコマンドが「いちばん外側」でなくなるため）。
//   候補はいま尋ねている AskOptions（beginAsking で覚える）。履歴の名前が file のときはディレクトリの中身。
//   候補の一覧は *Completions* に出し、ミニバッファを閉じるとき（minibufferClosed）に出す前の形に戻す。
//   入力欄の読み書きと確定は NemWin が差し込んだ口（minibufferText・setMinibufferText・flash・confirmMinibuffer）。
#include "NemCore/Customize.h"
#include "NemCore/Editor.h"
#include "NemCore/SearchMacroCommands.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>

namespace nem {

namespace {

const wchar_t* const kCompletionsBuffer = L"*Completions*";

bool isSep(wchar_t c) { return c == L'/' || c == L'\\'; }

std::wstring lower(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

struct Table {
    std::vector<std::wstring> candidates;
    bool ignoreCase = false;
    bool trimDirectory = false; // 一覧ではディレクトリの部分を省く（ファイル名）
};

bool startsWith(const Table& t, const std::wstring& s, const std::wstring& prefix) {
    if (s.size() < prefix.size()) return false;
    const std::wstring head = s.substr(0, prefix.size());
    return t.ignoreCase ? lower(head) == lower(prefix) : head == prefix;
}

// 入力に前方一致する候補（並べて重複を除く）。
std::vector<std::wstring> matches(const Table& t, const std::wstring& input) {
    std::vector<std::wstring> out;
    for (const std::wstring& c : t.candidates) if (startsWith(t, c, input)) out.push_back(c);
    std::sort(out.begin(), out.end(), [&t](const std::wstring& a, const std::wstring& b) {
        return t.ignoreCase ? lower(a) < lower(b) : a < b;
    });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

bool exactMatch(const Table& t, const std::wstring& input, const std::vector<std::wstring>& ms) {
    for (const std::wstring& m : ms) if (t.ignoreCase ? lower(m) == lower(input) : m == input) return true;
    return false;
}

std::wstring commonPrefix(const Table& t, const std::vector<std::wstring>& xs) {
    if (xs.empty()) return L"";
    std::wstring p = xs.front();
    for (const std::wstring& x : xs) {
        size_t n = 0;
        while (n < p.size() && n < x.size() &&
               (t.ignoreCase ? std::towlower(p[n]) == std::towlower(x[n]) : p[n] == x[n])) ++n;
        p.resize(n);
    }
    return p;
}

// 補完を 1 回試した結果（nem.mac の CompletionResult）。
struct Completion {
    enum class Kind { NoMatch, Extended, Sole, CompleteButNotUnique, Ambiguous };
    Kind kind = Kind::NoMatch;
    std::wstring text;                // Extended: 伸ばした入力
    bool sole = false;                // Extended: 伸ばした結果が唯一の候補そのもの
    std::vector<std::wstring> matches;
};

// TAB（word なら SPC。次の語の区切り〈文字・数字でない字〉までしか伸ばさない）。
Completion completeOnce(const Table& t, const std::wstring& input, bool word) {
    Completion r;
    r.matches = matches(t, input);
    if (r.matches.empty()) return r;
    std::wstring grown = commonPrefix(t, r.matches);
    if (word && grown.size() > input.size()) {
        size_t n = input.size();
        while (n < grown.size()) {
            const wchar_t c = grown[n++];
            if (!std::iswalnum(c)) break;
        }
        grown.resize(n);
    }
    const bool one = r.matches.size() == 1;
    if (grown.size() > input.size() || (one && grown != input)) {
        r.kind = Completion::Kind::Extended;
        r.sole = one && grown == r.matches.front();
        r.text = std::move(grown);
    } else if (one) {
        r.kind = Completion::Kind::Sole;
    } else if (exactMatch(t, input, r.matches)) {
        r.kind = Completion::Kind::CompleteButNotUnique;
    } else {
        r.kind = Completion::Kind::Ambiguous;
    }
    return r;
}

// ファイル名の候補: 入力のディレクトリの中身（ディレクトリには区切りを付ける。入力の書き方は保つ）。相対の入力は base から解く。
//   初期値の後ろに打ち足したドライブ指定・~・UNC はそこから解く（substituteTypedPath・W-10）。. で始まる名前は、打った名前が . で始まるときだけ。
Table fileTable(const std::wstring& input, const std::wstring& base, bool directoriesOnly) {
    Table t;
    t.ignoreCase = true;
    t.trimDirectory = true;
    size_t cut = input.size();
    while (cut > 0 && !isSep(input[cut - 1])) --cut;
    const std::wstring dirPart = input.substr(0, cut);
    const std::wstring partial = input.substr(cut);
    const wchar_t sep = dirPart.find(L'\\') == std::wstring::npos && dirPart.find(L'/') != std::wstring::npos ? L'/' : L'\\';
    const std::wstring dir = dirPart.empty() ? base : absolutePath(substituteTypedPath(dirPart), base);
    std::error_code ec;
    for (std::filesystem::directory_iterator it(std::filesystem::path(dir), ec), end; !ec && it != end; it.increment(ec)) {
        const std::wstring name = it->path().filename().wstring();
        if (!name.empty() && name[0] == L'.' && (partial.empty() || partial[0] != L'.')) continue;
        std::error_code ec2;
        const bool isDir = it->is_directory(ec2);
        if (directoriesOnly && !isDir) continue;
        t.candidates.push_back(dirPart + name + (isDir ? std::wstring(1, sep) : std::wstring()));
    }
    return t;
}

// いま尋ねている読み込みの補完の表。補完の無い読み込み・読んでいないときは nullopt。
std::optional<Table> currentTable(Editor& ed, const std::wstring& input) {
    if (!ed.minibufferReading()) return std::nullopt;
    if (ed.askingHistory == L"file") return fileTable(input, ed.workingBuffer().defaultDirectory(), ed.askingOptions.directoriesOnly);
    if (ed.askingOptions.candidates.empty()) return std::nullopt;
    Table t;
    t.candidates = ed.askingOptions.candidates;
    return t;
}

void flashNote(Editor& ed, const std::wstring& text) {
    if (ed.flash) ed.flash(L" [" + text + L"]");
    else ed.echo(text);
}

// *Completions* の本文: 1 行目は数。候補を左詰めの列に並べる（列の幅は最長の候補 + 2 桁、列の数は窓の幅に合わせて 1〜4）。
std::wstring completionsText(const Table& t, const std::vector<std::wstring>& ms, long long windowColumns) {
    std::vector<std::wstring> shown;
    shown.reserve(ms.size());
    long long widest = 0;
    for (const std::wstring& m : ms) {
        std::wstring s = m;
        if (t.trimDirectory && s.size() > 1) {
            const size_t slash = s.find_last_of(L"\\/", s.size() - 2);
            if (slash != std::wstring::npos) s = s.substr(slash + 1);
        }
        widest = std::max(widest, displayWidth(s));
        shown.push_back(std::move(s));
    }
    const long long width = widest + 2;
    const long long cols = std::max<long long>(1, std::min<long long>(4, (windowColumns - 1) / std::max<long long>(1, width)));
    std::wstring out = std::to_wstring(ms.size()) + L" possible completions:\n";
    std::wstring row;
    for (size_t i = 0; i < shown.size(); ++i) {
        row += shown[i];
        const bool last = (static_cast<long long>(i) + 1) % cols == 0 || i + 1 == shown.size();
        if (!last) {
            row.append(static_cast<size_t>(std::max<long long>(0, width - displayWidth(shown[i]))), L' ');
        } else {
            out += row + L"\n";
            row.clear();
        }
    }
    return out;
}

} // namespace

// 候補の一覧を *Completions* に出す。窓が 1 つならいまの窓を上下に分けて下に、2 つ以上ならいまの窓以外の最初の窓に。
static void showCompletions(Editor& ed, const Table& t, const std::vector<std::wstring>& ms) {
    Frame& frame = ed.frames().current();
    Window& from = frame.workingWindow(); // ミニバッファを開いた窓
    const std::wstring text = completionsText(t, ms, from.visibleColumns);
    Buffer& b = ed.getOrCreateBuffer(kCompletionsBuffer);
    if (b.majorMode != L"completion-list-mode") {
        try { ed.modes.setMajorMode(&b, L"completion-list-mode"); } catch (const NemError&) {}
        b.majorMode = L"completion-list-mode";
    }
    b.setText(text);
    b.setModified(false);
    b.setReadOnly(true);

    for (Window* w : frame.windows()) {
        if (&w->buffer() != &b) continue;
        w->gotoPoint(0);
        w->setStartLine(1);
        return;
    }
    ed.syncPointToWindow();
    Window* target = nullptr;
    Editor::CompletionsView view;
    auto remember = [&view](Window& w) { // 戻すときのために、手を付ける前の窓の見え方を覚える
        Buffer& shown = w.buffer();
        view.previousBuffer = &shown;
        view.point = shown.makeMarker(w.point());
        view.start = shown.makeMarker(w.start());
    };
    if (frame.windows().size() == 1) {
        remember(from);
        view.splitWindow = from.id();
        const long long lines = from.visibleLines;
        target = &frame.splitWindow(from, false);
        target->visibleLines = std::max<long long>(1, lines / 2);
        view.createdWindow = target->id();
    } else {
        for (Window* w : frame.windows()) if (w != &from) { target = w; break; }
        if (!target) return;
        remember(*target);
        view.borrowedWindow = target->id();
    }
    target->show(b);
    target->gotoPoint(0);
    target->setStartLine(1);
    ed.syncPointFromWindow();
    ed.completionsView = view;
}

void Editor::beginAsking(const std::wstring& history, const AskOptions& opts) {
    if (minibufferOpen()) return; // 入れ子は断る（readString が誤りにする）。開いている問いの補完と履歴はそのまま
    if (extras) extras->history.resetCursor(); // 履歴は読み始めごとに末尾からたどる
    askingHistory = history;
    askingOptions = opts;
}

void Editor::minibufferClosed() {
    if (!completionsView) return;
    const CompletionsView view = *completionsView;
    completionsView.reset();
    syncPointToWindow();
    auto windowById = [this](int id) -> Window* {
        if (!id) return nullptr;
        for (Window* w : frames_->allWindows()) if (w->id() == id) return w;
        return nullptr;
    };
    bool previousAlive = false;
    for (Buffer* b : buffers()) if (b == view.previousBuffer) previousAlive = true;
    // 窓のポイントと先頭行を覚えた所へ戻す（show は描き直しで中央へ寄せるので、その印も下ろす）
    auto restoreView = [&view](Window& w) {
        if (&w.buffer() != view.previousBuffer || !view.point || !view.start) return;
        w.gotoPoint(view.point->position);
        w.setStartLine(w.buffer().lineOf(w.buffer().clamp(view.start->position)));
        w.recenterRequested = false;
    };
    if (Window* created = windowById(view.createdWindow)) {
        if (Frame* f = frames_->frameOf(created); f && f->windows().size() > 1) f->deleteWindow(*created);
        // 分けている間は元の窓が半分の高さになり先頭行が動くので戻す
        if (previousAlive) if (Window* w = windowById(view.splitWindow)) restoreView(*w);
    } else if (Window* w = windowById(view.borrowedWindow); w && previousAlive) {
        for (Buffer* b : buffers()) if (b == view.previousBuffer) { w->show(*b); break; }
        restoreView(*w);
    }
    syncPointFromWindow();
    if (Buffer* b = findBuffer(kCompletionsBuffer)) {
        for (Window* w : frames_->allWindows()) if (&w->buffer() == b) return;
        killBuffer(kCompletionsBuffer);
    }
}

namespace {

// TAB・SPC の補完をミニバッファに当てる（nem.mac の minibufferComplete）。
void complete(Editor& ed, bool word) {
    const std::wstring input = ed.minibufferText ? ed.minibufferText() : std::wstring();
    const std::optional<Table> table = currentTable(ed, input);
    if (!table || !ed.setMinibufferText) { flashNote(ed, L"No completions"); return; }
    const Completion r = completeOnce(*table, input, word);
    switch (r.kind) {
    case Completion::Kind::NoMatch:
        flashNote(ed, L"No match");
        break;
    case Completion::Kind::Extended:
        ed.setMinibufferText(r.text);
        if (r.sole && !r.text.empty() && !isSep(r.text.back())) flashNote(ed, L"Sole completion");
        // 一覧を出したまま伸びたら作り直す（ファイル名は伸びた入力のディレクトリで引き直す）
        if (ed.completionsView) {
            if (const std::optional<Table> grown = currentTable(ed, r.text)) showCompletions(ed, *grown, matches(*grown, r.text));
        }
        break;
    case Completion::Kind::Sole:
        flashNote(ed, L"Sole completion");
        break;
    case Completion::Kind::CompleteButNotUnique:
        flashNote(ed, L"Complete, but not unique");
        showCompletions(ed, *table, r.matches);
        break;
    case Completion::Kind::Ambiguous:
        showCompletions(ed, *table, r.matches);
        break;
    }
}

std::wstring trimBlanks(const std::wstring& s) {
    const size_t a = s.find_first_not_of(L" \t");
    if (a == std::wstring::npos) return L"";
    return s.substr(a, s.find_last_not_of(L" \t") - a + 1);
}

} // namespace

void Editor::minibufferCompleteAndExit() {
    if (!minibufferReading()) return;
    if (!confirmMinibuffer) throw NemError(L"未実装: exit-minibuffer（窓の側の確定の口が未接続。RET で確定する）");
    const std::wstring input = minibufferText ? minibufferText() : std::wstring();
    if (!askingOptions.requireMatch) { confirmMinibuffer(); return; }
    // 一致を要る読み込み: 前後の空白を除いた入力が候補と一致するか空なら確定（空は「既定を使う」）。
    const std::wstring trimmed = trimBlanks(input);
    const std::optional<Table> table = currentTable(*this, trimmed);
    if (!table || trimmed.empty() || exactMatch(*table, trimmed, matches(*table, trimmed))) { confirmMinibuffer(); return; }
    const Completion r = completeOnce(*table, trimmed, false);
    switch (r.kind) {
    case Completion::Kind::Extended:
        if (!setMinibufferText) return;
        setMinibufferText(r.text);
        if (r.sole) { confirmMinibuffer(); return; }
        flashNote(*this, L"Incomplete");
        showCompletions(*this, *table, matches(*table, r.text));
        return;
    case Completion::Kind::Sole:
        confirmMinibuffer();
        return;
    case Completion::Kind::NoMatch:
        flashNote(*this, L"No match");
        return;
    case Completion::Kind::CompleteButNotUnique:
    case Completion::Kind::Ambiguous:
        flashNote(*this, L"Incomplete");
        showCompletions(*this, *table, r.matches);
        return;
    }
}

void registerMinibufferCompletionCommands(Editor& ed) {
    CommandRegistry& reg = ed.registry;
    Editor* E = &ed;
    auto add = [&reg](const wchar_t* name, const wchar_t* doc, std::function<void()> body) {
        Command c;
        c.name = name;
        c.doc = doc;
        c.returnType = L"null";
        c.recordable = false;
        c.remote = L"write";
        c.body = [body](const CallContext&) -> Value { body(); return Value::null(); };
        reg.define(std::move(c));
    };
    add(L"minibuffer-complete", L"ミニバッファの入力を候補の共通の頭まで補完する。伸ばせなければ候補の一覧を出す（TAB）",
        [E] { complete(*E, false); });
    add(L"minibuffer-complete-word", L"ミニバッファの入力を次の語の区切りまで補完する（SPC。補完の無いところでは空白を入れる）", [E] {
        const std::wstring input = E->minibufferText ? E->minibufferText() : std::wstring();
        if (currentTable(*E, input) && E->askingOptions.spaceCompletes) { complete(*E, true); return; }
        // 補完の無いところ・ファイル名などでは SPC は空白（中核のミニバッファではポイントに入れる）
        if (!E->minibufferOpen() && E->minibufferReading()) { if (E->setMinibufferText) E->setMinibufferText(input + L" "); return; }
        E->registry.run(L"self-insert-command", std::nullopt, std::wstring(L" "));
    });
    add(L"minibuffer-completion-help", L"ミニバッファの入力に合う候補の一覧を *Completions* に出す（?）", [E] {
        const std::wstring input = E->minibufferText ? E->minibufferText() : std::wstring();
        const std::optional<Table> table = currentTable(*E, input);
        if (!table) { flashNote(*E, L"No completions"); return; }
        const std::vector<std::wstring> ms = matches(*table, input);
        if (ms.empty()) flashNote(*E, L"No match");
        else showCompletions(*E, *table, ms);
    });
    add(L"exit-minibuffer", L"ミニバッファの入力を確定する", [E] { E->minibufferCompleteAndExit(); });

    // completing-read-candidates {kind, input}: 外の口・AI が補完の候補を読む
    {
        Command c;
        c.name = L"completing-read-candidates";
        c.doc = L"補完の候補を返す（kind: command・buffer・file）";
        c.params = {Param::requiredString(L"kind", L"command・buffer・file"), Param::optional(L"input", L"string", L"入力の頭", Value::string(L""))};
        c.returnType = L"array";
        c.returns = L"[候補]";
        c.recordable = false;
        c.remote = L"read";
        c.body = [E](const CallContext& cc) -> Value {
            const std::wstring kind = cc.string(L"kind");
            const std::wstring input = cc.string(L"input");
            Table t;
            if (kind == L"command") {
                for (const std::wstring& n : E->registry.names()) {
                    const Command* cmd = E->registry.find(n);
                    if (cmd && cmd->implemented) t.candidates.push_back(n);
                }
            } else if (kind == L"buffer") {
                for (Buffer* b : E->buffers()) t.candidates.push_back(b->name());
            } else if (kind == L"file") {
                t = fileTable(input, E->workingBuffer().defaultDirectory(), false);
            } else {
                throw NemError(L"kind は command・buffer・file のどれか: " + kind);
            }
            Value out = Value::array();
            for (const std::wstring& s : matches(t, input)) out.list.push_back(Value::string(s));
            return out;
        };
        reg.define(std::move(c));
    }
}

} // namespace nem
