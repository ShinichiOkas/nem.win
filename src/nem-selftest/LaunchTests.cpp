// nem-selftest: 起動の口（NemWin/Launch.h）の検査。窓なし・レジストリに触らない。
//   引数の解釈（+行・複数ファイル・~・相対・UNC・nemac: URL・file: URL・- のフラグ）、
//   WM_COPYDATA のペイロードの往復（encode → decode）、FileAssoc の dryRun（値の設計だけ。書かない）、
//   DropTarget::pathsFromHDrop（HDROP を自分で作る）。
#include "NemWin/Launch.h"
#include "NemWin/FileAssoc.h"
#include "NemWin/DropTarget.h"
#include "NemCore/FileIO.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstring>
#include <string>
#include <vector>

namespace nemtest {

namespace {

using nem::launch::OpenRequest;

// DROPFILES（CF_HDROP の中身）を自分で組む: ヘッダ＋ダブル NUL 終端の UTF-16 の列。
HGLOBAL makeHDrop(const std::vector<std::wstring>& paths) {
    size_t chars = 1; // 末尾の NUL
    for (const auto& p : paths) chars += p.size() + 1;
    size_t bytes = sizeof(DROPFILES) + chars * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GHND, bytes);
    if (!h) return nullptr;
    auto* df = static_cast<DROPFILES*>(GlobalLock(h));
    df->pFiles = sizeof(DROPFILES);
    df->fWide = TRUE;
    auto* dst = reinterpret_cast<wchar_t*>(reinterpret_cast<char*>(df) + sizeof(DROPFILES));
    for (const auto& p : paths) {
        std::memcpy(dst, p.c_str(), (p.size() + 1) * sizeof(wchar_t));
        dst += p.size() + 1;
    }
    *dst = L'\0';
    GlobalUnlock(h);
    return h;
}

} // namespace

