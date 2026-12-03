// 振る舞いの台本の実行器: nem --conformance <出力> <台本.json…>
// 台本ごとに新しい中核（同梱の JS を読む）を起こし、段を 1 つずつ中核のスレッドへ post して流す。
// 隔離: 状態の置き場は呼び手が NEM_HOME・USERPROFILE・LOCALAPPDATA を一時フォルダに向ける（scripts\conformance.ps1）。
//   クリップボードは差し込まない（中核の kill ring だけ）。AI の鍵の環境変数は消す。
#include "Conformance.h"

#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>

#include "../core/Core.h"
#include "../features/ai/Secrets.h"
#include "../features/remote/RemoteServer.h"
#include "FakeProvider.h"
#include "nem/core/FileIO.h"
#include "nem/core/KeyName.h"

namespace nem::core {
std::string handleRemoteLine(Editor& ed, const std::string& lineUtf8);  // features/remote/RemoteCommands.cpp
}

namespace nem::app {
namespace {

namespace fs = std::filesystem;

struct Sink final : view::SnapshotSink {
  void publish(view::SnapshotPtr) override {}
};

std::wstring replaceAll(std::wstring s, const std::wstring& from, const std::wstring& to) {
  if (from.empty()) return s;
  for (std::size_t i = s.find(from); i != std::wstring::npos; i = s.find(from, i + to.size())) s.replace(i, from.size(), to);
  return s;
}

template <class F>
Value mapStrings(const Value& v, const F& f) {
  Value r = v;
  if (r.isString()) r.s = f(r.s);
  for (auto& x : r.list) x = mapStrings(x, f);
  for (auto& kv : r.object) kv.second = mapStrings(kv.second, f);
  return r;
}

std::string base64Encode(const std::string& in) {
  static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string r;
  std::size_t i = 0;
  for (; i + 2 < in.size(); i += 3) {
    const unsigned v = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8) | static_cast<unsigned char>(in[i + 2]);
    r += t[v >> 18];
    r += t[(v >> 12) & 63];
    r += t[(v >> 6) & 63];
    r += t[v & 63];
  }
  if (i < in.size()) {
    unsigned v = static_cast<unsigned char>(in[i]) << 16;
    if (i + 1 < in.size()) v |= static_cast<unsigned char>(in[i + 1]) << 8;
    r += t[v >> 18];
    r += t[(v >> 12) & 63];
    r += i + 1 < in.size() ? t[(v >> 6) & 63] : '=';
    r += '=';
  }
  return r;
}

std::string base64Decode(const std::wstring& in) {
  std::string r;
  unsigned acc = 0;
  int bits = 0;
  for (const wchar_t c : in) {
    int d;
    if (c >= L'A' && c <= L'Z') d = c - L'A';
    else if (c >= L'a' && c <= L'z') d = c - L'a' + 26;
    else if (c >= L'0' && c <= L'9') d = c - L'0' + 52;
    else if (c == L'+') d = 62;
    else if (c == L'/') d = 63;
    else continue;
    acc = (acc << 6) | static_cast<unsigned>(d);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      r += static_cast<char>((acc >> bits) & 0xFF);
    }
  }
  return r;
}

