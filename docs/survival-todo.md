# サバイバルガイド キー操作 TODO（nem.win）

出典: `external/nem.mac/docs/survival.md`（GNU Emacs Survival Card v31 を基本とする。師匠 2026-11-29）。
対象は ✅（基本に含める）の操作を 1 件ずつ。⏸ 保留・⛔ 除外の項目は末尾に別掲。

## 進捗（更新するたびに数え直す）

- 全 86 件 + 利用者報告 2 件（R01・R02）
- 済（撮影または selftest で確認済み）: 86 件 + 報告 2 件
- 不具合: 0 件（上の表の項目の中。表の外で見つけた未着手の票は下の「残り・見つけた不具合」に 21 件。【解消】の行は数えない。2026-11-30 役J で数え直し）
- 未実装（登録簿にコマンドが無い・implemented:false）: 0 件
- 着手中（裏の役）: 0 件
- 未確認（nem.win での実装状況をまだ確かめていない）: 0 件
- 確かめ方の内訳（全 88 行の備考を数えた。2026-11-30 役F）: 「窓で確認」を含む行 88 件（T 86・R 2）／中核の検査だけの行 0 件／区別が備考から分からない行 0 件。中核の検査・キー列台本の併記がある行は 56 件で、うち T006・T020〜T030 の 12 件は役F が行の操作を窓で確かめた（キー列台本は以前の確かめ方。T020〜T025 の OS のクリップボードとの受け渡しは未確認）。残り 44 件は、行の中の一部の振る舞いが中核の検査だけのことがある（どれかは各行の備考）

確かめの土台（2026-11-30 役F。bb399f7 で測定）: `nem-selftest` は 1404/1404 通過、共通台本（`nem-spec --conformance`）は 21/21。同じビルドの `nem-spec --registry` の出力は、コマンド 219 件・未実装（implemented:false）1 件（siri。この表の対象の操作ではない）・全体キーマップ 136 件・ミニバッファのキーマップ 10 件。備考の「キー列台本」「selftest」「中核の検査」は窓を使わない検査で確認したことを指し、「窓で確認」は nem.exe を起こしてキー列を窓へ送り、撮影（`scripts/snapshot.ps1`）やファイルの中身で確かめたことを指す。打鍵は窓へ直接送るので、実機の IME を通る経路は「窓で確認」に含まない。`external/nem.mac/scripts/spec-diff.py` の nem.mac との食い違いは必須 61 件・報告だけ 4 件（初回の測定は 85 件。内訳は下の「残り」）。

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
| R01 | リージョン選択がハイライトされない | 済 | 役A: 窓で確認。C-SPC の後の移動・C-x h・M-h で mark〜point が行末の文字まで塗られ、2 窓に分けても塗るのは選んでいる窓だけ（nem.mac と同じ）。原因は塗りの位置を書記素の位置と UTF-16 のオフセットで取り違えていたことと、先頭行の 1 始まり／0 始まりの取り違え（47fd1f8） |
| R02 | C-e で行末に飛ばないことがある | 済 | 役A: 窓で確認（b9b4f6f まで）。絵文字・VS16・結合文字を含む行、100 行の末尾、150 桁を超える行（その行だけ横へ送り左端に $。左右分割でも同じ）で C-e → 打った文字が行末に入る。原因は、位置の単位の取り違え・窓がスクロールしない・長い行でカーソルが描かれない・VS16 の絵文字で 1 桁ずれる、の 4 つ。IME に食われる経路の修正（5efd7a8）は、実機の IME を入れた状態では未確認（撮影の打鍵は窓へ直接送るため通らない）。長い行の横送りは nem.mac に無い（右端で切れる）。ミニバッファの中の件（役G）: C-e を含む移動と削除のキーは、ミニバッファの中では効かなかった（窓の入力欄のカーソルが末尾に固定で、C-a も効かない。報告がこの場面を含むかは分からない）。中核のミニバッファに直し、窓で確認（撮影: M-x abc の後に C-a で頭へ、C-e で末尾へ戻り、打った文字がそこに入る） |

## Running

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T001 | C-x C-c（終了） | 済 | 役A: 窓で確認（47fd1f8）。未保存なし → 終了（exit 0）。未保存あり → 「Modified buffers exist (quit.txt); exit anyway? (yes or no) 」が出て、yes RET で終了（exit 0・ファイルは書き換わらない）、no RET で残る |
| T002 | C-x C-f（find-file） | 済 | 役A: 窓で確認（47fd1f8）。C-x C-f → パスを打って RET でファイルが開く |
| T003 | C-x C-s（save-buffer） | 済 | 役A: 窓で確認（47fd1f8）。C-x C-s の後のファイルの中身をバイト列で確認（編集が書かれ、改行は LF のまま）。echo は Wrote …。役E: ファイルの無いバッファの C-x C-s は誤り（path を与える）になっていた。「File to save in: 」と尋ねるように直し、窓で確認（撮影で問い、初期値の後ろに名前を足して RET、書いたファイルのバイト列）。起動直後の *scratch* にディレクトリが無く初期値が空だった点も直した。M-p・M-n は窓でも効くように直した（ミニバッファのキーマップを引いていなかった）。初期値のパスが長いと打っている所が右へ切れていたのは役F が直し、窓で確認（問いを残して入力を横へ送り左端に $。カーソルと [No match] が見える。ca84146） |
| T004 | C-x k（kill-buffer） | 済 | 役A: 窓で確認。C-x k → RET で既定（いまのバッファ）が閉じ、*scratch* に替わる（b9b4f6f で NemWin が requireMatch の空の入力を受けるように修正） |
| T005 | C-g（keyboard-quit） | 済 | 役A: 窓で確認（47fd1f8）。前置き C-x の途中の C-g と、ミニバッファ（Find file:）の C-g で Quit |
| T006 | C-x u（undo） | 済 | キー列台本: C-k → C-x u で元に戻る。役F: 窓で確認（撮影と保存したバイト列: C-k → C-x u で行が戻る）。エコー Undo が出ていなかったので直し、撮影で確認。取り消して保存時の本文に戻っても ** のままなのは仕様どおり（concepts.md §2.6・W-16） |

## Moving About

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T007 | C-l（recenter） | 済 | 役A: 窓で確認。C-l の前後を撮影し、ポイントの行が窓の中央へ来る（コマンドは df6225f、窓が効くようになったのは 47fd1f8） |
| T008 | C-x b（switch-to-buffer） | 済 | 役A: 窓で確認（47fd1f8）。C-x b → 名前 RET で新しいバッファに切り替わり、打った文字が入る |
| T009 | M-<（バッファ先頭） | 済 | 役A: 窓で確認（M-> の後 M-< で先頭へスクロールし、打った文字が 1 行目の頭に入る）。中核はキー列台本でも確認 |
| T010 | M->（バッファ末尾） | 済 | 役A: 窓で確認（100 行のファイルで末尾へスクロールし、打った文字が末尾に入る）。中核はキー列台本でも確認 |
| T011 | M-g M-g（goto-line） | 済 | 役A: 窓で確認（M-g M-g → 70 RET で 70 行目が中央に出て、打った文字がその行の頭に入る）。中核はキー列台本でも確認 |

