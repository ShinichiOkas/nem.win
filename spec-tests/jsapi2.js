// js-api の残りの必須（期待は Scripting.swift・CommandSystem.swift・同梱の JS）
globalThis.fromTestJs = 41;
const constFromTestJs = 42;
function fnFromTestJs() { return 43; }
(function () {
  const call = TT.call, eq = TT.eq, ok = TT.ok, err = TT.err;
  const dir = call("pwd").split("\\").join("/").replace(/\/$/, "");
  // §1.1 1 つの realm・classic script: 後のファイル・eval から見える
  call("create-file", {path: dir + "/second.js", text: "var secondSaw = [fromTestJs, constFromTestJs, fnFromTestJs()].join(); const secondConst = 'sc';\n"});
  eq("load second", call("load-file", {path: "second.js"}), "ok");
  eq("cross-file", [globalThis.secondSaw, nem.call("eval-expression", {code: "secondConst + constFromTestJs"})], ["41,42,43", "sc42"]);

  // §3.2 commands の説明に戻り値
  const bi = nem.commands().filter(function (c) { return c.name === "buffer-info"; })[0];
  ok("description has return", bi.description.indexOf("\n戻り値: ") > 0, bi.description);
  const noret = nem.commands().filter(function (c) { return c.name === "beginning-of-buffer"; })[0];
  ok("no return line", noret.description.indexOf("戻り値") < 0, noret.description);
  // §7.1 既定の組の 24 個のツールは全部ある
  const names = nem.commands().map(function (c) { return c.name; });
  const tools = ["create-file", "find-file", "save-buffer", "write-file", "switch-to-buffer", "buffer-info", "buffer-list", "buffer-lines",
    "search-lines", "grep", "apply-patch", "replace-text", "insert", "erase-buffer", "goto-line", "shell-command", "cd", "pwd", "load-file",
    "eval-expression", "sleep-for", "describe-command", "call-command", "current-message"];
  eq("ai tools exist", [tools.length, tools.filter(function (t) { return names.indexOf(t) < 0; })], [24, []]);
  // §7.7 list-options の形
  eq("list-options shape", Object.keys(nem.call("list-options")[0]).sort(), ["default", "doc", "group", "local", "name", "scope", "type", "value"]);

  // §3.2 JS のコマンドが書き換えたら領域の強調をやめる
  TT.buffer("mark", "abcdef");
  nem.call("set-mark", {position: 0}); nem.gotoChar(3);
  eq("active before", nem.call("region").active, true);
  nem.defineCommand("js-edit", function () { nem.call("insert", {text: "!"}); });
  nem.call("js-edit");
  eq("inactive after JS edit", nem.call("region").active, false);

  // §3.2 キーボードマクロに {name, args} で記録する。入れ子は記録しない
  nem.defineCommand("js-mac", function (a) { nem.call("insert", {text: "[" + (a.v || "") + "]"}); });
  nem.bindKey("C-c m", "js-mac");

  // §3.2 runCommand は打ちかけの前置引数を消費する
  TT.buffer("prefix-run", "abcdefghij");
  nem.keys("C-u"); nem.runCommand("forward-char");
  eq("runCommand consumes C-u", nem.point(), 4);
  nem.keys("M-3"); nem.runCommand("forward-char");
  eq("runCommand consumes M-3", nem.point(), 7);
  nem.runCommand("forward-char");
  eq("prefix consumed once", nem.point(), 8);
  // 足りない引数はミニバッファで尋ね、答えを待たずに戻る
  nem.runCommand("goto-line");
  const asked = nem.bufferString();
  nem.keys("C-g");
  eq("runCommand asks", [asked, nem.bufferName()], ["", "prefix-run"]);

  // §3.4 filePatterns はファイル名（パスを除く）に当てる
  nem.defineMajorMode({name: "base-mode", filePatterns: ["^main\\."]});
  call("create-file", {path: dir + "/main.zz", text: ""});
  eq("pattern anchored on file name", call("mode-info").major, "base-mode");
  call("create-file", {path: dir + "/main.dir/x.zz", text: ""});
  eq("directory name does not match", call("mode-info").major, "fundamental-mode");

  // §3.6 setFace は丸ごと置き換える
  nem.setFace("whole", {fg: 1, bold: true});
  nem.setFace("whole", {italic: true});
  nem.call("customize-group", {group: "faces"});
  const row = nem.bufferString().split("\n").filter(function (l) { return l.indexOf("  whole: ") === 0; })[0];
  eq("setFace replaces", row.replace(/ +\[.*$/, ""), "  whole: サンプル Sample 123  italic");

  // §3.7・§6 パス: 相対は作業のバッファのディレクトリから・~ は %USERPROFILE%
  call("create-file", {path: "~/in-home.txt", text: "home\n"});
  eq("tilde", [nem.fileExists("~/in-home.txt"), nem.readFile("~\\in-home.txt")], [true, "home\n"]);
  call("create-file", {path: "~/home-ext.js", text: "globalThis.homeExt = 1;\n"});
  call("cd", {directory: dir});
  eq("load-file tilde", [call("load-file", {path: "~/home-ext.js"}), globalThis.homeExt], ["ok", 1]);
  ok("load-file echo shortens home", TT.echo() === "Loaded ~\\home-ext.js" || TT.echo() === "Loaded ~/home-ext.js", TT.echo());
  nem.findFile("~/in-home.txt");
  eq("findFile tilde", [nem.bufferName(), nem.bufferString()], ["in-home.txt", "home\n"]);
  // UTF-8 でないファイルは null
  call("cd", {directory: dir});
  call("create-file", {path: dir + "/sj.txt", text: "x"});
  nem.call("switch-to-buffer", {name: "sj.txt"});
  call("set-buffer-file-coding-system", {coding: "cp932"});
  nem.call("erase-buffer"); nem.call("insert", {text: "日本"}); call("save-buffer");
  eq("readFile non-utf8", nem.readFile(dir + "/sj.txt"), null);

  // §2.7 auto-fill（全角は 2 桁・日本語は文字の境で折る）
  TT.buffer("jfill", "");
  nem.call("set-option", {name: "fill-column", value: 12, local: true});
  nem.call("auto-fill-mode");
  Array.from("日本語の文章を自動で折り返します").forEach(function (c) { nem.insert(c); });
  eq("japanese fill", nem.lineText(0), "日本語の文章");

  // §3.8 sleep-for で待つ間もタイマーは走る（下の段で一番外から呼ぶ）
  nem.setTimeout(function () { nem.setBufferText("*during-sleep*", "ran"); }, 200);
})();
//@step {"call": "sleep-for", "args": {"seconds": 1}}
//@step {"call": "buffer-lines", "args": {"buffer": "*during-sleep*"}, "expect": "*during-sleep*: 1-1 行目 / 全 1 行\n1| ran\n"}
//@step {"call": "switch-to-buffer", "args": {"name": "macro-buf"}}
//@step {"keys": "C-x ( C-c m C-x )"}
//@step {"call": "kbd-macro-contents", "expect": [{"name": "js-mac", "args": {}}]}
//@step {"call": "call-last-kbd-macro"}
//@step {"call": "buffer-string", "expect": "[][]"}
