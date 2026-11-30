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
std::optional<std::wstring> renderPreview(Editor& ed, Buffer& b) {
  std::optional<std::wstring> html;
  try {
    ed.withBuffer(b, [&] { html = ed.modes().previewHTML(b.id, b.allText(), b.directory); });
  } catch (const NemError& e) {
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
  // 編集画面の表（W-31。nem.mac には無い Windows 版の設定項目）
  OptionDecl table;
  table.name = L"markdown-table-display";
  table.type = L"boolean";
  table.def = Value::boolean(true);
  table.scope = OptionScope::Buffer;
  table.doc = L"markdown-mode の編集画面で表の列の位置をそろえて描く（文字の格子。表示だけで本文は変えない。ポイントのある行は元の文字のまま）";
  ed.options().define(std::move(table));
  auto st = std::make_shared<PreviewState>();
  ed.implement(L"preview-buffer", [&ed, st](const CallContext&) -> Value {
    Buffer& b = ed.working();
    const std::optional<std::wstring> html = renderPreview(ed, b);
    if (!html) throw NemError(L"このモードにはプレビューがありません: " + ed.modes().modeInfo(b.id).get(L"major")->s);
    view::PreviewView p;
    p.buffer = b.id;
    p.title = L"Preview: " + b.name;
    p.html = *html;
    p.baseDirectory = b.directory;
    p.changeTick = b.text.version();
    p.showSerial = ++st->showSerial;  // 既にある窓は前に出す
    ed.showPreview(p);
    scheduleFollow(ed, st);
    return Value::boolean(true);
  });
}

}  // namespace nem::core
