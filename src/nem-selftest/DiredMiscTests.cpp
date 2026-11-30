// DiredMiscTests.cpp: docs/survival-todo.md の T034〜T049。キー列（Editor::feedKeys）と偽のミニバッファ（askString）で通す。
//   期待値は nem.mac の Dired.swift・Dabbrev.swift・EditingExtras.swift・Coding.swift と docs/spec/features.md §1・§13 から取る。
//   ファイルは %TEMP% の下に自分で作ったフォルダだけを使う。ごみ箱へ移した自分の項目は、確かめた後にごみ箱から消す。
#include "NemCore/Editor.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace nemtest {

namespace {

namespace fs = std::filesystem;
using nem::Value;
using Check = void (*)(bool, const wchar_t*);

void writeBytes(const fs::path& p, const std::string& s) {
    std::ofstream o(p, std::ios::binary);
    o.write(s.data(), static_cast<std::streamsize>(s.size()));
}

std::string readBytes(const fs::path& p) {
    std::ifstream i(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(i), std::istreambuf_iterator<char>());
}

bool contains(const std::wstring& s, const std::wstring& n) { return s.find(n) != std::wstring::npos; }
bool startsWith(const std::wstring& s, const std::wstring& n) { return s.rfind(n, 0) == 0; }

// 偽のミニバッファ。尋ねられた問いを覚え、answers の先頭を返す（無ければ答えない）。"<initial>" は初期値のまま RET。
struct FakeMinibuffer {
    std::vector<std::wstring> prompts, histories, initials, answers;
    void attach(nem::Editor& ed) {
        ed.askString = [this](const std::wstring& prompt, const std::wstring& history, nem::AskStringHook::Done done,
                              const nem::AskOptions& opts) {
            prompts.push_back(prompt);
            histories.push_back(history);
            initials.push_back(opts.initial);
            if (answers.empty()) return;
            std::wstring a = answers.front();
            answers.erase(answers.begin());
            done(a == L"<initial>" ? opts.initial : a);
        };
    }
    void reset(std::vector<std::wstring> a = {}) {
        prompts.clear();
        histories.clear();
        initials.clear();
        answers = std::move(a);
    }
};

std::wstring lineAtPoint(nem::Editor& ed) {
    nem::Buffer& b = ed.currentBuffer();
    return b.substring(b.lineStart(b.point()), b.lineEnd(b.point()));
}

// ポイントの位置から行末まで（Dired ではポイントは名前の頭にあるので名前になる）。
std::wstring atPoint(nem::Editor& ed) {
    nem::Buffer& b = ed.currentBuffer();
    return b.substring(b.point(), b.lineEnd(b.point()));
}

// 名前の行の印（行が無ければ '?'）。
wchar_t flagOf(nem::Editor& ed, const std::wstring& name) {
    const std::wstring& t = ed.currentBuffer().text();
    size_t pos = 0;
    while (pos < t.size()) {
        size_t nl = t.find(L'\n', pos);
        if (nl == std::wstring::npos) nl = t.size();
        const std::wstring line = t.substr(pos, nl - pos);
        if (line.size() > 41 && line.substr(41) == name) return line[0];
        pos = nl + 1;
    }
    return L'?';
}

std::vector<std::wstring> listNames(nem::Editor& ed) {
    std::vector<std::wstring> out;
    Value v = ed.registry.call(L"dired-list");
    if (const Value* es = v.get(L"entries")) {
        for (const auto& e : es->list) out.push_back(e.get(L"name")->s);
    }
    return out;
}

// Dired の中で、ポイントを name の行の名前の頭へ（n で下る）。
bool gotoName(nem::Editor& ed, const std::wstring& name) {
    ed.feedKeys(L"M-<");
    for (int i = 0; i < 40; ++i) {
        ed.feedKeys(L"n");
        const std::wstring here = atPoint(ed);
        if (here == name || here == name + L"/") return true;
    }
    return false;
}

struct TempDir {
    fs::path root;
    TempDir() {
        wchar_t buf[MAX_PATH + 1];
        GetTempPathW(MAX_PATH, buf);
        wchar_t full[MAX_PATH * 2];
        GetLongPathNameW(buf, full, MAX_PATH * 2);
        root = fs::path(full) / (L"nem-selftest-dired-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        fs::create_directories(root);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

void setAge(const fs::path& p, int minutesAgo) {
    std::error_code ec;
    fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::minutes(minutesAgo), ec);
}

// ごみ箱の自分の項目を消す（$R… が実体、$I… が元のパスの記録）。
void purgeRecycled(const fs::path& recycled) {
    std::error_code ec;
    std::wstring file = recycled.filename().wstring();
    if (file.size() < 2 || file.compare(0, 2, L"$R") != 0) return;
    file[1] = L'I';
    fs::remove(recycled.parent_path() / file, ec);
    fs::remove_all(recycled, ec);
}

// ごみ箱のフォルダ bin から、元のパスが original の項目の実体（$R…）を探す。無ければ空。
fs::path findRecycled(const fs::path& bin, const std::wstring& original) {
    std::error_code ec;
    for (fs::directory_iterator it(bin, ec), end; !ec && it != end; it.increment(ec)) {
        std::wstring file = it->path().filename().wstring();
        if (file.compare(0, 2, L"$I") != 0) continue;
        const std::string bytes = readBytes(it->path());
        const std::string needle(reinterpret_cast<const char*>(original.data()), original.size() * sizeof(wchar_t));
        if (bytes.find(needle) == std::string::npos) continue;
        file[1] = L'R';
        return bin / file;
    }
    return fs::path();
}

// ---- T034〜T046: Dired ----
void testDiredKeys(Check check) {
    TempDir tmp;
    const fs::path dir = tmp.root / L"work";
    fs::create_directories(dir / L"sub");
    writeBytes(dir / L"a.txt", "alpha\nsecond\n");
    writeBytes(dir / L"b.txt", "bravo\n");
    writeBytes(dir / L"file2.txt", "2");
    writeBytes(dir / L"file10.txt", "10");
    writeBytes(dir / L"sub" / L"inner.txt", "inner");
    setAge(dir / L"a.txt", 50);
    setAge(dir / L"b.txt", 10);
    setAge(dir / L"file2.txt", 40);
    setAge(dir / L"file10.txt", 30);
    setAge(dir / L"sub", 20);

    nem::Editor ed;
    FakeMinibuffer mb;
    mb.attach(ed);
    ed.currentBuffer().setDefaultDirectory(dir.wstring());

    // T034: C-x d
    mb.reset({L"<initial>"});
    ed.feedKeys(L"C-x d");
    check(mb.prompts.size() == 1 && mb.prompts[0] == L"Dired (directory): " && !mb.initials[0].empty() && mb.initials[0].back() == L'\\',
          L"T034: C-x d asks 'Dired (directory): ' with the current directory as initial");
    check(ed.currentBuffer().name() == L"work/" && ed.currentBuffer().majorMode == L"dired-mode" && ed.modes.isReadOnly(ed.currentBufferId()),
          L"T034: C-x d RET opens work/ in dired-mode, read-only");
    check(ed.currentBuffer().defaultDirectory() == dir.wstring(), L"T034: the Dired buffer's default directory is the listed directory");
    check(ed.currentBuffer().lineOf(ed.currentBuffer().point()) == 3 && ed.currentBuffer().columnOf(ed.currentBuffer().point()) == 41
              && atPoint(ed) == L"a.txt",
          L"T034: point starts on the entry after '..' at column 41");
    check(ed.frames().current().windows().size() == 1 && ed.frames().selectedWindow().point() == ed.currentBuffer().point(),
          L"T034: same window, window point follows");
    check(listNames(ed) == std::vector<std::wstring>{L"..", L"a.txt", L"b.txt", L"file2.txt", L"file10.txt", L"sub"},
          L"T034: natural name order with '..' first");

    mb.reset({(tmp.root / L"no-such").wstring()});
    ed.feedKeys(L"C-x d");
    check(startsWith(ed.currentMessage(), L"ディレクトリではありません: "), L"T034: C-x d on a missing directory echoes the error");

    // 閉じてから開き直すと作り直す（状態が残って空のバッファにならない）
    ed.killBuffer(L"work/");
    mb.reset({dir.wstring()});
    ed.feedKeys(L"C-x d");
    check(ed.currentBuffer().name() == L"work/" && atPoint(ed) == L"a.txt" && ed.currentBuffer().majorMode == L"dired-mode",
          L"T034: after kill-buffer, C-x d builds the listing again");

    // T043 / T044: n・p（と SPC・C-n・C-p・矢印）
    ed.feedKeys(L"n");
    const bool n1 = atPoint(ed) == L"b.txt";
    ed.feedKeys(L"SPC");
    const bool n2 = atPoint(ed) == L"file2.txt";
    ed.feedKeys(L"C-n <down>");
    check(n1 && n2 && atPoint(ed) == L"sub/" && ed.currentBuffer().columnOf(ed.currentBuffer().point()) == 41,
          L"T043: n, SPC, C-n, <down> move to the next entry's name");
    ed.feedKeys(L"n n");
    check(atPoint(ed) == L"sub/", L"T043: n stays on the last entry");
    ed.feedKeys(L"p");
    const bool p1 = atPoint(ed) == L"file10.txt";
    ed.feedKeys(L"C-p <up>");
    check(p1 && atPoint(ed) == L"b.txt", L"T044: p, C-p, <up> move to the previous entry's name");
    ed.feedKeys(L"p p p p");
    check(atPoint(ed) == L"../", L"T044: p stops at '..'");
    ed.feedKeys(L"C-u 3 n");
    check(atPoint(ed) == L"file2.txt", L"T043: C-u 3 n moves three entries");

    // C-n でない移動（M-<）の後も、バッファのポイントの行が正
    ed.feedKeys(L"M-< n");
    check(atPoint(ed) == L"../", L"T043: n follows the buffer point after M-<");

    // T035 / T036: d・u
    gotoName(ed, L"a.txt");
    ed.feedKeys(L"d");
    check(flagOf(ed, L"a.txt") == L'D' && atPoint(ed) == L"b.txt", L"T035: d flags the line and moves to the next");
    gotoName(ed, L"..");
    ed.feedKeys(L"M-< n d");
    check(flagOf(ed, L"../") == L' ' && atPoint(ed) == L"a.txt", L"T035: d does not flag '..' but moves on");
    gotoName(ed, L"file2.txt");
    ed.feedKeys(L"C-u 2 d");
    check(flagOf(ed, L"file2.txt") == L'D' && flagOf(ed, L"file10.txt") == L'D' && atPoint(ed) == L"sub/", L"T035: C-u 2 d flags two lines");
    gotoName(ed, L"file2.txt");
    ed.feedKeys(L"C-u 2 u");
    check(flagOf(ed, L"file2.txt") == L' ' && flagOf(ed, L"file10.txt") == L' ' && flagOf(ed, L"a.txt") == L'D' && atPoint(ed) == L"sub/",
          L"T036: u removes flags (count 2) and moves down; other flags stay");

    // T041: s
    gotoName(ed, L"file10.txt");
    ed.echo(L"");
    ed.feedKeys(L"s");
    check(listNames(ed) == std::vector<std::wstring>{L"..", L"b.txt", L"sub", L"file10.txt", L"file2.txt", L"a.txt"},
          L"T041: s sorts by date, newest first");
    check(atPoint(ed) == L"file10.txt" && flagOf(ed, L"a.txt") == L'D' && ed.currentMessage().empty(),
          L"T041: point keeps the name, flags stay, nothing is echoed");
    check(ed.modes.modeLineName(ed.currentBufferId()) == L"Dired by date", L"T041: mode line says 'Dired by date'");
    ed.feedKeys(L"d");
    check(ed.modes.modeLineName(ed.currentBufferId()) == L"Dired by date", L"T041: the mode line suffix survives a redraw");
    ed.feedKeys(L"p u");
    ed.feedKeys(L"s");
    check(ed.modes.modeLineName(ed.currentBufferId()) == L"Dired by name" && listNames(ed)[1] == L"a.txt", L"T041: s again sorts by name");

    // T039: g
    gotoName(ed, L"b.txt");
    ed.feedKeys(L"d");
    gotoName(ed, L"file2.txt");
    writeBytes(dir / L"c.txt", "c");
    ed.feedKeys(L"g");
    check(flagOf(ed, L"c.txt") == L' ' && flagOf(ed, L"a.txt") == L'D' && flagOf(ed, L"b.txt") == L'D' && atPoint(ed) == L"file2.txt",
          L"T039: g re-reads (new file appears), keeps flags and the point's name");
    std::error_code ec;
    fs::remove(dir / L"b.txt", ec);
    ed.feedKeys(L"g");
    writeBytes(dir / L"b.txt", "bravo\n");
    ed.feedKeys(L"g");
    check(flagOf(ed, L"b.txt") == L' ', L"T039: the flag of a vanished name is dropped");

    // T038: C
    gotoName(ed, L"a.txt");
    ed.feedKeys(L"u");
    gotoName(ed, L"a.txt");
    mb.reset({L"copy.txt"});
    ed.feedKeys(L"C");
    check(mb.prompts.size() == 1 && mb.prompts[0] == L"Copy a.txt to: " && !mb.initials[0].empty() && mb.initials[0].back() == L'\\',
          L"T038: C asks 'Copy a.txt to: ' with the directory as initial");
    check(readBytes(dir / L"copy.txt") == "alpha\nsecond\n" && flagOf(ed, L"copy.txt") == L' ' && atPoint(ed) == L"a.txt",
          L"T038: relative destination copies inside the listed directory and the listing updates");
    check(startsWith(ed.currentMessage(), L"Copied a.txt → ~/") || startsWith(ed.currentMessage(), L"Copied a.txt → " + dir.wstring()),
          L"T038: echo 'Copied <name> → <destination>'");
    mb.reset({L"copy.txt"});
    ed.feedKeys(L"C");
    check(startsWith(ed.currentMessage(), L"既にあります: "), L"T038: existing destination is refused");
    mb.reset({L"sub"});
    ed.feedKeys(L"C");
    check(readBytes(dir / L"sub" / L"a.txt") == "alpha\nsecond\n", L"T038: a directory destination receives the same name");
    gotoName(ed, L"sub");
    mb.reset({L"sub-copy"});
    ed.feedKeys(L"C");
    check(readBytes(dir / L"sub-copy" / L"inner.txt") == "inner", L"T038: a directory is copied with its contents");
    gotoName(ed, L"sub");
    mb.reset({L"sub\\self"});
    ed.feedKeys(L"C");
    check(startsWith(ed.currentMessage(), L"写せません: ") && !fs::exists(dir / L"sub" / L"self"),
          L"T038: copying a directory into itself is refused");
    ed.feedKeys(L"M-< n");
    mb.reset({L"x"});
    ed.feedKeys(L"C");
    check(mb.prompts.empty() && ed.currentMessage() == L"写すファイルの行で使います", L"T038: C on '..' errors without asking");

    // T040 / T042: f・RET
    gotoName(ed, L"a.txt");
    nem::Buffer* listing = &ed.currentBuffer();
    ed.feedKeys(L"f");
    check(ed.currentBuffer().name() == L"a.txt" && ed.currentBuffer().text() == L"alpha\nsecond\n" && ed.frames().current().windows().size() == 1,
          L"T040: f opens the file in the same window");
    ed.feedKeys(L"C-f C-f C-f");
    ed.switchToBuffer(listing->name());
    ed.feedKeys(L"f");
    check(ed.currentBuffer().name() == L"a.txt" && ed.currentBuffer().point() == 3, L"T040: f on an open file switches to it and keeps point");
    ed.switchToBuffer(listing->name());
    gotoName(ed, L"b.txt");
    ed.feedKeys(L"RET");
    check(ed.currentBuffer().name() == L"b.txt" && ed.currentBuffer().text() == L"bravo\n" && ed.frames().current().windows().size() == 1,
          L"T042: RET opens the file in the same window");
    ed.switchToBuffer(listing->name());
    gotoName(ed, L"sub");
    ed.feedKeys(L"RET");
    check(ed.currentBuffer().name() == L"sub/" && ed.currentBuffer().majorMode == L"dired-mode" && atPoint(ed) == L"a.txt",
          L"T042: RET on a directory opens its Dired");
    ed.feedKeys(L"M-< n RET");
    check(ed.currentBuffer().name() == L"work/", L"T042: RET on '..' shows the parent");

    // T045: ^
    gotoName(ed, L"sub");
    ed.feedKeys(L"RET");
    ed.feedKeys(L"^");
    check(ed.currentBuffer().name() == L"work/" && atPoint(ed) == L"sub/" && ed.currentBuffer().columnOf(ed.currentBuffer().point()) == 41,
          L"T045: ^ goes up and puts point on the directory we came from");
    ed.feedKeys(L"^");
    check(ed.currentBuffer().majorMode == L"dired-mode" && atPoint(ed) == L"work/"
              && ed.currentBuffer().defaultDirectory() == tmp.root.wstring(),
          L"T045: ^ to a directory not yet listed also lands on the child");

    // find-file でディレクトリを開いても Dired
    mb.reset({(dir / L"sub").wstring()});
    ed.feedKeys(L"C-x C-f");
    check(ed.currentBuffer().name() == L"sub/", L"T034: C-x C-f on a directory opens Dired");

    // T046: q
    ed.switchToBuffer(L"a.txt");
    ed.switchToBuffer(L"work/");
    check(nem::resolveKey(ed.keymaps.stack(), {L"q"}).command == L"quit-window", L"T046: q is bound to quit-window in Dired");
    ed.feedKeys(L"q");
    check(ed.currentBuffer().name() == L"a.txt", L"T046: q shows the previous buffer");
    check(ed.buffers().front()->name() == L"work/", L"T046: the quit buffer goes to the oldest end of the buffer list");
    nem::Buffer* other = ed.otherBufferFor(&ed.currentBuffer());
    check(other && other->name() != L"work/", L"T046: the C-x b default is not the quit buffer");

    // T037: x（delete-by-moving-to-trash nil: すぐ消す）
    ed.switchToBuffer(L"work/");
    ed.options.setOption(L"delete-by-moving-to-trash", Value::boolean(false), false, nullptr);
    ed.feedKeys(L"g");
    mb.reset();
    ed.feedKeys(L"x");
    check(mb.prompts.empty() && ed.currentMessage() == L"(No deletions requested)", L"T037: x without flags only echoes");
    writeBytes(dir / L"del1.txt", "1");
    writeBytes(dir / L"del2.txt", "2");
    ed.feedKeys(L"g");
    gotoName(ed, L"del1.txt");
    ed.feedKeys(L"d");
    mb.reset({L"no"});
    ed.feedKeys(L"x");
    check(mb.prompts.size() == 1 && mb.prompts[0] == L"Delete del1.txt? (yes or no) " && fs::exists(dir / L"del1.txt")
              && flagOf(ed, L"del1.txt") == L'D' && ed.currentMessage().empty(),
          L"T037: answering no keeps the file and the flag");
    gotoName(ed, L"del2.txt");
    ed.feedKeys(L"d");
    mb.reset({L"yes"});
    ed.feedKeys(L"x");
    check(mb.prompts.size() == 1 && mb.prompts[0] == L"Delete 2 files? (yes or no) " && !fs::exists(dir / L"del1.txt")
              && !fs::exists(dir / L"del2.txt") && ed.currentMessage() == L"Deleted 2 files" && flagOf(ed, L"del1.txt") == L'?',
          L"T037: yes deletes the flagged files and the listing updates");

    // T037: ごみ箱へ移す（既定）。まず部品で、移した先がごみ箱であることを確かめる
    fs::path bin;
    {
        const fs::path probe = tmp.root / L"trash-probe.txt";
        writeBytes(probe, "probe-content");
        std::wstring where;
        std::wstring error;
        try { where = nem::moveToTrash(probe.wstring()); } catch (const nem::NemError& e) { error = e.message; }
        const bool inBin = contains(where, L"$Recycle.Bin") || contains(where, L"$RECYCLE.BIN");
        check(error.empty() && !fs::exists(probe) && inBin && readBytes(where) == "probe-content",
              L"T037: moveToTrash puts the file into the Recycle Bin with its content");
        if (inBin) {
            bin = fs::path(where).parent_path();
            purgeRecycled(where);
        }
    }
    ed.options.setOption(L"delete-by-moving-to-trash", Value::boolean(true), false, nullptr);
    writeBytes(dir / L"trash-me.txt", "trash-me-content");
    fs::create_directories(dir / L"trash-dir");
    writeBytes(dir / L"trash-dir" / L"child.txt", "child");
    ed.feedKeys(L"g");
    gotoName(ed, L"trash-me.txt");
    ed.feedKeys(L"d");
    mb.reset({L"yes"});
    ed.feedKeys(L"x");
    check(mb.prompts.size() == 1 && mb.prompts[0] == L"Move to Trash trash-me.txt? (yes or no) " && !fs::exists(dir / L"trash-me.txt")
              && ed.currentMessage() == L"Moved to Trash 1 file" && flagOf(ed, L"trash-me.txt") == L'?',
          L"T037: x asks 'Move to Trash <name>?', removes it and echoes");
    {
        const fs::path r = bin.empty() ? fs::path() : findRecycled(bin, (dir / L"trash-me.txt").wstring());
        check(!r.empty() && readBytes(r) == "trash-me-content", L"T037: the file deleted by x is in the Recycle Bin");
        if (!r.empty()) purgeRecycled(r);
    }
    gotoName(ed, L"trash-dir");
    ed.feedKeys(L"d");
    mb.reset({L"y"});
    ed.feedKeys(L"x");
    {
        const fs::path r = bin.empty() ? fs::path() : findRecycled(bin, (dir / L"trash-dir").wstring());
        check(!fs::exists(dir / L"trash-dir") && !r.empty() && readBytes(r / L"child.txt") == "child",
              L"T037: a flagged directory goes to the Recycle Bin with its contents");
        if (!r.empty()) purgeRecycled(r);
    }
}

// ---- 窓の打鍵の経路 ----
//   実際の窓では、修飾の無い 1 文字は feedKey でなく Editor::insertText に届く（WM_CHAR）。Dired の 1 文字キーがこの経路で効くことを確かめる。
void testDiredTypedCharacters(Check check) {
    TempDir tmp;
    for (const wchar_t* n : {L"a.txt", L"b.txt", L"c.txt", L"d.txt", L"e.txt"}) writeBytes(tmp.root / n, "x");
    nem::Editor ed;
    FakeMinibuffer mb;
    mb.attach(ed);
    ed.options.setOption(L"delete-by-moving-to-trash", Value::boolean(false), false, nullptr);
    Value args = Value::obj();
    args.set(L"directory", Value::string(tmp.root.wstring()));
    ed.registry.call(L"dired", args);
    const std::wstring listing = ed.currentBuffer().name();
    auto type = [&](const wchar_t* s) { ed.insertText(s); };
    type(L"n");
    const bool n = atPoint(ed) == L"b.txt";
    type(L"p");
    check(n && atPoint(ed) == L"a.txt", L"T043/T044: typed n and p (window path) move");
    type(L"d");
    type(L"d");
    type(L"p");
    type(L"u");
    check(flagOf(ed, L"a.txt") == L'D' && flagOf(ed, L"b.txt") == L' ', L"T035/T036: typed d and u flag and unflag");
    ed.feedKeys(L"M-< n n");
    ed.feedKeys(L"C-u");
    type(L"3");
    type(L"n");
    check(atPoint(ed) == L"d.txt", L"T043: C-u 3 n typed in the window moves three entries");
    writeBytes(tmp.root / L"z.txt", "z");
    type(L"g");
    check(flagOf(ed, L"z.txt") == L' ', L"T039: typed g re-reads");
    type(L"s");
    check(ed.modes.modeLineName(ed.currentBufferId()) == L"Dired by date", L"T041: typed s sorts");
    type(L"s");
    mb.reset({L"yes"});
    type(L"x");
    check(mb.prompts.size() == 1 && !fs::exists(tmp.root / L"a.txt"), L"T037: typed x asks and deletes");
    mb.reset();
    type(L"C");
    check(mb.prompts.size() == 1 && startsWith(mb.prompts[0], L"Copy "), L"T038: typed C asks the destination");
    type(L"f");
    check(ed.currentBuffer().majorMode != L"dired-mode", L"T040: typed f opens the file");
    type(L"d");
    check(contains(ed.currentBuffer().text(), L"d"), L"typed d in a file buffer is inserted");
    ed.switchToBuffer(listing);
    type(L"^");
    check(ed.currentBuffer().name() != listing && ed.currentBuffer().majorMode == L"dired-mode", L"T045: typed ^ goes up");
    const std::wstring parent = ed.currentBuffer().name();
    type(L"q");
    check(ed.currentBuffer().name() != parent, L"T046: typed q quits the window");
}

// ---- T047: fill-paragraph ----
void testFill(Check check) {
    auto filled = [](const std::wstring& text, long long column, long long point = 0) {
        nem::Editor ed;
        ed.options.setOption(L"fill-column", Value::integer(column), false, nullptr);
        ed.currentBuffer().setText(text);
        ed.currentBuffer().setPoint(point);
        ed.feedKeys(L"M-q");
        return std::make_pair(ed.currentBuffer().text(), ed.currentBuffer().point());
    };
    check(filled(L"// これは長いコメントの行です。日本語でも折れます。", 20).first
              == L"// これは長いコメン\n// トの行です。日本\n// 語でも折れます。",
          L"T047: M-q folds Japanese comment (features.md example)");
    check(filled(L"1. aaa bbb ccc ddd\n   eee fff ggg hhh iii", 20).first == L"1. aaa bbb ccc ddd\n   eee fff ggg hhh\n   iii",
          L"T047: M-q keeps the hanging indent of the second line (features.md example)");
    {
        auto r = filled(L"aaa\nbbb\n\nccc\nddd\n", 70, 1);
        check(r.first == L"aaa bbb\n\nccc\nddd\n" && r.second == 7, L"T047: only the paragraph at point is filled; point goes to its end");
    }
    check(filled(L"x\n\naaa\nbbb", 70, 2).first == L"x\n\naaa bbb", L"T047: on a blank line the next paragraph is filled");
    check(filled(L"aaaaaaaaaaaaaaa bb", 10).first == L"aaaaaaaaaaaaaaa\nbb", L"T047: a word longer than fill-column stays on its own line");
    check(filled(L"aaaa bbbb cccc", 1).first == L"aaaa bbbb\ncccc", L"T047: fill-column under 10 counts as 10");
    check(filled(L"日本\n語です", 70).first == L"日本語です", L"T047: no space is added between wide characters when joining");
    check(filled(L"# aaa\n# bbb", 70).first == L"# aaa bbb", L"T047: the comment prefix is not repeated inside the line");
    check(filled(L"\U0001F600\U0001F600\U0001F600\U0001F600\U0001F600\U0001F600", 10).first
              == L"\U0001F600\U0001F600\U0001F600\U0001F600\U0001F600\n\U0001F600",
          L"T047: surrogate pairs are one wide character");
    check(filled(L"//\n", 70).first == L"\n", L"T047: a paragraph of bare comment marks becomes empty (same as nem.mac today)");
    {
        nem::Editor ed;
        const std::wstring longLine(30, L'a');
        const std::wstring text = longLine + L" " + longLine + L" " + longLine;
        ed.currentBuffer().setText(text);
        ed.feedKeys(L"M-q");
        const bool def = ed.currentBuffer().text() == longLine + L" " + longLine + L"\n" + longLine;
        ed.feedKeys(L"C-x u");
        check(def && ed.currentBuffer().text() == text, L"T047: default fill-column is 70, and C-x u undoes the fill");
        ed.currentBuffer().setText(L"short line");
        ed.feedKeys(L"M-q");
        check(!ed.currentBuffer().modified() && ed.currentBuffer().point() == 10, L"T047: an unchanged paragraph is not rewritten");
        ed.currentBuffer().setReadOnly(true);
        ed.feedKeys(L"M-q");
        check(startsWith(ed.currentMessage(), L"Buffer is read-only: "), L"T047: M-q refuses a read-only buffer");
    }
}

// ---- T048: M-x revert-buffer ----
void testRevert(Check check) {
    TempDir tmp;
    const fs::path file = tmp.root / L"r.txt";
    writeBytes(file, "one\ntwo\n");
    nem::Editor ed;
    FakeMinibuffer mb;
    mb.attach(ed);
    mb.reset({file.wstring()});
    ed.feedKeys(L"C-x C-f");
    ed.currentBuffer().setPoint(0);
    ed.insertText(L"XX");
    writeBytes(file, "one\r\ntwo\r\nthree\r\n");
    mb.reset({L"revert-buffer"});
    ed.feedKeys(L"M-x");
    check(ed.currentBuffer().text() == L"one\ntwo\nthree\n" && !ed.currentBuffer().modified() && ed.currentBuffer().point() == 2,
          L"T048: M-x revert-buffer re-reads the file, drops edits, keeps point, clears modified");
    check(ed.currentMessage() == L"Reverted r.txt (utf-8-dos)", L"T048: echo 'Reverted <name> (<coding>)'");

    ed.switchToBuffer(L"*scratch*");
    mb.reset({L"revert-buffer"});
    ed.feedKeys(L"M-x");
    check(ed.currentMessage() == L"このバッファは読み直せません", L"T048: a buffer without a file cannot be reverted");

    // g（special-mode の revert-buffer）: *grep* は同じコマンドをもう一度
    ed.compile->startInBuffer(L"*grep*", L"type r.txt", tmp.root.wstring(), true);
    ed.compile->waitAll(20000);
    ed.switchToBuffer(L"*grep*");
    writeBytes(file, "rerun-marker\n");
    ed.feedKeys(L"g");
    ed.compile->waitAll(20000);
    check(contains(ed.currentBuffer().text(), L"rerun-marker"), L"T048: g in *grep* runs the same command again");

    ed.switchToBuffer(L"*scratch*");
    ed.registry.call(L"list-buffers");
    ed.switchToBuffer(L"*Buffer List*");
    ed.getOrCreateBuffer(L"added-later");
    ed.feedKeys(L"g");
    check(contains(ed.findBuffer(L"*Buffer List*")->text(), L"added-later"), L"T048: g in *Buffer List* rebuilds the list");
}

// ---- T049: M-/ ----
void testDabbrev(Check check) {
    nem::Editor ed;
    nem::Buffer& older = ed.getOrCreateBuffer(L"other");
    older.setText(L"fooother foobar");
    ed.getOrCreateBuffer(L" hidden").setText(L"foohidden");
    nem::Buffer& b = ed.currentBuffer();
    const std::wstring base = L"foobar x fooqux\n";
    b.setText(base + L"foo\nfoozzz foolast");
    const long long at = static_cast<long long>(base.size()) + 3;
    b.setPoint(at);
    auto word = [&] { return b.substring(static_cast<long long>(base.size()), b.point()); };
    check(nem::resolveKey(ed.keymaps.stack(), {L"M-/"}).command == L"dabbrev-expand", L"T049: M-/ is bound to dabbrev-expand");
    std::vector<std::wstring> got;
    for (int i = 0; i < 5; ++i) {
        ed.feedKeys(L"M-/");
        got.push_back(word());
    }
    check(got == std::vector<std::wstring>{L"fooqux", L"foobar", L"foozzz", L"foolast", L"fooother"},
          L"T049: candidates come backward (nearest first), then forward, then other buffers, without duplicates");
    ed.feedKeys(L"M-/");
    check(word() == L"foo" && ed.currentMessage() == L"No further dynamic expansion for ‘foo’ found",
          L"T049: when candidates run out the typed prefix comes back with the message");
    ed.feedKeys(L"M-/");
    check(word() == L"fooqux", L"T049: M-/ after that starts again");
    ed.feedKeys(L"C-x u");
    check(word() == L"foo", L"T049: C-x u undoes one expansion");

    // 別のコマンドを挟むと、いまの語を頭にして探し直す
    ed.feedKeys(L"M-/ C-b C-f M-/");
    check(ed.currentMessage() == L"No dynamic expansion for ‘fooqux’ found" && word() == L"fooqux",
          L"T049: after another command the whole word is the new prefix");

    // 語の途中: その語自身は候補にしない
    b.setText(L"fooz\nfoobar");
    b.setPoint(8);
    ed.feedKeys(L"C-a C-f C-f C-f M-/");
    check(b.text() == L"fooz\nfoozbar", L"T049: in the middle of a word, that word is not a candidate");

    b.setText(L"abc ");
    b.setPoint(4);
    ed.feedKeys(L"M-/");
    check(ed.currentMessage() == L"No dynamic expansion for “” found" && b.text() == L"abc ", L"T049: no prefix");
    b.setText(L"qqq");
    b.setPoint(3);
    ed.feedKeys(L"M-/");
    check(ed.currentMessage() == L"No dynamic expansion for ‘qqq’ found", L"T049: no candidate");
    b.setText(L"日本語の単語 \n日本");
    b.setPoint(b.size());
    ed.feedKeys(L"M-/");
    check(b.text() == L"日本語の単語 \n日本語の単語", L"T049: Japanese words are completed");
    b.setText(L"fooh");
    b.setPoint(4);
    ed.feedKeys(L"M-/");
    check(b.text() == L"fooh", L"T049: buffers whose name starts with a space are skipped");
}

} // namespace

void runDiredMiscTests(Check check) {
    // 状態の置き場を一時フォルダへ（利用者の ~/.nem を読まない・書かない）。抜けるときに元へ戻す
    struct IsolatedNemHome {
        TempDir dir;
        std::optional<std::wstring> previous;
        IsolatedNemHome() {
            wchar_t buf[32768];
            const DWORD n = GetEnvironmentVariableW(L"NEM_HOME", buf, static_cast<DWORD>(std::size(buf)));
            if (n > 0 && n < std::size(buf)) previous = std::wstring(buf, n);
            SetEnvironmentVariableW(L"NEM_HOME", dir.root.c_str());
        }
        ~IsolatedNemHome() { SetEnvironmentVariableW(L"NEM_HOME", previous ? previous->c_str() : nullptr); }
    } home;
    testDiredKeys(check);
    testDiredTypedCharacters(check);
    testFill(check);
    testRevert(check);
    testDabbrev(check);
}

} // namespace nemtest
