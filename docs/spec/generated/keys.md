<!-- 生成物: 各実装の登録簿を出す道具で作る。手で直さない -->

# キー割り当て

キーの書き方は docs/spec/keys.md。

## 全体（global）

| キー | コマンド |
|---|---|
| `<deletechar>` | `delete-char` |
| `<double-down-mouse-1>` | `mouse-drag-region` |
| `<down-mouse-1>` | `mouse-drag-region` |
| `<down-mouse-2>` | `mouse-select-window` |
| `<down-mouse-3>` | `mouse-select-window` |
| `<down>` | `next-line` |
| `<drag-motion-mouse-1>` | `mouse-set-region` |
| `<drag-mouse-1>` | `mouse-set-region` |
| `<end>` | `move-end-of-line` |
| `<f1> <f1>` | `help-for-help` |
| `<f1> ?` | `help-for-help` |
| `<f1> P` | `describe-package` |
| `<f1> a` | `apropos-command` |
| `<f1> b` | `describe-bindings` |
| `<f1> c` | `describe-key-briefly` |
| `<f1> f` | `describe-command` |
| `<f1> k` | `describe-key` |
| `<f1> m` | `describe-mode` |
| `<f1> o` | `describe-option` |
| `<f1> t` | `help-with-tutorial` |
| `<f1> v` | `describe-option` |
| `<f1> w` | `where-is` |
| `<f1> x` | `describe-command` |
| `<f3>` | `kmacro-start-or-end` |
| `<f4>` | `kmacro-end-or-call-macro` |
| `<help>` | `help-for-help` |
| `<home>` | `move-beginning-of-line` |
| `<left>` | `backward-char` |
| `<mode-line> <double-down-mouse-1>` | `mouse-select-window` |
| `<mode-line> <down-mouse-1>` | `mouse-select-window` |
| `<mode-line> <down-mouse-2>` | `mouse-select-window` |
| `<mode-line> <down-mouse-3>` | `mouse-select-window` |
| `<mouse-1>` | `mouse-set-point` |
| `<next>` | `scroll-up-command` |
| `<prior>` | `scroll-down-command` |
| `<right>` | `forward-char` |
| `<triple-down-mouse-1>` | `mouse-drag-region` |
| `<up>` | `previous-line` |
| `<wheel-down>` | `mwheel-scroll` |
| `<wheel-left>` | `mwheel-scroll` |
| `<wheel-right>` | `mwheel-scroll` |
| `<wheel-up>` | `mwheel-scroll` |
| `C-/` | `undo` |
| `C-@` | `set-mark-command` |
| `C-M-%` | `query-replace-regexp` |
| `C-M-r` | `isearch-backward-regexp` |
| `C-M-s` | `isearch-forward-regexp` |
| `C-SPC` | `set-mark-command` |
| `C-\` | `toggle-input-method` |
| `C-_` | `undo` |
| `C-a` | `move-beginning-of-line` |
| `C-b` | `backward-char` |
| `C-d` | `delete-char` |
| `C-e` | `move-end-of-line` |
| `C-f` | `forward-char` |
| `C-g` | `keyboard-quit` |
| `C-h` | `delete-backward-char` |
| `C-i` | `indent-for-tab-command` |
| `C-j` | `newline` |
| `C-k` | `kill-line` |
| `C-l` | `recenter-top-bottom` |
| `C-m` | `newline` |
| `C-n` | `next-line` |
| `C-o` | `open-line` |
| `C-p` | `previous-line` |
| `C-r` | `isearch-backward` |
| `C-s` | `isearch-forward` |
| `C-t` | `transpose-chars` |
| `C-u` | `universal-argument` |
| `C-v` | `scroll-up-command` |
| `C-w` | `kill-region` |
| `C-x (` | `start-kbd-macro` |
| `C-x )` | `end-kbd-macro` |
| `C-x 0` | `delete-window` |
| `C-x 1` | `delete-other-windows` |
| `C-x 2` | `split-window-below` |
| `C-x 3` | `split-window-right` |
| `C-x 4 0` | `kill-buffer-and-window` |
| `C-x 4 C-f` | `find-file-other-window` |
| `C-x 4 C-o` | `display-buffer` |
| `C-x 4 b` | `switch-to-buffer-other-window` |
| `C-x 4 d` | `dired-other-window` |
| `C-x 4 f` | `find-file-other-window` |
| `C-x 4 r` | `find-file-read-only-other-window` |
| `C-x 5 0` | `delete-frame` |
| `C-x 5 1` | `delete-other-frames` |
| `C-x 5 2` | `make-frame` |
| `C-x 5 C-f` | `find-file-other-frame` |
| `C-x 5 b` | `switch-to-buffer-other-frame` |
| `C-x 5 d` | `dired-other-frame` |
| `C-x 5 f` | `find-file-other-frame` |
| `C-x 5 o` | `other-frame` |
| `C-x <` | `scroll-left` |
| `C-x >` | `scroll-right` |
| `C-x C-;` | `comment-line` |
| `C-x C-b` | `list-buffers` |
| `C-x C-c` | `save-buffers-kill-terminal` |
| `C-x C-f` | `find-file` |
| `C-x C-q` | `read-only-mode` |
| `C-x C-s` | `save-buffer` |
| `C-x C-w` | `write-file` |
| `C-x C-x` | `exchange-point-and-mark` |
| `C-x RET f` | `set-buffer-file-coding-system` |
| `C-x RET r` | `revert-buffer-with-coding-system` |
| `C-x `` | `next-error` |
| `C-x b` | `switch-to-buffer` |
| `C-x d` | `dired` |
| `C-x e` | `call-last-kbd-macro` |
| `C-x h` | `mark-whole-buffer` |
| `C-x k` | `kill-buffer` |
| `C-x o` | `other-window` |
| `C-x r SPC` | `point-to-register` |
| `C-x r g` | `insert-register` |
| `C-x r i` | `insert-register` |
| `C-x r j` | `jump-to-register` |
| `C-x r s` | `copy-to-register` |
| `C-x r x` | `copy-to-register` |
| `C-x u` | `undo` |
| `C-x x t` | `toggle-truncate-lines` |
| `C-y` | `yank` |
| `DEL` | `delete-backward-char` |
| `M-!` | `shell-command` |
| `M-%` | `query-replace` |
| `M--` | `negative-argument` |
| `M-/` | `dabbrev-expand` |
| `M-0` | `digit-argument` |
| `M-1` | `digit-argument` |
| `M-2` | `digit-argument` |
| `M-3` | `digit-argument` |
| `M-4` | `digit-argument` |
| `M-5` | `digit-argument` |
| `M-6` | `digit-argument` |
| `M-7` | `digit-argument` |
| `M-8` | `digit-argument` |
| `M-9` | `digit-argument` |
| `M-:` | `eval-expression` |
| `M-;` | `comment-dwim` |
| `M-<` | `beginning-of-buffer` |
| `M->` | `end-of-buffer` |
| `M-DEL` | `backward-kill-word` |
| `M-ESC :` | `eval-expression` |
| `M-ESC ESC` | `keyboard-escape-quit` |
| `M-b` | `backward-word` |
| `M-c` | `capitalize-word` |
| `M-d` | `kill-word` |
| `M-f` | `forward-word` |
| `M-g M-g` | `goto-line` |
| `M-g M-n` | `next-error` |
| `M-g M-p` | `previous-error` |
| `M-g g` | `goto-line` |
| `M-g n` | `next-error` |
| `M-g p` | `previous-error` |
| `M-h` | `mark-paragraph` |
| `M-l` | `downcase-word` |
| `M-q` | `fill-paragraph` |
| `M-s h l` | `highlight-lines-matching-regexp` |
| `M-s h r` | `highlight-regexp` |
| `M-s h u` | `unhighlight-regexp` |
| `M-s o` | `occur` |
| `M-u` | `upcase-word` |
| `M-v` | `scroll-down-command` |
| `M-w` | `kill-ring-save` |
| `M-x` | `execute-extended-command` |
| `M-y` | `yank-pop` |
| `M-\|` | `shell-command-on-region` |
| `RET` | `newline` |
| `S-<wheel-down>` | `mwheel-scroll` |
| `S-<wheel-up>` | `mwheel-scroll` |
| `S-RET` | `newline` |
| `TAB` | `indent-for-tab-command` |

