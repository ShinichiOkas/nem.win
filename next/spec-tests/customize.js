// options-modes §1.7（期待は Customize.swift・nem-selftest「customize」）
(function () {
  const call = TT.call, eq = TT.eq, ok = TT.ok;
  const text = function () { return nem.bufferString(); };
  const line = function () { return nem.lineText(nem.currentLine()); };
  const echo = TT.echo;
  function gotoItem(prefix) {
    for (let i = 0; i < nem.lineCount(); i++) {
      if (nem.lineText(i).indexOf(prefix) === 0) { nem.gotoChar(nem.lineStart(i) + 2); return true; }
    }
    return false;
  }
  function cols(s) { let n = 0; for (const ch of s) n += ch.codePointAt(0) >= 0x1100 ? 2 : 1; return n; }

  nem.call("customize");
  eq("buffer name and mode", [nem.bufferName(), call("mode-info").major, call("mode-info").lighter], ["*Customize*", "customize-mode", "Custom"]);
  eq("line 1", nem.lineText(0), "Customize  RET 変える（t/nil は切り替え）・C-c C-c 保存・r 既定に戻す・n/p 次・前・g 読み直し・q 閉じる");
  ok("line 2", nem.lineText(1).indexOf("保存先: ") === 0, nem.lineText(1));
  ok("read-only", call("insert", {text: "x"}) === "ERR Buffer is read-only: *Customize*");
  eq("cursor on first item col 2", [nem.point() - nem.lineStart(nem.currentLine()), line().indexOf("  ai-max-steps: 40")], [2, 0]);
  const all = text().split("\n");
  const groups = all.filter(function (l) { return l.indexOf("■ ") === 0 && l.indexOf("■ faces") !== 0; }).map(function (l) { return l.slice(2); });
  eq("groups sorted", groups, groups.slice().sort());
  ok("faces header", all.indexOf("■ faces（顔: 色付けの色。例: fg=#c03030 bold・4 italic・default）") > 0, groups);
  const tw = all.filter(function (l) { return l.indexOf("  tab-width: ") === 0; })[0];
  eq("item line padded to 48 cols", [cols(tw.slice(0, tw.indexOf("["))), tw.slice(tw.indexOf("["))], [48, "[既定]"]);
  const ff = all.filter(function (l) { return l.indexOf("  font-family: ") === 0; })[0];
  ok("string shown as JSON", ff.indexOf("  font-family: \"\" ") === 0, ff);
  ok("doc line", all.indexOf("      タブ文字の幅（桁数）（integer・バッファごとに上書きできる）") > 0);
  const kw = all.filter(function (l) { return l.indexOf("  keyword: ") === 0; })[0];
  eq("face line", kw.replace(/ +\[/, " ["), "  keyword: サンプル Sample 123  fg=5 [既定]");

  // n / p / TAB / backtab
  gotoItem("  tab-width: ");
  nem.keys("p");
  const before = line();
  nem.keys("n");
  eq("p then n", [line().indexOf("  tab-width: "), before.indexOf("  ")], [0, 0]);
  nem.gotoChar(nem.lineStart(0));
  nem.keys("p");
  eq("first item", echo(), "最初の項目です");
  nem.gotoChar(call("buffer-info").size);
  nem.keys("n");
  eq("last item", echo(), "最後の項目です");
  nem.gotoChar(0); nem.keys("RET");
  eq("RET outside item", echo(), "項目の行で使います");
  nem.keys("r");
  eq("r outside item", echo(), "項目の行で使います");

  // 真偽はその場で反転（説明の行からも）
  gotoItem("  indent-tabs-mode: ");
  nem.keys("RET");
  eq("bool toggled", [nem.getOption("indent-tabs-mode"), line().indexOf("  indent-tabs-mode: t "), line().slice(line().indexOf("["))], [true, 0, "[変更（未保存）]"]);
  eq("point kept", nem.point() - nem.lineStart(nem.currentLine()), 2);
  nem.gotoChar(nem.lineStart(nem.currentLine() + 1) + 6);
  nem.keys("RET");
  eq("RET on doc line", nem.getOption("indent-tabs-mode"), false);

  // 整数: 初期値は今の全体の値
  gotoItem("  tab-width: ");
  nem.keys("RET");
  eq("initial value", nem.bufferString(), "8");
  nem.keys("DEL"); nem.insert("4"); nem.keys("RET");
  eq("set integer", [nem.getOption("tab-width"), echo()], [4, "tab-width = 4（C-c C-c で保存）"]);
  gotoItem("  tab-width: ");
  ok("rerendered", line().indexOf("  tab-width: 4 ") === 0 && line().indexOf("[変更（未保存）]") > 0, line());
  nem.keys("r");
  eq("reset", [nem.getOption("tab-width"), echo()], [8, "既定に戻しました（C-c C-c で保存）"]);
  gotoItem("  tab-width: ");
  eq("reset state", line().slice(line().indexOf("[")), "[既定]");

  // 文字列は初期値がそのまま
  gotoItem("  grep-command: ");
  nem.keys("RET");
  eq("string initial raw", nem.bufferString().indexOf("\""), -1);
  nem.keys("C-g");

  // 顔
  gotoItem("  keyword: ");
  nem.keys("RET");
  eq("face initial", nem.bufferString(), "fg=5");
  nem.keys("C-a C-k"); nem.insert("fg=#c03030 bold"); nem.keys("RET");
  eq("face set echo", echo(), "keyword を変えました（C-c C-c で保存）");
  gotoItem("  keyword: ");
  eq("face line after", line().replace(/ +\[/, " ["), "  keyword: サンプル Sample 123  fg=#c03030 bold [変更（未保存）]");
  const faceInput = function (s) { gotoItem("  keyword: "); nem.keys("RET"); nem.keys("C-a C-k"); nem.insert(s); nem.keys("RET"); gotoItem("  keyword: "); return line().replace(/ +\[.*$/, "").replace("  keyword: サンプル Sample 123  ", ""); };
  eq("face words", faceInput("4 italic bg=@code-bg underline strike"), "fg=4 bg=@code-bg italic underline strike");
  eq("face default resets", faceInput("bold default"), "default");
  gotoItem("  keyword: "); nem.keys("RET"); nem.keys("C-a C-k"); nem.insert("fg=nocolor"); nem.keys("RET");
  eq("bad color", echo(), "色が読めません: fg=nocolor（0〜255・#rrggbb・@link などのシステムの色）");
  gotoItem("  keyword: "); nem.keys("r");
  gotoItem("  keyword: ");
  eq("face reset", line().replace(/ +\[/, " ["), "  keyword: サンプル Sample 123  fg=5 [既定]");

  // 開いている全部の customize を描き直す
  nem.call("customize-group", {group: "editing"});
  eq("group buffer", nem.bufferName(), "*Customize Group: editing*");
  ok("group content", text().indexOf("■ editing") > 0 && text().indexOf("■ faces") < 0 && text().indexOf("■ display") < 0, text().slice(0, 300));
  nem.setOption("fill-column", 60);
  nem.call("switch-to-buffer", {name: "*Customize*"});
  nem.keys("g");
  gotoItem("  fill-column: ");
  ok("g refreshes", line().indexOf("  fill-column: 60 ") === 0, line());
  nem.call("customize-group", {group: "faces"});
  ok("faces group only", text().indexOf("■ faces") > 0 && text().indexOf("■ editing") < 0, text().slice(0, 300));
  nem.call("customize-option", {name: "tab-width"});
  eq("option buffer", nem.bufferName(), "*Customize Option: tab-width*");
  ok("only one option", text().indexOf("  tab-width: ") > 0 && text().indexOf("  fill-column: ") < 0 && text().indexOf("■ faces") < 0, text());
  eq("customize-option unknown", call("customize-option", {name: "zz"}), "ERR 設定項目がありません: zz");
  nem.keys("q");
  ok("q quits", nem.bufferName() !== "*Customize Option: tab-width*", nem.bufferName());
  TT.buffer("plain");
  eq("not customize", call("customize-set"), "ERR *Customize* のバッファではありません");
  eq("not customize next", call("customize-next"), "ERR *Customize* のバッファではありません");
  // 対話の補完は英字入力・一致必須（customize-group）
  nem.runCommand("customize-group"); nem.insert("disp"); nem.keys("TAB RET");
  eq("group completion", nem.bufferName(), "*Customize Group: display*");

  // §2.6 special-mode の共通キー
  nem.setBufferText("*sp*", Array(100).join("line\n"));
  nem.call("switch-to-buffer", {name: "*sp*"}); call("special-mode");
  nem.keys(">"); eq("> end", nem.point(), call("buffer-info").size);
  nem.keys("<"); eq("< begin", nem.point(), 0);
  nem.keys("SPC"); ok("SPC scrolls", nem.currentLine() > 5, nem.currentLine());
  nem.keys("DEL"); ok("DEL scrolls back", nem.currentLine() < 20, nem.currentLine());
  nem.keys("h");
  nem.call("switch-to-buffer", {name: "*Help*"});
  ok("h describes", text().indexOf("メジャーモード: special-mode（Special）") === 0, text().slice(0, 100));
  nem.call("switch-to-buffer", {name: "*sp*"});
  nem.keys("q");
  ok("q buries", nem.bufferName() !== "*sp*", nem.bufferName());
  eq("q keeps the buffer", call("buffer-lines", {buffer: "*sp*"}).indexOf("ERR"), -1);

  // §2.8 preview・comment のエラー
  TT.buffer("nopreview"); call("text-mode");
  eq("no preview", call("preview-buffer"), "ERR このモードにはプレビューがありません: text-mode");
  eq("no comment syntax", call("comment-line"), "ERR このモードにはコメントの書き方がありません");
  // blockComment だけのモード
  nem.defineMajorMode({name: "blk-mode", syntax: {blockComment: ["<!--", "-->"]}});
  TT.buffer("blk", "a\nb\n"); call("blk-mode");
  nem.keys("C-x C-;");
  eq("block comment wraps", nem.lineText(0), "<!-- a -->");
  nem.gotoChar(0); nem.keys("C-x C-;");
  eq("block comment unwraps", nem.lineText(0), "a");
  // 領域の字下げの浅い桁に入れ、全部コメントなら外す。空の行は飛ばす
  TT.buffer("reg.c", "  a\n\n    b\n"); call("c-mode");
  nem.call("set-mark", {position: 0}); nem.gotoChar(call("buffer-info").size - 1); nem.keys("M-;");
  eq("region comment", nem.bufferString(), "  // a\n\n  //   b\n");
  nem.call("set-mark", {position: 0}); nem.gotoChar(call("buffer-info").size - 1); nem.keys("M-;");
  eq("region uncomment", nem.bufferString(), "  a\n\n    b\n");

  // mode-info の minor の並び: バッファごと（入れた順）→ 全体 → 導出
  TT.buffer("order");
  nem.defineMinorMode({name: "o-global-mode", lighter: "OG", global: true});
  nem.defineMinorMode({name: "z-local-mode", lighter: "Z"});
  nem.defineMinorMode({name: "a-local-mode", lighter: "A"});
  call("o-global-mode"); call("z-local-mode"); call("a-local-mode"); call("read-only-mode", {arg: 1});
  eq("mode-info order", call("mode-info"), {major: "fundamental-mode", lighter: "Fundamental Z A OG", minor: ["z-local-mode", "a-local-mode", "o-global-mode", "read-only-mode"]});
  call("o-global-mode", {arg: 0}); call("read-only-mode", {arg: 0});

  // §2.2 キーマップは子が先・electric は和集合・options は子が上書き
  nem.defineMajorMode({name: "par-mode", keys: {"C-c a": "end-of-buffer", "C-c b": "end-of-buffer"}, electric: "}", options: {"tab-width": 3, "fill-column": 20},
                       indent: function () { return 2; }});
  nem.defineMajorMode({name: "kid-mode", parent: "par-mode", keys: {"C-c b": "beginning-of-buffer"}, electric: ")", options: {"tab-width": 5}});
  TT.buffer("kid", "xy"); call("kid-mode");
  nem.gotoChar(1); nem.keys("C-c a"); const a = nem.point(); nem.keys("C-c b");
  eq("key inheritance", [a, nem.point(), nem.getOption("tab-width"), nem.getOption("fill-column")], [2, 0, 5, 20]);
  nem.gotoChar(2); nem.insert(")");
  eq("child electric with parent indent", nem.bufferString(), "  xy)");
  nem.gotoChar(call("buffer-info").size); nem.insert("}");
  eq("parent electric", nem.bufferString(), "  xy)}");
})();
