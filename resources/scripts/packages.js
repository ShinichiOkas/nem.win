// packages --- パッケージの一覧と説明（M-x list-packages・M-x describe-package）
// Author: Claude Code
// Version: 1.1
// Package-Requires: nem 0.1, package 1
// Keywords: package, help
// URL: https://github.com/ShinichiOkas/nem.win/blob/main/docs/proposal-packages.md
//
// Commentary: nem.win の built-in package（M-x describe-package の名前の確認と補完は本体。ここの package-describe が表示する）（docs/proposal-packages.md §7.2）。読み込みの記録は本体が持ち、ここは nem.packages() の値を表にして見せるだけ。
// 共通仕様の nem.* だけを使う（nem.mac が採るときは同じファイルを nem.mac の built-in の置き場に置く（nem.mac も置き場を scripts に改める。docs/spec-sync.md S-79））。
(function () {
  const BUF = "*Packages*";
  const FIRST_ROW = 3;   // 0 行目は要約・1 行目は user package の置き場・2 行目は列の見出し・3 行目から 1 行 1 パッケージ

  const st = {
    rows: [],      // 表の行 i（= 行 FIRST_ROW + i）のパッケージ（nem.packages() の要素）
    faces: false
  };

  // 顔は M-x list-packages の時に作る（読み込み時に作ると、使わない利用者の custom.json の @faces にも書かれる。doctor・tetris と同じ）
  function ensureFaces() {
    if (st.faces) return;
    st.faces = true;
    nem.setFace("package-header", { fg: 4, bold: true });
    nem.setFace("package-bad", { fg: 1 });
    nem.setFace("package-off", { fg: 3 });
    nem.setFace("package-ok", { fg: 2 });
  }

  nem.defineMajorMode({
    name: "package-menu-mode",
    lighter: "Packages",
    parent: "special-mode",
    doc: "パッケージの一覧。RET か ? でその行の説明、g で読み直し、q で閉じる",
    keys: {
      "RET": "package-menu-describe-package",
      "?": "package-menu-describe-package",
      "g": "package-menu-refresh",
      "q": "quit-window",
      "i": "package-menu-mark-install",
      "d": "package-menu-mark-delete",
      "x": "package-menu-execute",
      "U": "package-menu-mark-upgrades"
    },
    syntax: {
      numbers: false,
      patterns: [
        { match: "^(nem |名前 ).*$", face: "package-header" },
        { match: "\\b(skipped|error)\\b", face: "package-bad" },
        { match: "\\bdisabled\\b", face: "package-off" },
        { match: "\\bloaded\\b", face: "package-ok" }
      ]
    }
  });

  // n 桁まで空白で埋める（英数字の列。説明は最後の列で、日本語の幅は気にしない）
  // n 桁まで空白で埋める（英数字の列。説明は最後の列なので日本語の幅は気にしない）
  function pad(s, n) {
    s = String(s);
    return s.length >= n ? s : s + new Array(n - s.length + 1).join(" ");
  }

  function packages() {
    // 名前の順。同じ名前（built-in と user）は由来で見分ける
    return nem.packages().slice().sort(function (a, b) {
      if (a.name !== b.name) return a.name < b.name ? -1 : 1;
      return a.origin < b.origin ? -1 : a.origin > b.origin ? 1 : 0;
    });
  }

  function summary(list) {
    let ver = "nem";
    try {
      const m = /^nem [0-9.]+ \([^)]*\)/.exec(String(nem.call("version")));   // "nem 0.1.8 (commit, 日時)"。置き場の案内は付けない
      if (m) ver = m[0];
    } catch (e) { /* 版の表示が無くても一覧は出す */ }
    const builtin = list.filter(function (p) { return p.origin === "built-in"; }).length;
    return ver + "（共通仕様 " + nem.specVersion + "）  built-in " + builtin + "・user " + (list.length - builtin);
  }

  function render(keepLine) {
    const list = packages();
    st.rows = list;
    let wName = 6, wVer = 7;
    list.forEach(function (p) {
      wName = Math.max(wName, p.name.length);
      wVer = Math.max(wVer, String(p.version === null ? "-" : p.version).length);
    });
    wName += 2;
    wVer += 2;
    let dir = "";
    try { dir = String(nem.call("package-user-directory")); } catch (e) { /* 置き場の行が出せなくても一覧は出す */ }
    let text = summary(list) + "\nuser package の置き場: " + (dir || "（不明）") + "（user-scripts-directory。無ければ作って *.js を置く）\n" + pad("名前", wName - 2) + pad("版", wVer - 1) + pad("状態", 8) + pad("由来", 8) + "説明\n";   // 見出しの日本語は 1 字が 2 桁
    list.forEach(function (p) {
      let desc = p.description === null ? "" : p.description;
      if (p.status !== "loaded" && p.reason) desc += (desc ? "  ※ " : "※ ") + p.reason;
      text += pad(p.name, wName) + pad(p.version === null ? "-" : p.version, wVer) + pad(p.status, 10) + pad(p.origin, 10) + desc + "\n";
    });
    text += "\nRET / ? 説明・g 読み直し・q 閉じる（i d x U は予約: パッケージ管理は未実装）\n";
    nem.setBufferText(BUF, text);
    if (nem.bufferName() === BUF) {
      const line = list.length === 0 ? 0 : Math.min(Math.max(keepLine === undefined ? FIRST_ROW : keepLine, FIRST_ROW), FIRST_ROW + list.length - 1);
      nem.gotoChar(nem.lineStart(line));
    }
  }

  function bufExists() {
    try { return nem.call("buffer-list").some(function (b) { return b.name === BUF; }); } catch (e) { return false; }
  }

  nem.defineCommand("list-packages", function () {
    ensureFaces();
    const existed = bufExists();
    nem.call("switch-to-buffer", { name: BUF });
    if (!existed) nem.call("package-menu-mode");
    render();
    return null;
  }, "パッケージの一覧 *Packages* を開く（読み込んだ built-in package と user package・状態・説明）");

  nem.defineCommand("package-menu-refresh", function () {
    if (nem.bufferName() !== BUF) { nem.message("package-menu-refresh: " + BUF + " の中で使います（M-x list-packages）"); return null; }
    render(nem.currentLine());
    nem.message("パッケージの一覧を読み直しました");
    return null;
  }, "package-menu: 一覧を読み直す");

  // 予約（パッケージ管理は v1 の範囲外。proposal-packages §9）
  ["package-menu-mark-install", "package-menu-mark-delete", "package-menu-execute", "package-menu-mark-upgrades"].forEach(function (name) {
    nem.defineCommand(name, function () { nem.message("未実装: " + name); return null; }, "未実装（パッケージ管理は予約）");
  });

  function requirementLines(p) {
    const lines = [];
    p.requires.forEach(function (r) {
      const unmet = p.status === "skipped" && String(p.reason || "").indexOf(r.name + " " + r.version + " が要る") >= 0;
      lines.push("    " + (unmet ? "✗ " : "✓ ") + r.name + " " + r.version);
    });
    return lines;
  }

  function describe(p) {
    const out = [];
    out.push("パッケージ " + p.name + "（" + p.origin + "・" + p.status + "）");
    out.push("  版: " + (p.version === null ? "不明（Version が無い）" : p.version));
    out.push("  説明: " + (p.description === null ? "（なし）" : p.description));
    out.push("  ファイル: " + p.file);
    out.push("  状態: " + p.status);
    if (p.reason) out.push("  理由: " + p.reason);
    if (p.requires.length > 0) {
      out.push("  要求:");
      requirementLines(p).forEach(function (l) { out.push(l); });
    } else {
      out.push("  要求: なし");
    }
    if (p.keywords.length > 0) out.push("  Keywords: " + p.keywords.join(", "));
    if (p.url !== null) out.push("  URL: " + p.url);
    if (p.author !== null) out.push("  Author: " + p.author);
    (p.notes || []).forEach(function (n) { out.push("  注記: " + n); });
    return out.join("\n");
  }

  function show(list) {
    nem.call("switch-to-buffer", { name: "*Help*" });
    nem.call("help-mode");
    nem.setBufferText("*Help*", list.map(describe).join("\n\n") + "\n");
    nem.gotoChar(0);
  }

  // M-x describe-package（名前を尋ねる・知らない名前の誤りは本体の describe-package）がここへ来る。args.name のパッケージ（同名は両方）を出す
  nem.defineCommand("package-describe", function (args) {
    const name = args && typeof args.name === "string" ? args.name : "";
    const hits = nem.packages().filter(function (p) { return p.name === name; });
    if (hits.length === 0) { nem.message("describe-package: 知らないパッケージ: " + name); return null; }
    show(hits);
    return null;
  }, "package-describe: 名前のパッケージを *Help* に説明する（M-x describe-package の表示）");

  nem.defineCommand("package-menu-describe-package", function () {
    if (nem.bufferName() !== BUF) { nem.message("package-menu-describe-package: " + BUF + " の中で使います（M-x list-packages）"); return null; }
    const p = st.rows[nem.currentLine() - FIRST_ROW];
    if (!p) { nem.message("パッケージの行ではありません"); return null; }
    show([p]);
    return null;
  }, "package-menu: ポイントの行のパッケージを説明する");

  // Emacs の C-h P に当たる。nem では C-h は DEL なので <f1> P
  nem.bindKey("<f1> P", "describe-package");
})();
