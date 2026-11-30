// NemCore: ミニバッファの補完のコマンド（nem.mac Completion.swift）: minibuffer-complete・minibuffer-complete-word・
//   minibuffer-completion-help・completing-read-candidates・exit-minibuffer。
//   候補はいま尋ねている AskOptions（AskStringHook の読み始めで覚える）。履歴の名前が file のときはディレクトリの中身。
//   入力欄の読み書きは NemWin が差し込んだ口（minibufferText・setMinibufferText・flash）。
//   窓の TAB・SPC は NemWin が自分で処理している（打鍵はここへ来ない）。ここはコマンドとして呼ぶ口。
#include "NemCore/Editor.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>

namespace nem {

namespace {

bool isSep(wchar_t c) { return c == L'/' || c == L'\\'; }

std::wstring lower(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

struct Table {
    std::vector<std::wstring> candidates;
    bool ignoreCase = false;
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

// ファイル名の候補: 入力のディレクトリの中身（ディレクトリには区切りを付ける。入力の書き方は保つ）。相対の入力は base から解く。
//   . で始まる名前は、打った名前が . で始まるときだけ。
Table fileTable(const std::wstring& input, const std::wstring& base, bool directoriesOnly) {
    Table t;
    t.ignoreCase = true;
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
    if (ed.askingHistory == L"file") return fileTable(input, ed.currentBuffer().defaultDirectory(), ed.askingOptions.directoriesOnly);
    if (ed.askingOptions.candidates.empty()) return std::nullopt;
    Table t;
    t.candidates = ed.askingOptions.candidates;
    return t;
}

void flash(Editor& ed, const std::wstring& text) {
    if (ed.flash) ed.flash(L" [" + text + L"]");
    else ed.echo(text);
}

// 候補の一覧を入力欄の後ろに出す（ファイル名はディレクトリの部分を省く。30 件まで）。
void showList(Editor& ed, const std::vector<std::wstring>& ms) {
    std::wstring list;
    for (size_t i = 0; i < ms.size() && i < 30; ++i) {
        std::wstring s = ms[i];
        if (ed.askingHistory == L"file" && s.size() > 1) {
            const size_t slash = s.find_last_of(L"\\/", s.size() - 2);
            if (slash != std::wstring::npos) s = s.substr(slash + 1);
        }
        if (i) list += L"  ";
        list += s;
    }
    if (ms.size() > 30) list += L"  …";
    flash(ed, list);
}

// TAB・SPC の補完（nem.mac の CompletionTable.complete と minibufferComplete）。word は次の区切り（英数字でない字）まで。
void complete(Editor& ed, bool word) {
    const std::wstring input = ed.minibufferText ? ed.minibufferText() : std::wstring();
    const std::optional<Table> table = currentTable(ed, input);
    if (!table || !ed.setMinibufferText) { flash(ed, L"No completions"); return; }
    const std::vector<std::wstring> ms = matches(*table, input);
    if (ms.empty()) { flash(ed, L"No match"); return; }
    std::wstring grown = commonPrefix(*table, ms);
    if (word && grown.size() > input.size()) {
        size_t n = input.size();
        while (n < grown.size()) {
            const wchar_t c = grown[n++];
            if (!std::iswalnum(c)) break;
        }
        grown.resize(n);
    }
    if (grown.size() > input.size() || (ms.size() == 1 && grown != input)) {
        ed.setMinibufferText(grown);
        if (ms.size() == 1 && grown == ms.front() && !grown.empty() && !isSep(grown.back())) flash(ed, L"Sole completion");
        return;
    }
    if (ms.size() == 1) { flash(ed, L"Sole completion"); return; }
    showList(ed, ms);
}

} // namespace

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
        // 補完の無いところ・ファイル名などでは SPC は空白
        if (E->minibufferReading()) { if (E->setMinibufferText) E->setMinibufferText(input + L" "); return; }
        E->registry.run(L"self-insert-command", std::nullopt, std::wstring(L" "));
    });
    add(L"minibuffer-completion-help", L"ミニバッファの入力に合う候補の一覧を *Completions* に出す（?）", [E] {
        const std::wstring input = E->minibufferText ? E->minibufferText() : std::wstring();
        const std::optional<Table> table = currentTable(*E, input);
        if (!table) { flash(*E, L"No completions"); return; }
        const std::vector<std::wstring> ms = matches(*table, input);
        if (ms.empty()) flash(*E, L"No match");
        else showList(*E, ms); // 窓は *Completions* を持たないので、TAB と同じく入力欄の後ろに出す
    });
    add(L"exit-minibuffer", L"ミニバッファの入力を確定する", [E] {
        if (!E->minibufferReading()) return;
        if (!E->confirmMinibuffer) throw NemError(L"未実装: exit-minibuffer（窓の側の確定の口が未接続。RET で確定する）");
        E->confirmMinibuffer();
    });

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
                t = fileTable(input, E->currentBuffer().defaultDirectory(), false);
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
