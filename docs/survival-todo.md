# サバイバルガイド キー操作 TODO（nem.win）

出典: `external/nem.mac/docs/survival.md`（GNU Emacs Survival Card v31 を基本とする。師匠 2026-11-29）。
対象は ✅（基本に含める）の操作を 1 件ずつ。⏸ 保留・⛔ 除外の項目は末尾に別掲。

## 進捗（更新するたびに数え直す）

- 全 86 件 + 利用者報告 2 件（R01・R02）
- 済（撮影または selftest で確認済み）: 53 件 + 報告 1 件
- 不具合: 1 件（T051）
- 未実装（登録簿にコマンドが無い・implemented:false）: 0 件
- 着手中（裏の役）: 32 件（T004・T007・T009〜T011・T017〜T019・T031〜T033・T062・T067〜T086）+ 報告 1 件
- 未確認（nem.win での実装状況をまだ確かめていない）: 0 件

確かめの土台（2026-11-30）: `nem-selftest` は 47fd1f8 で 1044/1044 通過。`nem-spec --registry` の出力は、コマンド 198 件・未実装 2 件（scroll-down-command・scroll-up-command）・全体キーマップ 136 件。備考の「キー列台本」「selftest」は中核の検査で確認したことを指し、「窓で確認」は nem.exe を起こしてキー列を窓へ送り、撮影（`scripts/snapshot.ps1`）やファイルの中身で確かめたことを指す。`spec-diff.py` の nem.mac との食い違いは初回の測定で 85 件（その後は測り直していない。個別は各項目の備考）。

## 状態の意味

| 状態 | 意味 |
|---|---|
| 未確認 | nem.win の実装状況をまだ確かめていない |
| 未実装 | 登録簿に `implemented:false` で載っている、またはコマンドが登録されていない（キーだけ割り当て済みのものを含む） |
| 着手中 | 裏の役が実装中 |
| 済 | 実装済みで、撮影または selftest で確かめた（確かめ方を備考に書く） |
| 不具合 | 動くが仕様と違う（票を備考に書く） |

更新ルール: 1 件ごとに状態を書き換え、区切りでコミット・push する。「済」にするのは、確かめた後だけ。

## 利用者報告（2026-11-30）

| ID | 内容 | 状態 | 備考 |
|---|---|---|---|
| R01 | リージョン選択がハイライトされない | 済 | 役A: 窓で確認（47fd1f8）。C-SPC → C-n C-e で mark〜point が行末の文字まで塗られる。原因は塗りの位置を書記素の位置と UTF-16 のオフセットで取り違えていたことと、先頭行の 1 始まり／0 始まりの取り違え |
| R02 | C-e で行末に飛ばないことがある | 着手中 | 役A: 中核は正常。窓の原因は、カーソルの位置を書記素の位置のまま描いていたことと、窓がスクロールしなかったこと（47fd1f8 で修正。絵文字を含む行と 100 行の末尾を窓で確認）。残り: 窓の幅より長い行でカーソルが消える・VS16 の絵文字の後ろで 1 桁ずれる（修正中） |

## Running

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T001 | C-x C-c（終了） | 済 | 役A: 窓で確認（47fd1f8）。未保存なし → 終了（exit 0）。未保存あり → 「Modified buffers exist (quit.txt); exit anyway? (yes or no) 」が出て、yes RET で終了（exit 0・ファイルは書き換わらない）、no RET で残る |
| T002 | C-x C-f（find-file） | 済 | 役A: 窓で確認（47fd1f8）。C-x C-f → パスを打って RET でファイルが開く |
| T003 | C-x C-s（save-buffer） | 済 | 役A: 窓で確認（47fd1f8）。C-x C-s の後のファイルの中身をバイト列で確認（編集が書かれ、改行は LF のまま）。echo は Wrote … |
| T004 | C-x k（kill-buffer） | 着手中 | 役A: 窓で確認すると、C-x k → RET（既定のバッファ）が [Incomplete] で閉じられない。NemWin が requireMatch の空の入力を弾くため（nem.mac は受ける）。修正中 |
| T005 | C-g（keyboard-quit） | 済 | 役A: 窓で確認（47fd1f8）。前置き C-x の途中の C-g と、ミニバッファ（Find file:）の C-g で Quit |
| T006 | C-x u（undo） | 済 | キー列台本: C-k → C-x u で元に戻る |