## Multiple Windows

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T012 | C-x 0（delete-window） | 済 | 役A: 窓で確認（47fd1f8）。上下と左右に分けた窓の 1 つが閉じ、残りの窓が広がる。操作の後もエコーに C-x- が残る不具合は b9b4f6f で修正し、窓で確認 |
| T013 | C-x 1（delete-other-windows） | 済 | 役A: 窓で確認（47fd1f8）。窓が 1 つになる |
| T014 | C-x 2（split-window-below） | 済 | 役A: 窓で確認（47fd1f8）。上下に分かれ、窓ごとに別の位置へスクロールする |
| T015 | C-x 3（split-window-right） | 済 | 役A: 窓で確認（47fd1f8）。左右に分かれ、区切り線とモードラインが各窓に出る |
| T016 | C-x o（other-window） | 済 | 役A: 窓で確認（47fd1f8）。選んでいる窓が替わり（塗りのカーソルと太字のモードライン）、打った文字はその窓に入る |

## Regions

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T017 | C-SPC（set-mark） | 済 | 役A: 窓で確認（C-SPC → M-f 3 回で mark〜point が塗られる。2 窓に分けても塗るのは選んでいる窓だけ）。中核はキー列台本でも確認（C-SPC → M-f → C-w で領域が切れる） |
| T018 | C-x h（バッファ全体を選ぶ） | 済 | 役A: 窓で確認（C-x h で全体が塗られ、ポイントは先頭）。中核はキー列台本でも確認 |
| T019 | M-h（段落を選ぶ） | 済 | 役A: 窓で確認（段落の中で M-h → その段落の行が塗られ、ポイントは段落の頭）。コマンドは df6225f |

## Killing and Copying

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T020 | C-w（kill-region） | 済 | キー列台本: 領域が消え、buffer-string が期待どおり。役F: 窓で確認（撮影と保存したバイト列: C-SPC M-f C-w → C-x C-s で「 two three」）。撮影の nem は OS のクリップボードにつながない（NEM_NO_CLIPBOARD）ので、OS との受け渡しは窓では未確認 |
| T021 | M-w（copy-region） | 済 | キー列台本: M-w の後 C-y で末尾に複製。役F: 窓で確認（撮影と保存したバイト列: C-SPC M-f M-w で領域の強調が消え、M-> C-y で末尾に複製）。エコー Saved text from region が出ていなかったので直し、撮影で確認。OS のクリップボードとの受け渡しは窓では未確認（NEM_NO_CLIPBOARD） |
| T022 | C-k（kill-line） | 済 | キー列台本: 行の中身が消え、C-y で戻る。役F: 窓で確認（撮影と保存したバイト列: C-k で行の中身が消えてモードラインが **、C-k C-k で行ごと消える）。OS のクリップボードとの受け渡しは窓では未確認（NEM_NO_CLIPBOARD） |
| T023 | M-DEL（kill-word 後ろ） | 済 | キー列台本: 末尾で M-DEL → 「one two 」。役F: 窓で確認（撮影と保存したバイト列: C-e M-DEL → 「one two 」）。OS のクリップボードとの受け渡しは窓では未確認（NEM_NO_CLIPBOARD） |
| T024 | C-y（yank） | 済 | キー列台本: C-k → C-y で元の文字列。役F: 窓で確認（撮影と保存したバイト列: C-k → C-n C-e C-y で別の行の末尾に貼れる）。OS のクリップボードからの貼り付けは窓では未確認（NEM_NO_CLIPBOARD） |
| T025 | M-y（yank-pop） | 済 | キー列台本: C-k C-n C-k → C-y M-y で 1 つ前の kill に替わる。役F: 窓で確認（撮影と保存したバイト列: C-k C-n C-k → M-> C-y M-y で 1 つ前の kill に替わる）。kill ring だけで確認（NEM_NO_CLIPBOARD） |

## Searching

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T026 | C-s（isearch-forward） | 済 | キー列台本: C-s t w o で point 7。役F: 窓で確認（撮影: C-s two で一致が黄で強調され「I-search: two」、もう一度 C-s で次の一致。無い語を足すと「Failing I-search: twoq」。C-g で「Quit」が出て、打った文字が始めた位置に入る〈保存したバイト列〉） |
| T027 | C-r（isearch-backward） | 済 | キー列台本: 末尾から C-r o n e で point 0。役F: 窓で確認（撮影: M-> C-r two で後ろの一致を強調して「I-search backward: two」、もう一度 C-r で前の一致。C-g で「Quit」が出て、打った文字が末尾に入る〈保存したバイト列〉） |
| T028 | RET（isearch の確定） | 済 | キー列台本: RET で検索を抜け、point 7 のまま。役F: 窓で確認（撮影: RET で強調が消えて「Mark saved where search started」。打った文字は一致の直後に入る〈保存したバイト列〉） |
| T029 | M-C-s（正規表現の isearch。ICU の書き方） | 済 | キー列台本: C-M-s [0-9]+ で point 6。役F: 窓で確認（撮影: C-M-s [0-9]+ で 123 を強調して「Regexp I-search: [0-9]+」。RET の後に打った文字は 123 の直後に入る〈保存したバイト列〉） |
| T030 | M-C-r（正規表現の逆向き isearch） | 済 | キー列台本: C-M-r o[0-9] で point 2。役F: 窓で確認（撮影: M-> C-M-r o[0-9] で o2 を強調して「Regexp I-search backward: o[0-9]」。RET の後に打った文字は o2 の頭に入る〈保存したバイト列〉） |

## Compiling

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T031 | M-x compile | 済 | 役A: 窓で確認。M-x compile → 「Compile command: 」（既定のコマンドが入力欄に入る。022bcbb で追加）→ 実行中の出力が順に届き、完了行と echo（エラー・警告 2 件）まで出る（b9b4f6f の主窓のタイマーで pump）。一時フォルダの make.bat で確認。M-x grep も窓で確認（「Run grep (like this): git grep -n 」→ findstr に打ち替えて 2 件と完了行 → C-x ` で 1 件目へ） |
| T032 | C-c C-c（compile 出力から行へ） | 済 | 役A: 窓で確認（*compilation* の窓で b.txt:3 の行に移り C-c C-c → b.txt が別の窓に開き 3 行目。echo は誤りの行）。中核はキー列台本でも確認（*grep* の結果行） |
| T033 | `` C-x ` ``（next-error） | 済 | 役A: 窓で確認（compile の完了後に C-x ` で a.txt の 2 行目、もう 1 回で b.txt の 3 行目が別の窓に開く）。M-g n と grep の結果の next-error は中核のキー列台本で確認。役F: M-g n・M-g p も窓で確認（撮影: compile の誤り 2 件で C-x ` → M-g n で 4 行目、M-g p で 2 行目に打った文字が入る）。grep の結果の next-error は中核の検査のまま |