std::optional<std::string> readBytes(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return std::nullopt;
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// 中核のスレッドで 1 つの仕事を走らせて待つ。時間内に終わらなければ偽。
bool onCore(core::Editor& ed, std::function<void()> work, std::chrono::seconds limit = std::chrono::seconds(30)) {
  struct State {
    std::mutex m;
    std::condition_variable cv;
    bool done = false;
  };
  auto st = std::make_shared<State>();
  ed.post([st, work = std::move(work)] {
    try {
      work();
    } catch (...) {
    }
    {
      std::lock_guard<std::mutex> g(st->m);
      st->done = true;
    }
    st->cv.notify_all();
  });
  std::unique_lock<std::mutex> g(st->m);
  return st->cv.wait_for(g, limit, [&] { return st->done; });
}

std::vector<std::wstring> splitKeys(const std::wstring& s) {
  std::vector<std::wstring> r;
  std::wistringstream in(s);
  std::wstring k;
  while (in >> k) r.push_back(k);
  return r;
}

struct Report {
  std::wstring text;
  void line(const std::wstring& s) { text += s + L"\n"; }
};

// setup.files・setup.home と同じ形（相対パス → 中身。`base64:` で始まれば残りをバイト列として）の置き方
void writeFiles(const fs::path& dir, const Value& files) {
  std::error_code ec;
  for (const auto& kv : files.object) {
    const fs::path p = dir / kv.first;
    fs::create_directories(p.parent_path(), ec);
    const std::string bytes = kv.second.s.rfind(L"base64:", 0) == 0 ? base64Decode(kv.second.s.substr(7)) : wideToUtf8(kv.second.s);
    std::ofstream o(p, std::ios::binary);
    o.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }
}

// 台本の外から NEM_TEST_AI_ENDPOINT が与えられていたときの値（scripts\generate-test.ps1・doctor-test.ps1 の python の偽の提供元）。
// setup.llm の無い台本だけ、それを使い続ける
std::optional<std::wstring> externalAiEndpoint;

// 台本が本体まで走らせたコマンドの名前（経路によらない。conformance() の終わりに <出力>.coverage へ書く。scripts\script-coverage.ps1）
std::set<std::wstring> coveredCommands;

bool runScript(const fs::path& path, const std::wstring& resourceDirectory, const fs::path& root, Report& report, FakeProvider& provider) {
  const std::wstring stem = path.stem().wstring();
  const auto raw = readBytes(path);
  if (!raw) {
    report.line(L"FAIL " + stem + L" : 読めません");
    return false;
  }
  Value script;
  try {
    // 台本 17 は外の口の要求に整数でない数を書く（口が誤りで答えることを見る）
    script = Value::parseJson(nem::RemoteServer::neutralizeNonIntegerNumbers(utf8ToWide(*raw)));
  } catch (const NemError& e) {
    report.line(L"FAIL " + stem + L" : JSON が読めません: " + e.message);
    return false;
  }

  const fs::path tmp = root / stem;  // 最後の名前は台本の名前（conformance.md の 3）
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  const Value* setup = script.get(L"setup");
  if (setup)
    if (const Value* files = setup->get(L"files")) writeFiles(tmp, *files);

  const std::wstring tmpNative = tmp.wstring();
  const std::wstring tmpSlash = replaceAll(tmpNative, L"\\", L"/");
  auto toTmp = [&](const std::wstring& s) { return replaceAll(s, L"{tmp}", tmpSlash); };
  // 一時ディレクトリのパスを含む文字列だけ区切りを / にそろえて {tmp} に戻す（W-10。ほかの \ は中身なので変えない）
  auto portable = [&](const std::wstring& s) {
    const std::wstring slashed = replaceAll(s, L"\\", L"/");
    return slashed.find(tmpSlash) == std::wstring::npos ? s : replaceAll(slashed, tmpSlash, L"{tmp}");
  };

  // 状態の置き場は台本ごとの空の場所（conformance.md §2 の隔離: 利用者の ~/.nem を読みも書きもしない）。
  // 一時ディレクトリの外に置く（Dired などの一覧に混ざらないように）
  const fs::path stateDirectory = root / (stem + L".state");
  fs::remove_all(stateDirectory, ec);
  fs::create_directories(stateDirectory, ec);
  SetEnvironmentVariableW(L"NEM_HOME", stateDirectory.c_str());
  // setup.home（packages.md §12.1）: 偽の状態の置き場（一時ディレクトリの外・この台本の NEM_HOME）に置き、起動時の読み込みの順どおりに読ませる。
  // 無ければ今まで通り何も読まない（隔離）。setup.args は起動の引数（-q・--no-init-file）
  const Value* home = setup ? setup->get(L"home") : nullptr;
  if (home) writeFiles(stateDirectory, *home);
  bool quick = false;
  if (const Value* args = setup ? setup->get(L"args") : nullptr)
    for (const Value& a : args->list)
      if (a.isString() && (a.s == L"-q" || a.s == L"--no-init-file")) quick = true;
  // setup.llm（conformance.md §2）: 偽の提供元を使う。無い台本も差し替えて、返事は 500 にする（本物の通信をしない）。
  // 外から試験の口が与えられていて setup.llm の無い台本（tests\generate・tests\doctor）はその口を使う。
  const Value* llm = setup ? setup->get(L"llm") : nullptr;
  if (externalAiEndpoint && !llm) {
    SetEnvironmentVariableW(L"NEM_TEST_AI_ENDPOINT", externalAiEndpoint->c_str());
  } else {
    provider.setReplies(llm ? *llm : Value::null());
    SetEnvironmentVariableW(L"NEM_TEST_AI_ENDPOINT", provider.endpoint().c_str());
  }
  // setup.llmKeys: 試験の鍵（試験の形ではメモリの上だけ。資格情報の保管庫・環境変数は見ない）。前の台本の鍵は持ち越さない。
  // 試験の形でなければ資格情報マネージャーに書かないよう、ここで必ず止める。
  if (nem::assist::testAiEndpoint()) {
    nem::assist::Secrets secrets;
    for (const wchar_t* name : {L"anthropic", L"openai", L"gemini", L"grok"}) secrets.erase(name);
    if (setup)
      if (const Value* keys = setup->get(L"llmKeys"))
        for (const auto& kv : keys->object) secrets.write(kv.first, wideToUtf8(kv.second.s));
  }

  Sink sink;
  js::SystemClock clock;
  auto host = js::createWebView2Host();
  auto core = std::make_unique<core::Core>(sink, *host, clock);
  core::EditorConfig config;
  config.resourceDirectory = resourceDirectory;
  config.startDirectory = tmpNative;
  config.loadUserFiles = home != nullptr;  // setup.home が無ければ custom.json・init.js・scripts を読まない・外の口を開けない
  config.quick = quick;
  core->configure(config);
  core->start();
  core::Editor& ed = core->editor();
  // クリップボードはメモリ上の物（空から始まる。OS のクリップボードには触れない・conformance.md §2）
  auto fakeClipboard = std::make_shared<std::wstring>();

  bool ok = true;
  bool hung = false;
  auto fail = [&](std::size_t i, const std::wstring& why) {
    report.line(L"FAIL " + stem + L" #" + std::to_wstring(i) + L": " + why);
    ok = false;
  };

  std::wstring setupError;
  if (!onCore(ed, [&] {
        ed.commands().executeObserver = [](const std::wstring& n) { coveredCommands.insert(n); };
        ed.platform.readClipboard = [fakeClipboard]() -> std::optional<std::wstring> { return *fakeClipboard; };
        ed.platform.writeClipboard = [fakeClipboard](const std::wstring& s) { *fakeClipboard = s; };
  // 入力法（OS の入力ソース）の代わり: 試験では OS に触れず、名前の一覧を固定して切り替えを覚えるだけ
  ed.platform.toggleInputMethod = [] {};
  ed.platform.inputMethods = [] { return std::vector<std::wstring>{L"Fake English", L"Fake Japanese"}; };
  ed.platform.selectInputMethod = [](const std::wstring& name) { return name == L"Fake English" || name == L"Fake Japanese"; };
        try {
          ed.call(L"cd", Value::obj({{L"directory", Value::string(tmpNative)}}));
          core::Buffer& b = ed.getOrCreate(L"*scratch*");
          b.directory = tmpNative;
          // 始まりの状態も登録簿のコマンドで作る（*scratch* を選び・空にし・ポイントを 0 に・変更なしにする）
          ed.call(L"switch-to-buffer", Value::obj({{L"name", Value::string(L"*scratch*")}}));
          ed.call(L"set-buffer-text", Value::obj({{L"name", Value::string(L"*scratch*")}, {L"text", Value::string(L"")}}));
          ed.call(L"goto-char", Value::obj({{L"position", Value::integer(0)}}));
          ed.clearMessage();
        } catch (const NemError& e) {
          setupError = e.message;
        }
      },
              std::chrono::seconds(60))) {
    fail(0, L"中核が起きません");
    hung = true;
  } else if (!setupError.empty()) {
    fail(0, L"始まりの状態: " + setupError);
  }

  const Value* steps = script.get(L"steps");
  const std::size_t count = steps ? steps->list.size() : 0;
  for (std::size_t n = 0; n < count && !hung; ++n) {
    const Value& step = steps->list[n];
    const std::size_t index = n + 1;
    const Value* errorFlag = step.get(L"error");
    const bool expectError = errorFlag && errorFlag->isBool() && errorFlag->b;
    const Value* expect = step.get(L"expect");
    auto problems = std::make_shared<std::vector<std::wstring>>();
    auto work = [&ed, &step, expect, expectError, problems, tmp, &toTmp, &portable] {
      auto bad = [&](const std::wstring& why) { problems->push_back(why); };
      try {
        if (const Value* t = step.get(L"type")) {
          ed.handleText(t->s);
        } else if (const Value* k = step.get(L"keys")) {
          // キー列は kbd の書式（keys.md §1.1）。"-1" のような複数字の語は 1 字ずつ打つ。修飾つきで 1 キーに読めない語（"C-xy"）は誤り（error 段で期待できる）
          const auto parsed = nem::core::key::parseInputSequence(k->s);
          if (!parsed.error.empty()) {
            if (!expectError) bad(L"keys: " + parsed.error);
            return;
          }
          if (expectError) {
            bad(L"keys: 誤りになるはずが、キー列 " + k->s + L" は読めた");
            return;
          }
          for (const auto& key : parsed.keys) ed.handleKey(key);
        } else if (const Value* evn = step.get(L"event")) {  // 位置つきの事象（マウス。keys.md §1.3）。"<領域> <事象名>" か "<事象名>"
          const auto keys = splitKeys(evn->s);
          if (keys.empty()) {
            bad(L"event: 事象名が空");
            return;
          }
          core::Editor::PositionedEvent pe;
          pe.name = core::key::normalize(keys.back());
          if (keys.size() > 1) pe.area = keys[0].size() > 2 ? keys[0].substr(1, keys[0].size() - 2) : keys[0];
          pe.press = pe.name.find(L"down-mouse") != std::wstring::npos;
          if (const Value* cx = step.get(L"context"); cx && cx->isObject()) {
            pe.context = *cx;
            if (const Value* w = cx->get(L"window"); w && w->isInt()) pe.window = WindowId{static_cast<std::uint32_t>(w->i)};
          }
          ed.handleEvent(pe);
        } else if (const Value* rf = step.get(L"readFile")) {
          const auto bytes = readBytes(tmp / rf->s);
          if (!bytes) {
            bad(L"readFile: 読めません " + rf->s);
            return;
          }
          const Value got = Value::string(utf8ToWide(base64Encode(*bytes)));
          if (expect && !(*expect == got)) bad(L"readFile: 期待 " + expect->jsonString() + L" / 実際 " + got.jsonString());
        } else if (const Value* rq = step.get(L"remote")) {
          const Value request = mapStrings(*rq, toTmp);
          Value got = Value::parseJson(nem::RemoteServer::neutralizeNonIntegerNumbers(
              utf8ToWide(core::handleRemoteLine(ed, wideToUtf8(nem::RemoteServer::restoreId(request.jsonString(), request.get(L"id") ? *request.get(L"id") : Value::null()))))));
          got = mapStrings(got, portable);
          if (expect && !(*expect == got)) bad(L"remote: 期待 " + expect->jsonString() + L" / 実際 " + got.jsonString());
        } else if (const Value* call = step.get(L"call")) {
          const std::wstring name = call->s;
          Value args = Value::obj();
          if (const Value* a = step.get(L"args")) args = mapStrings(*a, toTmp);
          Value result;
          try {
            result = ed.call(name, args);
          } catch (const NemError& e) {
            if (!expectError) bad(name + L": 誤り " + e.message);
            return;
          }
          if (expectError) {
            bad(name + L": 誤りになるはずが、戻り値 " + result.jsonString());
            return;
          }
          if (const core::Command* c = ed.commands().find(name); c && !result.matchesType(c->returnType))
            bad(name + L": 戻り値 " + result.jsonString() + L" が returnType " + c->returnType + L" に合わない");
          if (expect) {
            const Value got = mapStrings(result, portable);
            if (!(*expect == got)) bad(name + L": 期待 " + expect->jsonString() + L" / 実際 " + got.jsonString());
          }
        } else {
          bad(L"段の種類が分かりません");
        }
      } catch (const NemError& e) {
        bad(L"誤り " + e.message);
      } catch (const std::exception& e) {
        bad(L"例外 " + utf8ToWide(e.what()));
      }
    };
    if (const Value* wait = step.get(L"sleep")) {  // 共通仕様の段（conformance.md §2）: 主ループを回して待つ
      Sleep(static_cast<DWORD>(wait->i));
      continue;
    }
    if (!onCore(ed, work)) {
      fail(index, L"30 秒で終わりません（この台本はここで打ち切り）");
      hung = true;
      break;
    }
    for (const auto& p : *problems) fail(index, p.size() > 2400 ? p.substr(0, 2400) + L"…" : p);
  }

  if (hung) {
    report.line(L"ABORT " + stem + L": 中核が止まったので実行器を終える");
    core.release();  // 止まったスレッドは join できない
    return false;
  }
  core->inbox().push(input::Quit{});
  core->join();
  host->stop();
  fs::current_path(root, ec);
  if (ok) report.line(L"PASS " + stem);
  return ok;
}

}  // namespace

