// 専用の worker の同期の口 その 2: SharedArrayBuffer ＋ Atomics.wait（頁が hostObjects.sync で中核へ取り次ぐ）
// 頁は https://nem.invalid/（WebResourceRequested が返す・COOP/COEP の見出しで cross-origin isolated）で起こす（--https）
(function () {
  const P = nem.__probe;
  nem.message("SAB-PROBE coi=" + P.crossOriginIsolated + " SAB=" + typeof P.SharedArrayBuffer);
  if (typeof P.SharedArrayBuffer !== "function") { nem.__inv("later", "quit", ""); return; }
  const sab = new P.SharedArrayBuffer(8 + 2 * 65536);
  const flag = new Int32Array(sab, 0, 2);
  const buf = new Uint16Array(sab, 8, 65536);
  const wsrc = `
    let flag, buf;
    onmessage = function (e) { if (e.data && e.data.sab) { flag = new Int32Array(e.data.sab, 0, 2); buf = new Uint16Array(e.data.sab, 8, 65536); run(); } };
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
        for (let i = 0; i < n; i++) { const t = performance.now(); H("echo", "x", ""); v.push(performance.now() - t); }
        v.sort((a, b) => a - b);
        res.p50 = v[n / 2].toFixed(3); res.p95 = v[Math.floor(n * .95)].toFixed(3); res.max = v[n - 1].toFixed(3);
      } catch (e) { res.err = String(e); }
      postMessage({done: JSON.stringify(res)});
    }`;
  const w = new P.Worker(P.URL.createObjectURL(new P.Blob([wsrc])));
  w.onmessage = function (e) {
    const d = e.data;
    if (d && d.done) { nem.message("WORKER-SAB " + d.done); return; }
    const r = nem.__H.invoke(d[0], d[1], d[2]);
    for (let i = 0; i < r.length; i++) buf[i] = r.charCodeAt(i);
    Atomics.store(flag, 1, r.length); Atomics.store(flag, 0, 1); Atomics.notify(flag, 0);
  };
  w.onerror = function (e) { nem.message("WORKER-SAB ERROR " + (e.message || String(e))); };
  w.postMessage({sab: sab});
  nem.__inv("later", "sleepms", "4000");
  nem.__inv("later", "quit", "");
})();
