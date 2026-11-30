# Survival Card の TODO（抜けの確かめ。作り直しの版）

**起動版で実装あり: 0 / 74**（12-01 00:23。起動版には編集のコマンドがまだ無いので、全部 未実装）

- 項目は Mac の同梱の `survival-card.js`（仕様 083963f）の全部。キーは仕様の登録簿の割り当て。`scripts/survival-todo.ps1` が作る（手で直さない）。
- 「実装あり」は、起動版の登録簿でそのコマンドが実装済みになっていること。**キーを押して正しく動くことの確認ではない。**
- 作り直す前のコードで付けた「済」は引き継がない（旧い一覧は `docs/archive/survival-todo-oldcode.md`）。
- 全体の進み具合は `docs/todo.md`（大きい機能の単位）。この一覧は抜けを見つけるためのもの。

## 起動と終了・ファイル

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-x C-c` | `save-buffers-kill-terminal` | 終了する | 未実装 |
| `C-x C-f` | `find-file` | ファイルを開く（ディレクトリなら Dired） | 未実装 |
| `C-x C-s` | `save-buffer` | 保存する | 未実装 |
| `C-x C-w` | `write-file` | 名前を付けて保存する | 未実装 |
| `C-x k` | `kill-buffer` | バッファを閉じる | 未実装 |
| `C-g` | `keyboard-quit` | やめる（ミニバッファ・検索・前置き・マクロの記録） | 未実装 |
| `C-x u` / `C-/` | `undo` | 取り消す | 未実装 |
| `M-x revert-buffer` | `revert-buffer` | ファイルから読み直す | 未実装 |
| `M-x cd` | `cd` | カレントディレクトリを変える | 未実装 |

## 移動

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-l` | `recenter-top-bottom` | 今の行を窓の中央へ | 未実装 |
| `C-x b` | `switch-to-buffer` | バッファを切り替える | 未実装 |
| `M-<` | `beginning-of-buffer` | バッファの先頭へ | 未実装 |
| `M->` | `end-of-buffer` | バッファの末尾へ | 未実装 |
| `M-g M-g` | `goto-line` | 行番号へ飛ぶ | 未実装 |

## 窓

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-x 0` | `delete-window` | 今の窓を閉じる | 未実装 |
| `C-x 1` | `delete-other-windows` | 今の窓だけにする | 未実装 |
| `C-x 2` | `split-window-below` | 上下に分ける | 未実装 |
| `C-x 3` | `split-window-right` | 左右に分ける | 未実装 |
| `C-x o` | `other-window` | 次の窓へ | 未実装 |

## 領域・切り取りと貼り付け

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-SPC` | `set-mark-command` | マークを置く（領域の始まり） | 未実装 |
| `M-h` | `mark-paragraph` | 段落を選ぶ | 未実装 |
| `C-x h` | `mark-whole-buffer` | 全体を選ぶ | 未実装 |
| `C-w` | `kill-region` | 領域を切り取る | 未実装 |
| `M-w` | `kill-ring-save` | 領域を写す | 未実装 |
| `C-k` | `kill-line` | 行末まで切り取る | 未実装 |
| `M-DEL` | `backward-kill-word` | 前の語を切り取る | 未実装 |
| `C-y` | `yank` | 貼る（他のアプリのコピーも） | 未実装 |
| `M-y` | `yank-pop` | 貼ったものを一つ前の切り取りに替える | 未実装 |

## 検索・置換（正規表現は ICU の書き方、置換は $1）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-s` | `isearch-forward` | 前へ探す（もう一度押すと次へ） | 未実装 |
| `C-r` | `isearch-backward` | 後ろへ探す | 未実装 |
| `C-M-s` | `isearch-forward-regexp` | 正規表現で前へ探す | 未実装 |
| `C-M-r` | `isearch-backward-regexp` | 正規表現で後ろへ探す | 未実装 |
| `M-%` | `query-replace` | 確かめながら置き換える（SPC 置換・DEL 飛ばす・! 全部・^ 戻る・RET 終わる） | 未実装 |
| `C-M-%` | `query-replace-regexp` | 正規表現で確かめながら置き換える | 未実装 |

## 補完と履歴（ミニバッファ）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `TAB` | `minibuffer-complete` | コマンド名・ファイル名・バッファ名を補完（M-x では SPC で語ごと、? で一覧） | 未実装 |
| `M-p` / `<up>` | `previous-history-element` | 前に入力したもの（M-n で戻る） | 未実装 |
| `M-/` | `dabbrev-expand` | 前に出てきた語で補う（続けて押すと次） | 未実装 |

