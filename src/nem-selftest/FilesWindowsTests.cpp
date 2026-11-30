// nem-selftest: ファイル入出力・文字コード・~/.nem の状態・部分編集・窓とフレームの検査。
//   台本 08（部分編集）・09（ファイル）・10（バッファと窓）・15（パッチの --- と +++）・16（文字コードの名前）を、
//   中核の Editor がまだ無いので、部品（Coding・FileIO・Persist・PartialEdit・Window・Frames）を直接つないだ
//   小さなセッションで通す。台本の入力と期待値は nem.mac の docs/spec/conformance/*.json と同じ。
#include "NemCore/Buffer.h"
#include "NemCore/Coding.h"
#include "NemCore/FileIO.h"
#include "NemCore/Frames.h"
#include "NemCore/PartialEdit.h"
#include "NemCore/Persist.h"
#include "NemCore/Value.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace nemtest {

namespace {

using nem::Buffer;
using nem::FileState;
using nem::Value;

using CheckFn = void (*)(bool, const wchar_t*);

std::wstring g_tmp; // 検査用の一時ディレクトリ（OS の表記）

std::wstring tmpSlash() { return nem::toSlashes(g_tmp); }

std::vector<unsigned char> bytes(std::initializer_list<int> v) {
    std::vector<unsigned char> out;
    for (int x : v) out.push_back(static_cast<unsigned char>(x));
    return out;
}

std::vector<unsigned char> ascii(const char* s) {
    std::vector<unsigned char> out;
    while (*s) out.push_back(static_cast<unsigned char>(*s++));
    return out;
}

void put(const std::wstring& rel, const std::vector<unsigned char>& data) {
    nem::writeFileAtomic(nem::absolutePath(rel, g_tmp), data);
}

std::vector<unsigned char> get(const std::wstring& rel) {
    auto r = nem::readFileBytes(nem::absolutePath(rel, g_tmp));
    return r.has_value() ? *r : std::vector<unsigned char>{};
}

// 誤りの文言を取る（誤りが出なければ空文字ではなく「<no error>」）。
template <class F>
std::wstring errorOf(F&& f) {
    try {
        f();
    } catch (const nem::NemError& e) {
        return e.message;
    }
    return L"<no error>";
}

bool contains(const std::wstring& s, const wchar_t* part) { return s.find(part) != std::wstring::npos; }

// ---- 小さなセッション（Editor の代わり）。バッファの集合は末尾が最近使った（台本 10 の順） ----

struct Doc {
    std::unique_ptr<Buffer> buf;
    FileState st;
};

struct Session {
    std::vector<std::unique_ptr<Doc>> docs; // 作った順に並べ、switchTo で末尾へ回す
    std::unique_ptr<nem::Frames> frames;

    Session() {
        auto d = std::make_unique<Doc>();
        d->buf = std::make_unique<Buffer>(L"*scratch*");
        docs.push_back(std::move(d));
        frames = std::make_unique<nem::Frames>(*docs[0]->buf);
    }

    Doc& current() {
        Buffer* b = &frames->selectedWindow().buffer();
        for (auto& d : docs) if (d->buf.get() == b) return *d;
        return *docs[0];
    }
    Buffer& buffer() { return current().buf.operator*(); }

    std::vector<Buffer*> buffers() const {
        std::vector<Buffer*> out;
        for (const auto& d : docs) out.push_back(d->buf.get());
        return out;
    }
    std::vector<std::wstring> names() const {
        std::vector<std::wstring> out;
        for (const auto& d : docs) out.push_back(d->buf->name());
        return out;
    }
    Doc* find(const std::wstring& name) {
        for (auto& d : docs) if (d->buf->name() == name) return d.get();
        return nullptr;
    }

    void switchTo(Doc& d) {
        auto it = std::find_if(docs.begin(), docs.end(), [&](const std::unique_ptr<Doc>& p) { return p.get() == &d; });
        std::rotate(it, it + 1, docs.end());
        frames->selectedWindow().show(*d.buf);
    }