## Moving About

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T007 | C-l（recenter） | 着手中 | 役A: コマンドは df6225f で実装済み。窓で確認中 |
| T008 | C-x b（switch-to-buffer） | 済 | 役A: 窓で確認（47fd1f8）。C-x b → 名前 RET で新しいバッファに切り替わり、打った文字が入る |
| T009 | M-<（バッファ先頭） | 着手中 | 役A: 窓で確認中。中核はキー列台本で確認済み（M-< で point 0） |
| T010 | M->（バッファ末尾） | 着手中 | 役A: 窓で確認中（47fd1f8 で 100 行のファイルの末尾へスクロールするのは撮影済み）。中核はキー列台本で確認済み |
| T011 | M-g M-g（goto-line） | 着手中 | 役A: 窓で確認中。中核はキー列台本で確認済み（M-g M-g → 2 RET で point 2） |

## Multiple Windows

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T012 | C-x 0（delete-window） | 済 | 役A: 窓で確認（47fd1f8）。上下と左右に分けた窓の 1 つが閉じ、残りの窓が広がる。操作の後もエコーに C-x- が残る不具合は役A が修正中 |
| T013 | C-x 1（delete-other-windows） | 済 | 役A: 窓で確認（47fd1f8）。窓が 1 つになる |
| T014 | C-x 2（split-window-below） | 済 | 役A: 窓で確認（47fd1f8）。上下に分かれ、窓ごとに別の位置へスクロールする |
| T015 | C-x 3（split-window-right） | 済 | 役A: 窓で確認（47fd1f8）。左右に分かれ、区切り線とモードラインが各窓に出る |
| T016 | C-x o（other-window） | 済 | 役A: 窓で確認（47fd1f8）。選んでいる窓が替わり（塗りのカーソルと太字のモードライン）、打った文字はその窓に入る |

## Regions

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T017 | C-SPC（set-mark） | 着手中 | 役A: 窓で確認中。中核はキー列台本で確認済み（C-SPC → M-f → C-w で領域が切れる） |
| T018 | C-x h（バッファ全体を選ぶ） | 着手中 | 役A: 窓で確認中。中核はキー列台本で確認済み（C-x h → M-w → M-> → C-y） |
| T019 | M-h（段落を選ぶ） | 着手中 | 役A: コマンドは df6225f で実装済み。窓で確認中 |

## Killing and Copying

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T020 | C-w（kill-region） | 済 | キー列台本: 領域が消え、buffer-string が期待どおり |
| T021 | M-w（copy-region） | 済 | キー列台本: M-w の後 C-y で末尾に複製 |
| T022 | C-k（kill-line） | 済 | キー列台本: 行の中身が消え、C-y で戻る |
| T023 | M-DEL（kill-word 後ろ） | 済 | キー列台本: 末尾で M-DEL → 「one two 」 |
| T024 | C-y（yank） | 済 | キー列台本: C-k → C-y で元の文字列 |
| T025 | M-y（yank-pop） | 済 | キー列台本: C-k C-n C-k → C-y M-y で 1 つ前の kill に替わる |

## Searching

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T026 | C-s（isearch-forward） | 済 | キー列台本: C-s t w o で point 7 |
| T027 | C-r（isearch-backward） | 済 | キー列台本: 末尾から C-r o n e で point 0 |
| T028 | RET（isearch の確定） | 済 | キー列台本: RET で検索を抜け、point 7 のまま |
| T029 | M-C-s（正規表現の isearch。ICU の書き方） | 済 | キー列台本: C-M-s [0-9]+ で point 6 |
| T030 | M-C-r（正規表現の逆向き isearch） | 済 | キー列台本: C-M-r o[0-9] で point 2 |

## Compiling

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T031 | M-x compile | 着手中 | 役A: 窓が CompileEngine::pump() を呼ばないため完了行が出ない。主窓のタイマーで pump する修正をビルド・確認中 |
| T032 | C-c C-c（compile 出力から行へ） | 着手中 | 役A: 窓で確認中。中核はキー列台本で確認済み（*grep* の結果行で C-c C-c → 該当の行が別の窓に開く） |
| T033 | `` C-x ` ``（next-error） | 着手中 | 役A: 窓で確認中。中核はキー列台本で確認済み（C-x ` と M-g n で次の一致が別の窓に開く） |