## 編集

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-i` | `indent-for-tab-command` | モードの規則で字下げ（RET・} でも） | 未実装 |
| `M-q` | `fill-paragraph` | 段落を詰め直す（fill-column） | 未実装 |
| `C-x r s` | `copy-to-register` | 領域をレジスタへ | 未実装 |
| `C-x r g` | `insert-register` | レジスタから入れる | 未実装 |
| `C-x r SPC` | `point-to-register` | 位置をレジスタへ | 未実装 |
| `C-x r j` | `jump-to-register` | レジスタの位置へ飛ぶ | 未実装 |

## キーボードマクロ（コマンドと引数の列で記録・AI のツールと同じ形）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-x (` | `start-kbd-macro` | 記録を始める（C-u で足す） | 未実装 |
| `C-x )` | `end-kbd-macro` | 記録を終える | 未実装 |
| `C-x e` | `call-last-kbd-macro` | 流す（続けて e で繰り返し、C-u 0 で誤りまで） | 未実装 |
| `M-x describe-kbd-macro` | `describe-kbd-macro` | 中身を見る | 未実装 |
| `M-x name-last-kbd-macro` | `name-last-kbd-macro` | 名前を付けてコマンドにする | 未実装 |

## シェルと端末（nem 独自: 端末の中で Coding agent が動く）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `M-!` | `shell-command` | シェルのコマンド（C-u で挿入、末尾 & で裏で） | 未実装 |
| `M-\|` | `shell-command-on-region` | 領域をコマンドに通す（C-u で置き換え） | 未実装 |
| `M-x terminal` | `terminal` | バッファの中に端末（claude なども動く） | 未実装 |
| `M-x terminal-copy-mode` | `terminal-copy-mode` | 端末でエディタ操作に（移動・検索・コピー） | 未実装 |
| `M-x terminal-char-mode` | `terminal-char-mode` | 端末へ戻る | 未実装 |
| `M-x terminal-interrupt` | `terminal-interrupt` | 端末へ C-c を送る | 未実装 |

## ビルド（今風: プロジェクトの種類から既定のコマンド）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `M-x compile` | `compile` | ビルドする（swift build・cargo build・npm run build など） | 未実装 |
| `C-x ``` | `next-error` | 次のエラーの場所へ | 未実装 |
| `M-g M-p` | `previous-error` | 前のエラーの場所へ | 未実装 |
| `M-x recompile` | `recompile` | *compilation* で g: もう一度 | 未実装 |

## Dired（d 印・u 外す・x 消す〈ゴミ箱へ〉・C 写す・RET 開く・^ 上へ・s 並べ替え・g 読み直し）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-x d` | `dired` | ディレクトリの一覧を開く | 未実装 |

## 文字コード（UTF-8・CP932、改行 LF・CRLF。モードラインの U: S\）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `C-x RET f` | `set-buffer-file-coding-system` | 保存の文字コード・改行を変える（例: cp932-dos） | 未実装 |
| `C-x RET r` | `revert-buffer-with-coding-system` | 文字コードを指定して読み直す | 未実装 |

## 設定とモード

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `M-x customize` | `customize` | 設定画面（⌘, も）。RET 変える・C-c C-c 保存 | 未実装 |
| `M-x set-option` | `set-option` | 設定項目を一つ変える（C-u でこのバッファだけ） | 未実装 |
| `<f1> m` | `describe-mode` | 今のモードの説明 | 未実装 |
| `M-:` | `eval-expression` | JavaScript を評価する（拡張は ~/.nem/init.js） | 未実装 |

## AI（nem 独自）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `M-x llm` | `llm` | 領域を LLM に渡して応答で置き換える | 未実装 |
| `M-x llm-select-provider` | `llm-select-provider` | LLM を選ぶ（Ollama・Anthropic・OpenAI・Gemini・Grok） | 未実装 |
| `M-x siri` | `siri` | 領域を端末内の Apple Intelligence に渡す | 未実装 |

## ヘルプ（C-h は DEL のまま。<f1> がヘルプの前置き）

| キー | コマンド | 説明 | 起動版 |
|---|---|---|---|
| `<f1> <f1>` | `help-for-help` | ヘルプの一覧 | 未実装 |
| `<f1> k` | `describe-key` | キーの説明 | 未実装 |
| `<f1> f` | `describe-command` | コマンドの説明 | 未実装 |
| `<f1> a` | `apropos-command` | 名前・説明でコマンドを探す | 未実装 |
| `<f1> b` | `describe-bindings` | 今効くキーの一覧 | 未実装 |
| `<f1> t` | `help-with-tutorial` | この一覧 | 未実装 |
