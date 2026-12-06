// js-api §1〜§3・§6（期待は Scripting.swift・nem-selftest「JS の API を nem.win と揃える」ほか）
(function () {
  const call = TT.call, err = TT.err, eq = TT.eq, ok = TT.ok;
  // §1.2 大域
  eq("ne alias", nem === ne, true);
  eq("platform", nem.platform, "win");
  nem.platform = "x";
  eq("platform read-only", nem.platform, "win");
  try { delete nem.platform; } catch (e) {}
  eq("platform not deletable", nem.platform, "win");
  eq("console keys", Object.keys(console).sort(), ["error", "log"]);
  eq("no web globals", ["setTimeout", "setInterval", "clearTimeout", "queueMicrotask", "require", "process", "fetch", "XMLHttpRequest",
      "window", "document", "location", "self", "postMessage", "importScripts", "console.warn", "WorkerGlobalScope", "navigator", "performance",
      "crypto", "TextEncoder", "URL", "Blob", "structuredClone", "atob", "btoa", "indexedDB", "caches", "addEventListener", "close", "name", "top"]
      .filter(function (n) { return typeof globalThis[n] !== "undefined"; }), []);
  const fnNames = ["message", "insert", "point", "gotoChar", "bufferString", "bufferName", "lineText", "lineCount", "currentLine", "charCount",
    "lineStart", "setBufferText", "findFile", "call", "commands", "runCommand", "keys", "bindKey", "defineKeymap", "defineCommand", "defineOption", "setOption",
    "getOption", "defineMajorMode", "defineMinorMode", "highlight", "addHook", "removeHook", "setFace", "setModeSyntax", "setSurvivalCard",
    "defineProjectType", "fileExists", "readFile", "setTimeout", "clearTimeout", "clearAllTimers", "defineAIPreset", "generate", "cancelGenerate", "packages", "features"];
  eq("42 functions", [fnNames.length, Object.keys(nem).filter(function (k) { return typeof nem[k] === "function"; }).sort()], [42, fnNames.slice().sort()]);
  eq("only platform and specVersion values", Object.keys(nem).filter(function (k) { return typeof nem[k] !== "function"; }).sort(), ["platform", "specVersion"]);
  eq("specVersion", nem.specVersion, "0.1.1");
  nem.specVersion = "x";
  eq("specVersion read-only", nem.specVersion, "0.1.1");

  // §1.4 console
  console.log("from", "console");
  eq("console.log", TT.echo(), "from console");
  console.error("a", 1, null, undefined, {}, [1, 2]);
  eq("console join", TT.echo(), "a 1   [object Object] 1,2");

  // §3.0 引数の型（2026-12-03 に「変換する」から「型違いは TypeError」へ改めた。変換しない・何も変えない）
  eq("message number", err(function () { nem.message(1); }), "TypeError: nem.message: 引数 text は string です（1）");
  eq("message undefined", err(function () { nem.message(); }), "TypeError: nem.message: 引数 text は string です（undefined）");
  eq("message null", err(function () { nem.message(null); }), "TypeError: nem.message: 引数 text は string です（null）");

  // §3.1
  TT.buffer("b1", "hello\nworld\n");
  eq("point", nem.point(), 0);
  eq("gotoChar fraction is a TypeError", err(function () { nem.gotoChar(3.7); }), "TypeError: nem.gotoChar: 引数 n は integer です（3.7）");
  eq("gotoChar fraction changes nothing", nem.point(), 0);
  nem.gotoChar(-5); eq("gotoChar clamps low", nem.point(), 0);
  nem.gotoChar(999); eq("gotoChar clamps high", nem.point(), 12);
  eq("gotoChar undefined is a TypeError", err(function () { nem.gotoChar(); }), "TypeError: nem.gotoChar: 引数 n は integer です（undefined）");
  eq("bufferString", nem.bufferString(), "hello\nworld\n");
  eq("bufferName", nem.bufferName(), "b1");
  eq("lineCount", nem.lineCount(), 3);
  eq("lineText", [nem.lineText(0), nem.lineText(1), nem.lineText(2), nem.lineText(-1), nem.lineText(99)], ["hello", "world", "", "hello", ""]);
  eq("lineStart", [nem.lineStart(0), nem.lineStart(1), nem.lineStart(-3), nem.lineStart(99)], [0, 6, 0, 12]);
  nem.gotoChar(7);
  eq("currentLine", nem.currentLine(), 1);
  TT.buffer("empty");
  eq("empty lineCount", nem.lineCount(), 1);
  TT.buffer("g", "é👨‍👩‍👧x\n😀y");
  eq("charCount", [nem.charCount("a😀é👨‍👩‍👧"), "a😀é👨‍👩‍👧".length, nem.charCount(""), nem.charCount("🇯🇵a"), nem.charCount("é")], [4, 12, 0, 2, 1]);
  eq("grapheme lineStart", nem.lineStart(1), 4);
  eq("buffer size in graphemes", call("buffer-info").size, 6);
  // 行を続けて読む（写し）でも同じ
  let many = [];
  for (let i = 0; i < 40; i++) many.push("行" + i + "😀");
  TT.buffer("many", many.join("\n"));
  const texts = [], starts = [];
  for (let i = 0; i < nem.lineCount(); i++) { texts.push(nem.lineText(i)); starts.push(nem.lineStart(i)); }
  eq("many lineText", texts, many);
  eq("many lineStart", starts.slice(0, 12), [0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 45]);
  eq("clamp after cache", [nem.lineText(-2), nem.lineText(100)], ["行0😀", "行39😀"]);
  nem.gotoChar(0); nem.insert("Z");
  eq("cache invalidated by insert", [nem.lineText(0), nem.lineStart(1)], ["Z行0😀", 5]);

  // §3.1 setBufferText
  TT.buffer("keep", "abc"); nem.gotoChar(2);
  nem.setBufferText("*Draw*", "frame 1");
  eq("setBufferText keeps selection", [nem.bufferName(), nem.point()], ["keep", 2]);
  eq("setBufferText content", call("buffer-lines", {buffer: "*Draw*"}).indexOf("frame 1") >= 0, true);
  nem.call("switch-to-buffer", {name: "*Draw*"});
  eq("setBufferText not modified", call("buffer-info").modified, false);
  call("read-only-mode", {arg: 1});
  nem.setBufferText("*Draw*", "frame 2");
  eq("setBufferText on read-only", [nem.bufferString(), call("insert", {text: "x"})], ["frame 2", "ERR Buffer is read-only: *Draw*"]);
  call("read-only-mode", {arg: 0});
  TT.buffer("self", "0123456789"); nem.gotoChar(5);
  nem.setBufferText("self", "abc");
  eq("setBufferText on current", [nem.bufferString(), nem.point() >= 0 && nem.point() <= 3], ["abc", true]);

  // §3.1 findFile はエコーだけ
  call("create-file", {path: "bin.dat", text: "x"});
  eq("findFile no throw", err(function () { nem.findFile("nodir/\u0000bad"); }), "no error");
  nem.findFile("bin.dat");
  eq("findFile shows", nem.bufferName(), "bin.dat");

  // §3.2 call
  TT.buffer("c1");
  eq("call returns", call("insert", {text: "abc"}), 3);
  eq("call object", call("buffer-info").size, 3);
  eq("call array args", err(function () { nem.call("forward-char", [1]); }), "Error: forward-char: 引数はオブジェクトで渡す");
  eq("call string args", err(function () { nem.call("forward-char", "x"); }), "Error: forward-char: 引数はオブジェクトで渡す");
  eq("call number args", err(function () { nem.call("forward-char", 3); }), "Error: forward-char: 引数はオブジェクトで渡す");
  eq("call null/undefined args", [err(function () { nem.call("point", null); }), err(function () { nem.call("point", undefined); })], ["no error", "no error"]);
  eq("call decimal", err(function () { nem.call("forward-char", {count: 1.5}); }), "Error: forward-char: 引数 count の 1.5（数は整数だけ）");
  eq("call nested decimal", err(function () { nem.call("call-command", {name: "point", args: {a: [0, {b: 2.5}]}}); }),
     "Error: call-command: 引数 args.a[1].b の 2.5（数は整数だけ）");
  ok("call NaN", err(function () { nem.call("forward-char", {count: NaN}); }).indexOf("Error: forward-char: 引数 count の nan（数は整数だけ）") === 0,
     err(function () { nem.call("forward-char", {count: NaN}); }));
  eq("call type", err(function () { nem.call("forward-char", {count: "x"}); }), "Error: forward-char: 引数 count は integer です（\"x\"）");
  eq("call unknown arg", err(function () { nem.call("forward-char", {n: 1}); }), "Error: forward-char: 知らない引数 n");
  eq("call missing", err(function () { nem.call("insert"); }), "Error: insert: 引数 text が要ります");
  eq("call null arg is omitted", err(function () { nem.call("forward-char", {count: null}); }), "Error: End of buffer");
  eq("call undefined prop dropped", err(function () { nem.call("point", {x: undefined}); }), "no error");
  eq("call unknown command", err(function () { nem.call("no-such"); }), "Error: no-such は定義されていません");
  eq("call unimplemented", err(function () { nem.call("upcase-word"); }), "Error: 未実装: upcase-word");
  eq("call integer float", [call("goto-char", {position: 2.0}), nem.point()], [2, 2]);
  TT.buffer("fresh-region", "abc");
  eq("call region null", nem.call("region", {}), null);
  eq("call void is null", nem.call("beginning-of-buffer"), null);
  nem.call("set-mark", {position: 0}); nem.gotoChar(2);
  const r = nem.call("region");
  eq("region shape", r && Object.keys(r).sort(), ["active", "end", "start", "text"]);

  // §3.2 commands
  const cmds = nem.commands();
  ok("commands count", cmds.length > 200, cmds.length);
  eq("commands sorted", cmds.map(function (c) { return c.name; }), cmds.map(function (c) { return c.name; }).sort());
  const fc = cmds.filter(function (c) { return c.name === "forward-char"; })[0];
  eq("command schema", [Object.keys(fc).sort(), fc.input_schema.type, fc.input_schema.properties.count.type, fc.input_schema.properties.count.default, fc.input_schema.required],
     [["description", "input_schema", "name"], "object", "integer", 1, []]);
  ok("no unimplemented in commands", cmds.every(function (c) { return c.name !== "upcase-word"; }));

  // §3.2 runCommand・keys・bindKey はエコーだけ
  eq("runCommand unknown", [err(function () { nem.runCommand("no-such"); }), TT.echo()], ["no error", "no-such は定義されていません"]);
  // 修飾つきで 1 キーに読めない語（C-z-z）は誤り（keys.md §1.1。何も打たない）。2026-12-03 に「エコーだけ」から改めた
  eq("keys bad modifier word is an error", err(function () { nem.keys("C-x C-z-z"); }), "Error: keys: 未知のキー名: C-z-z（修飾つきの語は 1 キーでなければならない）");
  nem.keys("C-g");
  nem.bindKey("C-c h", "js-hello");
  nem.defineCommand("js-hello", function () { nem.insert("hi"); }, "hi と入れる");
  TT.buffer("c2");
  nem.keys("C-c h");
  eq("bound JS command", nem.bufferString(), "hi");
  nem.bindKey("", "js-hello");
  nem.bindKey("C-c u", "not-defined-yet");
  nem.keys("C-c u");
  eq("bind unknown command", TT.echo(), "not-defined-yet は定義されていません");

  // §3.2 bindKey の第 3 引数 {keymap?, when?}・defineKeymap（ad1-commands §5.5）
  eq("bindKey unknown keymap", err(function () { nem.bindKey("C-c 7", "js-hello", {keymap: "no-such-map"}); }),
     "Error: bindKey: キーマップ no-such-map がありません（nem.defineKeymap で作る）");
  eq("bindKey unknown when", err(function () { nem.bindKey("C-c 7", "js-hello", {when: "bogus"}); }),
     "Error: bindKey: when は prefix-not-integer だけです: bogus");
  nem.bindKey("C-c 6", "js-hello", {keymap: "global"});
  TT.buffer("c3");
  nem.keys("C-c 6");
  eq("bindKey keymap global", nem.bufferString(), "hi");
  nem.defineKeymap("global", {keys: {"C-c 5": "js-hello"}});
  TT.buffer("c4");
  nem.keys("C-c 5");
  eq("defineKeymap adds to global", nem.bufferString(), "hi");
  nem.defineKeymap("jsapi-map", {keys: {"C-c 8": "js-hello"}});
  nem.bindKey("C-c 9", "js-hello", {keymap: "jsapi-map"});
  TT.buffer("c5");
  nem.keys("C-c 8");
  eq("custom keymap is off the stack", nem.bufferString(), "");
  eq("defineKeymap bad value", err(function () { nem.defineKeymap("jsapi-map", {keys: {"C-c 4": 1}}); }),
     "Error: defineKeymap jsapi-map: keys の値はコマンド名（文字列）: C-c 4 = 1");
  eq("defineKeymap no parent", err(function () { nem.defineKeymap("jsapi-map2", {parent: "no-such-map", keys: {}}); }),
     "Error: defineKeymap: 親のキーマップ no-such-map がありません");
  eq("defineKeymap no name", err(function () { nem.defineKeymap("", {keys: {}}); }), "Error: defineKeymap: name が要ります");
  // キーマップの名前がメジャーモードの名前のときは、そのモードのキーマップ（ad1-commands §5.5 の 3。js-api §3.2）
  eq("defineKeymap mode parent", err(function () { nem.defineKeymap("text-mode", {parent: "global", keys: {}}); }),
     "Error: defineKeymap: text-mode はモードのキーマップで、親は付けられない（モードの親を使う）");
  nem.defineKeymap("text-mode", {keys: {"C-c 3": "js-hello"}});
  nem.bindKey("C-c 2", "js-hello", {keymap: "text-mode"});
  TT.buffer("c6");
  nem.keys("C-c 3");
  eq("mode keymap is off while the mode is not active", nem.bufferString(), "");
  nem.call("text-mode");
  nem.keys("C-c 3");
  eq("defineKeymap on a mode name binds in that mode", nem.bufferString(), "hi");
  TT.buffer("c7");
  nem.call("text-mode");
  nem.keys("C-c 2");
  eq("bindKey keymap mode name", nem.bufferString(), "hi");
  nem.call("fundamental-mode");

  // §3.2 defineCommand
  nem.defineCommand("js-args", function (args) { return "n=" + (args.n || 3); }, "doc of js-args");
  eq("js args default", nem.call("js-args"), "n=3");
  eq("js args wrapped", nem.call("js-args", {args: {n: 5}}), "n=5");
  eq("js args null", nem.call("js-args", {args: null}), "n=3");
  eq("js args not wrapped", err(function () { nem.call("js-args", {n: 5}); }), "Error: js-args: 知らない引数 n");
  const ja = nem.commands().filter(function (c) { return c.name === "js-args"; })[0];
  eq("js command schema", ja, {name: "js-args", description: "doc of js-args",
     input_schema: {type: "object", properties: {args: {type: "object", description: "コマンドに渡す引数（JS の関数の第 1 引数）"}}, required: []}});
  eq("js doc default", nem.commands().filter(function (c) { return c.name === "js-hello"; })[0].description, "hi と入れる");
  nem.defineCommand("js-nodoc", function () {});
  eq("js nodoc", nem.commands().filter(function (c) { return c.name === "js-nodoc"; })[0].description, "JavaScript で定義");
  const returns = [["u", undefined, null], ["n", null, null], ["num", 7, 7], ["dec", 1.5, null], ["str", "s", "s"], ["bool", false, false],
    ["arr", [1, [2], "x"], [1, [2], "x"]], ["obj", {b: 1, a: undefined}, {b: 1}], ["deep-dec", {a: [1.5]}, null], ["fn", function () {}, {}],
    ["date", new Date(0), null], ["hole", [1, , 3], [1, null, 3]], ["big", 2 ** 40, 1099511627776]];
  returns.forEach(function (t) {
    nem.defineCommand("js-ret-" + t[0], function () { return t[1]; });
    eq("return " + t[0], nem.call("js-ret-" + t[0]), t[2]);
  });
  nem.defineCommand("js-boom", function (args) { return args.missing.x; });
  ok("sync error", err(function () { nem.call("js-boom"); }).indexOf("Error: JS error: TypeError: ") === 0, err(function () { nem.call("js-boom"); }));
  nem.defineCommand("js-throw", function () { throw new Error("boom"); });
  eq("throw", err(function () { nem.call("js-throw"); }), "Error: JS error: Error: boom");
  nem.defineCommand("js-throw-str", function () { throw "plain"; });
  eq("throw string", err(function () { nem.call("js-throw-str"); }), "Error: JS error: plain");
  nem.message("");
  nem.keys("M-x"); nem.insert("js-throw"); nem.keys("RET");
  eq("M-x error echo", TT.echo(), "JS error: Error: boom");
  // 入れ子に呼べる
  nem.defineCommand("js-outer", function () { return nem.call("js-args", {args: {n: 8}}) + "!"; });
  eq("nested", nem.call("js-outer"), "n=8!");
  // 対話では {} で呼ぶ
  let seen = null;
  nem.defineCommand("js-seen", function (a) { seen = [a, arguments.length]; });
  nem.runCommand("js-seen");
  eq("interactive args", seen, [{}, 1]);
  nem.keys("C-u"); nem.runCommand("js-seen");
  eq("prefix not passed", seen, [{}, 1]);
  // 組み込みの置き換え
  nem.defineCommand("forward-word", function () { nem.message("my forward-word"); });
  TT.buffer("c3", "abc def");
  nem.keys("M-f");
  eq("override builtin", [nem.point(), TT.echo()], [0, "my forward-word"]);
  // async: 戻る前の失敗はコマンドの誤り、戻った後はエコー
  nem.defineCommand("js-async-boom", async function () { throw new Error("async bad"); });
  nem.defineCommand("js-async-ok", async function () { return 5; });
  eq("async returns null", nem.call("js-async-ok"), null);

  // §3.5 hooks（引数はバッファ名だけ）
  let hargs = null;
  nem.addHook("after-change-major-mode-hook", "args", function () { hargs = Array.prototype.slice.call(arguments); });
  TT.buffer("hargs"); nem.call("text-mode");
  eq("hook args", hargs, ["hargs"]);
  nem.removeHook("after-change-major-mode-hook", "args");

  // §3.6 setFace
  eq("setFace ok", err(function () { nem.setFace("t-face", {fg: "@link", bg: "#102030", strike: true, bold: true}); }), "no error");
  eq("setFace bg error", err(function () { nem.setFace("t-face", {bg: "red"}); }),
     "Error: setFace: bg は 0〜255 の整数・\"#rrggbb\"・\"@名前\" のどれか（\"red\"）");
  eq("setFace fg 300", err(function () { nem.setFace("t-face", {fg: 300}); }),
     "Error: setFace: fg は 0〜255 の整数・\"#rrggbb\"・\"@名前\" のどれか（300）");
  eq("setFace numeric string", err(function () { nem.setFace("t-face", {fg: "12"}); }),
     "Error: setFace: fg は 0〜255 の整数・\"#rrggbb\"・\"@名前\" のどれか（\"12\"）");
  eq("setFace null ok", err(function () { nem.setFace("t-face2", {fg: null, bg: 0}); }), "no error");

  // setModeSyntax
  eq("setModeSyntax unknown", err(function () { nem.setModeSyntax("no-such-mode", {}); }),
     "Error: setModeSyntax: no-such-mode: モードがありません: no-such-mode");
  eq("setModeSyntax not object", err(function () { nem.setModeSyntax("grep-mode", 3); }), "Error: setModeSyntax: grep-mode: syntax はオブジェクト");
  ok("setModeSyntax bad regexp", err(function () { nem.setModeSyntax("grep-mode", {patterns: [{match: "("}]}); }).indexOf("Error: setModeSyntax: grep-mode: ") === 0);
  eq("setModeSyntax out-of-range group", err(function () { nem.setModeSyntax("grep-mode", {patterns: [{match: "TODO", group: -1, face: "error"}, {match: "TODO", group: 9, face: "error"}]}); }), "no error");

  // setSurvivalCard
  const sc = function (c) { return err(function () { nem.setSurvivalCard(c); }); };
  eq("card item", sc({sections: [{title: "x", items: [["a"]]}]}), "Error: setSurvivalCard: x: items の各項目は [コマンド, 説明]（文字列 2 つ）");
  eq("card title", sc({title: 3, sections: []}), "Error: setSurvivalCard: title は文字列");
  eq("card intro", sc({intro: 3, sections: []}), "Error: setSurvivalCard: intro は文字列");
  eq("card sections", sc({}), "Error: setSurvivalCard: sections は [{title, items}] の配列");
  eq("card section title", sc({sections: [{items: []}]}), "Error: setSurvivalCard: 区分には title（文字列）が要ります");
  eq("card preferred", sc({sections: [], preferredKeys: 3}), "Error: setSurvivalCard: preferredKeys はオブジェクト（コマンド → キーの配列）");
  eq("card preferred value", sc({sections: [], preferredKeys: {a: "x"}}), "Error: setSurvivalCard: preferredKeys の値はキー（文字列）の配列: a");
  eq("card null title", sc({title: null, sections: []}), "Error: setSurvivalCard: title は文字列");
  eq("card undefined title is absent", sc({title: undefined, sections: []}), "no error");
  eq("card null preferred", sc({sections: [], preferredKeys: null}), "Error: setSurvivalCard: preferredKeys はオブジェクト（コマンド → キーの配列）");
  eq("card without items", sc({sections: [{title: "x"}]}), "no error");

  // §3.7 project types・files
  const pt = function (s) { return err(function () { nem.defineProjectType(s); }); };
  eq("pt name", pt({markers: ["a"], command: "x"}), "Error: defineProjectType: name と markers が要ります");
  eq("pt markers", pt({name: "p", markers: [], command: "x"}), "Error: defineProjectType: name と markers が要ります");
  eq("pt markers type", pt({name: "p", markers: ["a", 1], command: "x"}), "Error: defineProjectType: name と markers が要ります");
  eq("pt command", pt({name: "p", markers: ["a"], command: 3}), "Error: defineProjectType: command は文字列か関数");
  const dir = call("pwd").split("\\").join("/").replace(/\/$/, "");
  call("create-file", {path: dir + "/files/u.txt", text: "日本語\n"});
  call("create-file", {path: dir + "/files/bom.txt", text: "\ufeffabc"});
  nem.call("switch-to-buffer", {name: "u.txt"});
  eq("fileExists", [nem.fileExists("u.txt"), nem.fileExists("nothing"), nem.fileExists(dir), nem.fileExists(dir + "/files\\u.txt"), nem.fileExists("../files/u.txt")], [true, false, true, true, true]);
  eq("readFile", [nem.readFile("u.txt"), nem.readFile("nothing"), nem.readFile(dir)], ["日本語\n", null, null]);
  eq("readFile strips BOM", nem.readFile("bom.txt"), "abc");
  eq("readFile tilde", typeof nem.fileExists("~"), "boolean");
  eq("tilde home exists", nem.fileExists("~"), true);
  call("cd", {directory: dir});

  // §3.9 AI の組
  const ai = function (s) { return err(function () { nem.defineAIPreset(s); }); };
  eq("ai name", ai({tools: [], system: "x"}), "Error: defineAIPreset: name と tools が要ります");
  eq("ai tools", ai({name: "p", system: "x"}), "Error: defineAIPreset: name と tools が要ります");
  eq("ai tools type", ai({name: "p", tools: [1], system: "x"}), "Error: defineAIPreset: name と tools が要ります");
  eq("ai system", ai({name: "p", tools: []}), "Error: defineAIPreset: system は文字列か関数");
  eq("ai ok", ai({name: "tiny", tools: ["pwd"], system: function (c) { return "cwd=" + c.cwd; }}), "no error");

  // §3.4 highlight
  eq("highlight c", nem.highlight("int x;", "c").replace("f-builtin", "f-type"), "<span class=\"f-type\">int</span> x;");
  eq("highlight unknown", nem.highlight("a<b>&\"c\"", "nolang"), "a&lt;b&gt;&amp;\"c\"");
  eq("highlight upper lang", nem.highlight("return", "JS"), "<span class=\"f-keyword\">return</span>");
  eq("highlight multi line", nem.highlight("/* a\nb */ x", "c"), "<span class=\"f-comment\">/* a</span>\n<span class=\"f-comment\">b */</span> x");

  // §6 eval-expression
  const ev = function (c) { return nem.call("eval-expression", {code: c}); };
  eq("eval", ev("1+2"), "3");
  eq("eval undefined", ev("var zz = 1"), "undefined");
  eq("eval object", ev("({})"), "[object Object]");
  eq("eval promise", ev("Promise.resolve(1)"), "[object Promise]");
  eq("eval error", ev("throw new Error('x')"), "JS error: Error: x");
  ok("eval syntax error", ev("(").indexOf("JS error: SyntaxError: ") === 0, ev("("));
  ev("var evVar = 10; function evFn() { return evVar; }");
  eq("eval globals persist", ev("evFn()"), "10");
  ev("const evConst = 4");
  eq("eval const persists", ev("evConst + 1"), "5");
  ev("let evLet = 6;\nclass EvClass {}");
  eq("eval let/class persist", ev("typeof EvClass + evLet"), "function6");
  eq("eval nem return", ev("nem.call('point') >= 0"), "true");
  ev("6 * 7");
  eq("eval echoes its result", TT.echo(), "42");

  // §6 load-file
  const dir2 = call("pwd");
  call("create-file", {path: "ext1.js", text: "const extConst = 1;\nfunction extFn() { return extConst; }\nnem.defineCommand('ext-cmd', function () { return extFn(); });\n"});
  eq("load-file ok", call("load-file", {path: "ext1.js"}), "ok");
  ok("load-file echo", TT.echo().indexOf("Loaded ") === 0 && TT.echo().indexOf("ext1.js") > 0, TT.echo());
  eq("load-file command", nem.call("ext-cmd"), 1);
  ok("load twice const is error", call("load-file", {path: "ext1.js"}).indexOf("SyntaxError: ") >= 0, call("load-file", {path: "ext1.js"}));
  call("create-file", {path: "ext2.js", text: "nem.defineCommand('bad', function(){});\nthis is not js;\n"});
  ok("syntax error line", call("load-file", {path: "ext2.js"}).indexOf("ERR JS error（2 行目）: SyntaxError: ") === 0, call("load-file", {path: "ext2.js"}));
  call("create-file", {path: "ext3.js", text: "var ext3 = 1;\n\nthrow new Error('mid');\n"});
  eq("runtime error line", call("load-file", {path: "ext3.js"}), "ERR JS error（3 行目）: Error: mid");
  call("create-file", {path: "ext4.js", text: "nem.nope();"});
  ok("nem unknown function", call("load-file", {path: "ext4.js"}).indexOf("ERR JS error（1 行目）: TypeError: ") === 0, call("load-file", {path: "ext4.js"}));
  ok("load-file missing", /^ERR ファイルがありません: .+[\\\/]no-such\.js$/.test(call("load-file", {path: "no-such.js"})), call("load-file", {path: "no-such.js"}));

  // §3.8 タイマー
  globalThis.tOrder = [];
  const order = globalThis.tOrder;
  const id1 = nem.setTimeout(function () { order.push("a:" + arguments.length); }, 20, "extra");
  const id2 = nem.setTimeout(function () { order.push("never"); }, 20);
  const id3 = nem.setTimeout(function () { order.push("b"); }, -5);
  eq("timer ids increase", [id2 - id1, id3 - id2], [1, 1]);
  nem.clearTimeout(id2); nem.clearTimeout(99999);
  globalThis.late = null; globalThis.late2 = null;
  nem.defineCommand("js-late-boom", async function () { await new Promise(function (r, j) { globalThis.late = j; }); });
  eq("late async returns", nem.call("js-late-boom"), null);
  nem.setTimeout(async function () { await new Promise(function (r, j) { globalThis.late2 = j; }); }, 10);
  // マイクロタスク: タイマーで resolve した後の await の続きが同じ呼び出しの中で走る
  (async function () {
    await new Promise(function (resolve) { nem.setTimeout(resolve, 30); });
    order.push("after-await");
    nem.setBufferText("*Await*", "done");
  })();
})();
//@step {"call": "call-command", "args": {"name": "js-async-boom"}, "error": true}
//@step {"call": "set-option", "args": {"name": "remote-allow-write", "value": true}}
//@step {"remote": {"id": 1, "command": "js-async-boom"}, "expect": {"id": 1, "ok": false, "error": "JS error（async）: Error: async bad"}}
// 3 つの step（set-option のエコーなど）より後に張る（先に張ると、step が遅いとき timer の誤りのエコーが step のエコーに上書きされる）
nem.setTimeout(function () { throw new Error("tboom"); }, 60);
//@sleep 400
TT.eq("timer order", tOrder.slice(), ["b", "a:0", "after-await"]);
TT.eq("timer error echo", TT.echo(), "JS error（setTimeout）: Error: tboom");
nem.message("");
nem.setTimeout(function () { late(new Error("late bad")); }, 0);
//@sleep 100
TT.eq("late async rejection", TT.echo(), "JS error（async）: Error: late bad");
nem.message("");
nem.setTimeout(function () { late2("timer bad"); }, 0);
//@sleep 100
TT.eq("late rejection in setTimeout", TT.echo(), "JS error（async）: timer bad");
nem.setTimeout(function () { nem.setBufferText("*Cleared*", "x"); }, 100);
nem.clearAllTimers();
var cnt = 0;
var tick = function () { cnt++; nem.setBufferText("*Tick*", "tick " + cnt); if (cnt < 4) nem.setTimeout(tick, 20); };
nem.setTimeout(tick, 20);
//@sleep 600
TT.eq("clearAllTimers", TT.call("buffer-lines", {buffer: "*Cleared*"}).indexOf("ERR"), 0);
TT.eq("repeating timer", TT.call("buffer-lines", {buffer: "*Tick*"}).indexOf("tick 4") >= 0, true);
// load-file はタイマーを止め、eval-expression は止めない
nem.setTimeout(function () { nem.setBufferText("*Kept*", "x"); }, 50);
nem.call("eval-expression", {code: "1"});
//@sleep 200
TT.eq("eval keeps timers", TT.call("buffer-lines", {buffer: "*Kept*"}).indexOf("ERR"), -1);
nem.setTimeout(function () { nem.setBufferText("*Stopped*", "x"); }, 100);
nem.call("create-file", {path: "empty.js", text: "// reloaded\n"});
nem.call("load-file", {path: "empty.js"});
//@sleep 300
TT.eq("load-file cancels timers", TT.call("buffer-lines", {buffer: "*Stopped*"}).indexOf("ERR"), 0);
