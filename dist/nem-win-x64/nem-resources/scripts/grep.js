// M-x grep が走らせるコマンドを環境に合わせて選ぶ（コアは ripgrep を知らない。AD-5: 環境次第の方針は JS）。
// ripgrep（rg）が入っていれば、grep-command の既定値をそれにする（探す場所は nem.platform で分ける）。
(function () {
  // 変えるのは「既定値」（宣言を置き換える）。利用者の値（custom.json・set-option・init.js）はそのまま勝つ。
  // 全体の値にしないので、save-options・customize で custom.json に OS ごとのパスが書かれない（~/.nem を OS の間で共有できる）
  const opt = nem.call("list-options").filter(function (o) { return o.name === "grep-command"; })[0];
  if (!opt) return;
  const candidates = nem.platform === "win"
    ? ["C:/ProgramData/chocolatey/bin/rg.exe"]
    : ["/opt/homebrew/bin/rg", "/usr/local/bin/rg", "~/.cargo/bin/rg"];
  for (const rg of candidates) {
    if (nem.fileExists(rg)) {
      nem.defineOption({name: opt.name, type: opt.type, scope: opt.scope, group: opt.group, doc: opt.doc,
                        default: rg + " -n --no-heading --color=never -e"});
      return;
    }
  }
})();

// M-x grep の出力の読み方と *grep* の色付け（AD-5: 出力の読み方は JS）。
// compile 用（compilation-error-regexp）とは別の設定。grep の出力とコンパイラの出力は形が別々に決まるので、受ける側も分ける。
// grep-command を出力の形の違う道具に替えたら、この設定も合わせて変える
(function () {
  // 既定の読み方は分ける前と同じ（中身は compile の既定と同じ文字列。別の設定なので、片方を変えても他方は変わらない）
  const resultLine = "^(?:\\s*-->\\s*)?((?:[A-Za-z]:)?[^\\s:][^:\\n]*?)[:(](\\d+)(?:[:,](\\d+))?\\)?(?::|\\s|$)";
  nem.defineOption({
    name: "grep-result-regexp", type: "string", group: "grep", default: resultLine,
    doc: "*grep* で結果の行を見分ける正規表現（ICU）。組 1 ファイル・2 行・3 桁（任意）",
  });
  nem.setModeSyntax("grep-mode", {
    numbers: false,
    patterns: [
      {match: "^((?:[A-Za-z]:)?[^\\s:][^:\\n]*?):(\\d+):", faces: {1: "error-location", 2: "number"}},
      {match: "^Grep (started|finished).*", face: "comment"},
    ],
  });
})();
