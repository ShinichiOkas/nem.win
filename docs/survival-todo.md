# サバイバルガイド キー操作 TODO（nem.win）

出典: `external/nem.mac/docs/survival.md`（GNU Emacs Survival Card v31 を基本とする。師匠 2026-11-29）。
対象は ✅（基本に含める）の操作を 1 件ずつ。⏸ 保留・⛔ 除外の項目は末尾に別掲。

## 進捗（更新するたびに数え直す）

- 全 86 件 + 利用者報告 2 件（R01・R02）
- 済（撮影または selftest で確認済み）: 50 件
- 不具合: 2 件（T031・T051）
- 未実装（登録簿にコマンドが無い・implemented:false）: 3 件（T007・T019・T086）
- 着手中（裏の役）: 14 件（T001〜T005・T008・T012〜T016・T062・T067〜T068）+ 報告 2 件
- 未確認（nem.win での実装状況をまだ確かめていない）: 17 件（T069〜T085）

確かめの土台（2026-11-30）: `nem-selftest` 1024/1024 通過。`nem-spec --registry` の出力（コマンド 196 件・未実装 3 件: save-buffers-kill-terminal・scroll-down-command・scroll-up-command）と全体キーマップ（136 件）を表と突き合わせた。`spec-diff.py` は nem.mac との食い違いを 85 件出す（顔の style の形・戻り値の型・未登録コマンドなど。個別は各項目の備考）。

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
| R01 | リージョン選択がハイライトされない | 着手中 | 描画側（DirectWrite）で mark〜point を塗る |
| R02 | C-e で行末に飛ばないことがある | 着手中 | 中核は正常（キー列台本で C-e → 行末 point 7）。WM_CHAR 読み捨て（main.cpp）の窓側の経路は未確認 |

## Running

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T001 | C-x C-c（終了） | 着手中 | 未保存バッファがあれば確認 |
| T002 | C-x C-f（find-file） | 着手中 | 「Find file: 」の表示は撮影済み。RET 後は未確認 |
| T003 | C-x C-s（save-buffer） | 着手中 | |
| T004 | C-x k（kill-buffer） | 着手中 | |
| T005 | C-g（keyboard-quit） | 着手中 | |
| T006 | C-x u（undo） | 済 | キー列台本: C-k → C-x u で元に戻る |

## Moving About

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T007 | C-l（recenter） | 未実装 | キー C-l は recenter-top-bottom に割り当て済みだが、コマンドが登録簿に無い |
| T008 | C-x b（switch-to-buffer） | 着手中 | |
| T009 | M-<（バッファ先頭） | 済 | キー列台本: M-< で point 0 |
| T010 | M->（バッファ末尾） | 済 | キー列台本: M-> で point 26（末尾） |
| T011 | M-g M-g（goto-line） | 済 | キー列台本: M-g M-g → 2 RET で point 2 |

## Multiple Windows

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T012 | C-x 0（delete-window） | 着手中 | |
| T013 | C-x 1（delete-other-windows） | 着手中 | |
| T014 | C-x 2（split-window-below） | 着手中 | |
| T015 | C-x 3（split-window-right） | 着手中 | |
| T016 | C-x o（other-window） | 着手中 | |

## Regions

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T017 | C-SPC（set-mark） | 済 | キー列台本: C-SPC → M-f → C-w で領域が切れる。ハイライトは R01 |
| T018 | C-x h（バッファ全体を選ぶ） | 済 | キー列台本: C-x h → M-w → M-> → C-y で全体が複製される |
| T019 | M-h（段落を選ぶ） | 未実装 | キー M-h は mark-paragraph に割り当て済みだが、コマンドが登録簿に無い |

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
| T031 | M-x compile | 不具合 | 窓で出力が届かない疑い: `CompileEngine::pump()` の呼び出し元が Compile.cpp 以外に無い（grep 確認）。台本でもヘッダ 5 行のまま完了行が来ない。直し方案: NemWin の WM_TIMER で `editor.compile->pump()` を呼び再描画（main.cpp は別の役が編集中のため未着手）。selftest の waitAll 経由の出力・完了行は通る |
| T032 | C-c C-c（compile 出力から行へ） | 済 | キー列台本: *grep* の結果行（4 行目）で C-c C-c → a.txt が別の窓に開き point 4（行 2 の位置）。echo は結果行 |
| T033 | `` C-x ` ``（next-error） | 済 | キー列台本（grep-command を `findstr /s /n` にして）: C-x ` → a.txt、続けて C-x ` → b.txt が別の窓に開く。M-g n も同じ。注意: 設定項目 grep-command の既定値が `grep -rnHI --exclude-dir=.git -e`（Options.cpp:306）のままで、Windows には無いため既定のままだと「見つかりません」になる。Grep.cpp の defaultGrepCommand（W-5: git grep -n か findstr）と食い違う。Options.cpp は別の担当との衝突を避けるため未着手 |

## Dired

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T034 | C-x d（dired） | 済 | 役B: 中核の検査で確認（窓は未確認）。C-x d が「Dired (directory): 」で尋ねず誤りになる不具合を直した。ポイントは `..` の次の名前の頭（41 桁目）。閉じた後の開き直しで空になる不具合・default-directory が一覧の場所でない不具合も直した |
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
| T069 | C-x (（記録開始） | 未確認 | |
| T070 | C-x )（記録終了） | 未確認 | |
| T071 | C-x e（実行。e で繰り返し） | 未確認 | |
| T072 | C-u C-x (（追記） | 未確認 | |
| T073 | M-x name-last-kbd-macro | 未確認 | |
| T074 | F3（記録開始） | 未確認 | |
| T075 | F4（記録終了・実行） | 未確認 | |

## Simple Customization

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T076 | M-x customize | 未確認 | |

## Getting Help

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T077 | M-x の TAB・SPC 補完 | 未確認 | |
| T078 | `<f1>` k（describe-key） | 未確認 | C-h は DEL のまま |
| T079 | `<f1>` c（describe-key-briefly） | 未確認 | |
| T080 | `<f1>` w（where-is） | 未確認 | |
| T081 | `<f1>` x（describe-command） | 未確認 | |
| T082 | `<f1>` o（describe-symbol） | 未確認 | 全体キーマップでは `<f1> o` は describe-option に割り当て済み（nem.mac の describe-symbol との対応は未突き合わせ） |
| T083 | `<f1>` a（apropos） | 未確認 | |
| T084 | `<f1>` m（describe-mode） | 未確認 | |
| T085 | `<f1>` b（describe-bindings） | 未確認 | |
| T086 | `<f1>` t（nem の基本の操作の一覧） | 未実装 | キー `<f1> t` は help-with-tutorial に割り当て済みだが、コマンドが登録簿に無い |

## 対象外（保留・除外）

- ⏸ 保留: Tags（M-. / M-,・後で LSP）、Rectangles（C-x r r k y t o c）、`~`（Dired のバックアップ印）、Info（C-h i）、C-z、query-replace の C-r、入力方式（C-\）、Emacs 流の正規表現、ispell 系、ほかの文字コード・find-file-literally・set-language-environment
- ⛔ 基本から外す: Mail（rmail）
