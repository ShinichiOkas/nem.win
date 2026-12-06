// Markdown のモード（nem に同梱。text-mode の子）。
// AD-5: 色付けは規則の宣言だけ（行に当てるのは Swift）。プレビューの HTML への変換と編集のコマンドは、たまにしか走らない処理なので JS。
//   見出し・太字・斜体・打ち消し・コード・コードブロック（中は言語のモードで色付け）・リンク・画像・引用・リスト・チェックボックス・表・水平線
//   C-c C-c p プレビュー（打つと追従）・RET リストの続き・C-c C-x チェックボックス・C-c C-s b/i/c/s 太字・斜体・コード・打ち消し
//   C-c C-l リンク・C-c C-n / C-c C-p 次・前の見出し
// 全体を即時関数で包む（load-file で何度読み直しても SyntaxError にならない）。
// 位置（nem.point・lineStart）は書記素クラスタで数えるので、JS の文字列の長さを位置に足すときは nem.charCount を使う（.length は UTF-16）。

(function () {
  // ---------------------------------------------------------------- 色付けの規則（宣言）

  const mdSyntax = {
    numbers: false,
    exclusive: true,            // 先に当たった規則を優先（コードの中の * などを太字にしない）
    alignTables: true,          // 表の桁を揃えて見せる（ファイルは書き換えない）
    blockComment: ["<!--", "-->"],
    codeBlock: {
      begin: "^\\s*(```|~~~)\\s*([\\w+#.-]*)", end: "^\\s*(```|~~~)\\s*$", languageGroup: 2,
      face: "code-block", fenceFace: "markup",
      aliases: {javascript: "js-mode", typescript: "js-mode", ts: "js-mode", jsx: "js-mode", tsx: "js-mode",
                json: "js-mode", "c++": "c++-mode", cpp: "c++-mode", objc: "c-mode", h: "c-mode"},
    },
    patterns: [
      // 行内のコード（最初に。中の記号を塗らせない）
      {match: "(`+)([^`]+?)(\\1)", faces: {1: "markup", 2: "code", 3: "markup"}},
      // 画像・リンク・自動リンク
      {match: "(!\\[)([^\\]]*)(\\]\\()([^)\\s]+)((?:\\s+\"[^\"]*\")?\\))", faces: {1: "markup", 2: "link", 3: "markup", 4: "url", 5: "markup"}},
      {match: "(\\[)([^\\]]+)(\\]\\()([^)\\s]+)((?:\\s+\"[^\"]*\")?\\))", faces: {1: "markup", 2: "link", 3: "markup", 4: "url", 5: "markup"}},
      {match: "(\\[)([^\\]]+)(\\]\\[)([^\\]]*)(\\])", faces: {1: "markup", 2: "link", 3: "markup", 4: "url", 5: "markup"}},
      {match: "^\\s*(\\[[^\\]]+\\]:)\\s*(\\S+)", faces: {1: "link", 2: "url"}},
      {match: "<https?://[^>\\s]+>", face: "link"},
      {match: "https?://[^\\s)>\\]]+", face: "link"},
      // 見出し
      {match: "^(#)\\s+(.*)$", faces: {1: "markup", 2: "heading-1"}},
      {match: "^(##)\\s+(.*)$", faces: {1: "markup", 2: "heading-2"}},
      {match: "^(###)\\s+(.*)$", faces: {1: "markup", 2: "heading-3"}},
      {match: "^(#{4,6})\\s+(.*)$", faces: {1: "markup", 2: "heading-4"}},
      // 水平線（リストより先）
      {match: "^\\s*([-*_])(\\s*\\1){2,}\\s*$", face: "hr"},
      // 引用
      {match: "^(\\s*>+)(.*)$", faces: {1: "list-marker", 2: "quote"}},
      // チェックボックス・リスト
      {match: "^(\\s*[-*+]\\s+)(\\[[xX]\\])(\\s+)(.*)$", faces: {1: "list-marker", 2: "checkbox", 4: "checkbox-done"}},
      {match: "^(\\s*[-*+]\\s+)(\\[ \\])", faces: {1: "list-marker", 2: "checkbox"}},
      {match: "^(\\s*(?:[-*+]|\\d+[.)]))\\s", faces: {1: "list-marker"}},
      // 強調（太字の斜体 *** を先に。後だと ** に割られる）
      {match: "(\\*\\*\\*|___)(?=[^\\s*_])(.+?)(?<=[^\\s*_])(\\1)", faces: {1: "markup", 2: "bold-italic", 3: "markup"}},
      {match: "(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)(\\1)", faces: {1: "markup", 2: "bold", 3: "markup"}},
      {match: "(?<![*\\w])(\\*|_)(?=[^\\s*_])(.+?)(?<=[^\\s*_])(\\1)(?![*\\w])", faces: {1: "markup", 2: "italic", 3: "markup"}},
      {match: "(~~)(?=\\S)(.+?)(?<=\\S)(~~)", faces: {1: "markup", 2: "strike", 3: "markup"}},
      // 脚注・表・HTML のタグ
      {match: "\\[\\^[^\\]]+\\]", face: "link"},
      {match: "^\\s*\\|?\\s*:?-+:?\\s*(\\|\\s*:?-+:?\\s*)+\\|?\\s*$", face: "table"},
      {match: "\\|", face: "table"},
      {match: "</?[a-zA-Z][^>]*>", face: "markup"},
    ],
  };

  // ---------------------------------------------------------------- Markdown → HTML（プレビュー）

  // コードブロックの言語の別名（プレビューの色付け用。拡張子の名前に寄せる）
  const mdAliases = {javascript: "js", typescript: "ts", jsx: "js", tsx: "ts", json: "js", "c++": "cpp", objc: "c", h: "c"};

  function mdEscape(s) {
    return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
  }

  function mdSlug(s) {
    return s.toLowerCase().replace(/<[^>]+>/g, "").replace(/[^\w　-鿿＀-￯ -]/g, "").trim().replace(/\s+/g, "-");
  }

  // 行内の書式
  function mdInline(src) {
    const codes = [];
    // 行内のコードと \ のエスケープを、左から一度に拾って目印にする（エスケープした ` はコードを始めない。コードの中の \ はそのまま）
    let s = src.replace(/\\([!-\/:-@\[-`{-~])|(`+)([^`]+?)\2/g, function (_, ch, __, c) {
      if (ch !== undefined) return "\u0005" + ch.charCodeAt(0) + "\u0005";
      codes.push(c); return "\u0000" + (codes.length - 1) + "\u0000";
    });
    s = mdEscape(s);
    s = s.replace(/!\[([^\]]*)\]\(([^)\s]+)(?:\s+&quot;([^&]*)&quot;)?\)/g, function (_, alt, url, title) {
      return '<img src="' + url + '" alt="' + alt + '"' + (title ? ' title="' + title + '"' : "") + ">";
    });
    s = s.replace(/\[([^\]]+)\]\(([^)\s]+)(?:\s+&quot;([^&]*)&quot;)?\)/g, function (_, text, url, title) {
      return '<a href="' + url + '"' + (title ? ' title="' + title + '"' : "") + ">" + text + "</a>";
    });
    s = s.replace(/&lt;(https?:\/\/[^&\s]+)&gt;/g, '<a href="$1">$1</a>');
    s = s.replace(/(^|[\s(])(https?:\/\/[^\s<)]+)/g, '$1<a href="$2">$2</a>');
    s = s.replace(/(\*\*|__)(?=\S)(.+?)(?<=\S)\1/g, "<strong>$2</strong>");
    s = s.replace(/(^|[^*\w])(\*|_)(?=[^\s*_])(.+?)(?<=[^\s*_])\2(?![*\w])/g, "$1<em>$3</em>");
    s = s.replace(/~~(?=\S)(.+?)(?<=\S)~~/g, "<del>$1</del>");
    // 参照の形のリンク [文][id]・[文][]・[文] は目印にする（定義があるものだけ、後でリンクにする）
    s = s.replace(/(!?)\[([^\]\[\u0001\u0002\u0003^][^\]\[\u0001\u0002\u0003]*)\](?:\[([^\]\[\u0001\u0002\u0003]*)\])?(?!\()/g, function (_, bang, text, id) {
      return "\u0002" + bang + "\u0003" + text + "\u0003" + (id === undefined ? "-" : "=" + id) + "\u0002";
    });
    // 脚注の参照は目印にする（定義は後ろに書かれるので、全部を組んでから置き換える）
    s = s.replace(/\[\^([^\]\s]+)\]/g, "\u0001$1\u0001");
    s = s.replace(/(  |\\)$/gm, "<br>");
    s = s.replace(/\u0005(\d+)\u0005/g, function (_, n) { return mdEscape(String.fromCharCode(+n)); });
    return s.replace(/\u0000(\d+)\u0000/g, function (_, i) { return "<code>" + mdEscape(codes[+i]) + "</code>"; });
  }

  // 表の行を桁に割る。直前の \ が奇数個の | は区切りでなく、セルの中の |（コードの中でも）。画面の桁揃え（display.md §6）と同じ規則
  function mdCells(line) {
    let t = line.trim();
    if (t.startsWith("|")) t = t.slice(1);
    const cells = [];
    let cur = "", escaped = false, ended = false;
    for (const ch of t) {
      ended = ch === "|" && !escaped;
      if (ended) { cells.push(cur); cur = ""; }
      else if (ch === "|") cur = cur.slice(0, -1) + "|";
      else cur += ch;
      escaped = ch === "\\" && !escaped;
    }
    if (!ended) cells.push(cur);
    return cells.map(function (c) { return c.trim(); });
  }

  const mdListRe = /^(\s*)([-*+]|\d+[.)])\s+(.*)$/;
  const mdHrRe = /^\s*([-*_])(\s*\1){2,}\s*$/;
  const mdNoteRe = /^ {0,3}\[\^([^\]\s]+)\]:[ \t]*(.*)$/;          // 脚注の定義
  const mdRefRe = /^ {0,3}\[([^\]^][^\]]*)\]:[ \t]+<?([^\s>]+)>?(?:[ \t]+(?:"([^"]*)"|'([^']*)'|\(([^)]*)\)))?[ \t]*$/;  // 参照の形のリンクの定義
  const mdRefKey = function (s) { return s.trim().replace(/\s+/g, " ").toLowerCase(); };
  const mdAlertRe = /^\s*\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]\s*$/i;  // GitHub の注記（引用の 1 行目）

  // ブロック（見出し・段落・リスト・引用・コード・表・水平線・脚注の定義）。
  // notes は脚注の定義の集まり（id → HTML）。tight は詰めたリストの項目の中（段落を <p> で包まない）
  function mdBlocks(lines, notes, tight) {
    const out = [];
    let i = 0;
    const isBlank = function (l) { return /^\s*$/.test(l); };
    while (i < lines.length) {
      const line = lines[i];
      if (isBlank(line)) { i++; continue; }
      let m;
      // コードブロック
      if ((m = /^\s*(```|~~~)\s*([\w+#.-]*)/.exec(line))) {
        const fence = m[1], lang = m[2];
        const body = [];
        i++;
        while (i < lines.length && !new RegExp("^\\s*" + fence + "\\s*$").test(lines[i])) body.push(lines[i++]);
        i++;
        // 中は nem の色付け（バッファと同じ規則・Swift の処理）で色を付ける
        const l = (mdAliases[lang.toLowerCase()] || lang).replace(/-mode$/, "");
        const code = lang ? nem.highlight(body.join("\n"), l) : mdEscape(body.join("\n"));
        out.push('<pre><code' + (lang ? ' class="language-' + mdEscape(lang) + '"' : "") + ">" + code + "</code></pre>");
        continue;
      }
      // 見出し
      if ((m = /^(#{1,6})\s+(.*?)\s*#*\s*$/.exec(line))) {
        const n = m[1].length;
        out.push("<h" + n + ' id="' + mdSlug(m[2]) + '">' + mdInline(m[2]) + "</h" + n + ">");
        i++; continue;
      }
      if (i + 1 < lines.length && /^=+\s*$/.test(lines[i + 1]) && !mdListRe.test(line)) {
        out.push('<h1 id="' + mdSlug(line) + '">' + mdInline(line.trim()) + "</h1>"); i += 2; continue;
      }
      if (i + 1 < lines.length && /^-+\s*$/.test(lines[i + 1]) && !mdListRe.test(line) && !/^\s*>/.test(line)) {
        out.push('<h2 id="' + mdSlug(line) + '">' + mdInline(line.trim()) + "</h2>"); i += 2; continue;
      }
      // 水平線
      if (mdHrRe.test(line)) { out.push("<hr>"); i++; continue; }
      // 参照の形のリンクの定義（出さない。同じ名前は先に書いた方）
      if ((m = mdRefRe.exec(line))) {
        const key = mdRefKey(mdEscape(m[1]));
        if (!notes.refs.has(key)) notes.refs.set(key, {url: m[2], title: m[3] || m[4] || m[5] || ""});
        i++; continue;
      }
      // 脚注の定義（字下げした続きの行も含める）。ここでは出さず、末尾にまとめる
      if ((m = mdNoteRe.exec(line))) {
        const id = mdEscape(m[1]), body = [m[2]];   // 参照の側（エスケープ済みの本文から拾う）とそろえ、属性に生の字を入れない
        i++;
        while (i < lines.length) {
          if (/^( {2,}|\t)\S/.test(lines[i])) { body.push(lines[i++].replace(/^( {1,4}|\t)/, "")); continue; }
          if (isBlank(lines[i]) && i + 1 < lines.length && /^( {4}|\t)\s*\S/.test(lines[i + 1])) { body.push(""); i++; continue; }
          break;
        }
        if (!notes.has(id)) notes.set(id, mdBlocks(body, notes));
        continue;
      }
      // 引用
      if (/^\s*>/.test(line)) {
        const body = [];
        while (i < lines.length && !isBlank(lines[i]) && (/^\s*>/.test(lines[i]) || body.length > 0)) {
          body.push(lines[i].replace(/^\s*>\s?/, "")); i++;
        }
        const alert = mdAlertRe.exec(body[0]);
        if (alert) {
          const kind = alert[1].toLowerCase();
          out.push('<div class="alert alert-' + kind + '"><p class="alert-title">' + kind.charAt(0).toUpperCase() + kind.slice(1) + "</p>" +
                   mdBlocks(body.slice(1), notes) + "</div>");
        } else {
          out.push("<blockquote>" + mdBlocks(body, notes) + "</blockquote>");
        }
        continue;
      }
      // 表
      if (line.indexOf("|") >= 0 && i + 1 < lines.length && /^\s*\|?\s*:?-+:?\s*(\|\s*:?-+:?\s*)+\|?\s*$/.test(lines[i + 1])) {
        const head = mdCells(line);
        const aligns = mdCells(lines[i + 1]).map(function (c) {
          return c.startsWith(":") && c.endsWith(":") ? "center" : c.endsWith(":") ? "right" : c.startsWith(":") ? "left" : "";
        });
        const cell = function (tag, c, k) { return "<" + tag + (aligns[k] ? ' style="text-align:' + aligns[k] + '"' : "") + ">" + mdInline(c) + "</" + tag + ">"; };
        let h = "<table><thead><tr>" + head.map(function (c, k) { return cell("th", c, k); }).join("") + "</tr></thead><tbody>";
        i += 2;
        while (i < lines.length && lines[i].indexOf("|") >= 0 && !isBlank(lines[i])) {
          h += "<tr>" + mdCells(lines[i]).map(function (c, k) { return cell("td", c, k); }).join("") + "</tr>";
          i++;
        }
        out.push(h + "</tbody></table>");
        continue;
      }
      // リスト（字下げで入れ子）。項目の間か中に空行があれば「ゆったりした」リスト（段落を <p> で包む）、なければ詰める
      if ((m = mdListRe.exec(line))) {
        const indent = m[1].length;
        const ordered = /\d/.test(m[2]);
        const start = ordered ? parseInt(m[2], 10) : 1;
        const sameList = function (l) {
          const lm = mdListRe.exec(l);
          return lm && !mdHrRe.test(l) && lm[1].length === indent && /\d/.test(lm[2]) === ordered ? lm : null;
        };
        const items = [];
        let loose = false;
        while (i < lines.length) {
          const lm = sameList(lines[i]);
          if (!lm) break;
          const item = [lm[3]];
          i++;
          while (i < lines.length) {
            const l = lines[i];
            if (isBlank(l)) {
              // 空行の後も字下げが続けば同じ項目
              if (i + 1 < lines.length && /^\s+/.test(lines[i + 1]) && lines[i + 1].match(/^\s*/)[0].length > indent) { item.push(""); i++; continue; }
              break;
            }
            const sub = mdListRe.exec(l);
            if (sub && sub[1].length <= indent) break;
            if (!sub && !/^\s/.test(l) && /^(#|>|```|~~~)/.test(l)) break;
            item.push(l);
            i++;
          }
          // 続きの行の字下げは、いちばん浅いものの分だけ削る（入れ子の深さの違いを保つ）
          const depths = item.slice(1).map(function (l) { return l.match(/^\s*/)[0].length; }).filter(function (d, k) { return item[k + 1] !== "" && d > 0; });
          if (depths.length > 0) {
            const cut = new RegExp("^\\s{0," + Math.min(Math.min.apply(null, depths), indent + 4) + "}");
            for (let k = 1; k < item.length; k++) item[k] = item[k].replace(cut, "");
          }
          // 項目の中の空行の次が入れ子の印でなければ、段落が分かれている
          if (item.some(function (l, k) { return l === "" && k + 1 < item.length && !mdListRe.test(item[k + 1]); })) loose = true;
          items.push(item);
          // 空行を挟んで同じリストの項目が続く
          let j = i;
          while (j < lines.length && isBlank(lines[j])) j++;
          if (j > i && j < lines.length && sameList(lines[j])) { loose = true; i = j; }
        }
        let h = ordered ? (start !== 1 ? '<ol start="' + start + '">' : "<ol>") : "<ul>";
        items.forEach(function (item) {
          // チェックボックス（- [ ] / - [x]）
          const task = /^\[([ xX])\]\s+(.*)$/.exec(item[0]);
          let box = "";
          if (task) { box = '<input type="checkbox" disabled' + (task[1] !== " " ? " checked" : "") + "> "; item[0] = task[2]; }
          const inner = item.length > 1 || loose ? mdBlocks(item, notes, !loose) : mdInline(item[0]);
          h += "<li" + (task ? ' class="task"' : "") + ">" + box + inner + "</li>";
        });
        out.push(h + (ordered ? "</ol>" : "</ul>"));
        continue;
      }
      // 字下げのコード
      if (/^( {4}|\t)/.test(line)) {
        const body = [];
        while (i < lines.length && (/^( {4}|\t)/.test(lines[i]) || isBlank(lines[i]))) body.push(lines[i++].replace(/^( {4}|\t)/, ""));
        out.push("<pre><code>" + mdEscape(body.join("\n").replace(/\n+$/, "")) + "</code></pre>");
        continue;
      }
      // HTML のコメントは出さない
      if (/^\s*<!--/.test(line)) {
        while (i < lines.length && lines[i].indexOf("-->") < 0) i++;
        i++; continue;
      }
      // 段落
      const para = [];
      while (i < lines.length && !isBlank(lines[i]) && !/^(#{1,6}\s|\s*>|\s*(```|~~~)|\s*([-*_])(\s*\3){2,}\s*$)/.test(lines[i]) &&
             !(para.length > 0 && (mdListRe.test(lines[i]) || mdNoteRe.test(lines[i])))) {
        para.push(lines[i++]);
      }
      if (para.length === 0) para.push(lines[i++]);
      const text = mdInline(para.join("\n"));
      out.push(tight ? text : "<p>" + text + "</p>");
    }
    return out.join("\n");
  }

  // 参照の形のリンクの目印を、定義があればリンク（画像）に、無ければ元の文字にする
  function mdReferences(html, refs) {
    return html.replace(/\u0002(!?)\u0003([^\u0002\u0003]*)\u0003([^\u0002\u0003]*)\u0002/g, function (_, bang, text, second) {
      const id = second.slice(1);
      const ref = refs.get(mdRefKey(id || text));
      if (!ref) return bang + "[" + text + "]" + (second === "-" ? "" : "[" + id + "]");
      const title = ref.title ? ' title="' + mdEscape(ref.title) + '"' : "";
      if (bang) return '<img src="' + mdEscape(ref.url) + '" alt="' + text + '"' + title + ">";
      return '<a href="' + mdEscape(ref.url) + '"' + title + ">" + text + "</a>";
    });
  }

  // 脚注の参照の目印を番号つきのリンクにし（定義の無いものは元の文字）、定義を末尾にまとめる
  function mdFootnotes(body, notes) {
    const order = [], seen = new Map();
    const refs = function (html) {
      return html.replace(/\u0001([^\u0001]+)\u0001/g, function (_, id) {
        if (!notes.has(id)) return "[^" + id + "]";
        if (!seen.has(id)) { order.push(id); seen.set(id, 0); }
        const n = seen.get(id) + 1;
        seen.set(id, n);
        return '<sup class="fn"><a id="fnref-' + id + (n > 1 ? "-" + n : "") + '" href="#fn-' + id + '">' + (order.indexOf(id) + 1) + "</a></sup>";
      });
    };
    let html = refs(body);
    if (notes.size === 0) return html;
    const texts = new Map();
    // 定義の中の参照で順が増えることがあるので、前から順に組む。参照の無い定義も隠さずに後ろへ並べる
    for (let k = 0; k < order.length; k++) texts.set(order[k], refs(notes.get(order[k])));
    notes.forEach(function (t, id) { if (!texts.has(id)) { order.push(id); texts.set(id, refs(t)); } });
    return html + '\n<section class="footnotes"><ol>' + order.map(function (id) {
      const back = seen.has(id) ? ' <a class="back" href="#fnref-' + id + '">↩</a>' : "";
      const t = texts.get(id);
      return '<li id="fn-' + id + '">' + (t.endsWith("</p>") ? t.slice(0, -4) + back + "</p>" : t + back) + "</li>";
    }).join("") + "</ol></section>";
  }

  function mdToHtml(text) {
    let lines = text.replace(/\r\n?/g, "\n").split("\n");
    // 先頭の YAML（--- … ---）は表にして出す
    let front = "";
    if (lines[0] === "---") {
      const end = lines.indexOf("---", 1);
      if (end > 0) {
        front = '<table class="front">' + lines.slice(1, end).map(function (l) {
          const k = l.indexOf(":");
          return k > 0 ? "<tr><th>" + mdEscape(l.slice(0, k)) + "</th><td>" + mdEscape(l.slice(k + 1).trim()) + "</td></tr>" : "";
        }).join("") + "</table>";
        lines = lines.slice(end + 1);
      }
    }
    const notes = new Map();   // 脚注の定義。refs は参照の形のリンクの定義
    notes.refs = new Map();
    const html = mdFootnotes(mdBlocks(lines, notes), notes);
    return front + mdReferences(html, notes.refs);
  }

  // フォントは OS ごと（mac の中身は変えない）
  const mdFonts = nem.platform === "win"
    ? {text: '"Segoe UI", "Yu Gothic UI", Meiryo', mono: "Consolas, \"Cascadia Mono\""}
    : {text: '-apple-system, "Hiragino Sans"', mono: "ui-monospace, Menlo"};
  const mdStyle = `
:root { color-scheme: light dark; }
body { font: 15px/1.7 ${mdFonts.text}, sans-serif; max-width: 860px; margin: 0 auto; padding: 28px 36px 80px;
       color: #1f2328; background: #ffffff; }
h1, h2, h3, h4, h5, h6 { line-height: 1.3; margin: 1.6em 0 0.6em; font-weight: 650; }
h1 { font-size: 2em; border-bottom: 1px solid #d0d7de; padding-bottom: .3em; }
h2 { font-size: 1.5em; border-bottom: 1px solid #d0d7de; padding-bottom: .3em; }
h3 { font-size: 1.25em; } h4 { font-size: 1.05em; }
a { color: #0969da; text-decoration: none; } a:hover { text-decoration: underline; }
code { font: 0.88em ${mdFonts.mono}, monospace; background: rgba(175,184,193,.22); padding: .15em .4em; border-radius: 6px; }
pre { background: #f6f8fa; padding: 14px 16px; border-radius: 8px; overflow: auto; line-height: 1.45; }
pre code { background: none; padding: 0; font-size: 0.85em; }
blockquote { margin: 0 0 1em; padding: .2em 1em; color: #59636e; border-left: .25em solid #d0d7de; }
table { border-collapse: collapse; margin: 1em 0; display: block; overflow: auto; }
th, td { border: 1px solid #d0d7de; padding: 6px 13px; } tr:nth-child(2n) td { background: #f6f8fa; }
table.front { font-size: .85em; color: #59636e; } table.front th { text-align: left; }
img { max-width: 100%; } hr { border: 0; border-top: 2px solid #d0d7de; margin: 2em 0; }
li.task { list-style: none; margin-left: -1.3em; } li.task input { margin-right: .4em; }
.alert { margin: 0 0 1em; padding: .2em 1em; border-left: .25em solid var(--alert); }
.alert > :first-child, blockquote > :first-child { margin-top: .2em; } .alert > :last-child, blockquote > :last-child { margin-bottom: .2em; }
.alert > p { margin-top: .4em; margin-bottom: .4em; }
.alert-title { font-weight: 650; color: var(--alert); }
.alert-note { --alert: #0969da; } .alert-tip { --alert: #1a7f37; } .alert-important { --alert: #8250df; }
.alert-warning { --alert: #9a6700; } .alert-caution { --alert: #cf222e; }
.footnotes { margin-top: 2.5em; border-top: 1px solid #d0d7de; font-size: .87em; color: #59636e; }
del { color: #8b949e; }
.f-keyword { color: #cf222e; } .f-string { color: #0a3069; } .f-comment { color: #6e7781; font-style: italic; }
.f-type { color: #953800; } .f-constant, .f-number { color: #0550ae; } .f-function-name { color: #8250df; }
.f-preprocessor { color: #cf222e; } .f-builtin { color: #953800; } .f-variable { color: #0550ae; }
@media (prefers-color-scheme: dark) {
  body { color: #e6edf3; background: #0d1117; }
  h1, h2 { border-color: #30363d; } a { color: #4493f8; }
  pre, tr:nth-child(2n) td { background: #161b22; } code { background: rgba(110,118,129,.4); }
  blockquote { color: #9198a1; border-color: #3d444d; } th, td { border-color: #3d444d; } hr { border-color: #3d444d; }
  .f-keyword { color: #ff7b72; } .f-string { color: #a5d6ff; } .f-comment { color: #8b949e; }
  .f-type, .f-builtin { color: #ffa657; } .f-constant, .f-number, .f-variable { color: #79c0ff; } .f-function-name { color: #d2a8ff; }
  .f-preprocessor { color: #ff7b72; }
  .alert-note { --alert: #4493f8; } .alert-tip { --alert: #3fb950; } .alert-important { --alert: #ab7df8; }
  .alert-warning { --alert: #d29922; } .alert-caution { --alert: #f85149; }
  .footnotes { color: #9198a1; border-color: #3d444d; }
}`;

  function mdPage(text) {
    return '<!doctype html><html><head><meta charset="utf-8"><style>' + mdStyle + "</style></head><body>" + mdToHtml(text) + "</body></html>";
  }

  // ---------------------------------------------------------------- 編集のコマンド

  function mdLine() { const l = nem.currentLine(); return {n: l, text: nem.lineText(l), start: nem.lineStart(l)}; }

  // RET: リストや引用の中なら、次の行に印を続ける。中身の無い項目で押したらリストを終える
  nem.defineCommand("markdown-enter", function () {
    const L = mdLine();
    const col = nem.point() - L.start;          // 書記素の数。比べる相手も nem.charCount で数える
    const m = /^(\s*)([-*+]|(\d+)([.)]))(\s+)(\[[ xX]\]\s+)?(.*)$/.exec(L.text);
    const q = /^(\s*>+\s?)(.*)$/.exec(L.text);
    if (m && col >= nem.charCount(L.text) - nem.charCount(m[7])) {
      if (m[7].trim() === "") {   // 空の項目 → 印を消してリストを終える
        nem.call("delete-region", {start: L.start, end: L.start + nem.charCount(L.text)});
        nem.call("newline", {});
        return;
      }
      const marker = m[3] ? (parseInt(m[3], 10) + 1) + m[4] : m[2];
      nem.call("newline", {});
      nem.insert(m[1] + marker + m[5] + (m[6] ? "[ ] " : ""));
      return;
    }
    if (q && col >= nem.charCount(q[1])) {
      if (q[2].trim() === "") { nem.call("delete-region", {start: L.start, end: L.start + nem.charCount(L.text)}); nem.call("newline", {}); return; }
      nem.call("newline", {});
      nem.insert(q[1]);
      return;
    }
    nem.call("newline", {});
  });

  // C-c C-x: チェックボックスを切り替える（無ければ付ける）
  nem.defineCommand("markdown-toggle-checkbox", function () {
    const L = mdLine();
    const m = /^(\s*[-*+]\s+)\[([ xX])\]/.exec(L.text);
    const p = nem.point();
    if (m) {
      const at = L.start + nem.charCount(m[1]) + 1;
      nem.call("delete-region", {start: at, end: at + 1});
      nem.gotoChar(at); nem.insert(m[2] === " " ? "x" : " ");
      nem.gotoChar(p);
      return;
    }
    const lm = /^(\s*[-*+]\s+)/.exec(L.text);
    nem.gotoChar(L.start + (lm ? nem.charCount(lm[1]) : 0));
    nem.insert(lm ? "[ ] " : "- [ ] ");
    nem.gotoChar(p + (lm ? 4 : 6));
  });

  // 領域を印で囲む（領域が無ければ印の対を入れて間に入る）
  function mdWrap(open, close) {
    const r = nem.call("region", {});
    if (r && r.active && r.end > r.start) {
      nem.call("delete-region", {start: r.start, end: r.end});
      nem.gotoChar(r.start);
      nem.insert(open + r.text + close);
      return;
    }
    nem.insert(open + close);
    nem.gotoChar(nem.point() - nem.charCount(close));
  }
  nem.defineCommand("markdown-insert-bold", function () { mdWrap("**", "**"); });
  nem.defineCommand("markdown-insert-italic", function () { mdWrap("*", "*"); });
  nem.defineCommand("markdown-insert-code", function () { mdWrap("`", "`"); });
  nem.defineCommand("markdown-insert-strike", function () { mdWrap("~~", "~~"); });
  nem.defineCommand("markdown-insert-link", function () {
    const r = nem.call("region", {});
    if (r && r.active && r.end > r.start) {
      nem.call("delete-region", {start: r.start, end: r.end});
      nem.gotoChar(r.start);
      nem.insert("[" + r.text + "]()");
      nem.gotoChar(nem.point() - 1);
      return;
    }
    nem.insert("[]()");
    nem.gotoChar(nem.point() - 3);
  });

  // 次・前の見出しへ
  function mdHeading(dir) {
    let l = nem.currentLine() + dir;
    while (l >= 0 && l < nem.lineCount()) {
      if (/^#{1,6}\s/.test(nem.lineText(l))) { nem.gotoChar(nem.lineStart(l)); return; }
      l += dir;
    }
    nem.message(dir > 0 ? "最後の見出しです" : "最初の見出しです");
  }
  nem.defineCommand("markdown-next-heading", function () { mdHeading(1); });
  nem.defineCommand("markdown-previous-heading", function () { mdHeading(-1); });

  // ---------------------------------------------------------------- モード

  nem.defineMajorMode({
    name: "markdown-mode", lighter: "Markdown", parent: "text-mode",
    doc: "Markdown の編集。見出し・強調・コード（言語ごとに色付け）・リンク・リスト・表を見た目で出す。C-c C-c p でプレビュー",
    extensions: ["md", "markdown", "mdown", "mkd", "mdx"],
    keys: {
      "RET": "markdown-enter", "C-c C-c p": "preview-buffer", "C-c C-x": "markdown-toggle-checkbox",
      "C-c C-s b": "markdown-insert-bold", "C-c C-s i": "markdown-insert-italic",
      "C-c C-s c": "markdown-insert-code", "C-c C-s s": "markdown-insert-strike", "C-c C-l": "markdown-insert-link",
      "C-c C-n": "markdown-next-heading", "C-c C-p": "markdown-previous-heading",
    },
    syntax: mdSyntax,
    preview: function (text) { return mdPage(text); },
  });

  // init.js などから使えるようにグローバルに出す（代入なので読み直しても誤りにならない）
  globalThis.mdToHtml = mdToHtml;
})();
