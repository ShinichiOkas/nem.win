// shell-command（M-!）・shell-command-on-region（M-|）。features.md §4。main の src/NemCore/ShellCommand.cpp の載せ替え。
// 子プロセスは ProcessRunner（main から載せ替え。compile・grep もこれを使える）。末尾の & は端末のバッファで裏で走らせる。
#include "ProcessRunner.h"
#include "nem/core/Editor.h"

namespace nem::core {

std::wstring missingToolNote(const std::wstring& commandLine, const std::wstring& directory);  // features/externaltools
std::wstring openTerminal(Editor& ed, const std::wstring& baseName, const std::wstring& command, const std::wstring& commandLine);

namespace {

std::wstring trimmed(const std::wstring& s) {
  const auto b = s.find_first_not_of(L" \t\r\n");
  if (b == std::wstring::npos) return {};
  return s.substr(b, s.find_last_not_of(L" \t\r\n") - b + 1);
}

std::wstring failedText(int status) { return L"(Shell command failed with code " + std::to_wstring(status) + L")"; }

// 出力の行き先（どちらでもない = 表示）。quiet は時間切れ（エコーは「timed out」のまま。複数行の出力はバッファに出す）
void showOutput(Editor& ed, const std::wstring& output, int status, bool quiet) {
  std::wstring text = output;
  if (!text.empty() && text.back() == L'\n') text.pop_back();
  const bool failed = status != 0;
  auto say = [&](const std::wstring& m) {
    if (!quiet) ed.message(m);
  };
  if (text.empty()) {
    say(failed ? failedText(status) + L" and no output" : std::wstring(L"(Shell command succeeded with no output)"));
    return;
  }
  if (text.find(L'\n') == std::wstring::npos && text::graphemeCount(text) < 200) {
    say(failed ? text + L"  " + failedText(status) : text);
    return;
  }
  Buffer& out = ed.showText(L"*Shell Command Output*", text + L"\n", L"special-mode");
  out.directory = ed.working().directory;
  say(failed ? failedText(status) : std::wstring());
}

Value run(Editor& ed, const CallContext& c, bool onRegion) {
  std::wstring command = trimmed(c.string(L"command"));
  if (command.empty()) throw NemError(L"コマンドが空です");
  const bool into = c.boolean(onRegion ? L"replace" : L"insert");
  Buffer& b = ed.working();

  if (!onRegion && command.back() == L'&') {
    command = trimmed(command.substr(0, command.size() - 1));
    if (command.empty()) throw NemError(L"コマンドが空です");
    // & は M-! と同じシェル（cmd.exe /d /s /c。W-11）で走らせる
    return Value::string(openTerminal(ed, L"*Async Shell Command*", command, buildCmdLine(command)));
  }

  std::optional<std::pair<Pos, Pos>> region;
  if (onRegion) {
    region = b.region();
    if (!region) throw NemError(L"The mark is not set now, so there is no region");
  }
  if (into && b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);

  std::int64_t timeout = ed.optionInt(L"shell-command-timeout", 30);
  if (timeout < 1) timeout = 1;
  const std::string input = region ? wideToUtf8(b.substring(region->first, region->second)) : std::string();
  const ProcessResult r = runProcess(command, b.directory, input, static_cast<int>(timeout));
  if (!r.error.empty()) throw NemError(r.error);
  if (r.timedOut) ed.message(L"Shell command timed out（" + std::to_wstring(timeout) + L" 秒で止めました）");

  if (into) {
    const Pos at = region ? region->first : b.point();
    const Pos before = b.size();
    if (region) b.replace(region->first, region->second, r.output);
    else b.insert(at, r.output);
    const Pos removed = region ? region->second - region->first : 0;
    const Pos end = at + (b.size() - before) + removed;
    if (region) {
      // マークは頭、ポイントは末尾、強調を外す
      b.setMark(at);
      b.setPoint(end);
    } else {
      // マークを入れた末尾に置き、ポイントは入れた頭に残る
      b.setPoint(at);
      b.setMark(end);
    }
    b.markActive = false;
    if (r.status != 0) ed.message(failedText(r.status));
  } else {
    showOutput(ed, r.output, r.status, r.timedOut);
  }
  // 道具が無いときは原因を言う（役 N・H-F5）
  if (r.status != 0 && !r.timedOut)
    if (const std::wstring note = missingToolNote(command, b.directory); !note.empty())
      ed.message(ed.currentMessage().empty() ? note : ed.currentMessage() + L"\n" + note);  // 標準の文言は残して、案内は別の行（external-tools §3・S-16）
  return Value::obj({{L"status", Value::integer(r.status)}, {L"output", Value::string(r.output)}, {L"timedOut", Value::boolean(r.timedOut)}});
}

}  // namespace

void registerShellCommands(Editor& ed) {
  Editor* e = &ed;
  auto ask = [e](const wchar_t* prompt, const wchar_t* flag) {
    return [e, prompt, flag](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"command")) {
        proceed(std::move(args));
        return;
      }
      if (prefix) args.set(flag, Value::boolean(true));
      MinibufferRequest r;
      r.prompt = prompt;
      r.history = L"shell-command";
      auto next = proceed;
      r.done = [args, next](const std::wstring& input) mutable {
        args.set(L"command", Value::string(input));
        next(args);
      };
      e->read(std::move(r));
    };
  };
  ed.implement(L"shell-command", [e](const CallContext& c) { return run(*e, c, false); }).collect = ask(L"Shell command: ", L"insert");
  ed.implement(L"shell-command-on-region", [e](const CallContext& c) { return run(*e, c, true); }).collect =
      ask(L"Shell command on region: ", L"replace");
}

}  // namespace nem::core