## ミニバッファ

| キー | コマンド |
|---|---|
| `<down>` | `next-history-element` |
| `<up>` | `previous-history-element` |
| `C-g` | `keyboard-quit` |
| `C-j` | `exit-minibuffer` |
| `C-m` | `exit-minibuffer` |
| `M-n` | `next-history-element` |
| `M-p` | `previous-history-element` |
| `RET` | `exit-minibuffer` |
| `SPC` | `minibuffer-complete-word` |
| `TAB` | `minibuffer-complete` |

## 端末（char モード）

| キー | コマンド |
|---|---|
| `C-c C-c` | `terminal-interrupt` |
| `C-c C-j` | `terminal-copy-mode` |
| `C-c C-k` | `terminal-char-mode` |

## 端末の char モード（terminal-char。terminal の前に引く。null はエディタが取る印）

| キー | コマンド |
|---|---|
| `<f10>` | （エディタが取る。下位へ譲る） |
| `C-c` | （エディタが取る。下位へ譲る） |
| `C-x` | （エディタが取る。下位へ譲る） |
| `C-y` | `terminal-paste` |
| `M-x` | （エディタが取る。下位へ譲る） |
| `S-<insert>` | `terminal-paste` |

## 検索中（isearch。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `<f1> <f1>` | `isearch-help-for-help` |
| `<f1> <help>` | `isearch-help-for-help` |
| `<f1> ?` | `isearch-help-for-help` |
| `<f1> C-h` | `isearch-help-for-help` |
| `<f1> b` | `isearch-describe-bindings` |
| `<f1> k` | `isearch-describe-key` |
| `<f1> m` | `isearch-describe-mode` |
| `<help> <f1>` | `isearch-help-for-help` |
| `<help> <help>` | `isearch-help-for-help` |
| `<help> ?` | `isearch-help-for-help` |
| `<help> C-h` | `isearch-help-for-help` |
| `<help> b` | `isearch-describe-bindings` |
| `<help> k` | `isearch-describe-key` |
| `<help> m` | `isearch-describe-mode` |
| `C-M-%` | `isearch-query-replace-regexp` |
| `C-M-d` | `isearch-del-char` |
| `C-M-r` | `isearch-repeat-backward` |
| `C-M-s` | `isearch-repeat-forward` |
| `C-M-w` | `isearch-yank-symbol-or-char` |
| `C-M-y` | `isearch-yank-char` |
| `C-M-z` | `isearch-yank-until-char` |
| `C-\` | `isearch-toggle-input-method` |
| `C-^` | `isearch-toggle-specified-input-method` |
| `C-g` | `isearch-abort` |
| `C-h <f1>` | `isearch-help-for-help` |
| `C-h <help>` | `isearch-help-for-help` |
| `C-h ?` | `isearch-help-for-help` |
| `C-h C-h` | `isearch-help-for-help` |
| `C-h b` | `isearch-describe-bindings` |
| `C-h k` | `isearch-describe-key` |
| `C-h m` | `isearch-describe-mode` |
| `C-i` | `isearch-printing-char` |
| `C-j` | `isearch-printing-char` |
| `C-m` | `isearch-exit` |
| `C-q` | `isearch-quote-char` |
| `C-r` | `isearch-repeat-backward` |
| `C-s` | `isearch-repeat-forward` |
| `C-w` | `isearch-yank-word-or-char` |
| `C-y` | `isearch-yank-kill` |
| `DEL` | `isearch-delete-char` |
| `M-%` | `isearch-query-replace` |
| `M-ESC ESC` | `isearch-cancel` |
| `M-c` | `isearch-toggle-case-fold` |
| `M-e` | `isearch-edit-string` |
| `M-n` | `isearch-ring-advance` |
| `M-p` | `isearch-ring-retreat` |
| `M-r` | `isearch-toggle-regexp` |
| `M-s '` | `isearch-toggle-char-fold` |
| `M-s C-e` | `isearch-yank-line` |
| `M-s M-<` | `isearch-beginning-of-buffer` |
| `M-s M->` | `isearch-end-of-buffer` |
| `M-s SPC` | `isearch-toggle-lax-whitespace` |
| `M-s _` | `isearch-toggle-symbol` |
| `M-s c` | `isearch-toggle-case-fold` |
| `M-s e` | `isearch-edit-string` |
| `M-s h l` | `isearch-highlight-lines-matching-regexp` |
| `M-s h r` | `isearch-highlight-regexp` |
| `M-s i` | `isearch-toggle-invisible` |
| `M-s o` | `isearch-occur` |
| `M-s r` | `isearch-toggle-regexp` |
| `M-s w` | `isearch-toggle-word` |
| `M-y` | `isearch-yank-pop-only` |
| `RET` | `isearch-exit` |
| `S-SPC` | `isearch-printing-char` |
| `TAB` | `isearch-printing-char` |

