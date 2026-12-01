// 起動の包み（試作）。文書が作られるたびに最初に走る。
// 1) 同期の口（hostObjects.sync）と、マイクロタスクを流し切った後を知るための MessageChannel を閉包に取る
// 2) B8: 大域の名前を記録し、ECMAScript の組み込み以外の名前を消せるだけ消す（JavaScriptCore の素の大域に近づける）
// 3) nem・ne・console・__nemEntry を置く
(function () {
  "use strict";
  const g = globalThis;
  const H = g.chrome.webview.hostObjects.sync.nem;
  const MC = g.MessageChannel;
  const perf = g.performance;
  const perfNow = function () { return perf.now(); };
  const probe = { Worker: g.Worker, Blob: g.Blob, URL: g.URL, ShadowRealm: g.ShadowRealm, SharedArrayBuffer: g.SharedArrayBuffer,
                  crossOriginIsolated: g.crossOriginIsolated, Atomics: g.Atomics };
  const fns = [];
  function reg(f) { fns.push(f); return fns.length - 1; }
  function runFn(id, args) {
    try {
      const v = fns[id].apply(null, args);
      return "R" + (v === undefined ? "null" : JSON.stringify(v));
    } catch (e) { return "E" + "JS error: " + String(e); }
  }
  // JS → nem。答えが "C<id>\x1f<args>" なら、その関数を呼んで結果を "ret" で返す（折り返し）
  function inv(op, a, b) {
    let r = H.invoke(op, a === undefined ? "" : String(a), b === undefined ? "" : String(b));
    while (r.charCodeAt(0) === 67) {
      const i = r.indexOf("\x1f");
      const out = runFn(+r.slice(1, i), JSON.parse(r.slice(i + 1)));
      r = H.invoke("ret", out, "");
    }
    if (r.charCodeAt(0) === 69) throw new Error(r.slice(1));
    return r.slice(1);
  }
  // nem → JS の入口（入れ子でない時）。関数を呼び、MessageChannel の 1 手でマイクロタスクを流し切ってから答える
  function entry(id, args) {
    let out, st = null, isP = false;
    try {
      const v = fns[id].apply(null, args);
      if (v && typeof v.then === "function") {
        isP = true;
        v.then(function (x) { st = { ok: x }; }, function (e) { st = { err: e }; });
        out = "Rnull";
      } else out = "R" + (v === undefined ? "null" : JSON.stringify(v));
    } catch (e) { out = "EJS error: " + String(e); }
    const ch = new MC();
    ch.port1.onmessage = function () {
      ch.port1.close();
      if (isP && st && st.err !== undefined) out = "EJS error（async）: " + String(st.err);
      H.invoke("ret", out, "");
    };
    ch.port2.postMessage(0);
  }

  // ---- B8: 名前を数えて消す
  const ES = new Set(["Object", "Function", "Array", "Number", "parseFloat", "parseInt", "Infinity", "NaN", "undefined",
    "Boolean", "String", "Symbol", "Date", "Promise", "RegExp", "Error", "AggregateError", "EvalError", "RangeError",
    "ReferenceError", "SyntaxError", "TypeError", "URIError", "globalThis", "JSON", "Math", "Intl", "ArrayBuffer",
    "Atomics", "Uint8Array", "Int8Array", "Uint16Array", "Int16Array", "Uint32Array", "Int32Array", "Float32Array",
    "Float64Array", "Uint8ClampedArray", "BigUint64Array", "BigInt64Array", "Float16Array", "DataView", "Map", "BigInt",
    "Set", "WeakMap", "WeakSet", "Proxy", "Reflect", "FinalizationRegistry", "WeakRef", "decodeURI",
    "decodeURIComponent", "encodeURI", "encodeURIComponent", "escape", "unescape", "eval", "isFinite", "isNaN",
    "SharedArrayBuffer", "Iterator", "WebAssembly", "console", "DisposableStack", "AsyncDisposableStack",
    "SuppressedError"]);
  const before = { own: Object.getOwnPropertyNames(g), chain: [] };
  for (let p = Object.getPrototypeOf(g); p && p !== Object.prototype; p = Object.getPrototypeOf(p)) {
    let tag = ""; try { tag = Object.prototype.toString.call(p); } catch (e) {}
    before.chain.push([tag, Object.getOwnPropertyNames(p)]);
  }
  const failed = [];
  for (const n of before.own) {
    if (ES.has(n) || n === "chrome") continue;   // hostObjects の代理は大域の chrome を後から引く（消すと nem.* が動かない・実測）
    try { if (!delete g[n]) failed.push(n); } catch (e) { failed.push(n); }
  }
  const nem = {
    __inv: inv, __reg: reg, __now: perfNow, __probe: probe, __H: H,
    message: function (t) { inv("message", String(t)); },
    call: function (name, args) {
      const r = inv("call", String(name), JSON.stringify(args === undefined ? {} : args));
      return r === "" ? undefined : JSON.parse(r);
    },
    defineCommand: function (name, fn, doc) { inv("defineCommand", String(name), String(reg(fn))); },
    defineOption: function (spec) { inv("defineOption", String(spec.name), JSON.stringify(spec.default)); },
    getOption: function (name) { return JSON.parse(inv("getOption", String(name))); },
    lineText: function (n) { return inv("lineText", String(n)); },
    lineCount: function () { return +inv("lineCount"); },
    point: function () { return +inv("point"); },
    insert: function (t) { inv("insert", String(t)); },
    defineMajorMode: function (spec) {
      const o = spec.options || {};
      inv("defineMajorMode", String(spec.name), [spec.indent ? reg(spec.indent) : "", spec.electric || "",
        o["tab-width"] === undefined ? "" : o["tab-width"], o["indent-tabs-mode"] === undefined ? "" : o["indent-tabs-mode"]].join("|"));
    },
  };
  Object.defineProperty(g, "__nemEntry", { value: entry, configurable: true, writable: true });
  g.nem = nem; g.ne = nem;
  const logger = function () { nem.message(Array.prototype.join.call(arguments, " ")); };
  g.console = { log: logger, error: logger };
  g.__b8 = { before: before, failed: failed, after: Object.getOwnPropertyNames(g) };
})();
