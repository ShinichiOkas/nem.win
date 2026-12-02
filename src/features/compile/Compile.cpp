// M-x compile・recompile・kill-compilation・next-error・previous-error・compile-goto-error・
// compilation-next-error／compilation-previous-error・project-info（features.md §2）。
// main の src/NemCore/Compile.cpp の文言と手順を中核の口に載せ替えた物。
// エラーの行の読み方は設定項目（compilation-error-regexp／grep-result-regexp。同梱の JS が宣言する）を ICU で当てる。
#include "Compile.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "nem/core/Persist.h"

namespace nem::core {
namespace compilation {
namespace {

const wchar_t* const kKey = L"compilation";

std::wstring fmtDuration(unsigned long long ms) {
  wchar_t buf[32];
  std::swprintf(buf, 32, L"%.1f", static_cast<double>(ms) / 1000.0);
  return buf;
}

State* stateOf(Buffer& b) { return b.get<State>(kKey); }

bool isGrepBuffer(Editor& ed, Buffer& b) {
  const BufferModeState* m = ed.modes().findState(b.id);
  if (!m) return false;
  const std::vector<std::wstring> chain = ed.modes().chain(m->major);
  return std::find(chain.begin(), chain.end(), L"grep-mode") != chain.end();
}

std::wstring regexpFor(Editor& ed, Buffer& b) {
  const Value v = ed.options().value(isGrepBuffer(ed, b) ? L"grep-result-regexp" : L"compilation-error-regexp", b.id);
  return v.isString() ? v.s : std::wstring();
}

std::optional<Location> errorAt(Editor& ed, Buffer& b, const State& st, const std::wstring& regexp, LineNo line) {
  (void)ed;
  if (line < 0 || line >= b.text.lineCount()) return std::nullopt;
  return parseLine(b.lineText(line), regexp, st.directory);
}

long long countErrors(Editor& ed, Buffer& b, const State& st) {
  const std::wstring re = regexpFor(ed, b);
  long long n = 0;
  for (LineNo l = 0; l < b.text.lineCount(); ++l)
    if (errorAt(ed, b, st, re, l)) ++n;
  return n;
}

void finished(Editor& ed, Buffer& b, State& st, int status, bool killed) {
  const unsigned long long ms = GetTickCount64() - st.startTick;
  const std::wstring at = timestamp();
  const long long errors = countErrors(ed, b, st);
  // 出力の最初の空でない行（見出しの 4 行の後。失敗の原因に使う）
  std::wstring firstOutput;
  for (LineNo l = 4; l < b.text.lineCount() && firstOutput.empty(); ++l) {
    const std::wstring t = b.lineText(l);
    if (t.find_first_not_of(L" \t\r") != std::wstring::npos) {
      const text::Text whole{t};  // 字の途中で切らない
      firstOutput = whole.substring(0, std::min<Pos>(200, whole.size()));
    }
  }
  // git が管理外で失敗したときの原因は、git の英文でなく仕様の文言（external-tools.md §3）にする
  if (firstOutput.find(L"not a git repository") != std::wstring::npos) firstOutput = L"git の管理外です";
  append(ed, b, L"\n");
  if (st.isGrep) {
    const bool failed = !killed && (status >= 2 || status < 0);
    // cmd は道具が無いと終了コード 1。0 件と言わない（*grep* の終わりの行もエコーも）
    const std::wstring missing = !killed && status != 0 && errors == 0 && !failed ? missingToolNote(st.command, st.directory) : std::wstring();
    std::wstring tail;
    if (killed) tail = L"Grep interrupted";
    else if (errors > 0) tail = L"Grep finished with " + std::to_wstring(errors) + (errors == 1 ? L" match found" : L" matches found");
    else if (!failed && missing.empty() && (status == 0 || status == 1)) tail = L"Grep finished with no matches found";
    else tail = L"Grep exited abnormally with code " + std::to_wstring(status);
    append(ed, b, tail + L" at " + at + L"\n");
    // 標準の文言（features §3。nem.mac と同じ）は変えない。原因の案内は別の行に足す（external-tools §3・S-16・G-08）。
    // エコーの別の行は文字列の改行（描画は 1 行に畳む。current-message は改行つきで返る）
    std::wstring guide;  // 失敗して 0 件のとき: 原因と M-x customize-external-tools
    if (errors == 0 && failed)
      guide = L"終了コード " + std::to_wstring(status) + L": " + (firstOutput.empty() ? L"出力はありません" : firstOutput) +
              L"。M-x customize-external-tools";
    else if (errors == 0 && !missing.empty()) guide = missing;
    if (!guide.empty()) append(ed, b, guide + L"\n");  // *grep* の終わりの行の続きの行
    if (errors > 0)  // 失敗の後ろの終了コードは W-28（docs/spec/external-tools.md §3）。標準の文言の後ろの別の行
      ed.message(L"Grep: " + std::to_wstring(errors) + L" 件（C-x ` で次へ）" + (failed ? L"\n終了コード " + std::to_wstring(status) : std::wstring()));
    else
      ed.message(L"Grep: 見つかりません" + (guide.empty() ? std::wstring() : L"\n" + guide));
  } else {
    std::wstring head;
    if (killed) head = L"Compilation interrupt at ";
    else if (status == 0) head = L"Compilation finished at ";
    else head = L"Compilation exited abnormally with code " + std::to_wstring(status) + L" at ";
    append(ed, b, head + at + L", duration " + fmtDuration(ms) + L" s\n");
    // エコーの文言は nem.mac と同じ（終わりの行と違い、終了コードは付けない）。道具が無い時の原因は別の行（W-28・S-16）
    std::wstring e = killed ? L"Compilation interrupted"
                            : (status == 0 ? std::wstring(L"Compilation finished") : std::wstring(L"Compilation exited abnormally"));
    if (errors > 0) e += L"（エラー・警告 " + std::to_wstring(errors) + L" 件。C-x ` で次へ）";
    if (!killed && status != 0)
      if (const std::wstring note = missingToolNote(st.command, st.directory); !note.empty()) {
        append(ed, b, note + L"\n");  // *compilation* の終わりの行の続きの行
        e += L"\n" + note;
      }
    ed.message(e);
  }
  // 長い処理の終わりの通知（役 R）。出力の中身は載せない。自分で止めた時は出さない
  if (!killed && ed.platform.notify)
    ed.platform.notify(b.name, status == 0 || (st.isGrep && status == 1)
                                   ? std::wstring(L"終わりました")
                                   : L"終了コード " + std::to_wstring(status) + L" で終わりました");
}

// 走っている物がある間だけ、中核のタイマーで出力を取り込む
void poll(Editor& ed, const std::shared_ptr<Shared>& sh) {
  bool any = false;
  std::vector<BufferId> ids;
  for (Buffer* b : ed.bufferList())
    if (stateOf(*b)) ids.push_back(b->id);
  for (BufferId id : ids) {
    Buffer* b = ed.buffer(id);
    if (!b) continue;
    State* st = stateOf(*b);
    if (!st || !st->process || !st->process->running()) continue;
    // 1 回分の行はまとめて足す
    std::wstring chunk;
    bool done = false;
    int status = 0;
    bool killed = false;
    st->process->pump([&](const std::wstring& line) { chunk += proc::stripAnsiColors(line) + L"\n"; },
                      [&](int s, bool k) {
                        done = true;
                        status = s;
                        killed = k;
                      });
    if (!chunk.empty()) {
      append(ed, *b, chunk);
      ed.dirty = true;
    }
    if (done) {
      finished(ed, *b, *st, status, killed);
      ed.dirty = true;
    } else {
      any = true;
    }
  }
  sh->polling = any;
  if (any) {
    Editor* e = &ed;
    ed.setTimer(std::chrono::milliseconds(50), [e, sh] { poll(*e, sh); });
  }
}

}  // namespace

std::wstring timestamp() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
  localtime_s(&tm, &t);
  wchar_t buf[32] = {};
  std::wcsftime(buf, 32, L"%Y-%m-%d %H:%M:%S", &tm);
  return buf;
}

std::optional<Location> parseLine(const std::wstring& lineText, const std::wstring& regexp, const std::wstring& directory) {
  if (regexp.empty() || lineText.empty()) return std::nullopt;
  const text::Text t(lineText);
  text::SearchSpec spec;
  spec.pattern = regexp;
  spec.regex = true;
  const auto r = text::search(t, spec, 0, t.size());
  if (!r.status.isOk() || !r.value) return std::nullopt;  // 読めない正規表現は「エラーの行は無い」
  const text::Match& m = *r.value;
  auto group = [&](size_t i) -> std::optional<std::wstring> {
    if (i >= m.groups.size() || m.groups[i].first < 0) return std::nullopt;
    return t.substring(m.groups[i].first, m.groups[i].second);
  };
  const auto file = group(1);
  const auto line = group(2);
  if (!file || !line || file->empty()) return std::nullopt;
  Location loc;
  wchar_t* end = nullptr;
  loc.line = std::wcstoll(line->c_str(), &end, 10);
  if (end == line->c_str()) return std::nullopt;
  if (const auto column = group(3)) loc.column = std::max<long long>(1, std::wcstoll(column->c_str(), nullptr, 10));
  loc.path = absolutePath(*file, directory);
  if (!fileExists(loc.path) || isDirectory(loc.path)) return std::nullopt;
  return loc;
}

void append(Editor& ed, Buffer& b, const std::wstring& text) {
  const Pos oldSize = b.size();
  // 選んでいない窓は自分のポイントを持つので、末尾にいた窓を覚えて後で追わせる
  std::vector<WindowId> follow;
  for (Frame* f : ed.frameList())
    for (auto& w : f->windows)
      if (w->buffer == b.id && ed.windowPoint(*w) == oldSize) follow.push_back(w->id);
  b.appendOutput(text);
  for (WindowId id : follow)
    if (Window* w = ed.window(id)) ed.setWindowPoint(*w, b.size());
  ed.dirty = true;
}

Buffer& prepare(Editor& ed, Shared& sh, const std::wstring& name, const std::wstring& command, const std::wstring& directory, bool isGrep) {
  Buffer& b = ed.getOrCreate(name);
  State* existing = stateOf(b);
  if (!existing) {
    const BufferId id = b.id;
    Editor* e = &ed;
    b.ensure<State>(kKey);
    b.onKill.push_back([e, id] {
      if (Buffer* x = e->buffer(id))
        if (State* st = stateOf(*x)) st->process.reset();  // 止めて読みのスレッドを待つ
    });
    b.text.setUndoRecording(false);
    // g（revert-buffer）: もう一度走らせる
    b.ensure<std::function<void()>>(L"revert") = [e] { e->call(L"recompile"); };
  }
  State& st = *stateOf(b);
  st.process.reset();  // 同じバッファで走っているものがあれば止めてから始める
  st.directory = directory;
  st.command = command;
  st.isGrep = isGrep;
  st.currentError = -1;
  st.startTick = GetTickCount64();
  b.setContent(L"");
  b.directory = directory;
  ed.setMajorMode(b, isGrep ? L"grep-mode" : L"compilation-mode");
  sh.lastBuffer = b.id;
  return b;
}

void start(Editor& ed, const std::shared_ptr<Shared>& sh, Buffer& b) {
  State& st = *stateOf(b);
  st.process = std::make_unique<proc::AsyncProcess>();
  if (!st.process->start(st.command, st.directory)) {
    const std::wstring why = st.process->error();
    st.process.reset();
    append(ed, b, why + L"\n");
    throw NemError(L"シェルを起動できません: " + why);
  }
  if (!sh->polling) {
    sh->polling = true;
    Editor* e = &ed;
    ed.setTimer(std::chrono::milliseconds(30), [e, sh] { poll(*e, sh); });
  }
}

}  // namespace compilation

