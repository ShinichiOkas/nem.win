// worker の場の頁の側（試作）: 利用者の JS は走らせない。worker と UI の間を取り次ぐだけ。
// UI へは chrome.webview.postMessage（非同期。UI は中核を待たない）。答えは PostWebMessageAsString で来て、
// SharedArrayBuffer に書いて Atomics.notify で worker を起こす。
(function () {
  "use strict";
  const wv = chrome.webview;
  const sab = new SharedArrayBuffer(8 + 2 * (1 << 21));
  const flag = new Int32Array(sab, 0, 2), buf = new Uint16Array(sab, 8);
  const w = new Worker("https://nem.invalid/worker.js");
  // SyntaxError の行: worker の importScripts は行を返さない。同じ文字列を頁の script 要素で構文だけ見て（構文の誤りなので走らない）行を取る
  function parseLine(src) {
    let ln = null; const h = function (ev) { ln = ev.lineno; ev.preventDefault(); };
    window.addEventListener("error", h);
    const sc = document.createElement("script"); sc.textContent = src + "\n@@@"; document.head.appendChild(sc); sc.remove();
    window.removeEventListener("error", h);
    const last = src.split("\n").length + 1;
    return (ln === last ? "none(not a parse error)" : ln) + " leak=" + typeof globalThis.__leak;
  }
  w.onmessage = function (e) {
    const d = e.data;
    if (d && d.parse !== undefined) { wv.postMessage("Qmessage\x1fPARSE lineno=" + parseLine(d.parse) + "\x1f"); return; }
    wv.postMessage("Q" + d[0] + "\x1f" + d[1] + "\x1f" + d[2]);
  };
  w.onerror = function (e) { wv.postMessage("Qmessage\x1fWORKER ERROR " + (e.message || "") + " line " + e.lineno + "\x1f"); };
  wv.addEventListener("message", function (e) {
    const s = e.data;
    const k = s.charCodeAt(0);
    if (k === 65) {   // "A<答え>"
      const n = s.length - 1;
      for (let i = 0; i < n; i++) buf[i] = s.charCodeAt(i + 1);
      Atomics.store(flag, 1, n); Atomics.store(flag, 0, 1); Atomics.notify(flag, 0);
    } else w.postMessage(s);   // "E…"（入口）・"S…"（読み込み）
  });
  // 調べ: CreateSharedBuffer で中核から来た記憶の型（Atomics.wait に使えるか・worker へ渡せるか）
  wv.addEventListener("sharedbufferreceived", function (e) {
    const b = e.getBuffer(); let info = Object.prototype.toString.call(b) + " bytes=" + b.byteLength;
    try { Atomics.notify(new Int32Array(b), 0); info += " notify=ok"; } catch (x) { info += " notify=" + String(x); }
    try { const ch = new MessageChannel(); ch.port1.postMessage(b); info += " clone-to-port=ok(" + b.byteLength + ")"; } catch (x) { info += " clone=" + String(x); }
    wv.postMessage("Qmessage\x1fSHAREDBUF " + info + "\x1f");
  });
  w.postMessage({sab: sab});
})();
