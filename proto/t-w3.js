// worker の場: 構文の誤りの行（頁で構文だけ見る・走らない）、値の変換、中核が JS を待っていない時の非同期の源からの nem.*（JS を要する物も）
(function () {
  const I = nem.__inv;
  I("later", "script", "B5:syntax\x1f\n\nvar a = ;");
  I("later", "script", "B5:const1\x1fconst __cc = 1;");
  I("later", "script", "B5:const2-leak\x1fconst __cc = 2; globalThis.__leak = 1;");
  I("later", "script", "B5:runtime\x1f\n\nthrow new Error('x');");
  const conv = nem.__reg(function () {
    const t = (a) => { try { nem.call("forward-char", a); return "no error"; } catch (e) { return String(e); } };
    nem.message("B5 conv: " + [t({count: 1.5}), t({count: NaN}), t({count: Infinity}), t({a: {b: [1, 2.5]}}), t([1]), t({count: 3})].join(" | "));
  });
  I("later", "run", String(conv));
  I("later", "file", "c-family.js");
  const prep = nem.__reg(function () {
    I("setBuffer", "int main(){\nx", "13"); I("setMode", "c-mode"); I("seqdump");
    const ch = new nem.__MC();
    let hop = 0;
    ch.port1.onmessage = function () {   // 2 手目は入口が終わった後に走る（中核は JS を待っていない）
      if (hop++ === 0) { ch.port2.postMessage(0); return; }
      I("seq", "async-src");
      nem.call("indent-for-tab-command", {});   // 中核 → JS の cIndent（非同期の源から来た呼び出しの中の折り返し）
      I("seq", "async-src-end");
    };
    ch.port2.postMessage(0);
  });
  I("later", "run", String(prep));
  I("later", "sleepms", "200");
  const rep = nem.__reg(function () { nem.message("B1-3 seq=" + I("seqdump") + " buffer=" + JSON.stringify(I("bufferString"))); });
  I("later", "run", String(rep));
  I("later", "quit", "");
})();