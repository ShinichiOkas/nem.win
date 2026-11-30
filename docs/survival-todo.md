# サバイバルガイド キー操作 TODO（nem.win）

出典: `external/nem.mac/docs/survival.md`（GNU Emacs Survival Card v31 を基本とする。師匠 2026-11-29）。
対象は ✅（基本に含める）の操作を 1 件ずつ。⏸ 保留・⛔ 除外の項目は末尾に別掲。

## 進捗（更新するたびに数え直す）

- 全 86 件 + 利用者報告 2 件（R01・R02）
- 済（撮影または selftest で確認済み）: 0
- 着手中（裏の役）: 11 件（T001〜T005・T008・T012〜T016）+ 報告 2 件
- 未確認（nem.win での実装状況をまだ確かめていない）: 75 件

## 状態の意味

| 状態 | 意味 |
|---|---|
| 未確認 | nem.win の実装状況をまだ確かめていない |
| 未実装 | 登録簿に `implemented:false` で載っている（M-x で「未実装: 名前」と答える） |
| 着手中 | 裏の役が実装中 |
| 済 | 実装済みで、撮影または selftest で確かめた（確かめ方を備考に書く） |
| 不具合 | 動くが仕様と違う（票を備考に書く） |

更新ルール: 1 件ごとに状態を書き換え、区切りでコミット・push する。「済」にするのは、確かめた後だけ。

## 利用者報告（2026-11-30）

| ID | 内容 | 状態 | 備考 |
|---|---|---|---|
| R01 | リージョン選択がハイライトされない | 着手中 | 描画側（DirectWrite）で mark〜point を塗る |
| R02 | C-e で行末に飛ばないことがある | 着手中 | WM_CHAR 読み捨て（main.cpp）の影響を疑う。原因は未確認 |

## Running

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T001 | C-x C-c（終了） | 着手中 | 未保存バッファがあれば確認 |
| T002 | C-x C-f（find-file） | 着手中 | 「Find file: 」の表示は撮影済み。RET 後は未確認 |
| T003 | C-x C-s（save-buffer） | 着手中 | |
| T004 | C-x k（kill-buffer） | 着手中 | |
| T005 | C-g（keyboard-quit） | 着手中 | |
| T006 | C-x u（undo） | 未確認 | |

## Moving About

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T007 | C-l（recenter） | 未確認 | |
| T008 | C-x b（switch-to-buffer） | 着手中 | |
| T009 | M-<（バッファ先頭） | 未確認 | |
| T010 | M->（バッファ末尾） | 未確認 | |
| T011 | M-g M-g（goto-line） | 未確認 | |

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
| T017 | C-SPC（set-mark） | 未確認 | ハイライトは R01 |
| T018 | C-x h（バッファ全体を選ぶ） | 未確認 | |
| T019 | M-h（段落を選ぶ） | 未確認 | |

## Killing and Copying

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T020 | C-w（kill-region） | 未確認 | |
| T021 | M-w（copy-region） | 未確認 | |
| T022 | C-k（kill-line） | 未確認 | |
| T023 | M-DEL（kill-word 後ろ） | 未確認 | |
| T024 | C-y（yank） | 未確認 | |
| T025 | M-y（yank-pop） | 未確認 | |

## Searching

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T026 | C-s（isearch-forward） | 未確認 | |
| T027 | C-r（isearch-backward） | 未確認 | |
| T028 | RET（isearch の確定） | 未確認 | |
| T029 | M-C-s（正規表現の isearch。ICU の書き方） | 未確認 | |
| T030 | M-C-r（正規表現の逆向き isearch） | 未確認 | |

## Compiling

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T031 | M-x compile | 未確認 | 既定のコマンドはプロジェクトの種類から |
| T032 | C-c C-c（compile 出力から行へ） | 未確認 | |
| T033 | `` C-x ` ``（next-error） | 未確認 | |

## Dired

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T034 | C-x d（dired） | 未確認 | |
| T035 | d（削除の印） | 未確認 | |
| T036 | u（印を外す） | 未確認 | |
| T037 | x（印を実行。ごみ箱へ移す） | 未確認 | |
| T038 | C（コピー） | 未確認 | |
| T039 | g（再読み込み） | 未確認 | |
| T040 | f（ファイルを開く） | 未確認 | |
| T041 | s（並び替え） | 未確認 | |
| T042 | RET（開く） | 未確認 | |
| T043 | n（次の行） | 未確認 | |
| T044 | p（前の行） | 未確認 | |
| T045 | ^（親ディレクトリ） | 未確認 | |
| T046 | q（閉じる） | 未確認 | |

## Miscellaneous

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T047 | M-q（fill-paragraph） | 未確認 | |
| T048 | M-x revert-buffer | 未確認 | |
| T049 | M-/（dabbrev。前 → 後ろ → ほかのバッファ） | 未確認 | |

## Query Replace

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T050 | M-%（query-replace） | 未確認 | 置換の書き方は ICU の $1 |
| T051 | M-C-%（正規表現の query-replace） | 未確認 | |
| T052 | 応答 SPC（置換して次へ） | 未確認 | |
| T053 | 応答 `,`（置換して留まる） | 未確認 | |
| T054 | 応答 DEL（飛ばす） | 未確認 | |
| T055 | 応答 !（残りをすべて置換） | 未確認 | |
| T056 | 応答 ^（前の一致へ戻る） | 未確認 | |
| T057 | 応答 RET（終了） | 未確認 | |

## Registers

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T058 | C-x r s（領域をレジスタへ） | 未確認 | |
| T059 | C-x r i（レジスタを挿入） | 未確認 | |
| T060 | C-x r SPC（位置を記録） | 未確認 | |
| T061 | C-x r j（位置へ飛ぶ） | 未確認 | |

## Shells

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T062 | M-x shell（= M-x terminal。ConPTY） | 未確認 | |
| T063 | M-!（shell-command） | 未確認 | C-u M-! で挿入 |
| T064 | M-\|（shell-command-on-region） | 未確認 | |
| T065 | C-u M-\|（結果で領域を置換） | 未確認 | |
| T066 | C-u M-!（結果を挿入） | 未確認 | |

## International（文字コード・改行）

| ID | 操作 | 状態 | 備考 |
|---|---|---|---|
| T067 | C-x RET f（文字コード。UTF-8・CP932） | 未確認 | |
| T068 | C-x RET r（改行。LF・CRLF） | 未確認 | |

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
| T082 | `<f1>` o（describe-symbol） | 未確認 | |
| T083 | `<f1>` a（apropos） | 未確認 | |
| T084 | `<f1>` m（describe-mode） | 未確認 | |
| T085 | `<f1>` b（describe-bindings） | 未確認 | |
| T086 | `<f1>` t（nem の基本の操作の一覧） | 未確認 | |

## 対象外（保留・除外）

- ⏸ 保留: Tags（M-. / M-,・後で LSP）、Rectangles（C-x r r k y t o c）、`~`（Dired のバックアップ印）、Info（C-h i）、C-z、query-replace の C-r、入力方式（C-\）、Emacs 流の正規表現、ispell 系、ほかの文字コード・find-file-literally・set-language-environment
- ⛔ 基本から外す: Mail（rmail）