## Dired

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T034 | C-x d（dired） | 済 | 役B: 窓で確認（撮影: C-x d RET で一覧が出て、カーソルは a.txt の頭。モードラインにモード名 Dired が出ないのは窓側）・中核の検査でも確認。C-x d が「Dired (directory): 」で尋ねず誤りになる不具合を直した。ポイントは `..` の次の名前の頭（41 桁目）。閉じた後の開き直しで空になる不具合・default-directory が一覧の場所でない不具合も直した |
| T035 | d（削除の印） | 済 | 役B: 中核の検査で確認（窓は未確認）。d で D が付き次の行へ。`..` には付けない。C-u 2 d で 2 行 |
| T036 | u（印を外す） | 済 | 役B: 中核の検査で確認（窓は未確認）。u で印が外れ次の行へ。ほかの印は残る |
| T037 | x（印を実行。ごみ箱へ移す） | 済 | 役B: 中核の検査で確認（窓は未確認）。「Move to Trash <名前\|N files>? (yes or no) 」（nil なら「Delete …」）→ yes でごみ箱へ。実際に %TEMP%（C:）のファイルとフォルダがごみ箱（$Recycle.Bin）に入ることを確かめ、検査の項目だけ後で消した。ごみ箱を使えない場所のものは消さずに失敗する歯止めを足した（その拒む側の経路は、試せる場所が無く未確認） |
| T038 | C（コピー） | 済 | 役B: 中核の検査で確認（窓は未確認）。C が尋ねない不具合と、写した後に解放済みの項目を読む不具合を直した。相対の行き先・フォルダ宛て・中身ごと・既存は断る。自分の中への写しは断る（終わらないため） |
| T039 | g（再読み込み） | 済 | 役B: 中核の検査で確認（窓は未確認）。g で読み直し、印とポイントの名前を保つ。無くなった名前の印は捨てる |
| T040 | f（ファイルを開く） | 済 | 役B: 中核の検査で確認（窓は未確認）。別の窓に開いていたのを nem.mac と同じ同じ窓に直した。開いているファイルはポイントを保つ |
| T041 | s（並び替え） | 済 | 役B: 中核の検査で確認（窓は未確認）。日付順（新しい順）と名前順。エコーをやめ、nem.mac と同じくモードラインに by date / by name を足すようにした |
| T042 | RET（開く） | 済 | 役B: 中核の検査で確認（窓は未確認）。ファイルは同じ窓、フォルダは Dired、`..` は親 |
| T043 | n（次の行） | 済 | 役B: 中核の検査で確認（窓は未確認）。n・SPC・C-n・↓・C-u 3 n。名前の頭（41 桁目）に置くよう直した（以前は行頭）。末尾で止まる |
| T044 | p（前の行） | 済 | 役B: 中核の検査で確認（窓は未確認）。p・C-p・↑。`..` で止まる |
| T045 | ^（親ディレクトリ） | 済 | 役B: 中核の検査で確認（窓は未確認）。親の一覧で、いたフォルダの名前にポイントを置く |
| T046 | q（閉じる） | 済 | 役B: 中核の検査で確認（窓は未確認）。quit-window を実装。前のバッファを出し、外したバッファを一覧の最も古い側へ回す（special-mode の q 全体で効く） |

## Miscellaneous

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T047 | M-q（fill-paragraph） | 済 | 役B: 中核の検査で確認（窓は未確認）。fill-paragraph を実装。features.md §13 の例 2 件・fill-column・取り消し・読み取り専用。nem.mac は `//` だけの段落を M-q で消す（EditingExtras.swift）ので、nem.win は消さない（nem.mac を直す提案） |
| T048 | M-x revert-buffer | 済 | 役B: 中核の検査で確認（窓は未確認）。M-x revert-buffer で読み直し・ポイントを保つ・ファイルの無いバッファは誤り。g が *grep*・*Buffer List* でも読み直すように足した（検査済み。*compilation*・*Customize* も同じ口だが個別の検査は無い。*compilation* の窓の出力は T031 に依存） |
| T049 | M-/（dabbrev。前 → 後ろ → ほかのバッファ） | 済 | 役B: 中核の検査で確認（窓は未確認）。dabbrev-expand を実装。前（近い順）→ 後ろ → ほかのバッファ。尽きたら元に戻して nem.mac と同じ文言 |

