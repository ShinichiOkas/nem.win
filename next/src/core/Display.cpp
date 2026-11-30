// 長い行の見せ方と行番号（W-32・docs/proposal-wrap-linenumbers.md）。nem.mac には無い（名前と振る舞いは GNU Emacs の流儀）。
#include "nem/core/Editor.h"

namespace nem::core {

namespace {

// 正なら入れる・0 以下なら切る・省くと反転（options-modes.md のマイナーモードのコマンドと同じ読み方）
bool wanted(const CallContext& c, bool now) { return c.has(L"arg") ? c.integer(L"arg") > 0 : !now; }

}  // namespace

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
}

}  // namespace nem::core
