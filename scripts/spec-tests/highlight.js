// options-modes §3（期待は Highlight.swift・nem-selftest「色付け」「Markdown のモード」。行に当てる処理は nem.highlight で見る）
(function () {
  const eq = TT.eq, ok = TT.ok, err = TT.err;
  function sp(face, text) { return "<span class=\"f-" + face + "\">" + text + "</span>"; }
  const hl = function (code, lang) { return nem.highlight(code, lang); };

  // §3.2 第 1 段と §3.3 第 2 段（c-mode）。見た目が同じ顔は名前の順で最初の名前（constant = number、type = builtin）
  eq("preprocessor", hl("#include <stdio.h>", "c").indexOf(sp("error", "#include")), 0);
  eq("block comment over lines", hl("/* a\n b */ x", "c"), sp("comment", "/* a") + "\n" + sp("comment", " b */") + " x");
  eq("string with escape then line comment", hl("\"q\\\"if\"; // c", "c"), sp("string", "\"q\\\"if\"") + "; " + sp("comment", "// c"));
  eq("number", hl("x = 42.5f;", "c"), "x = " + sp("constant", "42.5f") + ";");
  eq("number in word", hl("a1b", "c"), "a1b");
  eq("keyword not overwritten by function pattern", hl("return f(1);", "c"),
     sp("keyword", "return") + " " + sp("function-name", "f") + "(" + sp("constant", "1") + ");");
  eq("emoji before keyword", hl("😀 return f(1);", "c"),
     "😀 " + sp("keyword", "return") + " " + sp("function-name", "f") + "(" + sp("constant", "1") + ");");
  eq("unterminated string stops at eol", hl("\"abc\nx", "c"), sp("string", "\"abc") + "\nx");
  eq("keyword is case sensitive", hl("RETURN Return", "c"), "RETURN Return");

  // §3.1 宣言の鍵
  nem.defineMajorMode({name: "k-mode", syntax: {lineComment: ["#", ";"], strings: "'", escape: "", numbers: false, wordChars: "-",
                       keywords: {keyword: ["foo-bar"]}}});
  eq("two line comments", hl("a ; b\n# c", "k"), "a " + sp("comment", "; b") + "\n" + sp("comment", "# c"));
  eq("no escape", hl("'a\\' x", "k"), sp("string", "'a\\'") + " x");
  eq("numbers false and wordChars", hl("foo-bar 12", "k"), sp("keyword", "foo-bar") + " 12");
  // faces は組の番号の数の順、exclusive は先の規則が勝つ
  nem.defineMajorMode({name: "g-mode", syntax: {patterns: [{match: "(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)(k)", faces: {"10": "type", "2": "string", "11": "keyword", "1": "comment"}}]}});
  eq("faces groups", hl("abcdefghijk", "g"), sp("comment", "a") + sp("string", "b") + "cdefghi" + sp("builtin", "j") + sp("keyword", "k"));
  nem.defineMajorMode({name: "ow-mode", syntax: {patterns: [{match: "abc", face: "string"}, {match: "b", face: "keyword"}]}});
  eq("later pattern overwrites", hl("abc", "ow"), sp("string", "a") + sp("keyword", "b") + sp("string", "c"));
  nem.defineMajorMode({name: "ex-mode", syntax: {exclusive: true, patterns: [{match: "abc", face: "string"}, {match: "b", face: "keyword"}]}});
  eq("exclusive: earlier wins", hl("abc", "ex"), sp("string", "abc"));
  nem.defineMajorMode({name: "lb-mode", syntax: {patterns: [{match: "(?<=\\$)(\\w+)", group: 1, face: "keyword"}, {match: "^x$", face: "string"}, {match: "(\\*)\\w+\\1", face: "type"}]}});
  eq("lookbehind, anchors per line, backref", hl("$ab\nx\n*q* y", "lb"), "$" + sp("keyword", "ab") + "\n" + sp("string", "x") + "\n" + sp("builtin", "*q*") + " y");
  nem.defineMajorMode({name: "uf-mode", syntax: {patterns: [{match: "z", face: "no-such-face"}]}});
  eq("unknown face is plain", hl("azb", "uf"), "azb");
  const bad = function (syntax) { return err(function () { nem.defineMajorMode({name: "bad-mode", syntax: syntax}); }); };
  eq("no match", bad({patterns: [{face: "x"}]}), "Error: bad-mode: patterns の各項目には match が要ります");
  eq("no face", bad({patterns: [{match: "a"}]}), "Error: bad-mode: patterns の各項目には face か faces が要ります: a");
  eq("faces key", bad({patterns: [{match: "a", faces: {x: "bold"}}]}), "Error: bad-mode: faces の鍵は組の番号: x");
  eq("faces value", bad({patterns: [{match: "a", faces: {"1": 2}}]}), "Error: bad-mode: faces の値は顔の名前（文字列）: 1");
  eq("blockComment", bad({blockComment: ["/*"]}), "Error: bad-mode: blockComment は [開き, 閉じ] の 2 つ");
  eq("codeBlock keys", bad({codeBlock: {begin: "x"}}), "Error: bad-mode: codeBlock には begin と end が要ります");
  eq("codeBlock regex", bad({codeBlock: {begin: "(", end: "x"}}), "Error: bad-mode: codeBlock の正規表現が読めません");
  eq("keywords object", bad({keywords: [1]}), "Error: bad-mode: keywords はオブジェクト（顔の名前 → 語の配列）");
  eq("bad mode not defined", TT.call("bad-mode"), "ERR bad-mode は定義されていません");

  // §2.2 syntax は子 → 親で最初の物（合成しない）
  nem.defineMajorMode({name: "child-c-mode", parent: "c-mode"});
  eq("child inherits syntax", hl("return", "child-c"), sp("keyword", "return"));
  nem.defineMajorMode({name: "child2-c-mode", parent: "c-mode", syntax: {keywords: {keyword: ["zz"]}}});
  eq("child replaces syntax", hl("return zz", "child2-c"), "return " + sp("keyword", "zz"));

  // setFace で見た目が変われば、クラス名の引き方も変わる
  nem.setFace("my-face", {fg: "#010203"});
  nem.defineMajorMode({name: "mf-mode", syntax: {keywords: {"my-face": ["q"]}}});
  eq("new face usable in syntax", hl("q", "mf"), sp("my-face", "q"));
  nem.setFace("empty-face", {});
  nem.defineMajorMode({name: "ef-mode", syntax: {keywords: {"empty-face": ["q"]}}});
  eq("face with no look is not wrapped", hl("q", "ef"), "q");

  // setModeSyntax は規則だけを置き換える
  nem.setModeSyntax("k-mode", {keywords: {keyword: ["new"]}});
  eq("setModeSyntax replaces", hl("new # x", "k"), sp("keyword", "new") + " # x");

  // §3.5 / markdown の規則（nem.highlight の lang）
  const md = hl("# Title\nSome **bold** and `co*de*`.\n- item", "md");
  ok("md heading", md.indexOf(sp("heading-1", "Title")) >= 0, md);
  ok("md markup bold", md.indexOf(sp("bold", "bold")) >= 0, md);
  ok("md inline code wins", md.indexOf("co*de*") >= 0 && md.indexOf(sp("italic", "de")) < 0, md);
})();
