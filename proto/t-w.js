// worker の場で B1〜B5・B8 を通す（proto.exe t-w.js --worker）。このファイルも worker の大域で classic script として読まれる。
(function () {
  const now = nem.__now, I = nem.__inv;
  const pct = (v, p) => v[Math.min(v.length - 1, Math.floor(v.length * p))].toFixed(3);
  const stats = (v) => { v.sort((a, b) => a - b); return "n=" + v.length + " p50=" + pct(v, .5) + " p95=" + pct(v, .95) + " max=" + v[v.length - 1].toFixed(3) + " ms"; };

  // ---- B8: 3 つの形を classic script で（名前は起動の包みが消した後）
  const ES = nem.__ES, b8 = nem.__b8, idr = /^[A-Za-z_$][A-Za-z0-9_$]*$/;
  const cand = new Set();
  for (const n of b8.before.own) if (!ES.has(n) && idr.test(n)) cand.add(n);
  for (const c of b8.before.chain) for (const n of c) if (!ES.has(n) && idr.test(n)) cand.add(n);
  const bad = [];
  const run = (src) => { globalThis.__r = "unset"; const r = nem.__load(src); return r === "R" ? String(globalThis.__r) : r.split("\x1e")[0]; };
  for (const N of [...cand].sort()) {
    const r1 = run("var " + N + "; globalThis.__r = (" + N + " === undefined);");
    const r2 = run("var " + N + " = 1; globalThis.__r = (" + N + " === 1);");
    const r3 = run("function " + N + "() {}; globalThis.__r = (typeof " + N + " === 'function');");
    if (r1 !== "true" || r2 !== "true" || r3 !== "true") bad.push([N, r1, r2, r3]);
  }
  nem.message("B8(worker) own=" + b8.before.own.length + " undeletable=" + JSON.stringify(b8.failed) + " candidates=" + cand.size + " bad=" + JSON.stringify(bad) +
              " after=" + JSON.stringify(Object.getOwnPropertyNames(globalThis).filter(n => !ES.has(n) && n !== "__r")));

  // ---- B2: 同期の呼び出し（worker → 頁 → UI〈非同期〉→ 中核 → UI → 頁 → worker）
  { const v = []; for (let i = 0; i < 3000; i++) { const t = now(); I("echo", "x"); v.push(now() - t); } nem.message("B2 sync(worker) " + stats(v)); }
  const triv = nem.__reg(function () { return 1; });
  I("later", "bench", "1000," + triv);

  // ---- B1: 1 万回の nem.* の入口の間に、打鍵 50・タイマー・マイクロタスク
  const tick = nem.__reg(function () { I("seq", "tick-js"); });
  const big = nem.__reg(function () {
    I("seq", "cmd-start"); I("keys", "50"); I("timer", "5", String(tick));
    Promise.resolve().then(function () { I("seq", "microtask"); });
    for (let i = 0; i < 10000; i++) I("echo", "x");
    I("seq", "cmd-end"); return 10000;
  });
  const slow = nem.__reg(function () { I("sleep", "1000"); });   // 中核の処理が 1 秒の nem.*
  const asyncTick = nem.__reg(async function () { for (let i = 0; i < 5; i++) await null; I("seq", "await-done"); });
  const asyncFail = nem.__reg(async function () { await null; throw new Error("boom"); });
  const rep1 = nem.__reg(function () {
    nem.message("B1 gap(maxPingLatencyUs,maxUiBlockedUs)=" + I("gap"));
    nem.message("B1 seq=" + I("seqdump"));
    I("timer", "1", String(asyncTick)); I("timer", "2", String(asyncFail));
  });
  const rep2 = nem.__reg(function () { nem.message("B1 slow1000 gap(maxPingLatencyUs,maxUiBlockedUs)=" + I("gap")); });
  const rep3 = nem.__reg(function () { nem.message("B4 seq=" + I("seqdump")); });
  I("gap");
  I("later", "run", String(big));
  I("later", "run", String(rep1));
  I("later", "sleepms", "50");
  I("later", "run", String(rep3));
  const gapReset = nem.__reg(function () { I("gap"); });
  I("later", "run", String(gapReset));
  I("later", "run", String(slow));
  I("later", "run", String(rep2));

  // ---- B4: 入れ子の中の async のコマンド（JS → nem.call → async function）
  nem.defineCommand("proto-async-inner", async function () { await null; throw new Error("inner-boom"); });
  nem.defineCommand("proto-async-outer", function () {
    const r = nem.call("proto-async-inner", {});
    I("seq", "outer-got:" + JSON.stringify(r));
    return "outer-done";
  });
  I("later", "cmd", "proto-async-outer");
  const rep4 = nem.__reg(function () { nem.message("B4 nested seq=" + I("seqdump")); });
  I("later", "run", String(rep4));

  // ---- B5: classic script・誤り
  I("later", "script", "B5:let1\x1flet __lx = 1;");
  I("later", "script", "B5:let2\x1fnem.message('B5 let visible: ' + (__lx + 1));");
  I("later", "script", "B5:const1\x1fconst __cc = 1;");
  I("later", "script", "B5:const2\x1fconst __cc = 2;");
  I("later", "script", "B5:line\x1f\n\nthrow new Error('x');");
  I("later", "script", "B5:syntax\x1fvar a = ;");
  I("later", "script", "B5:nemerr\x1fnem.message('B5 nemerr: ' + (function(){ try { nem.call('forward-char', {count: 1.5}); return 'no error'; } catch (e) { return String(e); } })());");
  I("later", "script", "B5:nestederr\x1fnem.defineCommand('proto-throw', function () { throw new Error('boom'); }); nem.message('B5 nested: ' + (function(){ try { nem.call('proto-throw', {}); return 'no error'; } catch (e) { return String(e); } })());");

  // ---- B3: 無改変の c-family.js、int main() の行末で c-insert-block、cIndent 1 回の時間
  I("later", "file", "c-family.js");
  const b3 = nem.__reg(function () { I("setBuffer", "int main()", "10"); I("setMode", "c-mode"); I("gap"); });
  const b3rep = nem.__reg(function () {
    nem.message("B3 gap(maxPingLatencyUs,maxUiBlockedUs)=" + I("gap"));
    nem.message("B3 buffer=" + JSON.stringify(I("bufferString")) + " point=" + I("point"));
    nem.message("B3 calls=" + JSON.stringify(I("callLog")));
    const v = [];
    for (let k = 0; k < 200; k++) { const t = now(); nem.call("indent-for-tab-command", {}); v.push(now() - t); }
    nem.message("B2 cIndent via indent-for-tab-command (JS → nem.call → JS cIndent〈getOption 2・lineText 3〉) " + stats(v));
    // markdown.js:355-361 の見出し探しと同じ呼び方（1 行ごとに lineCount と lineText）を 1 万行で
    const lines = []; for (let i = 0; i < 10000; i++) lines.push("text line " + i);
    I("setBuffer", lines.join("\n"), "0");
    const t0 = now(); let l = 0;
    while (l >= 0 && l < nem.lineCount()) { if (/^#{1,6}\s/.test(nem.lineText(l))) break; l += 1; }
    nem.message("B2 heading-scan 10000 lines (lineCount+lineText per line) " + (now() - t0).toFixed(1) + " ms");
  });
  I("later", "run", String(b3));
  I("later", "cmd", "c-insert-block");
  I("later", "run", String(b3rep));
  I("later", "sleepms", "300");
  I("later", "quit", "");
})();
