// worker の場の頁の側（役 D）: 利用者の JS は走らせない。worker と JsHost の間を取り次ぐだけ。
// JsHost へは chrome.webview.postMessage("<realm>\x1f<線>")（JsHost は中核を待たない）。
// 中核の答え "A…" は SharedArrayBuffer に書いて Atomics.notify で worker を起こす（大きい答えは塊に分ける）。
// "N<realm>\x1f<platform>" は realm の作り直し（worker を作り直す）。ほか（入口）は worker へ渡す。
(function () {
  "use strict";
  const wv = chrome.webview;
  const CAP = 1 << 21;
  let w = null, flag = null, buf = null, realm = 0, answer = "", off = 0;

  function writeChunk() {
    const n = Math.min(CAP, answer.length - off);
    for (let i = 0; i < n; i++) buf[i] = answer.charCodeAt(off + i);
    off += n;
    const more = off < answer.length ? 1 : 0;
    if (!more) { answer = ""; off = 0; }
    Atomics.store(flag, 1, n);
    Atomics.store(flag, 2, more);
    Atomics.store(flag, 0, 1);
    Atomics.notify(flag, 0);
  }

  // SyntaxError の行: worker の importScripts は行を返さない。同じ文字列の末尾に決して構文が通らない 1 行を足して
  // 頁の script 要素で構文だけ見る（構文の誤りになるので走らない）。末尾の行で止まったら元は構文の誤りではない
  function parseLine(src) {
    let ln = null;
    const h = function (ev) { ln = ev.lineno; ev.preventDefault(); };
    window.addEventListener("error", h);
    const sc = document.createElement("script");
    sc.textContent = src + "\n@@@";
    document.head.appendChild(sc);
    sc.remove();
    window.removeEventListener("error", h);
    const last = src.split("\n").length + 1;
    return ln === null || ln >= last ? "" : String(ln);
  }

  function start(r, platform) {
    if (w) w.terminate();
    realm = r;
    answer = ""; off = 0;
    const sab = new SharedArrayBuffer(16 + 2 * CAP);
    flag = new Int32Array(sab, 0, 4);
    buf = new Uint16Array(sab, 16);
    const mine = r;
    w = new Worker("https://nem.invalid/worker.js");
    w.onmessage = function (e) {
      if (mine !== realm) return;
      const d = e.data;
      if (d === "M") { writeChunk(); return; }
      if (typeof d === "string") wv.postMessage(mine + "\x1f" + d);
      else wv.postMessage(mine + "\x1f" + d.w + parseLine(d.parse));
    };
    w.onerror = function (e) {
      wv.postMessage(mine + "\x1fF" + "worker: " + (e.message || "?") + " (line " + e.lineno + ")");
    };
    w.postMessage({sab: sab, platform: platform, fnBase: (r - 1) * 1000000});
  }

  wv.addEventListener("message", function (e) {
    const s = e.data;
    const k = s.charCodeAt(0);
    if (k === 65) { answer = s; off = 0; writeChunk(); }                                   // A
    else if (k === 78) { const i = s.indexOf("\x1f"); start(+s.slice(1, i), s.slice(i + 1)); }   // N
    else if (w) w.postMessage(s);
  });
})();
