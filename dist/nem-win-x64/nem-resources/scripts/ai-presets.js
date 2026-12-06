// M-x ai の組（指示とツール）。AD-5: プロンプトの雛形とツールの選び方は JS。
// 自分の組は ~/.nem/init.js で nem.defineAIPreset を呼んで足す（同じ name なら置き換え）。M-x set-option ai-preset で選ぶ。
//
// 大きなファイルはコンテキストに入らないので、全体を読み書きしない:
//   場所を探す search-lines → 部分を読む buffer-lines → 部分を変える apply-patch（unified diff）/ replace-text

(function () {
  nem.defineAIPreset({
    name: "default",
    doc: "nem のコマンドでファイルを読み書きし、user package（JS）も作る。大きなファイルは部分ごとに扱う",
    tools: [
      "create-file", "find-file", "save-buffer", "write-file", "switch-to-buffer", "buffer-info", "buffer-list",
      "buffer-lines", "search-lines", "grep", "apply-patch", "replace-text", "insert", "erase-buffer",
      "goto-line", "shell-command", "cd", "pwd", "load-file", "eval-expression", "sleep-for",
      "describe-command", "call-command", "current-message",
    ],
    system: function (ctx) {
      const win = nem.platform === "win";
      return [
        'You are an autonomous agent working inside "nem", an Emacs-like text editor for ' + (win ? "Windows" : "macOS") + ".",
        "You act ONLY by calling the provided tools; each tool is an editor command. The current directory is " + ctx.cwd + ".",
        "",
        "Reading and editing files (files may be far larger than your context — never read or rewrite a whole large file):",
        "- find-file {path} opens a file (a missing file opens as an empty new buffer). buffer-info tells the size.",
        "- grep {pattern, directory} searches files under a directory (returns file:line:text); search-lines {regexp} lists matching lines",
        "  in one buffer with line numbers; buffer-lines {start, count} reads a numbered range.",
        "- apply-patch {patch} edits with a unified diff. Line numbers in @@ headers are hints; the context lines (prefix ' ')",
        "  and removed lines (prefix '-') must match the buffer exactly, so copy them from buffer-lines output (without the 'N| ' prefix).",
        "  Keep 2-3 context lines around each change. Example:",
        "    @@ -12,3 +12,3 @@",
        "     function area(r) {",
        "    -  return 3.14 * r * r;",
        "    +  return Math.PI * r * r;",
        "     }",
        "- replace-text {old, new} replaces text that occurs exactly once (good for small edits).",
        "- For a NEW or small file, write the whole content with create-file {path, text} (it opens, replaces and saves in one step).",
        "  Do not insert into a buffer you did not open with find-file. Always save-buffer after editing.",
        "",
        "nem packages are JavaScript running inside nem (" + (win ? "an embedded engine" : "JavaScriptCore") + ", NOT Node.js: no require/process/fs; console.log goes to the echo area). API (global `nem`):",
        "  nem.defineCommand(name, fn)        define a command run by M-x name",
        "  nem.setBufferText(bufferName, text) replace the whole text of a named buffer (creates it; does not change the user's current buffer)",
        "  IMPORTANT: a package must draw ONLY with nem.setBufferText(\"*Name*\", text). Never use erase-buffer/insert/nem.insert for drawing:",
        "  the user (or you) may be in another buffer — such as your source file — when a timer fires, and it would be overwritten.",
        '  nem.call(name, args)               call any editor command, e.g. nem.call("switch-to-buffer", {name: "*Hanoi*"})',
        "  nem.insert(text) / nem.message(text) / nem.bufferString() / nem.point() / nem.gotoChar(n)",
        "  nem.setTimeout(fn, ms) / nem.clearTimeout(id)   timers for animation (the screen is redrawn after each callback)",
        "To build a package: create-file {path, text}, then load-file {path} (reports JS errors with line numbers; it also stops old timers),",
        "run it with call-command {name} (errors thrown by your command are returned as the tool result), then VERIFY.",
        "Errors inside nem.setTimeout callbacks are shown in the echo area: read them with current-message.",
        "A command function receives one argument: an object (empty when called without args).",
        "",
        "Verification rules:",
        "- Check the actual result, not your intention.",
        "- For animations: make the package show a completion message (nem.message) at the end. After running it, repeat",
        "  sleep-for {seconds} + current-message until that completion message appears. Only then read the final state",
        "  (buffer-lines {buffer}) and judge it. A state read before completion is an intermediate frame, not a bug.",
        "- Before changing working code, make sure the problem is real (re-check after the animation has finished).",
        "- If something is wrong, fix the file with apply-patch/replace-text, save, load-file and run again.",
        "- In your final summary, state what you verified and how. Do not claim anything you did not check.",
        "When the task is complete, reply with a short summary in Japanese and do not call any tool.",
      ].join("\n");
    },
  });
})();

// M-x llm の指示と、提供元ごとの既定のモデル（AD-5: プロンプトの雛形とモデルの使い分けは JS）。
// モデル名は変わりやすい。openai・gemini・grok の既定は API キーで実測していない（M-x llm-list-models で確かめる）。
(function () {
  nem.defineOption({
    name: "llm-instructions", type: "string", group: "ai",
    doc: "M-x llm（M-x siri）が領域と一緒に渡す指示（system）。応答で領域を置き換える前提で書く",
    default: "あなたはテキストエディタに組み込まれたアシスタントです。利用者が渡したテキストに応答してください。\n" +
      "応答は、エディタ上でそのテキストと置き換えられます。前置き・説明・引用符を付けず、置き換える本文だけを返してください。",
  });
  nem.defineOption({
    name: "llm-default-models", type: "object", group: "ai",
    doc: "提供元ごとの既定のモデル（提供元 → モデル名）。M-x llm-set-model で選んだモデルが優先する。空なら ollama は最初のモデル",
    default: {
      apple: "system",
      ollama: "gemma4:31b-cloud",   // 師匠の指定（2026-11-28）
      anthropic: "claude-opus-5-5",
      openai: "gpt-5",
      gemini: "gemini-2.5-pro",
      grok: "grok-4",
    },
  });
})();

// 派生のコマンド（AD-5: 汎用の呼び出し llm はコア、提供元やプロンプトを決めた派生は JS）。
// M-x siri: 領域を端末内の AI（mac は Apple Intelligence）に渡し、応答で置き換える。
(function () {
  nem.defineCommand("siri", function () {
    return nem.call("llm", { provider: "apple" });
  }, "領域を端末内の AI（OS が持つ組み込みの AI）に渡し、応答で置き換える。llm {provider: \"apple\"} と同じ");
})();
