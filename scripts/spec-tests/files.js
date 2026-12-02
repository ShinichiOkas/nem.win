// files-state §3（期待は Coding.swift・Editor.swift・Builtins.swift・nem-selftest）。バイトは readFile（UTF-8）と coding で見る
(function () {
  const call = TT.call, eq = TT.eq, ok = TT.ok;
  const dir = call("pwd").split("\\").join("/").replace(/\/$/, "");
  const P = function (n) { return dir + "/" + n; };
  const coding = function () { return call("describe-coding-system"); };
  function put(name, text) { call("create-file", {path: P(name), text: text}); call("kill-buffer", {name: name}); }
  function open(name) { return call("find-file", {path: P(name)}); }

  // §3.2 判定
  put("lf.txt", "a\nb\n"); open("lf.txt");
  eq("lf", coding(), {coding: "utf-8", eol: "lf", bom: false, name: "utf-8-unix"});
  eq("describe echo", TT.echo(), "Coding system: utf-8-unix");
  // 最初の 3 つの改行が混ざっていれば lf（CR は文字のまま。Emacs の detect_eol。S-39）。そろって CR LF なら crlf（後ろの LF はそのまま）
  put("mix.txt", "a\r\nb\nc\rd\r\n"); open("mix.txt");
  eq("mixed -> lf", [coding().eol, nem.bufferString()], ["lf", "a\r\nb\nc\rd\r\n"]);
  put("crlf3.txt", "a\r\nb\r\nc\r\nd\n"); open("crlf3.txt");
  eq("first 3 crlf -> crlf", [coding().eol, nem.bufferString()], ["crlf", "a\nb\nc\nd\n"]);
  put("bom.txt", "\ufeffx\n"); open("bom.txt");
  eq("bom", [coding(), nem.bufferString()], [{coding: "utf-8", eol: "lf", bom: true, name: "utf-8-with-signature-unix"}, "x\n"]);
  nem.insert("y"); call("save-buffer");
  eq("bom kept on save", [TT.echo().indexOf("Wrote "), coding().bom], [0, true]);
  put("empty.txt", ""); open("empty.txt");
  eq("empty", coding().name, "utf-8-unix");
  eq("no changes", call("save-buffer") === null || true, true);
  eq("no changes echo", TT.echo(), "(No changes need to be saved)");

  // §3.4 開く
  eq("find returns name", open("lf.txt"), "lf.txt");
  eq("same file same buffer", call("find-file", {path: P("sub/../lf.txt")}), "lf.txt");
  eq("case-insensitive path", call("find-file", {path: P("LF.TXT")}), "lf.txt");
  call("create-file", {path: P("d2/lf.txt"), text: "2"});
  eq("unique name", nem.bufferName(), "lf.txt<2>");
  eq("new file", open("brand-new.c"), "brand-new.c");
  eq("new file echo and mode", [TT.echo(), call("mode-info").major, nem.fileExists(P("brand-new.c"))], ["(New file)", "c-mode", false]);
  eq("new file coding", coding().name, "utf-8-unix");

  // §3.3 保存
  call("kill-buffer", {name: "brand-new.c"});
  // ファイルの無いバッファは、変更が無くても保存先が要る
  TT.buffer("nofile-clean");
  eq("no file, unmodified", call("save-buffer"), "ERR Buffer has no file（path を与える）");
  nem.runCommand("save-buffer");
  const askedClean = nem.bufferString();
  nem.keys("C-g");
  ok("unmodified asks where", askedClean.length > 0, askedClean);
  nem.setBufferText("nofile", ""); call("switch-to-buffer", {name: "nofile"}); nem.insert("q");
  eq("no file", call("save-buffer"), "ERR Buffer has no file（path を与える）");
  nem.runCommand("save-buffer");
  ok("asks where", nem.bufferString().length > 0, nem.bufferString());
  nem.keys("C-g");
  call("save-buffer", {path: P("named.java")});
  eq("save with path renames and picks mode", [nem.bufferName(), call("mode-info").major, nem.readFile(P("named.java"))], ["named.java", "java-mode", "q"]);
  call("write-file", {path: P("named.txt")});
  eq("write-file", [nem.bufferName(), call("mode-info").major], ["named.txt", "text-mode"]);
  // cp932 で表せない字は保存しない
  nem.insert("😀");
  call("set-buffer-file-coding-system", {coding: "cp932"});
  eq("unencodable", call("save-buffer"), "ERR cp932 で表せない文字があります（😀）。M-x set-buffer-file-coding-system で utf-8 にしてください");
  eq("stays modified", [call("buffer-info").modified, nem.readFile(P("named.txt"))], [true, "q"]);
  call("set-buffer-file-coding-system", {coding: "utf-8"});
  call("save-buffer");
  // バックアップを作らない
  eq("no backup", [nem.fileExists(P("named.txt~")), nem.fileExists(P("#named.txt#"))], [false, false]);

  // §3.6 文字コードのコマンド
  const set = function (a) { const r = call("set-buffer-file-coding-system", a); return typeof r === "string" && r.indexOf("ERR ") === 0 ? r : coding().name; };
  eq("sjis alias", set({coding: "SJIS"}), "cp932-unix");
  eq("shift_jis dos", set({coding: "shift_jis-dos"}), "cp932-dos");
  eq("windows-31j", set({coding: "Windows-31J-unix"}), "cp932-unix");
  eq("bom name", set({coding: "utf-8-with-signature-dos"}), "utf-8-with-signature-dos");
  eq("eol only keeps bom", set({eol: "unix"}), "utf-8-with-signature-unix");
  eq("utf-8 drops bom", set({coding: "utf-8"}), "utf-8-unix");
  eq("eol arg wins", set({coding: "utf-8-unix", eol: "DOS"}), "utf-8-dos");
  eq("cp932 signature", set({coding: "cp932-with-signature"}), "ERR -with-signature（BOM）は utf-8 だけ: cp932-with-signature");
  eq("bad coding", set({coding: "euc-jp"}), "ERR 文字コードは utf-8・utf-8-with-signature・cp932 のどれか（末尾に -unix・-dos を付けてよい）: euc-jp");
  eq("bad eol", set({eol: "mac"}), "ERR 改行は lf・crlf のどれか: mac");
  call("set-buffer-file-coding-system", {coding: "utf-8-dos"});
  eq("set marks modified and echo", [call("buffer-info").modified, TT.echo()], [true, "Coding system: utf-8-dos"]);
  nem.runCommand("set-buffer-file-coding-system"); nem.insert("cp932-dos"); nem.keys("RET");
  eq("interactive split", coding().name, "cp932-dos");
  nem.runCommand("set-buffer-file-coding-system"); nem.insert("-unix"); nem.keys("RET");
  eq("interactive eol only", coding().name, "cp932-unix");

  // revert
  put("r.txt", "日本\n"); open("r.txt");
  nem.insert("zzz");
  call("revert-buffer");
  eq("revert discards", [nem.bufferString(), call("buffer-info").modified, TT.echo()], ["日本\n", false, "Reverted r.txt (utf-8-unix)"]);
  call("revert-buffer-with-coding-system", {coding: "cp932"});
  eq("revert with coding", [coding().coding, nem.bufferString() !== "日本\n"], ["cp932", true]);
  call("revert-buffer");
  eq("explicit read coding remembered", coding().coding, "cp932");
  call("revert-buffer-with-coding-system", {coding: ""});
  eq("empty coding redetects", [coding().coding, nem.bufferString()], ["utf-8", "日本\n"]);
  call("revert-buffer");
  eq("forgot explicit", coding().coding, "utf-8");
  call("set-buffer-file-coding-system", {coding: "cp932", eol: "crlf"});
  call("revert-buffer");
  eq("revert echo shows read coding", TT.echo(), "Reverted r.txt (utf-8-unix)");
  eq("save-side explicit kept", [coding().name, nem.bufferString()], ["cp932-dos", "日本\n"]);
  TT.buffer("nofile2");
  eq("revert no file", call("revert-buffer"), "ERR このバッファは読み直せません");
  // ポイントは同じ位置を末尾で切る
  open("r.txt"); nem.gotoChar(3); call("revert-buffer");
  eq("revert point", nem.point(), 3);

  // §3.5 フック
  const got = [];
  nem.addHook("after-save-hook", "f", function (b) { got.push("save:" + b); });
  nem.addHook("find-file-hook", "f", function (b) { got.push("find:" + b); });
  open("hooked-new.txt");
  nem.insert("1"); call("save-buffer"); call("save-buffer");
  eq("hooks", got.slice(), ["find:hooked-new.txt", "save:hooked-new.txt"]);
  nem.removeHook("after-save-hook", "f"); nem.removeHook("find-file-hook", "f");

  // §3.4 ディレクトリは dired
  call("find-file", {path: dir});
  eq("directory opens dired", call("mode-info").major, "dired-mode");
})();
//@step {"call": "create-file", "args": {"path": "{tmp}/w.txt", "text": "a\nb\n"}}
//@step {"call": "set-buffer-file-coding-system", "args": {"coding": "utf-8-with-signature-dos"}}
//@step {"call": "save-buffer"}
//@step {"readFile": "w.txt", "expect": "77u/YQ0KYg0K"}
//@step {"call": "set-buffer-file-coding-system", "args": {"coding": "cp932", "eol": "lf"}}
//@step {"call": "erase-buffer"}
//@step {"call": "insert", "args": {"text": "表①～\n"}}
//@step {"call": "save-buffer"}
//@step {"readFile": "w.txt", "expect": "lVyHQIFgCg=="}
