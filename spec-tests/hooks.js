// options-modes §2.5・js-api §1.3・§2・§3.0・§3.5（期待は Editor.swift findFile・save、Modes.swift runHooks、mac-behavior §2）
(function () {
  const call = TT.call, eq = TT.eq, ok = TT.ok, err = TT.err;
  const dir = call("pwd").split("\\").join("/").replace(/\/$/, "");
  // 窓に出さない経路（create-file）のフックでは、いまのバッファは開いたバッファではない
  TT.buffer("before");
  const seen = [];
  nem.addHook("find-file-hook", "s", function (b) { seen.push(b + "/" + nem.bufferName()); });
  nem.findFile(dir + "/shown.txt");
  eq("displayed route: current is the opened buffer", seen.slice(), ["shown.txt/shown.txt"]);
  nem.removeHook("find-file-hook", "s");
  TT.buffer("before2");
  seen.length = 0;
  nem.addHook("find-file-hook", "s", function (b) { seen.push(b + "/" + nem.bufferName()); });
  call("create-file", {path: dir + "/made.txt", text: "m"});
  eq("hidden route: current is the previous buffer", seen.slice(), ["made.txt/before2"]);
  nem.removeHook("find-file-hook", "s");

  // setBufferText の新しいバッファは作業のバッファのディレクトリを受け継ぐ
  call("create-file", {path: dir + "/sub/in-sub.txt", text: "x"});
  nem.findFile(dir + "/sub/in-sub.txt");
  nem.keys("M-x");
  nem.setBufferText("*from-minibuffer*", "");
  nem.keys("C-g");
  nem.call("switch-to-buffer", {name: "*from-minibuffer*"});
  ok("new buffer inherits working directory", /[\\\/]sub[\\\/]?$/.test(call("pwd")), call("pwd"));
  call("cd", {directory: dir});

  // 行の区切りの CR LF（setBufferText で入れた物）は 1 文字で行の区切り（js-api §3.0）
  nem.setBufferText("crlf-buf", "a\r\nb");
  nem.call("switch-to-buffer", {name: "crlf-buf"});
  eq("crlf is one position unit", [nem.charCount("a\r\nb"), call("buffer-info").size], [3, 3]);
  eq("crlf lines", [nem.lineCount(), nem.lineStart(1), nem.lineText(1)], [2, 2, "b"]);

  // §2.1 nem.* の例外を JS が捕まえたら、エコーに何も出ない
  TT.buffer("echo-buf");
  nem.message("");
  try { nem.call("forward-char", {count: "x"}); } catch (e) {}
  try { nem.getOption("zz"); } catch (e) {}
  eq("caught nem error leaves echo alone", TT.echo(), "");
  // JS のコマンドの中の例外は、外で捕まえてもエコーに残る（exceptionHandler・§2.2 注意）
  nem.defineCommand("h-throw", function () { throw new Error("inner"); });
  try { nem.call("h-throw"); } catch (e) { eq("nested message", String(e), "Error: JS error: Error: inner"); }
  eq("nested uncaught is echoed", TT.echo(), "JS error: Error: inner");
  // 入れ子の中ではマイクロタスクを流さない: すぐ失敗する async のコマンドは null を返し、後でエコー
  globalThis.nestedAsync = "unset";
  nem.defineCommand("h-async", async function () { throw new Error("nested async"); });
  let r;
  try { r = nem.call("h-async"); } catch (e) { r = "threw " + e.message; }
  eq("nested async returns null", r, null);
  const order = [];
  globalThis.hOrder = order;
  Promise.resolve().then(function () { order.push("micro"); });
  order.push("sync");
})();
//@sleep 100
TT.eq("microtasks run after the outer call", hOrder.slice(), ["sync", "micro"]);
//@step {"call": "eval-expression", "args": {"code": "nem.setTimeout(function () { globalThis.nestedAsync = String(nem.call('h-async')); }, 0); 'set'"}, "expect": "set"}
//@sleep 100
TT.eq("nested async returns null, then echoes", [nestedAsync, TT.echo()], ["null", "JS error（async）: Error: nested async"]);
// eval-expression が返る前にマイクロタスクを流し切る
nem.call("eval-expression", {code: "1"});
//@step {"call": "eval-expression", "args": {"code": "globalThis.mq = []; Promise.resolve().then(function () { mq.push(1); nem.message('from microtask'); }); 'x'"}, "expect": "x"}
//@step {"call": "eval-expression", "args": {"code": "mq.length"}, "expect": "1"}
//@step {"call": "eval-expression", "args": {"code": "nem.defineCommand('h-micro', function () { Promise.resolve().then(function () { nem.setBufferText('*micro*', 'ran'); }); }); 'x'"}, "expect": "x"}
//@step {"call": "h-micro"}
//@step {"call": "buffer-lines", "args": {"buffer": "*micro*"}, "expect": "*micro*: 1-1 行目 / 全 1 行\n1| ran\n"}
(function () {
  // フックは足した順。同じ id は消してから末尾に足す
  const order = [];
  nem.addHook("after-change-major-mode-hook", "a", function () { order.push("a"); });
  nem.addHook("after-change-major-mode-hook", "b", function () { order.push("b"); });
  nem.addHook("after-change-major-mode-hook", "a", function () { order.push("a2"); });
  TT.buffer("hk"); nem.call("text-mode");
  TT.eq("hook order after re-add", order.slice(), ["b", "a2"]);
  // 失敗するフックは外れて、残りは続く
  nem.addHook("after-change-major-mode-hook", "c", function () { order.push("c"); });
  nem.addHook("after-change-major-mode-hook", "b", function () { throw new Error("b bad"); });
  order.length = 0; nem.call("text-mode");
  TT.eq("failing hook echo", TT.echo(), "after-change-major-mode-hook のフック b を外しました: JS error: Error: b bad");
  TT.eq("others keep running", order.slice(), ["a2", "c"]);
  ["a", "b", "c"].forEach(function (id) { nem.removeHook("after-change-major-mode-hook", id); });
})();
(function () {
  // §1.2 大域: ECMAScript の組み込みと nem・ne・console だけ（Web の名前が残らない）。包みの中の名前も見えない
  const es = ["AggregateError", "Array", "ArrayBuffer", "Atomics", "BigInt", "BigInt64Array", "BigUint64Array", "Boolean", "DataView", "Date", "Error",
    "EvalError", "FinalizationRegistry", "Float16Array", "Float32Array", "Float64Array", "Function", "Infinity", "Int16Array", "Int32Array", "Int8Array",
    "Intl", "Iterator", "JSON", "Map", "Math", "NaN", "Number", "Object", "Promise", "Proxy", "RangeError", "ReferenceError", "Reflect", "RegExp", "Set",
    "SharedArrayBuffer", "String", "Symbol", "SyntaxError", "TypeError", "URIError", "Uint16Array", "Uint32Array", "Uint8Array", "Uint8ClampedArray",
    "WeakMap", "WeakRef", "WeakSet", "WebAssembly", "decodeURI", "decodeURIComponent", "encodeURI", "encodeURIComponent", "escape", "eval", "globalThis",
    "isFinite", "isNaN", "parseFloat", "parseInt", "undefined", "unescape", "DisposableStack", "AsyncDisposableStack", "SuppressedError", "console", "nem", "ne"];
  const mine = ["TT", "cIndent", "cSyntax", "withKeywords", "mdToHtml", "hOrder", "nestedAsync", "mq", "constructor"];
  const extra = Object.getOwnPropertyNames(globalThis).filter(function (n) { return es.indexOf(n) < 0 && mine.indexOf(n) < 0; });
  TT.eq("no unexpected globals", extra.sort(), []);
  // 同梱のファイルと例が使う言語の機能（§1.1）
  TT.eq("lookbehind, backref, non-ascii class", [/(?<=a)b/.test("ab"), /(?<!a)b/.test("ab"), /(x)\1/.test("xx"), /[ぁ-ん]/.test("か")], [true, false, true, true]);
})();
