// 窓なしの自動の打鍵（確かめ用）: nem --drive <台本> <出力>
// 台本は UTF-8 で 1 行 1 手: "key C-x" / "type 文字列"（1 字ずつ確定文字列）/ "dump" / "sleep ミリ秒"
// "fake <終了コード> <ok|timeout|hold|fail> <出力の中身>"（\n と \r と \\ は読み替え）: 次に起こすはずの子の出力を 1 件積む。
// "touch <パス>" / "waitfile <パス>": 外の台本との待ち合わせ（知らせる・ファイルが現れるまで待つ）
//   fake の行がある台本は全部の子が偽になり、本物は 1 つも起きない（nem/FakeProcess.h）。起こしたはずのコマンドは出力の末尾に出る
// 出力は dump のたびの画面の文字（窓の行・モードライン・ミニバッファ・エコー）。"dump cells" は行ごとの桁の置き方も出す。
#include "Drive.h"

#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>

#include "../core/Core.h"
#include "nem/FakeProcess.h"
#include "nem/core/FileIO.h"
#include "nem/core/KeyName.h"

namespace nem::app {
namespace {

struct Capture final : view::SnapshotSink {
  std::mutex m;
  std::condition_variable cv;
  view::SnapshotPtr latest;
  void publish(view::SnapshotPtr s) override {
    {
      std::lock_guard<std::mutex> g(m);
      latest = std::move(s);
    }
    cv.notify_all();
  }
  view::SnapshotPtr waitFor(input::Seq seq) {
    std::unique_lock<std::mutex> g(m);
    cv.wait_for(g, std::chrono::seconds(40), [&] { return latest && (latest->exit || latest->input.processedSeq >= seq); });
    return latest;
  }
};

std::wstring render(const view::Snapshot& s, bool cells) {
  std::wstring o;
  if (s.exit) o += L"[exit]\n";
  o += L"font: " + s.fontFamily + L" " + std::to_wstring(s.fontSizePt) + L"pt\n";
  for (const auto& f : s.frames) {
    o += L"--- frame " + std::to_wstring(f.id.v) + (f.current ? L" *" : L"") + L" title=" + f.title + L"\n";
    for (const auto& w : f.windows) {
      int last = static_cast<int>(w.lines.size()) - 1;
      for (int i = 0; i <= last; ++i) {
        std::wstring t = w.lines[static_cast<std::size_t>(i)]->text;
        std::wstring faces;
        for (const auto& sp : w.lines[static_cast<std::size_t>(i)]->faces)
          if (sp.face < s.faces.size()) faces += L" " + std::to_wstring(sp.start) + L"-" + std::to_wstring(sp.end) + L":" + s.faces[sp.face].name;
        if (w.cursor.lineIndex == i && (w.selected || w.modeLineSelected)) t += L"    <cursor " + std::to_wstring(w.cursor.grapheme) + L">";
        if (w.cursor.lineIndex == i && w.cursor.style == view::Cursor::Style::Hidden) t += L"    <hidden>";  // 描かないカーソル
        if (w.lines[static_cast<std::size_t>(i)]->hscroll > 0) t += L"    <H " + std::to_wstring(w.lines[static_cast<std::size_t>(i)]->hscroll) + L">";
        if (w.lines[static_cast<std::size_t>(i)]->wrapped) t += L"\\";
        for (const auto& ov : w.lines[static_cast<std::size_t>(i)]->overlays)
          t += std::wstring(ov.kind == view::Overlay::Kind::Region ? L"    <region " : L"    <isearch ") + std::to_wstring(ov.start) + L"-" +
               std::to_wstring(ov.end) + L">";
        if (!faces.empty()) t += L"    {" + faces + L" }";
        if (cells) {  // 桁の置き方（表の詰め物を含む）
          t += L"    <x";
          for (const int x : w.lines[static_cast<std::size_t>(i)]->cellX) t += L" " + std::to_wstring(x);
          for (const auto& [from, to] : w.lines[static_cast<std::size_t>(i)]->fills) t += L" fill " + std::to_wstring(from) + L"-" + std::to_wstring(to);
          t += L">";
        }
        o += L"| " + t + L"\n";
      }
      o += L"= " + w.modeLine + L"\n";
    }
    if (f.minibuffer.active) o += L"mb: " + f.minibuffer.prompt + f.minibuffer.input + f.minibuffer.notice + L"\n";
    if (f.current && s.input.wantsASCIIInput) o += L"ascii-input\n";  // 英字だけの問い（keys §7.2。表示側は IME を閉じる）
    o += L"echo: " + f.echo + L"\n";
  }
  for (const auto& p : s.previews) {
    std::wstring html = p.html;
    const std::size_t body = html.find(L"<body");
    // 頁の頭（<head> の CSS）も見る確かめは NEM_DRIVE_FULL_HTML を立てる
    if (body != std::wstring::npos && GetEnvironmentVariableW(L"NEM_DRIVE_FULL_HTML", nullptr, 0) == 0) html = html.substr(body);
    for (auto& c : html)
      if (c == L'\n') c = L' ';
    if (GetEnvironmentVariableW(L"NEM_DRIVE_FULL_HTML", nullptr, 0) == 0) html = html.substr(0, 300);
    o += L"preview: " + p.title + L" serial=" + std::to_wstring(p.showSerial) + L" base=" + p.baseDirectory + L" " + html + L"\n";
  }
  return o;
}

}  // namespace

int drive(const std::wstring& script, const std::wstring& out, const core::EditorConfig& config, js::JsHost& host) {
  const std::wstring cwd = core::startupDirectory();
  auto bytes = core::readFileBytes(core::absolutePath(script, cwd));
  if (!bytes) return 1;
  const std::wstring text = utf8ToWide(std::string(bytes->begin(), bytes->end()));

  // 偽の子（台本に fake の行があるときだけ）。中核のスレッドを起こす前に入れる
  struct Fakes {
    std::mutex m;
    std::deque<fakeproc::Run> queue;
    std::wstring log;
  } fakes;
  if (text.rfind(L"fake ", 0) == 0 || text.find(L"\nfake ") != std::wstring::npos) {
    fakeproc::handler() = [&fakes](const std::wstring& command, const std::wstring& directory, const std::string& input) {
      std::lock_guard<std::mutex> g(fakes.m);
      fakes.log += L"##### fake-run command=[" + command + L"] dir=[" + directory + L"] stdin=[" + utf8ToWide(input) + L"]\n";
      fakeproc::Run r;
      if (fakes.queue.empty()) {
        r.error = L"偽の出力が積まれていません";
        return r;
      }
      r = fakes.queue.front();
      fakes.queue.pop_front();
      return r;
    };
    fakeproc::ptyWrite() = [&fakes](const std::string& bytes) {  // 偽の端末へ書くはずのバイト列（16 進）
      std::lock_guard<std::mutex> g(fakes.m);
      std::wstring hex;
      for (const unsigned char c : bytes) {
        const wchar_t* d = L"0123456789ABCDEF";
        hex += L' ';
        hex += d[c >> 4];
        hex += d[c & 15];
      }
      fakes.log += L"##### pty-write" + hex + L"\n";
    };
  }

  js::SystemClock clock;
  Capture sink;
  std::atomic<int> beeps{0};  // ビープの回数（音は鳴らさない。"dump" に出す）
  core::Core core(sink, host, clock);
  core.configure(config);
  core.editor().platform.webView2Version = js::webView2RuntimeVersion;  // 状態の画面（役 N）
  // "preview-windows" の行がある台本は、プレビューの表示側があることにする（窓は出さず、写しの previews を dump に出す）
  if (text.rfind(L"preview-windows", 0) == 0 || text.find(L"\npreview-windows") != std::wstring::npos) core.editor().platform.previewWindows = true;
  core.editor().platform.beep = [&beeps] { ++beeps; };
  core.start();
  input::Seq seq = 0;
  std::wstring result;
  {
    input::ResizeEvent r;
    r.seq = ++seq;
    r.frame = FrameId{1};
    r.rows = 24;
    r.cols = 80;
    core.inbox().push(r);
  }
  sink.waitFor(seq);
  std::size_t pos = 0;
  while (pos < text.size()) {
    std::size_t end = text.find(L'\n', pos);
    if (end == std::wstring::npos) end = text.size();
    std::wstring line = text.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    if (!line.empty() && line.front() == 0xFEFF) line.erase(0, 1);
    if (line.rfind(L"keynow ", 0) == 0) {  // "keynow <キー>": 前の入力の処理が終わるのを待たずに積む（JS の実行中の C-g の中断を確かめる。S-28）
      input::KeyEvent e;
      e.seq = ++seq;
      e.frame = FrameId{1};
      e.key = line.substr(7);
      core.inbox().push(e);
      continue;
    }
    auto snap = sink.waitFor(seq);
    if (snap && snap->exit) break;
    const FrameId current = [&] {
      if (snap)
        for (const auto& f : snap->frames)
          if (f.current) return f.id;
      return FrameId{1};
    }();
    if (line.rfind(L"key ", 0) == 0) {
      // "key <キー列>": kbd の書式（keys.md §1.1）。"key C-u -1" は C-u - 1 の 3 打。1 キーに読めない語は何も打たず結果に誤りを出す
      const auto parsed = nem::core::key::parseInputSequence(line.substr(4));
      if (!parsed.error.empty()) {
        result += L"##### key-error\n" + parsed.error + L"\n";
      } else {
        for (const std::wstring& k : parsed.keys) {
          input::KeyEvent e;
          e.seq = ++seq;
          e.frame = current;
          e.key = k;
          core.inbox().push(e);
        }
      }
    } else if (line == L"close") {  // いまのフレームの閉じるボタン（Shell が積むのと同じ出来事）
      input::FrameClosed e;
      e.seq = ++seq;
      e.frame = current;
      core.inbox().push(e);
    } else if (line.rfind(L"resize ", 0) == 0) {  // "resize <行> <桁>"（いまのフレームの大きさが変わったのと同じ）
      int rows = 0, cols = 0;
      if (swscanf_s(line.c_str() + 7, L"%d %d", &rows, &cols) == 2 && rows > 2 && cols > 10) {
        input::ResizeEvent r;
        r.seq = ++seq;
        r.frame = current;
        r.rows = rows;
        r.cols = cols;
        core.inbox().push(r);
      } else {
        result += L"##### step-error\nresize の引数が読めません: " + line + L"\n";
      }
    } else if (line.rfind(L"ptyout ", 0) == 0) {  // 偽の端末の子の出力（\n \r \\ は読み替え）
      std::wstring text;
      for (std::size_t i = 7; i < line.size(); ++i) {
        if (line[i] == L'\\' && i + 1 < line.size() && (line[i + 1] == L'n' || line[i + 1] == L'r' || line[i + 1] == L'\\')) {
          const wchar_t c = line[++i];
          text += c == L'n' ? L'\n' : c == L'r' ? L'\r' : L'\\';
        } else {
          text += line[i];
        }
      }
      if (fakeproc::ptyFeed()) fakeproc::ptyFeed()(wideToUtf8(text));
    } else if (line.rfind(L"ptyexit ", 0) == 0) {  // 偽の端末の子が終わった扱い "ptyexit <終了コード>"
      if (fakeproc::ptyExit()) fakeproc::ptyExit()(static_cast<unsigned>(std::wcstoul(line.c_str() + 8, nullptr, 10)));
    } else if (line == L"undoable") {  // いまのバッファに取り消しの記録があるか（中核のスレッドで調べる）
      std::promise<bool> answer;
      core.editor().post([&] { answer.set_value(core.editor().current().text.canUndo()); });
      result += std::wstring(L"##### undoable\nundoable: ") + (answer.get_future().get() ? L"yes" : L"no") + L"\n";
    } else if (line.rfind(L"fake ", 0) == 0) {
      fakeproc::Run r;
      const std::size_t a = line.find(L' ', 5);
      const std::size_t b = a == std::wstring::npos ? a : line.find(L' ', a + 1);
      r.status = static_cast<int>(std::wcstol(line.c_str() + 5, nullptr, 10));
      const std::wstring kind = a == std::wstring::npos ? L"ok" : line.substr(a + 1, b == std::wstring::npos ? b : b - a - 1);
      r.timedOut = kind == L"timeout";
      r.hold = kind == L"hold";
      if (kind == L"fail") r.error = L"CreateProcess: 偽の失敗";
      std::wstring out;  // まだバイトにしていない字
      auto flush = [&] {
        r.output += wideToUtf8(out);
        out.clear();
      };
      for (std::size_t i = b == std::wstring::npos ? line.size() : b + 1; i < line.size(); ++i) {
        if (line[i] == L'\\' && i + 3 < line.size() && line[i + 1] == L'x') {  // \xHH は生のバイト（CP932 などの確かめ）
          flush();
          r.output += static_cast<char>(std::wcstoul(line.substr(i + 2, 2).c_str(), nullptr, 16));
          i += 3;
        } else if (line[i] == L'\\' && i + 1 < line.size() &&
                   (line[i + 1] == L'n' || line[i + 1] == L'r' || line[i + 1] == L'e' || line[i + 1] == L'\\')) {
          const wchar_t c = line[++i];
          out += c == L'n' ? L'\n' : c == L'r' ? L'\r' : c == L'e' ? L'\x1b' : L'\\';
        } else {
          out += line[i];
        }
      }
      flush();
      std::lock_guard<std::mutex> g(fakes.m);
      fakes.queue.push_back(std::move(r));
    } else if (line.rfind(L"commit ", 0) == 0) {  // "commit <文字列>"（IME の確定と同じ: 1 回の TextEvent）
      input::TextEvent e;
      e.seq = ++seq;
      e.frame = current;
      e.text = line.substr(7);
      core.inbox().push(e);
    } else if (line.rfind(L"type ", 0) == 0) {
      for (std::size_t i = 5; i < line.size(); ++i) {
        input::TextEvent e;
        e.seq = ++seq;
        e.frame = current;
        e.text = line.substr(i, 1);
        core.inbox().push(e);
      }
    } else if (line.rfind(L"mouse ", 0) == 0) {  // "mouse down|drag|double|up <見える行> <書記素> [窓の番号|-1 [桁 [ボタン]]]"（既定は選んでいる窓へ）
      wchar_t kind[16] = {};
      int row = 0, column = 0, windowIndex = -1, cell = -1, button = 0;
      if (snap && swscanf_s(line.c_str() + 6, L"%15s %d %d %d %d %d", kind, static_cast<unsigned>(_countof(kind)), &row, &column, &windowIndex, &cell,
                            &button) >= 3) {
        input::MouseEvent e;
        e.column = cell;
        e.button = button;
        e.seq = ++seq;
        e.frame = current;
        for (const auto& f : snap->frames)
          if (f.id == current)
            for (std::size_t i = 0; i < f.windows.size(); ++i)
              if (windowIndex >= 0 ? static_cast<int>(i) == windowIndex : (f.windows[i].selected || f.windows[i].modeLineSelected))
                e.window = f.windows[i].id;
        const std::wstring k = kind;
        if (k == L"wheelup" || k == L"wheeldown") e.wheelDelta = k == L"wheelup" ? 120 : -120;
        e.kind = e.wheelDelta != 0 ? input::MouseEvent::Kind::Wheel
                 : k == L"drag" ? input::MouseEvent::Kind::Drag
                 : k == L"double" ? input::MouseEvent::Kind::DoubleClick
                 : k == L"up" ? input::MouseEvent::Kind::Up
                              : input::MouseEvent::Kind::Down;
        e.lineIndex = row;
        e.grapheme = column;
        core.inbox().push(e);
      } else {
        result += L"##### step-error\nmouse の引数が読めません: " + line + L"\n";
      }
    } else if (line.rfind(L"touch ", 0) == 0) {  // "touch <パス>": ここまで画面に出たことを外の台本へ知らせる（空のファイルを作る）
      sink.waitFor(seq);
      core::writeFileAtomic(core::absolutePath(line.substr(6), cwd), {});
    } else if (line.rfind(L"waitfile ", 0) == 0) {  // "waitfile <パス>": 外の台本がファイルを作るまで待つ（最大 120 秒）
      const std::wstring path = core::absolutePath(line.substr(9), cwd);
      const ULONGLONG until = GetTickCount64() + 120000;
      while (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES && GetTickCount64() < until) Sleep(50);
    } else if (line.rfind(L"sleep ", 0) == 0) {
      Sleep(static_cast<DWORD>(std::wcstoul(line.c_str() + 6, nullptr, 10)));
    } else if (line.rfind(L"focus ", 0) == 0) {  // "focus <フレームの番号>"（OS の窓に焦点が移ったのと同じ）
      input::FocusEvent e;
      e.seq = ++seq;
      e.frame = FrameId{static_cast<std::uint32_t>(std::wcstoul(line.c_str() + 6, nullptr, 10))};
      e.active = true;
      core.inbox().push(e);
    } else if (line.rfind(L"close ", 0) == 0) {  // "close <フレームの番号>"（OS の窓の閉じるボタンと同じ）
      input::FrameClosed e;
      e.seq = ++seq;
      e.frame = FrameId{static_cast<std::uint32_t>(std::wcstoul(line.c_str() + 6, nullptr, 10))};
      core.inbox().push(e);
    } else if (line.rfind(L"dump", 0) == 0) {
      auto s = sink.waitFor(seq);
      result += L"##### " + line + L"\n";
      if (s) result += render(*s, line.rfind(L"dump cells", 0) == 0);
      result += L"beeps: " + std::to_wstring(beeps.load()) + L"\n";
    } else if (line.rfind(L"preview-windows", 0) == 0) {  // 台本の先頭の宣言（上で読み済み。ここでは何もしない。知らない行にしない）
    } else if (!line.empty()) {  // 知らない行（綴りの誤り・インデント）を黙って無視しない。回帰の台本の実行器が "##### step-error" を失敗にする（#120）
      result += L"##### step-error\n知らない行: " + line + L"\n";
    }
  }
  auto s = sink.waitFor(seq);
  if (s && s->exit) result += L"##### [exit]\n";
  core.inbox().push(input::Quit{});
  core.join();
  host.stop();
  result += fakes.log;
  fakeproc::handler() = nullptr;
  fakeproc::ptyWrite() = nullptr;
  fakeproc::ptyFeed() = nullptr;
  fakeproc::ptyExit() = nullptr;
  const std::string u8 = wideToUtf8(result);
  core::writeFileAtomic(core::absolutePath(out, cwd), std::vector<unsigned char>(u8.begin(), u8.end()));
  return 0;
}

}  // namespace nem::app