void runLaunchTests(void (*check)(bool, const wchar_t*)) {
    const std::wstring cwd = L"C:\\work\\proj";
    const std::wstring home = nem::homeDirectory();

    // 1. `+10 a.txt b.txt`: +行は直後の 1 つだけ。相対は cwd から
    {
        auto r = nem::launch::parseArguments({L"+10", L"a.txt", L"b.txt"}, cwd);
        check(r.size() == 2, L"launch: +10 a.txt b.txt -> 2 requests");
        check(r.size() == 2 && r[0].path == L"C:\\work\\proj\\a.txt" && r[0].line && *r[0].line == 10,
              L"launch: first gets line 10 and absolute path from cwd");
        check(r.size() == 2 && r[1].path == L"C:\\work\\proj\\b.txt" && !r[1].line,
              L"launch: +line does not carry over to second file");
    }

    // 2. ファイルごとの +行・末尾の +行だけは捨てる・- のフラグは飛ばす
    {
        auto r = nem::launch::parseArguments({L"-flag", L"+3", L"x.c", L"+7", L"y.h", L"+99"}, cwd);
        check(r.size() == 2 && r[0].line && *r[0].line == 3 && r[1].line && *r[1].line == 7,
              L"launch: +3 x.c +7 y.h -> each file gets its own line");
        check(r.size() == 2, L"launch: trailing +99 without file is dropped, -flag skipped");
    }

    // 3. 引数なし → 空（起動する／前に出すだけ）
    check(nem::launch::parseArguments({}, cwd).empty(), L"launch: no args -> empty");

    // 4. `~/x` は %USERPROFILE%
    {
        auto r = nem::launch::parseArguments({L"~/x.txt"}, cwd);
        check(r.size() == 1 && !home.empty() && r[0].path == home + L"\\x.txt", L"launch: ~/x.txt -> %USERPROFILE%\\x.txt");
    }

    // 5. UNC（W-27: \\wsl$\… はそのまま開く）
    {
        auto r = nem::launch::parseArguments({L"\\\\wsl$\\Ubuntu\\home\\me\\a.txt"}, cwd);
        check(r.size() == 1 && r[0].path == L"\\\\wsl$\\Ubuntu\\home\\me\\a.txt", L"launch: \\\\wsl$ UNC kept as-is (W-27)");
    }

    // 6. nemac: URL（§4.3）
    {
        auto r = nem::launch::parseNemacUrl(L"nemac://open?path=C%3A%2FUsers%2Fme%2F%E6%97%A5%E6%9C%AC%E8%AA%9E%20hoge.txt&line=12&column=5");
        check(r.has_value(), L"launch: nemac://open parses");
        check(r && r->path == L"C:\\Users\\me\\日本語 hoge.txt", L"launch: nemac path percent-decoded (UTF-8) and / -> \\");
        check(r && r->line && *r->line == 12 && r->column && *r->column == 5, L"launch: nemac line=12 column=5");
        check(!nem::launch::parseNemacUrl(L"nemac://run?command=kill-buffer").has_value(), L"launch: nemac host other than open is rejected");
        check(!nem::launch::parseNemacUrl(L"nemac://open?path=relative%2Fx.txt").has_value(), L"launch: nemac relative path is rejected");
        check(!nem::launch::parseNemacUrl(L"nemac://open?line=3").has_value(), L"launch: nemac without path is rejected");
        auto u = nem::launch::parseNemacUrl(L"NEMAC://OPEN?path=C%3A%5Cx.txt&line=abc");
        check(u && u->path == L"C:\\x.txt" && !u->line, L"launch: scheme/host case-insensitive, unreadable line ignored");
        auto unc = nem::launch::parseNemacUrl(L"nemac://open?path=%5C%5Cserver%5Cshare%5Cf.txt");
        check(unc && unc->path == L"\\\\server\\share\\f.txt", L"launch: nemac UNC path accepted");
    }

    // 7. file: URL は path だけの要求
    {
        auto r = nem::launch::parseNemacUrl(L"file:///C:/tmp/a%20b.txt");
        check(r && r->path == L"C:\\tmp\\a b.txt" && !r->line, L"launch: file:///C:/tmp/a%20b.txt -> C:\\tmp\\a b.txt");
    }

    // 8. 引数の中の nemac: URL（+行は URL に line が無いときだけ補う）
    {
        auto r = nem::launch::parseArguments({L"+4", L"nemac://open?path=C%3A%2Fz.txt"}, cwd);
        check(r.size() == 1 && r[0].path == L"C:\\z.txt" && r[0].line && *r[0].line == 4, L"launch: +4 nemac:// -> line from +4");
    }

    // 9. パーセント符号化の往復
    {
        std::wstring s = L"C:/日本語 a_b-c.txt";
        std::wstring enc = nem::launch::percentEncode(s);
        check(enc == L"C%3A/%E6%97%A5%E6%9C%AC%E8%AA%9E%20a_b-c.txt", L"launch: percentEncode keeps alnum . / ~ _ - only");
        check(nem::launch::percentDecode(enc) == s, L"launch: percentDecode(percentEncode(s)) == s");
    }

    // 10. WM_COPYDATA のペイロードの往復（窓なし）
    {
        OpenRequest a; a.path = L"C:\\a.txt"; a.line = 10;
        OpenRequest b; b.path = L"\\\\wsl$\\U\\b.md"; b.column = 2;
        std::string payload = nem::launch::encodeCopyData({a, b});
        check(payload == "{\"args\":{\"line\":10,\"path\":\"C:\\\\a.txt\"},\"command\":\"find-file\"}\n"
                         "{\"args\":{\"column\":2,\"path\":\"\\\\\\\\wsl$\\\\U\\\\b.md\"},\"command\":\"find-file\"}\n",
              L"launch: encodeCopyData is 1 line 1 JSON (canonical keys) per request");
        auto back = nem::launch::decodeCopyData(payload);
        check(back.size() == 2 && back[0] == a && back[1] == b, L"launch: decodeCopyData(encodeCopyData(x)) == x");
        auto bad = nem::launch::decodeCopyData("not json\n{\"command\":\"kill-buffer\",\"args\":{\"path\":\"C:\\\\x\"}}\n" + payload);
        check(bad.size() == 2, L"launch: decodeCopyData drops unreadable lines and non find-file commands");
        check(nem::launch::decodeCopyData("").empty(), L"launch: empty payload -> empty (raise only)");
    }

    // 11. onCopyData の受け側（COPYDATASTRUCT を自分で組む）
    {
        OpenRequest a; a.path = L"C:\\q.txt"; a.line = 1;
        std::string payload = nem::launch::encodeCopyData({a});
        COPYDATASTRUCT cds{};
        cds.dwData = static_cast<ULONG_PTR>(nem::launch::kCopyDataMagic);
        cds.cbData = static_cast<DWORD>(payload.size());
        cds.lpData = const_cast<char*>(payload.data());
        std::vector<OpenRequest> got; int raised = 0;
        auto r = nem::launch::onCopyData(reinterpret_cast<std::intptr_t>(&cds),
                                         [&](const OpenRequest& x) { got.push_back(x); }, [&] { ++raised; });
        check(r == 1 && got.size() == 1 && got[0] == a && raised == 1, L"launch: onCopyData calls raise then open per request");
        cds.dwData = 0;
        check(nem::launch::onCopyData(reinterpret_cast<std::intptr_t>(&cds), nullptr) == 0, L"launch: onCopyData ignores foreign dwData");
    }

    // 12. 単一インスタンスの mutex（同じプロセスで 2 つ目は first でない）
    {
        // 状態の置き場が違う nem は別の起動の口（利用者の nem へ撮影のファイルを渡さない）
        check(nem::launch::instanceSuffix(L"C:\\Users\\u\\.nem", L"c:\\users\\U\\.nem\\").empty(), L"launch: the default state directory keeps the plain names");
        const std::wstring one = nem::launch::instanceSuffix(L"C:\\Temp\\one", L"C:\\Users\\u\\.nem");
        check(one.size() == 17 && one[0] == L'.' && one == nem::launch::instanceSuffix(L"c:/temp/ONE/", L"C:\\Users\\u\\.nem") &&
                  one != nem::launch::instanceSuffix(L"C:\\Temp\\two", L"C:\\Users\\u\\.nem"),
              L"launch: another state directory gets its own stable suffix");
        check(std::wstring(nem::launch::SingleInstance::mutexName()) != L"Local\\nem.win.instance" &&
                  std::wstring(nem::launch::mainWindowClassName()) != L"NemWinMain",
              L"launch: under the test's NEM_HOME the names differ from the user's nem");
        nem::launch::SingleInstance a;
        nem::launch::SingleInstance b;
        // 別の nem が走っていれば a も first でない。その場合は b だけを見る
        check(!b.isFirst(), L"launch: second SingleInstance is not first");
    }

    // 13. FileAssoc: 値の設計（dryRun。レジストリには書かない）
    {
        check(nem::assoc::openCommandFor(L"C:\\bin\\nem.exe") == L"\"C:\\bin\\nem.exe\" \"%1\"", L"assoc: open command is \"<exe>\" \"%1\" (W-25)");
        check(nem::assoc::extensions().size() == 8, L"assoc: 8 extensions of bundled modes (W-24)");
        auto r = nem::assoc::registerIfNeeded(L"C:\\nonexistent\\nem-selftest-dryrun.exe", true);
        check(r.ok() && r.written + r.unchanged > 0, L"assoc: dryRun counts entries without writing");
        check(!nem::assoc::currentExePath().empty(), L"assoc: currentExePath is non-empty");
    }

    // 14. DropTarget: HDROP → パス（CF_HDROP の中身を自分で組む）
    {
        HGLOBAL h = makeHDrop({L"C:\\d\\one.txt", L"C:\\d\\two.md"});
        check(h != nullptr, L"drop: makeHDrop");
        if (h) {
            void* p = GlobalLock(h);
            auto paths = nem::drop::pathsFromHDrop(p);
            GlobalUnlock(h);
            GlobalFree(h);
            check(paths.size() == 2 && paths[0] == L"C:\\d\\one.txt" && paths[1] == L"C:\\d\\two.md", L"drop: pathsFromHDrop returns both paths in order");
        }
    }
}

} // namespace nemtest