## Dired

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T034 | C-x d（dired） | 済 | 役B: 窓で確認（撮影: C-x d RET で一覧が出て、カーソルは a.txt の頭。モードラインの (Dired) は役A が 5fbca3c で出し、撮影で確認）・中核の検査でも確認。C-x d が「Dired (directory): 」で尋ねず誤りになる不具合を直した。ポイントは `..` の次の名前の頭（41 桁目）。閉じた後の開き直しで空になる不具合・default-directory が一覧の場所でない不具合も直した |
| T035 | d（削除の印） | 済 | 役B: 窓で確認（撮影: d で a.txt・ab.txt に D が付き次の行へ。1 文字キーが窓で効かなかった不具合は役A の b9b4f6f で解消）・中核の検査でも確認。d で D が付き次の行へ。`..` には付けない。C-u 2 d で 2 行。役F: C-u 2 d も窓で確認（撮影: 2 行に D が付き次の行へ） |
| T036 | u（印を外す） | 済 | 役B: 窓で確認（撮影: u で b.txt の印が外れ次の行へ）・中核の検査でも確認。u で印が外れ次の行へ。ほかの印は残る |
| T037 | x（印を実行。ごみ箱へ移す） | 済 | 役B: 窓で確認（撮影: S: ドライブで d → x で「Move to Trash <名前>? (yes or no) 」→ yes で「Moved to Trash 1 file」。実体が S:\$RECYCLE.BIN に入り中身も一致。自分の項目だけ消した）・中核の検査でも確認。注意: 途中で利用者の ~/.nem/custom.json に delete-by-moving-to-trash:false（検査の値が残ったとみられる）を見つけて知らせ、呼び出し元が別名にして無効化した。以後の撮影と検査は NEM_HOME を一時フォルダに向ける。「Move to Trash <名前\|N files>? (yes or no) 」（nil なら「Delete …」）→ yes でごみ箱へ。実際に %TEMP%（C:）のファイルとフォルダがごみ箱（$Recycle.Bin）に入ることを確かめ、検査の項目だけ後で消した。ごみ箱を使えない場所のものは消さずに失敗する歯止めを足した（その拒む側の経路は、試せる場所が無く未確認） |
| T038 | C（コピー） | 済 | 役B: 窓で確認（撮影: C の問いに名前を打って RET → copied.txt が一覧に出て「Copied a.txt → …」。中身も一致。フォルダ宛て・既存・自分の中は中核の検査）・中核の検査でも確認。C が尋ねない不具合と、写した後に解放済みの項目を読む不具合を直した。相対の行き先・フォルダ宛て・中身ごと・既存は断る。自分の中への写しは断る（終わらないため） |
| T039 | g（再読み込み） | 済 | 役B: 窓で確認（撮影: M-! で作ったファイルが g で一覧に出る。D の印とカーソルの名前は保つ）・中核の検査でも確認。g で読み直し、印とポイントの名前を保つ。無くなった名前の印は捨てる |
| T040 | f（ファイルを開く） | 済 | 役B: 窓で確認（撮影: n → f で ab.txt が同じ窓に開く）・中核の検査でも確認。別の窓に開いていたのを nem.mac と同じ同じ窓に直した。開いているファイルはポイントを保つ |
| T041 | s（並び替え） | 済 | 役B: 窓で確認（撮影: s で新しい順に並び、印とカーソルの名前は保つ。役A: モードラインがモード名を出すようになり（5fbca3c）、開いた直後は (Dired)、s の後は (Dired by date) を撮影で確認（by の表示は nem.mac と同じく s を押してから））・中核の検査でも確認。日付順（新しい順）と名前順。エコーをやめ、nem.mac と同じくモードラインに by date / by name を足すようにした |
| T042 | RET（開く） | 済 | 役B: 窓で確認（撮影: sub/ の上で RET → sub/ の一覧が同じ窓に出て、カーソルは inner.txt。ファイルの上の RET と `..` は中核の検査）・中核の検査でも確認。ファイルは同じ窓、フォルダは Dired、`..` は親 |
| T043 | n（次の行） | 済 | 役B: 窓で確認（撮影: n でカーソルが次の名前の頭へ。C-u 3 n と SPC・C-n・↓ は中核の検査）・中核の検査でも確認。n・SPC・C-n・↓・C-u 3 n。名前の頭（41 桁目）に置くよう直した（以前は行頭）。末尾で止まる。役F: C-n・↓ も窓で確認（撮影: 名前の頭の桁を保って次の行へ）。SPC・C-u 3 n は中核の検査のまま |
| T044 | p（前の行） | 済 | 役B: 窓で確認（撮影: p でカーソルが前の名前の頭へ。C-p・↑ は中核の検査）・中核の検査でも確認。p・C-p・↑。`..` で止まる。役F: C-p・↑ も窓で確認（撮影: 前の行の名前の頭へ） |
| T045 | ^（親ディレクトリ） | 済 | 役B: 窓で確認（撮影: sub/ で ^ → 親の一覧に戻り、カーソルは sub/ の上）・中核の検査でも確認。親の一覧で、いたフォルダの名前にポイントを置く |
| T046 | q（閉じる） | 済 | 役B: 窓で確認（撮影: Dired で q → 前のバッファ a.txt が出る。一覧の最も古い側へ回ることは中核の検査）・中核の検査でも確認。quit-window を実装。前のバッファを出し、外したバッファを一覧の最も古い側へ回す（special-mode の q 全体で効く） |

## Miscellaneous

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T047 | M-q（fill-paragraph） | 済 | 役B: 窓で確認（撮影: M-q で 1 行の長い // コメントが 70 桁以内の 2 行になり、続きの行にも // 。ポイントは末尾）・中核の検査でも確認。fill-paragraph を実装。features.md §13 の例 2 件・fill-column・取り消し・読み取り専用。`//` のように印だけの段落は M-q で消える。nem.mac の現状に揃えた（W-16）。Emacs は消さないので、nem.mac と両方を直すのが提案 |
| T048 | M-x revert-buffer | 済 | 役B: 窓で確認（撮影: 打ち足してから M-x revert-buffer で元の本文に戻り、ポイントの位置は保ち、「Reverted a.txt (utf-8-unix)」）・中核の検査でも確認。M-x revert-buffer で読み直し・ポイントを保つ・ファイルの無いバッファは誤り。g が *grep*・*Buffer List* でも読み直すように足した（検査済み。*compilation*・*Customize* も同じ口だが個別の検査は無い。*compilation* の窓の出力は T031 に依存） |
| T049 | M-/（dabbrev。前 → 後ろ → ほかのバッファ） | 済 | 役B: 窓で確認（撮影: foo の後で M-/ を 2 回 → fooqux の次の候補 foobar。ほかのバッファ・尽きたときの文言は中核の検査）・中核の検査でも確認。dabbrev-expand を実装。前（近い順）→ 後ろ → ほかのバッファ。尽きたら元に戻して nem.mac と同じ文言 |

## Query Replace

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T050 | M-%（query-replace） | 済 | 窓で確認（役C・役A）: M-% → 「Query replace: 」→ 「Query replace foo with: 」→「Query replacing foo with BAR: (? for help)」、応答キーも効く（T052〜T057）。役A: いまの一致を黄で強調するようにした（5fbca3c。nem.mac の searchHighlight。isearch の一致も同じ）。query-replace の 2 件目の一致と isearch の一致が塗られるのを撮影で確認。答えは履歴 replace に入り、C-x u 1 回で全部戻る（中核の検査） |
| T051 | M-C-%（正規表現の query-replace） | 済 | 役A: 窓側を修正（b9b4f6f。Ctrl を含む組でも記号は Shift 後の字にする。C-_ も同じ原因で直った）し、窓で確認（C-M-% → 「Query replace regexp: 」→ [a-z]+([0-9]) → n$1 → ! で 3 件を置換）。M-x query-replace-regexp の窓の確認と、$1 の中核の検査は役C |
| T052 | 応答 SPC（置換して次へ） | 済 | 窓で確認（撮影）: SPC で置換して次へ |
| T053 | 応答 `,`（置換して留まる） | 済 | 窓で確認（撮影）: , で置換して「(replaced — SPC for next)」、カーソルは置換した所の後ろ |
| T054 | 応答 DEL（飛ばす） | 済 | 窓で確認（撮影）: DEL で飛ばして次へ |
| T055 | 応答 !（残りをすべて置換） | 済 | 窓で確認（撮影）: ! で残りを置換し「Replaced 4 occurrences」 |
| T056 | 応答 ^（前の一致へ戻る） | 済 | 窓で確認（撮影）: DEL の後の ^ で一つ前の一致へ戻り、続く ! がそこから置換 |
| T057 | 応答 RET（終了） | 済 | 窓で確認（撮影）: RET で終わり「Replaced 1 occurrence」。改行は入らない |

