// bindings --- 標準のキーの割り当て（全体・ミニバッファ・端末）
// Author: Claude Code
// Version: 1.0
// Package-Requires: nem 0.1
// Keywords: keys
//
// Commentary: キーはコマンドへの割り当てにすぎない（AD-1）。コアは仕組み（キーマップの登録簿・優先順位・引き）だけを持ち、
// 既定の割り当て（キー名とコマンド名の組）はこの宣言が持つ（AD-5。docs/spec/ad1-commands.md §5.5）。built-in の最初に 1 回だけ評価され、
// コアのキーマップ（ハッシュ表）へ入る。打鍵のたびに JS は呼ばれない。利用者の init.js・モードの keys は、この宣言の後に読まれるので付け替えが勝つ。
// 機能のモード（special・customize・dired・buffer-menu・compilation）のキーも同じ（キーマップの名前がモードの名前のとき、そのモードのキーマップに足す）。
// nem.defineKeymap が無い実装（まだ追従していない実装）では何もしない（その実装のキーの表がそのまま効く）。
// 共通仕様の nem.* だけを使う。どの実装でも同じファイル（1 バイトも違わない）。
(function () {
  if (typeof nem.defineKeymap !== "function") return;

  // global（163 件。マウスの事象 18 件を含む。ad1-commands §8.1）
  nem.defineKeymap("global", {keys: {
    "<deletechar>": "delete-char",
    "<double-down-mouse-1>": "mouse-drag-region",
    "<down-mouse-1>": "mouse-drag-region",
    "<down-mouse-2>": "mouse-select-window",
    "<down-mouse-3>": "mouse-select-window",
    "<down>": "next-line",
    "<drag-motion-mouse-1>": "mouse-set-region",
    "<drag-mouse-1>": "mouse-set-region",
    "<end>": "move-end-of-line",
    "<f1> <f1>": "help-for-help",
    "<f1> ?": "help-for-help",
    "<f1> P": "describe-package",
    "<f1> a": "apropos-command",
    "<f1> b": "describe-bindings",
    "<f1> c": "describe-key-briefly",
    "<f1> f": "describe-command",
    "<f1> k": "describe-key",
    "<f1> m": "describe-mode",
    "<f1> o": "describe-option",
    "<f1> t": "help-with-tutorial",
    "<f1> v": "describe-option",
    "<f1> w": "where-is",
    "<f1> x": "describe-command",
    "<f3>": "kmacro-start-or-end",
    "<f4>": "kmacro-end-or-call-macro",
    "<help>": "help-for-help",
    "<home>": "move-beginning-of-line",
    "<left>": "backward-char",
    "<mode-line> <double-down-mouse-1>": "mouse-select-window",
    "<mode-line> <down-mouse-1>": "mouse-select-window",
    "<mode-line> <down-mouse-2>": "mouse-select-window",
    "<mode-line> <down-mouse-3>": "mouse-select-window",
    "<mouse-1>": "mouse-set-point",
    "<next>": "scroll-up-command",
    "<prior>": "scroll-down-command",
    "<right>": "forward-char",
    "<triple-down-mouse-1>": "mouse-drag-region",
    "<up>": "previous-line",
    "<wheel-down>": "mwheel-scroll",
    "<wheel-left>": "mwheel-scroll",
    "<wheel-right>": "mwheel-scroll",
    "<wheel-up>": "mwheel-scroll",
    "C-/": "undo",
    "C-@": "set-mark-command",
    "C-M-%": "query-replace-regexp",
    "C-M-r": "isearch-backward-regexp",
    "C-M-s": "isearch-forward-regexp",
    "C-SPC": "set-mark-command",
    "C-\\": "toggle-input-method",
    "C-_": "undo",
    "C-a": "move-beginning-of-line",
    "C-b": "backward-char",
    "C-d": "delete-char",
    "C-e": "move-end-of-line",
    "C-f": "forward-char",
    "C-g": "keyboard-quit",
    "C-h": "delete-backward-char",
    "C-i": "indent-for-tab-command",
    "C-j": "newline",
    "C-k": "kill-line",
    "C-l": "recenter-top-bottom",
    "C-m": "newline",
    "C-n": "next-line",
    "C-o": "open-line",
    "C-p": "previous-line",
    "C-r": "isearch-backward",
    "C-s": "isearch-forward",
    "C-t": "transpose-chars",
    "C-u": "universal-argument",
    "C-v": "scroll-up-command",
    "C-w": "kill-region",
    "C-x (": "start-kbd-macro",
    "C-x )": "end-kbd-macro",
    "C-x 0": "delete-window",
    "C-x 1": "delete-other-windows",
    "C-x 2": "split-window-below",
    "C-x 3": "split-window-right",
    "C-x 4 0": "kill-buffer-and-window",
    "C-x 4 C-f": "find-file-other-window",
    "C-x 4 C-o": "display-buffer",
    "C-x 4 b": "switch-to-buffer-other-window",
    "C-x 4 d": "dired-other-window",
    "C-x 4 f": "find-file-other-window",
    "C-x 4 r": "find-file-read-only-other-window",
    "C-x 5 0": "delete-frame",
    "C-x 5 1": "delete-other-frames",
    "C-x 5 2": "make-frame",
    "C-x 5 C-f": "find-file-other-frame",
    "C-x 5 b": "switch-to-buffer-other-frame",
    "C-x 5 d": "dired-other-frame",
    "C-x 5 f": "find-file-other-frame",
    "C-x 5 o": "other-frame",
    "C-x <": "scroll-left",
    "C-x >": "scroll-right",
    "C-x C-;": "comment-line",
    "C-x C-b": "list-buffers",
    "C-x C-c": "save-buffers-kill-terminal",
    "C-x C-f": "find-file",
    "C-x C-q": "read-only-mode",
    "C-x C-s": "save-buffer",
    "C-x C-w": "write-file",
    "C-x C-x": "exchange-point-and-mark",
    "C-x RET f": "set-buffer-file-coding-system",
    "C-x RET r": "revert-buffer-with-coding-system",
    "C-x `": "next-error",
    "C-x b": "switch-to-buffer",
    "C-x d": "dired",
    "C-x e": "call-last-kbd-macro",
    "C-x h": "mark-whole-buffer",
    "C-x k": "kill-buffer",
    "C-x o": "other-window",
    "C-x r SPC": "point-to-register",
    "C-x r g": "insert-register",
    "C-x r i": "insert-register",
    "C-x r j": "jump-to-register",
    "C-x r s": "copy-to-register",
    "C-x r x": "copy-to-register",
    "C-x u": "undo",
    "C-x x t": "toggle-truncate-lines",
    "C-y": "yank",
    "DEL": "delete-backward-char",
    "M-!": "shell-command",
    "M-%": "query-replace",
    "M--": "negative-argument",
    "M-/": "dabbrev-expand",
    "M-0": "digit-argument",
    "M-1": "digit-argument",
    "M-2": "digit-argument",
    "M-3": "digit-argument",
    "M-4": "digit-argument",
    "M-5": "digit-argument",
    "M-6": "digit-argument",
    "M-7": "digit-argument",
    "M-8": "digit-argument",
    "M-9": "digit-argument",
    "M-:": "eval-expression",
    "M-;": "comment-dwim",
    "M-<": "beginning-of-buffer",
    "M->": "end-of-buffer",
    "M-DEL": "backward-kill-word",
    "M-ESC :": "eval-expression",
    "M-ESC ESC": "keyboard-escape-quit",
    "M-b": "backward-word",
    "M-c": "capitalize-word",
    "M-d": "kill-word",
    "M-f": "forward-word",
    "M-g M-g": "goto-line",
    "M-g M-n": "next-error",
    "M-g M-p": "previous-error",
    "M-g g": "goto-line",
    "M-g n": "next-error",
    "M-g p": "previous-error",
    "M-h": "mark-paragraph",
    "M-l": "downcase-word",
    "M-q": "fill-paragraph",
    "M-s h l": "highlight-lines-matching-regexp",
    "M-s h r": "highlight-regexp",
    "M-s h u": "unhighlight-regexp",
    "M-s o": "occur",
    "M-u": "upcase-word",
    "M-v": "scroll-down-command",
    "M-w": "kill-ring-save",
    "M-x": "execute-extended-command",
    "M-y": "yank-pop",
    "M-|": "shell-command-on-region",
    "RET": "newline",
    "S-<wheel-down>": "mwheel-scroll",
    "S-<wheel-up>": "mwheel-scroll",
    "S-RET": "newline",
    "TAB": "indent-for-tab-command"
  }});

  // minibuffer（10 件）
  nem.defineKeymap("minibuffer", {keys: {
    "<down>": "next-history-element",
    "<up>": "previous-history-element",
    "C-g": "keyboard-quit",
    "C-j": "exit-minibuffer",
    "C-m": "exit-minibuffer",
    "M-n": "next-history-element",
    "M-p": "previous-history-element",
    "RET": "exit-minibuffer",
    "SPC": "minibuffer-complete-word",
    "TAB": "minibuffer-complete"
  }});

  // terminal（3 件）
  nem.defineKeymap("terminal", {keys: {
    "C-c C-c": "terminal-interrupt",
    "C-c C-j": "terminal-copy-mode",
    "C-c C-k": "terminal-char-mode"
  }});

  // terminal-char（6 件。端末のバッファが char モードのときだけ、terminal の前に引くキーマップ。ad1-commands §5.2・§9 段 4。Emacs の
  // term-raw-map・vterm-mode-map に当たる）。どのキーをエディタが取り、どのキーを端末へ渡すかを書く。null は「エディタが取る」印
  // （この map では割り当てを持たず下位のキーマップへ譲る。vterm-keymap-exceptions に当たる）。ここに無いキーは端末へ送る
  // （文字・SPC は terminal-send-string・ほかは terminal-send-key。C-g も ESC も C-v も端末へ）。
  nem.defineKeymap("terminal-char", {keys: {
    "<f10>": null,
    "C-c": null,
    "C-x": null,
    "C-y": "terminal-paste",
    "M-x": null,
    "S-<insert>": "terminal-paste"
  }});

  // isearch（65 件。検索中だけ効くキー状態のキーマップ。ad1-commands §6.2。Emacs の isearch-mode-map）
  // 文字キー・SPC は割り当てに並べず、状態の文字のコマンド isearch-printing-char へ暗黙に引く（§5.1）。割り当ての無いキーは検索を終えて
  // 普通に処理する（前置引数のキーだけは検索を終えない）。
  nem.defineKeymap("isearch", {keys: {
    "<f1> <f1>": "isearch-help-for-help",
    "<f1> <help>": "isearch-help-for-help",
    "<f1> ?": "isearch-help-for-help",
    "<f1> C-h": "isearch-help-for-help",
    "<f1> b": "isearch-describe-bindings",
    "<f1> k": "isearch-describe-key",
    "<f1> m": "isearch-describe-mode",
    "<help> <f1>": "isearch-help-for-help",
    "<help> <help>": "isearch-help-for-help",
    "<help> ?": "isearch-help-for-help",
    "<help> C-h": "isearch-help-for-help",
    "<help> b": "isearch-describe-bindings",
    "<help> k": "isearch-describe-key",
    "<help> m": "isearch-describe-mode",
    "C-M-%": "isearch-query-replace-regexp",
    "C-M-d": "isearch-del-char",
    "C-M-r": "isearch-repeat-backward",
    "C-M-s": "isearch-repeat-forward",
    "C-M-w": "isearch-yank-symbol-or-char",
    "C-M-y": "isearch-yank-char",
    "C-M-z": "isearch-yank-until-char",
    "C-g": "isearch-abort",
    "C-h <f1>": "isearch-help-for-help",
    "C-h <help>": "isearch-help-for-help",
    "C-h ?": "isearch-help-for-help",
    "C-h C-h": "isearch-help-for-help",
    "C-h b": "isearch-describe-bindings",
    "C-h k": "isearch-describe-key",
    "C-h m": "isearch-describe-mode",
    "C-i": "isearch-printing-char",
    "C-j": "isearch-printing-char",
    "C-m": "isearch-exit",
    "C-\\": "isearch-toggle-input-method",
    "C-^": "isearch-toggle-specified-input-method",
    "C-q": "isearch-quote-char",
    "C-r": "isearch-repeat-backward",
    "C-s": "isearch-repeat-forward",
    "C-w": "isearch-yank-word-or-char",
    "C-y": "isearch-yank-kill",
    "DEL": "isearch-delete-char",
    "M-%": "isearch-query-replace",
    "M-ESC ESC": "isearch-cancel",
    "M-c": "isearch-toggle-case-fold",
    "M-e": "isearch-edit-string",
    "M-n": "isearch-ring-advance",
    "M-p": "isearch-ring-retreat",
    "M-r": "isearch-toggle-regexp",
    "M-s '": "isearch-toggle-char-fold",
    "M-s C-e": "isearch-yank-line",
    "M-s M-<": "isearch-beginning-of-buffer",
    "M-s M->": "isearch-end-of-buffer",
    "M-s SPC": "isearch-toggle-lax-whitespace",
    "M-s _": "isearch-toggle-symbol",
    "M-s c": "isearch-toggle-case-fold",
    "M-s e": "isearch-edit-string",
    "M-s h l": "isearch-highlight-lines-matching-regexp",
    "M-s h r": "isearch-highlight-regexp",
    "M-s i": "isearch-toggle-invisible",
    "M-s o": "isearch-occur",
    "M-s r": "isearch-toggle-regexp",
    "M-s w": "isearch-toggle-word",
    "M-y": "isearch-yank-pop-only",
    "RET": "isearch-exit",
    "S-SPC": "isearch-printing-char",
    "TAB": "isearch-printing-char"
  }});

  // query-replace（質問の途中だけ効くキー状態のキーマップ。ad1-commands §7.1。Emacs の query-replace-map の答えを、nem はコマンドにして割り当てる）。
  // 割り当ての無いキーは質問を終えて、そのキーを普通に処理する（Emacs の replace.el の mode-exited）。
  nem.defineKeymap("query-replace", {keys: {
    "!": "query-replace-automatic",
    ",": "query-replace-act-and-show",
    ".": "query-replace-act-and-exit",
    "<f1>": "query-replace-help",
    "<next>": "query-replace-scroll-up",
    "<prior>": "query-replace-scroll-down",
    "?": "query-replace-help",
    "C-M-S-v": "query-replace-scroll-other-window-down",
    "C-M-v": "query-replace-scroll-other-window",
    "C-]": "query-replace-quit",
    "C-g": "query-replace-quit",
    "C-h": "query-replace-help",
    "C-l": "query-replace-recenter",
    "C-m": "query-replace-exit",
    "C-r": "query-replace-edit",
    "C-v": "query-replace-scroll-up",
    "C-w": "query-replace-delete-and-edit",
    "DEL": "query-replace-skip",
    "E": "query-replace-edit-replacement-exact-case",
    "M-<next>": "query-replace-scroll-other-window",
    "M-<prior>": "query-replace-scroll-other-window-down",
    "M-v": "query-replace-scroll-down",
    "N": "query-replace-skip",
    "RET": "query-replace-exit",
    "SPC": "query-replace-act",
    "U": "query-replace-undo-all",
    "Y": "query-replace-act",
    "^": "query-replace-backup",
    "d": "query-replace-diff",
    "e": "query-replace-edit-replacement",
    "n": "query-replace-skip",
    "q": "query-replace-exit",
    "u": "query-replace-undo",
    "y": "query-replace-act"
  }});

  // isearch-help（isearch のヘルプの画面の間だけ。次の 1 打を読む。ad1-commands §6.7。割り当ての無いキーは isearch-help-for-help＝鳴らして続ける）
  nem.defineKeymap("isearch-help", {keys: {
    "<f1>": "isearch-help-for-help",
    "<help>": "isearch-help-for-help",
    "?": "isearch-help-for-help",
    "C-h": "isearch-help-for-help",
    "b": "isearch-describe-bindings",
    "k": "isearch-describe-key",
    "m": "isearch-describe-mode",
    "q": "help-quit"
  }});

  // recursive-edit（再帰編集の間だけ。query-replace の C-r・C-w が入る。ad1-commands §7.1。割り当ての無いキーは終えずに普通に処理される）
  nem.defineKeymap("recursive-edit", {keys: {
    "C-M-c": "exit-recursive-edit",
    "C-]": "abort-recursive-edit"
  }});

  // 外で書き換わったファイルの最初の編集の問い（read-char-choice の y・n・r・C-h。userlock.el の ask-user-about-supersession-threat。
  // files-state §3.3。割り当ての無いキーは supersession-threat-other＝何もせず質問を続ける）
  nem.defineKeymap("supersession-threat", {keys: {
    "?": "supersession-threat-help",
    "C-]": "keyboard-quit",
    "C-g": "keyboard-quit",
    "C-h": "supersession-threat-help",
    "n": "supersession-threat-no",
    "r": "supersession-threat-revert",
    "y": "supersession-threat-yes"
  }});
  // y-or-n-p（1 打で答える質問の途中だけ。ad1-commands §7.2。割り当ての無いキーは y-or-n-p-insert-other＝「Please answer y or n.」）
  nem.defineKeymap("y-or-n-p", {keys: {
    "C-]": "keyboard-quit",
    "C-g": "keyboard-quit",
    "DEL": "y-or-n-p-insert-n",
    "SPC": "y-or-n-p-insert-y",
    "n": "y-or-n-p-insert-n",
    "y": "y-or-n-p-insert-y"
  }});

  // universal-argument（前置引数の入力の途中だけ。ad1-commands §5.1。Emacs の universal-argument-map）。割り当ての無いキーは状態を終えて、
  // そのキーを前置引数つきで普通に処理する。- は前置引数がまだ整数でないときだけ（C-u 3 - は普通の -。simple.el の :filter）
  nem.defineKeymap("universal-argument", {keys: {
    "0": "digit-argument",
    "1": "digit-argument",
    "2": "digit-argument",
    "3": "digit-argument",
    "4": "digit-argument",
    "5": "digit-argument",
    "6": "digit-argument",
    "7": "digit-argument",
    "8": "digit-argument",
    "9": "digit-argument",
    "C-u": "universal-argument-more"
  }});
  nem.bindKey("-", "negative-argument", {keymap: "universal-argument", when: "prefix-not-integer"});

  // kmacro-repeat（C-x e の直後だけ。ad1-commands §5.1。Emacs の kmacro-call-macro の set-transient-map）。ほかのキーは普通に処理する。
  // `<repeat-key>` は仮のキー名（ad1-commands §5.2）: この状態に入ったコマンドを呼んだキー列の最後のキー（C-x e なら e）に当たる
  // （Emacs の repeat-key = last-input-event）。キー名をコアに書かない。入ったキーが無ければどのキーにも当たらない
  nem.defineKeymap("kmacro-repeat", {keys: {
    "<repeat-key>": "call-last-kbd-macro"
  }});

  // minibuffer-completion（空白で補完する問い＝コマンド名・設定項目の名前のミニバッファ。ad1-commands §5.1。Emacs の minibuffer-local-completion-map）。
  // 親の minibuffer を引き、SPC と ? だけ足す。ミニバッファを開いたコマンドの要求が選ぶキーマップ（状態ではない）
  nem.defineKeymap("minibuffer-completion", {parent: "minibuffer", keys: {
    "?": "minibuffer-completion-help",
    "SPC": "minibuffer-complete-word"
  }});

  // 機能のモード（モードの定義＝名前・親・説明・フックはコア。キーの割り当てはここ＝宣言。AD-1・AD-5。ad1-commands §5.5 の 3）。
  // キーマップの名前がメジャーモードの名前のときは、そのモードのキーマップ（登録簿 majorModes の keymap）に足す。コマンドの本体はコア
  // （処理と一体）で、ここにあるのはキーの割り当てだけ。子のモード（help-mode・grep-mode など）は親のキーマップを引く。
  // special-mode（モードの基本の形。読み取り専用の一覧・表示の親）
  nem.defineKeymap("special-mode", {keys: {
    "<": "beginning-of-buffer",
    ">": "end-of-buffer",
    "DEL": "scroll-down-command",
    "SPC": "scroll-up-command",
    "g": "revert-buffer",
    "h": "describe-mode",
    "q": "quit-window"
  }});

  // customize-mode（M-x customize の設定項目と顔の一覧）
  nem.defineKeymap("customize-mode", {keys: {
    "<backtab>": "customize-previous",
    "C-c C-c": "customize-save",
    "RET": "customize-set",
    "TAB": "customize-next",
    "n": "customize-next",
    "p": "customize-previous",
    "r": "customize-reset",
    "s": "customize-save"
  }});

  // dired-mode（ファイルの一覧）
  nem.defineKeymap("dired-mode", {keys: {
    "<down>": "dired-next-line",
    "<up>": "dired-previous-line",
    "C": "dired-do-copy",
    "C-n": "dired-next-line",
    "C-p": "dired-previous-line",
    "RET": "dired-find-file",
    "SPC": "dired-next-line",
    "^": "dired-up-directory",
    "d": "dired-flag-file-deletion",
    "f": "dired-find-file",
    "n": "dired-next-line",
    "p": "dired-previous-line",
    "s": "dired-sort-toggle-or-edit",
    "u": "dired-unmark",
    "x": "dired-do-flagged-delete"
  }});

  // buffer-menu-mode（C-x C-b のバッファの一覧）
  nem.defineKeymap("buffer-menu-mode", {keys: {
    "RET": "buffer-menu-this-window",
    "f": "buffer-menu-this-window"
  }});

  // compilation-mode（M-x compile の出力。grep-mode はこれを親にする）
  nem.defineKeymap("compilation-mode", {keys: {
    "C-c C-c": "compile-goto-error",
    "C-c C-k": "kill-compilation",
    "RET": "compile-goto-error",
    "n": "compilation-next-error",
    "p": "compilation-previous-error"
  }});
})();