## 質問の途中（query-replace。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `!` | `query-replace-automatic` |
| `,` | `query-replace-act-and-show` |
| `.` | `query-replace-act-and-exit` |
| `<f1>` | `query-replace-help` |
| `<next>` | `query-replace-scroll-up` |
| `<prior>` | `query-replace-scroll-down` |
| `?` | `query-replace-help` |
| `C-M-S-v` | `query-replace-scroll-other-window-down` |
| `C-M-v` | `query-replace-scroll-other-window` |
| `C-]` | `query-replace-quit` |
| `C-g` | `query-replace-quit` |
| `C-h` | `query-replace-help` |
| `C-l` | `query-replace-recenter` |
| `C-m` | `query-replace-exit` |
| `C-r` | `query-replace-edit` |
| `C-v` | `query-replace-scroll-up` |
| `C-w` | `query-replace-delete-and-edit` |
| `DEL` | `query-replace-skip` |
| `E` | `query-replace-edit-replacement-exact-case` |
| `M-<next>` | `query-replace-scroll-other-window` |
| `M-<prior>` | `query-replace-scroll-other-window-down` |
| `M-v` | `query-replace-scroll-down` |
| `N` | `query-replace-skip` |
| `RET` | `query-replace-exit` |
| `SPC` | `query-replace-act` |
| `U` | `query-replace-undo-all` |
| `Y` | `query-replace-act` |
| `^` | `query-replace-backup` |
| `d` | `query-replace-diff` |
| `e` | `query-replace-edit-replacement` |
| `n` | `query-replace-skip` |
| `q` | `query-replace-exit` |
| `u` | `query-replace-undo` |
| `y` | `query-replace-act` |

