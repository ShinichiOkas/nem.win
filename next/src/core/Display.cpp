// 長い行の見せ方と行番号（W-32・docs/proposal-wrap-linenumbers.md）。nem.mac には無い（名前と振る舞いは GNU Emacs の流儀）。
#include "Display.h"

#include <algorithm>
#include <cmath>

namespace nem::core {

namespace {

// 全角（東アジアの幅の広い字と絵文字）
bool isWideChar(char32_t c) {
  return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0x303E) || (c >= 0x3041 && c <= 0x33FF) ||
         (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xA000 && c <= 0xA4CF) ||
         (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) ||
         (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1F64F) ||
         (c >= 0x1F900 && c <= 0x1F9FF) || (c >= 0x20000 && c <= 0x3FFFD);
}

// 位置 col に置く字の幅（桁）。タブは次のタブの位置まで
float charColumns(const std::wstring& text, std::size_t u, float col, int tabWidth, float wide) {
  if (u >= text.size()) return 1.0f;
  char32_t c = text[u];
  if (c == L'\t') {
    const float tw = static_cast<float>(std::max(1, tabWidth));
    return (std::floor(col / tw + 0.001f) + 1.0f) * tw - col;
  }
  if (c >= 0xD800 && c <= 0xDBFF && u + 1 < text.size()) c = 0x10000 + ((c - 0xD800) << 10) + (text[u + 1] - 0xDC00);
  return isWideChar(c) ? wide : 1.0f;
}

// 正なら入れる・0 以下なら切る・省くと反転（options-modes.md のマイナーモードのコマンドと同じ読み方）
bool wanted(const CallContext& c, bool now) { return c.has(L"arg") ? c.integer(L"arg") > 0 : !now; }

}  // namespace

std::vector<std::uint32_t> graphemeOffsets(const Buffer& b, LineNo line) {
  const Pos ls = b.text.lineStart(line), le = b.text.lineEnd(line);
  const U16 u0 = b.text.toU16(ls);
  std::vector<std::uint32_t> r;
  r.reserve(static_cast<std::size_t>(le - ls + 1));
  for (Pos p = ls; p <= le; ++p) r.push_back(static_cast<std::uint32_t>(b.text.toU16(p) - u0));
  return r;
}

std::vector<Pos> wrapStarts(const std::wstring& text, const std::vector<std::uint32_t>& offsets, int columns, int tabWidth,
                            float wideColumns) {
  std::vector<Pos> starts{0};
  if (columns <= 0 || offsets.empty()) return starts;
  const float limit = static_cast<float>(columns) + 0.001f;
  float col = 0;
  const Pos n = static_cast<Pos>(offsets.size()) - 1;
  for (Pos g = 0; g < n; ++g) {
    const std::size_t u = offsets[static_cast<std::size_t>(g)];
    float w = charColumns(text, u, col, tabWidth, wideColumns);
    if (col + w > limit && g > starts.back()) {
      starts.push_back(g);
      col = 0;
      w = charColumns(text, u, col, tabWidth, wideColumns);
    }
    col += w;
  }
  return starts;
}

std::vector<Pos> wrapStarts(const Buffer& b, LineNo line, const Window& w) {
  if (w.wrapColumns <= 0) return {0};
  const std::wstring text = b.text.lineText(line);
  // 桁に収まることが字の数から分かる行は、書記素を数えない
  if (text.find(L'\t') == std::wstring::npos && static_cast<float>(text.size()) * std::max(1.0f, w.wideColumns) <= static_cast<float>(w.wrapColumns))
    return {0};
  return wrapStarts(text, graphemeOffsets(b, line), w.wrapColumns, w.tabWidth, w.wideColumns);
}

int subOfColumn(const std::vector<Pos>& starts, Pos column) {
  const auto it = std::upper_bound(starts.begin(), starts.end(), column);
  return static_cast<int>(it - starts.begin()) - 1;
}

VisualRow rowOfPoint(const Buffer& b, Pos point, const Window& w) {
  const LineNo line = b.text.lineOf(point);
  return {line, subOfColumn(wrapStarts(b, line, w), point - b.text.lineStart(line))};
}

