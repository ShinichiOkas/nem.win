// 専用の worker の同期の口 その 2: SharedArrayBuffer ＋ Atomics.wait（頁が hostObjects.sync で中核へ取り次ぐ）
// 頁は https://nem.invalid/（WebResourceRequested が返す・COOP/COEP の見出しで cross-origin isolated）で起こす（--https）
(function () {
  const P = nem.__probe;
  nem.message("SAB-PROBE coi=" + P.crossOriginIsolated + " SAB=" + typeof P.SharedArrayBuffer);
  if (typeof P.SharedArrayBuffer !== "function") { nem.__inv("later", "quit", ""); return; }
  const sab = new P.SharedArrayBuffer(8 + 2 * 65536);
  const flag = new Int32Array(sab, 0, 2);
  const buf = new Uint16Array(sab, 8, 65536);
  const ES = ["Object", "Function", "Array", "Number", "parseFloat", "parseInt", "Infinity", "NaN", "undefined",
    "Boolean", "String", "Symbol", "Date", "Promise", "RegExp", "Error", "AggregateError", "EvalError", "RangeError",
    "ReferenceError", "SyntaxError", "TypeError", "URIError", "globalThis", "JSON", "Math", "Intl", "ArrayBuffer",
    "Atomics", "Uint8Array", "Int8Array", "Uint16Array", "Int16Array", "Uint32Array", "Int32Array", "Float32Array",
    "Float64Array", "Uint8ClampedArray", "BigUint64Array", "BigInt64Array", "Float16Array", "DataView", "Map", "BigInt",
    "Set", "WeakMap", "WeakSet", "Proxy", "Reflect", "FinalizationRegistry", "WeakRef", "decodeURI",
    "decodeURIComponent", "encodeURI", "encodeURIComponent", "escape", "unescape", "eval", "isFinite", "isNaN",
    "SharedArrayBuffer", "Iterator", "WebAssembly", "console", "DisposableStack", "AsyncDisposableStack", "SuppressedError"];
  // 1 つの形で全部: 要る物を閉包に取る → 名前を消す → 3 つの形 → classic script → SharedArrayBuffer の同期の呼び出し
  const wsrc = `(function () {
    const g = self, postMessage = self.postMessage.bind(self), imp = self.importScripts.bind(self), B = Blob, U = URL;
    const perf = self.performance, addL = self.addEventListener.bind(self);
    let flag, buf;
    addL("message", function (e) { try { if (e.data && e.data.sab) { flag = new Int32Array(e.data.sab, 0, 2); buf = new Uint16Array(e.data.sab, 8, 65536); run(); } } catch (x) { postMessage({done: "ERR " + String(x)}); } });
    const ES = new Set(${JSON.stringify(ES)});
    const own = Object.getOwnPropertyNames(g); const chain = [];
    for (let p = Object.getPrototypeOf(g); p && p !== Object.prototype; p = Object.getPrototypeOf(p)) chain.push(Object.getOwnPropertyNames(p));
    const failed = [];
    for (const n of own) { if (ES.has(n)) continue; try { if (!delete g[n]) failed.push(n); } catch (e) { failed.push(n); } }
    const cand = new Set(); const idr = /^[A-Za-z_$][A-Za-z0-9_$]*$/;
    for (const n of own) if (!ES.has(n) && idr.test(n)) cand.add(n);
    for (const c of chain) for (const n of c) if (!ES.has(n) && idr.test(n)) cand.add(n);
    const runS = (src) => { globalThis.__r = "unset"; try { imp(U.createObjectURL(new B([src]))); return String(globalThis.__r); } catch (e) { return "E " + String(e); } };
    const bad = [];
    for (const N of [...cand].sort()) {
      const r1 = runS("var " + N + "; globalThis.__r = (" + N + " === undefined);");
      const r2 = runS("var " + N + " = 1; globalThis.__r = (" + N + " === 1);");
      const r3 = runS("function " + N + "() {}; globalThis.__r = (typeof " + N + " === 'function');");
      if (r1 !== "true" || r2 !== "true" || r3 !== "true") bad.push([N, r1, r2, r3]);
    }
    runS("let __lv = 5; globalThis.__r = 1;");
    const b8 = { coi: g.crossOriginIsolated, own: own.length, failed: failed, cand: cand.size, bad: bad, letVisible: runS("globalThis.__r = __lv;"),
                 dupConst: runS("const __dc = 1; globalThis.__r = 1;") + " / " + runS("const __dc = 2; globalThis.__r = 2;"),
                 lineErr: runS("\\n\\nthrow new Error('x')") };
    postMessage({b8: JSON.stringify(b8)});
    function H(op, a, b) {
      Atomics.store(flag, 0, 0); postMessage([op, a, b]); Atomics.wait(flag, 0, 0);
      const n = flag[1]; let s = "";
      for (let i = 0; i < n; i += 4096) s += String.fromCharCode.apply(null, buf.subarray(i, Math.min(n, i + 4096)));
      return s;
    }
    function run() {
      const res = {};
      try {
        res.first = H("echo", "x", "");
        const v = []; const n = 2000;
        for (let i = 0; i < n; i++) { const t = perf.now(); H("echo", "x", ""); v.push(perf.now() - t); }
        v.sort((a, b) => a - b);
        res.p50 = v[n / 2].toFixed(3); res.p95 = v[Math.floor(n * .95)].toFixed(3); res.max = v[n - 1].toFixed(3);
      } catch (e) { res.err = String(e); }
      postMessage({done: JSON.stringify(res)});
    }
  })();`;
  const w = new P.Worker(P.URL.createObjectURL(new P.Blob([wsrc])));
  w.onmessage = function (e) {
    const d = e.data;
    if (d && d.done) { nem.message("WORKER-SAB " + d.done); return; }
    if (d && d.b8) { nem.message("WORKER-B8 " + d.b8); w.postMessage({sab: sab}); return; }
    const r = nem.__H.invoke(d[0], d[1], d[2]);
    for (let i = 0; i < r.length; i++) buf[i] = r.charCodeAt(i);
    Atomics.store(flag, 1, r.length); Atomics.store(flag, 0, 1); Atomics.notify(flag, 0);
  };
  w.onerror = function (e) { nem.message("WORKER-SAB ERROR " + (e.message || String(e))); };
  nem.__inv("later", "sleepms", "4000");
  nem.__inv("later", "quit", "");
})();
