<!-- 生成物: 各実装の登録簿を出す道具で作る。手で直さない -->

# コマンドの登録簿（356 個）

列の意味は docs/spec/commands.md。remote: read＝既定で外から呼べる／write＝remote-allow-write のときだけ／never＝外からは呼べない。rec＝キーボードマクロに記録する。int＝対話で引数を集める。

| コマンド | キー | 引数 | 戻り値 | remote | rec | int | 説明 |
|---|---|---|---|---|---|---|---|
| `abort-recursive-edit` | `C-] (recursive-edit)` |  | `null`  | write |  |  | 再帰編集の間だけ。再帰編集を取りやめて、元の操作ごとやめる（C-]） |
| `ai` |  | **task**:string<br>provider:string=null<br>model:string=null<br>preset:string=null | `boolean` 始めたか | write |  | ✓ | AI にやってほしいことを渡し、nem のコマンドをツールとして呼びながら進めてもらう（経過は *AI*。C-g か M-x ai-stop で止める） |
| `ai-status` |  |  | `object` {running, steps, provider, model} | read |  |  | M-x ai の状態を返す |
| `ai-stop` |  |  | `null`  | write |  |  | 走っている M-x ai を止める |
| `apply-patch` |  | **patch**:string<br>buffer:string=null | `string` 当てた塊の説明 | write | ✓ |  | unified diff（@@ -行,数 +行,数 @@ と、行頭が空白・-・+ の行）でバッファを部分ごとに書き換える。行番号は目安で、文脈の行で場所を探す。全部の塊が当たったときだけ書き換える |
| `apropos-command` | `<f1> a` | **pattern**:string | `array` [コマンド名] | write |  | ✓ | 名前か説明に pattern（正規表現）を含むコマンドを *Apropos* に並べる（<f1> a） |
| `auto-fill-mode` |  | arg:integer=null | `null`  | write | ✓ |  | Fill を入り切りする（arg: 1 で入れる、0 で切る、省略で反転）。打ちながら fill-column の幅で行を折り返す（日本語は文字の境で） |
| `backward-char` | `<left>` `C-b` | count:integer=`1` | `null`  | write | ✓ |  | ポイントを count 文字戻す |
| `backward-kill-word` | `M-DEL` | count:integer=`1` | `null`  | write | ✓ |  | 前の count 語を切り取る（負なら後ろの語） |
| `backward-word` | `M-b` | count:integer=`1` | `null`  | write | ✓ |  | count 語戻す |
| `beginning-of-buffer` | `M-<` `< (special-mode)` |  | `null`  | write | ✓ |  | バッファの先頭へ（元の位置にマークを置く） |
| `buffer-info` |  |  | `object` {name, file, modified, size, point, mark, line, column, lines} | read |  |  | いまのバッファの状態を返す |
| `buffer-lines` |  | start:integer=`1`<br>count:integer=`200`<br>buffer:string=null | `string` 「行番号\| 本文」の行と、全体の行数 | read |  |  | バッファの行を行番号（1 始まり）つきで一部だけ返す（大きなファイルを部分ごとに読む） |
| `buffer-list` |  |  | `array` [{name, file, modified, size}] | read |  |  | 開いているバッファの一覧を返す |
| `buffer-menu-mode` |  |  | `null`  | write | ✓ |  | Buffer Menu モードにする。C-x C-b のバッファの一覧。RET・f でその行のバッファへ、g 作り直す、q 閉じる |
| `buffer-menu-this-window` | `RET (buffer-menu-mode)` `f (buffer-menu-mode)` |  | `string` バッファ名 | write | ✓ |  | *Buffer List* のポイントの行のバッファをこの窓に出す（RET・f） |
| `buffer-name` |  |  | `string` 名前 | read |  |  | いまのバッファの名前を返す |
| `buffer-string` |  |  | `string` 全文 | read |  |  | バッファの全文を返す |
| `buffer-substring` |  | **start**:integer<br>**end**:integer | `string` 文字列 | read |  |  | start から end までの文字列を返す |
| `c++-mode` |  |  | `null`  | write | ✓ |  | C++ モードにする。C++ の編集。 |
| `c-insert-block` | `C-c C-b (c-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `c-mode` |  |  | `null`  | write | ✓ |  | C モードにする。C 言語の編集。TAB・RET で字下げ、} で字下げし直す。 |
| `call-command` |  | **name**:string<br>args:object=`{}` | `any` コマンドの戻り値 | write |  |  | 名前 name のコマンドを引数 args で呼び、戻り値を返す（ツールの一覧に無いコマンドを呼ぶとき） |
| `call-last-kbd-macro` | `C-x e` `<repeat-key> (kmacro-repeat)` | count:integer=`1` | `null`  | write |  |  | 最後に記録したマクロを count 回流す（C-x e。続けて e で繰り返す。C-u 0 で誤りが出るまで） |
| `capitalize-word` | `M-c` |  | `null`  | write |  |  | （未実装）未実装 |
| `cd` |  | **directory**:string | `string` 新しいディレクトリ | write | ✓ | ✓ | いまのバッファのカレントディレクトリ（default-directory）を directory にする |
| `clear-minibuffer-history` |  | name:string=null | `null`  | write |  | ✓ | ミニバッファの履歴を消す（name を省くと全部。保存した履歴からも） |
| `comment-dwim` | `M-;` |  | `null`  | write | ✓ |  | 領域か今の行のコメントを付け外す（M-;） |
| `comment-line` | `C-x C-;` | count:integer=`1` | `null`  | write | ✓ |  | 行を行コメントにする・戻す（C-x C-;。領域があれば領域の行。モードのコメントの書き方を使う） |
| `compilation-mode` |  |  | `null`  | write | ✓ |  | Compilation モードにする。M-x compile の出力。RET・C-c C-c でエラーの場所へ、g で再実行、C-c C-k で止める |
| `compilation-next-error` | `n (compilation-mode)` |  | `null`  | write | ✓ |  | *compilation* の中で次のエラーの行へ移る（n） |
| `compilation-previous-error` | `p (compilation-mode)` |  | `null`  | write | ✓ |  | *compilation* の中で前のエラーの行へ移る（p） |
| `compile` |  | command:string=null<br>directory:string=null | `object` {command, directory} | write | ✓ | ✓ | プロジェクトのビルドのコマンドを裏で走らせ、出力を *compilation* に出す（既定はプロジェクトの種類から決める） |
| `compile-goto-error` | `C-c C-c (compilation-mode)` `RET (compilation-mode)` |  | `null`  | write | ✓ |  | *compilation* でポイントの行のエラーの場所へ（RET・C-c C-c） |
| `completing-read-candidates` |  | **kind**:string<br>input:string=`""` | `array` [候補] | read |  |  | 補完の候補を返す（kind: command・buffer・file） |
| `completion-list-mode` |  |  | `null`  | write | ✓ |  | Completion List モードにする。*Completions* |
| `copy-to-register` | `C-x r s` `C-x r x` | **register**:string | `null`  | write | ✓ | ✓ | 領域をレジスタに写す（C-x r s） |
| `create-file` |  | **path**:string<br>**text**:string | `string` 行数 | write | ✓ |  | ファイル path の中身を text にして保存する（新しいファイル・小さなファイルを一度に書く。大きなファイルは apply-patch で部分を） |
| `current-message` |  |  | `string` 文言 | read |  |  | エコー領域の文言を返す |
| `customize` |  |  | `null`  | write |  |  | 設定項目と顔（色）を *Customize* に並べて変える・保存する（M-x customize） |
| `customize-external-tools` |  |  | `null`  | write |  |  | 外部ツール（grep・シェル・端末・compile・組み込みの Web 表示・AI・外からの口）の状態を調べて並べる（g で調べ直す） |
| `customize-group` |  | **group**:string | `null`  | write |  | ✓ | グループの設定項目だけを並べる |
| `customize-mode` |  |  | `null`  | write | ✓ |  | Custom モードにする。設定項目と顔の一覧。RET 変える・C-c C-c 保存・r 既定に戻す |
| `customize-next` | `TAB (customize-mode)` `n (customize-mode)` |  | `null`  | write |  |  | 次の項目へ（n・TAB） |
| `customize-option` |  | **name**:string | `null`  | write |  | ✓ | 設定項目を一つだけ出す |
| `customize-previous` | `<backtab> (customize-mode)` `p (customize-mode)` |  | `null`  | write |  |  | 前の項目へ（p・S-TAB） |
| `customize-refresh` |  |  | `null`  | write |  |  | *Customize* を読み直す（g） |
| `customize-reset` | `r (customize-mode)` |  | `null`  | write |  |  | ポイントの項目を既定に戻す（r） |
| `customize-save` | `C-c C-c (customize-mode)` `s (customize-mode)` |  | `null`  | write |  |  | 変えた値を custom ファイル（状態の置き場の custom.json）に保存する（C-c C-c） |
| `customize-set` | `RET (customize-mode)` |  | `null`  | write |  |  | ポイントの項目の値を変える（真偽値は切り替え。顔は「fg=#c03030 bold」のように） |
| `dabbrev-expand` | `M-/` |  | `null`  | write | ✓ |  | ポイントの前の語を、バッファにある語で補う（M-/。続けて押すと次の候補。近い順: 前 → 後ろ → ほかのバッファ） |
| `delete-backward-char` | `C-h` `DEL` | count:integer=`1` | `null`  | write | ✓ |  | ポイントの前の count 文字を消す |
| `delete-char` | `<deletechar>` `C-d` | count:integer=`1` | `null`  | write | ✓ |  | ポイントの後ろの count 文字を消す（負なら前） |
| `delete-frame` | `C-x 5 0` | frame:integer=null | `null`  | write | ✓ |  | フレームを閉じる（C-x 5 0）。frame を省くといまのフレーム。最後の 1 つは閉じられない（窓の閉じるボタンは最後の 1 つなら save-buffers-kill-terminal を呼ぶ） |
| `delete-kbd-macro` |  | **name**:string | `null`  | write |  | ✓ | 名前を付けたマクロを消す（保存からも） |
| `delete-other-frames` | `C-x 5 1` |  | `null`  | write | ✓ |  | いまのフレームだけを残す（C-x 5 1） |
| `delete-other-windows` | `C-x 1` |  | `null`  | write | ✓ |  | いまの窓だけにする |
| `delete-region` |  | **start**:integer<br>**end**:integer | `string` 消した文字列 | write | ✓ |  | start から end までを消す（kill ring には入れない） |
| `delete-window` | `C-x 0` |  | `null`  | write | ✓ |  | いまの窓を閉じる |
| `describe-bindings` | `<f1> b` |  | `null`  | write |  |  | いまのバッファで効くキーの一覧を *Help* に出す（<f1> b） |
| `describe-coding-system` |  |  | `object` {coding, eol, bom, name} | read |  |  | いまのバッファの文字コード・改行を返す |
| `describe-command` | `<f1> f` `<f1> x` | **name**:string | `string` 説明の文 | read |  | ✓ | コマンドの説明・引数・キーを返す。対話（<f1> x・M-x）では *Help* にも出す（外の口・JS から呼んだときは窓を変えない） |
| `describe-kbd-macro` |  |  | `null`  | write |  |  | 最後のマクロの中身を *Help* に出す（コマンドと引数の列） |
| `describe-key` | `<f1> k` |  | `null`  | write |  |  | キー列に割り当てられたコマンドの説明を *Help* に出す（<f1> k） |
| `describe-key-briefly` | `<f1> c` |  | `null`  | write |  |  | キー列に割り当てられたコマンドの名前をエコー領域に出す（<f1> c） |
| `describe-mode` | `<f1> m` `h (special-mode)` |  | `null`  | write |  |  | いまのバッファのモードの説明とキーを *Help* に出す |
| `describe-option` | `<f1> o` `<f1> v` | **name**:string | `null`  | write |  | ✓ | 設定項目の説明を *Help* に出す |
| `describe-package` | `<f1> P` | **name**:string | `null`  | write | ✓ | ✓ | パッケージの名前・版・由来・状態・理由・要求などを *Help* に出す。同名が 2 つ（built-in と user）あれば両方 |
| `digit-argument` | `M-0` `M-1` `M-2` `M-3` `M-4` `M-5` `M-6` `M-7` `M-8` `M-9` `0 (universal-argument)` `1 (universal-argument)` `2 (universal-argument)` `3 (universal-argument)` `4 (universal-argument)` `5 (universal-argument)` `6 (universal-argument)` `7 (universal-argument)` `8 (universal-argument)` `9 (universal-argument)` | digit:integer=null | `null`  | write |  |  | 前置引数の数字（M-0〜M-9） |
| `dired` | `C-x d` | **directory**:string | `string` バッファ名 | write | ✓ | ✓ | ディレクトリのファイルの一覧を開く（C-x d） |
| `dired-do-copy` | `C (dired-mode)` | **to**:string | `null`  | write | ✓ | ✓ | ポイントの行のファイルを写す（C。行き先がディレクトリならその中へ） |
| `dired-do-flagged-delete` | `x (dired-mode)` | confirm:boolean=`false` | `integer` 消した数 | write | ✓ | ✓ | 消す印のあるファイルを消す（x。確かめてから。既定はゴミ箱へ移す） |
| `dired-find-file` | `RET (dired-mode)` `f (dired-mode)` |  | `null`  | write | ✓ |  | ポイントの行のファイルを開く（ディレクトリなら Dired で）（f・RET） |
| `dired-flag-file-deletion` | `d (dired-mode)` | count:integer=`1` | `null`  | write | ✓ |  | ポイントの行に消す印（D）を付けて次の行へ（d） |
| `dired-list` |  |  | `object` {directory, entries: [{name, dir, size, modified, flagged}]} | read |  |  | Dired の一覧を返す |
| `dired-mode` |  |  | `null`  | write | ✓ |  | Dired モードにする。ファイルの一覧。d 消す印・u 印を外す・x 印のものを消す・C 写す・RET/f 開く・^ 上へ・s 並べ替え・g 読み直し・q 閉じる |
| `dired-next-line` | `<down> (dired-mode)` `C-n (dired-mode)` `SPC (dired-mode)` `n (dired-mode)` | count:integer=`1` | `null`  | write | ✓ |  | 次の行のファイル名へ |
| `dired-other-frame` | `C-x 5 d` | **directory**:string | `string` バッファ名 | write | ✓ | ✓ | Dired を新しいフレームで開く（C-x 5 d） |
| `dired-previous-line` | `<up> (dired-mode)` `C-p (dired-mode)` `p (dired-mode)` | count:integer=`1` | `null`  | write | ✓ |  | 前の行のファイル名へ |
| `dired-sort-toggle-or-edit` | `s (dired-mode)` |  | `null`  | write | ✓ |  | 名前順と日付順（新しい順）を切り替える（s） |
| `dired-unmark` | `u (dired-mode)` | count:integer=`1` | `null`  | write | ✓ |  | ポイントの行の印を外して次の行へ（u） |
| `dired-up-directory` | `^ (dired-mode)` |  | `null`  | write | ✓ |  | 一つ上のディレクトリの Dired へ（^） |
| `display-line-numbers-mode` |  | arg:integer=null | `null`  | write | ✓ |  | display-line-numbers-mode を入り切りする（arg: 1 で入れる、0 で切る、省略で反転）。左の欄に行番号を出す・消す（このバッファ。全部のバッファは設定項目 display-line-numbers） |
| `doctor` |  | args:object=null | `null`  | write | ✓ |  | doctor: LLM とチャットする *doctor* を開く（あれば移る）。新しい会話は doctor-new |
| `doctor-cancel` | `C-c C-c (doctor-mode)` | args:object=null | `null`  | write | ✓ |  | doctor: 送信中の生成を取り消す |
| `doctor-clear` | `C-c C-k (doctor-mode)` | args:object=null | `null`  | write | ✓ |  | doctor: 会話を消して新しく始める |
| `doctor-mode` |  |  | `null`  | write | ✓ |  | Doctor モードにする。LLM とチャットする。RET で送信、C-j で改行 |
| `doctor-new` |  | args:object=null | `null`  | write | ✓ |  | doctor: 会話を消して *doctor* を新しく始める |
| `doctor-newline` | `C-j (doctor-mode)` | args:object=null | `null`  | write | ✓ |  | doctor: 入力欄で改行する（RET は送信） |
| `doctor-quit` | `C-c C-q (doctor-mode)` | args:object=null | `null`  | write | ✓ |  | doctor: 会話を終えて *doctor* を閉じる |
| `doctor-send` | `RET (doctor-mode)` | args:object=null | `null`  | write | ✓ |  | doctor: 入力欄の文を LLM へ送る |
| `downcase-word` | `M-l` |  | `null`  | write |  |  | （未実装）未実装 |
| `drag-region` |  |  | `null`  | write |  |  | 領域の文字を OS のドラッグで外へ出す（領域の中を左ボタンで押して引いたとき。ボタンを離していれば何もしない） |
| `end-kbd-macro` | `C-x )` |  | `integer` 記録したコマンドの数 | write |  |  | キーボードマクロの記録を終える（C-x )） |
| `end-of-buffer` | `M->` `> (special-mode)` |  | `null`  | write | ✓ |  | バッファの末尾へ（元の位置にマークを置く） |
| `erase-buffer` |  |  | `null`  | write | ✓ |  | いまのバッファを空にする |
| `eval-expression` | `M-:` `M-ESC :` | **code**:string | `string` 結果の文字列 | write | ✓ | ✓ | JavaScript の式 code を評価する |
| `exchange-point-and-mark` | `C-x C-x` |  | `null`  | write | ✓ |  | ポイントとマークを入れ替える |
| `execute-extended-command` | `M-x` | **command**:string<br>prefix:integer=null | `null`  | write |  | ✓ | 名前でコマンドを実行する（M-x） |
| `exit-minibuffer` | `C-j (minibuffer)` `C-m (minibuffer)` `RET (minibuffer)` |  | `null`  | write |  |  | ミニバッファの入力を確定する |
| `exit-recursive-edit` | `C-M-c (recursive-edit)` |  | `null`  | write |  |  | 再帰編集の間だけ。再帰編集を終えて、元の操作（query-replace の質問）に戻る（C-M-c） |
| `fill-paragraph` | `M-q` |  | `null`  | write | ✓ |  | 段落を fill-column の幅に詰め直す（M-q。行頭の // や # はそろえる） |
| `find-file` | `C-x C-f` | **path**:string<br>line:integer=null<br>column:integer=null | `string` バッファ名 | write | ✓ | ✓ | ファイルを開いて表示する（無ければ新しいバッファ）。line があればその行（column があればその桁）へ移り、窓の中央に寄せる（OS の「開く」の操作・コマンドラインの +行 もこのコマンドを呼ぶ） |
| `find-file-other-frame` | `C-x 5 C-f` `C-x 5 f` | **path**:string | `string` バッファ名 | write | ✓ | ✓ | ファイルを新しいフレームで開く（C-x 5 f） |
| `forward-char` | `<right>` `C-f` | count:integer=`1` | `null`  | write | ✓ |  | ポイントを count 文字進める |
| `forward-word` | `M-f` | count:integer=`1` | `null`  | write | ✓ |  | count 語進める |
| `frame-list` |  |  | `array` [{id, buffer, windows, selected}] | read |  |  | フレームの一覧を返す |
| `fundamental-mode` |  |  | `null`  | write | ✓ |  | Fundamental モードにする。特別な扱いの無いモード |
| `get-option` |  | **name**:string | `any` 値 | read |  |  | 設定項目の値を返す（いまのバッファでの値） |
| `global-set-key` |  | **key**:string<br>**command**:string | `null`  | write |  |  | 全体のキーマップにキー列を割り当てる |
| `goto-char` |  | **position**:integer | `integer` 移った位置（バッファの範囲に寄せたもの） | write | ✓ | ✓ | 位置 position へ移る |
| `goto-line` | `M-g M-g` `M-g g` | **line**:integer | `integer` 移った位置 | write | ✓ | ✓ | line 行目（1 始まり）の行頭へ移る |
| `grep` |  | pattern:string=null<br>directory:string=null<br>command:string=null<br>limit:integer=`200` | `string\|null` pattern を渡したとき: 結果の行と件数 | write | ✓ | ✓ | ファイルの中を探して結果を *grep* に出す（C-x ` で次の結果へ）。pattern を渡すと待って結果の行（ファイル:行:本文）を返す（AI・MCP 向け） |
| `grep-mode` |  |  | `null`  | write | ✓ |  | Grep モードにする。M-x grep の結果。RET・C-c C-c で場所へ、n / p で次・前の結果、g でもう一度 |
| `help-for-help` | `<f1> <f1>` `<f1> ?` `<help>` |  | `null`  | write |  |  | ヘルプのキーの一覧（<f1> <f1>） |
| `help-mode` |  |  | `null`  | write | ✓ |  | Help モードにする。*Help*・*Apropos* など |
| `help-quit` | `q (isearch-help)` |  | `null`  | write |  |  | ヘルプの画面（isearch-help-for-help）の間だけ。画面を閉じて検索に戻る（isearch-help-map の q） |
| `help-with-tutorial` | `<f1> t` |  | `null`  | write |  |  | nem の基本の操作の一覧（Survival Card と同じ粒度・<f1> t。本格的なチュートリアルは後で） |
| `highlight-lines-matching-regexp` | `M-s h l` | **regexp:string**<br>face:string=null | `string` 強調した正規表現 | write | ✓ |  | 正規表現に合う行を丸ごと顔（既定 hi-yellow）で強調したままにする（バッファごと。unhighlight-regexp で外す）。戻り値は正規表現 |
| `highlight-regexp` | `M-s h r` | **regexp:string**<br>face:string=null | `string` 強調した正規表現 | write | ✓ |  | 正規表現に合う所を顔（既定 hi-yellow）で強調したままにする（バッファごと。unhighlight-regexp で外す）。戻り値は正規表現 |
| `indent-for-tab-command` | `C-i` `TAB` |  | `null`  | write | ✓ |  | モードの規則で行を字下げする（モードに字下げが無ければタブを挿入する） |
| `insert` |  | **text**:string | `integer` 挿入した後の位置 | write | ✓ | ✓ | ポイントに text を挿入し、ポイントをその後ろへ |
| `insert-register` | `C-x r g` `C-x r i` | **register**:string | `null`  | write | ✓ | ✓ | レジスタの文字列をポイントに入れる（C-x r i） |
| `isearch-abort` | `C-g (isearch)` |  | `null`  | write |  |  | 検索中だけ。失敗している部分があれば成功するところまで検索語を削る。成功していれば始めた位置に戻って検索をやめる（Quit。記録しない）（isearch-mode-map の C-g） |
| `isearch-backward` | `C-r` |  | `null`  | write |  |  | インクリメンタル検索（後方）。記録では search-backward になる |
| `isearch-backward-regexp` | `C-M-r` |  | `null`  | write |  |  | 正規表現のインクリメンタル検索（後方・C-M-r）。記録では re-search-backward になる |
| `isearch-beginning-of-buffer` | `M-s M-< (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。バッファの先頭から count 個目の一致へ移る（向きは変えない。負は isearch-end-of-buffer）（isearch-mode-map の M-s M-<） |
| `isearch-cancel` | `M-ESC ESC (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索をやめて、始めた位置に戻る（成功・失敗にかかわらず。Quit。記録しない）（isearch-mode-map の ESC ESC ESC） |
| `isearch-del-char` | `C-M-d (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。検索語の最後の count 文字だけを消して、いまの一致の頭から探し直す（isearch-delete-char と違い、ほかの操作は取り消さない）（isearch-mode-map の C-M-d） |
| `isearch-delete-char` | `DEL (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索語の最後の 1 文字（C-w で足した分は 1 まとまり）を消して、始めた位置から探し直す（isearch-mode-map の DEL） |
| `isearch-describe-bindings` | `<f1> b (isearch)` `<help> b (isearch)` `C-h b (isearch)` |  | `null`  | write |  |  | isearch のキーの割り当ての一覧を *Help* に出す（isearch-help-map の b） |
| `isearch-describe-key` | `<f1> k (isearch)` `<help> k (isearch)` `C-h k (isearch)` |  | `null`  | write |  |  | 次に打つキー（isearch のキーマップで引く）の説明を *Help* に出す（isearch-help-map の k） |
| `isearch-describe-mode` | `<f1> m (isearch)` `<help> m (isearch)` `C-h m (isearch)` |  | `null`  | write |  |  | isearch の説明（isearch-forward のコマンドの説明）を *Help* に出す（isearch-help-map の m） |
| `isearch-edit-string` | `M-e (isearch)` `M-s e (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索語をミニバッファで編集する。RET で、編集した語で検索を続ける（C-g は Quit）（isearch-mode-map の M-e・M-s e） |
| `isearch-end-of-buffer` | `M-s M-> (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。バッファの末尾から数えて count 個目の一致へ移る（向きは変えない。負は isearch-beginning-of-buffer）（isearch-mode-map の M-s M->） |
| `isearch-exit` | `C-m (isearch)` `RET (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索を終える（ポイントは動かさない。マークを置き、結果を search-forward などの形で記録する）（isearch-mode-map の RET） |
| `isearch-forward` | `C-s` |  | `null`  | write |  |  | インクリメンタル検索（前方）。記録では search-forward になる |
| `isearch-forward-regexp` | `C-M-s` |  | `null`  | write |  |  | 正規表現のインクリメンタル検索（前方・C-M-s）。記録では re-search-forward になる |
| `isearch-help-for-help` | `<f1> <f1> (isearch)` `<f1> <help> (isearch)` `<f1> ? (isearch)` `<f1> C-h (isearch)` `<help> <f1> (isearch)` `<help> <help> (isearch)` `<help> ? (isearch)` `<help> C-h (isearch)` `C-h <f1> (isearch)` `C-h <help> (isearch)` `C-h ? (isearch)` `C-h C-h (isearch)` |  | `null`  | write |  |  | isearch のヘルプの一覧を出し、次の 1 打（b・k・m・?・q）を読む。検索は続く（isearch-mode-map の C-h・<f1>・<help>） |
| `isearch-highlight-lines-matching-regexp` | `M-s h l (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索を終え、検索語に合う行を顔（既定 hi-yellow。尋ねる）で強調したままにする（highlight-lines-matching-regexp。isearch-mode-map の M-s h l） |
| `isearch-highlight-regexp` | `M-s h r (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索を終え、検索語に合う所を顔（既定 hi-yellow。尋ねる）で強調したままにする（highlight-regexp。isearch-mode-map の M-s h r） |
| `isearch-occur` | `M-s o (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索を終え、検索語に合う行の一覧を *Occur* に出す（occur。isearch-mode-map の M-s o） |
| `isearch-printing-char` | `C-i (isearch)` `C-j (isearch)` `S-SPC (isearch)` `TAB (isearch)` | text:string=null<br>count:integer=`1` | `null`  | write |  |  | 検索中だけ。文字を検索語の末尾に足し、いまの一致の頭から探し直す。文字キー・SPC・S-SPC・C-j（改行）・TAB（タブ）・IME の確定列が呼ぶ（text 省略で呼んだキーの文字） |
| `isearch-query-replace` | `M-% (isearch)` | delimited:boolean=false<br>backward:boolean=false | `null`  | write |  |  | 検索中だけ。検索を終え、検索語を from にして query-replace を始める（ポイントは一致の頭へ。to を尋ねる）。delimited（C-u）は語の境目に挟まれた一致だけ、backward（M--）は後ろ向きに置換する（isearch-mode-map の M-%） |
| `isearch-query-replace-regexp` | `C-M-% (isearch)` | delimited:boolean=false<br>backward:boolean=false | `null`  | write |  |  | 検索中だけ。検索を終え、検索語を正規表現の from にして query-replace-regexp を始める。delimited・backward は isearch-query-replace と同じ（isearch-mode-map の C-M-%） |
| `isearch-quote-char` | `C-q (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。次の 1 打を字としてそのまま検索語に足す（C-q C-j は改行。8 進数 3 桁までの字コードも読む）。count 回（isearch-mode-map の C-q） |
| `isearch-repeat-backward` | `C-M-r (isearch)` `C-r (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。前の一致へ戻る（向きを替えたときは同じ一致から逆向き）。count 回、負は逆向き（isearch-mode-map の C-r・C-M-r） |
| `isearch-repeat-forward` | `C-M-s (isearch)` `C-s (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。次の一致へ進む（向きを替えたときは同じ一致から逆向き）。検索語が空なら前回の語。失敗した後にもう一度で先頭から回り込む。count 回、負は逆向き（isearch-mode-map の C-s・C-M-s） |
| `isearch-ring-advance` | `M-n (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索の履歴の次の語にして、ミニバッファで編集する（RET で検索を続ける）（isearch-mode-map の M-n） |
| `isearch-ring-retreat` | `M-p (isearch)` |  | `null`  | write |  |  | 検索中だけ。検索の履歴の前の語にして、ミニバッファで編集する（RET で検索を続ける）（isearch-mode-map の M-p） |
| `isearch-toggle-case-fold` | `M-c (isearch)` `M-s c (isearch)` |  | `null`  | write |  |  | 検索の大小の区別を切り替える（検索語から決める既定 → 区別する・しないを強制）。検索中でなければ検索を始める（isearch-mode-map の M-c・M-s c） |
| `isearch-toggle-char-fold` | `M-s ' (isearch)` |  | `null`  | write |  |  | 文字の折り畳みの検索（e が é・è にも、' が ’ にも一致）を切り替える。正規表現の検索は切れる。検索中でなければ検索を始める（isearch-mode-map の M-s '） |
| `isearch-toggle-input-method` | `C-\ (isearch)` |  | `null`  | write |  |  | 検索中だけ。入力法（OS の入力ソース。IME の開閉）を切り替えて検索を続ける（isearch-mode-map の C-\） |
| `isearch-toggle-invisible` | `M-s i (isearch)` |  | `null`  | write |  |  | 見えない文字も検索するかを切り替える（nem に見えない文字の属性は無いので、結果は変わらない）。検索中でなければ検索を始める（isearch-mode-map の M-s i） |
| `isearch-toggle-lax-whitespace` | `M-s SPC (isearch)` |  | `null`  | write |  |  | 空白をゆるく照合する（検索語の空白の連なりが、空白・タブ・改行の連なりに一致）かを切り替える。検索中でなければ検索を始める（isearch-mode-map の M-s SPC） |
| `isearch-toggle-regexp` | `M-r (isearch)` `M-s r (isearch)` |  | `null`  | write |  |  | 正規表現の検索と文字列の検索を切り替える。検索中でなければ検索を始める（isearch-mode-map の M-r・M-s r） |
| `isearch-toggle-specified-input-method` | `C-^ (isearch)` |  | `null`  | write |  |  | 検索中だけ。入力法（OS の入力ソース）を名前で選んで有効にし、検索を続ける（isearch-mode-map の C-^） |
| `isearch-toggle-symbol` | `M-s _ (isearch)` |  | `null`  | write |  |  | 記号の検索（前後が語の字でない一致だけ）を切り替える。正規表現の検索は切れる。検索中でなければ検索を始める（isearch-mode-map の M-s _） |
| `isearch-toggle-word` | `M-s w (isearch)` |  | `null`  | write |  |  | 語の検索（語の並びを、間の非語を無視して語の境目で探す）を切り替える。正規表現の検索は切れる。検索中でなければ検索を始める（isearch-mode-map の M-s w） |
| `isearch-yank-char` | `C-M-y (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。ポイントの文字を検索語へ足す。count 文字（isearch-mode-map の C-M-y） |
| `isearch-yank-from-kill-ring` |  |  | `null`  | write |  |  | 検索中だけ。検索を一時やめ、キルリングの 1 つをミニバッファで選んで検索語の末尾に足す（RET の既定は先頭。C-g は Quit）（C-u M-y からも呼ばれる。Emacs の isearch-yank-from-kill-ring） |
| `isearch-yank-kill` | `C-y (isearch)` |  | `null`  | write |  |  | 検索語の末尾に、キルリングの先頭（直近に切り取った・コピーした文字列）を足す。検索中でなければ、文字列の前向きの検索を始める（isearch-mode-map の C-y） |
| `isearch-yank-line` | `M-s C-e (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。ポイントから行末までを検索語へ足す（行末にいれば次の行の末尾まで）。count 行分（isearch-mode-map の M-s C-e） |
| `isearch-yank-pop` |  |  | `null`  | write |  |  | 検索中だけ。直前が isearch-yank-kill・isearch-yank-pop・isearch-yank-pop-only なら足した分を取り消してひとつ前の kill を足す。そうでなければ isearch-yank-from-kill-ring（Emacs の isearch-yank-pop） |
| `isearch-yank-pop-only` | `M-y (isearch)` | count:integer=1 | `null`  | write |  |  | 検索中だけ。直前に isearch-yank-kill で足した文字列を取り消し、ひとつ前に切り取った文字列を足す。直前がそうでなければ isearch-yank-kill と同じ。C-u M-y（count が 4）は isearch-yank-from-kill-ring と同じ（isearch-mode-map の M-y） |
| `isearch-yank-symbol-or-char` | `C-M-w (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。ポイントの記号（語と同じ範囲。nem の語の定義は _ を含む）か 1 文字を検索語へ足す。count 個分（isearch-mode-map の C-M-w） |
| `isearch-yank-until-char` | `C-M-z (isearch)` | char:string=null<br>count:integer=`1` | `null`  | write |  |  | 検索中だけ。ポイントから、次の char（count 個目）の手前までを検索語へ足す。char を省くと次の 1 打を読む（isearch-mode-map の C-M-z） |
| `isearch-yank-word-or-char` | `C-w (isearch)` | count:integer=`1` | `null`  | write |  |  | 検索中だけ。ポイントの語（語でなければ 1 文字）を検索語の末尾に足す。count 個分（isearch-mode-map の C-w。Emacs の isearch-yank-word-or-char と同じ） |
| `java-mode` |  |  | `null`  | write | ✓ |  | Java モードにする。Java の編集。 |
| `js-mode` |  |  | `null`  | write | ✓ |  | JavaScript モードにする。JavaScript・TypeScript の編集。 |
| `jump-to-register` | `C-x r j` | **register**:string | `null`  | write | ✓ | ✓ | レジスタに覚えた位置へ飛ぶ（C-x r j） |
| `kbd-macro-contents` |  | name:string=null | `array` [{name, args}] | read |  |  | 最後のマクロ（または name のマクロ）の中身を返す。AI のツールコールと同じ形 |
| `keyboard-escape-quit` | `M-ESC ESC` |  | `null`  | write |  |  | いまの「状態」を抜ける（ESC ESC ESC）: ミニバッファを閉じる・領域の強調をやめる・ほかの窓を閉じる、のどれか一つ（Emacs と同じ順） |
| `keyboard-quit` | `C-] (supersession-threat)` `C-] (y-or-n-p)` `C-g` `C-g (minibuffer)` `C-g (supersession-threat)` `C-g (y-or-n-p)` |  | `null`  | write |  |  | いまの操作をやめる |
| `kill-buffer` | `C-x k` | name:string=null | `null`  | write | ✓ | ✓ | バッファを閉じる（省略でいまのバッファ） |
| `kill-compilation` | `C-c C-k (compilation-mode)` |  | `null`  | write | ✓ |  | 走っているコンパイルを止める（C-c C-k） |
| `kill-line` | `C-k` | count:integer=null | `null`  | write | ✓ |  | 行末まで切り取る（行末なら改行を）。count を与えると count 行を改行ごと |
| `kill-region` | `C-w` |  | `null`  | write | ✓ |  | 領域を切り取る |
| `kill-ring-save` | `M-w` |  | `null`  | write | ✓ |  | 領域をコピーする |
| `kill-word` | `M-d` | count:integer=`1` | `null`  | write | ✓ |  | count 語を切り取る（負なら前の語） |
| `kmacro-end-or-call-macro` | `<f4>` | count:integer=`1` | `null`  | write |  |  | 記録中なら終え、そうでなければ最後のマクロを流す（F4） |
| `kmacro-start-or-end` | `<f3>` |  | `null`  | write |  |  | 記録していなければ始め、記録中なら終える（F3・F4 の口） |
| `list-buffers` | `C-x C-b` |  | `null`  | write | ✓ |  | バッファの一覧を *Buffer List* に出す（RET・f でその行のバッファへ） |
| `list-kbd-macros` |  |  | `object` {名前: [{name, args}]} | write |  |  | 名前を付けたマクロの一覧を返す（*Help* にも出す） |
| `list-options` |  |  | `array` [{name, type, value, default, doc, scope, group, local}] | read |  |  | 設定項目の一覧を返す |
| `list-packages` |  | args:object=null | `null`  | write | ✓ |  | パッケージの一覧 *Packages* を開く（読み込んだ built-in package と user package・状態・説明） |
| `llm` |  | provider:string=null | `null`  | write | ✓ |  | 領域を LLM に渡し、応答で置き換える。provider を省くと選んでいる提供元（llm.provider） |
| `llm-list-models` |  |  | `null`  | write | ✓ |  | 選んでいる LLM のモデル一覧をバッファに出す |
| `llm-select-provider` |  | **provider**:string<br>model:string=null | `string` 提供元とモデルの表示 | write |  | ✓ | M-x llm・M-x ai で使う LLM の提供元を選び、続けてモデルを選ぶ（どちらも TAB で補完） |
| `llm-set-api-key` |  |  | `null`  | never | ✓ |  | API キーを OS の秘密情報の保管庫に保存する（提供元は TAB で補完） |
| `llm-set-model` |  | **model**:string | `string` 提供元とモデルの表示 | write |  | ✓ | 選んでいる LLM のモデルを変える（提供元にあるモデルを TAB で補完） |
| `load-file` |  | **path**:string | `string` ok | write | ✓ | ✓ | JavaScript のファイルを nem に読み込む（user package。誤りがあれば投げる） |
| `local-set-key` |  | **key**:string<br>**command**:string | `null`  | write |  |  | いまのメジャーモードのキーマップにキー列を割り当てる |
| `make-frame` | `C-x 5 2` |  | `integer` フレームの数 | write | ✓ |  | 新しいフレーム（OS の窓）を作り、いまのバッファを出す（C-x 5 2） |
| `mark-paragraph` | `M-h` |  | `null`  | write | ✓ |  | 段落を領域にする（M-h） |
| `mark-whole-buffer` | `C-x h` |  | `null`  | write | ✓ |  | バッファ全体を領域にする |
| `markdown-enter` | `RET (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-insert-bold` | `C-c C-s b (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-insert-code` | `C-c C-s c (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-insert-italic` | `C-c C-s i (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-insert-link` | `C-c C-l (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-insert-strike` | `C-c C-s s (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-mode` |  |  | `null`  | write | ✓ |  | Markdown モードにする。Markdown の編集。見出し・強調・コード（言語ごとに色付け）・リンク・リスト・表を見た目で出す。C-c C-c p でプレビュー |
| `markdown-next-heading` | `C-c C-n (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-previous-heading` | `C-c C-p (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `markdown-toggle-checkbox` | `C-c C-x (markdown-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `message` |  | **text**:string | `null`  | write |  |  | エコー領域に text を出す（前の文言を置き換える）。nem.message の本体 |
| `minibuffer-complete` | `TAB (minibuffer)` |  | `null`  | write |  |  | ミニバッファの入力を候補の共通の頭まで補完する。伸ばせなければ候補の一覧を出す（TAB） |
| `minibuffer-complete-word` | `SPC (minibuffer)` `SPC (minibuffer-completion)` |  | `null`  | write |  |  | ミニバッファの入力を次の語の区切りまで補完する（SPC。補完の無いところでは空白を入れる） |
| `minibuffer-completion-help` | `? (minibuffer-completion)` |  | `null`  | write |  |  | ミニバッファの入力に合う候補の一覧を *Completions* に出す（?） |
| `minibuffer-history` |  | name:string=`"minibuffer"` | `array` [入力]（古い順） | read |  |  | ミニバッファの履歴を返す（name: command・file・buffer・minibuffer など） |
| `mode-info` |  |  | `object` {major, lighter, minor: [名前]} | read |  |  | いまのバッファのモードを返す |
| `mouse-drag-and-drop-region` |  | window:integer=null<br>**position**:integer | `integer\|null` 動かした後の領域の頭の位置（動かさなかったとき null） | write |  |  | 選んだ範囲（領域）の文字を位置 position へ動かす（マウスの範囲の引きずり。設定項目 mouse-drag-and-drop-region が真のとき、範囲の中を押して引いて離すと <drag-mouse-1> の mouse-set-region がこれを呼ぶ。Emacs の mouse-drag-and-drop-region）。範囲が無い・position が範囲の中なら何もしない |
| `mouse-drag-region` | `<double-down-mouse-1>` `<down-mouse-1>` `<triple-down-mouse-1>` | window:integer=null<br>**position**:integer<br>click-count:integer=`1` | `integer\|null` 移った位置（ミニバッファが開いていないのにミニバッファの窓を指したときは null） | write |  |  | マウスで押した（<down-mouse-1>）: 窓を選び、ポイントを押した位置に置き、マークを外す。click-count が 2 なら押した所の語（forward-word と同じ語の定義）、3 なら行（改行を含む）を領域にする。ミニバッファの入力を押したら、そこにポイントを置いてミニバッファを選ぶ。事象の窓・位置・押した回数は呼び出しの文脈から引数に解決して呼ぶ（記録しない。外の口からは window・position を明示して呼べる） |
| `mouse-select-window` | `<down-mouse-2>` `<down-mouse-3>` `<mode-line> <double-down-mouse-1>` `<mode-line> <down-mouse-1>` `<mode-line> <down-mouse-2>` `<mode-line> <down-mouse-3>` | window:integer=null | `null`  | write |  |  | マウスで窓を選ぶだけ（モードラインの押下・左でないボタンの押下）。ミニバッファが開いていればそこから出る。ミニバッファの窓（window が 0）は何もしない（記録しない） |
| `mouse-set-point` | `<mouse-1>` | window:integer=null<br>**position**:integer | `integer\|null` 移った位置（何もしなかったときは null） | write |  |  | マウスのクリック（動かずに離した <mouse-1>）: 窓を選び、ポイントをその位置に置く。ミニバッファの入力ならそこへ置く。ミニバッファを選んでいる間にほかの窓の位置を指しても何もしない（記録しない） |
| `mouse-set-region` | `<drag-motion-mouse-1>` `<drag-mouse-1>` | window:integer=null<br>**start**:integer<br>**position**:integer | `integer\|null` 移った位置（何もしなかったときは null） | write |  |  | マウスのドラッグ（押したまま動いた <drag-motion-mouse-1>・動いてから離した <drag-mouse-1>）: 引き始めの位置 start から今の位置 position までを領域にする（マークを start に置いて有効にし、ポイントを position へ）。選んでいる窓の中だけ。start と position が同じなら何もしない（記録しない） |
| `move-beginning-of-line` | `<home>` `C-a` |  | `null`  | write | ✓ |  | 行頭へ |
| `move-end-of-line` | `<end>` `C-e` |  | `null`  | write | ✓ |  | 行末へ |
| `mwheel-scroll` | `<wheel-down>` `<wheel-left>` `<wheel-right>` `<wheel-up>` `S-<wheel-down>` `S-<wheel-up>` | window:integer=null<br>rows:integer=null<br>columns:integer=null | `null`  | write |  |  | マウスのホイールで窓を動かす（窓は選ばない）。rows は表示行の数（負は前・上へ。ポイントは窓の中へ寄せる。display.md §8）、columns は桁の数（負は左へ。手の横スクロール。折り返す表示では動かない）。columns があれば横、無ければ縦（rows は省略で 3）。横のホイールと Shift+ホイールは columns（記録しない） |
| `name-last-kbd-macro` |  | **name**:string | `null`  | write |  | ✓ | 最後のマクロに名前を付けてコマンドにする（M-x で呼べ、AI のツールにもなる） |
| `negative-argument` | `M--` `- (universal-argument)` |  | `null`  | write |  |  | 前置引数を負にする（M--） |
| `newline` | `C-j` `C-m` `RET` `S-RET` | count:integer=`1` | `null`  | write | ✓ |  | 改行を count 個挿入する |
| `next-error` | `C-x `` `M-g M-n` `M-g n` | count:integer=`1` | `null`  | write | ✓ |  | 次のエラーの場所へ（C-x `・M-g n） |
| `next-history-element` | `<down> (minibuffer)` `M-n (minibuffer)` |  | `null`  | write |  |  | ミニバッファに履歴の一つ後の入力を出す（M-n・↓） |
| `next-line` | `<down>` `C-n` | count:integer=`1` | `null`  | write | ✓ |  | count 行下へ（桁を保つ） |
| `occur` | `M-s o` | **regexp:string**<br>nlines:integer=null | `integer` 一致の数 | write | ✓ |  | 正規表現に合う行を *Occur* に一覧する（行番号つき。RET・C-c C-c でその場所へ）。nlines で前後の行も添える。合う行が無ければ何も作らない。戻り値は一致の数 |
| `occur-mode` |  |  | `null`  | write | ✓ |  | Occur モードにする。occur の結果。RET・C-c C-c でその行の一致の場所へ |
| `occur-mode-goto-occurrence` | `C-c C-c (occur-mode)` `RET (occur-mode)` |  | `null`  | write | ✓ |  | *Occur* の、カーソルの行の一致の場所へ移る（別の窓に元のバッファを出す）（occur-mode の RET・C-c C-c） |
| `open-line` | `C-o` | count:integer=`1` | `null`  | write | ✓ |  | ポイントの後ろに改行を count 個入れる（ポイントは動かない） |
| `other-frame` | `C-x 5 o` | count:integer=`1` | `null`  | write | ✓ |  | count 個先のフレームへ（C-x 5 o） |
| `other-window` | `C-x o` | count:integer=`1` | `null`  | write | ✓ |  | count 個先の窓を選ぶ |
| `package-describe` |  | args:object=null | `null`  | write | ✓ |  | package-describe: 名前のパッケージを *Help* に説明する（M-x describe-package の表示） |
| `package-menu-describe-package` | `? (package-menu-mode)` `RET (package-menu-mode)` | args:object=null | `null`  | write | ✓ |  | package-menu: ポイントの行のパッケージを説明する |
| `package-menu-execute` | `x (package-menu-mode)` |  | `null`  | write |  |  | （未実装）未実装（パッケージ管理は予約）: 印の付いた操作を実行する（x） |
| `package-menu-mark-delete` | `d (package-menu-mode)` |  | `null`  | write |  |  | （未実装）未実装（パッケージ管理は予約）: 削除の印を付ける（d） |
| `package-menu-mark-install` | `i (package-menu-mode)` |  | `null`  | write |  |  | （未実装）未実装（パッケージ管理は予約）: インストールの印を付ける（i） |
| `package-menu-mark-upgrades` | `U (package-menu-mode)` |  | `null`  | write |  |  | （未実装）未実装（パッケージ管理は予約）: 更新できるものに印を付ける（U） |
| `package-menu-mode` |  |  | `null`  | write | ✓ |  | Packages モードにする。パッケージの一覧。RET か ? でその行の説明、g か r で読み直し（revert-buffer）、q で閉じる |
| `package-user-directory` |  |  | `string` user-scripts-directory を絶対パスにした文字列 | write | ✓ |  | user package の置き場（user-scripts-directory を絶対パスにした物）を返す。フォルダは作らない |
| `point` |  |  | `integer` 0 始まりの文字位置 | read |  |  | ポイントの位置を返す |
| `point-to-register` | `C-x r SPC` | **register**:string | `null`  | write | ✓ | ✓ | ポイントの位置をレジスタに覚える（C-x r SPC） |
| `preview-buffer` | `C-c C-c p (markdown-mode)` |  | `boolean` プレビューできたか | write |  |  | バッファのプレビューを別の窓に出す（Markdown など。打つと追従する） |
| `previous-error` | `M-g M-p` `M-g p` | count:integer=`1` | `null`  | write | ✓ |  | 前のエラーの場所へ（M-g p） |
| `previous-history-element` | `<up> (minibuffer)` `M-p (minibuffer)` |  | `null`  | write |  |  | ミニバッファに履歴の一つ前の入力を出す（M-p・↑） |
| `previous-line` | `<up>` `C-p` | count:integer=`1` | `null`  | write | ✓ |  | count 行上へ（桁を保つ） |
| `prog-mode` |  |  | `null`  | write | ✓ |  | Prog モードにする。プログラム系のモードの親。prog-mode-hook は子のモードでも走る |
| `project-info` |  |  | `object\|null` {root, type, command} か null | read |  |  | 今のディレクトリのプロジェクト（根・種類・既定のコマンド）を返す |
| `pwd` |  |  | `string` ディレクトリ | read |  |  | いまのバッファのカレントディレクトリを示す |
| `query-replace` | `M-%` | **from**:string<br>**to**:string<br>answers:string=null<br>edits:array=null<br>delimited:boolean=false<br>backward:boolean=false | `integer` 置き換えた数 | write |  | ✓ | 一致を一つずつ確かめながら置き換える（M-%。領域があれば領域の中だけ。C-u は語の境目に挟まれた一致だけ、M-- は後ろ向き） |
| `query-replace-act` | `SPC (query-replace)` `Y (query-replace)` `y (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。この一致を置換して次へ（SPC・y・Y。query-replace-map の act） |
| `query-replace-act-and-exit` | `. (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。置換して終わる（.。query-replace-map の act-and-exit） |
| `query-replace-act-and-show` | `, (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。置換して、その一致に留まる（,。query-replace-map の act-and-show） |
| `query-replace-automatic` | `! (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。残りを全部置換する（!。query-replace-map の automatic） |
| `query-replace-backup` | `^ (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。1 つ前の一致へ戻る（^。query-replace-map の backup） |
| `query-replace-continue` |  | **answers**:string<br>edits:array=null | `integer` 置き換えた数 | write |  |  | 再帰編集（C-r・C-w）の途中で止まった query-replace の続き（マクロの記録・再生用。answers の r・w で止まった置換を、再帰編集の中のコマンドの後に続ける） |
| `query-replace-delete-and-edit` | `C-w (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。この一致を消して再帰編集に入る（C-M-c で質問に戻る。書いた物が置換になる）（C-w。query-replace-map の delete-and-edit） |
| `query-replace-diff` | `d (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。これからの置換を diff の形で *Diff* に出す（置換はしない）（d。query-replace-map の diff） |
| `query-replace-edit` | `C-r (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。再帰編集に入る（バッファを自由に編集できる。C-M-c で質問に戻り、C-] で質問ごとやめる）（C-r。query-replace-map の edit） |
| `query-replace-edit-replacement` | `e (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。置換する文字列をミニバッファで編集し、この一致をそれで置換して次へ（e。以降もその文字列。query-replace-map の edit-replacement） |
| `query-replace-edit-replacement-exact-case` | `E (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。query-replace-edit-replacement と同じ（nem に大小の置き換え case-replace は無い。E。query-replace-map の edit-replacement-exact-case） |
| `query-replace-exit` | `C-m (query-replace)` `RET (query-replace)` `q (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。終わる（変更は残す。RET・q。query-replace-map の exit） |
| `query-replace-help` | `<f1> (query-replace)` `? (query-replace)` `C-h (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。答えの一覧をエコーに出す（?・C-h・<f1>。query-replace-map の help） |
| `query-replace-quit` | `C-] (query-replace)` `C-g (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。やめる（Quit。C-g・C-]。query-replace-map の quit） |
| `query-replace-recenter` | `C-l (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。いまの行を窓の中央・上・下へ（recenter-top-bottom。C-l。query-replace-map の recenter） |
| `query-replace-regexp` | `C-M-%` | **from**:string<br>**to**:string<br>answers:string=null<br>edits:array=null<br>delimited:boolean=false<br>backward:boolean=false | `integer` 置き換えた数 | write |  | ✓ | 正規表現の一致を一つずつ確かめながら置き換える（C-M-%。C-u は語の境目に挟まれた一致だけ、M-- は後ろ向き） |
| `query-replace-scroll-down` | `<prior> (query-replace)` `M-v (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。窓を 1 画面分戻す（M-v・<prior>。query-replace-map の scroll-down） |
| `query-replace-scroll-other-window` | `C-M-v (query-replace)` `M-<next> (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。ほかの窓を 1 画面分進める（C-M-v・M-<next>。query-replace-map の scroll-other-window） |
| `query-replace-scroll-other-window-down` | `C-M-S-v (query-replace)` `M-<prior> (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。ほかの窓を 1 画面分戻す（C-M-S-v・M-<prior>。query-replace-map の scroll-other-window-down） |
| `query-replace-scroll-up` | `<next> (query-replace)` `C-v (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。窓を 1 画面分進める（C-v・<next>。query-replace-map の scroll-up） |
| `query-replace-skip` | `DEL (query-replace)` `N (query-replace)` `n (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。置換せず次へ（DEL・n・N。query-replace-map の skip） |
| `query-replace-undo` | `u (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。直前の置換を取り消して、その一致をもう一度尋ねる（u。query-replace-map の undo） |
| `query-replace-undo-all` | `U (query-replace)` |  | `null`  | write |  |  | query-replace の質問の途中だけ。これまでの置換を全部取り消す（U。query-replace-map の undo-all） |
| `quit-window` | `q (special-mode)` |  | `null`  | write | ✓ |  | この窓から今のバッファを外し、前のバッファを出す（q） |
| `re-search-backward` |  | **regexp**:string<br>count:integer=`1` | `integer` 移った位置 | write | ✓ | ✓ | ポイントから前へ正規表現 regexp を探し、count 個目の一致の頭へ移る |
| `re-search-forward` |  | **regexp**:string<br>count:integer=`1` | `integer` 移った位置 | write | ✓ | ✓ | ポイントから後ろへ正規表現 regexp を探し、count 個目の一致の後ろへ移る |
| `read-only-mode` | `C-x C-q` | arg:integer=null | `null`  | write | ✓ |  | read-only-mode を入り切りする（arg: 1 で入れる、0 で切る、省略で反転）。バッファを読み取り専用にする・戻す（C-x C-q） |
| `recenter-top-bottom` | `C-l` |  | `null`  | write | ✓ |  | ポイントの行を窓の中央に |
| `recompile` |  |  | `null`  | write | ✓ |  | 最後のコンパイルをもう一度（*compilation* で g） |
| `redo` |  |  | `null`  | write |  |  | （未実装）未実装 |
| `region` |  |  | `object\|null` {start, end, text, active} か null | read |  |  | 領域を返す（マークが無ければ null。active は強調されている＝使ってよい領域か） |
| `replace-text` |  | **old**:string<br>**new**:string<br>all:boolean=`false`<br>buffer:string=null | `string` 置き換えた数と行 | write | ✓ |  | 文字列 old をちょうど 1 か所だけ new に置き換える（小さな修正。0 か所・複数なら書き換えずに行番号を返す。all が真なら全部） |
| `revert-buffer` | `g (special-mode)` `r (package-menu-mode)` |  | `null`  | write | ✓ |  | ファイルの内容で読み直す（編集は捨てる。Dired では一覧を読み直す・g） |
| `revert-buffer-with-coding-system` | `C-x RET r` | coding:string=null | `null`  | write | ✓ | ✓ | ファイルを文字コードを指定して読み直す（C-x RET r。省略なら判定し直す） |
| `save-buffer` | `C-x C-s` | path:string=null | `null`  | write | ✓ | ✓ | バッファを保存する。ファイルが無ければ path に |
| `save-buffers-kill-terminal` | `C-x C-c` |  | `null`  | never |  |  | 終了する（未保存があれば確かめる） |
| `save-options` |  |  | `string` 保存したパス | write | ✓ |  | 設定（全体の値のうち既定と違うもの）を custom ファイル（状態の置き場の custom.json）に保存する |
| `scroll-down-command` | `<prior>` `M-v` `DEL (special-mode)` | lines:integer=null | `null`  | write | ✓ | ✓ | 上へスクロールする（M-v） |
| `scroll-left` | `C-x <` | columns:integer=null | `null`  | write | ✓ | ✓ | 表示を左へ送り、右の方を見る（C-x <。横スクロールの表示か表の中で） |
| `scroll-right` | `C-x >` | columns:integer=null | `null`  | write | ✓ | ✓ | 表示を右へ送り、左の方を見る（C-x >。横スクロールの表示か表の中で） |
| `scroll-up-command` | `<next>` `C-v` `SPC (special-mode)` | lines:integer=null | `null`  | write | ✓ | ✓ | 下へスクロールする（C-v） |
| `search-backward` |  | **string**:string<br>count:integer=`1` | `integer` 移った位置 | write | ✓ | ✓ | ポイントから前へ string を探し、count 個目の一致の頭へ移る |
| `search-forward` |  | **string**:string<br>count:integer=`1` | `integer` 移った位置 | write | ✓ | ✓ | ポイントから後ろへ string を探し、count 個目の一致の後ろへ移る |
| `search-lines` |  | **regexp**:string<br>limit:integer=`100`<br>buffer:string=null | `string` 「行番号\| 本文」の行 | read |  |  | 正規表現（ICU）に合う行を行番号つきで返す（大きなファイルの中で場所を探す。Emacs の occur） |
| `self-insert-command` |  | **text**:string<br>count:integer=`1` | `null`  | write | ✓ |  | 打った文字 text を count 回挿入する |
| `set-buffer-file-coding-system` | `C-x RET f` | coding:string=null<br>eol:string=null | `null`  | write | ✓ | ✓ | 保存するときの文字コード・改行を変える（C-x RET f。例: cp932-dos・utf-8-with-signature-unix で BOM 付き） |
| `set-buffer-modified-p` |  | **flag**:boolean | `boolean` 設定した flag | write |  |  | いまのバッファの変更の印を flag にする（true で変更あり・false で変更なし）。戻り値は flag。Emacs の set-buffer-modified-p |
| `set-buffer-text` |  | **name**:string<br>**text**:string | `null`  | write |  |  | 名前 name のバッファの中身を text で丸ごと置き換える（無ければ作る。いまのバッファ・窓・ポイントの選択は変えない。読み取り専用でも書く。書いた後の変更の印は、ファイルを訪れているバッファは変更あり・ファイルの無い特殊なバッファは変更なし）。nem.setBufferText の本体 |
| `set-mark` |  | **position**:integer | `null`  | write | ✓ |  | 位置 position にマークを置き、領域を有効にする |
| `set-mark-command` | `C-@` `C-SPC` | arg:integer=null | `null`  | write | ✓ |  | ポイントにマークを置き、領域を有効にする（前に置いたマークは mark ring に積む）。前置引数（C-u）があれば、マークを置かずにマークへ戻り mark ring を 1 つ戻す（pop-to-mark-command） |
| `set-option` |  | **name**:string<br>**value**:any<br>local:boolean=`false` | `null`  | write | ✓ | ✓ | 設定項目 name に value を設定する（local: いまのバッファにだけ） |
| `share-region` |  |  | `null`  | write |  |  | 選んでいる窓の領域（C-SPC で選んだ範囲）を OS の共有の画面へ送る（メニューの共有）。範囲が無ければ「共有する範囲がありません」と出す |
| `shell` |  |  | `string` バッファ名 | write | ✓ |  | バッファの中でシェルを開く（M-x terminal と同じ。行単位の shell-mode は保留） |
| `shell-command` | `M-!` | **command**:string<br>insert:boolean=`false` | `object\|string` {status, output, timedOut}（& のときは端末のバッファ名） | write | ✓ | ✓ | シェルのコマンドを走らせて出力を見せる（M-!。insert が真ならポイントに入れる・C-u M-!） |
| `shell-command-on-region` | `M-\|` | **command**:string<br>replace:boolean=`false` | `object` {status, output, timedOut} | write | ✓ | ✓ | 領域を標準入力にしてシェルのコマンドを走らせる（M-\|。replace が真なら領域を出力で置き換える・C-u M-\|） |
| `siri` |  | args:object=null | `null`  | write | ✓ |  | 領域を端末内の AI（OS が持つ組み込みの AI）に渡し、応答で置き換える。llm {provider: "apple"} と同じ |
| `sleep-for` |  | seconds:integer=`1` | `null`  | read |  |  | seconds 秒待つ（タイマーやアニメーション・外の処理が進むのを待ってから確かめる。最大 10 秒） |
| `special-mode` |  |  | `null`  | write | ✓ |  | Special モードにする。読み取り専用の一覧・表示の親。q 閉じる・g 読み直す・SPC / DEL 頁を送る・戻す・< > 先頭・末尾・h モードの説明 |
| `split-window-below` | `C-x 2` |  | `null`  | write | ✓ |  | 窓を上下に分ける |
| `split-window-right` | `C-x 3` |  | `null`  | write | ✓ |  | 窓を左右に分ける |
| `start-kbd-macro` | `C-x (` | append:boolean=`false` | `null`  | write |  | ✓ | キーボードマクロの記録を始める（C-x (。append が真なら直前のマクロに足す・C-u C-x (） |
| `supersession-threat-help` | `? (supersession-threat)` `C-h (supersession-threat)` |  | `null`  | write |  |  | 外で書き換わったファイルの最初の編集の問い（「changed on disk; really edit the buffer?」）の途中だけ。説明を *Help* に出して質問を続ける（?・C-h） |
| `supersession-threat-no` | `n (supersession-threat)` |  | `null`  | write |  |  | 外で書き換わったファイルの最初の編集の問いの途中だけ。編集しない（n）。誤り「File changed on disk: <ファイル>」 |
| `supersession-threat-other` |  |  | `null`  | write |  |  | 外で書き換わったファイルの最初の編集の問いの途中だけ。y・n・r・?・C-h 以外のキー。何もせず質問を続ける |
| `supersession-threat-revert` | `r (supersession-threat)` |  | `null`  | write |  |  | 外で書き換わったファイルの最初の編集の問いの途中だけ。ディスクから読み直して編集はしない（r）。誤り「File reverted: <ファイル>」 |
| `supersession-threat-yes` | `y (supersession-threat)` |  | `null`  | write |  |  | 外で書き換わったファイルの最初の編集の問いの途中だけ。そのまま編集する（y） |
| `swift-mode` |  |  | `null`  | write | ✓ |  | Swift モードにする。Swift の編集。 |
| `switch-to-buffer` | `C-x b` | **name**:string | `string` バッファ名 | write | ✓ | ✓ | 名前 name のバッファへ切り替える（無ければ作る） |
| `switch-to-buffer-other-frame` | `C-x 5 b` | **name**:string | `string` バッファ名 | write | ✓ | ✓ | バッファを新しいフレームで出す（C-x 5 b） |
| `terminal` |  | command:string=null | `string` バッファ名 | write | ✓ | ✓ | バッファの中で端末を開く（command を省くとログインシェル） |
| `terminal-char-mode` | `C-c C-k (terminal)` |  | `null`  | write | ✓ |  | キーを端末へ送る状態に戻す |
| `terminal-copy-mode` | `C-c C-j (terminal)` |  | `null`  | write | ✓ |  | エディタ操作の状態にする（読み取り専用で移動・検索・コピー。C-c C-k で戻る） |
| `terminal-interrupt` | `C-c C-c (terminal)` |  | `null`  | write | ✓ |  | 端末へ C-c を送る（C-c C-c） |
| `terminal-mouse` |  | **event**:string<br>**col**:integer<br>**row**:integer<br>button:integer=`0`<br>modifiers:string=`""`<br>window:integer=null<br>position:integer=null<br>start:integer=null | `boolean` 送ったか | write |  |  | 端末の中のアプリへマウスの事象を送る（アプリがマウスを求めているときだけ。求めていなければ false）。窓の事象（char モードの端末でキーマップ terminal-char に割り当ての無いマウスの事象）はこのコマンドを呼び、window・position・start を持ち物から引数に解決して渡す。そのときはアプリが求めていなければ、ホイール（代替画面は矢印・本画面は窓のスクロール）・クリック（窓を選ぶだけ）・ドラッグ（copy モードに入って領域にする）の表示側の振る舞いをする。戻り値はアプリへ送ったか |
| `terminal-paste` |  | text:string=null | `null`  | write | ✓ |  | 端末へ貼り付ける（相手が対応していれば bracketed paste で囲む） |
| `terminal-screen` |  |  | `object` {lines, cursor: {row, col}, rows, cols, title, alt_screen, running} | read |  |  | 端末の画面を読む |
| `terminal-send-key` |  | **key**:string | `null`  | write | ✓ |  | 端末へキーを送る（Emacs の表記: RET、C-c、<up>、M-f など） |
| `terminal-send-string` |  | **text**:string | `null`  | write | ✓ |  | 端末へ文字列をそのまま送る（打鍵と同じ） |
| `tetris` |  | args:object=null | `null`  | write | ✓ |  | Play Tetris |
| `tetris-down` | `<down> (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `tetris-hard-drop` | `SPC (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `tetris-left` | `<left> (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `tetris-mode` |  |  | `null`  | write | ✓ |  | Tetris モードにする。 |
| `tetris-new` | `n (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `tetris-pause` | `p (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `tetris-quit` | `q (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `tetris-right` | `<right> (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `tetris-rotate` | `<up> (tetris-mode)` | args:object=null | `null`  | write | ✓ |  | JavaScript で定義 |
| `text-mode` |  |  | `null`  | write | ✓ |  | Text モードにする。文章の編集の親。M-q で段落を詰め直す。auto-fill-mode で打ちながら折り返せる |
| `toggle-input-method` | `C-\` | method:string=null | `null`  | write |  |  | 入力法を切り替える（C-\）。nem の入力法は OS の入力ソース（IME・キーボード配列）。method を与える（C-u C-\ は尋ねる）と、その入力ソースに切り替える。method なしは IME の開閉を切り替える |
| `toggle-truncate-lines` | `C-x x t` |  | `any` 横スクロール（truncate-lines）になったら true | write | ✓ |  | 長い行の見せ方を、折り返しと横スクロールで切り替える（このバッファ。C-x x t） |
| `transpose-chars` | `C-t` |  | `null`  | write |  |  | （未実装）未実装 |
| `undo` | `C-/` `C-_` `C-x u` | count:integer=`1` | `null`  | write | ✓ |  | count 回取り消す |
| `unhighlight-regexp` | `M-s h u` | regexp:string=null | `integer` 外した数 | write | ✓ |  | highlight-regexp・highlight-lines-matching-regexp の強調を外す（regexp を省くと全部）。戻り値は外した数 |
| `universal-argument` | `C-u` |  | `null`  | write |  |  | 前置引数を始める（C-u: 4、C-u C-u: 16、C-u 数字） |
| `universal-argument-more` | `C-u (universal-argument)` |  | `null`  | write |  |  | 前置引数の入力の途中だけ。C-u を続けて打った（数字・- が無ければ 4 倍。あれば数字の入力を終える）（universal-argument-map の C-u） |
| `upcase-word` | `M-u` |  | `null`  | write |  |  | （未実装）未実装 |
| `version` |  |  | `string` エコーに出す文と同じ文字列 | write | ✓ |  | 動いている nem の版（版の番号・ビルドした commit と日時・実行ファイルの場所）と、起動の後に同じ場所の実行ファイルが置き換えられていないかを出す。置かれている版より後に作られた版があるかは分からない |
| `where-is` | `<f1> w` | **name**:string | `string\|null` キー列か null | write |  | ✓ | コマンドに割り当てられたキーを示す |
| `window-list` |  |  | `array` [{index, buffer, point, selected}] | read |  |  | 窓の一覧を返す |
| `write-file` | `C-x C-w` | **path**:string | `null`  | write | ✓ | ✓ | バッファを path に保存し、以後そのファイルにする |
| `y-or-n-p-insert-n` | `DEL (y-or-n-p)` `n (y-or-n-p)` |  | `null`  | write |  |  | y-or-n-p の質問の途中だけ。いいえ（n・DEL） |
| `y-or-n-p-insert-other` |  |  | `null`  | write |  |  | y-or-n-p の質問の途中だけ。y・n 以外のキー。「Please answer y or n.」を出して質問を続ける |
| `y-or-n-p-insert-y` | `SPC (y-or-n-p)` `y (y-or-n-p)` |  | `null`  | write |  |  | y-or-n-p の質問の途中だけ。はい（y・SPC） |
| `yank` | `C-y` |  | `null`  | write | ✓ |  | 最後に切り取った（他のアプリでコピーした）文字列を貼る（端末では端末へ貼る） |
| `yank-pop` | `M-y` | count:integer=`1` | `null`  | write | ✓ |  | 直前に貼った文字列を、kill ring の一つ前のものに入れ替える（M-y。C-y の直後だけ） |