## Query Replace

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T050 | M-%（query-replace） | 済 | 窓で確認（撮影）: M-% → 「Query replace: 」→ 「Query replace foo with: 」→「Query replacing foo with BAR: (? for help)」。対話中のキーでカーソルが窓で動かない不具合を直した（中核の検査も追加）。答えは履歴 replace に入り、C-x u 1 回で全部戻る（中核の検査）。残り: 窓はいまの一致を強調しない（nem.mac は searchHighlight で強調。中核の値は extras->queryReplace.state()->match。描画は src/NemWin の持ち場） |
| T051 | M-C-%（正規表現の query-replace） | 不具合 | 票: 窓で C-M-% を押すと「C-M-5 is undefined」になる（撮影で確認）。src/NemWin/KeyTranslate.cpp の keepShiftInChar が Ctrl を含む組で偽になり、記号の Shift が落ちる（keys.md は C-M-%）。窓側の持ち場なので未修正。置換そのものは M-x query-replace-regexp を窓で撮って確認（問い・エコー・$1 $2 で one → eno）。C-M-% の経路と $1 は中核の検査で確認 |
| T052 | 応答 SPC（置換して次へ） | 済 | 窓で確認（撮影）: SPC で置換して次へ |
| T053 | 応答 `,`（置換して留まる） | 済 | 窓で確認（撮影）: , で置換して「(replaced — SPC for next)」、カーソルは置換した所の後ろ |
| T054 | 応答 DEL（飛ばす） | 済 | 窓で確認（撮影）: DEL で飛ばして次へ |
| T055 | 応答 !（残りをすべて置換） | 済 | 窓で確認（撮影）: ! で残りを置換し「Replaced 4 occurrences」 |
| T056 | 応答 ^（前の一致へ戻る） | 済 | 窓で確認（撮影）: DEL の後の ^ で一つ前の一致へ戻り、続く ! がそこから置換 |
| T057 | 応答 RET（終了） | 済 | 窓で確認（撮影）: RET で終わり「Replaced 1 occurrence」。改行は入らない |

## Registers

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T058 | C-x r s（領域をレジスタへ） | 済 | 窓で確認（撮影）: C-SPC M-f C-x r s a。問いは「Copy to register: 」（中核の検査）。残り: 窓は修飾つきのキーを黙って捨て、「レジスタには 1 文字を使います: <キー>」を出さない（コードを読んだだけ・窓側） |
| T059 | C-x r i（レジスタを挿入） | 済 | 窓で確認（撮影）: C-x r i a で写した文字列が入り、ポイントは入れた頭 |
| T060 | C-x r SPC（位置を記録） | 済 | 窓で確認（撮影）: C-x r SPC で「Point to register: 」が出る（SPC の文字が名前に吸い込まれない）。b で記録 |
| T061 | C-x r j（位置へ飛ぶ） | 済 | 窓で確認（撮影）: M-> の後 C-x r j b で記録した位置へ戻る |

## Shells

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T062 | M-x shell（= M-x terminal。ConPTY） | 着手中 | 役C: 窓で M-x shell（ConPTY の端末）を確認中 |
| T063 | M-!（shell-command） | 済 | 窓で確認（撮影）: M-! → 「Shell command: 」→ echo の 1 行の出力がエコーに出る。必須の引数に collect が無くキーから呼べなかった不具合を直した（3f24dfd）。履歴 shell-command。時間切れが孫プロセスに効かず戻らない不具合も直した（中核の検査）。C-u M-! は T066 |
| T064 | M-\|（shell-command-on-region） | 済 | 窓で確認（撮影）: C-x h M-| sort → *Shell Command Output* が別の窓に出て並び替わった 3 行、元の領域はそのまま。引数を尋ねない不具合を直した（3f24dfd）。注意: Windows の sort.exe は短い LF だけの入力で ?? を返す（OS の道具の癖。nem を通さず cmd で流しても同じ） |
| T065 | C-u M-\|（結果で領域を置換） | 済 | 窓で確認（撮影）: C-x h C-u M-| sort → 領域が並び替えた出力に置き換わる。引数を尋ねない不具合を直した（3f24dfd）。マークとポイントの位置は中核の検査で確認 |
| T066 | C-u M-!（結果を挿入） | 済 | 窓で確認（撮影）: C-u M-! echo inserted → 出力がポイントに入り、ポイントは入れた頭に残る。引数を尋ねない不具合を直した（3f24dfd）。マークの位置は中核の検査で確認 |

