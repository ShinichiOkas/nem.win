// nem 自身の grep（NativeGrep.h）。
#include "NativeGrep.h"

#include <windows.h>
#include <icu.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <cwctype>

#include "ProcessRunner.h"

namespace nem::proc {

namespace {

// cmd の "…" ・ '…' を外して語に切る。cmdQuote（" → \"・% → %%）の逆も受ける。| & < > ^ が引用の外に在れば false（シェルの機能は受けない）
bool tokenize(const std::wstring& s, std::vector<std::wstring>& out) {
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && iswspace(s[i])) ++i;
        if (i >= s.size()) break;
        std::wstring tok;
        bool any = false;
        while (i < s.size() && !iswspace(s[i])) {
            const wchar_t c = s[i];
            if (c == L'"') {
                any = true;
                ++i;
                while (i < s.size() && s[i] != L'"') {
                    if (s[i] == L'\\' && i + 1 < s.size() && s[i + 1] == L'"') { tok += L'"'; i += 2; continue; }
                    if (s[i] == L'%' && i + 1 < s.size() && s[i + 1] == L'%') { tok += L'%'; i += 2; continue; }
                    tok += s[i++];
                }
                if (i >= s.size()) return false;  // 閉じていない
                ++i;
            } else if (c == L'\'') {
                any = true;
                ++i;
                while (i < s.size() && s[i] != L'\'') tok += s[i++];
                if (i >= s.size()) return false;
                ++i;
            } else if (c == L'|' || c == L'&' || c == L'<' || c == L'>' || c == L'^' || c == L'%') {
                return false;
            } else {
                any = true;
                tok += c;
                ++i;
            }
        }
        if (any) out.push_back(tok);
    }
    return true;
}

// 文字列の * と ? だけの glob（大文字小文字を区別しない）
bool globMatch(const wchar_t* g, const wchar_t* s) {
    for (; *g; ++g) {
        if (*g == L'*') {
            while (*(g + 1) == L'*') ++g;
            if (!*(g + 1)) return true;
            for (const wchar_t* t = s;; ++t) {
                if (globMatch(g + 1, t)) return true;
                if (!*t) return false;
            }
        }
        if (!*s) return false;
        if (*g != L'?' && towlower(*g) != towlower(*s)) return false;
        ++s;
    }
    return !*s;
}

bool anyGlob(const std::vector<std::wstring>& globs, const std::wstring& name) {
    for (const auto& g : globs)
        if (globMatch(g.c_str(), name.c_str())) return true;
    return false;
}

// grep の基本正規表現（BRE）→ ICU。\( \) \{ \} \| \+ \? は演算子、( ) { } | + ? は文字
std::wstring breToIcu(const std::wstring& p) {
    std::wstring o;
    for (size_t i = 0; i < p.size(); ++i) {
        const wchar_t c = p[i];
        if (c == L'\\' && i + 1 < p.size()) {
            const wchar_t n = p[++i];
            if (wcschr(L"(){}|+?", n)) o += n;
            else if (n == L'<') o += L"\\b(?=\\w)";
            else if (n == L'>') o += L"\\b(?<=\\w)";
            else { o += L'\\'; o += n; }
        } else if (wcschr(L"(){}|+?", c)) {
            o += L'\\';
            o += c;
        } else {
            o += c;
        }
    }
    return o;
}

std::wstring literalToIcu(const std::wstring& p) {
    std::wstring o;
    for (wchar_t c : p) {
        if (wcschr(L"\\.[]{}()*+?^$|", c)) o += L'\\';
        o += c;
    }
    return o;
}

bool readFileBytes(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    GetFileSizeEx(h, &size);
    if (size.QuadPart > (256ll << 20)) { CloseHandle(h); return false; }  // 256 MB を超える物は読まない
    out.resize(static_cast<size_t>(size.QuadPart));
    size_t got = 0;
    while (got < out.size()) {
        DWORD n = 0;
        if (!ReadFile(h, out.data() + got, static_cast<DWORD>(std::min<size_t>(out.size() - got, 1u << 24)), &n, nullptr) || n == 0) break;
        got += n;
    }
    out.resize(got);
    CloseHandle(h);
    return true;
}

