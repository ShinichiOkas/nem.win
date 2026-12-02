// M-x grep（features.md §3）。main の src/NemCore/Grep.cpp の文言と手順を中核の口に載せ替えた物。
// 道具は設定項目 grep-command、出力の読み方は grep-result-regexp（同梱の grep.js が宣言する）。この 2 つは 1 組。
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <vector>

#include "../compile/Compile.h"

namespace nem::core {
namespace {

using compilation::Shared;

bool gitAvailable() {
  wchar_t path[MAX_PATH * 2];
  return SearchPathW(nullptr, L"git.exe", nullptr, MAX_PATH * 2, path, nullptr) != 0;
}

bool insideGitWorkTree(std::wstring dir) {
  while (!dir.empty()) {
    const std::wstring probe = dir + (dir.back() == L'\\' ? L".git" : L"\\.git");
    if (GetFileAttributesW(probe.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const size_t pos = dir.find_last_of(L"\\/");
    if (pos == std::wstring::npos || dir.size() <= 3) break;
    dir = pos <= 2 ? dir.substr(0, 3) : dir.substr(0, pos);
  }
  return false;
}

}  // namespace

// coreDefault はコアが宣言した既定。宣言の値のままなら走らせる場所で道具を選ぶ（W-5）。
// 利用者の値と、同梱の grep.js が置き換えた既定（rg）はそのまま使う。
std::wstring grepCommandFor(Editor& ed, const std::wstring& coreDefault, const std::wstring& directory) {
  const std::wstring value = ed.optionString(L"grep-command");
  const bool untouched = !ed.options().globalValue(L"grep-command") && value == coreDefault;
  if (!value.empty() && !untouched) return value;
  if (!gitAvailable()) return L"findstr /s /n";
  // 管理下は --untracked: 作ったばかりのファイルも探す（nem.mac の grep -r は全部のファイルを探す。.gitignore の物は除く）
  return insideGitWorkTree(directory) ? L"git grep --untracked -n" : L"git grep --no-index -n";
}

namespace {

std::wstring trim(const std::wstring& s) {
  const size_t b = s.find_first_not_of(L" \t\r\n");
  if (b == std::wstring::npos) return L"";
  return s.substr(b, s.find_last_not_of(L" \t\r\n") - b + 1);
}

bool endsWith(const std::wstring& s, const std::wstring& suffix) {
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// findstr は末尾の `.` を「ここの全部」と読まないので `*`
const wchar_t* allFiles(const std::wstring& command) { return command.find(L"findstr") != std::wstring::npos ? L" *" : L" ."; }

std::vector<std::wstring> splitLines(const std::wstring& text) {
  std::vector<std::wstring> out;
  size_t start = 0;
  for (size_t i = 0; i < text.size(); ++i)
    if (text[i] == L'\n') {
      out.push_back(text.substr(start, i - start));
      start = i + 1;
    }
  if (start < text.size()) out.push_back(text.substr(start));
  return out;
}

std::wstring formatResult(const std::vector<std::wstring>& lines, long long limit, bool timedOut, long long timeout) {
  const long long n = static_cast<long long>(lines.size());
  std::wstring out;
  if (n == 0) {
    out = L"（見つかりません）";
  } else {
    const long long shown = std::min(n, std::max<long long>(1, limit));
    for (long long i = 0; i < shown; ++i) out += (i ? L"\n" : L"") + lines[static_cast<size_t>(i)];
    if (n > shown) out += L"\n…ほか " + std::to_wstring(n - shown) + L" 件";
    out += L"\n（" + std::to_wstring(n) + L" 件）";
  }
  if (timedOut)
    out += L"\n（時間切れ: " + std::to_wstring(timeout) + L" 秒で止めました。途中までの結果。shell-command-timeout で延ばせます）";
  return out;
}

}  // namespace

// ---- pattern を渡す grep（AI・MCP・JS 向け。S-29）。子は非同期で走らせ、終わりを待つ。待ち方が 2 つ:
//   ・非同期（外の口・M-x ai のツール。Command::startAsync）: 値は後で done で届ける。待つあいだも打鍵・タイマー・描画は進む
//   ・同期（JS の nem.call・call-command。戻り値が要る）: 主ループを回しながら待つ（sleep-for と同じ。キーは C-g だけ見る）
// どちらも同じ「子 1 つ分の仕事」（PatternJob）を使う。同時に何本あっても互いに独立（持ち物は自分の子と出力だけ）。
namespace {

struct PatternJob {
  std::wstring command, directory;
  long long timeout = 30, limit = 200;
  std::unique_ptr<proc::AsyncProcess> process;
  std::wstring output;  // 読んだ行（末尾の改行つき）
  std::chrono::steady_clock::time_point deadline;
  int status = 0;
  bool exited = false, timedOut = false, cancelled = false;
  AsyncDone done;  // 非同期の呼び出しのときだけ
};

struct PatternState {
  std::vector<std::shared_ptr<PatternJob>> jobs;  // 非同期で待っているもの
  bool polling = false;
};

std::shared_ptr<PatternJob> beginPattern(Editor& e, const std::wstring& coreDefault, const CallContext& c) {
  const std::wstring pattern = c.string(L"pattern");
  const std::wstring directory = c.string(L"directory").empty() ? e.working().directory : e.expandPath(c.string(L"directory"));
  if (!isDirectory(directory)) throw NemError(L"ディレクトリではありません: " + directory);
  const std::wstring tool = grepCommandFor(e, coreDefault, directory);
  auto j = std::make_shared<PatternJob>();
  j->command = tool + L" " + proc::cmdQuote(pattern) + allFiles(tool);
  j->directory = directory;
  j->timeout = std::max<long long>(1, e.optionInt(L"shell-command-timeout", 30));
  j->limit = c.integer(L"limit", 200);
  j->process = std::make_unique<proc::AsyncProcess>();
  if (!j->process->start(j->command, directory, proc::toolEnv())) throw NemError(j->process->error());
  j->deadline = std::chrono::steady_clock::now() + std::chrono::seconds(j->timeout);
  return j;
}

// 出た行を取り込み、時間を過ぎていれば止める。終わっていれば真
bool advancePattern(PatternJob& j) {
  if (j.exited) return true;
  j.process->pump([&](const std::wstring& line) { j.output += proc::stripAnsiColors(line) + L"\n"; },
                  [&](int s, bool killed) {
                    j.exited = true;
                    j.status = s;
                    if (killed && !j.cancelled) j.timedOut = true;
                    if (j.process->fakeTimedOut()) j.timedOut = true;  // 確かめの偽の子
                  });
  if (!j.exited && !j.cancelled && !j.timedOut && std::chrono::steady_clock::now() >= j.deadline) {
    j.process->kill();
    j.timedOut = true;
  }
  return j.exited;
}

// 終わった（止めた）仕事の後始末: *grep* に結果を出し、戻り値を作る。失敗・取り消しは誤りにする
Value finishPattern(Editor& e, Shared& sh, PatternJob& j) {
  const std::wstring& command = j.command;
  const std::wstring& directory = j.directory;
  const long long timeout = j.timeout;
  const std::wstring& shown = j.output;
  const bool timedOut = j.timedOut && !j.cancelled;

  const Value re = e.option(L"grep-result-regexp");
  const std::vector<std::wstring> output = splitLines(shown);
  std::vector<std::wstring> results;
  for (const auto& l : output)
    if (re.isString() && compilation::parseLine(l, re.s, directory)) results.push_back(l);

  // 同じ結果を *grep* にも出す（見出しの 2 行目は無く、終わりの行は時刻なし）。失敗でも出してから誤りにする
  const long long n = static_cast<long long>(results.size());
  const bool failed = !j.cancelled && !timedOut && (j.status >= 2 || j.status < 0);
  // cmd は道具が無いと終了コード 1 で終わる。0 件と言わない（*grep* の終わりの行も誤りも）
  const std::wstring missing = !j.cancelled && !timedOut && !failed && j.status != 0 && n == 0 ? missingToolNote(command, directory) : std::wstring();
  std::wstring text = L"-*- grep; directory: " + displayPath(directory) + L" -*-\n\n" + command + L"\n";
  // 道具の出力はそのまま全部（場所の行でない行も。nem.mac と同じ）
  text += shown;
  if (!shown.empty() && shown.back() != L'\n') text += L"\n";
  text += L"\n";
  if (j.cancelled) text += L"Grep interrupted\n";
  else if (timedOut) text += L"Grep interrupted (timed out after " + std::to_wstring(timeout) + L" s)\n";
  else if (n > 0) text += L"Grep finished with " + std::to_wstring(n) + (n == 1 ? L" match found\n" : L" matches found\n");
  else if (failed || !missing.empty()) text += L"Grep exited abnormally with code " + std::to_wstring(j.status) + L"\n";
  else text += L"Grep finished with no matches found\n";
  if (!missing.empty()) text += missing + L"\n";  // 終わりの行の続きの行（原因）
  Buffer& b = compilation::prepare(e, sh, L"*grep*", command, directory, true);
  compilation::append(e, b, text);
  e.displayBuffer(b);

  // C-g（keyboard-quit）で止めた: 誤り。エコーは keyboard-quit の「Quit」
  if (j.cancelled) throw NemError(L"grep: 取り消されました");

  // 標準の誤り「grep が失敗しました（終了コード N）: <出力 300 字>」は変えない（nem.mac と同じ）。
  // 案内は別の行（external-tools §3・S-16・G-08）: 失敗では M-x customize-external-tools、道具が無いときは出力の前に原因の 1 行
  if (failed || !missing.empty()) {
    const text::Text out{shown};  // 300 字は書記素で数える（concepts §3.1）
    const std::wstring head = trim(out.substring(0, std::min<Pos>(300, out.size())));
    if (failed)
      throw NemError(L"grep が失敗しました（終了コード " + std::to_wstring(j.status) + L"）: " + head + L"\nM-x customize-external-tools");
    throw NemError(L"grep が失敗しました（終了コード " + std::to_wstring(j.status) + L"）: " + missing + (head.empty() ? L"" : L"\n" + head));
  }

  if (timedOut) e.message(L"Grep timed out（" + std::to_wstring(timeout) + L" 秒で止めました）");
  else e.message(n > 0 ? L"Grep: " + std::to_wstring(n) + L" 件（C-x ` で次へ）" : std::wstring(L"Grep: 見つかりません"));
  return Value::string(formatResult(results, j.limit, timedOut, timeout));
}

// 非同期の完了を届ける（誤りは done の ok=false に）
void completePattern(Editor& e, Shared& sh, const std::shared_ptr<PatternJob>& j) {
  Value v = Value::null();
  std::wstring err;
  bool ok = true;
  try {
    v = finishPattern(e, sh, *j);
  } catch (const NemError& x) {
    ok = false;
    err = x.message;
  } catch (const std::exception& x) {
    ok = false;
    err = utf8ToWide(x.what());
  }
  e.dirty = true;
  if (!j->done) return;
  AsyncDone done = std::move(j->done);
  try {
    done(ok, std::move(v), std::move(err));
  } catch (...) {  // 届け先の都合で、ほかの仕事の完了を止めない
  }
}

// 非同期で待っている仕事を中核のタイマーで進める（走っている物がある間だけ）
void pollPatterns(Editor& e, const std::shared_ptr<Shared>& sh, const std::shared_ptr<PatternState>& ps) {
  const std::vector<std::shared_ptr<PatternJob>> snapshot = ps->jobs;
  for (const auto& j : snapshot) {
    if (!advancePattern(*j)) continue;
    ps->jobs.erase(std::remove(ps->jobs.begin(), ps->jobs.end(), j), ps->jobs.end());
    completePattern(e, *sh, j);
  }
  ps->polling = !ps->jobs.empty();
  if (ps->polling) {
    Editor* ep = &e;
    e.setTimer(std::chrono::milliseconds(20), [ep, sh, ps] { pollPatterns(*ep, sh, ps); });
  }
}

// C-g: 待っている非同期の仕事をすべて止める（Emacs の C-g は待っている処理を quit にする）。1 本ずつ誤りで返す
void cancelPatterns(Editor& e, const std::shared_ptr<Shared>& sh, const std::shared_ptr<PatternState>& ps) {
  std::vector<std::shared_ptr<PatternJob>> jobs;
  jobs.swap(ps->jobs);
  for (const auto& j : jobs) {
    j->cancelled = true;
    j->process->kill();
    advancePattern(*j);  // 止める前に出ていた行を取り込む
    completePattern(e, *sh, j);
  }
}

// 同期の待ち（JS の nem.call・call-command）。タイマー・描画は回すが、キーは C-g だけ見る（戻り値が要る呼び出しの中なので）
Value waitPattern(Editor& e, Shared& sh, PatternJob& j) {
  auto drawn = std::chrono::steady_clock::time_point{};
  while (!advancePattern(j)) {
    if (e.quitKeyPoll && e.quitKeyPoll()) {
      j.cancelled = true;
      j.process->kill();
      advancePattern(j);
      e.message(L"Quit");
      break;
    }
    e.runDueTimers(std::chrono::steady_clock::now());
    if (e.js) e.js->runDueTimers();
    for (auto& poll : e.idlePollers) poll();
    e.dirty = true;
    if (e.redisplay && std::chrono::steady_clock::now() - drawn >= std::chrono::milliseconds(50)) {
      e.redisplay();
      e.dirty = false;
      drawn = std::chrono::steady_clock::now();
    }
    Sleep(10);
  }
  return finishPattern(e, sh, j);
}

}  // namespace

void registerGrep(Editor& ed, const std::shared_ptr<Shared>& sh) {
  Editor* e = &ed;
  auto ps = std::make_shared<PatternState>();
  // 同梱の JS が読み込まれる前（登録の時）の宣言の既定を覚える
  const OptionDecl* decl = ed.options().find(L"grep-command");
  const std::wstring coreDefault = decl && decl->def.isString() ? decl->def.s : std::wstring();
  Command& g = ed.implement(L"grep", [e, sh, coreDefault](const CallContext& c) {
    const std::wstring pattern = c.string(L"pattern");
    const std::wstring given = trim(c.string(L"command"));
    if (pattern.empty() && given.empty()) throw NemError(L"pattern か command が要ります");
    const std::wstring directory = c.string(L"directory").empty() ? e->working().directory : e->expandPath(c.string(L"directory"));
    if (!isDirectory(directory)) throw NemError(L"ディレクトリではありません: " + directory);

    if (pattern.empty()) {
      // command だけ: compile と同じ仕組みで裏で走らせ、*grep* に流す
      Buffer& b = compilation::prepare(*e, *sh, L"*grep*", given, directory, true);
      compilation::append(*e, b, L"-*- grep; directory: " + displayPath(directory) + L" -*-\nGrep started at " + compilation::timestamp() +
                                     L"\n\n" + given + L"\n");
      e->displayBuffer(b);
      compilation::start(*e, sh, b);
      return Value::null();
    }

    // pattern を渡す（AI・MCP・JS 向け）: 終わるまで待つ（ここは同期の待ち。外の口・M-x ai は下の startAsync で待つ）
    const std::shared_ptr<PatternJob> job = beginPattern(*e, coreDefault, c);
    return waitPattern(*e, *sh, *job);
  });

  // 非同期の本体（S-29）: 外の口・M-x ai のツールは、打鍵を止めずに終わりを待って値を返す
  g.startAsync = [e, sh, ps, coreDefault](const CallContext& c, AsyncDone done) {
    if (c.string(L"pattern").empty()) return false;  // command だけの呼び出しは元から非同期（戻り値 null）。同期の本体が同じ検査をする
    std::shared_ptr<PatternJob> job = beginPattern(*e, coreDefault, c);
    job->done = std::move(done);
    ps->jobs.push_back(job);
    if (!ps->polling) {
      ps->polling = true;
      e->setTimer(std::chrono::milliseconds(20), [e, sh, ps] { pollPatterns(*e, sh, ps); });
    }
    return true;
  };

  // C-g（keyboard-quit）は待っている pattern つきの grep を止める（nem.generate と同じ向き）
  if (Command* kq = ed.commands().findMutable(L"keyboard-quit"); kq && kq->body) {
    auto orig = kq->body;
    kq->body = [e, sh, ps, orig](const CallContext& ctx) {
      cancelPatterns(*e, sh, ps);
      return orig(ctx);
    };
  }

  g.collect = [e, coreDefault](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (args.get(L"pattern") || args.get(L"command")) {
      proceed(std::move(args));
      return;
    }
    e->askString(L"command", [e, coreDefault] {
      MinibufferRequest r;
      r.prompt = L"Run grep (like this): ";
      r.initial = grepCommandFor(*e, coreDefault, e->working().directory) + L" ";
      r.history = L"grep";
      return r;
    })(prefix, std::move(args), [e, proceed](Value a) {
      // ` .` で終わらず ` -- ` も含まなければ末尾に ` .` を足す
      if (const Value* v = a.get(L"command"); v && v->isString()) {
        std::wstring input = trim(v->s);
        const wchar_t* all = allFiles(input);
        if (!input.empty() && !endsWith(input, all) && input.find(L" -- ") == std::wstring::npos) input += all;
        a.set(L"command", Value::string(input));
      }
      proceed(std::move(a));
    });
  };
}

}  // namespace nem::core
