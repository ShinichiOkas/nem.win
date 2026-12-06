// faces --- 顔（face）の既定の見た目（明暗のテーマ。色の名前 "@名前" は実装が明暗に合わせて決める）
// Author: Claude Code
// Version: 1.0
// Package-Requires: nem 0.1
// Keywords: faces
//
// Commentary: 顔の既定の値は宣言（データ）で、コアは顔の名前付き登録簿と描画だけを持つ（AD-5 界面 9。docs/spec/ad1-commands.md §5.5 の保留 E の解除）。
// built-in の 2 番目（bindings.js の次）に 1 回だけ評価される。この中の nem.setFace は「既定の宣言」で、利用者の変更ではない
// （customize が「既定」と数える・保存する @faces に含めない）。custom.json の @faces・利用者の init.js の nem.setFace は、この宣言の後に当たるので勝つ。
// 値は docs/spec/generated/modes.md「既定の顔」と同じ。宣言の仕組み（face 機能の版 1.1。nem.features()）を持たない実装では何もしない
// （その実装の顔の表がそのまま効く）。共通仕様の nem.* だけを使う。どの実装でも同じファイル（1 バイトも違わない）。
(function () {
  const f = typeof nem.features === "function" ? nem.features() : null;
  const v = f && typeof f.face === "string" ? f.face.split(".").map(Number) : [0, 0];
  if (!(v[0] > 1 || (v[0] === 1 && v[1] >= 1))) return;

  // 36 件。名前の順（generated/registry.json の faces と同じ順）
  const faces = [
    ["bold", {bold: true}],
    ["bold-italic", {bold: true, italic: true}],
    ["builtin", {fg: 6}],
    ["checkbox", {fg: "@green", bold: true}],
    ["checkbox-done", {fg: "@secondary", strike: true}],
    ["code", {fg: "@pink", bg: "@code-bg"}],
    ["code-block", {bg: "@code-bg"}],
    ["comment", {fg: 8, italic: true}],
    ["constant", {fg: 3}],
    ["error", {fg: 1}],
    ["error-location", {fg: 4, underline: true}],
    ["function-name", {fg: 4}],
    ["heading-1", {fg: "@blue", bold: true, underline: true}],
    ["heading-2", {fg: "@purple", bold: true}],
    ["heading-3", {fg: "@teal", bold: true}],
    ["heading-4", {fg: "@indigo", bold: true}],
    ["hi-blue", {fg: "#000000", bg: "#87cefa"}],  // hi-lock の顔（highlight-regexp。ad1-commands §6.7）
    ["hi-green", {fg: "#000000", bg: "#98fb98"}],
    ["hi-pink", {fg: "#000000", bg: "#ffb6c1"}],
    ["hi-yellow", {fg: "#000000", bg: "#ffff00"}],
    ["hr", {fg: "@tertiary", strike: true}],
    ["italic", {italic: true}],
    ["keyword", {fg: 5}],
    ["link", {fg: "@link", underline: true}],
    ["list-marker", {fg: "@orange", bold: true}],
    ["markup", {fg: "@tertiary"}],
    ["number", {fg: 3}],
    ["preprocessor", {fg: 1}],
    ["quote", {fg: "@secondary", bg: "@quote-bg", italic: true}],
    ["strike", {fg: "@secondary", strike: true}],
    ["string", {fg: 2}],
    ["table", {fg: "@tertiary"}],
    ["type", {fg: 6}],
    ["url", {fg: "@secondary"}],
    ["variable", {fg: 4}],
    ["warning", {fg: "@orange", bold: true}],  // Emacs の warning は橙の太字（S-27。2026-12-03）
  ];
  for (const [name, spec] of faces) nem.setFace(name, spec);
})();
