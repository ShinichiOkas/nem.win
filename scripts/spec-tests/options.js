// options-modes §1・js-api §3.3（期待は Options.swift・Scripting.swift・nem-selftest「設定項目」）
(function () {
  // §1.5 型の推定・範囲・群
  nem.defineOption({name: "my-width", default: 70, doc: "test", scope: "buffer"});
  function decl(n) { return nem.call("list-options").filter(function (o) { return o.name === n; })[0]; }
  TT.eq("defineOption infers integer", decl("my-width"),
        {name: "my-width", type: "integer", value: 70, default: 70, doc: "test", scope: "buffer", group: "user", local: false});
  nem.defineOption({name: "t-b", default: true});
  nem.defineOption({name: "t-s", default: "x"});
  nem.defineOption({name: "t-l", default: [1]});
  nem.defineOption({name: "t-o", default: {a: 1}});
  nem.defineOption({name: "t-n"});
  TT.eq("infer types", ["t-b", "t-s", "t-l", "t-o", "t-n"].map(function (n) { return decl(n).type; }),
        ["boolean", "string", "array", "object", "any"]);
  TT.eq("scope default global", decl("t-b").scope, "global");
  TT.eq("name missing", TT.err(function () { nem.defineOption({default: 1}); }), "Error: defineOption: name が要ります");
  TT.eq("bad type", TT.err(function () { nem.defineOption({name: "t-x", type: "float"}); }),
        "Error: defineOption: type は integer・string・boolean・array・object・any のどれか: float");
  TT.eq("non-string type is ignored", TT.err(function () { nem.defineOption({name: "t-y", type: 3, default: 2}); }), "no error");
  TT.eq("non-string type infers", decl("t-y").type, "integer");
  TT.eq("default mismatch", TT.err(function () { nem.defineOption({name: "t-z", type: "integer", default: "a"}); }),
        "Error: t-z: 既定値 \"a\" は integer ではありません");
  TT.eq("decimal default becomes null", TT.err(function () { nem.defineOption({name: "t-d", default: 1.5}); }), "no error");
  TT.eq("decimal default type any", decl("t-d").type, "any");

  // §1.3
  nem.setOption("my-width", 80);
  TT.eq("set/get", nem.getOption("my-width"), 80);
  TT.eq("set type error", TT.err(function () { nem.setOption("my-width", "x"); }), "Error: my-width は integer です（\"x\"）");
  TT.eq("set decimal is null", TT.err(function () { nem.setOption("my-width", 1.5); }), "Error: my-width は integer です（null）");
  TT.eq("set undefined is null", TT.err(function () { nem.setOption("my-width"); }), "Error: my-width は integer です（null）");
  TT.eq("set unknown", TT.err(function () { nem.setOption("no-such", 1); }), "Error: 設定項目がありません: no-such");
  TT.eq("get unknown", TT.err(function () { nem.getOption("no-such"); }), "Error: 設定項目がありません: no-such");
  TT.eq("global local", TT.err(function () { nem.setOption("font-size", 14, true); }), "Error: font-size はバッファごとに設定できません");
  nem.setOption("any" === "x" ? "" : "t-n", {k: [true, null, "s"]});
  TT.eq("any object round trip", nem.getOption("t-n"), {k: [true, null, "s"]});
  const got = nem.getOption("t-n"); got.k.push(1);
  TT.eq("getOption returns a copy", nem.getOption("t-n"), {k: [true, null, "s"]});

  // §1.2 バッファごと → 全体 → 既定
  TT.buffer("*opt-a*");
  nem.setOption("my-width", 2, true);
  TT.eq("local value", nem.getOption("my-width"), 2);
  nem.setOption("my-width", 90);
  TT.eq("local wins over global", nem.getOption("my-width"), 2);
  TT.eq("list local flag", decl("my-width").local, true);
  TT.buffer("*opt-b*");
  TT.eq("other buffer sees global", nem.getOption("my-width"), 90);

  // §1.1 同じ名前の宣言し直しは値を残す。型を変えれば合わない値を捨てる
  nem.defineOption({name: "my-width", default: 60, scope: "buffer"});
  TT.eq("redefine keeps global", nem.getOption("my-width"), 90);
  nem.message("");
  nem.defineOption({name: "my-width", type: "string", default: "w", scope: "buffer"});
  TT.eq("redeclare with another type drops", nem.getOption("my-width"), "w");
  TT.eq("drop is echoed", TT.echo(), "型の合わない設定の値を捨てました: my-width（90 は string ではない）");
  TT.buffer("*opt-a*");
  TT.eq("local of other type dropped", nem.getOption("my-width"), "w");

  // §1.4 コマンド
  TT.eq("get-option", nem.call("get-option", {name: "tab-width"}), 8);
  TT.eq("get-option unknown", TT.err(function () { nem.call("get-option", {name: "zz"}); }), "Error: 設定項目がありません: zz");
  nem.call("set-option", {name: "tab-width", value: 4});
  TT.eq("set-option echo", TT.echo(), "tab-width = 4");
  nem.call("set-option", {name: "indent-tabs-mode", value: true});
  TT.eq("set-option echo bool", TT.echo(), "indent-tabs-mode = t");
  nem.call("set-option", {name: "indent-tabs-mode", value: false});
  TT.eq("set-option echo nil", TT.echo(), "indent-tabs-mode = nil");
  nem.defineOption({name: "t-obj", type: "object", default: {}});
  nem.call("set-option", {name: "t-obj", value: {b: "a/b", a: [1, "x"]}});
  TT.eq("echo json sorted no slash escape", TT.echo(), "t-obj = {\"a\":[1,\"x\"],\"b\":\"a/b\"}");
  const names = nem.call("list-options").map(function (o) { return o.name; });
  TT.eq("list-options sorted", names, names.slice().sort());
  nem.call("describe-option", {name: "tab-width"});
  nem.call("switch-to-buffer", {name: "*Help*"});
  TT.eq("describe-option text", nem.bufferString().replace(/\n$/, ""),
        "tab-width  (integer・バッファごと・editing)\n\n値: 4\n既定値: 8\n\nタブ文字の幅（桁数）\n\nM-x set-option で変える（C-u をつけるとこのバッファだけ）。");

  // §1.4 対話の入力
  TT.buffer("*opt-c*");
  nem.runCommand("set-option");
  nem.keys("t a b - w i d t h RET");
  TT.eq("prompt for value", nem.bufferString(), "");
  nem.insert(" 6 "); nem.keys("RET");
  TT.eq("interactive integer", nem.getOption("tab-width"), 6);
  nem.runCommand("set-option"); nem.keys("t a b - w i d t h RET"); nem.insert(" x "); nem.keys("RET");
  TT.eq("integer parse error", TT.echo(), "tab-width は整数です: x");
  nem.runCommand("set-option"); nem.keys("i n d e n t - t a b s - m o d e RET"); nem.insert("ON"); nem.keys("RET");
  TT.eq("interactive bool", nem.getOption("indent-tabs-mode"), true);
  nem.runCommand("set-option"); nem.keys("i n d e n t - t a b s - m o d e RET"); nem.insert("maybe"); nem.keys("RET");
  TT.eq("bool parse error", TT.echo(), "indent-tabs-mode は真偽値です（t / nil）: maybe");
  nem.runCommand("set-option"); nem.keys("t - o b j RET"); nem.insert("{bad"); nem.keys("RET");
  TT.eq("json parse error", TT.echo(), "t-obj は JSON で書きます: {bad");
  // 名前の問いは一致必須・SPC で補完（§1.4。set-option・describe-option・customize-option）
  ["set-option", "describe-option", "customize-option"].forEach(function (c) {
    nem.runCommand(c); nem.insert("no-such-option"); nem.keys("RET");
    const stayed = nem.bufferString();
    nem.keys("C-g");
    TT.eq(c + " requires a match", stayed, "no-such-option");
    nem.runCommand(c); nem.insert("fill"); nem.insert(" ");
    const completed = nem.bufferString();
    nem.keys("C-g");
    TT.ok(c + " SPC completes by word", completed.indexOf("fill-") === 0, completed);
  });
  // C-u で local
  nem.keys("C-u M-x"); nem.insert("set-option"); nem.keys("RET t a b - w i d t h RET"); nem.insert("3"); nem.keys("RET");
  TT.eq("C-u set-option local", decl("tab-width").local, true);
  TT.eq("C-u set-option local value", nem.getOption("tab-width"), 3);
})();