## Registers

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T058 | C-x r s（領域をレジスタへ） | 済 | 窓で確認（撮影）: C-SPC M-f C-x r s a。問いは「Copy to register: 」（中核の検査）。役A: 窓が修飾つきのキーを黙って捨てていたのを直し（5fbca3c）、C-x r SPC → C-a で「レジスタには 1 文字を使います: C-a」が出るのを撮影で確認 |
| T059 | C-x r i（レジスタを挿入） | 済 | 窓で確認（撮影）: C-x r i a で写した文字列が入り、ポイントは入れた頭 |
| T060 | C-x r SPC（位置を記録） | 済 | 窓で確認（撮影）: C-x r SPC で「Point to register: 」が出る（SPC の文字が名前に吸い込まれない）。b で記録 |
| T061 | C-x r j（位置へ飛ぶ） | 済 | 窓で確認（撮影）: M-> の後 C-x r j b で記録した位置へ戻る |

## Shells

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T062 | M-x shell（= M-x terminal。ConPTY） | 済 | 窓で確認（撮影）: M-x shell → *shell*（Term:char）で PowerShell 7.6 が起動し、echo の出力が出る。terminal の command は既定のシェルに渡すよう直した（64fd891。組んだコマンド行は中核の検査で確認・窓では command 付きは未撮影）。役A: 窓で確認（C-c C-j でモードラインが Term:copy、C-c C-k で Term:char に戻り打った echo が通る。80 行の出力で末尾が見え続け、上下に分けても大きさが追従する） |
| T063 | M-!（shell-command） | 済 | 窓で確認（撮影）: M-! → 「Shell command: 」→ echo の 1 行がエコーに出る。末尾 & は *Async Shell Command* の端末で走り出力が出る。直した不具合: 引数を尋ねない（3f24dfd）・時間切れが孫プロセスに効かない（3f24dfd）・& が「端末が未接続」になる（64fd891）。*Shell Command Output* の窓は T064 で確認。C-u M-! は T066 |
| T064 | M-\|（shell-command-on-region） | 済 | 窓で確認（撮影）: C-x h M-\| sort → *Shell Command Output* が別の窓に出て並び替わった 3 行、元の領域はそのまま。引数を尋ねない不具合を直した（3f24dfd）。注意: Windows の sort.exe は短い LF だけの入力で ?? を返す（OS の道具の癖。nem を通さず cmd で流しても同じ） |
| T065 | C-u M-\|（結果で領域を置換） | 済 | 窓で確認（撮影）: C-x h C-u M-\| sort → 領域が並び替えた出力に置き換わる。引数を尋ねない不具合を直した（3f24dfd）。マークとポイントの位置は中核の検査で確認 |
| T066 | C-u M-!（結果を挿入） | 済 | 窓で確認（撮影）: C-u M-! echo inserted → 出力がポイントに入り、ポイントは入れた頭に残る。引数を尋ねない不具合を直した（3f24dfd）。マークの位置は中核の検査で確認 |

## International（文字コード・改行）

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T067 | C-x RET f（文字コード。UTF-8・CP932） | 済 | 窓で確認（撮影とディスクのバイト列）: C-x RET f の問いが出て、cp932-dos → C-x C-s で 93 fa 96 7b 0d 0a（CP932・CR LF）。utf-8-with-signature の BOM は中核の検査で確認。尋ねずに何もしなかった不具合を直した（3f24dfd）。役A: モードラインを nem.mac の形にした（5fbca3c。文字コード・改行の印 S\ など・変更の ** ・位置・L/C・モード名）。CP932・CR LF のファイルで S\** を撮影で確認 |
| T068 | C-x RET r（改行。LF・CRLF） | 済 | 窓で確認（撮影とディスクのバイト列）: C-x RET r の問いが出て、cp932 →「Reverted asc.txt (cp932-unix)」。改行の切り替えは C-x RET f の -unix・-dos（CP932・CR LF のファイルを utf-8-unix で保存して UTF-8・LF になる）。C-x RET r は文字コードを指定した読み直しで、改行は判定し直す（-dos・-unix は捨てる。files-state.md §3.6）。尋ねずに判定し直すだけだった不具合を直した（3f24dfd）。空の入力で判定し直すのは中核の検査で確認 |

