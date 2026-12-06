// プロジェクトの種類と、M-x compile の既定のコマンド（nem に同梱。AD-5: 表は JS、根を探す・走らせる・エラーを読むのは Swift）
// 上から順に、根の目印を見る。command が関数なら根を受けてコマンドを返す（null ならこの種類ではない）。
// 自分の種類は ~/.nem/init.js で nem.defineProjectType を呼んで足す（同じ name なら同じ位置で置き換え）。
// OS ごとに違うもの（Xcode は mac だけ・gradlew の名前）は nem.platform で分ける。

(function () {
  nem.defineProjectType({name: "swift", markers: ["Package.swift"], command: "swift build"});
  if (nem.platform === "mac") nem.defineProjectType({name: "xcode", markers: ["*.xcworkspace", "*.xcodeproj"], command: "xcodebuild"});
  nem.defineProjectType({name: "cargo", markers: ["Cargo.toml"], command: "cargo build"});
  nem.defineProjectType({name: "go", markers: ["go.mod"], command: "go build ./..."});
  nem.defineProjectType({
    name: "node", markers: ["package.json"],
    command: function (root) {
      let pkg = {};
      try { pkg = JSON.parse(nem.readFile(root + "/package.json") || "{}"); } catch (e) { return "npm run build"; }
      const scripts = pkg.scripts || {};
      const runner = nem.fileExists(root + "/pnpm-lock.yaml") ? "pnpm" : nem.fileExists(root + "/yarn.lock") ? "yarn" : "npm run";
      if (scripts.build) return runner + " build";
      if (scripts.test) return runner + " test";
      return "npm install";
    },
  });
  if (nem.platform === "win") nem.defineProjectType({name: "gradle", markers: ["gradlew.bat"], command: "gradlew.bat build"});
  else nem.defineProjectType({name: "gradle", markers: ["gradlew"], command: "./gradlew build"});
  nem.defineProjectType({name: "cmake", markers: ["CMakeLists.txt"], command: "cmake -S . -B build && cmake --build build"});
  nem.defineProjectType({name: "make", markers: ["Makefile", "makefile", "GNUmakefile"], command: "make"});
})();

// M-x compile の出力の読み方（AD-5: 出力の読み方は JS。飛ぶ処理と色付けの本体はコア）。
(function () {
  // エラーの行（ファイル:行:桁: …）。ほとんどのコンパイラ（swiftc・clang・gcc・rustc の --> ・tsc・go）に共通。C:\ のボリューム名と MSVC の a.c(12,5): も読む。
  // 組 1 がファイル、2 が行、3 が桁（無くてよい）。M-x next-error・*compilation* の RET が使う
  const errorLine = "^(?:\\s*-->\\s*)?((?:[A-Za-z]:)?[^\\s:][^:\\n]*?)[:(](\\d+)(?:[:,](\\d+))?\\)?(?::|\\s|$)";
  nem.defineOption({
    name: "compilation-error-regexp", type: "string", group: "compile", default: errorLine,
    doc: "*compilation* でエラーの場所の行を見分ける正規表現（ICU）。組 1 ファイル・2 行・3 桁（任意）",
  });
  nem.setModeSyntax("compilation-mode", {
    numbers: false,
    patterns: [
      {match: errorLine, group: 1, face: "error-location"},
      {match: "(?i)\\b(error|fatal error)\\b", face: "error"},
      {match: "(?i)\\bwarning\\b", face: "warning"},
      {match: "^Compilation (finished|started).*", face: "comment"},
      {match: "^Compilation exited abnormally.*", face: "error"},
    ],
  });
})();
