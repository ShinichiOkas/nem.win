// このファイルは Claude Code が作成した。GNU Emacs の M-x doctor の対話の作りを参考にした（コードは写していない）。
// 中身は LLM とのチャット。返事は nem.generate（docs/proposal-generate.md・提案中）で取る。共通仕様の nem.* だけを使う。
(function () {
  const BUF = "*doctor*";
  const TAG = "doctor-chat";
  const PROMPT = "あなた> ";
  const BOT = "AI> ";
  const WAITING = "… 応答待ち（C-c C-c で取り消し）";
  const HEADER = "doctor: LLM とのチャット（提供元・モデルは M-x llm-select-provider）\n" +
    "RET 送信 / C-j 改行 / C-c C-c 取り消し / C-c C-k 新しい会話 / C-c C-q 閉じる\n\n";

  // 状態はグローバルに 1 つだけ持つ（load-file で読み直しても会話が切れない）
  const st = globalThis.__doctorState || (globalThis.__doctorState = {
    turns: [],      // {role: "user" | "assistant", text}
    dropped: 0,     // 上限で落とした発言の数
    pending: null,  // {text} 送信中の利用者の発言
    notice: "",     // 画面にだけ出す 1 行（失敗・取り消し）
    rendered: "",   // 最後に書いた、入力欄より前の本文
    seq: 0,         // 会話の世代（古い返事を捨てる）
    watch: null,    // 送信中だけ走る見張りのタイマー
    faces: false    // 顔を作ったか
  });

  nem.defineOption({
    name: "doctor-system", type: "string", group: "doctor",
    default: "あなたはテキストエディタ nem の中で会話する聞き役のアシスタントです。日本語で、短く簡潔に、親しみやすく答えてください。",
    doc: "M-x doctor が LLM へ渡す指示（system）。空なら渡さない"
  });
  nem.defineOption({
    name: "doctor-max-history", type: "integer", default: 40, group: "doctor",
    doc: "M-x doctor が覚えておく発言の数の上限（利用者と AI の発言の合計）。超えた古い発言から落とす"
  });

  // 顔は M-x doctor の時に作る（読み込み時に作ると、使わない利用者の custom.json の @faces にも書かれる。tetris と同じ）
  function ensureFaces() {
    if (st.faces) return;
    st.faces = true;
    nem.setFace("doctor-prompt", { fg: 4, bold: true });
    nem.setFace("doctor-bot", { fg: 2, bold: true });
    nem.setFace("doctor-notice", { fg: 1 });
    nem.setFace("doctor-header", { italic: true });
  }

  nem.defineMajorMode({
    name: "doctor-mode",
    lighter: "Doctor",
    parent: "text-mode",
    doc: "LLM とチャットする。RET で送信、C-j で改行",
    keys: {
      "RET": "doctor-send",
      "C-j": "doctor-newline",
      "C-c C-c": "doctor-cancel",
      "C-c C-k": "doctor-clear",
      "C-c C-q": "doctor-quit"
    },
    syntax: {
      numbers: false,
      patterns: [
        { match: "^あなた> ", face: "doctor-prompt" },
        { match: "^AI> ", face: "doctor-bot" },
        { match: "^※.*$", face: "doctor-notice" },
        { match: "^(doctor: |RET 送信 ).*$", face: "doctor-header" }
      ]
    }
  });

  function bufExists() {
    try { return nem.call("buffer-list").some(function (b) { return b.name === BUF; }); } catch (e) { return false; }
  }

  function fmt(prefix, text) {
    return prefix + text.replace(/\s+$/, "").replace(/\n/g, "\n  ");
  }

  function base() {
    let s = HEADER;
    if (st.dropped > 0) s += "（古い発言 " + st.dropped + " 件は省きました）\n\n";
    st.turns.forEach(function (t) {
      s += t.role === "user" ? fmt(PROMPT, t.text) + "\n" : fmt(BOT, t.text) + "\n\n";
    });
    return s;
  }

  // 入力欄より前の本文（待っているあいだは、利用者の発言と待ちの行まで）
  function head() {
    let s = base();
    if (st.pending) return s + fmt(PROMPT, st.pending.text) + "\n" + WAITING + "\n";
    if (st.notice) s += "※ " + st.notice + "\n\n";
    return s + PROMPT;
  }

  // いまの入力欄（最後に書いた本文より後ろ）を読む
  function readDraft() {
    try {
      let full;
      if (nem.bufferName() === BUF) {
        full = nem.bufferString();
      } else {
        const out = nem.call("buffer-lines", { buffer: BUF, start: 1, count: 100000 });
        const rows = String(out).split("\n").slice(1);
        const lines = [];
        rows.forEach(function (r) { const m = /^\d+\| ?(.*)$/.exec(r); if (m) lines.push(m[1]); });
        full = lines.join("\n");
      }
      if (st.rendered && full.indexOf(st.rendered) === 0) return full.slice(st.rendered.length);
      const i = full.lastIndexOf(PROMPT);
      return i >= 0 ? full.slice(i + PROMPT.length) : "";
    } catch (e) {
      return "";
    }
  }

  function render(draft) {
    const h = head();
    st.rendered = h;
    const text = h + (draft || "");
    nem.setBufferText(BUF, text);
    if (nem.bufferName() === BUF) nem.gotoChar(nem.charCount(text));
  }

  function stopWatch() {
    if (st.watch !== null) { nem.clearTimeout(st.watch); st.watch = null; }
  }

  function cancelRunning() {
    stopWatch();
    if (typeof nem.cancelGenerate === "function") {
      try { return nem.cancelGenerate(TAG); } catch (e) { return 0; }
    }
    return 0;
  }

  function reset() {
    st.seq++;
    cancelRunning();
    st.turns = [];
    st.dropped = 0;
    st.pending = null;
    st.notice = "";
    st.rendered = "";
  }

  // 送信中だけ走る見張り: バッファが閉じられたら、生成を取り消して何も残さない
  function watch() {
    st.watch = nem.setTimeout(function () {
      st.watch = null;
      if (!st.pending) return;
      if (!bufExists()) { reset(); return; }
      watch();
    }, 1000);
  }

  function trim() {
    const max = Math.max(2, parseInt(nem.getOption("doctor-max-history"), 10) || 40);
    while (st.turns.length > max) { st.turns.shift(); st.dropped++; }
    while (st.turns.length > 0 && st.turns[0].role !== "user") { st.turns.shift(); st.dropped++; }
  }

  function onReply(seq, text, r) {
    if (seq !== st.seq || !st.pending) return;
    stopWatch();
    st.pending = null;
    if (!bufExists()) { reset(); return; }
    const draft = readDraft().replace(/^\s*$/, "");
    const answer = String((r && r.text) || "").replace(/\s+$/, "");
    st.turns.push({ role: "user", text: text });
    st.turns.push({ role: "assistant", text: answer || "（空の返事でした）" });
    trim();
    st.notice = r && r.stopReason === "max_tokens" ? "返事が長さの上限で途切れました" : "";
    render(draft);
  }

  function onFail(seq, text, e) {
    if (seq !== st.seq || !st.pending) return;
    stopWatch();
    st.pending = null;
    if (!bufExists()) { reset(); return; }
    const typed = readDraft().replace(/^\s*$/, "");
    st.notice = e && e.cancelled ? "取り消しました（送った文を入力欄へ戻しました）"
      : "失敗: " + String((e && e.message) || e) + "（送った文を入力欄へ戻しました）";
    render(typed ? text + "\n" + typed : text);
  }

  function messages(text) {
    const msgs = st.turns.map(function (t) { return { role: t.role, content: t.text }; });
    msgs.push({ role: "user", content: text });
    const max = Math.max(2, parseInt(nem.getOption("doctor-max-history"), 10) || 40);
    while (msgs.length > max) msgs.shift();
    while (msgs.length > 1 && msgs[0].role !== "user") msgs.shift();
    return msgs;
  }

  nem.defineCommand("doctor-send", function () {
    if (nem.bufferName() !== BUF) { nem.message("doctor-send: " + BUF + " の中で使います（M-x doctor）"); return null; }
    if (st.pending) { nem.message("doctor: 応答待ちです（C-c C-c で取り消し）"); return null; }
    const text = readDraft().replace(/^\s+|\s+$/g, "");
    if (!text) { nem.message("doctor: 何も入力されていません"); return null; }
    if (typeof nem.generate !== "function") {
      st.notice = "この nem には nem.generate がありません（送れません）";
      render(text);
      return null;
    }
    st.notice = "";
    st.pending = { text: text };
    const seq = ++st.seq;
    const req = { tag: TAG, messages: messages(text) };
    const system = nem.getOption("doctor-system");
    if (typeof system === "string" && system) req.system = system;
    render("");
    watch();
    let p;
    try { p = nem.generate(req); } catch (e) { p = Promise.reject(e); }
    p.then(function (r) { onReply(seq, text, r); }, function (e) { onFail(seq, text, e); });
    return null;
  }, "doctor: 入力欄の文を LLM へ送る");

  nem.defineCommand("doctor-newline", function () {
    if (nem.bufferName() !== BUF) { nem.message("doctor-newline: " + BUF + " の中で使います（M-x doctor）"); return null; }
    nem.call("insert", { text: "\n" });
    return null;
  }, "doctor: 入力欄で改行する（RET は送信）");

  nem.defineCommand("doctor-cancel", function () {
    if (!st.pending) { nem.message("doctor: 送信中の生成はありません"); return null; }
    nem.message("doctor: 取り消しています…");
    cancelRunning();
    return null;
  }, "doctor: 送信中の生成を取り消す");

  function fresh() {
    reset();
    render("");
  }

  nem.defineCommand("doctor-clear", function () {
    if (nem.bufferName() !== BUF) { nem.message("doctor-clear: " + BUF + " の中で使います（M-x doctor）"); return null; }
    fresh();
    return null;
  }, "doctor: 会話を消して新しく始める");

  nem.defineCommand("doctor-quit", function () {
    reset();
    if (bufExists()) nem.call("kill-buffer", { name: BUF });
    return null;
  }, "doctor: 会話を終えて *doctor* を閉じる");

  // M-x doctor は前置引数（C-u）を JS へ渡さないので、新しい会話は doctor-new か C-c C-k
  nem.defineCommand("doctor", function (args) {
    ensureFaces();
    const exists = bufExists();
    const startNew = !!(args && args.new);
    if (!exists) reset();
    else if (startNew) reset();
    nem.call("switch-to-buffer", { name: BUF });
    if (!exists) nem.call("doctor-mode");
    if (!exists || startNew) render("");
    return null;
  }, "doctor: LLM とチャットする *doctor* を開く（あれば移る）。新しい会話は doctor-new");

  nem.defineCommand("doctor-new", function () {
    nem.call("doctor", { args: { new: true } });
    return null;
  }, "doctor: 会話を消して *doctor* を新しく始める");
})();
