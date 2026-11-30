// NemScript: nem.* の JS 側（js-api.md §3）。ScriptHost.cpp の kBootstrap の後に AddScriptToExecuteOnDocumentCreated で
// 連ねて走らせる（置き換えではない。kBootstrap が作った nem オブジェクトの性質を上書き・追加する）。
//   - すべての nem.* は H.invoke(kind, JSON.stringify([引数…]), "") を同期で呼ぶ。戻りは {"ok": 値} か {"error": 文言}（Bindings.h）
//   - 関数（コマンドの本体・indent・preview・フック・toggled・project の command・組の system）は JS 側の表に残し、
//     宣言には {"$fn": true} の目印だけを渡す。ホストは __nemCall(kind, id, arg) で呼び戻す（AD-5）
//   - nem.platform は "win"（読み取り専用）。ne は nem の別名。console は {log, error} だけ（nem.message へ）
//   - タイマーは JS 側（window.setTimeout）。id は 1 から・戻さない・負の ms は 0・呼び戻しの後に redraw を頼む
#pragma once

namespace nem {

inline const wchar_t* kBootstrapBindings = LR"JS(
(function () {
  var H = chrome.webview.hostObjects.sync.nemhost;
  var nem = globalThis.nem || {};
  var hasOwn = function (o, k) { return Object.prototype.hasOwnProperty.call(o, k); };
  var cmds = {}, indents = {}, previews = {}, hooks = {}, toggles = {}, projectCmds = {}, systems = {};
  var FN = {"$fn": true};

  // ---- JS の値 → nem の値（§3.0.1）。undefined の鍵は落とす・配列とオブジェクトは中身を変換・関数は {}・小数は誤り ----
  function conv(v, name, path) {
    if (v === undefined || v === null) return null;
    var t = typeof v;
    if (t === "boolean" || t === "string") return v;
    if (t === "number") {
      if (!Number.isInteger(v)) throw new Error(name + ": 引数 " + path + " の " + String(v) + "（数は整数だけ）");
      return v;
    }
    if (t === "function") return {};
    if (Array.isArray(v)) {
      var a = [];
      for (var i = 0; i < v.length; i++) a.push(conv(v[i], name, path + "[" + i + "]"));
      return a;
    }
    if (t === "object") {
      var o = {};
      for (var k in v) {
        if (!hasOwn(v, k) || v[k] === undefined) continue;
        o[k] = conv(v[k], name, path ? path + "." + k : k);
      }
      return o;
    }
    return null;
  }
  // 戻りの変換（変換できない物は null。例外にしない）
  function toNem(v) { try { return conv(v, "", ""); } catch (e) { return null; } }
  function str(v) { return v === undefined || v === null ? "" : String(v); }
  function isThenable(v) { return v !== null && typeof v === "object" && typeof v.then === "function"; }

  // ---- ホストへ ----
  function inv(kind, args) {
    var o = JSON.parse(H.invoke(kind, JSON.stringify(args), ""));
    if (o && o.error !== undefined) throw new Error(o.error);
    return o ? o.ok : null;
  }
  function invNull(kind, args) { inv(kind, args); }

  // 宣言の関数の鍵を表へ移し、目印に置き換えた浅い写しを返す
  function withFns(spec, id, keys, tables) {
    var o = {};
    for (var k in spec) if (hasOwn(spec, k) && spec[k] !== undefined) o[k] = spec[k];
    for (var i = 0; i < keys.length; i++) {
      if (typeof o[keys[i]] === "function") { tables[i][id] = o[keys[i]]; o[keys[i]] = FN; }
    }
    return o;
  }
  function specOf(spec) { return spec !== null && typeof spec === "object" ? spec : {}; }

  // ---- 3.1 バッファ・位置（作業のバッファ） ----
  nem.message = function (text) { invNull("message", [str(text)]); };
  nem.insert = function (text) { invNull("insert", [str(text)]); };
  nem.point = function () { return inv("point", []); };
  nem.gotoChar = function (n) { invNull("gotoChar", [conv(Math.trunc(Number(n) || 0), "gotoChar", "n")]); };
  nem.bufferString = function () { return inv("bufferString", []); };
  nem.bufferName = function () { return inv("bufferName", []); };
  nem.lineText = function (line) { return inv("lineText", [Math.trunc(Number(line) || 0)]); };
  nem.lineCount = function () { return inv("lineCount", []); };
  nem.currentLine = function () { return inv("currentLine", []); };
  nem.charCount = function (text) { return inv("charCount", [str(text)]); };
  nem.lineStart = function (line) { return inv("lineStart", [Math.trunc(Number(line) || 0)]); };
  nem.setBufferText = function (name, text) { invNull("setBufferText", [str(name), str(text)]); };
  nem.findFile = function (path) { invNull("findFile", [str(path)]); };

  // ---- 3.2 コマンド ----
  nem.call = function (name, args) {
    name = str(name);
    if (args === undefined || args === null) args = {};
    if (typeof args !== "object" || Array.isArray(args)) throw new Error(name + ": 引数はオブジェクトで渡す");
    if (hasOwn(cmds, name)) {
      // JS のコマンドは往復せずに呼ぶ（記録しない）。関数は args の中身を 1 つ受ける
      var a = args.args;
      return cmds[name](a === undefined || a === null ? {} : a);
    }
    return inv("call", [name, conv(args, name, "")]);
  };
  nem.commands = function () { return inv("commands", []); };
  nem.runCommand = function (name) { invNull("runCommand", [str(name)]); };
  nem.keys = function (sequence) { invNull("keys", [str(sequence)]); };
  nem.bindKey = function (sequence, command) { invNull("bindKey", [str(sequence), str(command)]); };
  nem.defineCommand = function (name, fn, doc) {
    name = str(name);
    cmds[name] = typeof fn === "function" ? fn : function () {};
    invNull("defineCommand", [name, typeof doc === "string" ? doc : null]);
  };

  // ---- 3.3 設定項目 ----
  nem.defineOption = function (spec) { invNull("defineOption", [conv(specOf(spec), "defineOption", "")]); };
  nem.setOption = function (name, value, local) {
    name = str(name);
    invNull("setOption", [name, conv(value, name, "value"), !!local]);
  };
  nem.getOption = function (name) { return inv("getOption", [str(name)]); };

)JS"
// MSVC の文字列リテラルの長さの上限（C2026）を避けるため、ここで 2 つの raw 文字列に分ける（隣り合う文字列は連結される。JS の中身は同じ）。
LR"JS(
  // ---- 3.4 モード ----
  nem.defineMajorMode = function (spec) {
    var s = specOf(spec);
    var o = withFns(s, str(s.name), ["indent", "preview"], [indents, previews]);
    invNull("defineMajorMode", [conv(o, "defineMajorMode", "")]);
  };
  nem.defineMinorMode = function (spec) {
    var s = specOf(spec);
    var o = withFns(s, str(s.name), ["toggled"], [toggles]);
    invNull("defineMinorMode", [conv(o, "defineMinorMode", "")]);
  };
  nem.highlight = function (code, lang) { return inv("highlight", [str(code), str(lang)]); };

  // ---- 3.5 フック ----
  nem.addHook = function (hook, id, fn) {
    hook = str(hook); id = str(id);
    hooks[hook + "\x01" + id] = typeof fn === "function" ? fn : function () {};
    invNull("addHook", [hook, id]);
  };
  nem.removeHook = function (hook, id) {
    hook = str(hook); id = str(id);
    delete hooks[hook + "\x01" + id];
    invNull("removeHook", [hook, id]);
  };

  // ---- 3.6 見た目 ----
  nem.setFace = function (name, spec) { invNull("setFace", [str(name), conv(specOf(spec), "setFace", "")]); };

  // ---- 3.7 プロジェクトの型・ファイル ----
  nem.defineProjectType = function (spec) {
    var s = specOf(spec);
    var o = withFns(s, str(s.name), ["command"], [projectCmds]);
    invNull("defineProjectType", [conv(o, "defineProjectType", "")]);
  };
  nem.fileExists = function (path) { return inv("fileExists", [str(path)]); };
  nem.readFile = function (path) { return inv("readFile", [str(path)]); };

  // ---- 3.8 タイマー（JS 側。id は 1 から・戻さない・負の ms は 0・余分な引数は渡さない） ----
  var timers = {}, nextTimer = 1;
  nem.setTimeout = function (fn, ms) {
    var id = nextTimer++;
    ms = Number(ms);
    if (!(ms > 0)) ms = 0;
    timers[id] = window.setTimeout(function () {
      delete timers[id];
      try { if (typeof fn === "function") fn(); }
      catch (e) { nem.message("JS error（setTimeout）: " + String(e)); }
      H.invoke("redraw", "[]", "");
    }, ms);
    return id;
  };
  nem.clearTimeout = function (id) {
    if (timers[id] !== undefined) { window.clearTimeout(timers[id]); delete timers[id]; }
  };
  nem.clearAllTimers = function () {
    for (var k in timers) if (hasOwn(timers, k)) window.clearTimeout(timers[k]);
    timers = {};
  };

  // ---- 3.9 AI の組 ----
  nem.defineAIPreset = function (spec) {
    var s = specOf(spec);
    var o = withFns(s, str(s.name), ["system"], [systems]);
    invNull("defineAIPreset", [conv(o, "defineAIPreset", "")]);
  };

  // ---- platform・version（読み取り専用）・別名・console ----
  Object.defineProperty(nem, "platform", {value: "win", writable: false, enumerable: true, configurable: false});
  Object.defineProperty(nem, "version", {value: "0.1.0", writable: false, enumerable: true, configurable: false});
  globalThis.nem = nem;
  globalThis.ne = nem;
  var logger = function () { nem.message(Array.prototype.join.call(arguments, " ")); };
  globalThis.console = {log: logger, error: logger};

  // ---- ホストからの呼び戻し。戻りは {ok: 値} か {error: "JS error: …"} ----
  var tables = {command: cmds, indent: indents, preview: previews, hook: hooks, toggled: toggles, projectCommand: projectCmds, system: systems};
  Object.defineProperty(globalThis, "__nemCall", {
    value: function (kind, id, arg) {
      var tbl = tables[kind];
      var fn = tbl && tbl[id];
      if (typeof fn !== "function") return {error: "JS error: 関数がありません: " + kind + " " + id};
      try {
        var r = kind === "preview" ? fn(arg[0], arg[1]) : fn(arg);
        if (isThenable(r)) {
          // Promise は結果 null。後で失敗したらエコーに出す（js-api.md §3 call）
          r.then(null, function (e) { nem.message("JS error（async）: " + String(e)); });
          return {ok: null};
        }
        return {ok: toNem(r)};
      } catch (e) { return {error: "JS error: " + String(e)}; }
    }
  });
  // load-file・同梱 JS の読み込み: classic script として評価（間接 eval）。誤りは行番号つき（取れなければ無し）
  Object.defineProperty(globalThis, "__nemLoad", {
    value: function (code) {
      try { (0, eval)(code); return {ok: null}; }
      catch (e) {
        var st = e && e.stack ? String(e.stack) : "";
        var m = /<anonymous>:(\d+):\d+/.exec(st);
        return {error: m ? "JS error（" + m[1] + " 行目）: " + String(e) : "JS error: " + String(e)};
      }
    }
  });
  Object.defineProperty(globalThis, "__nemClearTimers", {value: function () { nem.clearAllTimers(); }});
})();
)JS";

} // namespace nem