    // find-file: 絶対パスで比べ、無ければ読んで（無いファイルは空）作る。戻り値はバッファ名。
    std::wstring findFile(const std::wstring& path) {
        const std::wstring abs = nem::absolutePath(path, g_tmp);
        for (auto& d : docs) {
            if (d->st.path && *d->st.path == abs) {
                // switchTo は std::rotate で docs の並びを変える。d は「その位置」の参照なので、先に名前を取る
                const std::wstring hitName = d->buf->name();
                switchTo(*d);
                return hitName;
            }
        }
        nem::LoadResult lr = nem::loadFile(abs);
        auto d = std::make_unique<Doc>();
        d->buf = std::make_unique<Buffer>(nem::uniqueBufferName(nem::fileNameOf(abs), names()));
        d->buf->setText(lr.text);
        d->buf->setFilePath(abs);
        d->st.path = abs;
        d->st.coding = lr.coding;
        d->st.lastWrite = lr.lastWrite;
        Doc* raw = d.get();
        docs.push_back(std::move(d));
        switchTo(*raw);
        return raw->buf->name();
    }

    void save() {
        Doc& d = current();
        nem::saveToFile(d.st, d.buf->text());
        d.buf->setModified(false);
    }

    void typeText(const std::wstring& t) {
        Buffer& b = buffer();
        b.insert(b.point(), t);
        b.setPoint(b.point() + static_cast<long long>(nem::graphemeCount(t)));
    }