struct Searcher {
    const GrepPlan& plan;
    const std::function<void(const std::wstring&)>& sink;
    const std::atomic<bool>& cancel;
    URegularExpression* re = nullptr;
    bool anyMatch = false, anyError = false;

    ~Searcher() { if (re) uregex_close(re); }

    bool open() {
        std::wstring p = plan.fixed ? literalToIcu(plan.pattern) : plan.extended ? plan.pattern : breToIcu(plan.pattern);
        if (plan.word) p = L"\\b(?:" + p + L")\\b";
        UParseError pe{};
        UErrorCode st = U_ZERO_ERROR;
        re = uregex_open(reinterpret_cast<const UChar*>(p.data()), static_cast<int32_t>(p.size()),
                         plan.ignoreCase ? UREGEX_CASE_INSENSITIVE : 0, &pe, &st);
        if (U_FAILURE(st)) { re = nullptr; return false; }
        uregex_setTimeLimit(re, 2000, &st);
        return true;
    }

    bool lineMatches(const std::wstring& line) {
        UErrorCode st = U_ZERO_ERROR;
        uregex_setText(re, reinterpret_cast<const UChar*>(line.data()), static_cast<int32_t>(line.size()), &st);
        if (U_FAILURE(st)) return false;
        const UBool hit = uregex_find(re, 0, &st);
        return U_SUCCESS(st) && hit;
    }

    void searchFile(const std::wstring& full, const std::wstring& shown) {
        std::string bytes;
        if (!readFileBytes(full, bytes)) return;
        const size_t probe = std::min<size_t>(bytes.size(), 8192);
        const bool binary = std::memchr(bytes.data(), 0, probe) != nullptr;
        if (binary && plan.skipBinary) return;
        const std::wstring text = decodeProcessOutput(bytes).first;
        size_t at = 0, lineNo = 0;
        while (at < text.size() && !cancel.load()) {
            size_t nl = text.find(L'\n', at);
            if (nl == std::wstring::npos) nl = text.size();
            const std::wstring line = text.substr(at, nl - at);
            at = nl + 1;
            ++lineNo;
            if (!lineMatches(line)) continue;
            anyMatch = true;
            if (binary) { sink(L"Binary file " + shown + L" matches"); return; }
            std::wstring out;
            if (plan.withName) out = shown + L":";
            if (plan.lineNumber) out += std::to_wstring(lineNo) + L":";
            sink(out + line);
        }
    }