## 検索のヘルプの画面の間（isearch-help。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `<f1>` | `isearch-help-for-help` |
| `<help>` | `isearch-help-for-help` |
| `?` | `isearch-help-for-help` |
| `C-h` | `isearch-help-for-help` |
| `b` | `isearch-describe-bindings` |
| `k` | `isearch-describe-key` |
| `m` | `isearch-describe-mode` |
| `q` | `help-quit` |

## 再帰編集の間（recursive-edit。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `C-M-c` | `exit-recursive-edit` |
| `C-]` | `abort-recursive-edit` |

## 外で書き換わったファイルの最初の編集の問いの途中（supersession-threat。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `?` | `supersession-threat-help` |
| `C-]` | `keyboard-quit` |
| `C-g` | `keyboard-quit` |
| `C-h` | `supersession-threat-help` |
| `n` | `supersession-threat-no` |
| `r` | `supersession-threat-revert` |
| `y` | `supersession-threat-yes` |

## 質問の途中（y-or-n-p。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `C-]` | `keyboard-quit` |
| `C-g` | `keyboard-quit` |
| `DEL` | `y-or-n-p-insert-n` |
| `SPC` | `y-or-n-p-insert-y` |
| `n` | `y-or-n-p-insert-n` |
| `y` | `y-or-n-p-insert-y` |

## 前置引数の入力の途中（universal-argument。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `-` | `negative-argument`（条件: `prefix-not-integer`） |
| `0` | `digit-argument` |
| `1` | `digit-argument` |
| `2` | `digit-argument` |
| `3` | `digit-argument` |
| `4` | `digit-argument` |
| `5` | `digit-argument` |
| `6` | `digit-argument` |
| `7` | `digit-argument` |
| `8` | `digit-argument` |
| `9` | `digit-argument` |
| `C-u` | `universal-argument-more` |

## C-x e の直後（kmacro-repeat。キー状態のキーマップ）

| キー | コマンド |
|---|---|
| `<repeat-key>` | `call-last-kbd-macro` |