    void revertWith(const std::optional<std::wstring>& coding) {
        Doc& d = current();
        nem::LoadResult r = nem::revertWithCoding(d.st, coding);
        d.buf->setText(r.text);
    }
    void revert() {
        Doc& d = current();
        nem::LoadResult r = nem::revertBuffer(d.st);
        d.buf->setText(r.text);
    }
};

Value describeValue(const nem::FileCoding& c) {
    nem::CodingDescription d = nem::describeCoding(c);
    Value o = Value::obj();
    o.set(L"bom", Value::boolean(d.bom));
    o.set(L"coding", Value::string(d.coding));
    o.set(L"eol", Value::string(d.eol));
    o.set(L"name", Value::string(d.name));
    return o;
}

Value descr(bool bom, const wchar_t* coding, const wchar_t* eol, const wchar_t* name) {
    Value o = Value::obj();
    o.set(L"bom", Value::boolean(bom));
    o.set(L"coding", Value::string(coding));
    o.set(L"eol", Value::string(eol));
    o.set(L"name", Value::string(name));
    return o;
}

Value bufEntry(const wchar_t* name, bool hasFile, const std::wstring& file, long long size) {
    Value o = Value::obj();
    o.set(L"file", hasFile ? Value::string(file) : Value::null());
    o.set(L"modified", Value::boolean(false));
    o.set(L"name", Value::string(name));
    o.set(L"size", Value::integer(size));
    return o;
}

// buffer-list の戻り値の file を `/` に揃えて（W-10）台本の {tmp}/… と比べる。
Value slashFiles(Value v) {
    for (Value& e : v.list) {
        auto it = e.object.find(L"file");
        if (it != e.object.end() && it->second.isString()) it->second = Value::string(nem::toSlashes(it->second.s));
    }
    return v;
}

Value winEntry(const wchar_t* buffer, long long index, bool selected) {
    Value o = Value::obj();
    o.set(L"buffer", Value::string(buffer));
    o.set(L"index", Value::integer(index));
    o.set(L"point", Value::integer(0));
    o.set(L"selected", Value::boolean(selected));
    return o;
}

// ---- 台本 08・15: 部分編集 ----

void test08(CheckFn check) {
    Buffer b(L"*scratch*");
    b.insert(0, L"one\ntwo\nthree\nfour\nfive\n");
    b.setPoint(b.size());
    check(b.size() == 24, L"08: insert -> 24");
    check(nem::bufferLines(b, 2, 2) == L"*scratch*: 2-3 行目 / 全 6 行\n2| two\n3| three\n", L"08: buffer-lines start=2 count=2");
    check(nem::bufferLines(b, 99, 5) == L"（*scratch* は全 6 行。99 行目はありません）", L"08: buffer-lines beyond the end");
    check(nem::searchLines(b, L"^t") == L"2| two\n3| three\n（2 件 / 全 6 行）", L"08: search-lines ^t");
    check(nem::searchLines(b, L"zzz") == L"（合う行はありません。全 6 行）", L"08: search-lines no match");
    check(nem::replaceText(b, L"three", L"THREE") == L"ok: 1 か所（3 行目）", L"08: replace-text three -> THREE");
    const std::wstring err = errorOf([&] { nem::replaceText(b, L"o", L"0"); });
    check(contains(err, L"old に合う所が 3 か所あります（1 行目・2 行目・4 行目）"), L"08: replace-text multiple without all -> error");
    check(b.text() == L"one\ntwo\nTHREE\nfour\nfive\n", L"08: failed replace-text leaves the buffer");
    check(nem::replaceText(b, L"o", L"0", true) == L"ok: 3 か所（1 行目・2 行目・4 行目）", L"08: replace-text all");
    std::wstring echo;
    check(nem::applyPatch(b, L"@@ -1,3 +1,3 @@\n 0ne\n-tw0\n+TWO\n THREE\n", &echo) == L"ok: 1 行目: -3 +3（全 6 行）", L"08: apply-patch");
    check(echo == L"パッチを当てました: 1 行目: -3 +3", L"08: apply-patch echo");
    check(b.text() == L"0ne\nTWO\nTHREE\nf0ur\nfive\n", L"08: buffer-string after the patch");
    check(b.point() == 24, L"08: point stays 24");
    const std::wstring e2 = errorOf([&] { nem::applyPatch(b, L"@@ -1,2 +1,2 @@\n nothere\n-x\n+y\n"); });
    check(contains(e2, L"塊 1（@@ -1）が当たりません。"), L"08: apply-patch no match -> error");
    check(b.text() == L"0ne\nTWO\nTHREE\nf0ur\nfive\n", L"08: failed apply-patch leaves the buffer");
    check(errorOf([&] { nem::replaceText(b, L"", L"x"); }) == L"old が空です", L"08: replace-text empty old");
    check(errorOf([&] { nem::replaceText(b, L"absent", L"x"); }).find(L"old に合う所がありません") == 0, L"08: replace-text no match");
    check(errorOf([&] { nem::applyPatch(b, L"no hunks here"); }).find(L"パッチの行が読めません") == 0 ||
              errorOf([&] { nem::applyPatch(b, L"--- a\n+++ b\n"); }) == L"パッチに @@ の塊がありません（unified diff で書く）",
          L"08: apply-patch without hunks -> error");
    b.setReadOnly(true);
    check(errorOf([&] { nem::replaceText(b, L"five", L"5"); }) == L"Buffer is read-only: *scratch*", L"08: read-only replace-text");
    check(errorOf([&] { nem::applyPatch(b, L"@@ -1,1 +1,1 @@\n-0ne\n+one\n"); }) == L"Buffer is read-only: *scratch*", L"08: read-only apply-patch");
    b.setReadOnly(false);
}

void test15(CheckFn check) {
    Buffer b(L"*scratch*");
    b.insert(0, L"select 1;\n-- old comment\nselect 2;\n");
    check(b.size() == 35, L"15: insert -> 35");
    check(nem::applyPatch(b, L"--- a/q.sql\n+++ b/q.sql\n@@ -1,3 +1,3 @@\n select 1;\n--- old comment\n+++ new line\n select 2;\n") ==
              L"ok: 1 行目: -3 +3（全 4 行）",
          L"15: dashes inside a hunk are content");
    check(b.text() == L"select 1;\n++ new line\nselect 2;\n", L"15: buffer-string (-- deleted, ++ added)");

    b.deleteRange(0, b.size());
    b.insert(0, L"a\nb\nc\nd\ne\n");
    check(nem::applyPatch(b, L"diff --git a/x b/x\n--- a/x\n+++ b/x\n@@ -1,2 +1,2 @@\n a\n-b\n+B\ndiff --git a/x b/x\n--- a/x\n+++ b/x\n@@ -5,1 +5,1 @@\n-e\n+E\n") ==
              L"ok: 1 行目: -2 +2, 5 行目: -1 +1（全 6 行）",
          L"15: two files' headers end the hunk");
    check(b.text() == L"a\nB\nc\nd\nE\n", L"15: buffer-string after two hunks");
    b.undoOnce();
    check(b.text() == L"a\nb\nc\nd\ne\n", L"15: one undo restores both hunks");

    b.deleteRange(0, b.size());
    b.insert(0, L"l1\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nX\nl11\nl12\nX\nl14\n");
    check(b.size() == 43, L"15: insert -> 43");
    check(nem::applyPatch(b, L"@@ -1,1 +1,4 @@\n l1\n+a\n+b\n+c\n@@ -10,1 +13,1 @@\n-X\n+Y\n") ==
              L"ok: 1 行目: -1 +4, 10 行目: -1 +1（全 18 行）",
          L"15: shift counts original lines only");
    check(b.text() == L"l1\na\nb\nc\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nY\nl11\nl12\nX\nl14\n", L"15: buffer-string after the shifted hunk");
}

// ---- 台本 09: ファイル・文字コード ----

void test09(CheckFn check) {
    put(L"bom.txt", bytes({0xEF, 0xBB, 0xBF, 'h', 'i', '\n'}));
    put(L"crlf.txt", ascii("a\r\nb\r\n"));
    put(L"sjis.txt", bytes({0x93, 0xFA, 0x96, 0x7B, 0x0D, 0x0A}));
    put(L"sub\\a.txt", ascii("A\n"));

    Session s;
    check(s.findFile(L"crlf.txt") == L"crlf.txt", L"09: find-file crlf.txt");
    check(describeValue(s.current().st.coding) == descr(false, L"utf-8", L"crlf", L"utf-8-dos"), L"09: describe crlf.txt -> utf-8-dos");
    check(s.buffer().text() == L"a\nb\n", L"09: crlf.txt is LF in the buffer");
    s.buffer().setPoint(s.buffer().size());
    s.typeText(L"c\n");
    check(s.buffer().point() == 6, L"09: insert -> 6");
    s.save();
    check(get(L"crlf.txt") == ascii("a\r\nb\r\nc\r\n"), L"09: save-buffer restores CRLF");

    check(s.findFile(L"new.txt") == L"new.txt", L"09: find-file new.txt (no file)");
    check(s.buffer().size() == 0 && !s.buffer().modified() && s.buffer().point() == 0, L"09: new.txt is empty and unmodified");
    check(nem::toSlashes(s.buffer().filePath()) == tmpSlash() + L"/new.txt", L"09: new.txt path is {tmp}/new.txt");
    check(describeValue(s.current().st.coding) == descr(false, L"utf-8", L"lf", L"utf-8-unix"), L"09: describe new.txt -> utf-8-unix");
    s.typeText(L"x");
    s.save();
    check(get(L"new.txt") == ascii("x"), L"09: new file saved");

    {
        Value expected = Value::array({bufEntry(L"*scratch*", false, L"", 0),
                                       bufEntry(L"crlf.txt", true, tmpSlash() + L"/crlf.txt", 6),
                                       bufEntry(L"new.txt", true, tmpSlash() + L"/new.txt", 1)});
        check(slashFiles(nem::bufferListValue(s.buffers())) == expected, L"09: buffer-list");
    }

    check(s.findFile(L"sub/a.txt") == L"a.txt", L"09: find-file sub/a.txt (relative, forward slash)");
    check(s.buffer().name() == L"a.txt", L"09: buffer-name a.txt");

    check(s.findFile(tmpSlash() + L"/sjis.txt") == L"sjis.txt", L"09: find-file sjis.txt (absolute, forward slash)");
    check(describeValue(s.current().st.coding) == descr(false, L"cp932", L"crlf", L"cp932-dos"), L"09: describe sjis.txt -> cp932-dos");
    check(s.buffer().text() == L"日本\n", L"09: sjis.txt decodes to 日本");
    s.buffer().setPoint(s.buffer().size());
    s.typeText(L"語\n");
    check(s.buffer().point() == 5, L"09: insert 語 -> 5");
    s.save();
    check(get(L"sjis.txt") == bytes({0x93, 0xFA, 0x96, 0x7B, 0x0D, 0x0A, 0x8C, 0xEA, 0x0D, 0x0A}), L"09: sjis.txt saved as CP932 CRLF");

    check(s.findFile(tmpSlash() + L"/bom.txt") == L"bom.txt", L"09: find-file bom.txt");
    check(describeValue(s.current().st.coding) == descr(true, L"utf-8", L"lf", L"utf-8-with-signature-unix"), L"09: describe bom.txt -> with-signature");
    s.typeText(L"x");
    s.save();
    check(get(L"bom.txt") == bytes({0xEF, 0xBB, 0xBF, 'x', 'h', 'i', '\n'}), L"09: BOM is kept on save");
    nem::setBufferFileCodingSystem(s.current().st, std::wstring(L"cp932"), std::wstring(L"crlf"));
    s.save();
    check(get(L"bom.txt") == bytes({'x', 'h', 'i', 0x0D, 0x0A}), L"09: set-buffer-file-coding-system cp932/crlf drops the BOM");
    check(describeValue(s.current().st.coding) == descr(false, L"cp932", L"crlf", L"cp932-dos"), L"09: describe after set -> cp932-dos");

    // 表せない文字は保存の誤り（files-state.md §3.3）
    s.typeText(L"\U0001F600");
    const std::wstring bad = errorOf([&] { s.save(); });
    check(contains(bad, L"cp932 で表せない文字があります"), L"09: unrepresentable character in cp932 -> error");
    check(get(L"bom.txt") == bytes({'x', 'h', 'i', 0x0D, 0x0A}), L"09: failed save leaves the file");
}

// ---- 台本 16: 文字コードの名前の往復 ----

void test16(CheckFn check) {
    put(L"r.txt", ascii("\xE6\x97\xA5\xE6\x9C\xAC\n")); // UTF-8 の「日本\n」
    put(L"u.txt", ascii("abc\n"));

    Session s;
    check(s.findFile(L"u.txt") == L"u.txt", L"16: find-file u.txt");
    nem::setBufferFileCodingSystem(s.current().st, std::wstring(L"utf-8-with-signature-dos"), std::nullopt);
    check(describeValue(s.current().st.coding) == descr(true, L"utf-8", L"crlf", L"utf-8-with-signature-dos"), L"16: set utf-8-with-signature-dos");
    s.save();
    check(get(L"u.txt") == bytes({0xEF, 0xBB, 0xBF, 'a', 'b', 'c', 0x0D, 0x0A}), L"16: saved with BOM and CRLF");
    nem::setBufferFileCodingSystem(s.current().st, std::wstring(L"utf-8-unix"), std::nullopt);
    check(describeValue(s.current().st.coding) == descr(false, L"utf-8", L"lf", L"utf-8-unix"), L"16: set utf-8-unix");
    check(errorOf([&] { nem::setBufferFileCodingSystem(s.current().st, std::wstring(L"cp932-with-signature"), std::nullopt); }) != L"<no error>",
          L"16: cp932-with-signature -> error");
    nem::setBufferFileCodingSystem(s.current().st, std::wstring(L"cp932-dos"), std::nullopt);
    check(describeValue(s.current().st.coding) == descr(false, L"cp932", L"crlf", L"cp932-dos"), L"16: set cp932-dos");
    nem::setBufferFileCodingSystem(s.current().st, std::wstring(L"Shift_JIS"), std::wstring(L"unix"));
    check(describeValue(s.current().st.coding) == descr(false, L"cp932", L"lf", L"cp932-unix"), L"16: alias Shift_JIS + eol unix");
    check(errorOf([&] { nem::setBufferFileCodingSystem(s.current().st, std::wstring(L"latin-1"), std::nullopt); }) != L"<no error>",
          L"16: unknown coding -> error");

    check(s.findFile(L"r.txt") == L"r.txt", L"16: find-file r.txt");
    s.revertWith(std::wstring(L"cp932"));
    s.revert(); // 指定して読んだ文字コードを覚えている
    check(describeValue(s.current().st.coding) == descr(false, L"cp932", L"lf", L"cp932-unix"), L"16: revert-buffer keeps the explicit read coding");
    s.revertWith(std::nullopt); // 判定し直す
    check(describeValue(s.current().st.coding) == descr(false, L"utf-8", L"lf", L"utf-8-unix"), L"16: revert-buffer-with-coding-system without coding re-detects");
    check(s.buffer().text() == L"日本\n", L"16: buffer-string is 日本");
}

// ---- 台本 10: バッファ名の <2>・窓の分割と選択 ----

void test10(CheckFn check) {
    put(L"a\\x.txt", ascii("a\n"));
    put(L"b\\x.txt", ascii("b\n"));

    Session s;
    check(s.findFile(L"a/x.txt") == L"x.txt", L"10: find-file a/x.txt");
    check(s.findFile(tmpSlash() + L"/b/x.txt") == L"x.txt<2>", L"10: find-file b/x.txt -> x.txt<2>");
    {
        Value expected = Value::array({bufEntry(L"*scratch*", false, L"", 0),
                                       bufEntry(L"x.txt", true, tmpSlash() + L"/a/x.txt", 2),
                                       bufEntry(L"x.txt<2>", true, tmpSlash() + L"/b/x.txt", 2)});
        check(slashFiles(nem::bufferListValue(s.buffers())) == expected, L"10: buffer-list order and names");
    }
    // 同じファイルをもう一度開けば同じバッファ
    check(s.findFile(L"a/x.txt") == L"x.txt", L"10: find-file the same file returns the same buffer");
    check(s.findFile(tmpSlash() + L"/b/x.txt") == L"x.txt<2>", L"10: back to x.txt<2>");
    check(s.names().size() == 3, L"10: still 3 buffers");

    nem::Frame& f = s.frames->current();
    f.split(false);
    check(nem::windowListValue(f) == Value::array({winEntry(L"x.txt<2>", 0, true), winEntry(L"x.txt<2>", 1, false)}),
          L"10: split-window-below: the original stays selected");
    f.otherWindow(1);
    check(nem::windowListValue(f) == Value::array({winEntry(L"x.txt<2>", 0, false), winEntry(L"x.txt<2>", 1, true)}),
          L"10: other-window");
    s.switchTo(*s.find(L"*scratch*"));
    f.deleteOtherWindows();
    check(nem::windowListValue(f) == Value::array({winEntry(L"*scratch*", 0, true)}), L"10: delete-other-windows keeps the selected one");

    // kill-buffer x.txt（窓には出していない）
    {
        auto it = std::find_if(s.docs.begin(), s.docs.end(), [](const std::unique_ptr<Doc>& d) { return d->buf->name() == L"x.txt"; });
        Buffer* killed = it->get()->buf.get();
        s.frames->replaceBuffer(*killed, *s.docs[0]->buf);
        s.docs.erase(it);
    }
    {
        Value expected = Value::array({bufEntry(L"x.txt<2>", true, tmpSlash() + L"/b/x.txt", 2),
                                       bufEntry(L"*scratch*", false, L"", 0)});
        check(slashFiles(nem::bufferListValue(s.buffers())) == expected, L"10: buffer-list after kill-buffer");
    }

    // 窓の補助の規則
    {
        Session t;
        nem::Frame& g = t.frames->current();
        check(errorOf([&] { g.deleteWindow(g.selectedWindow()); }) == L"Attempt to delete minibuffer or sole ordinary window",
              L"10: delete-window on the sole window -> error");
        nem::Window& second = g.split(true);
        check(g.windows().size() == 2 && g.windows()[1] == &second, L"10: split-window-right puts the new window on the right");
        g.otherWindow(1); // split は元の窓を選んだまま。新しい窓（右）へ移ってから -1 で戻る
        check(&g.selectedWindow() == &second, L"10: other-window 1 selects the new window");
        g.otherWindow(-1);
        check(&g.selectedWindow() == g.windows()[0], L"10: other-window -1 wraps backwards");
        g.deleteWindow(g.selectedWindow());
        check(g.windows().size() == 1 && &g.selectedWindow() == &second, L"10: delete-window selects the remaining window");
    }

    // フレーム
    {
        Session t;
        check(t.frames->count() == 1 && t.frames->current().id() == 1, L"10: first frame has id 1");
        check(errorOf([&] { t.frames->deleteFrame(t.frames->current()); }) == L"Attempt to delete the sole visible or iconified frame",
              L"10: delete-frame on the sole frame -> error");
        nem::Frame& f2 = t.frames->makeFrame(*t.docs[0]->buf);
        check(f2.id() == 2 && &t.frames->current() == &f2, L"10: make-frame selects the new frame (id 2)");
        Value fl = nem::frameListValue(*t.frames);
        check(fl.list.size() == 2 && fl.list[1].get(L"selected")->b && !fl.list[0].get(L"selected")->b && fl.list[1].get(L"windows")->i == 1,
              L"10: frame-list");
        t.frames->otherFrame(1);
        check(t.frames->current().id() == 1, L"10: other-frame wraps to frame 1");
        t.frames->deleteOtherFrames();
        check(t.frames->count() == 1, L"10: delete-other-frames");
        nem::Frame& f3 = t.frames->makeFrame(*t.docs[0]->buf);
        check(f3.id() == 3, L"10: frame ids are never renumbered");
    }

    // *Buffer List* の形（features.md §20）
    {
        std::vector<std::pair<long long, std::wstring>> items;
        const std::wstring text = nem::bufferListText(s.buffers(), s.docs[1]->buf.get(), &items);
        check(text.find(L" MR Buffer") == 0, L"10: *Buffer List* header");
        check(items.size() == 2 && items[0].second == L"x.txt<2>" && items[0].first == 3, L"10: *Buffer List* lineItems (line 3 -> x.txt<2>)");
        check(contains(text, L" -- ------"), L"10: *Buffer List* separator");
    }
}

// ---- ~/.nem の状態（files-state.md §1・W-23） ----

void testPersist(CheckFn check) {
    const std::wstring home = g_tmp + L"\\nemhome";
    wchar_t previous[MAX_PATH * 4] = {};
    const DWORD previousLength = GetEnvironmentVariableW(L"NEM_HOME", previous, static_cast<DWORD>(std::size(previous)));
    SetEnvironmentVariableW(L"NEM_HOME", home.c_str());
    SetEnvironmentVariableW(L"NEM_SNAPSHOT", nullptr);

    check(nem::nemDirectory() == nem::absolutePath(home, L""), L"persist: NEM_HOME overrides ~/.nem");
    check(!nem::readStateObject(nem::StateFile::CustomJson).has_value(), L"persist: no file -> nullopt (not an error)");

    Value v = Value::obj();
    v.set(L"theme", Value::string(L"dark"));
    v.set(L"size", Value::integer(14));
    nem::writeStateObject(nem::StateFile::CustomJson, v);
    check(nem::isDirectory(home), L"persist: the .nem directory is created");
    auto back = nem::readStateObject(nem::StateFile::CustomJson);
    check(back.has_value() && *back == v, L"persist: custom.json round trip");
    auto raw = nem::readFileBytes(nem::stateFilePath(nem::StateFile::CustomJson));
    check(raw.has_value() && !raw->empty() && (*raw)[0] == '{', L"persist: UTF-8 without BOM");

    // 壊れたファイルは unreadable に積む（起動を止めない）
    nem::writeFileAtomic(nem::stateFilePath(nem::StateFile::MacrosJson), ascii("{not json"));
    std::vector<std::wstring> unreadable;
    check(!nem::readStateObject(nem::StateFile::MacrosJson, &unreadable).has_value() && unreadable.size() == 1 &&
              unreadable[0] == L"macros.json",
          L"persist: broken json -> unreadable list");
    // BOM 付きも読める（W-20）
    nem::writeFileAtomic(nem::stateFilePath(nem::StateFile::HistoryJson), bytes({0xEF, 0xBB, 0xBF, '{', '}'}));
    check(nem::readStateObject(nem::StateFile::HistoryJson).has_value(), L"persist: BOM is skipped");

    // NEM_SNAPSHOT: 読まず・書かない
    SetEnvironmentVariableW(L"NEM_SNAPSHOT", L"1");
    check(nem::isSnapshotLaunch(), L"persist: NEM_SNAPSHOT is detected");
    check(!nem::readStateObject(nem::StateFile::CustomJson).has_value(), L"persist: snapshot launch reads nothing");
    nem::Value w = Value::obj();
    w.set(L"x", Value::integer(1));
    nem::writeStateObject(nem::StateFile::LlmJson, w);
    check(!nem::fileExists(nem::stateFilePath(nem::StateFile::LlmJson)), L"persist: snapshot launch writes nothing");
    SetEnvironmentVariableW(L"NEM_SNAPSHOT", nullptr);
    // 元へ戻す（消すと、以後の検査が呼び出し側の隔離から外れる）
    SetEnvironmentVariableW(L"NEM_HOME", previousLength > 0 && previousLength < std::size(previous) ? previous : nullptr);
}

// ---- §4.1 開く要求の受け側（起動の口の OpenRequest::toArgs() の形） ----

void testOpenArgs(CheckFn check) {
    Value a = Value::obj();
    a.set(L"path", Value::string(L"sub/a.txt"));
    a.set(L"line", Value::integer(3));
    a.set(L"column", Value::integer(2));
    nem::OpenArgs o = nem::parseOpenArgs(a, g_tmp);
    check(nem::toSlashes(o.path) == tmpSlash() + L"/sub/a.txt" && o.line == 3 && o.column == 2, L"open-args: path/line/column are read");
    Value s = Value::string(L"x.txt");
    check(nem::toSlashes(nem::parseOpenArgs(s, g_tmp).path) == tmpSlash() + L"/x.txt", L"open-args: a bare string is the path");
    check(errorOf([&] { nem::parseOpenArgs(Value::obj(), g_tmp); }) == L"path を与える", L"open-args: missing path -> error");
    const std::wstring unc = L"\\\\wsl$\\Ubuntu\\home\\me\\f.txt";
    Value u = Value::obj();
    u.set(L"path", Value::string(unc));
    check(nem::parseOpenArgs(u, g_tmp).path == unc, L"open-args: UNC path stays (W-27)");

    Buffer b(L"*scratch*");
    b.insert(0, L"ab\ncde\nf");
    check(nem::positionForLineColumn(b, std::nullopt, std::nullopt) == 0, L"open-args: no line -> 0");
    check(nem::positionForLineColumn(b, 0, std::nullopt) == 0, L"open-args: line 0 -> first line");
    check(nem::positionForLineColumn(b, 2, 2) == 4, L"open-args: line 2 column 2");
    check(nem::positionForLineColumn(b, 2, 99) == 6, L"open-args: column beyond the end -> end of line");
    check(nem::positionForLineColumn(b, 99, std::nullopt) == 7, L"open-args: line beyond the end -> last line");

    // 保存の通知
    std::wstring saved;
    nem::fileEvents().saved = [&](const std::wstring& p) { saved = p; };
    FileState st;
    st.path = nem::absolutePath(L"ev.txt", g_tmp);
    nem::saveToFile(st, L"z");
    check(saved == *st.path, L"open-args: saved event fires with the absolute path");
    nem::fileEvents().saved = nullptr;
    std::wstring opened;
    nem::fileEvents().opened = [&](const std::wstring& p) { opened = p; };
    nem::notifyFileOpened(*st.path);
    check(opened == *st.path, L"open-args: opened event fires");
    nem::fileEvents().opened = nullptr;
}

// ---- 文字コードの部品 ----

void testCoding(CheckFn check) {
    nem::DecodeResult d = nem::decodeFileBytes(bytes({0xEF, 0xBB, 0xBF, 'h', 'i', '\r', '\n'}));
    check(d.text == L"hi\n" && d.coding.bom && d.coding.lineEnding == nem::LineEnding::Crlf, L"coding: BOM + CRLF detected, BOM skipped");
    d = nem::decodeFileBytes(bytes({'a', '\r', 'b', '\n'}));
    check(d.text == L"a\rb\n" && d.coding.lineEnding == nem::LineEnding::Lf, L"coding: a lone CR stays");
    d = nem::decodeFileBytes(bytes({0x93, 0xFA}));
    check(d.text == L"日" && d.coding.encoding == nem::Encoding::Cp932 && !d.coding.bom, L"coding: not UTF-8 -> CP932");
    check(errorOf([&] { nem::decodeFileBytes(bytes({0xFF, 0xFF, 0xFF})); }) != L"<no error>", L"coding: neither -> error");
    nem::FileCoding c;
    c.encoding = nem::Encoding::Cp932;
    check(errorOf([&] { nem::encodeFileBytes(L"\U0001F600", c); }).find(L"cp932 で表せない文字があります（") == 0, L"coding: unrepresentable -> error");
}

} // namespace

void runFilesWindowsTests(CheckFn check) {
    wchar_t buf[MAX_PATH * 2];
    const DWORD n = GetTempPathW(static_cast<DWORD>(std::size(buf)), buf);
    std::wstring base(buf, n);
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
    g_tmp = base + L"\\nem-selftest-files-" + std::to_wstring(GetCurrentProcessId());
    std::error_code ec;
    std::filesystem::remove_all(g_tmp, ec);
    std::filesystem::create_directories(g_tmp, ec);
    g_tmp = nem::absolutePath(g_tmp, L"");

    try {
        testCoding(check);
        test08(check);
        test15(check);
        test09(check);
        test16(check);
        test10(check);
        testPersist(check);
        testOpenArgs(check);
    } catch (const std::exception& e) {
        check(false, L"files/windows tests: unexpected exception");
        (void)e;
    }

    std::filesystem::remove_all(g_tmp, ec);
}

} // namespace nemtest
