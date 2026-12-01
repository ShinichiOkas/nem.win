// B1・B2・B3・B4・B5 と、worker の同期の口の時間（頁の realm で走る）
(function () {
  const now = nem.__now, I = nem.__inv;
  const pct = (v, p) => v[Math.min(v.length - 1, Math.floor(v.length * p))].toFixed(3);
  // B2: V8 → 中核の同期の呼び出し 1 回
  const N = 3000, v = [];
  for (let i = 0; i < N; i++) { const t = now(); I("echo", "x"); v.push(now() - t); }
  v.sort((a, b) => a - b);
  nem.message("B2 sync(page hostObjects) n=" + N + " p50=" + pct(v, .5) + " p95=" + pct(v, .95) + " max=" + v[N - 1].toFixed(3) + " ms");
  // B2: 中核 → UI → V8 → UI → 中核（入口 1 回）
  const triv = nem.__reg(function () { return 1; });
  I("later", "bench", "1000," + triv);

  // B1: 1 万回の nem.* を呼ぶ入口の間に、打鍵 50 個・タイマーの期限・マイクロタスク
  const tick = nem.__reg(function () { I("seq", "tick-js"); });
  const big = nem.__reg(function () {
    I("seq", "cmd-start");
    I("keys", "50");
    I("timer", "5", String(tick));
    Promise.resolve().then(function () { I("seq", "microtask"); });
    for (let i = 0; i < 10000; i++) I("echo", "x");
    I("seq", "cmd-end");
    return 10000;
  });
  // 遅い nem.* 1 回（中核の処理 100 ms）の間の UI の空き
  const slow = nem.__reg(function () { I("sleep", "100"); });
  // B4: タイマーの中の await の連鎖と、戻る時点で失敗した Promise
  const asyncTick = nem.__reg(async function () { for (let i = 0; i < 5; i++) await null; I("seq", "await-done"); });
  const asyncFail = nem.__reg(async function () { await null; throw new Error("boom"); });
  const rep1 = nem.__reg(function () {
    nem.message("B1 gap(maxPingLatencyUs,maxUiBlockedUs)=" + I("gap"));
    nem.message("B1 seq=" + I("seqdump"));
    I("timer", "1", String(asyncTick));
    I("timer", "2", String(asyncFail));
  });
  const rep2 = nem.__reg(function () { nem.message("B1 slow gap(maxPingLatencyUs,maxUiBlockedUs)=" + I("gap")); });
  const rep3 = nem.__reg(function () { nem.message("B4 seq=" + I("seqdump")); });
  I("gap");
  I("later", "run", String(big));
  I("later", "run", String(rep1));
  I("later", "sleepms", "50");
  I("later", "run", String(rep3));
  I("gap");
  I("later", "run", String(slow));
  I("later", "run", String(rep2));

  // B5: classic script・誤りの行・nem.* の誤り
  I("later", "script", "B5:let1\x1flet __lx = 1;");
  I("later", "script", "B5:let2\x1f__lx + 1");
  I("later", "script", "B5:const1\x1fconst __cc = 1;");
  I("later", "script", "B5:const2\x1fconst __cc = 2;");
  I("later", "script", "B5:line\x1f\n\nthrow new Error('x');");
  I("later", "script", "B5:nemerr\x1f(function(){ try { nem.call('forward-char', {count: 1.5}); return 'no error'; } catch (e) { return String(e); } })()");

  // B3: 無改変の c-family.js を読み、int main() の行末で c-insert-block
  I("later", "file", "C:FAMILY");
  const b3 = nem.__reg(function () { I("setBuffer", "int main()", "10"); I("setMode", "c-mode"); });
  const b3rep = nem.__reg(function () {
    nem.message("B3 buffer=" + JSON.stringify(I("bufferString")) + " point=" + I("point"));
    nem.message("B3 calls=" + JSON.stringify(I("callLog")));
  });
  I("later", "run", String(b3));
  I("gap");
  I("later", "cmd", "c-insert-block");
  I("later", "run", String(b3rep));
  const b3gap = nem.__reg(function () { nem.message("B3 gap(maxPingLatencyUs,maxUiBlockedUs)=" + I("gap")); });
  I("later", "run", String(b3gap));

  // 専用の worker からの同期の口（同期の XHR → WebResourceRequested → 中核）
  const P = nem.__probe;
  const wsrc = `
    const X = XMLHttpRequest;
    function H(op, a, b) { const x = new X(); x.open("POST", "http://nem.invalid/i", false); x.send(op + "\\x1f" + a + "\\x1f" + b); return x.responseText; }
    let res = {};
    try {
      res.first = H("echo", "x", "");
      const v = []; const n = 1000;
      for (let i = 0; i < n; i++) { const t = performance.now(); H("echo", "x", ""); v.push(performance.now() - t); }
      v.sort((a, b) => a - b);
      res.p50 = v[n / 2].toFixed(3); res.p95 = v[Math.floor(n * .95)].toFixed(3); res.max = v[n - 1].toFixed(3);
    } catch (e) { res.err = String(e); }
    postMessage(JSON.stringify(res));`;
  const w = new P.Worker(P.URL.createObjectURL(new P.Blob([wsrc])));
  w.onmessage = function (e) { nem.message("WORKER-SYNC " + e.data); };
  w.onerror = function (e) { nem.message("WORKER-SYNC ERROR " + (e.message || String(e))); };
  I("later", "sleepms", "3000");
  I("later", "quit", "");
})();
