// NemCore: shell-command（M-!）・shell-command-on-region（M-|）。features.md §4。
#include "NemCore/ShellCommand.h"

#include "NemCore/ExternalPrograms.h"
#include "NemCore/ProcessRunner.h"

namespace nem {

namespace {

std::wstring trim(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r' || s[b] == L'\n')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r' || s[e - 1] == L'\n')) --e;
    return s.substr(b, e - b);
}

std::wstring dirOf(EditorHost& host) {
    return host.currentDirectory ? host.currentDirectory() : std::wstring();
}

void echo(EditorHost& host, const std::wstring& s) {
    if (host.echo) host.echo(s);
}

Value resultValue(const ProcessResult& r) {
    Value v = Value::obj();
    v.set(L"status", Value::integer(r.status));
    v.set(L"output", Value::string(r.output));
    v.set(L"timedOut", Value::boolean(r.timedOut));
    return v;
}

std::wstring failedText(int status) {
    return L"(Shell command failed with code " + std::to_wstring(status) + L")";
}

// 失敗の原因（分かるときだけ）: 先頭のコマンドがどこにも無い。
std::wstring failureCause(EditorHost& host, const std::wstring& command, int status) {
    if (status == 0) return L"";
    const auto missing = missingProgram(command, dirOf(host));
    return missing ? missingProgramText(*missing) : std::wstring();
}

std::wstring withCause(const std::wstring& text, const std::wstring& cause) {
    return cause.empty() ? text : text + L" " + cause;
}

} // namespace

int shellCommandTimeoutSeconds(EditorHost& host) {
    int t = 30;
    if (host.getOption) {
        auto v = host.getOption(L"shell-command-timeout");
        if (v && v->isInt()) t = static_cast<int>(v->i);
    }
    return t < 1 ? 1 : t;
}

void showShellOutput(EditorHost& host, const std::wstring& output, int status, const std::wstring& cause) {
    std::wstring text = output;
    if (!text.empty() && text.back() == L'\n') text.pop_back(); // 末尾の改行を 1 つ除く
    const bool failed = status != 0;
    if (text.empty()) {
        echo(host, failed ? withCause(failedText(status) + L" and no output", cause) : L"(Shell command succeeded with no output)");
        return;
    }
    const bool oneLine = text.find(L'\n') == std::wstring::npos;
    if (oneLine && text.size() < 200) {
        echo(host, failed ? text + L"  " + withCause(failedText(status), cause) : text);
        return;
    }
    if (host.showSpecialBuffer) host.showSpecialBuffer(L"*Shell Command Output*", output, L"special-mode");
    if (failed) echo(host, withCause(failedText(status), cause));
}

Value shellCommand(EditorHost& host, const std::wstring& commandIn, bool insert) {
    std::wstring command = trim(commandIn);
    if (command.empty()) throw NemError(L"コマンドが空です");

    // 末尾が & なら端末のバッファで裏で走らせる
    if (command.back() == L'&') {
        std::wstring cmd = trim(command.substr(0, command.size() - 1));
        if (cmd.empty()) throw NemError(L"コマンドが空です");
        if (host.startTerminal) {
            auto name = host.startTerminal(L"*Async Shell Command*", cmd);
            if (name) return Value::string(*name);
        }
        throw NemError(L"未実装: shell-command &（端末が未接続）");
    }

    const int timeout = shellCommandTimeoutSeconds(host);
    ProcessResult r = runProcess(command, dirOf(host), std::string(), timeout);
    if (!r.error.empty()) throw NemError(r.error);
    if (r.timedOut) echo(host, L"Shell command timed out（" + std::to_wstring(timeout) + L" 秒で止めました）");

    if (insert) {
        if (host.insertAtPointMarkEnd) host.insertAtPointMarkEnd(r.output);
        if (r.status != 0) echo(host, withCause(failedText(r.status), failureCause(host, command, r.status)));
    } else if (!r.timedOut) {
        showShellOutput(host, r.output, r.status, failureCause(host, command, r.status));
    }
    return resultValue(r);
}

Value shellCommandOnRegion(EditorHost& host, const std::wstring& commandIn, bool replace) {
    std::wstring command = trim(commandIn);
    if (command.empty()) throw NemError(L"コマンドが空です");
    std::optional<std::wstring> region = host.regionText ? host.regionText() : std::nullopt;
    if (!region) throw NemError(L"The mark is not set now, so there is no region");
    if (replace && host.currentBufferReadOnly && host.currentBufferReadOnly()) {
        std::wstring name = host.currentBufferName ? host.currentBufferName() : L"";
        throw NemError(L"Buffer is read-only: " + name);
    }

    const int timeout = shellCommandTimeoutSeconds(host);
    ProcessResult r = runProcess(command, dirOf(host), wideToUtf8(*region), timeout);
    if (!r.error.empty()) throw NemError(r.error);
    if (r.timedOut) echo(host, L"Shell command timed out（" + std::to_wstring(timeout) + L" 秒で止めました）");

    if (replace) {
        if (host.replaceRegion) host.replaceRegion(r.output);
        if (r.status != 0) echo(host, withCause(failedText(r.status), failureCause(host, command, r.status)));
    } else if (!r.timedOut) {
        showShellOutput(host, r.output, r.status, failureCause(host, command, r.status));
    }
    return resultValue(r);
}

void registerShellCommands(CommandRegistry& reg, EditorHost& host) {
    // 登録簿は引数を受けない最小の形なので、構造化の呼び出しは shellCommand()/shellCommandOnRegion() を直接使う。
    // ここでは実装済みとして名前を載せ、引数なしの呼び出しは対話の問いを示す（ミニバッファが無いため文言だけ）。
    reg.define(L"shell-command", L"シェルのコマンドを走らせる（C-u で挿入、末尾 & で裏で）", [&host]() {
        (void)host;
        return std::wstring(L"Shell command: ");
    });
    reg.define(L"shell-command-on-region", L"領域をシェルのコマンドの標準入力に渡す（C-u で領域を出力で置き換える）", [&host]() {
        (void)host;
        return std::wstring(L"Shell command on region: ");
    });
}

} // namespace nem