## ミニバッファ（補完の問い。minibuffer-completion。親は minibuffer）

| キー | コマンド |
|---|---|
| `?` | `minibuffer-completion-help` |
| `SPC` | `minibuffer-complete-word` |

## メジャーモード buffer-menu-mode

| キー | コマンド |
|---|---|
| `RET` | `buffer-menu-this-window` |
| `f` | `buffer-menu-this-window` |

## メジャーモード c-mode

| キー | コマンド |
|---|---|
| `C-c C-b` | `c-insert-block` |

## メジャーモード compilation-mode

| キー | コマンド |
|---|---|
| `C-c C-c` | `compile-goto-error` |
| `C-c C-k` | `kill-compilation` |
| `RET` | `compile-goto-error` |
| `n` | `compilation-next-error` |
| `p` | `compilation-previous-error` |

## メジャーモード customize-mode

| キー | コマンド |
|---|---|
| `<backtab>` | `customize-previous` |
| `C-c C-c` | `customize-save` |
| `RET` | `customize-set` |
| `TAB` | `customize-next` |
| `n` | `customize-next` |
| `p` | `customize-previous` |
| `r` | `customize-reset` |
| `s` | `customize-save` |

## メジャーモード dired-mode

| キー | コマンド |
|---|---|
| `<down>` | `dired-next-line` |
| `<up>` | `dired-previous-line` |
| `C` | `dired-do-copy` |
| `C-n` | `dired-next-line` |
| `C-p` | `dired-previous-line` |
| `RET` | `dired-find-file` |
| `SPC` | `dired-next-line` |
| `^` | `dired-up-directory` |
| `d` | `dired-flag-file-deletion` |
| `f` | `dired-find-file` |
| `n` | `dired-next-line` |
| `p` | `dired-previous-line` |
| `s` | `dired-sort-toggle-or-edit` |
| `u` | `dired-unmark` |
| `x` | `dired-do-flagged-delete` |

## メジャーモード doctor-mode

| キー | コマンド |
|---|---|
| `C-c C-c` | `doctor-cancel` |
| `C-c C-k` | `doctor-clear` |
| `C-c C-q` | `doctor-quit` |
| `C-j` | `doctor-newline` |
| `RET` | `doctor-send` |

## メジャーモード markdown-mode

| キー | コマンド |
|---|---|
| `C-c C-c p` | `preview-buffer` |
| `C-c C-l` | `markdown-insert-link` |
| `C-c C-n` | `markdown-next-heading` |
| `C-c C-p` | `markdown-previous-heading` |
| `C-c C-s b` | `markdown-insert-bold` |
| `C-c C-s c` | `markdown-insert-code` |
| `C-c C-s i` | `markdown-insert-italic` |
| `C-c C-s s` | `markdown-insert-strike` |
| `C-c C-x` | `markdown-toggle-checkbox` |
| `RET` | `markdown-enter` |

## メジャーモード occur-mode

| キー | コマンド |
|---|---|
| `C-c C-c` | `occur-mode-goto-occurrence` |
| `RET` | `occur-mode-goto-occurrence` |

## メジャーモード package-menu-mode

| キー | コマンド |
|---|---|
| `?` | `package-menu-describe-package` |
| `RET` | `package-menu-describe-package` |
| `U` | `package-menu-mark-upgrades` |
| `d` | `package-menu-mark-delete` |
| `i` | `package-menu-mark-install` |
| `r` | `revert-buffer` |
| `x` | `package-menu-execute` |

## メジャーモード special-mode

| キー | コマンド |
|---|---|
| `<` | `beginning-of-buffer` |
| `>` | `end-of-buffer` |
| `DEL` | `scroll-down-command` |
| `SPC` | `scroll-up-command` |
| `g` | `revert-buffer` |
| `h` | `describe-mode` |
| `q` | `quit-window` |

## メジャーモード tetris-mode

| キー | コマンド |
|---|---|
| `<down>` | `tetris-down` |
| `<left>` | `tetris-left` |
| `<right>` | `tetris-right` |
| `<up>` | `tetris-rotate` |
| `SPC` | `tetris-hard-drop` |
| `n` | `tetris-new` |
| `p` | `tetris-pause` |
| `q` | `tetris-quit` |
