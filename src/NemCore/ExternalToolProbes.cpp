// NemCore: 中核が知る依存の行の宣言と調べ方（W-28）。
//   行はここで全部宣言する（並びが画面の順）。AI の 3 行は NemAssist、WebView2 の行は NemScript が調べ方を差す。
//   値はコマンド自身が使う解決の関数から取る（画面と実際をずらさない）。調べるためにファイルを書かない・外へ送らない。
#include "NemCore/ConPtyProcess.h"
#include "NemCore/Editor.h"
#include "NemCore/ExternalPrograms.h"
#include "NemCore/RemoteServer.h"

#include <windows.h>

#include <cwctype>

namespace nem {

namespace {

std::wstring lowerCase(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

bool fileExistsAt(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring systemProgram(const wchar_t* name) {
    wchar_t dir[MAX_PATH] = {};
    GetSystemDirectoryW(dir, MAX_PATH);
    return std::wstring(dir) + L"\\" + name;
}

std::wstring exeDirectory() {
    wchar_t buf[MAX_PATH * 4] = {};
    const DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    std::wstring dir(buf, n);
    return dir.substr(0, dir.find_last_of(L'\\'));
}

// 設定の行: `設定 <名前>: <値>（利用者の値・既定）<note>`。RET で customize-option が開く。
void optionLine(Editor& ed, ToolReport& r, const std::wstring& name, const std::wstring& note) {
    const bool user = ed.options.globalValue(name).has_value();
    r.addOption(name, customizeValueText(ed.options.value(name, nullptr)) + (user ? L"（利用者の値）" : L"（既定）") + note);
}

// 見つかれば programLine、無ければ「見つかりません（PATH）」の行を足す。戻り値は「見つかったが起こせない」。
bool foundLine(ToolReport& r, const std::wstring& label, const std::optional<std::wstring>& path) {
    if (!path) {
        r.add(label, L"見つかりません（PATH）");
        return false;
    }
    r.lines.push_back(programLine(label, *path));
    return r.lines.back().unusable;
}

// 使うプログラムが起こせないときの状態と直し方。
void brokenFix(ToolReport& r, ToolState state, const std::wstring& name) {
    r.state = state;
    r.fixes.push_back(name + L" は壊れているか、この PC で動かない形式。x64 版を入れ直すか、PATH から外す（入れた後は nem を起こし直す）");
}

// 参考に出すだけの行: 版を取れなくても、行の持ち主の状態は変えない。
ToolLine informational(ToolLine line) {
    if (line.deferred) {
        line.deferred = [inner = std::move(line.deferred)]() {
            ToolLater later = inner();
            later.state.reset();
            later.fixes.clear();
            return later;
        };
    }
    return line;
}

std::wstring installSource(const std::wstring& tool) {
    static const std::pair<const wchar_t*, const wchar_t*> sources[] = {
        {L"git", L"https://git-scm.com/download/win"}, {L"rg", L"https://github.com/BurntSushi/ripgrep/releases"},
        {L"cmake", L"https://cmake.org/download/"}, {L"cargo", L"https://rustup.rs/"}, {L"go", L"https://go.dev/dl/"},
        {L"npm", L"https://nodejs.org/"}, {L"pnpm", L"https://pnpm.io/installation"},
        {L"yarn", L"https://yarnpkg.com/getting-started/install"}, {L"swift", L"https://www.swift.org/install/windows/"}};
    for (const auto& s : sources)
        if (tool == s.first) return s.second;
    return L"";
}

const wchar_t* const kPathNote = L"PATH は nem を起こしたときの環境。入れた後は nem を起こし直す";

ToolReport probeGrep(Editor& ed, const ToolContext& cx) {
    ToolReport r;
    const GrepChoice choice = ed.grep->chooseGrepCommand(cx.directory);
    const wchar_t* const automatic = L"。場所に合わせて git grep -n か git grep --no-index -n を選ぶ（git が無ければ findstr /s /n）";
    std::wstring chosen, note;
    switch (choice.source) {
    case GrepCommandSource::UserValue: note = L"。そのまま使う"; chosen = L"利用者の値"; break;
    case GrepCommandSource::ReplacedDefault: note = L"。同梱の grep.js などが替えた値をそのまま使う"; chosen = L"置き換えた既定値"; break;
    case GrepCommandSource::AutoGit: note = automatic; chosen = L"git の管理下"; break;
    case GrepCommandSource::AutoOutsideGit: note = automatic; chosen = L"git の管理外なので --no-index"; break;
    case GrepCommandSource::AutoNoGit: note = automatic; chosen = L"git が無いので findstr"; break;
    }
    optionLine(ed, r, L"grep-command", note);
    r.add(L"この場所で使うコマンド", choice.command + L"（" + chosen + L"）");

    const std::wstring word = firstCommandWord(choice.command);
    std::wstring tool = lowerCase(word);
    if (tool.size() > 4 && tool.compare(tool.size() - 4, 4, L".exe") == 0) tool.resize(tool.size() - 4);
    const bool usesGit = tool == L"git";
    const bool usesFindstr = tool == L"findstr";
    bool broken = false, brokenGit = false;
    if (const auto git = findProgram(L"git")) {
        r.lines.push_back(usesGit ? programLine(L"git", *git) : informational(programLine(L"git", *git)));
        brokenGit = r.lines.back().unusable;
        broken = usesGit && brokenGit;
    } else {
        r.add(L"git", L"見つかりません（PATH）");
    }
    if (foundLine(r, L"findstr", findProgram(L"findstr")) && usesFindstr) broken = true;
    if (!usesGit && !usesFindstr && foundLine(r, L"grep-command のプログラム", findProgram(word, cx.directory))) broken = true;
    optionLine(ed, r, L"shell-command-timeout", L"。pattern を渡す grep（AI・MCP）が終わりを待つ秒数");

    r.state = ToolState::Ok;
    if (broken) {
        brokenFix(r, ToolState::Missing, word);
    } else if (const auto missing = missingProgram(choice.command, cx.directory)) {
        r.state = ToolState::Missing;
        r.fixes.push_back(missingProgramText(*missing) + L"。grep-command の行で RET を押して値を変える（その画面の r で既定に戻る）");
        const std::wstring source = installSource(tool);
        if (!source.empty()) r.fixes.push_back(*missing + L" の入手先: " + source + L"（" + kPathNote + L"）");
    } else if (usesGit && choice.command.find(L"grep") != std::wstring::npos && choice.command.find(L"--no-index") == std::wstring::npos &&
               !insideGitWorkTree(cx.directory)) {
        r.state = ToolState::Partial;
        r.fixes.push_back(L"この場所は git の管理外なので git grep は失敗する。grep-command の行で RET を押し、r で既定に戻すと場所に合わせて git grep --no-index になる");
    } else if (usesFindstr) {
        r.state = ToolState::Partial;
        r.fixes.push_back(L"findstr は UTF-8 の日本語を見つけられず（0 件になる）、空白を含む語は語ごとの OR になる。git（git の管理外でも git grep --no-index を使う）か ripgrep を入れる");
    }
    if (choice.source == GrepCommandSource::AutoNoGit && brokenGit)
        r.fixes.push_back(L"PATH の git は壊れているか、この PC で動かない形式なので使わない。git grep を使うには入れ直す（入れた後は nem を起こし直す）");
    else if (choice.source == GrepCommandSource::AutoNoGit)
        r.fixes.push_back(std::wstring(L"git grep を使うには git を入れる: ") + installSource(L"git") + L"（" + kPathNote + L"）");
    return r;
}

ToolReport probeShell(Editor& ed, const ToolContext&) {
    ToolReport r;
    const std::wstring cmd = systemProgram(L"cmd.exe");
    const bool found = fileExistsAt(cmd);
    if (found) r.lines.push_back(programLine(L"cmd.exe", cmd));
    else r.add(L"cmd.exe", L"見つかりません: " + cmd);
    r.add(L"起こし方", L"cmd.exe /d /s /c（変える設定項目はありません。出力は UTF-8、読めなければ CP932）");
    optionLine(ed, r, L"shell-command-timeout", L"。M-!・M-| が終わりを待つ秒数");
    const bool broken = found && !runnableProgram(cmd);
    r.state = found && !broken ? ToolState::Ok : ToolState::Missing;
    if (!found || broken) r.fixes.push_back(L"cmd.exe は Windows の一部。システムのファイルを修復する（sfc /scannow）");
    return r;
}

ToolReport probeTerminal(const ToolContext&) {
    ToolReport r;
    r.add(L"ConPTY", L"Windows に組み込み（CreatePseudoConsole）");
    const std::wstring shell = defaultShellPath();
    const bool found = fileExistsAt(shell) || findProgram(shell).has_value();
    if (found) r.lines.push_back(programLine(L"シェル", shell));
    else r.add(L"シェル", L"見つかりません: " + shell);
    r.add(L"シェルの選び方", L"pwsh.exe → powershell.exe → %ComSpec% の順（変える設定項目はありません）");
    if (!findProgram(L"pwsh.exe"))
        r.add(L"pwsh（PowerShell 7）", L"見つかりません（入れると既定のシェルになる: https://aka.ms/powershell-release?tag=stable）");
    r.state = found ? ToolState::Ok : ToolState::Missing;
    if (!found) r.fixes.push_back(L"PowerShell か cmd.exe を PATH か %ComSpec% に置く");
    for (const ToolLine& line : r.lines)
        if (line.unusable) { brokenFix(r, ToolState::Missing, shell); break; }
    return r;
}

ToolReport probeCompile(Editor& ed, const ToolContext& cx) {
    ToolReport r;
    const auto project = ed.compile->findProject(cx.directory);
    const auto defaults = ed.compile->defaultCompileCommand(cx.directory);
    const std::wstring& command = defaults.first;
    const std::wstring& directory = defaults.second;
    std::wstring why = project ? L"プロジェクトの種類 " + project->type : std::wstring(L"目印のファイルが無いので make");
    if (ed.compile->rememberedCommand(directory)) why = L"この場所で前に使って覚えたコマンド（compile-commands.json）";
    r.add(L"この場所の既定のコマンド", command + L"（" + why + L"）");
    r.add(L"走らせる場所", directory);
    const std::wstring cmd = systemProgram(L"cmd.exe");
    const bool shell = fileExistsAt(cmd);
    r.add(L"シェル", shell ? cmd : L"見つかりません: " + cmd);

    r.state = shell ? ToolState::Ok : ToolState::Missing;
    const std::wstring word = firstCommandWord(command);
    if (const auto missing = missingProgram(command, directory)) {
        r.add(L"既定の先頭の道具", missingProgramText(*missing));
        if (shell) r.state = ToolState::Partial; // M-x compile の問いで別のコマンドは打てる
        if (lowerCase(*missing) == L"make")
            r.fixes.push_back(L"make は Windows に入っていない。M-x compile の問いで使うコマンドを打つ（次からこの場所の既定になる）か、make を入れる");
        else
            r.fixes.push_back(*missing + L" を入れて PATH に置くか、M-x compile の問いで別のコマンドを打つ");
        const std::wstring source = installSource(lowerCase(*missing));
        r.fixes.push_back(source.empty() ? std::wstring(kPathNote) : *missing + L" の入手先: " + source + L"（" + kPathNote + L"）");
    } else if (const auto path = findProgram(word, directory)) {
        r.lines.push_back(programLine(L"既定の先頭の道具", *path));
        if (r.lines.back().unusable) brokenFix(r, shell ? ToolState::Partial : ToolState::Missing, word);
    } else {
        r.add(L"既定の先頭の道具", word + L"（cmd の内部コマンドか、実行の時に決まる語）");
    }

    std::wstring types;
    for (const ProjectType& t : ed.compile->projectTypes()) types += (types.empty() ? L"" : L"・") + t.name;
    r.add(L"登録されたプロジェクトの種類", types.empty() ? L"無し（同梱の project-types.js は JavaScript が動くと入る）" : types);
    for (const wchar_t* tool : {L"cmake", L"make", L"cargo", L"go", L"npm", L"pnpm", L"yarn", L"swift"}) {
        const std::wstring label = std::wstring(L"道具 ") + tool;
        if (const auto path = findProgram(tool)) {
            r.lines.push_back(informational(programLine(label, *path)));
            continue;
        }
        const std::wstring source = installSource(tool);
        r.add(label, L"見つかりません（PATH。" + (source.empty() ? std::wstring(L"Windows には同梱されない") : L"入手先: " + source) + L"）");
    }
    return r;
}

ToolReport probeRemote(Editor& ed, const ToolContext&) {
    ToolReport r;
    const std::wstring dir = exeDirectory();
    bool mcp = false, agent = false;
    for (const wchar_t* name : {L"nem-mcp.exe", L"nem-agent.exe"}) {
        std::optional<std::wstring> path;
        if (fileExistsAt(dir + L"\\" + name)) path = dir + L"\\" + name;
        else path = findProgram(name);
        r.add(name, path ? *path : std::wstring(L"見つかりません（nem.exe と同じ場所と PATH）"));
        (std::wstring(name) == L"nem-mcp.exe" ? mcp : agent) = path.has_value();
    }
    const bool open = ed.remote() && ed.remote()->running();
    std::wstring socket;
    try { socket = open ? ed.remote()->path() : RemoteServer::resolveSocketPath(); }
    catch (const NemError& e) { socket = e.message; }
    r.add(L"この nem の口（nem-mcp がつなぐ先）", (open ? L"開いています: " : L"開いていません: ") + socket);
    optionLine(ed, r, L"remote-enabled", L"。nil なら起動時に口を開かない（変えたら nem を起こし直す）");
    optionLine(ed, r, L"remote-allow-write", L"。nil なら外からは読むだけ");

    r.state = mcp && agent && open ? ToolState::Ok : (!mcp && !agent && !open ? ToolState::Missing : ToolState::Partial);
    if (!mcp || !agent) r.fixes.push_back(L"nem.win のフォルダで install.bat か build.ps1 を走らせると、nem.exe と同じ場所に置かれる");
    if (!open) {
        const Value enabled = ed.options.value(L"remote-enabled", nullptr);
        if (!(enabled.isBool() && enabled.b)) r.fixes.push_back(L"remote-enabled の行で RET を押して t にし、保存して nem を起こし直す");
        else r.fixes.push_back(L"口は起動のときに開く。ほかの nem が同じ口で受けていないかを確かめて起こし直す（nem-agent は口が無くても使える）");
    }
    return r;
}

} // namespace

void registerExternalToolProbes(Editor& ed) {
    ExternalTools& t = *ed.externalTools;
    Editor* E = &ed;
    t.declare(L"grep", L"grep（git grep／findstr）", L"grep、*grep* の g、AI と MCP の grep");
    t.declare(L"shell", L"シェルのコマンド（cmd.exe）", L"shell-command（M-!）、shell-command-on-region（M-|）");
    t.declare(L"terminal", L"端末（ConPTY とシェル）", L"terminal、shell、shell-command の末尾 &、terminal-*");
    t.declare(L"compile", L"ビルド（compile の既定コマンドと道具）", L"compile、recompile、next-error");
    t.declare(L"webview2", L"WebView2 ランタイム（JavaScript）", L"init.js と同梱の JS（色付け・字下げ・AI の組）、eval-expression、load-file、preview-buffer");
    t.declare(L"llm", L"AI の提供元（選択中）", L"llm、ai、llm-select-provider、llm-set-model、llm-list-models");
    t.declare(L"ollama", L"ollama（ローカルの LLM）", L"提供元を ollama にした llm、ai");
    t.declare(L"llm-keys", L"クラウドの AI の API キー", L"llm-set-api-key、提供元を anthropic・openai・gemini・grok にした llm、ai");
    t.declare(L"remote", L"外からの口（nem-mcp・nem-agent）", L"nem-mcp（Claude Code などの MCP）、nem-agent");
    t.setProbe(L"grep", [E](const ToolContext& cx) { return probeGrep(*E, cx); });
    t.setProbe(L"shell", [E](const ToolContext& cx) { return probeShell(*E, cx); });
    t.setProbe(L"terminal", [](const ToolContext& cx) { return probeTerminal(cx); });
    t.setProbe(L"compile", [E](const ToolContext& cx) { return probeCompile(*E, cx); });
    t.setProbe(L"remote", [E](const ToolContext& cx) { return probeRemote(*E, cx); });
}

} // namespace nem
