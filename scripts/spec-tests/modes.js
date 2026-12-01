// options-modes §2（期待は Modes.swift・ModeBasics.swift・nem-selftest「モード」）
(function () {
  const call = TT.call;
  const mode = function () { return nem.call("mode-info"); };
  function open(name, text) { nem.call("create-file", {path: name, text: text || ""}); }

  // §2.4 ファイル名からの選択（ICU・大文字小文字を区別しない）
  const byName = {"a.c": "c-mode", "Main.JAVA": "java-mode", "x.txt": "text-mode", "x.zzz": "fundamental-mode", "README.md": "markdown-mode",
                  "b.tsx": "js-mode", "h.hpp": "c++-mode", "s.swift": "swift-mode"};
  for (const f of Object.keys(byName)) { open(f); TT.eq("auto mode " + f, mode().major, byName[f]); }
  // ICU の後読み・Unicode が使える。読めない正規表現は定義の誤り
  nem.defineMajorMode({name: "icu-mode", filePatterns: ["(?<=\\.)icu$"]});
  open("a.icu");
  TT.eq("icu lookbehind pattern", mode().major, "icu-mode");
  TT.eq("bad file pattern", TT.err(function () { nem.defineMajorMode({name: "badfp-mode", filePatterns: ["("]}); }),
        "Error: badfp-mode: ファイル名の正規表現が読めません: (");
  TT.eq("bad file pattern not defined", call("badfp-mode"), "ERR badfp-mode は定義されていません");
  // 後から登録した方が勝つ。定義し直すと古い規則を除く
  nem.defineMajorMode({name: "my-c-mode", lighter: "MyC", parent: "c-mode", extensions: [".c"]});
  open("b.c");
  TT.eq("later rule wins", mode().major, "my-c-mode");
  nem.defineMajorMode({name: "my-c-mode", lighter: "MyC", parent: "c-mode", extensions: ["myc"]});
  open("c.c");
  TT.eq("redefine removes old rule", mode().major, "c-mode");

  // §2.1 親・名前
  TT.eq("parent missing", TT.err(function () { nem.defineMajorMode({name: "orphan-mode", parent: "nope-mode"}); }),
        "Error: orphan-mode: 親のモードがありません: nope-mode");
  TT.eq("name missing", TT.err(function () { nem.defineMajorMode({lighter: "x"}); }), "Error: defineMajorMode: name が要ります");
  TT.eq("minor name missing", TT.err(function () { nem.defineMinorMode({lighter: "x"}); }), "Error: defineMinorMode: name が要ります");
  const cmd = nem.commands().filter(function (c) { return c.name === "my-c-mode"; })[0];
  TT.eq("mode command doc", cmd && cmd.description, "MyC モードにする。");

  // §2.3 手順・§2.5 フック
  const ran = [];
  ["fundamental-mode-hook", "prog-mode-hook", "c-mode-hook", "js-mode-hook", "after-change-major-mode-hook"].forEach(function (h) {
    nem.addHook(h, "order", function (b) { ran.push(h.replace("-mode-hook", "") + ":" + b); });
  });
  open("o.js");
  TT.eq("hook order", ran.slice(), ["fundamental:o.js", "prog:o.js", "c:o.js", "js:o.js", "after-change-major:o.js"]);
  TT.eq("js options", [nem.getOption("c-basic-offset"), nem.getOption("tab-width"), nem.getOption("indent-tabs-mode")], [2, 4, false]);
  nem.call("set-option", {name: "tab-width", value: 3, local: true});
  call("fundamental-mode");
  TT.eq("mode change resets locals", nem.getOption("tab-width"), 8);
  ["fundamental-mode-hook", "prog-mode-hook", "c-mode-hook", "js-mode-hook", "after-change-major-mode-hook"].forEach(function (h) { nem.removeHook(h, "order"); });

  // find-file-hook は新しいバッファだけ・モードのフックの後。開いたバッファが「いまのバッファ」。(New file) は最後
  const seq = [];
  nem.addHook("c-mode-hook", "s", function () { seq.push("mode:" + nem.bufferName()); });
  nem.addHook("find-file-hook", "s", function (b) { seq.push("find:" + b + ":" + nem.bufferName()); nem.message("from hook"); });
  nem.findFile("fresh.c");
  TT.eq("find-file order", seq.slice(), ["mode:fresh.c", "find:fresh.c:fresh.c"]);
  TT.eq("new file message comes after hooks", TT.echo(), "(New file)");
  seq.length = 0;
  nem.findFile("fresh.c");
  TT.eq("no hooks for existing buffer", seq.slice(), []);
  nem.removeHook("c-mode-hook", "s"); nem.removeHook("find-file-hook", "s");

  // after-save-hook は Wrote の後
  nem.addHook("after-save-hook", "a", function (b) { nem.message("saved " + b + " after " + TT.echo().slice(0, 5)); });
  nem.insert("x");
  nem.call("save-buffer");
  TT.eq("after-save-hook", TT.echo(), "saved fresh.c after Wrote");
  nem.removeHook("after-save-hook", "a");

  // 同じ id は置き換える・誤りのフックは外す
  let n = 0, m = 0;
  nem.addHook("c-mode-hook", "t", function () { n += 100; });
  nem.addHook("c-mode-hook", "t", function () { n++; });
  nem.addHook("c-mode-hook", "bad", function () { throw new Error("boom"); });
  nem.addHook("c-mode-hook", "after-bad", function () { m++; });
  TT.buffer("hooks.c");
  nem.message("");
  call("c-mode");
  TT.eq("hook replaced by id", n, 1);
  TT.eq("later hooks still run", m, 1);
  TT.eq("failing hook reported", TT.echo(), "c-mode-hook のフック bad を外しました: JS error: Error: boom");
  nem.message("");
  call("c-mode");
  TT.eq("failing hook removed", [n, m, TT.echo()], [2, 2, ""]);
  nem.removeHook("c-mode-hook", "t"); nem.removeHook("c-mode-hook", "after-bad"); nem.removeHook("c-mode-hook", "nothing");

  // §2.3.1 options の型と範囲
  TT.eq("option type", TT.err(function () { nem.defineMajorMode({name: "bad-opt-mode", options: {"tab-width": "4"}}); }),
        "Error: bad-opt-mode: 設定 tab-width の値 \"4\" は integer ではありません");
  TT.eq("global option", TT.err(function () { nem.defineMajorMode({name: "bad-opt2-mode", options: {"font-size": 14}}); }),
        "Error: bad-opt2-mode: 設定 font-size は全体の項目なので、モードの既定にできません");
  // 後で宣言する項目も覚えている（入るときに入れる）
  nem.defineMajorMode({name: "late-mode", options: {"late-opt": 5, "never-declared": 1}});
  nem.defineOption({name: "late-opt", type: "integer", default: 1, scope: "buffer"});
  TT.buffer("late");
  call("late-mode");
  TT.eq("option declared after mode", nem.getOption("late-opt"), 5);
  nem.defineMajorMode({name: "late2-mode", options: {"late-opt2": "x"}});
  nem.defineOption({name: "late-opt2", type: "integer", default: 1, scope: "buffer"});
  nem.message("");
  TT.eq("type mismatch found at entry", call("late2-mode"), "ERR late2-mode: 設定 late-opt2 の値 \"x\" は integer ではありません");
  TT.eq("buffer unchanged", [mode().major, nem.getOption("late-opt")], ["late-mode", 5]);

  // 同じ名前の定義し直しは、そのモードのバッファに当て直す
  nem.defineMajorMode({name: "late-mode", lighter: "L2", options: {"late-opt": 9}});
  TT.eq("redefine reapplies", [mode().lighter, nem.getOption("late-opt")], ["L2", 9]);

  // §2.3 6 読み取り専用
  TT.buffer("ro");
  call("special-mode");
  TT.eq("special is read-only", call("insert", {text: "a"}), "ERR Buffer is read-only: ro");
  call("text-mode");
  TT.eq("leaving special clears read-only", call("insert", {text: "a"}), 1);
  call("read-only-mode", {arg: 1});
  TT.eq("read-only-mode echo", TT.echo(), "Buffer is read-only");
  call("special-mode"); call("text-mode");
  TT.eq("user read-only stays", call("insert", {text: "b"}), "ERR Buffer is read-only: ro");
  nem.message("");
  nem.insert("z");
  TT.eq("nem.insert read-only is echo only", [TT.echo(), nem.bufferString()], ["Buffer is read-only: ro", "a"]);
  call("read-only-mode", {arg: 0});
  TT.eq("writable echo", TT.echo(), "Buffer is writable");

  // §2.7 マイナーモード
  const toggles = [];
  nem.defineMinorMode({name: "demo-mode", lighter: "Demo", doc: "例", keys: {"C-c d": "end-of-buffer"},
                       toggled: function (on) { toggles.push(on); }});
  let hooks = 0;
  nem.addHook("demo-mode-hook", "h", function () { hooks++; });
  TT.buffer("minor", "12345");
  TT.eq("minor returns null", nem.call("demo-mode"), null);
  TT.eq("minor enabled echo", TT.echo(), "demo-mode enabled");
  TT.eq("mode-info minor", mode(), {major: "fundamental-mode", lighter: "Fundamental Demo", minor: ["demo-mode"]});
  nem.keys("C-c d");
  TT.eq("minor key", nem.point(), 5);
  nem.call("demo-mode", {arg: 1});
  TT.eq("already on does nothing", [toggles.slice(), hooks], [[true], 1]);
  nem.call("demo-mode", {arg: 0});
  TT.eq("minor off", [toggles.slice(), hooks, TT.echo()], [[true, false], 2, "demo-mode disabled"]);
  nem.defineMinorMode({name: "say-mode", toggled: function (on) { nem.message("say " + on); }});
  nem.call("say-mode");
  TT.eq("toggled message stays", TT.echo(), "say true");
  nem.runCommand("say-mode");
  TT.eq("toggled message stays interactive", TT.echo(), "say false");
  nem.runCommand("demo-mode");
  TT.eq("interactive enabled echo", TT.echo(), "demo-mode enabled");
  nem.runCommand("demo-mode");
  // toggled の誤りは入り切りを戻し、フックを走らせない
  let fh = 0;
  nem.defineMinorMode({name: "fail-mode", lighter: "F", toggled: function () { throw new Error("no"); }});
  nem.addHook("fail-mode-hook", "h", function () { fh++; });
  TT.eq("toggled error", call("fail-mode"), "ERR JS error: Error: no");
  TT.eq("toggled error rolled back", [mode().minor, fh], [[], 0]);
  const mc = nem.commands().filter(function (c) { return c.name === "demo-mode"; })[0];
  TT.eq("minor command schema", mc, {name: "demo-mode",
        description: "Demo を入り切りする（arg: 1 で入れる、0 で切る、省略で反転）。例",
        input_schema: {type: "object", properties: {arg: {type: "integer", description: "1 で入れる、0 で切る"}}, required: []}});
  // 全体のマイナーモード
  nem.defineMinorMode({name: "demo-global-mode", lighter: "G", global: true, keys: {"C-c g": "end-of-buffer"}});
  nem.call("demo-global-mode");
  TT.buffer("other-g", "123");
  nem.keys("C-c g");
  TT.eq("global minor", [nem.point(), mode().minor], [3, ["demo-global-mode"]]);
  nem.call("demo-global-mode", {arg: -1});
  TT.eq("global minor off", mode().minor, []);
  TT.eq("minor keys error", TT.err(function () { nem.defineMinorMode({name: "bad-minor", keys: {"C-c b": null}}); }),
        "Error: bad-minor: keys の値はコマンド名（文字列）: C-c b = null");
  TT.eq("major keys error", TT.err(function () { nem.defineMajorMode({name: "bad-keys-mode", keys: {"C-c a": "forward-char", "C-c b": 3}}); }),
        "Error: bad-keys-mode: keys の値はコマンド名（文字列）: C-c b = 3");
  TT.eq("keys not object", TT.err(function () { nem.defineMajorMode({name: "bad-keys2-mode", keys: [1]}); }),
        "Error: bad-keys2-mode: keys はオブジェクト（キー → コマンド名）");
  TT.eq("bad keyword", TT.err(function () { nem.defineMajorMode({name: "bad-kw-mode", syntax: {keywords: {keyword: ["if", 3]}}}); }),
        "Error: bad-kw-mode: keywords の語は文字列: keyword の 3");
  TT.eq("bad keyword list", TT.err(function () { nem.defineMajorMode({name: "bad-kw2-mode", syntax: {keywords: {keyword: "if"}}}); }),
        "Error: bad-kw2-mode: keywords の値は語（文字列）の配列: keyword");
  TT.ok("bad regex", TT.err(function () { nem.defineMajorMode({name: "bad-syn", syntax: {patterns: [{match: "(", face: "x"}]}}); })
        .indexOf("Error: bad-syn: 正規表現が読めません: ") === 0);
  // §4.1 electricWhen の誤り（鍵が 1 文字でない・正規表現が読めない）
  TT.eq("electricWhen two-char key", TT.err(function () { nem.defineMajorMode({name: "bad-ew-mode", electricWhen: {"ab": "x"}}); }),
        "Error: bad-ew-mode: electricWhen は {1 文字: 正規表現}（ab）");
  TT.eq("electricWhen unreadable regex", TT.err(function () { nem.defineMajorMode({name: "bad-ew2-mode", electricWhen: {":": "("}}); }),
        "Error: bad-ew2-mode: electricWhen は {1 文字: 正規表現}（:）");
  TT.eq("preview not a function is ignored", TT.err(function () { nem.defineMajorMode({name: "strpv-mode", preview: "x"}); }), "no error");

  // §2.9 字下げ
  nem.defineMajorMode({name: "broken-mode", lighter: "B", indent: function () { throw new Error("x"); }});
  TT.buffer("broken", "");
  call("broken-mode");
  nem.keys("TAB");
  TT.eq("indent error falls back to tab", [nem.bufferString(), TT.echo()], ["\t", "indent: JS error: Error: x"]);
  nem.defineMajorMode({name: "ind-mode", indent: function (line) { return line * 2; }, electric: "}"});
  TT.buffer("ind", "a\nb\nc");
  call("ind-mode");
  nem.gotoChar(4); nem.keys("TAB");
  TT.eq("indent by function", [nem.bufferString(), nem.point()], ["a\nb\n    c", 8]);
  nem.gotoChar(nem.call("buffer-info").size); nem.keys("RET");
  TT.eq("newline indents", nem.bufferString(), "a\nb\n    c\n      ");
  nem.insert("}");
  TT.eq("electric via nem.insert", nem.bufferString(), "a\nb\n    c\n      }");
  nem.defineMajorMode({name: "ind-null-mode", indent: function () { return null; }});
  TT.buffer("indn", "q");
  call("ind-null-mode");
  nem.keys("TAB");
  TT.eq("null indent inserts tab", nem.bufferString(), "\tq");

  // §2.6 special-mode の g（読み直し方が無ければ誤り）
  TT.buffer("noreload");
  call("special-mode");
  nem.keys("g");
  TT.eq("revert error", TT.echo(), "このバッファは読み直せません");

  // §2.8 describe-mode
  open("d.c");
  nem.call("describe-mode");
  nem.call("switch-to-buffer", {name: "*Help*"});
  const help = nem.bufferString();
  TT.ok("describe-mode head", help.indexOf("メジャーモード: c-mode（C）\n\nc-mode: C 言語の編集。") === 0, help.slice(0, 200));
  TT.ok("describe-mode key line", help.indexOf("\n  C-c C-b        c-insert-block\n") >= 0, help);
  TT.ok("describe-mode chain", help.indexOf("\nprog-mode: ") >= 0 && help.indexOf("\nfundamental-mode: ") >= 0, help);

  // §2.8 comment-line
  TT.buffer("cm.c", "int a;\n  int b;\n\nint c;\n");
  call("c-mode");
  nem.keys("C-x C-;");
  TT.eq("comment-line", [nem.lineText(0), nem.currentLine()], ["// int a;", 1]);

  // auto-fill-mode（nem.insert も折る）
  TT.buffer("fill", "");
  nem.call("set-option", {name: "fill-column", value: 12, local: true});
  nem.call("auto-fill-mode");
  ["aaaa ", "bbbb ", "cccc ", "dddd"].forEach(function (w) { nem.insert(w); });
  TT.eq("auto-fill via nem.insert", nem.bufferString(), "aaaa bbbb\ncccc dddd");
})();
