// 窓・OS の事象が呼ぶコマンド（AD-1・ad1-commands §8.1）。窓の層（Shell・OS 連携・マウス）は事象を名前付きコマンドに引いて呼ぶだけで、
// バッファ・窓・領域を直接変えない。本体はここ。引数の宣言と doc は registry.json（docs/spec/generated）で登録済み。
#include "nem/core/Editor.h"

namespace nem::core {

void registerEventCommands(Editor& ed) {
  Editor* e = &ed;

  // メニューの共有（領域の文字を OS の共有の画面へ）。範囲が無ければ知らせる
  ed.implement(L"share-region", [e](const CallContext&) {
    Buffer& b = e->working();
    std::optional<std::pair<Pos, Pos>> region;
    if (b.markActive) region = b.region();
    if (!region || region->first >= region->second) {
      e->message(L"共有する範囲がありません（C-SPC で選ぶ）");
      return Value::null();
    }
    if (e->platform.shareText) e->platform.shareText(e->currentFrame().id, b.name, b.substring(region->first, region->second));
    return Value::null();
  });

  // 領域の中を左ボタンで押して引いた: 領域の文字を OS のドラッグで外へ出す
  ed.implement(L"drag-region", [e](const CallContext&) {
    Buffer& b = e->working();
    std::optional<std::pair<Pos, Pos>> region;
    if (b.markActive) region = b.region();
    if (region && region->first < region->second && e->platform.dragText)
      e->platform.dragText(e->currentFrame().id, b.substring(region->first, region->second));
    return Value::null();
  });
}

}  // namespace nem::core
