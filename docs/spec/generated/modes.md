<!-- 生成物: 各実装の登録簿を出す道具で作る。手で直さない -->

# モード

## メジャーモード（21 個）

| 名前 | 親 | 表示名 | 読取専用 | 字下げ | 色付け | プレビュー | ファイル名 | 説明 |
|---|---|---|---|---|---|---|---|---|
| `buffer-menu-mode` | `special-mode` | Buffer Menu |  |  |  |  |  | C-x C-b のバッファの一覧。RET・f でその行のバッファへ、g 作り直す、q 閉じる |
| `c++-mode` | `c-mode` | C++ |  | ✓ | ✓ |  | `\.cc$` `\.cpp$` `\.cxx$` `\.hpp$` `\.hh$` | C++ の編集。 |
| `c-mode` | `prog-mode` | C |  | ✓ | ✓ |  | `\.c$` `\.h$` | C 言語の編集。TAB・RET で字下げ、} で字下げし直す。 |
| `compilation-mode` | `special-mode` | Compilation |  |  | ✓ |  |  | M-x compile の出力。RET・C-c C-c でエラーの場所へ、g で再実行、C-c C-k で止める |
| `completion-list-mode` | `special-mode` | Completion List |  |  |  |  |  | *Completions* |
| `customize-mode` | `special-mode` | Custom |  |  |  |  |  | 設定項目と顔の一覧。RET 変える・C-c C-c 保存・r 既定に戻す |
| `dired-mode` | `special-mode` | Dired |  |  | ✓ |  |  | ファイルの一覧。d 消す印・u 印を外す・x 印のものを消す・C 写す・RET/f 開く・^ 上へ・s 並べ替え・g 読み直し・q 閉じる |
| `doctor-mode` | `text-mode` | Doctor |  |  | ✓ |  |  | LLM とチャットする。RET で送信、C-j で改行 |
| `fundamental-mode` |  | Fundamental |  |  |  |  |  | 特別な扱いの無いモード |
| `grep-mode` | `compilation-mode` | Grep |  |  | ✓ |  |  | M-x grep の結果。RET・C-c C-c で場所へ、n / p で次・前の結果、g でもう一度 |
| `help-mode` | `special-mode` | Help |  |  |  |  |  | *Help*・*Apropos* など |
| `java-mode` | `c-mode` | Java |  | ✓ | ✓ |  | `\.java$` | Java の編集。 |
| `js-mode` | `c-mode` | JavaScript |  | ✓ | ✓ |  | `\.js$` `\.mjs$` `\.cjs$` `\.ts$` `\.tsx$` `\.jsx$` | JavaScript・TypeScript の編集。 |
| `markdown-mode` | `text-mode` | Markdown |  |  | ✓ | ✓ | `\.md$` `\.markdown$` `\.mdown$` `\.mkd$` `\.mdx$` | Markdown の編集。見出し・強調・コード（言語ごとに色付け）・リンク・リスト・表を見た目で出す。C-c C-c p でプレビュー |
| `occur-mode` | `special-mode` | Occur |  |  |  |  |  | occur の結果。RET・C-c C-c でその行の一致の場所へ |
| `package-menu-mode` | `special-mode` | Packages |  |  | ✓ |  |  | パッケージの一覧。RET か ? でその行の説明、g か r で読み直し（revert-buffer）、q で閉じる |
| `prog-mode` | `fundamental-mode` | Prog |  |  |  |  |  | プログラム系のモードの親。prog-mode-hook は子のモードでも走る |
| `special-mode` | `fundamental-mode` | Special | ✓ |  |  |  |  | 読み取り専用の一覧・表示の親。q 閉じる・g 読み直す・SPC / DEL 頁を送る・戻す・< > 先頭・末尾・h モードの説明 |
| `swift-mode` | `c-mode` | Swift |  | ✓ | ✓ |  | `\.swift$` | Swift の編集。 |
| `tetris-mode` | `special-mode` | Tetris |  |  | ✓ |  |  |  |
| `text-mode` | `fundamental-mode` | Text |  |  |  |  | `\.txt$` `\.text$` | 文章の編集の親。M-q で段落を詰め直す。auto-fill-mode で打ちながら折り返せる |

## マイナーモード（4 個）

