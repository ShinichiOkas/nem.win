// worker の場の包み（役 D）。利用者の JS はこの worker の大域で classic script（importScripts）として走る（js-api §1.1）。
// 同期の口: 要求を頁へ postMessage し、SharedArrayBuffer の札を Atomics.wait で待つ（待つのは worker だけ）。
// 線の符号（相手は src/core/JsPort.cpp。頁 relay.js は取り次ぐだけ）:
//   worker → 中核: "Q<op>\x1f<引数の JSON の配列>"（nem.* 1 回） / "T<結果>"（入口・折り返しの終わり）
//     結果: "R<JSON>" 値 / "E<JS error: …>" 例外 / "X<JS error（async）: …>" 戻る時点で失敗した Promise /
//           "L<String(e)>\x1e<行>" 読み込みの誤り
//   中核 → worker（nem.* の答え）: "AR<JSON>" 値 / "AE<文言>" 例外 / "AC…" "AS…" "AV…" 折り返し
//   中核 → worker（一番外の入口）: "C<関数>\x1f<種類>\x1f<引数の JSON>" / "S<ソース>"（ファイル） / "V<ソース>"（eval-expression）
(function () {
  "use strict";
  const g = globalThis;
  const post = g.postMessage.bind(g);
  const addL = g.addEventListener.bind(g);
  const imp = g.importScripts.bind(g);
  const B = g.Blob, U = g.URL, MC = g.MessageChannel;
  const wait = Atomics.wait, store = Atomics.store, load = Atomics.load;
  const evalG = g.eval;
  const jstr = JSON.stringify, jparse = JSON.parse;
  const isArr = Array.isArray, keysOf = Object.keys, isInt = Number.isInteger, isFin = Number.isFinite;
  const toStr = Object.prototype.toString;

  // ---- 同期の口
  let flag = null, buf = null;
  function recv() {
    let s = "";
    for (;;) {
      while (load(flag, 0) === 0) wait(flag, 0, 0);
      const n = load(flag, 1);
      for (let i = 0; i < n; i += 8192) s += String.fromCharCode.apply(null, buf.subarray(i, Math.min(n, i + 8192)));
      const more = load(flag, 2);
      store(flag, 0, 0);
      if (!more) return s;
      post("M");   // 頁が次の塊を書く（頁で閉じる。中核へは行かない）
    }
  }
  function sync(msg) {
    store(flag, 0, 0);
    post(msg);
    return recv();
  }

  // ---- 関数の札
  const fns = new Map();
  let fnSeq = 0;
  function reg(f) { fns.set(++fnSeq, f); return fnSeq; }
  function fnTag(f) { return {"\u0001fn": reg(f)}; }

  // ---- 値の変換（js-api §3.0.1）
  const BAD = {};
  function conv(v) {
    if (v === null || v === undefined) return null;
    switch (typeof v) {
      case "boolean": case "string": return v;
      case "number": return isInt(v) && Math.abs(v) < 9.2e18 ? v : BAD;
      case "function": return {};
      case "object": break;
      default: return BAD;
    }
    if (isArr(v)) {
      const out = new Array(v.length);
      for (let i = 0; i < v.length; i++) { const c = conv(v[i]); if (c === BAD) return BAD; out[i] = c; }
      return out;
    }
    if (toStr.call(v) === "[object Date]") return BAD;
    const o = {};
    for (const k of keysOf(v)) {
      const x = v[k];
      if (x === undefined) continue;
      const c = conv(x);
      if (c === BAD) return BAD;
      def(o, k, c);
    }
    return o;
  }
  function def(o, k, v) { Object.defineProperty(o, k, {value: v, writable: true, enumerable: true, configurable: true}); }
  function convOrNull(v) { const c = conv(v); return c === BAD ? null : c; }
  // 変換できない値の場所を言う（Scripting.unconvertible と同じ文言）
  function unconv(v, path) {
    if (v === null || v === undefined || typeof v === "string" || typeof v === "boolean" || typeof v === "function") return null;
    if (typeof v === "number") {
      if (isInt(v) && Math.abs(v) < 9.2e18) return null;
      return path + " の " + (v !== v ? "nan" : v === Infinity ? "inf" : v === -Infinity ? "-inf" : String(v)) + "（数は整数だけ）";
    }
    if (isArr(v)) { for (let i = 0; i < v.length; i++) { const r = unconv(v[i], path + "[" + i + "]"); if (r) return r; } return null; }
    if (typeof v === "object" && toStr.call(v) !== "[object Date]") {
      for (const k of keysOf(v).sort()) { if (v[k] === undefined) continue; const r = unconv(v[k], path === "" ? k : path + "." + k); if (r) return r; }
      return null;
    }
    return path + " の値（" + typeof v + "）は使えません";
  }
  // 宣言（define*）のオブジェクト: 決まった鍵の関数は札にし、ほかは値の変換。変換できない数は文字列にして中核の型の検査に回す
  function spec(s, fnKeys) {
    if (s === null || typeof s !== "object" || isArr(s)) return {};
    const o = {};
    for (const k of keysOf(s)) {
      const v = s[k];
      if (v === undefined) continue;
      if (typeof v === "function" && fnKeys.indexOf(k) >= 0) { def(o, k, fnTag(v)); continue; }
      if (k === "default") { def(o, k, convOrNull(v)); continue; }   // 変換できない既定値は null（js-api §3.0.1）
      if ((k === "options" || k === "keys") && v !== null && typeof v === "object" && !isArr(v)) {
        const p = {};
        // keys の変換できない値は、中核が「どの鍵か」を言って拒めるように文字列でない形で渡す
        for (const n of keysOf(v)) if (v[n] !== undefined) def(p, n, k === "keys" && conv(v[n]) === BAD ? [String(v[n])] : convOrNull(v[n]));
        def(o, k, p);
        continue;
      }
      const c = conv(v);
      def(o, k, c !== BAD ? c : (typeof v === "number" ? String(v) : null));
    }
    return o;
  }

  // ---- 型付きの引数（§3.0。型違いは TypeError。変換しない。Emacs の wrong-type-argument と同じ向き）
  // 文言: "nem.<関数>: 引数 <名前> は <型> です（<値の JSON>）"（型の名前は integer・string・boolean・function・object）
  function badArg(fn, name, type, v) { throw new TypeError("nem." + fn + ": 引数 " + name + " は " + type + " です（" + jshow(v) + "）"); }
  function S(fn, name, v) { return typeof v === "string" ? v : badArg(fn, name, "string", v); }
  function I(fn, name, v) { return typeof v === "number" && isInt(v) && Math.abs(v) < 9.2e18 ? v : badArg(fn, name, "integer", v); }
  function F(fn, name, v) { return typeof v === "function" ? v : badArg(fn, name, "function", v); }
  function O(fn, name, v) { return isPlainObj(v) ? v : badArg(fn, name, "object", v); }
  // 省ける引数（undefined・null は省いたのと同じ）
  function oS(fn, name, v) { return v === undefined || v === null ? undefined : S(fn, name, v); }
  function oB(fn, name, v) { return v === undefined || v === null ? false : typeof v === "boolean" ? v : badArg(fn, name, "boolean", v); }
  function oO(fn, name, v) { return v === undefined || v === null ? undefined : O(fn, name, v); }

  // ---- 読み取りの写し（architecture-win.md「段 1 の外れ 2 つの解き方」）
  // 一番外の入口の間、本文と状態は JS 自身の nem.* でしか変わらない。行を続けて読んだら行の塊を 1 回で取り、
  // lineText・lineStart・lineCount を写しから答える。読むだけでない nem.* と折り返しの前後で必ず捨てる。入口の外では使わない。
  const READS = new Set(["lineText", "lineStart", "lineCount", "currentLine", "point", "charCount", "getOption",
    "bufferString", "bufferName", "fileExists", "readFile", "__lineBlock"]);
  const AFTER = 8;   // これだけ中核に聞いたら塊を取る
  let block = null, asked = 0, lastLine = 0, inEntry = false;
  function drop() { block = null; asked = 0; }
  function fetchBlock(n) {
    const b = inv("__lineBlock", [n]);
    block = b && b.texts && b.texts.length > 0 ? b : null;
    if (block === null) asked = -1000000;   // 中核が塊を出さない
  }
  function useBlock() {
    if (!inEntry) return false;
    if (block !== null) return true;
    if (++asked < AFTER) return false;
    fetchBlock(lastLine);
    return block !== null;
  }
  // 行 n が写しにあれば、その添字。無ければ -1（範囲の外は写しを使わず中核へ回す）
  function inBlock(n) {
    lastLine = n;
    if (!useBlock() || n < 0 || n >= block.lineCount) return -1;
    if (n < block.first || n >= block.first + block.texts.length) fetchBlock(n);
    if (block === null || n < block.first || n >= block.first + block.texts.length) return -1;
    return n - block.first;
  }

  // ---- nem.* 1 回（折り返しはここで回す）
  function inv(op, args) {
    const read = READS.has(op);
    if (!read) drop();
    let r = sync("Q" + op + "\x1f" + jstr(args));
    for (;;) {
      const k = r.charCodeAt(1);
      if (k === 82) { if (!read) drop(); return jparse(r.slice(2)); }     // AR
      if (k === 69) { if (!read) drop(); throw new Error(r.slice(2)); }   // AE
      let out;
      drop();
      if (k === 67) out = runFn(r.slice(2));                  // AC: 入れ子の関数を同期に呼ぶ（マイクロタスクは流さない）
      else if (k === 83) out = loadSource(r.slice(2));        // AS: 入れ子の load-file
      else if (k === 86) out = evalSource(r.slice(2));        // AV: 入れ子の eval-expression
      else throw new Error("nem: 線の誤り");
      drop();
      r = sync(typeof out === "string" ? "T" + out : {w: "T" + out.w, parse: out.parse});
    }
  }
  function message(t) { inv("message", [t]); }

  function isThenable(v) { return v !== null && (typeof v === "object" || typeof v === "function") && typeof v.then === "function"; }
  function watchLater(p) { p.then(undefined, function (e) { message("JS error（async）: " + String(e)); }); }
  // 戻り値。種類: c コマンド / t タイマー / i indent / o そのほか
  function result(v, kind) {
    if (kind === "i") return typeof v === "number" ? "R" + (isFin(v) ? Math.trunc(v) : 0) : "Rnull";
    const c = conv(v);
    return "R" + (c === BAD ? "null" : jstr(c));
  }
  function parseEntry(s) {
    const a = s.indexOf("\x1f"), b = s.indexOf("\x1f", a + 1);
    return {id: +s.slice(0, a), kind: s.slice(a + 1, b), args: jparse(s.slice(b + 1))};
  }
  function takeFn(e) {
    const f = fns.get(e.id);
    if (e.kind === "t") fns.delete(e.id);   // タイマーは 1 回きり
    return f;
  }
  // 入れ子の呼び出し。async のコマンドは待たずに null を返し、失敗は後でエコー（mac-behavior.md §2）
  function runFn(s) {
    const e = parseEntry(s);
    const f = takeFn(e);
    try {
      const v = f.apply(undefined, e.args);
      if ((e.kind === "c" || e.kind === "t") && isThenable(v)) { watchLater(v); return "Rnull"; }
      return result(v, e.kind);
    } catch (x) { return "EJS error: " + String(x); }
  }
  // MessageChannel の 1 手（マイクロタスクを流し切った後）
  function hop(fn) {
    const ch = new MC();
    ch.port1.onmessage = function () { ch.port1.close(); fn(); };
    ch.port2.postMessage(0);
  }
  // 一番外の入口
  function entry(s) {
    const e = parseEntry(s);
    const f = takeFn(e);
    let out, done = false, failed = false, why;
    drop();
    inEntry = true;
    try {
      const v = f.apply(undefined, e.args);
      if ((e.kind === "c" || e.kind === "t") && isThenable(v)) {
        v.then(undefined, function (x) {
          if (done) message("JS error（async）: " + String(x));
          else { failed = true; why = x; }
        });
        out = "Rnull";
      } else out = result(v, e.kind);
    } catch (x) { out = "EJS error: " + String(x); }
    hop(function () {
      done = true;
      inEntry = false;
      drop();
      if (failed) out = "XJS error（async）: " + String(why);
      post("T" + out);
    });
  }

  // ファイル（classic script）。戻りは結果の文字列か、構文の誤りの行を頁に調べてもらう {w, parse}
  function loadSource(src) {
    const url = U.createObjectURL(new B([src], {type: "text/javascript"}));
    try {
      imp(url);
      return "R";
    } catch (e) {
      let text, line = "", syntax = false;
      try {
        text = String(e).replace(/Failed to execute 'importScripts' on '[^']*': /, "");
        const st = String((e && e.stack) || "");
        const at = st.indexOf(url + ":");
        if (at >= 0) { const m = /^:(\d+)/.exec(st.slice(at + url.length)); if (m) line = m[1]; }
        syntax = e instanceof SyntaxError || (e && e.name === "SyntaxError");
      } catch (x) { text = "?"; }
      if (line === "" && syntax) return {w: "L" + text + "\x1e", parse: src};
      return "L" + text + "\x1e" + line;
    } finally {
      U.revokeObjectURL(url);
    }
  }
  // nem.mac の evaluateScript は classic script なので、トップレベルの const・let・class が次の評価からも見える
  // （間接の eval では見えない）。それを使う本文は、最後の式の手前までを classic script として読み、最後の式を eval する。
  const Fn = g.Function;
  function compiles(s) { try { new Fn(s); return true; } catch (e) { return false; } }
  // 宣言で始まる物は式とみなさない（"return (class A {})" は通るが、そのまま eval すると宣言が外に残らない）
  function isExpression(s) {
    return !/^(let|const|class|var|function|async\s+function)\b/.test(s) && compiles("return (\n" + s + "\n);");
  }
  function runScript(src) {
    const url = U.createObjectURL(new B([src], {type: "text/javascript"}));
    try { imp(url); } finally { U.revokeObjectURL(url); }
  }
  function evalValue(src) {
    if (!/\b(const|let|class)\b/.test(src) || !compiles(src)) return evalG(src);
    let tries = 0;
    for (let i = src.length - 2; i > 0 && tries < 200; i--) {
      if (src[i] !== ";" && src[i] !== "\n") continue;
      const head = src.slice(0, i + 1), tail = src.slice(i + 1).trim().replace(/;+$/, "");
      if (tail === "") continue;
      tries++;
      if (isExpression(tail) && compiles(head)) { runScript(head); return evalG(tail); }
    }
    if (isExpression(src.trim().replace(/;+$/, ""))) return evalG(src);
    runScript(src);
    return undefined;
  }
  function evalSource(src) {
    try {
      const v = evalValue(src);
      return "R" + jstr(v === undefined ? "undefined" : String(v));
    } catch (e) { return "EJS error: " + String(e); }
  }

  // ---- nem.generate（js-api §3.11・docs/spec/generate.md §2）。検査の 1〜5（鍵の順・型・messages の形）は JS の値を見るここで済ませ、
  // 6 以降（設定・提供元・上限・鍵・送信）は中核。request は JSON の文字列で運ぶ（arguments の小数をそのまま通すため）。
  // 完了は中核が入口（Entry::Generate）で fn(ok, 応答の JSON の文字列) を呼ぶ。1 回きりの札。
  const GEN_KEYS = ["provider", "model", "system", "messages", "tools", "maxTokens", "tag"];
  function gerr(m) { return new Error("generate: " + m); }
  function jshow(v) { try { const s = jstr(v); return s === undefined ? String(v) : s; } catch (e) { return String(v); } }
  function isPlainObj(v) { return v !== null && typeof v === "object" && !isArr(v) && toStr.call(v) !== "[object Date]"; }
  function genJson(v, path) {   // toolCalls[].arguments の中身: JSON にできる値だけ（小数はそのまま）
    if (v === null || typeof v === "string" || typeof v === "boolean") return v;
    if (typeof v === "number") { if (!isFin(v)) throw gerr(path + " に JSON にできない数があります"); return v; }
    if (isArr(v)) return v.map(function (x, i) { return x === undefined ? null : genJson(x, path + "[" + i + "]"); });
    if (isPlainObj(v)) {
      const o = {};
      for (const k of keysOf(v)) { if (v[k] === undefined) continue; def(o, k, genJson(v[k], path + "." + k)); }
      return o;
    }
    throw gerr(path + " に JSON にできない値があります（" + typeof v + "）");
  }
  function genPrepare(req) {
    if (!isPlainObj(req)) throw gerr("引数はオブジェクトで渡す");
    const ks = keysOf(req).filter(function (k) { return req[k] !== undefined && req[k] !== null; });   // null は渡さないと同じ
    for (const k of ks) if (GEN_KEYS.indexOf(k) < 0) throw gerr("知らない引数 " + k);
    for (const k of ks) {
      const v = req[k];
      const want = k === "messages" || k === "tools" ? "array" : k === "maxTokens" ? "integer" : "string";
      const good = want === "array" ? isArr(v) : want === "integer" ? (typeof v === "number" && isInt(v)) : typeof v === "string";
      if (!good) throw gerr("引数 " + k + " は " + want + " です（" + jshow(v) + "）");
    }
    if (req.tools) for (const t of req.tools) if (typeof t !== "string") throw gerr("引数 tools は string の array です（" + jshow(req.tools) + "）");
    const ms = req.messages;
    if (ms === undefined || ms === null) throw gerr("引数 messages が要ります");
    if (ms.length === 0) throw gerr("messages が空です");
    const out = [];
    for (let i = 0; i < ms.length; i++) {
      const m = ms[i], pre = "messages[" + i + "] ";
      if (!isPlainObj(m)) throw gerr(pre + "は object です");
      if (m.role !== "user" && m.role !== "assistant" && m.role !== "tool") throw gerr(pre + "role は user・assistant・tool のどれかです");
      if (typeof m.content !== "string") throw gerr(pre + "content は文字列です");
      const o = {role: m.role, content: m.content};
      if (m.role === "assistant" && m.toolCalls !== undefined && m.toolCalls !== null) {
        if (!isArr(m.toolCalls)) throw gerr(pre + "toolCalls は {id, name, arguments} の配列です");
        o.toolCalls = m.toolCalls.map(function (c) {
          if (!isPlainObj(c) || typeof c.id !== "string" || typeof c.name !== "string" || !isPlainObj(c.arguments))
            throw gerr(pre + "toolCalls は {id, name, arguments} の配列です");
          return {id: c.id, name: c.name, arguments: genJson(c.arguments, "messages[" + i + "].toolCalls[].arguments")};
        });
      }
      if (m.role === "tool") {
        if (typeof m.toolCallId !== "string" || typeof m.name !== "string" || m.toolCallId === "" || m.name === "")
          throw gerr(pre + "tool には toolCallId と name が要ります");
        o.toolCallId = m.toolCallId;
        o.name = m.name;
        if (m.isError === true) o.isError = true;
      }
      out.push(o);
    }
    if (out[out.length - 1].role === "assistant") throw gerr("messages の最後は assistant にできません");
    const r = {messages: out};
    for (const k of ["provider", "model", "system", "tools", "maxTokens", "tag"]) if (req[k] !== undefined && req[k] !== null) r[k] = req[k];
    return r;
  }
  function fnSeq0(tag) { for (const k of keysOf(tag)) return tag[k]; return 0; }   // 札 {"<SOH>fn": 番号} の番号
  function generate(req) {
    let json;
    try { json = jstr(genPrepare(req)); } catch (e) { return Promise.reject(e); }
    return new Promise(function (resolve, reject) {
      const tagged = fnTag(function (ok, payload) {
        const o = jparse(payload);
        if (ok) { resolve(o); return; }
        const err = new Error(o.message);
        if (o.cancelled) err.cancelled = true;
        reject(err);
      });
      try { inv("generate", [json, tagged]); } catch (e) { fns.delete(fnSeq0(tagged)); reject(e); }
    });
  }
  function cancelGenerate(tag) {
    if (typeof tag !== "string") throw new Error("cancelGenerate: tag が要ります");
    return inv("cancelGenerate", [tag]);
  }

  let nem = null;
  function onData(ev) {
    const d = ev.data;
    if (d && d.sab) {
      flag = new Int32Array(d.sab, 0, 4);
      buf = new Uint16Array(d.sab, 16);
      def2(nem, "platform", d.platform);
      fnSeq = d.fnBase;   // 作り直す前の realm の札が別の関数に当たらないように
      post("Y");
      return;
    }
    if (typeof d !== "string") return;
    const k = d.charCodeAt(0), body = d.slice(1);
    if (k === 67) entry(body);                    // C
    else if (k === 83) {                          // S
      const r = loadSource(body);
      hop(function () { post(typeof r === "string" ? "T" + r : {w: "T" + r.w, parse: r.parse}); });
    } else if (k === 86) {                        // V
      const r = evalSource(body);
      hop(function () { post("T" + r); });
    }
  }
  function def2(o, k, v) { Object.defineProperty(o, k, {value: v, writable: false, enumerable: true, configurable: false}); }
  addL("message", onData);

  // ---- 大域: nem.mac の JSContext に無い名前を残さない（mac-behavior.md §1・js-api §1.2）
  const ES = new Set(["Object", "Function", "Array", "Number", "parseFloat", "parseInt", "Infinity", "NaN", "undefined",
    "Boolean", "String", "Symbol", "Date", "Promise", "RegExp", "Error", "AggregateError", "EvalError", "RangeError",
    "ReferenceError", "SyntaxError", "TypeError", "URIError", "globalThis", "JSON", "Math", "Intl", "ArrayBuffer",
    "Atomics", "Uint8Array", "Int8Array", "Uint16Array", "Int16Array", "Uint32Array", "Int32Array", "Float32Array",
    "Float64Array", "Uint8ClampedArray", "BigUint64Array", "BigInt64Array", "Float16Array", "DataView", "Map", "BigInt",
    "Set", "WeakMap", "WeakSet", "Proxy", "Reflect", "FinalizationRegistry", "WeakRef", "decodeURI",
    "decodeURIComponent", "encodeURI", "encodeURIComponent", "escape", "unescape", "eval", "isFinite", "isNaN",
    "SharedArrayBuffer", "Iterator", "WebAssembly", "console", "DisposableStack", "AsyncDisposableStack", "SuppressedError"]);
  const chain = [g];
  for (let p = Object.getPrototypeOf(g); p && p !== Object.prototype; p = Object.getPrototypeOf(p)) chain.push(p);
  for (const o of chain) {
    for (const n of Object.getOwnPropertyNames(o)) {
      if (n === "constructor" || (o === g && ES.has(n))) continue;
      try { delete o[n]; } catch (e) { /* 消せない名前は残る */ }
    }
  }

  // ---- nem.*（js-api §3。42 個の関数と platform・specVersion。generate・cancelGenerate は docs/spec/js-api.md §3.11・packages・features・specVersion は docs/spec/packages.md）。引数の型を揃えて中核へ渡す
  const call0 = function (op) { return function () { return inv(op, []); }; };
  nem = {
    message: function (t) { message(S("message", "text", t)); },
    insert: function (t) { inv("insert", [S("insert", "text", t)]); },
    point: call0("point"),
    gotoChar: function (n) { inv("gotoChar", [I("gotoChar", "n", n)]); },
    bufferString: call0("bufferString"),
    bufferName: call0("bufferName"),
    lineText: function (n) {
      const l = I("lineText", "line", n), i = inBlock(l);
      return i >= 0 ? block.texts[i] : inv("lineText", [l]);
    },
    lineCount: function () { return useBlock() ? block.lineCount : inv("lineCount", []); },
    currentLine: call0("currentLine"),
    charCount: function (t) { return inv("charCount", [S("charCount", "text", t)]); },
    lineStart: function (n) {
      const l = I("lineStart", "line", n), i = inBlock(l);
      return i >= 0 ? block.starts[i] : inv("lineStart", [l]);
    },
    setBufferText: function (name, text) { inv("setBufferText", [S("setBufferText", "name", name), S("setBufferText", "text", text)]); },
    findFile: function (p) { inv("findFile", [S("findFile", "path", p)]); },
    call: function (name, args) {
      const n = S("call", "name", name);
      let a = {};
      if (args !== undefined && args !== null) {
        if (typeof args !== "object" || isArr(args)) throw new Error(n + ": 引数はオブジェクトで渡す");
        a = conv(args);
        if (a === BAD) throw new Error(n + ": 引数 " + (unconv(args, "") || "値が読めません"));
      }
      return inv("call", [n, a]);
    },
    commands: call0("commands"),
    runCommand: function (n) { inv("runCommand", [S("runCommand", "name", n)]); },
    keys: function (s) { inv("keys", [S("keys", "sequence", s)]); },
    bindKey: function (seq, command, o) {   // 第 3 引数 {keymap?, when?}（js-api §3.2）
      inv("bindKey", [S("bindKey", "sequence", seq), S("bindKey", "command", command), spec(oO("bindKey", "options", o), [])]);
    },
    defineKeymap: function (name, s) { inv("defineKeymap", [S("defineKeymap", "name", name), spec(O("defineKeymap", "spec", s), [])]); },
    defineCommand: function (name, fn, doc, opts) {   // 第 4 引数 {returnType?}（js-api §3.4・S-56）
      const n = S("defineCommand", "name", name), d = oS("defineCommand", "doc", doc);
      inv("defineCommand", [n, typeof fn === "function" ? fnTag(fn) : null, d === undefined ? "JavaScript で定義" : d,
                            spec(oO("defineCommand", "options", opts), [])]);
    },
    defineOption: function (s) { inv("defineOption", [spec(O("defineOption", "spec", s), [])]); },
    setOption: function (name, value, local) { inv("setOption", [S("setOption", "name", name), convOrNull(value), oB("setOption", "local", local)]); },
    getOption: function (name) { return inv("getOption", [S("getOption", "name", name)]); },
    defineMajorMode: function (s) { inv("defineMajorMode", [spec(O("defineMajorMode", "spec", s), ["indent", "preview", "revert"])]); },
    defineMinorMode: function (s) { inv("defineMinorMode", [spec(O("defineMinorMode", "spec", s), ["toggled"])]); },
    highlight: function (code, lang) { return inv("highlight", [S("highlight", "code", code), S("highlight", "lang", lang)]); },
    addHook: function (hook, id, fn) { inv("addHook", [S("addHook", "hook", hook), S("addHook", "id", id), fnTag(F("addHook", "fn", fn))]); },
    removeHook: function (hook, id) { inv("removeHook", [S("removeHook", "hook", hook), S("removeHook", "id", id)]); },
    setFace: function (name, s) { inv("setFace", [S("setFace", "name", name), spec(O("setFace", "spec", s), [])]); },
    setModeSyntax: function (mode, syntax) {
      const m = S("setModeSyntax", "mode", mode);
      const c = conv(syntax);
      inv("setModeSyntax", [m, c === BAD ? null : c]);
    },
    setSurvivalCard: function (card) { inv("setSurvivalCard", [spec(O("setSurvivalCard", "card", card), [])]); },
    defineProjectType: function (s) { inv("defineProjectType", [spec(O("defineProjectType", "spec", s), ["command"])]); },
    fileExists: function (p) { return inv("fileExists", [S("fileExists", "path", p)]); },
    readFile: function (p) { return inv("readFile", [S("readFile", "path", p)]); },
    setTimeout: function (fn, ms) { return inv("setTimeout", [fnTag(F("setTimeout", "fn", fn)), I("setTimeout", "ms", ms)]); },
    clearTimeout: function (id) { inv("clearTimeout", [I("clearTimeout", "id", id)]); },
    clearAllTimers: function () { inv("clearAllTimers", []); },
    defineAIPreset: function (s) { inv("defineAIPreset", [spec(O("defineAIPreset", "spec", s), ["system"])]); },
    generate: generate,
    cancelGenerate: cancelGenerate,
    // パッケージ（docs/spec/packages.md §3.2・§4.5）。読み込みの記録と機能の版は本体が持ち、ここは問い合わせるだけ
    packages: call0("packages"),
    features: call0("features"),
  };
  // 共通仕様の版（値のプロパティ。書き換えられない・nem.platform と同じ）。初めて読むときに本体へ聞く
  let specVersionCache = null;
  Object.defineProperty(nem, "specVersion", {
    get: function () { if (specVersionCache === null) specVersionCache = inv("specVersion", []); return specVersionCache; },
    set: function () {}, enumerable: true, configurable: false });
  const logger = function () { message(Array.prototype.join.call(arguments, " ")); };
  Object.defineProperty(g, "nem", {value: nem, writable: true, enumerable: true, configurable: true});
  Object.defineProperty(g, "ne", {value: nem, writable: true, enumerable: true, configurable: true});
  Object.defineProperty(g, "console", {value: {log: logger, error: logger}, writable: true, enumerable: false, configurable: true});
})();
