// scripts\spec-test.ps1 の確かめの道具。TT.eq(名前, 実際, 期待) が合わなければ覚え、TT.report(i) が i 番目を返す。
globalThis.TT = (function () {
  const fails = [];
  let count = 0;
  function sorted(k, v) {
    if (v !== null && typeof v === "object" && !Array.isArray(v)) {
      const o = {};
      for (const n of Object.keys(v).sort()) o[n] = v[n];
      return o;
    }
    return v;
  }
  function show(v) { return v === undefined ? "undefined" : JSON.stringify(v, sorted); }
  return {
    eq: function (name, got, want) {
      count++;
      const g = show(got), w = show(want);
      if (g !== w) fails.push(name + " => " + g + " （期待 " + w + "）");
    },
    ok: function (name, cond, info) {
      count++;
      if (!cond) fails.push(name + (info === undefined ? "" : " => " + show(info)));
    },
    // f が投げた例外の String(e)。投げなければ "no error"
    err: function (f) { try { f(); return "no error"; } catch (e) { return String(e); } },
    // コマンドを呼ぶ。誤りは "ERR 文言"
    call: function (name, args) { try { return nem.call(name, args); } catch (e) { return "ERR " + e.message; } },
    echo: function () { return nem.call("current-message"); },
    // 名前のバッファを作って選び、中身を入れて point を 0 にする
    buffer: function (name, text) {
      nem.setBufferText(name, text === undefined ? "" : text);
      nem.call("switch-to-buffer", {name: name});
      nem.gotoChar(0);
    },
    report: function (i) {
      if (i === 29 && fails.length > 30) return "ほかに " + (fails.length - 29) + " 件";
      return i < fails.length ? fails[i] : (count === 0 ? "確かめが 1 件も走っていない" : "ok");
    },
  };
})();