| 名前 | 表示名 | 全体 | 導出 | 説明 |
|---|---|---|---|---|
| `auto-fill-mode` | Fill |  |  | 打ちながら fill-column の幅で行を折り返す（日本語は文字の境で） |
| `auto-revert-buffer-mode` | ARev |  |  | 読み取り専用の text-mode 派生バッファで、ディスク上のファイルの更新を自動で読み直す |
| `display-line-numbers-mode` |  |  | ✓ | 左の欄に行番号を出す・消す（このバッファ。全部のバッファは設定項目 display-line-numbers） |
| `read-only-mode` |  |  | ✓ | バッファを読み取り専用にする・戻す（C-x C-q） |

## 既定の顔（face）

| 顔 | 見た目 |
|---|---|
| `bold` | `{"bold":true}` |
| `bold-italic` | `{"bold":true,"italic":true}` |
| `builtin` | `{"fg":{"indexed":6}}` |
| `checkbox` | `{"bold":true,"fg":{"named":"green"}}` |
| `checkbox-done` | `{"fg":{"named":"secondary"},"strike":true}` |
| `code` | `{"bg":{"named":"code-bg"},"fg":{"named":"pink"}}` |
| `code-block` | `{"bg":{"named":"code-bg"}}` |
| `comment` | `{"fg":{"indexed":8},"italic":true}` |
| `constant` | `{"fg":{"indexed":3}}` |
| `error` | `{"fg":{"indexed":1}}` |
| `error-location` | `{"fg":{"indexed":4},"underline":true}` |
| `function-name` | `{"fg":{"indexed":4}}` |
| `heading-1` | `{"bold":true,"fg":{"named":"blue"},"underline":true}` |
| `heading-2` | `{"bold":true,"fg":{"named":"purple"}}` |
| `heading-3` | `{"bold":true,"fg":{"named":"teal"}}` |
| `heading-4` | `{"bold":true,"fg":{"named":"indigo"}}` |
| `hi-blue` | `{"bg":"#87cefa","fg":"#000000"}` |
| `hi-green` | `{"bg":"#98fb98","fg":"#000000"}` |
| `hi-pink` | `{"bg":"#ffb6c1","fg":"#000000"}` |
| `hi-yellow` | `{"bg":"#ffff00","fg":"#000000"}` |
| `hr` | `{"fg":{"named":"tertiary"},"strike":true}` |
| `italic` | `{"italic":true}` |
| `keyword` | `{"fg":{"indexed":5}}` |
| `link` | `{"fg":{"named":"link"},"underline":true}` |
| `list-marker` | `{"bold":true,"fg":{"named":"orange"}}` |
| `markup` | `{"fg":{"named":"tertiary"}}` |
| `number` | `{"fg":{"indexed":3}}` |
| `preprocessor` | `{"fg":{"indexed":1}}` |
| `quote` | `{"bg":{"named":"quote-bg"},"fg":{"named":"secondary"},"italic":true}` |
| `strike` | `{"fg":{"named":"secondary"},"strike":true}` |
| `string` | `{"fg":{"indexed":2}}` |
| `table` | `{"fg":{"named":"tertiary"}}` |
| `type` | `{"fg":{"indexed":6}}` |
| `url` | `{"fg":{"named":"secondary"}}` |
| `variable` | `{"fg":{"indexed":4}}` |
| `warning` | `{"bold":true,"fg":{"named":"orange"}}` |

## フック

- `after-change-major-mode-hook`
- `after-save-hook`
- `auto-fill-mode-hook`
- `auto-revert-buffer-mode-hook`
- `buffer-menu-mode-hook`
- `c++-mode-hook`
- `c-mode-hook`
- `compilation-mode-hook`
- `completion-list-mode-hook`
- `customize-mode-hook`
- `dired-mode-hook`
- `display-line-numbers-mode-hook`
- `doctor-mode-hook`
- `find-file-hook`
- `fundamental-mode-hook`
- `grep-mode-hook`
- `help-mode-hook`
- `java-mode-hook`
- `js-mode-hook`
- `markdown-mode-hook`
- `occur-mode-hook`
- `package-menu-mode-hook`
- `prog-mode-hook`
- `read-only-mode-hook`
- `special-mode-hook`
- `swift-mode-hook`
- `tetris-mode-hook`
- `text-mode-hook`
