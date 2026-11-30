// worker の場で B3 の残り: findFile とフック、c-mode のまま c-family.js を読み直す、markdown の preview の中の nem.highlight
(function () {
  const I = nem.__inv;
  nem.addHook("prog-mode-hook", function () { I("seq", "prog-mode-hook"); });
  nem.addHook("c-mode-hook", function () {
    I("seq", "c-mode-hook");
    nem.call("indent-for-tab-command", {});   // フックの中から JS の字下げへ（中核 → JS → 中核 → JS の 2 段）
    I("seq", "c-mode-hook-end");
  });
  nem.addHook("after-change-major-mode-hook", function () { I("seq", "after-change-major-mode-hook"); });
  nem.addHook("find-file-hook", function () { I("seq", "find-file-hook"); });
  I("later", "file", "c-family.js");
  I("later", "file", "markdown.js");
  const open = nem.__reg(function () { I("gap"); I("seq", "findFile-start"); nem.findFile("proto-sample.c"); I("seq", "findFile-end"); });
  const rep = nem.__reg(function () {
    nem.message("B3 findFile seq=" + I("seqdump") + " | gap=" + I("gap"));
    nem.message("B3 findFile calls=" + JSON.stringify(I("callLog")));
  });
  I("later", "run", String(open));
  I("later", "run", String(rep));
  // c-mode のバッファを開いたまま c-family.js を読み直す
  I("later", "file", "c-family.js");
  const rep2 = nem.__reg(function () {
    nem.message("B3 reload seq=" + I("seqdump") + " | gap=" + I("gap"));
    nem.message("B3 reload calls=" + JSON.stringify(I("callLog")));
  });
  I("later", "run", String(rep2));
  I("later", "preview", "# Title\n\ntext\n\n```c\nint main() { return 1 < 2; }\n```\n");
  const rep3 = nem.__reg(function () { nem.message("B3 preview calls=" + JSON.stringify(I("callLog"))); });
  I("later", "run", String(rep3));
  I("later", "quit", "");
})();
