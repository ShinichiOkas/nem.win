# Survival Card の TODO（抜けの確かめ。作り直しの版）

**起動版で確かめた: 0 / 211**（12-01 00:24 作成）

- **旧いコードで付けたチェックは全部外した。** 項目は旧い一覧の全部（確かめた記録の備考は外した。`docs/archive/survival-todo-oldcode.md`）と、Survival Card にあって旧い一覧に無いコマンド。
- 「起動版で確かめた」に ☑ が付くのは、起動版で確かめた記録（`docs/survival-todo-checked.json`）があるものだけ。
- 「コマンド」の欄の「実装あり」は起動版の登録簿からの自動の判定で、**正しく動くことの確認ではない。** 空欄はコマンド 1 つに対応しない項目。
- `scripts/survival-todo.ps1` が作る（この表は手で直さない）。全体の進み具合は `docs/todo.md`。

## 利用者の皆さんから受けた報告

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | R01 | リージョン選択がハイライトされない |  |
| ☐ | R02 | C-e で行末に飛ばないことがある |  |
| ☐ | R03 | C-x 5 系のフレーム操作に対応できていない |  |
| ☐ | R04 | customize でフォントサイズを変更しても変わらない（原文「custmizeでフォントサイズを変更しても変わらない」） |  |
| ☐ | R05 | Markdown モードで表が正しくレイアウトされない・色が付くだけ（原文「まともにレンダリングして。mac版と同じ程度でよい」） |  |
| ☐ | R06 | アイコンを nem.mac と同じにする（原文「アイコンもな、Macと同じ仕様。ともかくそれをまずボトムライとして徹底して。」） |  |

## 操作: Running

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T001 | C-x C-c（終了） | 未実装 |
| ☐ | T002 | C-x C-f（find-file） | 未実装 |
| ☐ | T003 | C-x C-s（save-buffer） | 未実装 |
| ☐ | T004 | C-x k（kill-buffer） | 未実装 |
| ☐ | T005 | C-g（keyboard-quit） | 未実装 |
| ☐ | T006 | C-x u（undo） | 未実装 |

## 操作: Moving About

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T007 | C-l（recenter） | 未実装 |
| ☐ | T008 | C-x b（switch-to-buffer） | 未実装 |
| ☐ | T009 | M-<（バッファ先頭） | 未実装 |
| ☐ | T010 | M->（バッファ末尾） | 未実装 |
| ☐ | T011 | M-g M-g（goto-line） | 未実装 |

## 操作: Multiple Windows

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T012 | C-x 0（delete-window） | 未実装 |
| ☐ | T013 | C-x 1（delete-other-windows） | 未実装 |
| ☐ | T014 | C-x 2（split-window-below） | 未実装 |
| ☐ | T015 | C-x 3（split-window-right） | 未実装 |
| ☐ | T016 | C-x o（other-window） | 未実装 |

## 操作: Regions

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T017 | C-SPC（set-mark） | 未実装 |
| ☐ | T018 | C-x h（バッファ全体を選ぶ） | 未実装 |
| ☐ | T019 | M-h（段落を選ぶ） | 未実装 |

## 操作: Killing and Copying

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T020 | C-w（kill-region） | 未実装 |
| ☐ | T021 | M-w（copy-region） | 未実装 |
| ☐ | T022 | C-k（kill-line） | 未実装 |
| ☐ | T023 | M-DEL（kill-word 後ろ） | 未実装 |
| ☐ | T024 | C-y（yank） | 未実装 |
| ☐ | T025 | M-y（yank-pop） | 未実装 |

## 操作: Searching

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T026 | C-s（isearch-forward） | 未実装 |
| ☐ | T027 | C-r（isearch-backward） | 未実装 |
| ☐ | T028 | RET（isearch の確定） | 未実装 |
| ☐ | T029 | M-C-s（正規表現の isearch。ICU の書き方） |  |
| ☐ | T030 | M-C-r（正規表現の逆向き isearch） |  |

