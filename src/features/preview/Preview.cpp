// preview-buffer の中核の側（features.md §18。Mac の根拠: Sources/NemCore/Modes.swift previewHTML・Sources/nem/Preview.swift）。
// HTML はモードの preview（同梱の markdown.js の mdPage）が作り、写し（Snapshot::previews）に載せる。窓は window/PreviewWindow.cpp。
// 追従: プレビューがある間だけ 250 ms ごとに本文の版を見て、変わっていれば作り直す（打っている間はまとまる）。
#include <memory>

#include "nem/core/Editor.h"

namespace nem::core {
namespace {

struct PreviewState {
  std::uint64_t timer = 0;      // 0 は止まっている
  std::uint64_t showSerial = 0;
};

std::wstring escapeHtml(const std::wstring& s) {
  std::wstring r;
  for (wchar_t c : s) {
    if (c == L'&') r += L"&amp;";
    else if (c == L'<') r += L"&lt;";
    else if (c == L'>') r += L"&gt;";
    else r += c;
  }
  return r;
}

// モードの preview の HTML。列に preview が無ければ nullopt。JS の誤りは <pre> にして出す。
// error が渡されていれば、誤りの文言をそこへ入れる（preview-buffer が呼び手へ誤りとして返すため。S-58）
std::optional<std::wstring> renderPreview(Editor& ed, Buffer& b, std::wstring* error = nullptr) {
  std::optional<std::wstring> html;
  try {
    ed.withBuffer(b, [&] { html = ed.modes().previewHTML(b.id, b.allText(), b.directory); });
  } catch (const NemError& e) {
    if (error) *error = e.message;
    return L"<pre>" + escapeHtml(e.message) + L"</pre>";
  }
  return html;
}

void follow(Editor& ed, const std::shared_ptr<PreviewState>& st);

void scheduleFollow(Editor& ed, const std::shared_ptr<PreviewState>& st) {
  if (st->timer != 0 || ed.previews().empty()) return;
  st->timer = ed.setTimer(std::chrono::milliseconds(250), [&ed, st] {
    st->timer = 0;
    follow(ed, st);
  });
}

void follow(Editor& ed, const std::shared_ptr<PreviewState>& st) {
  const std::vector<view::PreviewView> shown = ed.previews();  // showPreview が並びを書くので写してから回す
  for (const view::PreviewView& p : shown) {
    Buffer* b = ed.buffer(p.buffer);
    if (!b) {
      ed.closePreview(p.buffer);
      continue;
    }
    const std::wstring title = L"Preview: " + b->name;
    if (b->text.version() == p.changeTick && title == p.title && b->directory == p.baseDirectory) continue;
    view::PreviewView next = p;
    next.title = title;
    next.baseDirectory = b->directory;
    next.changeTick = b->text.version();
    const std::optional<std::wstring> html = renderPreview(ed, *b);
    next.html = html ? *html : std::wstring(L"<meta charset=\"utf-8\"><p>このモードにはプレビューがありません</p>");
    ed.showPreview(next);
  }
  scheduleFollow(ed, st);
}

}  // namespace

void registerPreview(Editor& ed) {
  auto st = std::make_shared<PreviewState>();
  ed.implement(L"preview-buffer", [&ed, st](const CallContext&) -> Value {
    Buffer& b = ed.working();
    std::wstring renderError;
    const std::optional<std::wstring> html = renderPreview(ed, b, &renderError);
    if (!html) throw NemError(L"このモードにはプレビューがありません: " + ed.modes().modeInfo(b.id).get(L"major")->s);
    if (!ed.platform.previewWindows) throw NemError(L"未実装: preview-buffer（表示側が無い）");
    view::PreviewView p;
    p.buffer = b.id;
    p.title = L"Preview: " + b.name;
    p.html = *html;
    p.baseDirectory = b.directory;
    p.changeTick = b.text.version();
    p.showSerial = ++st->showSerial;  // 既にある窓は前に出す
    ed.showPreview(p);
    scheduleFollow(ed, st);
    // 誤りは頁（<pre>）にも出したうえで、呼んだコマンドの誤りとして返す（js-api §2.2 の表。コマンドの失敗は誤りとして返る。S-58）
    if (!renderError.empty()) throw NemError(renderError);
    return Value::boolean(true);
  });
}

}  // namespace nem::core
