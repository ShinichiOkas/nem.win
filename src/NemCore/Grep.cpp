// NemCore: M-x grep。features.md §3。Win32 の窓・描画には依存しない（kernel32 だけ）。
#include "NemCore/Grep.h"

#include "NemCore/ProcessRunner.h"

#include <windows.h>

#include <optional>

namespace nem {

namespace {

std::wstring trimWs(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r' || s[b] == L'\n')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r' || s[e - 1] == L'\n')) --e;
    return s.substr(b, e - b);
}

bool endsWith(const std::wstring& s, const std::wstring& suf) {
    return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

std::vector<std::wstring> splitLines(const std::wstring& text) {
    std::vector<std::wstring> out;
    size_t start = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\n') { out.push_back(text.substr(start, i - start)); start = i + 1; }
    }
    if (start < text.size()) out.push_back(text.substr(start));
    return out;
}

} // namespace

bool gitAvailable() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = SearchPathW(nullptr, L"git", L".exe", MAX_PATH * 2, buf, nullptr);
    return n > 0 && n < MAX_PATH * 2;
}

std::wstring defaultGrepCommand() {
    // W-5: git grep -n があればそれ、無ければ findstr /s /n。一度決めたら覚える。
    static const std::wstring cached = gitAvailable() ? L"git grep -n" : L"findstr /s /n";
    return cached;
}

std::wstring buildGrepCommandLine(const std::wstring& grepCommand, const std::wstring& pattern) {
    // W-11: 引用は cmd の "…"（" → \"、% → %%）。findstr は末尾の `.` を「カレントのファイル」とは読まないので `*` にする。
    const bool findstr = grepCommand.find(L"findstr") != std::wstring::npos;
    return grepCommand + L" " + cmdQuote(pattern) + (findstr ? L" *" : L" .");
}

std::wstring completeInteractiveGrepInput(const std::wstring& inputIn) {
    std::wstring input = trimWs(inputIn);
    if (input.empty()) return input;
    const bool findstr = input.find(L"findstr") != std::wstring::npos;
    const wchar_t* all = findstr ? L" *" : L" .";
    if (!endsWith(input, all) && input.find(L" -- ") == std::wstring::npos) input += all;
    return input;
}

GrepEngine::GrepEngine(EditorHost& host, CompileEngine& compile) : host_(host), compile_(compile) {}

std::wstring GrepEngine::grepCommand() const {
    if (host_.getOption) {
        auto v = host_.getOption(L"grep-command");
        if (v && v->isString() && !v->s.empty()) return v->s;
    }
    return defaultGrepCommand();
}

std::wstring GrepEngine::formatResult(const std::vector<std::wstring>& resultLines, long long limit,
                                      bool timedOut, int timeoutSeconds) {
    const long long n = static_cast<long long>(resultLines.size());
    std::wstring out;
    if (n == 0) {
        out = L"（見つかりません）";
    } else {
        if (limit < 1) limit = 1;
        const long long shown = n < limit ? n : limit;
        for (long long i = 0; i < shown; ++i) {
            if (i > 0) out += L"\n";
            out += resultLines[static_cast<size_t>(i)];
        }
        if (n > shown) out += L"\n…ほか " + std::to_wstring(n - shown) + L" 件";
        out += L"\n（" + std::to_wstring(n) + L" 件）";
    }
    if (timedOut) {
        out += L"\n（時間切れ: " + std::to_wstring(timeoutSeconds) + L" 秒で止めました。途中までの結果。shell-command-timeout で延ばせます）";
    }
    return out;
}

Value GrepEngine::grep(const std::optional<std::wstring>& pattern,
                       const std::optional<std::wstring>& directoryIn,
                       const std::optional<std::wstring>& commandIn,
                       long long limit) {
    const bool hasPattern = pattern && !pattern->empty();
    const bool hasCommand = commandIn && !trimWs(*commandIn).empty();
    if (!hasPattern && !hasCommand) throw NemError(L"pattern か command が要ります");

    std::wstring directory = (directoryIn && !directoryIn->empty()) ? *directoryIn
                           : (host_.currentDirectory ? host_.currentDirectory() : L".");

    if (!hasPattern) {
        // command だけ: compile と同じ仕組みで裏で走らせ、*grep* に流す。
        std::wstring command = trimWs(*commandIn);
        compile_.startInBuffer(L"*grep*", command, directory, true);
        return Value::null();
    }

    // pattern を渡す（AI・MCP 向け）: 終わるまで待つ。
    const std::wstring command = buildGrepCommandLine(grepCommand(), *pattern);
    const int timeout = shellCommandTimeoutSeconds(host_);
    ProcessResult r = runProcess(command, directory, std::string(), timeout);
    if (!r.error.empty()) throw NemError(r.error);

    // 結果の行 = 出力のうち、エラーの行の解析に合い、ファイルが directory から見て実在するもの。
    std::vector<std::wstring> outLines = splitLines(stripAnsiColors(r.output));
    std::vector<std::wstring> results;
    for (const auto& l : outLines) {
        auto loc = parseErrorLine(l);
        if (loc && resolveErrorFile(directory, loc->file)) results.push_back(l);
    }

    if (!r.timedOut && r.status >= 2) {
        std::wstring head = r.output.substr(0, 300);
        throw NemError(L"grep が失敗しました（終了コード " + std::to_wstring(r.status) + L"）: " + head);
    }

    // 同じ結果を *grep* にも出す（見出しの 2 行目は無く、終わりの行は時刻なし）。
    const long long n = static_cast<long long>(results.size());
    std::vector<std::wstring> lines;
    lines.push_back(L"-*- grep; directory: " + CompileEngine::abbreviateHome(directory) + L" -*-");
    lines.push_back(L"");
    lines.push_back(command);
    for (const auto& l : results) lines.push_back(l);
    lines.push_back(L"");
    if (r.timedOut) lines.push_back(L"Grep interrupted (timed out after " + std::to_wstring(timeout) + L" s)");
    else if (r.status >= 2) lines.push_back(L"Grep exited abnormally with code " + std::to_wstring(r.status));
    else if (n == 0) lines.push_back(L"Grep finished with no matches found");
    else lines.push_back(L"Grep finished with " + std::to_wstring(n) + (n == 1 ? L" match found" : L" matches found"));
    compile_.setStaticResult(L"*grep*", command, directory, lines, true);

    if (host_.echo) {
        if (r.timedOut) host_.echo(L"Grep timed out（" + std::to_wstring(timeout) + L" 秒で止めました）");
        else host_.echo(n > 0 ? L"Grep: " + std::to_wstring(n) + L" 件（C-x ` で次へ）" : L"Grep: 見つかりません");
    }
    return Value::string(formatResult(results, limit, r.timedOut, timeout));
}

void GrepEngine::registerCommands(CommandRegistry& reg) {
    // 登録簿は引数なしの最小の形。引数つきの呼び出しは grep() を直接使う。引数なしでは対話の問いの文言を示す。
    reg.define(L"grep", L"grep を走らせて結果を *grep* に出す（pattern を渡すと待って結果を返す）", [this]() {
        return L"Run grep (like this): " + grepCommand() + L" ";
    });
}

} // namespace nem