## 操作: Compiling

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T031 | M-x compile | 未実装 |
| ☐ | T032 | C-c C-c（compile 出力から行へ） |  |
| ☐ | T033 | `` C-x ` ``（next-error） |  |

## 操作: Dired

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T034 | C-x d（dired） | 未実装 |
| ☐ | T035 | d（削除の印） |  |
| ☐ | T036 | u（印を外す） |  |
| ☐ | T037 | x（印を実行。ごみ箱へ移す） |  |
| ☐ | T038 | C（コピー） |  |
| ☐ | T039 | g（再読み込み） |  |
| ☐ | T040 | f（ファイルを開く） |  |
| ☐ | T041 | s（並び替え） |  |
| ☐ | T042 | RET（開く） | 未実装 |
| ☐ | T043 | n（次の行） |  |
| ☐ | T044 | p（前の行） |  |
| ☐ | T045 | ^（親ディレクトリ） |  |
| ☐ | T046 | q（閉じる） |  |

## 操作: Miscellaneous

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T047 | M-q（fill-paragraph） | 未実装 |
| ☐ | T048 | M-x revert-buffer | 未実装 |
| ☐ | T049 | M-/（dabbrev。前 → 後ろ → ほかのバッファ） | 未実装 |

## 操作: Query Replace

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T050 | M-%（query-replace） | 未実装 |
| ☐ | T051 | M-C-%（正規表現の query-replace） |  |
| ☐ | T052 | 応答 SPC（置換して次へ） |  |
| ☐ | T053 | 応答 `,`（置換して留まる） |  |
| ☐ | T054 | 応答 DEL（飛ばす） |  |
| ☐ | T055 | 応答 !（残りをすべて置換） |  |
| ☐ | T056 | 応答 ^（前の一致へ戻る） |  |
| ☐ | T057 | 応答 RET（終了） |  |

## 操作: Registers

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T058 | C-x r s（領域をレジスタへ） | 未実装 |
| ☐ | T059 | C-x r i（レジスタを挿入） | 未実装 |
| ☐ | T060 | C-x r SPC（位置を記録） | 未実装 |
| ☐ | T061 | C-x r j（位置へ飛ぶ） | 未実装 |

## 操作: Shells

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T062 | M-x shell（= M-x terminal。ConPTY） | 未実装 |
| ☐ | T063 | M-!（shell-command） | 未実装 |
| ☐ | T064 | M-\|（shell-command-on-region） | 未実装 |
| ☐ | T065 | C-u M-\|（結果で領域を置換） |  |
| ☐ | T066 | C-u M-!（結果を挿入） |  |

## 操作: International（文字コード・改行）

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T067 | C-x RET f（文字コード。UTF-8・CP932） | 未実装 |
| ☐ | T068 | C-x RET r（改行。LF・CRLF） | 未実装 |

## 操作: Keyboard Macros

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T069 | C-x (（記録開始） | 未実装 |
| ☐ | T070 | C-x )（記録終了） | 未実装 |
| ☐ | T071 | C-x e（実行。e で繰り返し） | 未実装 |
| ☐ | T072 | C-u C-x (（追記） |  |
| ☐ | T073 | M-x name-last-kbd-macro | 未実装 |
| ☐ | T074 | F3（記録開始） |  |
| ☐ | T075 | F4（記録終了・実行） |  |

## 操作: Simple Customization

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T076 | M-x customize | 未実装 |

## 操作: Getting Help

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | T077 | M-x の TAB・SPC 補完 |  |
| ☐ | T078 | `<f1>` k（describe-key） | 未実装 |
| ☐ | T079 | `<f1>` c（describe-key-briefly） | 未実装 |
| ☐ | T080 | `<f1>` w（where-is） | 未実装 |
| ☐ | T081 | `<f1>` x（describe-command） | 未実装 |
| ☐ | T082 | `<f1>` o（describe-symbol） | 未実装 |
| ☐ | T083 | `<f1>` a（apropos） | 未実装 |
| ☐ | T084 | `<f1>` m（describe-mode） | 未実装 |
| ☐ | T085 | `<f1>` b（describe-bindings） | 未実装 |
| ☐ | T086 | `<f1>` t（nem の基本の操作の一覧） | 未実装 |

## Survival Card にあって上の操作の表に無いコマンド（仕様 083963f の survival-card.js）

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | C01 | `write-file` 名前を付けて保存する | 未実装 |
| ☐ | C02 | `cd` カレントディレクトリを変える | 未実装 |
| ☐ | C03 | `isearch-forward-regexp` 正規表現で前へ探す | 未実装 |
| ☐ | C04 | `isearch-backward-regexp` 正規表現で後ろへ探す | 未実装 |
| ☐ | C05 | `query-replace-regexp` 正規表現で確かめながら置き換える | 未実装 |
| ☐ | C06 | `minibuffer-complete` コマンド名・ファイル名・バッファ名を補完（M-x では SPC で語ごと、? で一覧） | 未実装 |
| ☐ | C07 | `previous-history-element` 前に入力したもの（M-n で戻る） | 未実装 |
| ☐ | C08 | `indent-for-tab-command` モードの規則で字下げ（RET・} でも） | 未実装 |
| ☐ | C09 | `describe-kbd-macro` 中身を見る | 未実装 |
| ☐ | C10 | `terminal` バッファの中に端末（claude なども動く） | 未実装 |
| ☐ | C11 | `terminal-copy-mode` 端末でエディタ操作に（移動・検索・コピー） | 未実装 |
| ☐ | C12 | `terminal-char-mode` 端末へ戻る | 未実装 |
| ☐ | C13 | `terminal-interrupt` 端末へ C-c を送る | 未実装 |
| ☐ | C14 | `next-error` 次のエラーの場所へ | 未実装 |
| ☐ | C15 | `previous-error` 前のエラーの場所へ | 未実装 |
| ☐ | C16 | `recompile` *compilation* で g: もう一度 | 未実装 |
| ☐ | C17 | `set-option` 設定項目を一つ変える（C-u でこのバッファだけ） | 未実装 |
| ☐ | C18 | `eval-expression` JavaScript を評価する（拡張は ~/.nem/init.js） | 未実装 |
| ☐ | C19 | `llm` 領域を LLM に渡して応答で置き換える | 未実装 |
| ☐ | C20 | `llm-select-provider` LLM を選ぶ（Ollama・Anthropic・OpenAI・Gemini・Grok） | 未実装 |
| ☐ | C21 | `siri` 領域を端末内の Apple Intelligence に渡す | 未実装 |
| ☐ | C22 | `help-for-help` ヘルプの一覧 | 未実装 |

## Markdown の見せ方

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | N01 | 見出し 1〜4（`#` は markup の色。1 は青・太字・下線、2 は紫、3 は青緑、4〜6 は藍。いずれも太字） |  |
| ☐ | N02 | 強調: 太字・斜体・打ち消し（記号は markup の色で見えたまま） |  |
| ☐ | N03 | 行内コード（桃色＋コードの背景） |  |
| ☐ | N04 | コードブロック（フェンスの行は markup、中は言語のモードで色付け＋背景） |  |
| ☐ | N05 | リンク・画像・参照リンクと定義・自動リンク・裸の URL・脚注の参照 |  |
| ☐ | N06 | 引用（薄い色・斜体・背景。`>` はリストの印の色） |  |
| ☐ | N07 | リストの印とチェックボックス（`[x]` の後ろは打ち消し） |  |
| ☐ | N08 | 表（`\|` と区切りの行を table の色。桁そろえ・罫線・記号隠しは無し） |  |
| ☐ | N09 | 水平線（薄い色＋打ち消し） |  |
| ☐ | N10 | HTML のコメントとタグ（コメントは comment の色、タグは markup） |  |
| ☐ | N11 | 先頭の YAML（`---` で囲む）を表にする |  |
| ☐ | N12 | フェンスのコード（中は nem の色付け）と 4 字下げのコード |  |
| ☐ | N13 | 見出し（`#`〜`######` と下線の形。id はスラッグ） |  |
| ☐ | N14 | 水平線・引用（入れ子） |  |
| ☐ | N15 | 表: 見出し行・`:` の寄せ・セルの中の装飾とコード・枠と縞 |  |
| ☐ | N16 | 表が窓の幅を超えるとき表の中で横に送れる |  |
| ☐ | N17 | リスト（入れ子・番号の開始・`- [ ]`／`- [x]` のチェックボックス） |  |
| ☐ | N18 | 段落・行末の空白 2 つか `\` の改行・HTML のコメントは出さない |  |
| ☐ | N19 | 行内: コード・画像・リンク（題つき）・URL・太字・斜体・打ち消し・脚注 |  |
| ☐ | N20 | 本文は HTML としてエスケープする（生のタグは通さない） |  |
| ☐ | N21 | 見た目の CSS（GitHub 風・Windows の書体・明暗で切り替わる） |  |
| ☐ | N22 | `preview-buffer`（`C-c C-c p`）で開く。戻り値と誤りの文言 |  |
| ☐ | N23 | バッファごとに 1 つの別の窓。再実行は前に出して作り直す。題は `Preview: <名前>`、nem の窓の右隣に同じ大きさ |  |
| ☐ | N24 | 打つと追従（打ち止んで 0.25 秒で作り直し。打ち続ける間はまとめる） |  |
| ☐ | N25 | 作り直してもスクロールの位置を保つ |  |
| ☐ | N26 | 相対の画像・リンクはバッファのディレクトリから解く |  |
| ☐ | N27 | リンクは既定のブラウザで開き、窓の中では移らない |  |
| ☐ | N28 | バッファを閉じたら窓も閉じる |  |
| ☐ | N29 | preview の誤りは `<pre>` で窓に出す |  |
| ☐ | N30 | 拡張子 md・markdown・mdown・mkd・mdx で markdown-mode（モードラインは Markdown） |  |
| ☐ | N31 | `RET` でリスト・引用の続き。空の項目で終える |  |
| ☐ | N32 | `C-c C-x` チェックボックスの切り替え |  |
| ☐ | N33 | `C-c C-s b/i/c/s` 太字・斜体・コード・打ち消し |  |
| ☐ | N34 | `C-c C-l` リンク |  |
| ☐ | N35 | `C-c C-n`／`C-c C-p` 次・前の見出し |  |

## 終了の確認とマウス

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | I-1 | 閉じるボタン（WM_CLOSE。Alt+F4・タスクバーの「閉じる」も同じ経路）で、未保存があれば確かめる |  |
| ☐ | I-2 | Windows のシャットダウン・サインアウトで未保存が黙って消えないようにする |  |
| ☐ | I-3 | ホイールで、ポインタが指している窓を送る |  |
| ☐ | I-4 | クリックで窓を選ぶ |  |
| ☐ | I-5 | クリックした位置にポイントを置く（全角・絵文字・TAB・横送り中の行・左右分割・ミニバッファ） |  |

## 外部の道具の状態の表示と失敗の表示

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | H-S | 画面: *Customize* の 3 行目の入口・`M-x customize-external-tools`・g で調べ直す・調べる間も止めない |  |
| ☐ | H-D1 | 依存の行: grep（git grep／findstr） |  |
| ☐ | H-D2 | 依存の行: シェルのコマンド（cmd.exe） |  |
| ☐ | H-D3 | 依存の行: 端末（ConPTY・pwsh → powershell → ComSpec） |  |
| ☐ | H-D4 | 依存の行: ビルド（compile の既定コマンドと道具） |  |
| ☐ | H-D5 | 依存の行: WebView2 ランタイム（JavaScript・同梱の JS） |  |
| ☐ | H-D6 | 依存の行: AI の提供元（選択中） |  |
| ☐ | H-D7 | 依存の行: ollama（ローカルの疎通だけ） |  |
| ☐ | H-D8 | 依存の行: クラウドの AI の API キー（有無だけ） |  |
| ☐ | H-D9 | 依存の行: 外からの口（nem-mcp・nem-agent） |  |
| ☐ | H-F1 | 失敗の表示: git の管理外の M-x grep を、使える形に切り替える（W-5） |  |
| ☐ | H-F2 | 失敗の表示: grep の異常終了を「見つかりません」と言わない |  |
| ☐ | H-F3 | 失敗の表示: grep のプログラムが無い（cmd は終了コード 1）を 0 件と言わない |  |
| ☐ | H-F4 | 失敗の表示: compile のコマンドが無い |  |
| ☐ | H-F5 | 失敗の表示: M-!・M-\| のコマンドが無い |  |
| ☐ | H-F6 | 失敗の表示: AI の提供元が使えない（apple・ollama に届かない） |  |
| ☐ | H-F7 | 失敗の表示: WebView2 を起こせないときの eval-expression・load-file |  |
| ☐ | H-P | 共通仕様（nem.mac）への提案の文書と decisions.md の W-28 |  |

## 古いコードで見つけた不具合（新しい版で起こさないこと）

| 起動版で確かめた | ID | 内容 | コマンド |
|---|---|---|---|
| ☐ | B01 | ミニバッファの中で C-a・C-e・C-b・C-f・C-k・C-y と左右の矢印が効かない。nem.mac と同じく中核が専用のバッファと窓（` *Minibuf*`）を持ち、打鍵はミニバッファ → 全体のキーマップに通る形にした（窓の独自の入力欄は廃止。concepts.md §9.1）。入れ子は誤り `Command attempted to use minibuffer while in minibuffer`。ミニバッファの中の文言（誤り・Mark set など）は入力の後ろに一時的に出す。ミニバッファの中の編集はマクロに入れない。外の口・AI・タイマー・ドロップは打ちかけの入力でなく開く前の窓に効く |  |
| ☐ | B02 | M-x を空で TAB すると *Completions* は先頭の 1 画面分だけが見え、読んでいる間はそのスクロールも他の窓への移動もできない。nem.mac と同じく、ミニバッファが開いている間は `C-x o` の輪にミニバッファの窓も入る（concepts.md §7）。*Completions* へ移って C-v・M-v（SPC・DEL）で送り、`C-x o` で入力へ戻る。他の窓に居る間の C-g はミニバッファを閉じない。nem.mac にも他の窓を送る専用のキー（C-M-v）は無いので足していない |  |
| ☐ | B03 | マウスを扱わない: ホイールで窓を送れず、クリックで窓を選ぶ・ポイントを置くこともできない（*Completions* もキーでだけ送る）。nem.mac はホイールで指している窓を送り、クリックで窓を選んでポイントを置く |  |
| ☐ | B04 | マウスのドラッグで領域を選べない。端末のアプリへのドラッグも送らない（nem.mac は mouseDragged で選び、char モードの端末ではコピーの状態に入る） |  |
| ☐ | B05 | 2 回押しで語を選ばない（nem.mac は mouseDown の clickCount 2 で語を選ぶ）。2 回目も 1 回の押下と同じ |  |
| ☐ | B06 | ZWJ で結んだ絵文字（家族など）は 3 つの字に分けて 6 桁に描かれ、カーソルは先頭の 1 つの上にだけ出る（位置の上では 1 字） |  |
| ☐ | B07 | 描画は設定の `tab-width` を見ず、TAB の幅はいつも 8 桁（nem.mac はバッファの tab-width。マウスの位置も描画と同じ 8 桁で数える） |  |
| ☐ | B08 | nem.mac の端末のホイールは、指している窓でなくいまのバッファのコマンド（terminal-mouse・terminal-send-key）へ送ると見られる（nem.mac への提案: 指している窓の端末へ送る。nem.win はそうした） |  |
| ☐ | B09 | M-x grep の既定 `git grep -n` が git の外で終了コード 128 になり、エコーが「Grep: 見つかりません」と出る（W-5）。既定のままなら git の外は `git grep --no-index -n`（git が無ければ findstr）にし、失敗は終了コードと原因を言う |  |
| ☐ | B10 | 起動の途中（JS の読み込み中）に届いた打鍵は、起動の要求のファイルが開く前の *scratch* で処理される。起動の要求のファイルを開き終えるまで、JS の読み込みが内側で回すメッセージの輪はキーのメッセージを取り出さずキューに残し（`ScriptHost::setHoldKeyboardInput`）、本体の輪が打った順に受ける |  |
| ☐ | B11 | OS の窓を閉じるボタン（主窓の WM_CLOSE）は、未保存のファイルがあっても確かめずに終了する（concepts.md §8 は `save-buffers-kill-terminal` を対話で呼ぶことを必須にしている） |  |
| ☐ | B12 | Windows の強制の終了（OS の画面で「このまま続ける」・`ENDSESSION_CRITICAL`・時間切れ）では未保存の変更が失われる。復旧用の写し（自動保存）は無い |  |
| ☐ | B13 | nem.mac は `applicationShouldTerminate` が無く、ログアウト・システム終了では未保存を確かめずに終わると見られる（nem.mac への提案） |  |
| ☐ | B14 | nem.win の OS の窓は 1 つだけで、`C-x 5 2`（make-frame）のフレームは同じ窓に出る（nem.mac はフレームごとに窓を開く）。閉じるボタンはいまのフレームを消して、同じ窓に残りのフレームを出す |  |
| ☐ | B15 | nem.mac は isearch・query-replace の打鍵をミニバッファより先に扱うので、検索の最中に閉じるボタンを押すと、終了の問いへの答えが検索に入ると見られる（nem.mac への提案: 問いの前に対話を終える。nem.win はそうした） |  |
| ☐ | B16 | `C-t`・`M-c`・`M-u`・`M-l` を打つと「<コマンド名> は定義されていません」と出る（nem.mac は未実装として登録していて「未実装: <名前>」と答える。commands.md の未実装の節） |  |
| ☐ | B17 | ミニバッファの中の領域（C-SPC の後の移動）は塗られない（C-w・M-w は効く。nem.mac もミニバッファの行は塗らない） |  |
| ☐ | B18 | 伏せ字の入力（API キー）で C-k・C-w した文字は kill ring と OS のクリップボードに入る（nem.mac と同じ作り。合わせたままにしてある） |  |
| ☐ | B19 | 起動の途中に届いた 2 つ目の nem からの要求（WM_COPYDATA）は、同梱のモードの読み込みと起動の要求より先に開く（files-state.md §4.1 は起動前の要求を貯めて最後に開く） |  |
| ☐ | B20 | OS のクリップボードとの受け渡し（nem で切り取って他のアプリへ貼る・他のアプリでコピーして C-y）は窓で未確認 |  |
| ☐ | B21 | IME で変換中の文字列（未確定）がある間のミニバッファの横送りは、実機の IME で未確認 |  |
| ☐ | B22 | git が無い（起こせない）PC の grep は findstr になり、UTF-8 の日本語を見つけられず「Grep: 見つかりません」になる。空白を含む語は語ごとの OR になる（状態の画面は「一部使えない」と直し方を出す） |  |
| ☐ | B23 | nem は長い行を折り返さず、右で切れる（エコー欄の長い文言、*Customize* の説明の行）。状態の画面は自分で 92 桁に折っている |  |
| ☐ | B24 | `*Customize External Tools*` を SPC で末尾より先まで送ると、本文の無い真っ白な画面になる。この画面に限らず、末尾が改行のバッファはどれも同じ（先頭の行が、末尾の改行の後ろの空の行になる。M-v で戻れる）。concepts.md §7.2 の必須（表示の先頭行を `0…行数−1` に丸め、端でも誤りにしない。nem.mac の現状を仕様とする）のとおりで、nem.mac の `Window.scroll(byLines:)` と nem.win の `Window::scrollByLines` は同じ規則（マウスのホイールも同じ関数）。nem.win だけは変えない（W-16: 直すまでは nem.mac の現状が仕様）。残り: W-16 の向き（Emacs に寄せて nem.mac を直す）で、両版とも末尾の行が見えている窓の C-v は送らずに誤り `End of buffer` にする対の直し |  |
| ☐ | B25 | 明るいテーマの `warning` の顔（黄）が白地で読みにくい（状態の「一部使えない」「使えない」、*Customize* の「変更（未保存）」） |  |
| ☐ | B26 | 利用者が打つコマンド（M-x compile・M-!・利用者の grep-command など。cmd 経由）が壊れた exe を起こすと、端末で打ったときと同じく Windows のダイアログが出ると見られる |  |
| ☐ | B27 | compile・grep・M-! の「見つかりません（PATH）」は先頭の語だけを見る（`cd x && make` の make が無いときは原因を足さない） |  |
| ☐ | B28 | nem-selftest の「ollama の生成の往復」が、この PC の ollama に届くたびに既定の `gemma4:31b-cloud` へ固定の短い文を送っていた（-cloud はローカルの ollama が外へ中継する）。環境変数 `NEM_SELFTEST_LIVE_LLM=1` を明示したときだけにした |  |
| ☐ | B29 | nem-selftest の件数は、ローカルの ollama が 2.5 秒以内に応答するかで 1 件（`assist: ollama /api/tags round trip`）変わる |  |
| ☐ | B30 | git の管理下の `git grep -n` は未追跡のファイルを探さないので、新しく作ったファイルの中の語は「Grep: 見つかりません」になる |  |
| ☐ | B31 | `build.ps1`・`install.bat` が置き先へ写すのは exe 3 つだけで、同梱の JS を写さず、導入した nem に色付け・プロジェクトの種類・AI の組が入らない。submodule の `Resources\modes` を置き先の `nem-resources\modes` へ置く（置いた物は `nem-install-manifest.txt` に記録し、掃除はそこに載った物だけ。他人のフォルダ・リンク・稼働中の exe は何も書かずに失敗）。置いた後に置き先の nem.exe を窓なしで起こして、読んだ場所と全部読めたことを確かめる |  |
| ☐ | B32 | 開いたファイルに色が付かない（置き先に限らず中核の誤り）。`find-file` などはモードを ModeRegistry にだけ入れ、色付けが読む `Buffer::majorMode` が `fundamental-mode` のままだった。モードが変わる 1 か所でそろえる（`revert-buffer` が見るモードも同じ値） |  |
| ☐ | B33 | nem を起こしたまま `nem-selftest` を走らせると WebView2 の準備の 2 件が落ちる（`install.bat` も失敗する）。selftest と導入の自己検査の DPI の認識を nem.exe と同じにする。置き先の exe が掴まれているときは `build.ps1` がビルドの前に止まる |  |
| ☐ | B34 | `nem-spec` は selftest と違い DPI の認識を nem.exe にそろえていないので、nem が起動中だと JavaScript が準備できず、`--conformance`・`--registry` が落ちるか JS の宣言が空になると見られる |  |
| ☐ | B35 | `docs/decisions.md` の見出しが「W-1〜W-23」のまま（表には W-30 まである） |  |
| ☐ | B36 | `spec-diff.py` の必須の食い違い 61 件: 顔 29・コマンドの戻り値の型 12・引数の既定値 6・コマンドの欠け 6（comment-dwim・comment-line・create-file・keyboard-escape-quit・open-line・sleep-for）・メジャーモード 4・外から呼べる集合 2・コマンドの remote の区分 1・設定項目の既定値 1（grep-command は W-5 で固有） |  |
| ☐ | B37 | JS を呼ぶ打鍵（`.js` の RET・TAB・electric の `}`）の処理中に、WebView2 の完了を待つメッセージの輪（`ScriptHost` の `pumpUntil`）が `WM_PAINT` と打鍵のメッセージも配る。コマンドの途中の画面が 1 回描かれて 1 打が 2 コマになり、打鍵の処理の途中に別の打鍵のメッセージが配られうる |  |
| ☐ | B38 | `scripts/snapshot.ps1` は `NEM_HOME` だけを一時フォルダに向け、`USERPROFILE` と `LOCALAPPDATA` は利用者のもののまま。呼ぶ側が差し替えないと、撮影の nem は利用者の `%LOCALAPPDATA%\nem\webview2` を使い、利用者の nem が起動中なら WebView2 のブラウザのプロセスを共有する |  |
| ☐ | B39 | `USERPROFILE` を一時フォルダに向けて PowerShell を起こすと（`build.ps1` を隔離して走らせたとき）、作業フォルダに `Microsoft\Windows\PowerShell\ModuleAnalysisCache` ができる。`PSModuleAnalysisCachePath` を指定すれば作られない（`perf.ps1` は指定する） |  |