## Keyboard Macros

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T069 | C-x (（記録開始） | 済 | 役D: 窓で確認（撮影: C-x ( → ab RET → C-x ) → C-x e e e で ab が 4 行／記録中はモードラインが (Text Def)／記録中の C-g で Keyboard macro aborted が出て Def が消える）。直した: 記録中の C-g が記録をやめなかった・Def が無かった。二重開始の誤りは中核の検査 |
| T070 | C-x )（記録終了） | 済 | 役D: 窓で確認（撮影: C-x ) の後 C-x e で記録どおりに入る）。記録の中身（{name,args}・続けた文字は 1 つ・M-x とマクロの操作は残らない）は中核の検査 |
| T071 | C-x e（実行。e で繰り返し） | 済 | 役D: 窓で確認（撮影: C-x e と続く e 2 回、エコー (Type e to repeat macro)）。C-u 0 C-x e・isearch 込み・再生を対話で呼んだ扱いにした修正は中核の検査 |
| T072 | C-u C-x (（追記） | 済 | 役D: 窓で確認（撮影: ab RET を記録 → C-u C-x ( → cd → C-x ) → C-x e で ab/cdab/cd）。直前のマクロを流さずに後ろへ足す（features.md §5） |
| T073 | M-x name-last-kbd-macro | 済 | 役D: 窓で確認（撮影: 記録 → M-x name-last-kbd-macro → my-macro → M-x my-macro で実行。撮影用の一時フォルダの macros.json に保存された）。名前の誤り・次の起動で読めることは中核の検査。利用者の ~/.nem は書き換えていない。コマンドの説明を中身の並びに直した |
| T074 | F3（記録開始） | 済 | 役D: 窓で確認（撮影: <f3> → q- → <f4> → <f4> <f4> で q-q-q-）。<f3> で終える形・二重開始は中核の検査 |
| T075 | F4（記録終了・実行） | 済 | 役D: 窓で確認（撮影: <f4> で記録終了、続く <f4> 2 回で実行 → q-q-q-）。C-u 3 <f4> と e の繰り返しを待たないこと（nem.mac）は中核の検査 |

## Simple Customization

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T076 | M-x customize | 済 | 役D: 窓で確認（撮影: M-x customize → n で項目を移動 → RET で真偽値の切り替え・数値は現在値入りのミニバッファで 72 → C-c C-c で [保存済み]・Wrote <パス>。保存先は撮影用の一時フォルダで、利用者の ~/.nem は書き換えていない）。r・顔の変更と保存・g・次の起動で読むことは中核の検査。直した: n・p・TAB で動かない／RET 後に位置がずれる／顔が出ず保存されない／保存先が NEM_HOME を無視。役F: 顔の見本をその顔で、見出し・項目名・説明・状態を nem.mac と同じ顔で塗るようにした。窓で確認（撮影: M-x customize-group faces）・中核の検査でも確認（60a4452）。役F: 顔の変更と r も窓で確認（撮影: M-x customize-group faces → RET で bold の顔を「1 italic underline」に変えると見本の色と形がすぐ変わって [変更（未保存）]、r で既定の見本と [既定] に戻る）。顔の保存・g・次の起動で読むことは中核の検査のまま |

## Getting Help

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T077 | M-x の TAB・SPC 補完 | 済 | 役F: 補完は中核の 1 本（MinibufferCompletion.cpp）で、窓の TAB・SPC・?・RET・C-j はそのコマンドを通る（5d61d80）。窓で確認（撮影: M-x name-la TAB で一意に補完して [Sole completion]／split-w TAB で split-window- まで／desc SPC で describe-／help-with-t RET で一意に確定して実行／kill-r TAB と describe- ? で候補が *Completions* に出る／describe- ? の後 mo RET で *Completions* が消えて *Help* が出る／C-g で窓が元に戻る／C-j で確定／打ち足した C:\… と ~ の TAB 補完）。候補が実装済みの全コマンドであること・窓が 2 つのときに借りて戻すこと・RET の [Incomplete]・[No match] は中核の検査。exit-minibuffer の確定の口 confirmMinibuffer は接続した。役F の追加の窓の確認（撮影）: kill-r RET は [Incomplete] と *Completions*、zzzz RET は [No match]。2 つの窓で同じバッファを別の位置に出して TAB → C-g しても下の窓の位置は変わらない（変わる不具合を直した）。M-x を空で TAB すると 218 件（見えるのは 1 画面分）。↑↓ で履歴をたどる。絵文字は BS 1 回で消える。打ち足した UNC（\\localhost\c$\Windows\Syste）も TAB で伸びる |
| T078 | `<f1>` k（describe-key） | 済 | 役D: 窓で確認（撮影: <f1> k C-x C-f → エコーと、別の窓の *Help* にキー・引数・戻り値・ツール定義）。C-h は DEL のまま。直した: *Help* が登録簿の古い写しを引き、引数・記録の欄が出ず、後から登録するコマンドが無いか「未実装」になった。<f1> <f1> は中核の検査 |
| T079 | `<f1>` c（describe-key-briefly） | 済 | 役D: 窓で確認（撮影: <f1> c C-x C-s → エコー C-x C-s runs the command save-buffer）。未定義の列と、前置きでなくなった所で読むのを止めることは中核の検査 |
| T080 | `<f1>` w（where-is） | 済 | 役D: 窓で確認（撮影: <f1> w call-last-kbd-macro RET → call-last-kbd-macro is on C-x e）。いま効くキーをキーマップの引き順で選ぶように直した（commands.md §11.5）。無いコマンド・キーの無いコマンドは中核の検査 |
| T081 | `<f1>` x（describe-command） | 済 | 役D: 窓で確認（撮影: <f1> x forward-char RET → *Help* にキー <right>・引数・記録・ツール定義）。直した: 引数・戻り値・記録の欄が出なかった。外からの call は窓を変えないことは中核の検査 |
| T082 | `<f1>` o（describe-symbol） | 済 | 役D: 窓で確認（撮影: <f1> o fill-column RET → *Help* に型・値・既定値・説明）。nem.mac に describe-symbol は無く、<f1> o・<f1> v は describe-option（Help.swift・features.md §15）なので割り当てはそのまま。この行の操作名は Emacs の C-h o の名前 |
| T083 | `<f1>` a（apropos） | 済 | 役D: 窓で確認（撮影: <f1> a kbd-macro RET → *Apropos* に 8 件とキー・説明）。直した: 正規表現を std::wregex から OS の ICU に替え、書式を nem.mac に揃えた。後から登録するコマンドも出る |
| T084 | `<f1>` m（describe-mode） | 済 | 役D: 窓で確認（撮影: <f1> m → *Help* に text-mode と親のモードの説明）。直した: 文字列を返すだけで *Help* に出なかった |
| T085 | `<f1>` b（describe-bindings） | 済 | 役D: 窓で確認（撮影: <f1> b → *Help* にキーとコマンドの一覧）。直した: *Help* に出なかった。並びはマイナー → メジャー（子→親）→ 全体 |
| T086 | `<f1>` t（nem の基本の操作の一覧） | 済 | 役D: 窓で確認（撮影: <f1> t でいまの窓に *nem Survival Card*）。help-with-tutorial を実装（読み取り専用・キーは実際の割り当てから・Option は Alt、macOS だけの siri と ⌘, は載せない。（なし）の行の桁ずれも直した。割り当ての変更に追従するのは中核の検査）。役E: cd・pwd を登録簿に載せた（M-x cd は「Change default directory: 」と尋ねる）。役F: 窓で確認（撮影: 「カレントディレクトリを変える」の行が M-x cd。M-x cd の問いで TAB はディレクトリだけを *Completions* に出す） |

## 終了時の確認とマウス（役I。サバイバルの 86 件の外）

内訳（始める前に確定。全 5 件）。済 3 件。

| ID | 内訳 | 状態 | 備考 |
|---|---|---|---|
| I-1 | 閉じるボタン（WM_CLOSE。Alt+F4・タスクバーの「閉じる」も同じ経路）で、未保存があれば確かめる | 済 | nem.mac の windowShouldClose と同じ: フレームが 2 つ以上なら delete-frame、最後なら save-buffers-kill-terminal（判定は中核の `Editor::requestCloseFrame`）。C-x C-c は確かめの後に窓を壊すので二重に尋ねない。尋ねる前に isearch・query-replace・キーの読み取り（describe-key・レジスタ）を終える。最小化していたら元に戻して問いを見せる。窓で確認（撮影・終了コード・ファイルの中身）: 未保存で閉じると問いが出て残る／no で残り、yes で終了してファイルは元のまま／未保存なしは問わず終了／`SC_CLOSE` と Alt+F4 のキーでも同じ／C-x C-c → yes は 1 回の答えで終了／M-x の問いの最中は「Command attempted to use minibuffer while in minibuffer」を出して問いと入力を残す／フレームが 2 つならいまのフレームだけ消える／最小化から閉じると元に戻る／describe-key の読み取り中・isearch の最中も問いが出る／プレビューの窓を閉じても尋ねず nem は残る。中核の検査（CloseTests）でも確認。タスクバーを実際に操作した確かめはしていない（同じ `SC_CLOSE` を送った） |
| I-2 | Windows のシャットダウン・サインアウトで未保存が黙って消えないようにする | 済 | 未保存があれば `WM_QUERYENDSESSION` で `ShutdownBlockReasonCreate` に件数と名前を登録して FALSE、エコー領域にも同じ理由を残す（W-29）。窓で確認（自分の nem の窓へメッセージを送った）: 未保存なしは 1 で理由なし／未保存ありは 0 で理由が OS に登録される（`ShutdownBlockReasonQuery` で読んだ。サインアウト・再起動マネージャーの印でも同じ）／`WM_ENDSESSION` の取りやめで理由が下りる／保存した後は 1／ミニバッファの問いの最中も 0 で、理由は入力の後ろに出る／問いやダイアログは出ない。中核の検査（CloseTests）は理由の文と 255 字の上限。**実際のシャットダウン・サインアウトは起こしていないので、OS の画面の見え方と「キャンセル」の後の動きは未確認** |
| I-3 | ホイールで、ポインタが指している窓を送る | 済 | nem.mac の scrollWheel と同じ: 指している窓を送り、選ぶ窓は替えない。見えなくなるときはポイントが付いて来る。1 目盛りの行数は Windows の設定（`SPI_GETWHEELSCROLLLINES`。画面単位の設定なら 1 画面）、細かい回転は持ち越す。端末の char モードは、アプリがマウスを求めていればホイールの事象（1 回に 10 まで）、代替画面なら上下の矢印、それ以外は履歴を送る（指している窓の端末へ直接送る）。窓で確認（自分の nem の窓へ `WM_MOUSEWHEEL` を送って撮影。この PC は 1 目盛り 3 行）: 1 窓／上下 2 窓の下だけが送られ、打った字は選んでいる上に入る／左右 2 窓の右を下へ上へ／-40 を 3 回で 3 行／下の 1 行の上では何も起きない／M-x の問いの最中に *Completions* を送れる／`M-x shell`（pwsh）の char モードで履歴へ戻れる。端末のアプリへの事象と代替画面の矢印は中核の検査（MouseTests。子を起こさず、子へ書くバイト列を見る）で、実物のアプリでは未確認。実物のマウス・タッチパッドでは未確認 |
| I-4 | クリックで窓を選ぶ | 着手中 | |
| I-5 | クリックした位置にポイントを置く（全角・絵文字・TAB・横送り中の行・左右分割・ミニバッファ） | 着手中 | |

## 残り・見つけた不具合（未着手の票。2026-11-30 役F）

上の 86 件と報告 2 件の外で見つけたもの。見たことだけを書く。

| 内容 | どう見たか |
|---|---|
| 【解消・役G】ミニバッファの中で C-a・C-e・C-b・C-f・C-k・C-y と左右の矢印が効かない。nem.mac と同じく中核が専用のバッファと窓（` *Minibuf*`）を持ち、打鍵はミニバッファ → 全体のキーマップに通る形にした（窓の独自の入力欄は廃止。concepts.md §9.1）。入れ子は誤り `Command attempted to use minibuffer while in minibuffer`。ミニバッファの中の文言（誤り・Mark set など）は入力の後ろに一時的に出す。ミニバッファの中の編集はマクロに入れない。外の口・AI・タイマー・ドロップは打ちかけの入力でなく開く前の窓に効く | 直す前に撮影で再現（M-x abc の後の C-a X が `abcX`）。直した後は窓で確認（撮影: C-a・C-e・C-b、M-b・左矢印・C-k、M-DEL・C-y・M-d・右矢印・Delete・DEL・C-d、長い入力の途中のカーソルと横送り、伏せ字の API キーの途中の編集、直したパスで C-x C-f が開く、M-g g と M-: の入力の直し、入れ子の断り）。M-f・M-y・C-SPC・C-w・M-w・取り消し・履歴・補完・確定（RET・C-j・C-m）・C-g は中核の検査（MinibufferTests。偽の口を使わず feedKey で打つ）。撮影の打鍵は IME を通らないので、実機の IME を入れた状態は未確認。OS のクリップボードはつながずに確かめた |
| 【解消・役G】M-x を空で TAB すると *Completions* は先頭の 1 画面分だけが見え、読んでいる間はそのスクロールも他の窓への移動もできない。nem.mac と同じく、ミニバッファが開いている間は `C-x o` の輪にミニバッファの窓も入る（concepts.md §7）。*Completions* へ移って C-v・M-v（SPC・DEL）で送り、`C-x o` で入力へ戻る。他の窓に居る間の C-g はミニバッファを閉じない。nem.mac にも他の窓を送る専用のキー（C-M-v）は無いので足していない | 窓で確認（撮影: M-x TAB で 219 件の先頭 → C-x o C-x o C-v C-v で 24% の所まで送れる → M-v で戻り C-x o で入力欄へ戻って打てる → RET で開く前の窓にコマンドが効き、一覧が消える）。中核の検査でも確認 |
| マウスを扱わない: ホイールで窓を送れず、クリックで窓を選ぶ・ポイントを置くこともできない（*Completions* もキーでだけ送る）。nem.mac はホイールで指している窓を送り、クリックで窓を選んでポイントを置く | コードを読んで確認（`src/NemWin/main.cpp` の WndProc にマウスのメッセージが無い。nem.mac は FrameView.swift の scrollWheel・mouseDown）。撮影はしていない |
| 【解消・役H】M-x grep の既定 `git grep -n` が git の外で終了コード 128 になり、エコーが「Grep: 見つかりません」と出る（W-5）。既定のままなら git の外は `git grep --no-index -n`（git が無ければ findstr）にし、失敗は終了コードと原因を言う | 窓で確認（git の外の M-x grep で日本語と空白を含む語が見つかる。`git grep -n` を打つと「失敗しました（終了コード 128）: git の管理外です」） |
| 【解消・役G】起動の途中（JS の読み込み中）に届いた打鍵は、起動の要求のファイルが開く前の *scratch* で処理される。起動の要求のファイルを開き終えるまで、JS の読み込みが内側で回すメッセージの輪はキーのメッセージを取り出さずキューに残し（`ScriptHost::setHoldKeyboardInput`）、本体の輪が打った順に受ける | 撮影の待たない送り方（`scripts/snapshot.ps1 -NoWait`。nem.ready の前に送る）で直す前は `ZZZ` が *scratch* に入るのを再現し、直した後は開いたファイルに入ることを確認（続けて打った M-x forward-word RET と文字も順に効く）。順と取り出さないことは selftest（ScriptTests）でも確認。待たずに送る撮影は修飾の無いキーだけ（起動中の Ctrl・Alt の組と、実機の IME を通る打鍵は未確認） |
| 【解消・役I】OS の窓を閉じるボタン（主窓の WM_CLOSE）は、未保存のファイルがあっても確かめずに終了する（concepts.md §8 は `save-buffers-kill-terminal` を対話で呼ぶことを必須にしている） | 直す前のビルドで再現（打ち足した後に WM_CLOSE を送ると exit=0 で終わり、ファイルは元のまま）。直した内容と確かめは下の「終了時の確認とマウス」の I-1 |
| Windows の強制の終了（OS の画面で「このまま続ける」・`ENDSESSION_CRITICAL`・時間切れ）では未保存の変更が失われる。復旧用の写し（自動保存）は無い | コードを読んで確認（W-29。`WM_ENDSESSION` の TRUE では何も書かない）。起こして確かめてはいない |
| nem.mac は `applicationShouldTerminate` が無く、ログアウト・システム終了では未保存を確かめずに終わると見られる（nem.mac への提案） | コードを読んで確認（`AppDelegate.swift`）。nem.mac を動かしてはいない |
| nem.win の OS の窓は 1 つだけで、`C-x 5 2`（make-frame）のフレームは同じ窓に出る（nem.mac はフレームごとに窓を開く）。閉じるボタンはいまのフレームを消して、同じ窓に残りのフレームを出す | コードを読んで確認（`main.cpp` は `frameCreated`・`frameDeleted` を差していない）。閉じるボタンの動きは撮影で確認 |
| nem.mac は isearch・query-replace の打鍵をミニバッファより先に扱うので、検索の最中に閉じるボタンを押すと、終了の問いへの答えが検索に入ると見られる（nem.mac への提案: 問いの前に対話を終える。nem.win はそうした） | コードを読んで確認（`Editor.swift` の handleKey の順）。nem.mac を動かしてはいない |
| `C-t`・`M-c`・`M-u`・`M-l` を打つと「<コマンド名> は定義されていません」と出る（nem.mac は未実装として登録していて「未実装: <名前>」と答える。commands.md の未実装の節） | `M-u` は中核の検査で文言を確認。ほかは登録が無いことをコードで確認 |
| ミニバッファの中の領域（C-SPC の後の移動）は塗られない（C-w・M-w は効く。nem.mac もミニバッファの行は塗らない） | コードを読んで確認（`BuildFrameModel` はミニバッファの行に領域を渡さない。nem.mac は FrameView.swift の drawMinibuffer） |
| 伏せ字の入力（API キー）で C-k・C-w した文字は kill ring と OS のクリップボードに入る（nem.mac と同じ作り。合わせたままにしてある） | コードを読んで確認（kill ring へ入る道は伏せ字で分けていない）。撮影・クリップボードの確認はしていない |
| 起動の途中に届いた 2 つ目の nem からの要求（WM_COPYDATA）は、同梱のモードの読み込みと起動の要求より先に開く（files-state.md §4.1 は起動前の要求を貯めて最後に開く） | コードを読んで確認（送られるメッセージは JS の読み込み中の内側の輪でも届き、その場で find-file する）。撮影はしていない |
| OS のクリップボードとの受け渡し（nem で切り取って他のアプリへ貼る・他のアプリでコピーして C-y）は窓で未確認 | 撮影の nem は利用者のクリップボードを守るためにつながない（NEM_NO_CLIPBOARD） |
| IME で変換中の文字列（未確定）がある間のミニバッファの横送りは、実機の IME で未確認 | 幅の計算だけ nem-selftest で確認。撮影の打鍵は IME を通らない |
| git が無い（起こせない）PC の grep は findstr になり、UTF-8 の日本語を見つけられず「Grep: 見つかりません」になる。空白を含む語は語ごとの OR になる（状態の画面は「一部使えない」と直し方を出す） | git の外で cmd から実測（役H。W-5 の行に値） |
| nem は長い行を折り返さず、右で切れる（エコー欄の長い文言、*Customize* の説明の行）。状態の画面は自分で 92 桁に折っている | 撮影（役H） |
| `*Customize External Tools*` を SPC で末尾より先まで送ると、本文の無い真っ白な画面になる（Emacs は End of buffer で止まる） | 撮影（役H。SPC を 3 回） |
| 明るいテーマの `warning` の顔（黄）が白地で読みにくい（状態の「一部使えない」「使えない」、*Customize* の「変更（未保存）」） | 撮影（役H） |
| 利用者が打つコマンド（M-x compile・M-!・利用者の grep-command など。cmd 経由）が壊れた exe を起こすと、端末で打ったときと同じく Windows のダイアログが出ると見られる | コードと下の事故からの推定。起こして確かめてはいない |
| compile・grep・M-! の「見つかりません（PATH）」は先頭の語だけを見る（`cd x && make` の make が無いときは原因を足さない） | コードを読んで確認（`missingProgram`） |
| 【解消・役H】nem-selftest の「ollama の生成の往復」が、この PC の ollama に届くたびに既定の `gemma4:31b-cloud` へ固定の短い文を送っていた（-cloud はローカルの ollama が外へ中継する）。環境変数 `NEM_SELFTEST_LIVE_LLM=1` を明示したときだけにした | コードを読んで確認（`LLMClient::complete` はモデルが空なら既定のモデルを使う）。直した後の実行は skip の行を出す |
| nem-selftest の件数は、ローカルの ollama が 2.5 秒以内に応答するかで 1 件（`assist: ollama /api/tags round trip`）変わる | 同じビルドの続けた実行で 1570 と 1572（直す前。役H） |
| git の管理下の `git grep -n` は未追跡のファイルを探さないので、新しく作ったファイルの中の語は「Grep: 見つかりません」になる | git の仕様（`git grep` は `--untracked` を付けないと追跡中のファイルだけ）。nem では確かめていない（役H） |
| 【解消・役J】`build.ps1`・`install.bat` が置き先へ写すのは exe 3 つだけで、同梱の JS を写さず、導入した nem に色付け・プロジェクトの種類・AI の組が入らない。submodule の `Resources\modes` を置き先の `nem-resources\modes` へ置く（置いた物は `nem-install-manifest.txt` に記録し、掃除はそこに載った物だけ。他人のフォルダ・リンク・稼働中の exe は何も書かずに失敗）。置いた後に置き先の nem.exe を窓なしで起こして、読んだ場所と全部読めたことを確かめる | 直す前: 一時フォルダへ入れた nem の状態の画面が「同梱の JS: 見つかりません」。直した後: VsDevCmd を読まない環境の `install.bat`（置き先は `AGENT_INSTALL_DIR` の一時フォルダ）が通り、その nem の撮影で C と Markdown に色が付き、状態の画面が置き先の `nem-resources\modes`（5 本）を示す。失敗の経路も実行して確認: 印の無い `nem-resources`（何も書かない）／置き先の nem が起動中（何も書かず、nem は動いたまま）／古いファイルの掃除（記録に載った物だけ消え、利用者のファイルと外を指す記録は残る）／置き先の資産を消して checkout の下に入れた場合は不合格。利用者の置き先（`%USERPROFILE%\.local\bin`）への配置は未実施。別の場所の nem が起動中のときの自己検査は未確認 |
| 【解消・役J】開いたファイルに色が付かない（開発ビルドの nem でも同じ）。`find-file` などはモードを ModeRegistry にだけ入れ、色付けが読む `Buffer::majorMode` が `fundamental-mode` のままだった。モードが変わる 1 か所でそろえる（`revert-buffer` が見るモードも同じ値） | 撮影で再現（sample.c・sample.md が白黒で、`nem.highlight` は色の HTML を返す）。直した後は撮影で色を確認。selftest（find-file した .c の色と、モードを変えた後）は直す前に赤、直した後に緑 |
| 【解消・役J】nem を起こしたまま `nem-selftest` を走らせると WebView2 の準備の 2 件が落ちる（`install.bat` も失敗する）。selftest と導入の自己検査の DPI の認識を nem.exe と同じにする。置き先の exe が掴まれているときは `build.ps1` がビルドの前に止まる | 自分の一時フォルダの nem を起こしたまま selftest: 直す前 1521/1523、直した後 1573/1573 |
| `docs/decisions.md` の見出しが「W-1〜W-23」のまま（表には W-29 まである） | 読んで確認（役J の担当の外） |
| `spec-diff.py` の必須の食い違い 61 件: 顔 29・コマンドの戻り値の型 12・引数の既定値 6・コマンドの欠け 6（comment-dwim・comment-line・create-file・keyboard-escape-quit・open-line・sleep-for）・メジャーモード 4・外から呼べる集合 2・コマンドの remote の区分 1・設定項目の既定値 1（grep-command は W-5 で固有） | `nem-spec --registry` の出力を `external/nem.mac/scripts/spec-diff.py` で突き合わせた（--allow なし） |

## 外部ツールの状態表示と失敗の表示（役H。サバイバルの 86 件の外）

利用者の依頼（2026-11-30）: 「M-x grepなど外部ツールに依存するコマンドがいくつかあるよね、それらについては、custmomizeなどでステータス確認ができたほうがいい。これはmac版にはまだ入れていない内容。」

内訳（始める前に確定。全 18 件）: 依存の行 9 件・失敗の表示 7 件・画面 1 件・提案の文書 1 件。済 18 件。

| ID | 内訳 | 状態 | 備考 |
|---|---|---|---|
| H-S | 画面: *Customize* の 3 行目の入口・`M-x customize-external-tools`・g で調べ直す・調べる間も止めない | 済 | 窓で確認（撮影: *Customize* の 3 行目から RET で開く／全 9 行を送って読む／n と g／設定の行の RET で customize-option が開く）。裏の調べの結果（ollama の接続・版）が窓に届くことも撮影で確認。調べを待たずに開くこと（[確認中]）とポイントが同じ項目に残ることは中核の検査。長い行は右で切れるので本文を 92 桁で折り返す |
| H-D1 | 依存の行: grep（git grep／findstr） | 済 | 窓で確認（git の外で --no-index を選ぶ表示・git と findstr の場所と版）と中核の検査（W-5 の選び方・利用者の値・grep.js の既定・壊れた git.exe） |
| H-D2 | 依存の行: シェルのコマンド（cmd.exe） | 済 | 窓で確認（cmd.exe の場所と版）と中核の検査 |
| H-D3 | 依存の行: 端末（ConPTY・pwsh → powershell → ComSpec） | 済 | 窓で確認（pwsh.exe の場所と版）と中核の検査 |
| H-D4 | 依存の行: ビルド（compile の既定コマンドと道具） | 済 | 窓で確認（make が無い・道具の場所と版・直し方。起こすと失敗する cargo は理由を出す）と中核の検査 |
| H-D5 | 依存の行: WebView2 ランタイム（JavaScript・同梱の JS） | 済 | 窓で確認（ランタイムの版・JS が動いている・同梱の JS）と中核の検査（動いていないときの直し方）。役J: 同梱の JS は `build.ps1` が置き先の `nem-resources\modes` へ置き、導入した nem の窓で場所と本数を確認。直し方の文言は「install.bat を走らせて起こし直す」。ランタイムの無い PC と、同梱の JS が見つからないときの窓の表示は未確認（中核の検査だけ） |
| H-D6 | 依存の行: AI の提供元（選択中） | 済 | 窓で確認（既定の apple は使えない・直し方）と中核の検査（クラウドは呼ばない・鍵の値は画面とエコーに出ない） |
| H-D7 | 依存の行: ollama（ローカルの疎通だけ） | 済 | 窓で確認（この PC の ollama に GET /api/tags でつながる表示）と中核の検査（外の接続先には何も送らない・合言葉は伏せる・つながらないときの直し方） |
| H-D8 | 依存の行: クラウドの AI の API キー（有無だけ） | 済 | 窓で確認（鍵の無いときの表示）と中核の検査（環境変数の目印の鍵で有無と置き場の名前だけ）。資格情報マネージャーに鍵がある場合は未確認（書き換えないため） |
| H-D9 | 依存の行: 外からの口（nem-mcp・nem-agent） | 済 | 窓で確認（nem-mcp・nem-agent の場所・開いている口・2 つの設定項目）と中核の検査（閉じているとき） |
| H-F1 | 失敗の表示: git の管理外の M-x grep を、使える形に切り替える（W-5） | 済 | 管理外は `git grep --no-index -n`、git が無ければ findstr。初め findstr に切り替えたが、実測で UTF-8 の日本語が 0 件・空白を含む語が OR になるので --no-index にした。窓で確認（git の外で日本語・"beta only"・pattern を渡す形）と中核の検査 |
| H-F2 | 失敗の表示: grep の異常終了を「見つかりません」と言わない | 済 | 窓で確認（git の外で git grep を打つとエコーが終了コード 128 と管理外を言う）と中核の検査 |
| H-F3 | 失敗の表示: grep のプログラムが無い（cmd は終了コード 1）を 0 件と言わない | 済 | 窓で確認（無い grep のプログラムはエコーが名前を言う）と中核の検査（M-x grep と pattern を渡す grep の両方） |
| H-F4 | 失敗の表示: compile のコマンドが無い | 済 | 窓で確認（既定の make が無いとエコーが言う）と中核の検査 |
| H-F5 | 失敗の表示: M-!・M-\| のコマンドが無い | 済 | 窓で確認（M-!）と中核の検査（M-\| も） |
| H-F6 | 失敗の表示: AI の提供元が使えない（apple・ollama に届かない） | 済 | 窓で確認（提供元が apple の M-x llm は直し方を言う）と中核の検査（ollama の直し方の文言）。実物の ollama を止めた状態の M-x llm は未確認 |
| H-F7 | 失敗の表示: WebView2 を起こせないときの eval-expression・load-file | 済 | 中核の検査（原因を言うコマンドの登録）。ランタイムの無い PC で起動する経路は未確認 |
| H-P | 共通仕様（nem.mac）への提案の文書と decisions.md の W-28 | 済 | `docs/proposal-external-tools.md`（依存の棚卸し・画面・必須の文言の変更）。decisions.md に W-28（仮）、W-5 を実測で書き直し。`external/nem.mac` は書き換えていない。spec-diff の変化は info の 1 行だけ |

**起こせない exe の扱い（2026-11-30。利用者の画面に Windows の「お使いの PC ではこのアプリは実行できません」の趣旨のダイアログが出た事故と、その直し）**: 原因の推定: 検査が中身の空の `git.exe` を PATH に置いて状態を調べ、版の確認がそれを `cmd.exe` 経由で起こした（cmd は起こせないファイルをシェルに回し、ダイアログが出る）。コードの経路と時刻の重なりからの推定で、ダイアログは再現しておらず、画面の実物も見ていない。直し: 版の確認は起こす前にファイルの頭（MZ・PE・x64 か x86・DLL でない・節が欠けていない）を読み、起こせない物は「壊れている／この PC で動かない」と行に出す。起こすのは `.exe` だけで、cmd を通さず `CreateProcessW` で直接起こし、エラーモードを立てて失敗を戻り値で受ける（`runProgram`）。壊れた `git.exe` は grep の既定に選ばない。検査は偽の道具を `.cmd` にし、壊れた exe（空・文字列・MZ だけ・ARM64・途中で切れた）は起こす予定が無いことを確かめてから先へ進み、状態の画面を開く検査の PATH は System32 と自分の一時フォルダだけにした。直した後に確かめたこと: `nem-selftest` を、実行中 200 ms ごとと実行後に画面の窓の一覧を前と比べながら走らせて、新しい窓 0 件・WerFault 0・System の Application Popup のイベント 0・自分の検査のプロセスの残り 0（直した後の全ての回と、nem の撮影の前後）。

## 対象外（保留・除外）

- ⏸ 保留: Tags（M-. / M-,・後で LSP）、Rectangles（C-x r r k y t o c）、`~`（Dired のバックアップ印）、Info（C-h i）、C-z、query-replace の C-r、入力方式（C-\）、Emacs 流の正規表現、ispell 系、ほかの文字コード・find-file-literally・set-language-environment
- ⛔ 基本から外す: Mail（rmail）
