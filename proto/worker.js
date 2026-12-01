// worker の場の起動の包み（試作）。利用者の JS はこの worker の大域で classic script（importScripts）として走る。
// 同期の口: 要求を頁へ postMessage し、SharedArrayBuffer の札を Atomics.wait で待つ（待つのは worker だけ）。
(function () {
  "use strict";
  const g = self;
  const post = g.postMessage.bind(g), addL = g.addEventListener.bind(g), imp = g.importScripts.bind(g);
  const B = g.Blob, U = g.URL, MC = g.MessageChannel, perf = g.performance;
  const W = Atomics.wait, ST = Atomics.store, LD = Atomics.load;
  let flag = null, buf = null;
  function H(op, a, b) {
    ST(flag, 0, 0);
    post([op, a, b]);
    W(flag, 0, 0);
    const n = LD(flag, 1); let s = "";
    for (let i = 0; i < n; i += 8192) s += String.fromCharCode.apply(null, buf.subarray(i, Math.min(n, i + 8192)));
    return s;
  }
  const fns = [];
  function reg(f) { fns.push(f); return fns.length - 1; }
  function runFn(id, args) {
    try {
      const v = fns[id].apply(null, args);
      // 入れ子の中の async: 待たずに null を返し、失敗は後でエコーへ（docs/mac-behavior.md:33 の nem.mac の見立てに合わせる）
      if (v && typeof v.then === "function") { v.then(undefined, function (e) { inv("message", "JS error（async）: " + String(e)); }); return "Rnull"; }
      return "R" + (v === undefined ? "null" : JSON.stringify(v));
    }
    catch (e) { return "EJS error: " + String(e); }
  }
  function inv(op, a, b) {
    let r = H(op, a === undefined ? "" : String(a), b === undefined ? "" : String(b));
    while (r.charCodeAt(0) === 67) {   // "C": 折り返し。入れ子の関数を同期に呼ぶ（マイクロタスクは流さない）
      const i = r.indexOf("\x1f");
      const out = runFn(+r.slice(1, i), JSON.parse(r.slice(i + 1)));
      r = H("ret", out, "");
    }
    if (r.charCodeAt(0) === 69) throw new Error(r.slice(1));
    return r.slice(1);
  }
  // 一番外の入口: 関数を呼び、MessageChannel の 1 手（マイクロタスクを流し切った後）で答える
  function entry(id, args) {
    let out, st = null, isP = false;
    try {
      const v = fns[id].apply(null, args);
      if (v && typeof v.then === "function") { isP = true; v.then(function (x) { st = {ok: x}; }, function (e) { st = {err: e}; }); out = "Rnull"; }
      else out = "R" + (v === undefined ? "null" : JSON.stringify(v));
    } catch (e) { out = "EJS error: " + String(e); }
    const ch = new MC();
    ch.port1.onmessage = function () {
      ch.port1.close();
      if (isP && st && st.err !== undefined) out = "EJS error（async）: " + String(st.err);
      H("ret", out, "");
    };
    ch.port2.postMessage(0);
  }
  // ファイルの読み込み（classic script）。結果は "sret" で返す
  function load(src) {
    let r = "R";
    const url = U.createObjectURL(new B([src], {type: "text/javascript"}));
    let ln = null; const onErr = function (ev) { ln = ev.lineno; ev.preventDefault(); };
    addL("error", onErr);
    try { imp(url); } catch (e) { r = "E" + String(e) + "\x1e" + String(e && e.stack) + "\x1elineno=" + ln; if (e instanceof SyntaxError) post({parse: src}); }
    g.removeEventListener ? 0 : 0;
    U.revokeObjectURL(url);
    return r;
  }
  addL("message", function (e) {
    const d = e.data;
    if (d && d.sab) { flag = new Int32Array(d.sab, 0, 2); buf = new Uint16Array(d.sab, 8); H("ready", "", ""); return; }
    if (typeof d !== "string") return;
    if (d.charCodeAt(0) === 69) {   // "E<id>\x1f<args>"
      const i = d.indexOf("\x1f"); entry(+d.slice(1, i), JSON.parse(d.slice(i + 1)));
    } else if (d.charCodeAt(0) === 83) {   // "S<src>"
      const r = load(d.slice(1));
      const ch = new MC(); ch.port1.onmessage = function () { ch.port1.close(); H("sret", r, ""); }; ch.port2.postMessage(0);
    }
  });

  // ---- B8: 名前を記録して消す
  const ES = new Set(["Object", "Function", "Array", "Number", "parseFloat", "parseInt", "Infinity", "NaN", "undefined",
    "Boolean", "String", "Symbol", "Date", "Promise", "RegExp", "Error", "AggregateError", "EvalError", "RangeError",
    "ReferenceError", "SyntaxError", "TypeError", "URIError", "globalThis", "JSON", "Math", "Intl", "ArrayBuffer",
    "Atomics", "Uint8Array", "Int8Array", "Uint16Array", "Int16Array", "Uint32Array", "Int32Array", "Float32Array",
    "Float64Array", "Uint8ClampedArray", "BigUint64Array", "BigInt64Array", "Float16Array", "DataView", "Map", "BigInt",
    "Set", "WeakMap", "WeakSet", "Proxy", "Reflect", "FinalizationRegistry", "WeakRef", "decodeURI",
    "decodeURIComponent", "encodeURI", "encodeURIComponent", "escape", "unescape", "eval", "isFinite", "isNaN",
    "SharedArrayBuffer", "Iterator", "WebAssembly", "console", "DisposableStack", "AsyncDisposableStack", "SuppressedError"]);
  const before = {own: Object.getOwnPropertyNames(g), chain: []};
  for (let p = Object.getPrototypeOf(g); p && p !== Object.prototype; p = Object.getPrototypeOf(p)) before.chain.push(Object.getOwnPropertyNames(p));
  const failed = [];
  for (const n of before.own) { if (ES.has(n)) continue; try { if (!delete g[n]) failed.push(n); } catch (e) { failed.push(n); } }

  function unconv(v, path) {
    if (v === null || v === undefined || typeof v === "string" || typeof v === "boolean") return null;
    if (typeof v === "number") {
      if (Number.isFinite(v) && Math.trunc(v) === v && Math.abs(v) < 9.2e18) return null;
      return path + " の " + (v !== v ? "nan" : v === Infinity ? "inf" : v === -Infinity ? "-inf" : String(v)) + "（数は整数だけ）";
    }
    if (Array.isArray(v)) { for (let i = 0; i < v.length; i++) { const r = unconv(v[i], path + "[" + i + "]"); if (r) return r; } return null; }
    if (typeof v === "object") { for (const k of Object.keys(v).sort()) { const r = unconv(v[k], path === "" ? k : path + "." + k); if (r) return r; } return null; }
    return path + " の値（" + typeof v + "）は使えません";
  }
  const nem = {
    __inv: inv, __reg: reg, __MC: MC, __now: function () { return perf.now(); }, __load: load, __ES: ES,
    __b8: {before: before, failed: failed},
    message: function (t) { inv("message", String(t)); },
    call: function (name, args) {
      if (args !== undefined && args !== null) {
        if (typeof args !== "object" || Array.isArray(args)) throw new Error(name + ": 引数はオブジェクトで渡す");
        const why = unconv(args, ""); if (why) throw new Error(name + ": 引数 " + why);
      }
      const r = inv("call", String(name), JSON.stringify(args === undefined || args === null ? {} : args));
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
        o["tab-width"] === undefined ? "" : o["tab-width"], o["indent-tabs-mode"] === undefined ? "" : o["indent-tabs-mode"],
        spec.parent || "", spec.preview ? reg(spec.preview) : ""].join("|"));
    },
    highlight: function (text, lang) { return inv("highlight", String(text), String(lang)); },
    findFile: function (path) { inv("findFile", String(path)); },
    addHook: function (hook, fn) { inv("addHook", String(hook), String(reg(fn)));
    },
  };
  Object.defineProperty(nem, "platform", {value: "win", writable: false, enumerable: true});
  g.nem = nem; g.ne = nem;
  const logger = function () { nem.message(Array.prototype.join.call(arguments, " ")); };
  g.console = {log: logger, error: logger};
})();