namespace {

using compilation::Shared;
using compilation::State;

// ---------------------------------------------------------------- プロジェクトの種類
std::wstring strField(const Value& v, const wchar_t* key) {
  const Value* x = v.get(key);
  return x && x->isString() ? x->s : std::wstring();
}

bool markerMatches(const std::wstring& marker, const std::wstring& name) {
  const size_t star = marker.find(L'*');
  if (star == std::wstring::npos) return _wcsicmp(marker.c_str(), name.c_str()) == 0;
  const std::wstring pre = marker.substr(0, star), suf = marker.substr(star + 1);
  if (name.size() < pre.size() + suf.size()) return false;
  return _wcsnicmp(name.c_str(), pre.c_str(), pre.size()) == 0 &&
         _wcsicmp(name.c_str() + name.size() - suf.size(), suf.c_str()) == 0;
}

std::optional<std::wstring> parentOf(const std::wstring& dir) {
  if (dir.size() <= 3) return std::nullopt;
  const size_t pos = dir.find_last_of(L"\\/");
  if (pos == std::wstring::npos || pos == 0) return std::nullopt;
  if (pos == 2 && dir[1] == L':') return dir.substr(0, 3);
  return dir.substr(0, pos);
}

struct ProjectInfo {
  std::wstring root, type, command;
};

std::optional<std::wstring> commandOf(Editor& ed, const Value& command, const std::wstring& root) {
  if (command.isString()) return command.s;
  if (!command.isFunction() || !ed.js) return std::nullopt;
  js::EntryCall call;
  call.entry = js::Entry::ProjectCommand;
  call.fn = js::FnRef{static_cast<std::uint32_t>(command.i)};
  call.args = {Value::string(root)};
  const js::EntryOutcome o = ed.js->enter(call);
  if (o.kind != js::EntryOutcome::Kind::Ok) {
    ed.message(o.error);
    return std::nullopt;
  }
  if (o.value.isString()) return o.value.s;
  return std::nullopt;
}

// 上へたどり、各ディレクトリで登録順に目印を見る
std::optional<ProjectInfo> findProject(Editor& ed, const std::wstring& directory) {
  const std::vector<Value> types = ed.projectTypes;  // command の関数が宣言を変えても崩れないように写す
  std::optional<std::wstring> dir = directory;
  while (dir) {
    const auto names = listDirectory(*dir);
    for (const Value& t : types) {
      const Value* markers = t.get(L"markers");
      const Value* command = t.get(L"command");
      if (!markers || !markers->isList() || !command) continue;
      bool hit = false;
      for (const Value& m : markers->list) {
        if (!m.isString()) continue;
        for (const auto& n : names)
          if (markerMatches(m.s, n.first)) {
            hit = true;
            break;
          }
        if (hit) break;
      }
      if (!hit) continue;
      if (auto c = commandOf(ed, *command, *dir)) return ProjectInfo{*dir, strField(t, L"name"), *c};
    }
    dir = parentOf(*dir);
  }
  return std::nullopt;
}

// ---------------------------------------------------------------- compile-commands.json
std::optional<std::wstring> rememberedCommand(Editor& ed, const std::wstring& directory) {
  if (!ed.config.loadUserFiles) return std::nullopt;
  try {
    const auto v = readStateObject(StateFile::CompileCommandsJson);
    if (!v) return std::nullopt;
    for (const auto& kv : v->object)
      if (_wcsicmp(kv.first.c_str(), directory.c_str()) == 0 && kv.second.isString()) return kv.second.s;
  } catch (const NemError&) {
  }
  return std::nullopt;
}

void rememberCommand(Editor& ed, const std::wstring& directory, const std::wstring& command) {
  if (!ed.config.loadUserFiles) return;
  try {
    Value v = Value::obj();
    // 値が文字列でない鍵は黙って捨てる（files-state §1.6）
    if (const auto old = readStateObject(StateFile::CompileCommandsJson))
      for (const auto& kv : old->object)
        if (kv.second.isString()) v.set(kv.first, kv.second);
    v.set(directory, Value::string(command));
    writeStateObject(StateFile::CompileCommandsJson, v);
  } catch (const NemError& e) {
    ed.message(e.message);
  }
}

// {command, directory}
std::pair<std::wstring, std::wstring> defaultCompile(Editor& ed, const std::wstring& directory) {
  if (const auto p = findProject(ed, directory)) {
    if (const auto r = rememberedCommand(ed, p->root)) return {*r, p->root};
    return {p->command, p->root};
  }
  if (const auto r = rememberedCommand(ed, directory)) return {*r, directory};
  return {L"make", directory};
}

Value runCompile(Editor& ed, const std::shared_ptr<Shared>& sh, const std::wstring& command, const std::wstring& directory) {
  rememberCommand(ed, directory, command);
  sh->lastCompile = std::make_pair(command, directory);
  Buffer& b = compilation::prepare(ed, *sh, L"*compilation*", command, directory, false);
  compilation::append(ed, b, L"-*- compilation; directory: " + displayPath(directory) + L" -*-\nCompilation started at " +
                                 compilation::timestamp() + L"\n\n" + command + L"\n");
  ed.displayBuffer(b);
  compilation::start(ed, sh, b);
  ed.message(L"Compiling: " + command);
  return Value::obj({{L"command", Value::string(command)}, {L"directory", Value::string(directory)}});
}

// ---------------------------------------------------------------- エラーの場所
State* stateIn(Buffer& b) { return b.get<State>(L"compilation"); }

std::wstring regexpOf(Editor& ed, Buffer& b) {
  const State* st = stateIn(b);
  const Value v = ed.options().value(st && st->isGrep ? L"grep-result-regexp" : L"compilation-error-regexp", b.id);
  return v.isString() ? v.s : std::wstring();
}

// from の次（前）のエラーの行へ count 回。尽きたら past／before の文言の誤り
LineNo seekError(Editor& ed, Buffer& b, const State& st, LineNo from, long long count, const wchar_t* past = L"Moved past last error",
                 const wchar_t* before = L"Moved back before first error") {
  const std::wstring re = regexpOf(ed, b);
  const LineNo total = b.text.lineCount();
  const LineNo step = count > 0 ? 1 : -1;
  LineNo cur = from;
  for (long long n = count > 0 ? count : -count; n > 0; --n) {
    cur += step;
    while (cur >= 0 && cur < total && !compilation::parseLine(b.lineText(cur), re, st.directory)) cur += step;
    if (cur < 0) throw NemError(before);
    if (cur >= total) throw NemError(past);
  }
  return cur;
}

// *compilation* の窓を行へ動かし、ソースを別の窓に開く
void visit(Editor& ed, BufferId results, LineNo line, const compilation::Location& loc) {
  Buffer* b = ed.buffer(results);
  if (!b) return;
  const std::wstring echo = b->lineText(line);
  const Pos linePos = b->text.lineStart(line);
  Window* shown = ed.windowShowing(results);
  if (!shown) shown = &ed.displayBuffer(*b);
  ed.setWindowPoint(*shown, linePos);
  // 窓に出さずに開いてから出す窓を選ぶ（Compile.swift visitError。モードとフックは出す前に走る・options-modes §2.5）
  Buffer& src = ed.findFile(loc.path, false);
  if (ed.selectedWindow().buffer == results) {
    Window* other = nullptr;
    for (auto& w : ed.currentFrame().windows)
      if (w->buffer != results) {
        other = w.get();
        break;
      }
    if (!other) {
      for (auto& w : ed.currentFrame().windows)
        if (w->id != ed.selectedWindow().id) {
          other = w.get();
          break;
        }
    }
    if (!other) {
      try {
        other = &ed.splitWindow(ed.selectedWindow(), true);
      } catch (const NemError&) {
      }
    }
    if (other) ed.selectWindow(other->id);
  }
  ed.switchToBuffer(src);
  const LineNo l = std::clamp<LineNo>(loc.line - 1, 0, src.text.lineCount() - 1);
  const Pos p = std::min<Pos>(src.text.lineStart(l) + (loc.column - 1), src.text.lineEnd(l));
  ed.setWindowPoint(ed.selectedWindow(), p);
  ed.message(echo);
}

void nextError(Editor& ed, const std::shared_ptr<Shared>& sh, long long count) {
  Buffer* b = ed.buffer(sh->lastBuffer);
  State* st = b ? stateIn(*b) : nullptr;
  if (!st) throw NemError(L"No compilation or grep buffer");
  if (count == 0) return;
  const LineNo line = seekError(ed, *b, *st, st->currentError, count);
  st->currentError = line;
  const auto loc = compilation::parseLine(b->lineText(line), regexpOf(ed, *b), st->directory);
  if (loc) visit(ed, b->id, line, *loc);
}

}  // namespace

