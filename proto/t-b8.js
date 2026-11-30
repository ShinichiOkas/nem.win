// B8: 頁の大域とトップレベルの var・function の名前の衝突（基準は「素の大域での ECMAScript の意味」。JavaScriptCore はここでは測れない）
// 名前ごとに 3 つの形を、別々の classic script（ExecuteScript）として評価する:
//   F1: var N;            N === undefined
//   F2: var N = 1;        N === 1
//   F3: function N() {}   typeof N === "function"
(function () {
  const b8 = globalThis.__b8;
  const ident = /^[A-Za-z_$][A-Za-z0-9_$]*$/;
  const ES = new Set(["Object", "Function", "Array", "Number", "parseFloat", "parseInt", "Infinity", "NaN", "undefined",
    "Boolean", "String", "Symbol", "Date", "Promise", "RegExp", "Error", "AggregateError", "EvalError", "RangeError",
    "ReferenceError", "SyntaxError", "TypeError", "URIError", "globalThis", "JSON", "Math", "Intl", "ArrayBuffer",
    "Atomics", "Uint8Array", "Int8Array", "Uint16Array", "Int16Array", "Uint32Array", "Int32Array", "Float32Array",
    "Float64Array", "Uint8ClampedArray", "BigUint64Array", "BigInt64Array", "Float16Array", "DataView", "Map", "BigInt",
    "Set", "WeakMap", "WeakSet", "Proxy", "Reflect", "FinalizationRegistry", "WeakRef", "decodeURI",
    "decodeURIComponent", "encodeURI", "encodeURIComponent", "escape", "unescape", "eval", "isFinite", "isNaN",
    "SharedArrayBuffer", "Iterator", "WebAssembly", "console", "DisposableStack", "AsyncDisposableStack",
    "SuppressedError", "nem", "ne", "__nemEntry", "__b8"]);
  const cand = new Set();
  for (const n of b8.before.own) if (!ES.has(n) && ident.test(n)) cand.add(n);
  for (const [tag, names] of b8.before.chain) for (const n of names) if (!ES.has(n) && ident.test(n)) cand.add(n);
  const failedSet = new Set(b8.failed.concat(["chrome"]));
  const normal = [...cand].filter(n => !failedSet.has(n)).sort();
  const last = [...cand].filter(n => failedSet.has(n)).sort((a, b) => ((a === "location") * 1 + (a === "chrome") * 2) - ((b === "location") * 1 + (b === "chrome") * 2));
  nem.message("B8 SUMMARY own=" + b8.before.own.length + " chain=" + JSON.stringify(b8.before.chain.map(c => [c[0], c[1].length])) +
              " candidates=" + cand.size + " undeletable=" + JSON.stringify(b8.failed) +
              " afterOwn=" + b8.after.length + " afterNonES=" + JSON.stringify(b8.after.filter(n => !ES.has(n))));
  const forms = (N) => [
    ["F1", "var " + N + "; (" + N + " === undefined)"],
    ["F2", "var " + N + " = 1; (" + N + " === 1)"],
    ["F3", "function " + N + "() {}; (typeof " + N + " === \"function\")"],
  ];
  for (const N of normal.concat(last)) for (const [f, src] of forms(N))
    nem.__inv("later", "script", "B8:" + f + ":" + N + "\x1f" + src);
  // 頁の realm が生きているか（location の後）
  nem.__inv("later", "script", "B8:alive\x1f(typeof nem === 'object' && typeof __nemEntry === 'function')");

  // ---- W-2 の中の別の実行の場の下調べ
  const P = nem.__probe;
  nem.message("PROBE ShadowRealm=" + typeof P.ShadowRealm + " SAB=" + typeof P.SharedArrayBuffer + " crossOriginIsolated=" + P.crossOriginIsolated +
              " Worker=" + typeof P.Worker);
  if (typeof P.ShadowRealm === "function") {
    try {
      const r = new P.ShadowRealm();
      const names = r.evaluate("Object.getOwnPropertyNames(globalThis).join(',')");
      r.evaluate("let __a = 1;");
      const vis = r.evaluate("__a");
      let dup = "no error";
      try { r.evaluate("const __c = 1;"); r.evaluate("const __c = 2;"); } catch (e) { dup = String(e); }
      r.evaluate("(f) => { globalThis.__h = f; }")(function (op, a) { return nem.__H.invoke(op, a, ""); });
      const echo = r.evaluate("__h('echo', 'x')");
      let err = ""; try { r.evaluate("\n\nthrow new Error('boom')"); } catch (e) { err = String(e) + " | stack=" + String(e.stack).slice(0, 120); }
      const coll = {};
      for (const N of ["location", "top", "window", "document", "name", "status", "self", "parent", "length", "event"]) {
        try { coll[N] = [r.evaluate("var " + N + " = 1; " + N + " === 1"), r.evaluate("function " + N + "() {}; typeof " + N + " === 'function'")]; }
        catch (e) { coll[N] = String(e); }
      }
      const t0 = nem.__now(); r.evaluate("for (let i = 0; i < 2000; i++) __h('echo', 'x');"); const dt = nem.__now() - t0;
      nem.message("SR names=" + names + " | letVisible=" + vis + " | dupConst=" + dup + " | echo=" + echo + " | err=" + err +
                  " | collisions=" + JSON.stringify(coll) + " | syncCall avg=" + (dt / 2000).toFixed(4) + " ms");
    } catch (e) { nem.message("SR ERROR " + String(e)); }
  }
  if (typeof P.Worker === "function") {
    const wsrc = `
      const g = self; const post = postMessage.bind(self); const imp = importScripts.bind(self);
      const B = Blob, U = URL;
      const res = { chrome: typeof chrome, wv: (typeof chrome !== "undefined" && chrome.webview) ? Object.getOwnPropertyNames(chrome.webview) : null,
                    hostObjects: (typeof chrome !== "undefined" && chrome.webview && chrome.webview.hostObjects) ? "yes" : "no",
                    xhr: typeof XMLHttpRequest, sab: typeof SharedArrayBuffer, coi: self.crossOriginIsolated };
      const ES = new Set(${JSON.stringify([...ES])});
      const own = Object.getOwnPropertyNames(g); const chain = [];
      for (let p = Object.getPrototypeOf(g); p && p !== Object.prototype; p = Object.getPrototypeOf(p)) chain.push(Object.getOwnPropertyNames(p));
      const failed = [];
      for (const n of own) { if (ES.has(n)) continue; try { if (!delete g[n]) failed.push(n); } catch (e) { failed.push(n); } }
      const cand = new Set(); const id = /^[A-Za-z_$][A-Za-z0-9_$]*$/;
      for (const n of own) if (!ES.has(n) && id.test(n)) cand.add(n);
      for (const c of chain) for (const n of c) if (!ES.has(n) && id.test(n)) cand.add(n);
      const bad = [];
      const run = (src) => { globalThis.__r = "unset"; try { imp(U.createObjectURL(new B([src]))); return String(globalThis.__r); } catch (e) { return "E " + String(e); } };
      for (const N of [...cand].sort()) {
        const r1 = run("var " + N + "; globalThis.__r = (" + N + " === undefined);");
        const r2 = run("var " + N + " = 1; globalThis.__r = (" + N + " === 1);");
        const r3 = run("function " + N + "() {}; globalThis.__r = (typeof " + N + " === 'function');");
        if (r1 !== "true" || r2 !== "true" || r3 !== "true") bad.push([N, r1, r2, r3]);
      }
      let d1 = "", d2 = "";
      d1 = run("let __lv = 5; globalThis.__r = 1;"); d2 = run("globalThis.__r = __lv;");
      const dupc = run("const __dc = 1; globalThis.__r = 1;") + " / " + run("const __dc = 2; globalThis.__r = 2;");
      res.own = own.length; res.failed = failed; res.cand = cand.size; res.bad = bad; res.letVisible = d2; res.dupConst = dupc;
      post(JSON.stringify(res));`;
    const w = new P.Worker(P.URL.createObjectURL(new P.Blob([wsrc])));
    w.onmessage = function (e) { nem.message("WORKER " + e.data); };
    w.onerror = function (e) { nem.message("WORKER ERROR " + (e.message || String(e))); };
  }
  nem.__inv("later", "quit", "");
})();