    void walk(const std::wstring& full, const std::wstring& shown) {
        std::vector<std::pair<std::wstring, bool>> entries;  // 名前・ディレクトリか
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW((full + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) { anyError = true; return; }
        do {
            const std::wstring name = fd.cFileName;
            if (name == L"." || name == L"..") continue;
            const bool dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (dir && (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;  // 輪を作る恐れのある継ぎ目は辿らない
            entries.emplace_back(name, dir);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return _wcsicmp(a.first.c_str(), b.first.c_str()) < 0; });
        for (const auto& [name, dir] : entries) {
            if (cancel.load()) return;
            const std::wstring child = shown.empty() ? name : shown + L"/" + name;  // 探す場所が . のときは ./ を付けない（出力の形は道具が決める。features.md §3）
            if (dir) {
                if (anyGlob(plan.excludeDirs, name)) continue;
                walk(full + L"\\" + name, child);
            } else {
                if (!plan.includes.empty() && !anyGlob(plan.includes, name)) continue;
                if (anyGlob(plan.excludes, name)) continue;
                searchFile(full + L"\\" + name, child);
            }
        }
    }
};

std::wstring joinPath(const std::wstring& dir, const std::wstring& rel) {
    if (rel.size() >= 2 && (rel[1] == L':' || (rel[0] == L'\\' && rel[1] == L'\\'))) return rel;
    std::wstring r = rel;
    std::replace(r.begin(), r.end(), L'/', L'\\');
    if (r == L".") return dir;
    return dir + (dir.empty() || dir.back() == L'\\' ? L"" : L"\\") + r;
}

}  // namespace

bool grepOnPath() {
    wchar_t buf[MAX_PATH * 2];
    return SearchPathW(nullptr, L"grep.exe", nullptr, MAX_PATH * 2, buf, nullptr) != 0;
}

bool parseGrepCommand(const std::wstring& command, GrepPlan& plan) {
    std::vector<std::wstring> t;
    if (!tokenize(command, t) || t.empty()) return false;
    if (!(_wcsicmp(t[0].c_str(), L"grep") == 0 || _wcsicmp(t[0].c_str(), L"grep.exe") == 0)) return false;
    plan = GrepPlan{};
    bool havePattern = false, optionsDone = false;
    std::vector<std::wstring> positional;
    for (size_t i = 1; i < t.size(); ++i) {
        const std::wstring& a = t[i];
        if (!optionsDone && a == L"--") { optionsDone = true; continue; }
        if (!optionsDone && a.rfind(L"--", 0) == 0) {
            const size_t eq = a.find(L'=');
            const std::wstring key = a.substr(0, eq), val = eq == std::wstring::npos ? L"" : a.substr(eq + 1);
            if (key == L"--exclude-dir") plan.excludeDirs.push_back(val);
            else if (key == L"--include") plan.includes.push_back(val);
            else if (key == L"--exclude") plan.excludes.push_back(val);
            else if (key == L"--color" || key == L"--colour") continue;
            else if (key == L"--regexp") { plan.pattern = val; havePattern = true; }
            else if (key == L"--recursive") plan.recursive = true;
            else if (key == L"--line-number") plan.lineNumber = true;
            else if (key == L"--with-filename") plan.withName = true;
            else if (key == L"--no-filename") plan.withName = false;
            else if (key == L"--ignore-case") plan.ignoreCase = true;
            else return false;
            continue;
        }
        if (!optionsDone && a.size() >= 2 && a[0] == L'-') {
            for (size_t k = 1; k < a.size(); ++k) {
                switch (a[k]) {
                    case L'r': case L'R': plan.recursive = true; break;
                    case L'n': plan.lineNumber = true; break;
                    case L'H': plan.withName = true; break;
                    case L'h': plan.withName = false; break;
                    case L'I': plan.skipBinary = true; break;
                    case L'i': plan.ignoreCase = true; break;
                    case L'E': plan.extended = true; break;
                    case L'F': plan.fixed = true; break;
                    case L'w': plan.word = true; break;
                    case L'e': {
                        std::wstring v = a.substr(k + 1);
                        if (v.empty()) { if (i + 1 >= t.size()) return false; v = t[++i]; }
                        plan.pattern = v;
                        havePattern = true;
                        k = a.size();
                        break;
                    }
                    default: return false;
                }
            }
            continue;
        }
        positional.push_back(a);
    }
    size_t from = 0;
    if (!havePattern) {
        if (positional.empty()) return false;
        plan.pattern = positional[0];
        from = 1;
    }
    plan.paths.assign(positional.begin() + static_cast<std::ptrdiff_t>(from), positional.end());
    if (plan.paths.empty()) {
        if (!plan.recursive) return false;  // 標準入力は読まない
        plan.paths.push_back(L".");
    }
    return true;
}

int runGrep(const GrepPlan& plan, const std::wstring& directory, const std::function<void(const std::wstring&)>& sink,
            const std::atomic<bool>& cancel) {
    Searcher s{plan, sink, cancel};
    if (!s.open()) { sink(L"grep: 正規表現が読めません: " + plan.pattern); return 2; }
    for (const auto& p : plan.paths) {
        if (cancel.load()) break;
        const std::wstring full = joinPath(directory, p);
        const DWORD attr = GetFileAttributesW(full.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) { sink(L"grep: " + p + L": No such file or directory"); s.anyError = true; continue; }
        if (attr & FILE_ATTRIBUTE_DIRECTORY) {
            if (!plan.recursive) { sink(L"grep: " + p + L": Is a directory"); s.anyError = true; continue; }
            std::wstring shown = p;
            std::replace(shown.begin(), shown.end(), L'\\', L'/');
            while (shown.size() > 1 && shown.back() == L'/') shown.pop_back();
            if (shown == L".") shown.clear();
            s.walk(full, shown);
        } else {
            std::wstring shown = p;
            std::replace(shown.begin(), shown.end(), L'\\', L'/');
            s.searchFile(full, shown);
        }
    }
    return s.anyError ? 2 : (s.anyMatch ? 0 : 1);
}

}  // namespace nem::proc