DefaultCompile describeDefaultCompile(Editor& ed, const std::wstring& directory) {
  DefaultCompile out;
  const auto project = findProject(ed, directory);
  out.directory = project ? project->root : directory;
  out.command = project ? project->command : std::wstring(L"make");
  if (project) out.projectType = project->type;
  if (const auto r = rememberedCommand(ed, out.directory)) {
    out.command = *r;
    out.remembered = true;
  }
  return out;
}

void registerCompile(Editor& ed) {
  Editor* e = &ed;
  auto sh = std::make_shared<Shared>();
  // 読めない compile-commands.json は起動の知らせに出す（files-state §1.3）
  ed.onStartupLoad.push_back([e](std::vector<std::wstring>& problems) {
    if (!e->config.loadUserFiles || isSnapshotLaunch()) return;
    std::vector<std::wstring> unreadable;
    (void)readStateObject(StateFile::CompileCommandsJson, &unreadable);
    for (const auto& name : unreadable) problems.push_back(L"読めなかったもの: " + name);
  });

  Command& c = ed.implement(L"compile", [e, sh](const CallContext& cc) {
    std::wstring command = cc.string(L"command");
    std::wstring directory = cc.string(L"directory");
    if (command.empty() || directory.empty()) {
      const auto d = defaultCompile(*e, e->working().directory);
      if (command.empty()) command = d.first;
      if (directory.empty()) directory = d.second;
      else directory = e->expandPath(directory);
    } else {
      directory = e->expandPath(directory);
    }
    return runCompile(*e, sh, command, directory);
  });
  c.collect = [e](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
    if (args.get(L"command")) {
      proceed(std::move(args));
      return;
    }
    const auto d = defaultCompile(*e, e->working().directory);
    MinibufferRequest r;
    r.prompt = L"Compile command: ";
    r.initial = d.first;
    r.history = L"compile";
    auto cont = proceed;
    const std::wstring dir = d.second;
    r.done = [args, cont, dir](const std::wstring& input) mutable {
      args.set(L"command", Value::string(input));
      if (!args.get(L"directory")) args.set(L"directory", Value::string(dir));
      cont(args);
    };
    e->read(std::move(r));
  };

  ed.implement(L"recompile", [e, sh](const CallContext&) {
    // *grep* の g は同じ grep をもう一度
    Buffer& w = e->working();
    if (State* st = stateIn(w); st && st->isGrep) {
      const std::wstring command = st->command, directory = st->directory;
      Buffer& b = compilation::prepare(*e, *sh, w.name, command, directory, true);
      compilation::append(*e, b, L"-*- grep; directory: " + displayPath(directory) + L" -*-\nGrep started at " + compilation::timestamp() +
                                     L"\n\n" + command + L"\n");
      compilation::start(*e, sh, b);
      return Value::null();
    }
    if (!sh->lastCompile) throw NemError(L"まだ M-x compile を走らせていません");
    const auto last = *sh->lastCompile;
    return runCompile(*e, sh, last.first, last.second);
  });

  ed.implement(L"kill-compilation", [e](const CallContext&) {
    // いまのバッファで走っていればそれ、無ければ *compilation*（nem.mac と同じ）
    auto running = [](State* s) { return s && s->process && s->process->running(); };
    State* st = stateIn(e->working());
    if (!running(st))
      if (Buffer* b = e->findBuffer(L"*compilation*")) st = stateIn(*b);
    if (!running(st)) throw NemError(L"No compilation is running");
    st->process->kill();
    return Value::null();
  });

  ed.implement(L"next-error", [e, sh](const CallContext& cc) {
    nextError(*e, sh, cc.integer(L"count", 1));
    return Value::null();
  });
  ed.implement(L"previous-error", [e, sh](const CallContext& cc) {
    nextError(*e, sh, -cc.integer(L"count", 1));
    return Value::null();
  });

  ed.implement(L"compile-goto-error", [e, sh](const CallContext&) {
    Buffer& b = e->working();
    State* st = stateIn(b);
    if (!st) throw NemError(L"*compilation*・*grep* の中で使います");
    const LineNo line = b.currentLine();
    const auto loc = compilation::parseLine(b.lineText(line), regexpOf(*e, b), st->directory);
    if (!loc) throw NemError(L"No error here");
    st->currentError = line;
    sh->lastBuffer = b.id;
    visit(*e, b.id, line, *loc);
    return Value::null();
  });

  auto move = [e](long long count) {
    Buffer& b = e->working();
    State* st = stateIn(b);
    if (!st) throw NemError(L"*compilation*・*grep* の中で使います");
    if (count == 0) return;
    // バッファの中で移るだけ（next-error の「いまのエラーの行」は変えない）
    const LineNo line = seekError(*e, b, *st, b.currentLine(), count, L"No more errors", L"No previous error");
    e->setWindowPoint(e->selectedWindow(), b.text.lineStart(line));
  };
  ed.implement(L"compilation-next-error", [move](const CallContext& cc) {
    move(cc.integer(L"count", 1));
    return Value::null();
  });
  ed.implement(L"compilation-previous-error", [move](const CallContext& cc) {
    move(-cc.integer(L"count", 1));
    return Value::null();
  });

  ed.implement(L"project-info", [e](const CallContext&) {
    const auto p = findProject(*e, e->working().directory);
    if (!p) return Value::null();
    return Value::obj({{L"root", Value::string(p->root)}, {L"type", Value::string(p->type)}, {L"command", Value::string(p->command)}});
  });

  registerGrep(ed, sh);
}

}  // namespace nem::core