int conformance(const std::wstring& out, const std::vector<std::wstring>& scripts, const std::wstring& resourceDirectory) {
  for (const wchar_t* v : {L"ANTHROPIC_API_KEY", L"OPENAI_API_KEY", L"GEMINI_API_KEY", L"GOOGLE_API_KEY", L"XAI_API_KEY", L"GROK_API_KEY",
                           L"OLLAMA_HOST", L"NEM_SOCKET"})
    SetEnvironmentVariableW(v, nullptr);
  externalAiEndpoint = nem::assist::environmentVariable(L"NEM_TEST_AI_ENDPOINT");
  FakeProvider provider;
  if (!provider.start()) {
    std::ofstream o(fs::path(core::absolutePath(out, core::startupDirectory())), std::ios::binary | std::ios::trunc);
    o << "FAIL : 偽の提供元（127.0.0.1）を起こせません\n";
    return 1;
  }
  const std::wstring cwd = core::startupDirectory();
  const std::wstring outPath = core::absolutePath(out, cwd);
  wchar_t tempBuf[MAX_PATH];
  const DWORD n = GetTempPathW(MAX_PATH, tempBuf);
  const fs::path root = fs::path(std::wstring(tempBuf, n)) / (L"nem-conf-" + std::to_wstring(GetCurrentProcessId()));
  std::error_code ec;
  fs::create_directories(root, ec);

  Report report;
  int passed = 0;
  int total = 0;
  auto flush = [&] {
    const std::string u8 = wideToUtf8(report.text);
    std::ofstream o(fs::path(outPath), std::ios::binary | std::ios::trunc);
    o.write(u8.data(), static_cast<std::streamsize>(u8.size()));
    std::wstring names;
    for (const auto& n : coveredCommands) names += n + L"\n";
    const std::string cov = wideToUtf8(names);
    std::ofstream c(fs::path(outPath + L".coverage"), std::ios::binary | std::ios::trunc);
    c.write(cov.data(), static_cast<std::streamsize>(cov.size()));
  };
  for (const auto& s : scripts) {
    ++total;
    const fs::path p = core::absolutePath(s, cwd);
    if (runScript(p, resourceDirectory, root, report, provider)) ++passed;
    flush();
    if (report.text.find(L"ABORT " + p.stem().wstring() + L":") != std::wstring::npos) {
      report.line(L"--- " + std::to_wstring(passed) + L" / " + std::to_wstring(total) + L" 本合格（打ち切り）");
      flush();
      TerminateProcess(GetCurrentProcess(), 1);
    }
  }
  report.line(L"--- " + std::to_wstring(passed) + L" / " + std::to_wstring(total) + L" 本合格");
  flush();
  fs::current_path(fs::path(cwd), ec);
  provider.stop();
  fs::remove_all(root, ec);
  return passed == total ? 0 : 1;
}

}  // namespace nem::app
