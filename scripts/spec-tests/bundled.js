// js-api §3.0・§7・§8（同梱の 6 本のコマンドとモード・利用者の init.js の典型。期待は同梱の JS と nem-selftest）
(function () {
  const call = TT.call, eq = TT.eq, ok = TT.ok, err = TT.err;

  // §3.0 ミニバッファの最中: 行の関数は呼んだ窓のバッファ、point・bufferString はミニバッファ
  TT.buffer("lines9", "a\nb\nc\nd");
  nem.gotoChar(nem.lineStart(2));
  nem.keys("M-x"); nem.insert("forward");
  eq("in minibuffer: lines", [nem.currentLine(), nem.lineText(nem.currentLine()), nem.lineCount(), nem.lineStart(1)], [2, "c", 4, 2]);
  eq("in minibuffer: current", [nem.bufferString(), nem.point()], ["forward", 7]);
  nem.gotoChar(3);
  nem.insert("X");
  eq("insert goes to minibuffer", nem.bufferString(), "forXward");
  nem.setBufferText("*other9*", "z");
  nem.keys("C-g");
  eq("after C-g", [nem.bufferName(), nem.bufferString()], ["lines9", "a\nb\nc\nd"]);
  // 前置きの途中の 1 文字はキー
  TT.buffer("pfx", "abc");
  nem.keys("C-u"); nem.insert("2"); nem.keys("C-f");
  eq("prefix digit via insert", nem.point(), 2);
  nem.keys("C-x"); nem.insert("b");
  nem.insert("lines9"); nem.keys("RET");
  eq("prefix key via insert", nem.bufferName(), "lines9");
  // 1 文字にモードの割り当てがあればそれを呼ぶ
  TT.buffer("spec9", "1\n2\n3\n");
  call("special-mode");
  nem.insert(">");
  eq("mode key via insert", nem.point(), 6);

  // §3.1 insert の複数文字は electric を通らず auto-fill は通る・取り消し
  TT.buffer("undo9", "");
  nem.insert("abc"); nem.insert("d");
  call("undo");
  eq("undo after insert", nem.bufferString().length < 4, true);
  TT.buffer("nl", "");
  nem.insert("\n");
  eq("insert newline", nem.bufferString(), "\n");
  nem.insert(" ");
  eq("insert space", nem.bufferString(), "\n ");
  nem.insert("");
  eq("insert empty", nem.bufferString(), "\n ");
  nem.insert("あ"); nem.insert("👨‍👩‍👧"); nem.insert("?");
  eq("insert unicode", nem.bufferString(), "\n あ👨‍👩‍👧?");

  // ---- c-family.js
  TT.buffer("w.c", "");
  call("c-mode");
  nem.insert("int main() {"); nem.keys("RET");
  nem.insert("return 0;"); nem.keys("RET");
  nem.insert("}");
  eq("c indent and electric", nem.bufferString(), "int main() {\n    return 0;\n}");
  TT.buffer("blk.c", "if (x) ");
  call("c-mode"); nem.gotoChar(7);
  nem.keys("C-c C-b");
  eq("c-insert-block", [nem.bufferString(), nem.currentLine(), nem.point()], ["if (x) {\n    \n}", 1, 13]);
  eq("globals from c-family", [typeof globalThis.cIndent, typeof globalThis.cSyntax, typeof globalThis.withKeywords, typeof globalThis.cCode, typeof globalThis.cIndentOf],
     ["function", "object", "function", "undefined", "undefined"]);
  TT.buffer("sw.js", "x = [\n1,\n];");
  call("js-mode");
  nem.gotoChar(nem.lineStart(1)); nem.keys("TAB");
  eq("js indent 2", nem.lineText(1), "  1,");

  // ---- markdown.js
  eq("mdToHtml exported, helpers private", [typeof mdToHtml, typeof globalThis.mdLine, typeof globalThis.mdSyntax], ["function", "undefined", "undefined"]);
  eq("mdToHtml", mdToHtml("# T\n\n**b** `c`\n").indexOf("<h1") >= 0 && mdToHtml("**b**").indexOf("<strong>b</strong>") >= 0, true);
  TT.buffer("emoji.md", "- 😀👨‍👩‍👧 item");
  call("markdown-mode");
  nem.gotoChar(call("buffer-info").size);
  nem.call("markdown-enter");
  eq("markdown-enter continues", [nem.bufferString(), nem.point() === call("buffer-info").size], ["- 😀👨‍👩‍👧 item\n- ", true]);
  nem.keys("RET");
  eq("markdown-enter ends empty item", nem.bufferString(), "- 😀👨‍👩‍👧 item\n\n");
  TT.buffer("n.md", "1. one");
  call("markdown-mode"); nem.gotoChar(6); nem.keys("RET");
  eq("numbered list", nem.bufferString(), "1. one\n2. ");
  TT.buffer("t.md", "😀 x\n- [ ] 👨‍👩‍👧 task");
  call("markdown-mode"); nem.gotoChar(nem.lineStart(1) + 8);
  nem.keys("C-c C-x");
  eq("toggle-checkbox", [nem.lineText(1), nem.point() - nem.lineStart(1)], ["- [x] 👨‍👩‍👧 task", 8]);
  TT.buffer("s.md", "😀");
  call("markdown-mode"); nem.gotoChar(1); nem.call("markdown-insert-strike");
  eq("insert-strike", [nem.bufferString(), nem.point()], ["😀~~~~", 3]);
  [["markdown-insert-bold", "****", 2], ["markdown-insert-italic", "**", 1], ["markdown-insert-code", "``", 1]].forEach(function (t) {
    TT.buffer(t[0] + ".md", ""); call("markdown-mode"); nem.call(t[0]);
    eq(t[0], [nem.bufferString(), nem.point()], [t[1], t[2]]);
  });
  TT.buffer("r.md", "word"); call("markdown-mode");
  nem.call("set-mark", {position: 0}); nem.gotoChar(4); nem.keys("C-c C-s b");
  eq("bold region", nem.bufferString(), "**word**");
  TT.buffer("l.md", ""); call("markdown-mode"); nem.keys("C-c C-l");
  ok("insert-link", nem.bufferString().indexOf("](") >= 0, nem.bufferString());
  TT.buffer("h.md", "# a\ntext\n## b\nmore\n# c\n"); call("markdown-mode");
  nem.keys("C-c C-n");
  eq("next-heading", nem.currentLine(), 2);
  nem.keys("C-c C-n");
  eq("next-heading 2", nem.currentLine(), 4);
  nem.keys("C-c C-p");
  eq("previous-heading", nem.currentLine(), 2);
  nem.message(""); nem.gotoChar(nem.lineStart(4)); nem.call("markdown-next-heading");
  ok("no more heading message", TT.echo().length > 0, TT.echo());

  // ---- project-types.js（compile の問いを出すだけ。RET は押さない）
  const dir = call("pwd").split("\\").join("/").replace(/\/$/, "");
  function compileDefault(sub, files) {
    Object.keys(files).forEach(function (f) { call("create-file", {path: dir + "/" + sub + "/" + f, text: files[f]}); });
    call("create-file", {path: dir + "/" + sub + "/src/x.txt", text: ""});
    nem.runCommand("compile");
    const text = nem.bufferString();
    nem.keys("C-g");
    return text;
  }
  eq("swift", compileDefault("p-swift", {"Package.swift": ""}), "swift build");
  eq("cargo", compileDefault("p-cargo", {"Cargo.toml": ""}), "cargo build");
  eq("go", compileDefault("p-go", {"go.mod": ""}), "go build ./...");
  eq("node npm run build", compileDefault("p-node", {"package.json": "{\"scripts\":{\"build\":\"x\"}}"}), "npm run build");
  eq("node pnpm test", compileDefault("p-pnpm", {"package.json": "{\"scripts\":{\"test\":\"x\"}}", "pnpm-lock.yaml": ""}), "pnpm test");
  eq("node install", compileDefault("p-inst", {"package.json": "{}"}), "npm install");
  eq("gradle win", compileDefault("p-gradle", {"gradlew.bat": ""}), "gradlew.bat build");
  eq("cmake", compileDefault("p-cmake", {"CMakeLists.txt": ""}), "cmake -S . -B build && cmake --build build");
  eq("make", compileDefault("p-make", {"Makefile": ""}), "make");
  nem.defineProjectType({name: "mine", markers: ["*.mine"], command: function (root) { return "echo " + (nem.fileExists(root + "/a.mine") ? "yes" : "no"); }});
  eq("user project type function", compileDefault("p-mine", {"a.mine": ""}), "echo yes");
  nem.defineProjectType({name: "cargo", markers: ["Cargo.toml"], command: "cargo check"});
  eq("redefine keeps place", compileDefault("p-cargo2", {"Cargo.toml": "", "Makefile": ""}), "cargo check");
  nem.defineProjectType({name: "nul", markers: ["z.null"], command: function () { return null; }});
  nem.defineProjectType({name: "thr", markers: ["z.null"], command: function () { throw new Error("no"); }});
  eq("null and throwing command skip", compileDefault("p-null", {"z.null": "", "Makefile": ""}), "make");
  call("cd", {directory: dir});

  // ---- survival-card.js
  nem.call("help-with-tutorial");
  const names = nem.call("buffer-list").map(function (b) { return typeof b === "string" ? b : b.name; });
  const cardName = names.filter(function (n) { return /Survival|Tutorial|TUTORIAL|nem/i.test(n) && n.charAt(0) === "*"; })[0] || nem.bufferName();
  nem.call("switch-to-buffer", {name: cardName});
  const card = nem.bufferString();
  ok("card title", card.indexOf("nem Survival Card") >= 0, card.slice(0, 120));
  ok("card uses Alt", card.indexOf("Alt") >= 0 && card.indexOf("Option") < 0, card.slice(0, 200));
  nem.setSurvivalCard({title: "My Card", sections: [{title: "S", items: [["forward-char", "進む"], ["no-such-command", "x"]]}]});
  nem.call("help-with-tutorial");
  const mine = nem.bufferString();
  ok("custom card", mine.indexOf("My Card") >= 0 && mine.indexOf("進む") >= 0 && mine.indexOf("（なし）") >= 0, mine);

  // ---- grep.js・ai-presets.js
  const grepOpt = nem.call("list-options").filter(function (o) { return o.name === "grep-command"; })[0];
  ok("grep-command default", nem.fileExists("C:/ProgramData/chocolatey/bin/rg.exe")
     ? grepOpt.default === "C:/ProgramData/chocolatey/bin/rg.exe -n --no-heading --color=never -e" : grepOpt.default === "git grep -n", grepOpt.default);
  eq("llm options from ai-presets", [typeof nem.getOption("llm-instructions"), typeof nem.getOption("llm-default-models").ollama], ["string", "string"]);
  eq("siri defined", nem.commands().filter(function (c) { return c.name === "siri"; }).length, 1);
  ok("siri doc", nem.commands().filter(function (c) { return c.name === "siri"; })[0].description.indexOf("Apple Intelligence") > 0);
  eq("compilation regexp option", typeof nem.getOption("compilation-error-regexp"), "string");
  eq("grep regexp option", typeof nem.getOption("grep-result-regexp"), "string");

  // ---- 同梱のファイルは load-file で何度読み直しても誤りにならない
  const errors = [];
  for (let i = 0; i < 2; i++) {
    ["ai-presets.js", "c-family.js", "grep.js", "markdown.js", "project-types.js", "survival-card.js"].forEach(function (f) {
      const r = call("load-file", {path: "{builtin}/" + f});
      if (r !== "ok") errors.push(f + ": " + r);
    });
  }
  eq("bundled files load twice", errors, []);
  TT.buffer("after.md", "# x"); call("markdown-mode");
  eq("modes after reload", call("mode-info").major, "markdown-mode");

  // ---- §8.3 自分のメジャーモード（init.js の典型）
  nem.defineMajorMode({
    name: "conf-mode", lighter: "Conf", parent: "text-mode", extensions: ["conf", "ini"],
    syntax: {lineComment: ["#", ";"], strings: "\"",
             patterns: [{match: "^\\s*\\[[^\\]]+\\]", face: "keyword"}, {match: "^\\s*([A-Za-z0-9_.-]+)\\s*=", group: 1, face: "variable"}]},
  });
  nem.addHook("conf-mode-hook", "my-conf", function () { nem.setOption("tab-width", 2, true); });
  call("create-file", {path: dir + "/a.conf", text: "[s]\n"});
  call("kill-buffer", {name: "a.conf"});
  nem.findFile(dir + "/a.conf");
  eq("conf-mode", [call("mode-info"), nem.getOption("tab-width")], [{major: "conf-mode", lighter: "Conf", minor: []}, 2]);
  eq("conf highlight", nem.highlight("[sec]\nk = \"v\" # c", "conf"),
     "<span class=\"f-keyword\">[sec]</span>\n<span class=\"f-function-name\">k</span> = <span class=\"f-string\">\"v\"</span> <span class=\"f-comment\"># c</span>");
  // コメントの付け外しは syntax の lineComment の最初
  nem.gotoChar(0); nem.keys("M-;");
  eq("comment-dwim with lineComment", nem.lineText(0), "# [s]");
})();