VisualRow moveRows(const Buffer& b, VisualRow from, long long delta, const Window& w) {
  const LineNo total = b.text.lineCount();
  from.line = std::clamp<LineNo>(from.line, 0, std::max<LineNo>(0, total - 1));
  int count = static_cast<int>(wrapStarts(b, from.line, w).size());
  from.sub = std::clamp(from.sub, 0, count - 1);
  for (; delta > 0; --delta) {
    if (from.sub + 1 < count) {
      ++from.sub;
    } else if (from.line + 1 < total) {
      ++from.line;
      from.sub = 0;
      count = static_cast<int>(wrapStarts(b, from.line, w).size());
    } else {
      break;
    }
  }
  for (; delta < 0; ++delta) {
    if (from.sub > 0) {
      --from.sub;
    } else if (from.line > 0) {
      --from.line;
      from.sub = static_cast<int>(wrapStarts(b, from.line, w).size()) - 1;
    } else {
      break;
    }
  }
  return from;
}

VisualRow windowTopRow(const Window& w) { return {w.top, w.topSubLine == w.top ? w.topSub : 0}; }

void setWindowTopRow(Window& w, VisualRow row) {
  w.top = row.line;
  w.topSubLine = row.line;
  w.topSub = row.sub;
}

Pos scrollWrapped(const Buffer& b, Window& w, Pos point, long long delta) {
  const VisualRow top = moveRows(b, windowTopRow(w), delta, w);
  setWindowTopRow(w, top);
  const VisualRow at = rowOfPoint(b, point, w);
  const VisualRow bottom = moveRows(b, top, w.bodyRows() - 1, w);
  const VisualRow* to = at < top ? &top : (bottom < at ? &bottom : nullptr);
  if (!to) return point;
  return b.text.lineStart(to->line) + wrapStarts(b, to->line, w)[static_cast<std::size_t>(to->sub)];
}

long long displayColumns(const std::wstring& text, int tabWidth) {
  float col = 0;
  for (std::size_t u = 0; u < text.size(); ++u) {
    if (text[u] >= 0xDC00 && text[u] <= 0xDFFF) continue;
    col += charColumns(text, u, col, tabWidth, 2.0f);
  }
  return static_cast<long long>(std::ceil(col));
}

void registerDisplayCommands(Editor& ed) {
  Editor* e = &ed;
  ed.commands().define(
      L"display-line-numbers-mode", L"行番号の表示を入れる・切る（全部のバッファ）",
      {Param::optional(L"arg", L"integer", L"正なら入れる・0 以下なら切る・省くと反転")}, L"string", true,
      [e](const CallContext& c) -> Value {
        const BufferId b = e->working().id;
        const Value now = e->options().value(L"display-line-numbers", b);
        const bool on = wanted(c, now.isBool() && now.b);
        // 全部のバッファに効かせる（fundamental-mode の段）。このバッファだけの値があれば消して、全体の値に従わせる
        e->options().clearLocal(L"display-line-numbers", b);
        e->options().setOption(L"display-line-numbers", Value::boolean(on), false, b);
        const std::wstring text = std::wstring(L"Display-Line-Numbers mode ") + (on ? L"enabled" : L"disabled");
        e->message(text);
        return Value::string(text);
      });
  ed.commands().define(
      L"toggle-truncate-lines", L"このバッファの長い行を、横に送る（切り詰める）か画面の幅で折り返すかを切り替える",
      {Param::optional(L"arg", L"integer", L"正なら横に送る・0 以下なら折り返す・省くと反転")}, L"string", true,
      [e](const CallContext& c) -> Value {
        const BufferId b = e->working().id;
        const Value now = e->options().value(L"truncate-lines", b);
        const bool on = wanted(c, !now.isBool() || now.b);
        e->options().setOption(L"truncate-lines", Value::boolean(on), true, b);
        const std::wstring text = std::wstring(L"Truncate long lines ") + (on ? L"enabled" : L"disabled");
        e->message(text);
        return Value::string(text);
      });
}

}  // namespace nem::core