## International（文字コード・改行）

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T067 | C-x RET f（文字コード。UTF-8・CP932） | 着手中 | 役C: 尋ねずに何もしなかった不具合を直した（3f24dfd。nem.mac の askCoding と同じ問いと補完）。中核の検査で保存したバイト列を確認（cp932 + CR LF、utf-8 の BOM + LF）。窓は確認中 |
| T068 | C-x RET r（改行。LF・CRLF） | 着手中 | 役C: 尋ねずに判定し直すだけだった不具合を直した（3f24dfd）。C-x RET r は文字コードを指定した読み直しで、改行は判定し直す（-dos・-unix は捨てる）。改行の指定は C-x RET f の -dos・-unix。中核の検査で確認。窓は確認中 |

## Keyboard Macros

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T069 | C-x (（記録開始） | 着手中 | 役D: 実装を直して中核の検査（キー列）で確認中 |
| T070 | C-x )（記録終了） | 着手中 | 役D: 実装を直して中核の検査（キー列）で確認中 |
| T071 | C-x e（実行。e で繰り返し） | 着手中 | 役D: 実装を直して中核の検査（キー列）で確認中 |
| T072 | C-u C-x (（追記） | 着手中 | 役D: 中核の検査（キー列）で確認中 |
| T073 | M-x name-last-kbd-macro | 着手中 | 役D: 実装を直して中核の検査（一時フォルダの macros.json）で確認中 |
| T074 | F3（記録開始） | 着手中 | 役D: 中核の検査（キー列）で確認中 |
| T075 | F4（記録終了・実行） | 着手中 | 役D: 中核の検査（キー列）で確認中 |

## Simple Customization

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T076 | M-x customize | 着手中 | 役D: *Customize* の移動・保存先・顔の接続を修正中 |

## Getting Help

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T077 | M-x の TAB・SPC 補完 | 着手中 | 役D: M-x の補完の表を中核の検査で確認中。TAB・SPC の動きは窓の側 |
| T078 | `<f1>` k（describe-key） | 着手中 | 役D: C-h は DEL のまま。describe-command の表が古いままになる不具合を修正中 |
| T079 | `<f1>` c（describe-key-briefly） | 着手中 | 役D: 中核の検査で確認中 |
| T080 | `<f1>` w（where-is） | 着手中 | 役D: where-is が後から登録するコマンドを知らない不具合を修正中 |
| T081 | `<f1>` x（describe-command） | 着手中 | 役D: 引数・戻り値・記録の欄が出ない不具合を修正中 |
| T082 | `<f1>` o（describe-symbol） | 着手中 | 役D: nem.mac に describe-symbol は無く、<f1> o・<f1> v は describe-option（Help.swift・features.md §15）。全体キーマップのとおり |
| T083 | `<f1>` a（apropos） | 着手中 | 役D: apropos を OS の ICU に替える修正中 |
| T084 | `<f1>` m（describe-mode） | 着手中 | 役D: *Help* に出ない不具合を修正中 |
| T085 | `<f1>` b（describe-bindings） | 着手中 | 役D: *Help* に出ない不具合を修正中 |
| T086 | `<f1>` t（nem の基本の操作の一覧） | 着手中 | 役D: help-with-tutorial（*nem Survival Card*）を実装中 |

## 対象外（保留・除外）

- ⏸ 保留: Tags（M-. / M-,・後で LSP）、Rectangles（C-x r r k y t o c）、`~`（Dired のバックアップ印）、Info（C-h i）、C-z、query-replace の C-r、入力方式（C-\）、Emacs 流の正規表現、ispell 系、ほかの文字コード・find-file-literally・set-language-environment
- ⛔ 基本から外す: Mail（rmail）
