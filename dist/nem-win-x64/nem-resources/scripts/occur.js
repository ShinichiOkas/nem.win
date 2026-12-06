// occur --- occur の結果のモード（occur-mode）
// Author: Claude Code
// Version: 1.0
// Package-Requires: nem 0.1
// Keywords: search
//
// Commentary: occur（正規表現に合う行を *Occur* に一覧する。isearch の M-s o もこれを呼ぶ。ad1-commands §6.7）の結果の表示用のモード。
// RET・C-c C-c でその行の一致の場所（元のバッファ）へ移る。キーはコマンドへの割り当てにすぎない（AD-1）ので、ここに宣言する（AD-5）。
// 共通仕様の nem.* だけを使う。どの実装でも同じファイル。
(function () {
  nem.defineMajorMode({
    name: "occur-mode",
    lighter: "Occur",
    parent: "special-mode",
    doc: "occur の結果。RET・C-c C-c でその行の一致の場所へ",
    keys: {
      "RET": "occur-mode-goto-occurrence",
      "C-c C-c": "occur-mode-goto-occurrence"
    }
  });
})();
