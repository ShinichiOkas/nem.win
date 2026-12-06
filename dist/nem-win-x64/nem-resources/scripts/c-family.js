// C 系の言語のモード（nem に同梱。AD-5: モードの中身は JS、仕組みと色付けの処理本体は Swift）
// c-mode を親にして、c++・java・js・swift はキーと字下げを受け継ぐ。
// 全体を即時関数で包む（load-file で何度読み直しても、トップレベルの const の重複で SyntaxError にならない）。

(function () {
  nem.defineOption({name: "c-basic-offset", type: "integer", default: 4, scope: "buffer", group: "c",
                   doc: "C 系のモードの字下げの幅（桁数）"});

  // ---- 字下げ ----
  // 桁は前の行をまねず、文の形から決める: 開いたままの括弧がどの行で開いたか、続きの行（行末か行頭の演算子）、
  // 波括弧の無い if などの本体、switch の case。バッファの先頭から目的の行の手前まで 1 回読み、
  // コメントと文字列の中の括弧は数えない。「;」が無いことは続きの合図にしない（Swift と「;」を書かない JavaScript のため）。

  // 言語ごとの違い
  const cLang = {preprocessor: true, gotoLabel: true};
  const cppLang = {preprocessor: true, gotoLabel: true, access: true, rawString: true};
  const javaLang = {tripleQuote: true};
  const jsLang = {template: true, regex: true};
  const swiftLang = {tripleQuote: true, swiftString: true};

  const cToken = /[A-Za-z_$\u0080-￿][\w$\u0080-￿]*|\d(?:[\w.]|'(?=\w))*|\.\.\.|::|->|=>|\?\?|\?\.|&&|\|\||\+\+|--|<<=|>>=|<<|[=!<>+\-*\/%&|^]=|\S/y;
  const cRegex = /\/(?:\\.|\[(?:\\.|[^\]\\])*\]|[^\/\\\[])+\/[a-z]*/y;
  // この後ろの "/" は割り算でなく正規表現の始まり（"" は先頭）
  const cBeforeRegex = new Set(["", "(", ",", "=", ":", "[", "!", "&&", "||", "?", "{", "}", ";", "=>", "==", "!=", "+", "-", "*", "%", "&", "|", "return", "typeof", "case"]);
  // 行末にあれば次の行が続き（">" は型の書き方の終わりなので入れない）
  const cTrailing = new Set(["=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "+", "-", "*", "/", "%",
                             "==", "!=", "<=", ">=", "&&", "||", "??", "&", "|", "^", "<<", ".", "?.", "->", "=>", "?", ":"]);
  // 行頭にあれば前の行の続き（"*" と "&" はポインタの文があるので入れない）
  const cLeading = new Set([".", "?.", "??", "&&", "||", "?", ":", "+", "-", "/", "|", "->", "=", "==", "!=", "<<", "=>"]);
  const cLineEnds = new Set([";", "{", "(", "[", ","]);
  const cTypeWords = new Set(["class", "interface", "extends", "implements", "protocol", "extension"]);
  const cNotSibling = new Set(["{", "}", ")", "]", "else"]);   // この字句で始まる行は、兄弟の文の基準にしない

  function cCharWidth(c) {
    return c >= 0x1100 && (c <= 0x115f || (c >= 0x2e80 && c <= 0xa4cf) || (c >= 0xac00 && c <= 0xd7a3) ||
      (c >= 0xf900 && c <= 0xfaff) || (c >= 0xfe30 && c <= 0xfe6f) || (c >= 0xff00 && c <= 0xff60) ||
      (c >= 0xffe0 && c <= 0xffe6) || (c >= 0x1f300 && c <= 0x1faff) || (c >= 0x20000 && c <= 0x3fffd)) ? 2 : 1;
  }

  // s の先頭 end 文字が占める桁（タブは tw の倍数まで、全角は 2 桁）
  function cColumn(s, end, tw) {
    let col = 0;
    for (const ch of s.slice(0, end)) col = ch === "\t" ? (Math.floor(col / tw) + 1) * tw : col + cCharWidth(ch.codePointAt(0));
    return col;
  }

  // 行の頭の空白の桁
  function cIndentOf(s, tw) { return cColumn(s, s.length - s.replace(/^[ \t]+/, "").length, tw); }

  // 1 行の中で閉じる文字列の終わりの次の位置。閉じていなければ -1（行末が \ なら次の行へ続くので行末）。Swift の \( ) の中の括弧と文字列は数えない
  function cSkipString(s, from, quote, lang) {
    let p = from;
    while (p < s.length) {
      if (s[p] === "\\") {
        if (lang.swiftString && s[p + 1] === "(") {
          let depth = 1;
          p += 2;
          while (p < s.length && depth > 0) {
            if (s[p] === "\"") { const e = cSkipString(s, p + 1, "\"", lang); p = e < 0 ? s.length : e; continue; }
            if (s[p] === "(") depth++; else if (s[p] === ")") depth--;
            p++;
          }
        } else p += 2;
        continue;
      }
      if (s[p] === quote) return p + 1;
      p++;
    }
    return s.endsWith("\\") ? s.length : -1;
  }

  // 1 行を字句に分ける。st は行をまたぐ状態: comment（/* の中）・quote（閉じていない文字列の終わりの印）・
  // templates（テンプレート文字列の ${ } の中）・last（直前の字句）
  function cTokens(s, line, st, lang) {
    const out = [];
    let p = 0;
    const emit = (t, at) => { out.push({t, at}); st.last = t; };
    while (p < s.length) {
      if (st.comment) {
        const e = s.indexOf("*/", p);
        if (e < 0) break;
        st.comment = null; p = e + 2; continue;
      }
      if (st.quote === "`") {
        if (s[p] === "\\") p += 2;
        else if (s[p] === "`") { st.quote = null; p++; }
        else if (s[p] === "$" && s[p + 1] === "{") { st.quote = null; st.templates.push(0); st.last = "{"; p += 2; }
        else p++;
        continue;
      }
      if (st.quote) {
        const e = s.indexOf(st.quote, p);
        if (e < 0) break;
        p = e + st.quote.length; st.quote = null; continue;
      }
      const c = s[p];
      if (c === " " || c === "\t" || c === "\r" || c === "\f" || c === "\v") { p++; continue; }
      if (c === "/" && s[p + 1] === "/") break;
      if (c === "/" && s[p + 1] === "*") { st.comment = {line, at: p}; p += 2; continue; }
      if (lang.template && c === "`") { emit("\"", p); st.quote = "`"; p++; continue; }
      if (lang.template && st.templates.length > 0 && (c === "{" || c === "}")) {
        const top = st.templates.length - 1;
        if (c === "}" && st.templates[top] === 0) { st.templates.pop(); st.quote = "`"; p++; continue; }
        st.templates[top] += c === "{" ? 1 : -1;
      }
      if (lang.swiftString && c === "#") {
        const m = /(#+)("""|")/y; m.lastIndex = p;
        const r = m.exec(s);
        if (r) {
          emit("\"", p);
          const close = r[2] + r[1], e = s.indexOf(close, p + r[0].length);
          if (e >= 0) p = e + close.length;
          else { if (r[2] === "\"\"\"") st.quote = close; p = s.length; }
          continue;
        }
      }
      if (lang.tripleQuote && s.startsWith("\"\"\"", p)) { emit("\"", p); st.quote = "\"\"\""; p += 3; continue; }
      if (lang.rawString && c === "R" && s[p + 1] === "\"") {
        const m = /R"([^\s()\\]*)\(/y; m.lastIndex = p;
        const r = m.exec(s);
        if (r) { emit("\"", p); st.quote = ")" + r[1] + "\""; p += r[0].length; continue; }
      }
      if (c === "\"" || c === "'") {
        const e = cSkipString(s, p + 1, c, lang);
        if (e < 0) { emit("'", p); p++; } else { emit("\"", p); p = e; }   // JSX の文の ' などは 1 字の記号
        continue;
      }
      if (lang.regex && c === "/" && cBeforeRegex.has(st.last)) {
        cRegex.lastIndex = p;
        const r = cRegex.exec(s);
        if (r) { emit("\"", p); p += r[0].length; continue; }
      }
      cToken.lastIndex = p;
      const m = cToken.exec(s);
      if (!m) { p++; continue; }
      emit(m[0], p);
      p += m[0].length;
    }
    return out;
  }

  // 行の中で始まって終わる字句の分け方は行の内容だけで決まるので、覚えておく（打つたびに全部は分けない）。
  // 行をまたぐ状態（コメント・文字列）が前後にある行と、正規表現のありうる行は覚えない
  const cCache = new WeakMap();   // 言語 → (行の内容 → 字句)

  function cLineTokens(s, line, st, lang) {
    const plain = !st.comment && !st.quote && st.templates.length === 0 && !(lang.regex && s.indexOf("/") >= 0);
    let byLang = null;
    if (plain) {
      byLang = cCache.get(lang);
      if (!byLang) cCache.set(lang, byLang = new Map());
      const hit = byLang.get(s);
      if (hit) { if (hit.length > 0) st.last = hit[hit.length - 1].t; return hit; }
    }
    const out = cTokens(s, line, st, lang);
    if (plain && !st.comment && !st.quote && st.templates.length === 0) {
      if (byLang.size > 50000) byLang.clear();
      byLang.set(s, out);
    }
    return out;
  }

  // 直前のコードの行 prev が、次の行へ続かない終わり方か
  function cEnded(prev) { return cLineEnds.has(prev.last) || prev.last === "}" || (prev.label && prev.last === ":"); }

  // 行が前の行の続きか: "dot"（メソッドの連なり）・"leading"（行頭の演算子）・"trailing"（前の行末の演算子）・null
  // "?" ":" "&&" などは文の始まりにならないので、前の行が "}" で終わっていても続き。block はいまのブロック
  // （前の行で開いたブロックの最初の行は、行頭が "." や演算子でも本体の始まり）
  function cContinuation(first, trimmed, prev, block) {
    if (!prev) return null;
    const labelColon = prev.label && prev.last === ":";
    const startsBlock = block.ch === "{" && block.line === prev.line;
    const follows = !labelColon && !startsBlock && !cLineEnds.has(prev.last);
    if ((first === "." || first === "?.") && follows) return "dot";
    if (cLeading.has(first) && follows && !((first === "+" || first === "-" || first === "/") && !/^[+\-\/]\s/.test(trimmed))) return "leading";
    if (cTrailing.has(prev.last) && !labelColon && !(prev.last === "?" && !prev.spaced)) return "trailing";
    return null;
  }

  const cAccessLabel = /^(public|private|protected|signals)\b[\w\s]*:(?!:)/;

  // 打つたびに先頭から読み直さないように、cStep 行ごとに読んだ状態を覚え、変わった行の手前から読み直す
  const cStep = 200;
  const cScans = new WeakMap();   // 言語 → {lines, text, heads, kinds, above, points}
  const cCopyFrame = f => Object.assign({}, f, {ifs: f.ifs && f.ifs.slice()});

  // 行 line の字下げの桁。lang を省けば C
  function cIndent(line, lang = cLang) {
    const off = nem.getOption("c-basic-offset");
    const tw = nem.getOption("tab-width");
    // col は開き括弧の、align はその後ろの最初の字句の、行の中の位置（桁は使うときに数える）
    const frame = (ch, at) => ({ch, line: at, col: 0, align: -1, head: at, flat: false, list: -1, listLine: -1, isSwitch: false, isDo: false,
                                control: -1, header: -1, sawSwitch: false, sawType: false, sib: -1, label: -1, ifs: null});
    const stack = [frame("", -1)];
    const top = () => stack[stack.length - 1];
    const isBlock = f => f.ch === "{" || f.ch === "";
    const find = ch => { for (let k = stack.length - 1; k > 0; k--) if (stack[k].ch === ch) return k; return -1; };
    const st = {comment: null, quote: null, templates: [], last: ""};
    let scan = cScans.get(lang);
    if (!scan) cScans.set(lang, scan = {lines: [], text: [], heads: [], kinds: [], above: [], points: []});
    const {text, heads, kinds, above, points} = scan;   // above: 1 つ前のコードの行
    const ind = l => cIndentOf(text[l], tw);
    const column = (l, at) => cColumn(text[l], at, tw);
    // 行 l で終わる式が始まった行（続きの行なら前へたどる）
    const exprStart = l => { while (kinds[l] && above[l] !== undefined) l = heads[above[l]]; return l; };
    // "{" だけの行がそろう行
    const braceLine = f => {
      if (prev && prev.control >= 0) return prev.control;
      if (!prev || cEnded(prev) && f.list < 0) return -1;
      return (f.sawType || f.list >= 0) && f.header >= 0 ? f.header : exprStart(heads[prev.line]);
    };
    let prev = null, directive = false, closedDo = false, before = "", before2 = "";

    // ---- 目的の行の手前まで読む ----
    const all = nem.bufferString().split("\n");   // 1 行ずつ尋ねるより速い
    let same = 0;                                 // 前に読んだときから変わっていない先頭の行数
    const known = Math.min(scan.lines.length, all.length);
    while (same < known && scan.lines[same] === all[same]) same++;
    scan.lines = all;
    while (points.length > 0 && points[points.length - 1].at > same) points.pop();
    let from = 0;
    for (let k = points.length - 1; k >= 0; k--) {
      const p = points[k];
      if (p.at > line) continue;
      from = p.at;
      stack.length = 0;
      for (const f of p.stack) stack.push(cCopyFrame(f));
      st.comment = p.comment; st.quote = p.quote; st.templates = p.templates.slice(); st.last = p.last;
      prev = p.prev; directive = p.directive; closedDo = p.closedDo; before = p.before; before2 = p.before2;
      break;
    }
    for (let i = from; i < line; i++) {
      if (i % cStep === 0 && i > (points.length > 0 ? points[points.length - 1].at : 0)) {
        points.push({at: i, stack: stack.map(cCopyFrame), comment: st.comment, quote: st.quote, templates: st.templates.slice(),
                     last: st.last, prev, directive, closedDo, before, before2});
      }
      const s = all[i] || "";
      text[i] = s;
      heads[i] = i;
      kinds[i] = undefined;
      above[i] = undefined;
      // プリプロセッサの行（と \ で続く行）は、コメントの始まりだけ見て、文の形には数えない
      if (directive || (lang.preprocessor && !st.comment && !st.quote && s.indexOf("#") >= 0 && /^\s*#/.test(s))) {
        const last = st.last;
        cTokens(s, i, st, lang);
        st.last = last;
        directive = s.endsWith("\\");
        continue;
      }
      const midway = st.quote !== null || st.comment !== null;   // 文字列やコメントの途中から始まる行
      const tokens = cLineTokens(s, i, st, lang);
      if (tokens.length === 0) continue;
      const first = tokens[0].t, trimmed = s.slice(tokens[0].at), start = top();
      let caseLabel = false, otherLabel = false;
      const continued = isBlock(start) ? cContinuation(first, trimmed, prev, start) : null;
      kinds[i] = continued;
      if (prev) above[i] = prev.line;
      if (isBlock(start)) {
        caseLabel = start.isSwitch && (first === "case" || first === "default");
        const access = !!lang.access && cAccessLabel.test(trimmed);
        otherLabel = access || (!!lang.gotoLabel && tokens.length === 2 && tokens[1].t === ":" && /^[A-Za-z_]/.test(first));
        const body = prev !== null && prev.control >= 0;
        if (caseLabel || access) { start.label = i; start.sib = -1; }
        else if (!midway && !otherLabel && !continued && !body && !cNotSibling.has(first)) start.sib = i;
      } else if (!midway && first !== ")" && first !== "]" && first !== "}" && !(prev && cTrailing.has(prev.last))) start.sib = i;
      // C++ の ":" で始まる並び（初期化の並び・基底クラス）は、2 つ目からを 1 つ目の桁にそろえる
      if (lang.access && continued === "leading" && first === ":" && prev.first !== "?" && tokens.length > 1) { start.list = tokens[1].at; start.listLine = i; }
      let controlEnd = -1, controlLine = -1;
      for (let k = 0; k < tokens.length; k++) {
        const t = tokens[k].t, f = top();
        if (t === "(" || t === "[") {
          const n = frame(t, i);
          n.col = tokens[k].at;
          if (k + 1 < tokens.length) n.align = tokens[k + 1].at;
          if (t === "(" && (before === "if" || before === "for" || before === "while" || before === "switch") && before2 !== "."
              && !(before === "while" && closedDo)) n.control = i;
          stack.push(n);
        } else if (t === "{") {
          let head;
          if (k === 0) { const b = braceLine(f); head = b >= 0 ? b : i; }
          else if ((f.sawType || f.list >= 0) && f.header >= 0) head = f.header;
          else if (prev && /^(:|throws|extends|implements|where|->|&&|\|\|)$/.test(first)) head = exprStart(heads[prev.line]);
          else head = heads[i];
          const n = frame("{", i);
          n.head = head; n.isSwitch = f.sawSwitch; n.isDo = before === "do";
          if (k + 1 < tokens.length && tokens[tokens.length - 1].t === ",") n.align = tokens[k + 1].at;
          n.flat = /^\s*extern\s+"/.test(text[head]);          // extern "C" { の中は字下げしない
          f.sawSwitch = false; f.sawType = false; f.header = -1; f.list = -1;
          stack.push(n);
        } else if (t === ")" || t === "]" || t === "}") {
          const at = find(t === ")" ? "(" : t === "]" ? "[" : "{");
          if (at > 0) {
            const n = stack[at];
            stack.length = at;
            if (n.line < i) heads[i] = Math.min(heads[i], heads[n.line]);
            if (t === "}") { top().header = -1; top().list = -1; closedDo = n.isDo; }
            else if (n.control >= 0) { controlEnd = k; controlLine = n.control; }
          }
        } else {
          if (isBlock(f) && before !== ".") {
            if (t === "if") (f.ifs || (f.ifs = [])).push(i);
            else if (t === "else") { if (f.ifs) f.ifs.pop(); }
            else if (t === "switch") f.sawSwitch = true;
            else if (cTypeWords.has(t) && !(k + 1 < tokens.length && tokens[k + 1].t === ":")) f.sawType = true;   // {class: 1} の鍵は数えない
          }
          if (t === "else" || t === "do") { controlEnd = k; controlLine = i; }
          if (t === ";") { if (isBlock(f)) { f.header = -1; f.list = -1; f.sawSwitch = false; f.sawType = false; } }
          else if (isBlock(f) && f.header < 0) f.header = i;
        }
        if (t !== "}" && t !== "while" && t !== "(") closedDo = false;
        before2 = before;
        before = t;
      }
      const end = tokens[tokens.length - 1];
      if (isBlock(start) && (caseLabel || otherLabel) && end.t === ":") { start.header = -1; start.sawType = false; }
      prev = {line: i, first, last: end.t, spaced: end.at > 0 && /\s/.test(s[end.at - 1]), label: caseLabel || otherLabel,
              control: controlEnd === tokens.length - 1 ? controlLine : -1};
    }

    // ---- 目的の行 ----
    const s = all[line] || "";
    text[line] = s;
    const trimmed = s.replace(/^\s+/, "");
    if (st.comment) {
      const open = text[st.comment.line], col = cColumn(open, st.comment.at, tw);
      if (trimmed.startsWith("*")) return col + 1;
      if (trimmed !== "") return cIndentOf(s, tw);          // コメントの中の自由な行は動かさない
      if (line - 1 > st.comment.line) return text[line - 1].trim().startsWith("*") ? col + 1 : ind(line - 1);
      return /^\/\*(\*.*|\s*)$/.test(open.slice(st.comment.at)) ? col + 1 : col + 3;
    }
    if (st.quote) {                                          // 行をまたぐ文字列の中は中身を変えない
      if (/^ *\t/.test(s) && !nem.getOption("indent-tabs-mode")) return null;
      return cIndentOf(s, tw);
    }
    if (directive) return cIndentOf(s, tw);
    if (lang.preprocessor && trimmed.startsWith("#")) return 0;

    const tokens = cTokens(s, line, st, lang);
    const first = tokens.length > 0 ? tokens[0].t : "";
    if (first === "}") { const k = find("{"); return k > 0 ? ind(stack[k].head) : 0; }
    if (first === ")" || first === "]") {
      const k = find(first === ")" ? "(" : "[");
      if (k > 0) return stack[k].align >= 0 ? column(stack[k].line, stack[k].col) : ind(stack[k].line);
    }
    const f = top();
    // 括弧の中: 開きの後ろの字にそろえる。行末で開いていれば、直前の要素の行にそろえ、最初の行は開いた行 + off
    if (!isBlock(f)) return f.align >= 0 ? column(f.line, f.align) : f.sib >= 0 ? ind(f.sib) : ind(f.line) + off;

    // ブロックの中の、ふつうの文の桁
    const inBlock = () => f.ch === "" ? 0 : f.sib >= 0 ? ind(f.sib) : f.label >= 0 ? ind(f.label) + off
                          : f.align >= 0 ? column(f.line, f.align) : ind(f.head) + (f.flat ? 0 : off);
    if (f.isSwitch && (first === "case" || first === "default")) return ind(f.head);
    if (lang.access && cAccessLabel.test(trimmed)) return f.ch === "{" ? ind(f.head) : 0;
    if (first === "{") { const b = braceLine(f); return b >= 0 ? ind(b) : inBlock(); }
    if (!prev) return inBlock();
    if (prev.control >= 0) return ind(prev.control) + off;
    if (first === "else" && (prev.last === ";" || prev.last === "}") && f.ifs && f.ifs.length > 0) return ind(f.ifs[f.ifs.length - 1]);
    if (f.list >= 0 && prev.last === "," && first !== ":") return column(f.listLine, f.list);
    if (f.sawType && f.header >= 0 && prev.last === ",") return ind(f.header) + off;   // クラスの見出しの並びの続き
    if (/^(throws|extends|implements|where)$/.test(first) && !cEnded(prev)) return ind(exprStart(heads[prev.line])) + off;
    const continued = cContinuation(first, trimmed, prev, f);
    if (continued === "dot" && /^(\??\.|[})\]])$/.test(prev.first)) return ind(prev.line);   // 連なりの 2 つ目から
    if (continued) {
      // 前の行で閉じた括弧があれば、その括弧が開いた行（式の始まり）を基準にする
      const h = heads[prev.line];
      return kinds[h] === continued ? ind(h) : ind(h) + off;
    }
    return inBlock();
  }

  nem.defineCommand("c-insert-block", function () {
    nem.insert("{");
    nem.call("newline", {});
    nem.call("newline", {});
    nem.insert("}");
    nem.call("indent-for-tab-command", {});
    nem.call("previous-line", {});
    nem.call("indent-for-tab-command", {});
  });

  // 色付けの規則（宣言だけ。行に当てるのは Swift の処理本体）
  const cSyntax = {
    lineComment: "//", blockComment: ["/*", "*/"], strings: "\"'", escape: "\\",
    keywords: {
      keyword: ["if", "else", "for", "while", "do", "switch", "case", "default", "break", "continue", "return", "goto",
                "sizeof", "typedef", "struct", "union", "enum", "static", "extern", "const", "volatile", "inline",
                "register", "auto", "restrict"],
      type: ["void", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "bool", "_Bool",
             "size_t", "ssize_t", "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t", "FILE"],
      constant: ["NULL", "true", "false", "EOF"],
    },
    patterns: [
      {match: "^\\s*#\\s*[a-z]+", face: "preprocessor"},
      {match: "\\b([A-Za-z_][A-Za-z0-9_]*)\\s*\\(", group: 1, face: "function-name"},
    ],
  };

  function withKeywords(base, extra) {
    const k = {};
    for (const f of Object.keys(base.keywords)) k[f] = base.keywords[f].slice();
    for (const f of Object.keys(extra)) k[f] = (k[f] || []).concat(extra[f]);
    return Object.assign({}, base, {keywords: k});
  }

  nem.defineMajorMode({
    name: "c-mode", lighter: "C", parent: "prog-mode", doc: "C 言語の編集。TAB・RET で字下げ、} で字下げし直す。",
    extensions: ["c", "h"],
    options: {"tab-width": 4, "indent-tabs-mode": false},
    keys: {"C-c C-b": "c-insert-block"},
    electric: "}",
    // "{"・":"・"*" は、打った行の形が決まる所（"{" や "*" だけの行・case などのラベル）でだけ字下げし直す
    electricWhen: {"*": "^\\s*\\*$", "{": "^\\s*\\{$", ":": "^\\s*(case\\b.*|default\\s*|(public|private|protected)(\\s+slots)?\\s*|signals\\s*):$"},
    indent: cIndent,
    syntax: cSyntax,
  });

  nem.defineMajorMode({name: "c++-mode", lighter: "C++", parent: "c-mode", doc: "C++ の編集。",
    extensions: ["cc", "cpp", "cxx", "hpp", "hh"],
    indent: line => cIndent(line, cppLang),
    syntax: withKeywords(cSyntax, {
      keyword: ["class", "namespace", "template", "typename", "public", "private", "protected", "virtual", "override",
                "new", "delete", "this", "using", "try", "catch", "throw", "operator", "friend", "constexpr", "noexcept"],
      type: ["auto", "string", "vector", "map"], constant: ["nullptr"]})});

  nem.defineMajorMode({name: "java-mode", lighter: "Java", parent: "c-mode", doc: "Java の編集。",
    extensions: ["java"],
    indent: line => cIndent(line, javaLang),
    syntax: Object.assign(withKeywords({keywords: {}}, {
      keyword: ["if", "else", "for", "while", "do", "switch", "case", "default", "break", "continue", "return",
                "class", "interface", "enum", "extends", "implements", "package", "import", "public", "private",
                "protected", "static", "final", "abstract", "new", "this", "super", "try", "catch", "finally",
                "throw", "throws", "synchronized", "instanceof", "var", "record"],
      type: ["void", "boolean", "byte", "char", "short", "int", "long", "float", "double", "String", "Object"],
      constant: ["null", "true", "false"]}),
      {lineComment: "//", blockComment: ["/*", "*/"], strings: "\"'", escape: "\\", patterns: cSyntax.patterns.slice(1)})});

  nem.defineMajorMode({name: "js-mode", lighter: "JavaScript", parent: "c-mode", doc: "JavaScript・TypeScript の編集。",
    extensions: ["js", "mjs", "cjs", "ts", "tsx", "jsx"], options: {"c-basic-offset": 2},
    indent: line => cIndent(line, jsLang),
    syntax: {lineComment: "//", blockComment: ["/*", "*/"], strings: "\"'`", escape: "\\", wordChars: "$",
      keywords: {
        keyword: ["if", "else", "for", "while", "do", "switch", "case", "default", "break", "continue", "return",
                  "function", "const", "let", "var", "class", "extends", "new", "this", "super", "import", "export",
                  "from", "async", "await", "yield", "try", "catch", "finally", "throw", "typeof", "instanceof",
                  "in", "of", "delete", "interface", "type", "enum", "implements", "static", "get", "set"],
        type: ["string", "number", "boolean", "any", "unknown", "never", "void", "object"],
        constant: ["null", "undefined", "true", "false", "NaN", "Infinity"],
        builtin: ["nem", "console", "Math", "JSON", "Object", "Array", "Promise"]},
      patterns: [{match: "\\b([A-Za-z_$][A-Za-z0-9_$]*)\\s*\\(", group: 1, face: "function-name"}]}});

  nem.defineMajorMode({name: "swift-mode", lighter: "Swift", parent: "c-mode", doc: "Swift の編集。",
    extensions: ["swift"],
    indent: line => cIndent(line, swiftLang),
    syntax: {lineComment: "//", blockComment: ["/*", "*/"], strings: "\"", escape: "\\",
      keywords: {
        keyword: ["if", "else", "for", "while", "repeat", "switch", "case", "default", "break", "continue", "return",
                  "func", "let", "var", "class", "struct", "enum", "protocol", "extension", "import", "init", "deinit",
                  "guard", "defer", "in", "where", "throws", "throw", "try", "catch", "do", "public", "private",
                  "internal", "fileprivate", "open", "static", "final", "override", "mutating", "inout", "some", "any",
                  "async", "await", "self", "Self", "super", "typealias", "associatedtype", "weak", "unowned", "lazy"],
        type: ["Int", "Double", "Float", "Bool", "String", "Character", "Array", "Dictionary", "Set", "Void", "UInt8",
               "UInt32", "Any", "Optional"],
        constant: ["nil", "true", "false"]},
      patterns: [{match: "^\\s*#[a-z]+", face: "preprocessor"},
                 {match: "@[A-Za-z_]+", face: "preprocessor"},
                 {match: "\\b([A-Za-z_][A-Za-z0-9_]*)\\s*\\(", group: 1, face: "function-name"}]}});

  // init.js などから使えるようにグローバルに出す（代入なので読み直しても誤りにならない）
  globalThis.cSyntax = cSyntax;
  globalThis.cIndent = cIndent;
  globalThis.withKeywords = withKeywords;
})();
