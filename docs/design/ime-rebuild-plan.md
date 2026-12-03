# IME（日本語入力）制御の作り直し計画

作成: 2026-12-03（計画の役。実装はしていない）。依頼: 「IME 制御は今はとても完成度が低いので根本的に作り直す計画を立てる必要あり」。
上位の約束: `CLAUDE.md` の大原則（OS の性能の最大活用・コマンドとキーの分離 AD-1・コアと JS の界面 AD-5・UI ファースト）と「プロジェクトのコア」（最新の Windows x64 だけ。レガシー・互換性は切り捨てる）。

---

## 結論（1 画面）

**採る API: Text Services Framework（TSF）を直接。`ITextStoreACP2` を自前で実装し、窓（フレーム）ごとに 1 つの文書を持つ。**
IMM32 は使わない（コードから完全に消し、検査で禁止する）。`Windows.UI.Text.Core`（`CoreTextEditContext`）は採らない（理由は ⑶）。

| 段 | 中身 | 目安（実測ペースの壁時計・並列込み） | 起動版 |
|---|---|---|---|
| 0 | 検証の台座: ① 実 IME をプロセス限りで動かせるか ② 偽の TIP で TSF の合成を自動で起こす ③ 英字固定／入力不可の機構の実測 | 約 1.5 時間（3 本並列） | なし（台座。以後の全段の確かめの土台） |
| 1 | **最初の動く版（UI の骨格）**: `ime-*` コマンドの骨格（中身が無ければ「未実装: 名前」）・変換中の属性ごとの下線・候補窓の位置・窓ごとの文脈 | 約 2 時間。**30 分刻みで 4 回出す**（I0 コマンド骨格〔着手 +30 分〕・I1 下線・I2 候補窓・I3 窓ごとの文脈） | I0〜I3 |
| 2 | 正常系: 打鍵の入口の一本化（フック廃止）・IME のキー・英字固定と入力不可の新方式・変換中の `C-g`・確定と undo／マクロ／前置引数の整合 | 約 4 時間（3 本並列） | I4〜I6 |
| 3 | 準正常・異常: 前置きキー直後の速打ち（#11）・窓切替・マウス・DPI・複数モニタ・TSF の障害・書記素 | 約 4 時間（2 本並列） | I7〜I8 |
| 4 | 品質: 周辺文脈と再変換・OS の入力パネル（絵文字・音声入力）・性能の測定と上限 | 約 4 時間（2 本並列） | I9〜I10 |

合計は壁時計で約 15 時間（並列で、着手から丸 1 日以内）。**最初の動く版 I0 は着手の約 30 分後**（段 0 と並行）。

**最初の動く版（段 1 の I0）の内容**: 現行の動作を壊さず、`M-x ime-status` が `{open, mode, composing}` を答え、`ime-on`・`ime-off`・`ime-toggle` が「未実装: 名前」と答える（UI ファースト。口が先、中身は段 2）。`--drive` の `dump` に `ime:` 行が出る。**次の I1（約 +1 時間）で**、本物の IME で打つと未変換は点線・変換済みは細い下線・変換中の文節は太い下線で出る（`NEM_TEST_COMPOSITION_RUNS` で撮影でも確かめられる）。I2 で候補窓が文節の位置に付き、I3 で窓ごとに変換が独立する。

**人でしか確かめられない項目は作らない。** 実 IME は、検証用の別プロセスの中だけで TSF に直接キーを渡して動かす（利用者の nem・IME・設定に触れず、`SendInput` も使わない。⑸）。段 0 でこれが成り立たないと分かった場合は、その時点で「検証の仕組みの欠陥」として代替（TSF の会話の記録と再生）に切り替える。

---

## ⑴ 現状と問題

### 現状の構成（コードを読んだ事実）

- `src/shell/ShellIme.{h,cpp}`（469 行）: `Ime` クラス 1 つ。`ITfThreadMgr` を `Activate` → `ITfConfigureSystemKeystrokeFeed::DisableSystemKeystrokeFeed`（システムの打鍵の供給を止め、打鍵は nem が `ITfKeystrokeMgr::TestKeyDown`／`KeyDown` で渡す）→ `ITfDocumentMgr` 1 つ・`ITfContext` 1 つ・`TextStore`（`ITextStoreACP2` ＋ `ITfContextOwnerCompositionSink` ＋ `ITfTextEditSink`）1 つ。
- 文書は「未確定の文字だけ」。確定すると `commit` コールバックで文字列が出て、文書からは消える。確定列は `TextEvent` として入力の列へ積まれ、中核の `Editor::handleText`（keys §2.4）が処理する。
- 未確定は `Composition{text, caret, targetStart, targetEnd}` として描画に渡る。**窓全体で 1 つ**（`Shell::Impl::composition`）。
- 打鍵の入口は **2 本**: スレッドの `WH_KEYBOARD` フック（`keyboardHook`）と、メッセージ輪で拾う `handleKeyMessage`。どちらも `takeKey` → `onKeyDown` → `routeRawKey`（`src/boundary/ShellRules.cpp`。keys §2.1 の 1〜4 の純関数）に通る。
- 英字固定（keys §7.2）は `GUID_COMPARTMENT_KEYBOARD_OPENCLOSE` の区画を 0 にして、終わったら 1 に戻す（`Ime::setAsciiOnly`）。
- 候補窓の位置は `GetTextExt` が常に「直前の描画で得たキャレットの矩形」を返す（引数の範囲を見ない）。
- 過去の記録: `docs/proto-logs/b7-real-ime-1〜3.log`（打鍵の保留の方式の実験。保留はやめた。K-1）。`docs/known-issues.md` の K-1・K-SH-1・K-M-4・K-DISP-1・K-DISP-2・K-X-1。GitHub issue #10（closed）・#11・#12。`docs/todo.md` の 3 行目「日本語入力」と 37 行目「日本語入力と y/n」。
- 「実物の IME では未確認」が残っている（`todo.md`・`known-issues.md`）。確かめられない原因は「実 IME を動かす自動の道が無い」ことで、これ自体が最大の欠陥。

### 問題の表（再現手順つき）

「drive」= `--drive`（窓なしの打鍵。TSF を通らない）で確かめられる。「実 IME」= 現状は実際の入力でしか起きない（⑸ の台座で自動にする）。

| # | 症状 | 原因（コードの根拠） | 再現 | 重さ |
|---|---|---|---|---|
| P-1 | 複数の窓（フレーム）で未確定が共有される。変換中にほかのフレームへ移ると、未確定が残るか別の窓に確定が出る | `Impl::composition` が 1 つ。`Ime::attach` が全 HWND を同じ `ITfDocumentMgr` に結ぶ。`commit` は `focused` へ送る | 実 IME ＋ `make-frame` で 2 窓。変換中に `Alt+Tab` や窓のクリック | 高 |
| P-2 | 変換中の下線が一様。入力中・変換済み・変換中の文節の見分けが「太いか否か」だけ | `readTarget` が `TF_ATTR_TARGET_*`／太線の範囲だけ読む。ほかの属性（点線・実線・色）を捨てる | 実 IME（日本語を打つ） | 中 |
| P-3 | 候補窓の位置が不正確: 2 文節目を選んでも位置が動かない。変換の始まりで前のキャレットの位置に出る恐れ。折り返す長い未確定でずれる | `GetTextExt` が範囲を無視して `f->caret`（直前の描画の値）を返す。描画の後に `layoutChanged` するだけ | 実 IME（長めの文を変換して文節を移す） | 高 |
| P-4 | 英字固定が利用者の IME の状態を書き換える。変換モード（ひらがな／全角英数）を覚えない。区画の書き換えが IME に効くかも未確認 | `setAsciiOnly` が OPENCLOSE 区画を直接 `SetValue`。モードは触らず、戻すとき「開」へ強制 | 実 IME（`M-x`・`y-or-n-p` の前後で入力モードを見る） | 高 |
| P-5 | 打鍵の入口が 2 本で、片方にだけ効く修正が出る | フックと `handleKeyMessage` の二重 | コード | 中 |
| P-6 | 前置きキー（`C-x`）の直後に速く打つと、次の字が変換中になる（#11・K-1） | 前置きの状態は中核の写し経由で、UI の判定（`imeView()`）が遅れる。保留は作らない決定 | 実 IME で `C-x` の直後すぐ `b` | 中 |
| P-7 | 英語配列の `Alt+`` が `M-`` として中核へ行き、IME の切り替えに届かない。`Shift+0` は英字配列の `)` になる（#12・K-M-4） | `routeRawKey` が修飾つきを先に中核へ。TSF の予約キーを問い合わせない | 実 IME（英語配列のキーボード） | 中 |
| P-8 | 読み取り専用の窓・Dired・special-mode で IME が入っていると `q`・`n`・`d` が変換中の字になる（Enter で確定して初めて効く）。y/n（#10）だけは直った | 文字キーを無条件に IME へ渡す（`routeRawKey` の 4）。「入力を受けない」と TSF に伝えていない | 実 IME ＋ `M-x dired` で `n` | 高 |
| P-9 | 変換中の `C-g` が何も起こらない。変換を取り消せない（`Esc` は IME が処理） | `if (composing) return;`（IME が食べなかった打鍵を捨てる）。コアは変換中かを知らず、キーマップに載せられない（AD-1 の観点でも UI の直接処理は不可） | 実 IME（変換中に `C-g`） | 中 |
| P-10 | 確定列と undo の束ね・マクロの記録・前置引数 `C-u 3` の整合が未確認 | 確定は `handleText` → `self-insert-command` だが、IME 経路での確かめが無い | **drive 可・未実行**（`commit` 語で確定 → `undo`・マクロ・`C-u 3` を台本に。計画の役はビルドと実行をしていない。段 2-c の最初の作業）。実 IME の半分は段 0 の台座で | 中 |
| P-11 | 周辺の文章をテキストストアに出していない。再変換・文脈変換・予測が弱く、音声入力や絵文字パネルは同じ口に入るかも未確認 | `GetText` は未確定の部分しか返さない。`GetACPFromPoint` は 0 固定 | 実 IME（確定済みの語を選んで 変換 キー） | 中 |
| P-12 | TSF が落ちた・再起動した・入力方式を切り替えた時の扱いが無い。`Ime::start` の失敗は黙って素の字に落ちる | `ITfThreadMgrEventSink`・`ITfInputProcessorProfileActivationSink` を購読していない | 実 IME（入力方式の切り替え） | 低 |
| P-13 | 未確定はスナップショットのカーソル（非同期）の位置に重ねて描く。中核が遅れると古い位置に出る | `Impl::composition` は UI のスレッドの値、位置は写しのカーソル | 実 IME ＋中核を遅らせる | 低 |
| P-14 | 変換中の表示が出る場面の確かめが偏っている: 文章の窓・ミニバッファは撮影済み。**isearch の検索語行・端末の char モード・分割窓**は未確認 | — | 撮影の差し込み口 `NEM_TEST_COMPOSITION` で絵だけ | 中 |
| P-15 | **検証の仕組みが無い**: `--drive` の `commit` は TSF を通らない。`NEM_TEST_COMPOSITION` は描画だけ。本物の合成を自動で起こす手段が無い | — | — | **最高（根本）** |
| P-16 | IME の状態（開閉・変換モード・変換中か）を外から読む口・制御するコマンドが無い（`C-\` 相当・MCP・`--drive`） | `ascii-input` の 1 行だけが `dump` に出る | — | 中 |

実 IME が要るものは、段 0 の台座ができるまで「未確認」のまま（利用者の環境で動かして確かめることは、台座ができた後は不要）。

---

## ⑵ 要件一覧

出典: 共通仕様 `keys.md`（§2.1・§2.4・§5・§7）・`display.md`（§7）・`concepts.md`（§6 の undo・§7 のミニバッファ・§12）・`features.md`（isearch）・`ad1-commands.md`・`conformance.md`。「追加」は仕様に書かれていない必要事項で、根拠を添える。段は ⑹、確かめは ⑸ のレベル（L1 論理・L2 偽 TIP・L3 実 IME・L4 drive・L5 撮影）。

### 入力の流れ

| 番号 | 要件 | 出典 | 段 | 確かめ |
|---|---|---|---|---|
| R-1 | 変換中（未確定がある）は、キーはすべて IME へ渡す。Control・矢印も含む | keys §2.1-1 | 2 | L1・L2 |
| R-2 | 修飾（Control・Meta）つきのキーと名前キーは IME を通さず、キー名にして中核へ。修飾の無い `RET`・`DEL`・矢印も同じ | keys §2.1-2 | 2 | L1 |
| R-3 | 前置きキーの途中の修飾なしの文字キーは、IME に渡さず英字配列で文字にして中核へ。IME が開いたままで効く（`C-x b`・`ESC x`） | keys §7.1 | 2 | L1・L3 |
| R-4 | 前置引数の途中は、英字配列の結果が `0`〜`9`・`-` のときだけ同様に中核へ | keys §7.1 | 2 | L1 |
| R-5 | 確定列は 1 回の `TextEvent`。前置き・前置引数の途中で 1 文字ならキーとして、2 文字以上なら前置きを捨てて文字列として扱う | keys §2.4-1,2 | 2 | L4・L3 |
| R-6 | 確定列の行き先（読み取り・ミニバッファの補完・isearch・端末の char モード・モードの 1 文字キー・`self-insert-command`）は中核が決める。UI は行き先を知らない | keys §2.4-3〜7・AD-1 | 2 | L4 |
| R-7 | IME が文字にしなかった編集操作（改行・後退削除・タブ・前方削除）はキー名にして中核へ | keys §2.1-5 | 2 | L1・L2 |
| R-8（追加） | 前置きの後の 1 打を前置きの判定より先に中核へ送る入口は 1 本。複数の入口に同じ判断を書かない | 大原則 2・P-5 | 2 | L1 |

### 英字固定・入力不可

| 番号 | 要件 | 出典 | 段 | 確かめ |
|---|---|---|---|---|
| R-9 | `wantsASCIIInput` が真の間（コマンド名・設定項目名・y/n・yes/no の問い）は日本語が入らない。終わったら入力方式・変換モードが元どおり | keys §7.2・S-62 | 2 | L2・L3 |
| R-10（追加） | 利用者の入力方式の状態（開閉・変換モード）を、利用者の操作と `ime-*` コマンドの外で書き換えない。英字固定・入力不可の方針で状態を書き換えない（方式は IME-7）。窓が前面でないとき・試験の形（`NEM_SNAPSHOT` など）は一切触れない。失敗（落ちる・別の窓へ移る）でも利用者の状態を残さない | 「IME の設定を変えない」・P-4 | 2 | L1・L2・L3 |
| R-11（追加） | 文字を受けない場面（読み取り専用の窓で、ミニバッファ・isearch・読み取りの最中でも、端末の char モードでもない時）は、IME が変換を始めない。`q`・`n`・`d` などのモードのキーが IME オンのまま即座に効く。**端末のバッファは読み取り専用だが、char モードでは日本語を受ける（R-30）ので除く**（コード上、端末のバッファは `setReadOnly(true)`） | keys §2.4-7 の趣旨・P-8 | 2 | L1・L2・L3・L4 |

### 表示

| 番号 | 要件 | 出典 | 段 | 確かめ |
|---|---|---|---|---|
| R-12 | 未確定の文字をポイントの位置に下線つきで差し込み、折り返しもする。バッファは変えない | display §7・keys §7.3 | 1（現行維持） | L5 |
| R-13 | 変換中の文節は太い下線 | display §7 | 1（現行維持） | L5 |
| R-14（追加） | 未確定の部分ごとに属性（入力中＝点線・変換済み＝細い下線・変換中の文節＝太い下線）を描き分ける。根拠: TSF の表示属性（`TF_DISPLAYATTRIBUTE`）が部分ごとに返す | 追加・P-2 | 1 | L2・L5 |
| R-15（追加） | 未確定の中のカーソル（挿入点）を表示する | display §7 の趣旨 | 1 | L5 |
| R-16（追加） | 明るい・暗い配色で、未確定と属性が読める。下線の種類と太さは IME の属性に従い、色は nem の配色から決める（TIP の色は使わない） | 見た目を揃える | 1 | L5 |
| R-17 | 候補窓の位置は、変換中の文節の矩形（なければカーソル）に付く。スクロール・折り返し・DPI・複数モニタ・ミニバッファ・端末のセルでも正しい | keys §7.3 | 1・3 | L2・L5 |
| R-18 | 手で横に送った行・窓の外にカーソルがある行でも、未確定が見える（H をポイントへ寄せる） | display §7・K-DISP-8 | 1（現行維持） | L5 |
| R-19（追加） | isearch の検索語・端末の char モードのセル・ミニバッファでも、変換中の文字が上と同じに出る | 追加・P-14 | 1 | L5 |

### 編集との整合

| 番号 | 要件 | 出典 | 段 | 確かめ |
|---|---|---|---|---|
| R-20 | 変換中はバッファが変わらず、取り消しの履歴に入らない。確定は 1 回の `self-insert-command`（連続入力の結合は 20 コマンドごと。concepts §6.1） | keys §7.3・concepts §6 | 2 | L4・L3 |
| R-21 | キーボードマクロ: 確定列は確定した文字列として記録し、再生で IME を通さない | AD-1・concepts（マクロ） | 2 | L4 |
| R-22 | 前置引数: `C-u 3` ＋確定列は `count: 3` の `self-insert-command` | concepts §12 | 2 | L4 |
| R-23（追加） | 変換中の `C-g` は変換の取り消し（未確定を捨て、バッファに何も入らない）。`Esc` は IME が処理する。根拠: Emacs の `keyboard-quit` の意味・keys §2.1-5 で取り消し操作が `C-g` に対応 | 追加・P-9 | 2 | L2・L4 |
| R-24 | 前置きの途中の 2 文字以上の確定は、前置きを捨てて文字列として挿入する | keys §2.4-2 | 2 | L4 |

### コマンドと状態

| 番号 | 要件 | 出典 | 段 | 確かめ |
|---|---|---|---|---|
| R-25（追加） | コマンド `ime-on`・`ime-off`・`ime-toggle`・`ime-status`。OS の入力方式の開閉と状態の取得。キーの割り当ては利用者が付ける（既定は付けない。Emacs 自前の入力方式 `C-\` を作らない D-15 とは別で、OS の IME を操作するもの） | AD-1・P-16 | 1（骨格）・2 | L4 |
| R-26（追加） | IME の状態（開閉・変換モード〔ひらがな・カタカナ・全角英数・半角英数・半角カナ〕・変換中か）を `--drive` の `dump`・MCP・JS から読める | AD-5・検証 | 1 | L4 |
| R-27 | IME のモード切り替えのキー（半角/全角・無変換・変換・ひらがな・英語配列の `Alt+``）が効く。Emacs のキーと衝突する組は、利用者が `ime-toggle` を割り当てる | keys §7・P-7 | 2 | L3 |
| R-28 | `ime-composing` の間のキーの割り当てはキーマップで決まる（`C-g` → `ime-cancel` など）。UI がキー名を直接比べない | AD-1・P-9 | 2 | L1（ad1-check）・L4 |

### 場面・環境

| 番号 | 要件 | 出典 | 段 | 確かめ |
|---|---|---|---|---|
| R-29 | ミニバッファ（ファイル名・バッファ名は日本語可）・query-replace の入力・isearch は日本語が入る | keys §7.2・features | 1・2 | L4・L5 |
| R-30 | 端末（char モード）: 変換中は端末へ何も送らず、確定列は `terminal-send-string` | keys §6 | 2 | L4 |
| R-31（追加） | 窓（フレーム）ごとに変換が独立する。窓を替えた時は変換を確定して終える（途中の未確定を別の窓に持ち越さない） | P-1 | 1・3 | L2 |
| R-32 | マウス・メニュー・ドロップの前に、変換中の文字を確定する | 現行 | 3（現行維持） | L2 |
| R-33 | 絵文字・サロゲート対・結合文字・国旗の確定が壊れない。2 文字以上の確定は 1 書記素でも文字列 | keys §2.4 | 3 | L2・L4 |
| R-34 | 前置きキーの直後に速く打っても、字は IME に入らず中核へ（#11） | keys §7.1・P-6 | 3 | L2・L3 |
| R-35 | OS の入力パネル（絵文字 `Win+.`・音声入力 `Win+H`・クリップボード履歴）が同じ口に入り、パネルがカーソルの位置に出る | os-integration | 4 | L3（可能な範囲）・L2 |
| R-36（追加） | TSF の障害（`ctfmon` の再起動・入力方式の切り替え・プロファイルの変更）で落ちず、止まらず、再接続する | P-12 | 3 | L2 |
| R-37（追加） | 速さ: IME のオンとオフで、1 打あたりの UI スレッドの処理時間が測れる範囲で同等。上限の数値は段 4 の測定で決める | 軽快・快速が第一 | 4 | L2・計測 |
| R-38（追加） | 再変換・周辺の文章を使った変換が効く | P-11 | 4 | L3 |
| R-39 | **範囲外の決定**: 縦書き・右から左・手書き専用の UI は扱わない。共通仕様に縦書き・右から左の組版が無く、変換中の表示が行の横書きで完結するため。画面読み上げ（UIA）への変換中の通知は、nem 全体の UIA の課題として別に扱う | 仕様に無い | — | — |

---

## ⑶ API の選定と決定の理由

### 比較

| 候補 | 判断 | 理由 |
|---|---|---|
| **TSF（`ITextStoreACP2` を自前で実装）** | **採る（決定）** | Win32 のデスクトップアプリが IME・手書き・音声・絵文字パネルなど**全部の入力サービスを受けられる唯一の現行の口**。未確定の範囲・表示属性・候補窓の位置（`GetTextExt`）・周辺文脈（`GetText`）・予約キー・区画（開閉・変換モード）・入力スコープを細かく扱える。`ITfThreadMgr`・`ITfKeystrokeMgr`・`ITfConfigureSystemKeystrokeFeed` を使い、打鍵を IME へ渡す前に AD-1 の振り分けが入れられる。既に実機で変換・確定が通っている（b7 の記録）。 |
| IMM32（`WM_IME_*`・`ImmGet*`） | **採らない（決定。切り捨て）** | 1990 年代のレガシーの口で、コアの「レガシー・互換性は切り捨てる」に反する（決定の根拠はこれ）。コードに 1 行も置かず、`scripts/ime-check.ps1`（段 1 で作る）で `imm.h`・`Imm*`・`imm32.lib` を禁止する。（補足・未確認: IMM32 では OS の入力パネル・音声・手書きが入らない、という点は Learn の記述で確かめていない。決定には使わない） |
| `Windows.UI.Text.Core`（`CoreTextEditContext`） | **採らない（決定）** | ① Windows SDK 10.0.26100 のヘッダに HWND から取る入口（`ICoreTextServicesManagerInterop` 相当）が無い（ヘッダ全体を検索して確認）。Learn の説明も取り口は `CoreTextServicesManager`（`GetForCurrentView`。ビューの前提）で、Win32 の窓での使い方は書かれていない。② 外部の配布物（Windows App SDK）に同等の入口があるかもしれないが、あっても外部依存で「外部依存はゼロ（OS 同梱だけ）」に反する（存在は未確認。決定には使わない）。③ Learn の説明は、TSF 同様の抽象を Windows アプリの自作の編集部品向けに出すもの。代わりに得られる「ロックやスレッドの面倒を OS が見る」利点は、TSF の `ITextStoreACP2` を小さく保ち、検証の台座で押さえることで得る。 |
| `ITextInputContext`・Windows 11 の新しいテキスト入力（`TextInputPanel` 系） | **採らない（決定）** | Win32 のカスタム編集部品向けの別の公開の口は SDK に無い。Windows 11 の入力パネル（絵文字・音声・クリップボード履歴）は TSF の入力として同じ文書に入る（R-35 で確かめる）。 |
| UI を持たない TSF（`ITfUIElementMgr`。候補一覧を自分で描く） | **今は採らない（決定）** | 候補窓は OS の標準の UI（TIP の UI）を使う。自分で描くと各 IME の見た目と機能（予測候補・クラウド候補）を再実装することになり、OS の性能の活用に反する。位置は `GetTextExt` で正確に渡す。 |

出典: Windows SDK 10.0.26100 のヘッダ（`msctf.h`・`textstor.h`・`windows.ui.text.core.idl`。`ICoreTextServicesManagerInterop` を含むヘッダは SDK に無い）・Microsoft Learn「Text Services Framework」・「Custom text input overview」・`ITfInputProcessorProfileMgr::ActivateProfile`。

### DirectWrite・WebView2（JS ホスト）との結び付き

- 描画は現行の DirectWrite/Direct2D のまま。**未確定の文字の配置（桁・書記素・折り返し・横送り）の計算を、描画と候補窓の位置の両方が使う 1 つの純関数にする**（`measureComposition`。段 1）。`GetTextExt` はこの関数の結果をスクリーン座標にして返し、描画を待たない（P-3・P-13 の解消）。
- 属性: `ITfDisplayAttributeMgr` で `TF_DISPLAYATTRIBUTE`（`lsStyle`・`fBoldLine`・`bAttr`）を引く。下線の種類と太さだけを使い、色は nem の配色から決める（R-16）。属性の解決は差し替え可能な窓口にする（偽の TIP の試験で使う。⑸）。
- WebView2: IME の入力は JS には来ない。編集は常にコア（確定列は中核の `handleText` へ）。JS は `ime-*` コマンドと `nem.call("ime-status")` で状態を読み、操作する。
- 打鍵の経路は「窓のメッセージ → UI（TSF へ）→ 中核の入力の列」で、JS ホストを通らない。

### 決定（仮のものは段 0・段 1 の測定で確定する。確定時に `docs/decisions.md` の W-42 以降へ移す）

| 番号 | 決定 | 状態 |
|---|---|---|
| IME-1 | TSF を直接使う。IMM32・CoreText は使わない | 決定 |
| IME-2 | 打鍵は `DisableSystemKeystrokeFeed` ＋ `ITfKeystrokeMgr` の手動の供給を続ける（AD-1 の振り分けを IME より先に入れるため）。入口は**メッセージ輪の前処理 1 本**にし、`WH_KEYBOARD` フックは廃止する | 仮（段 0 でフックが要る場面〔メニューの輪・窓の移動〕の有無を測る） |
| IME-3 | 文書は**窓（フレーム）ごと**に `ITfDocumentMgr`・`ITfContext`・`TextStore` を持つ。スレッドマネージャは 1 つ | 決定 |
| IME-4 | 段 1〜3 の文書は「未確定だけ」（現行）。段 4 で周辺文脈を読み取り専用で足す（再変換・文脈変換） | 決定 |
| IME-5 | 属性は部分ごとに読み、下線の種類・太さだけを使い、色は nem の配色から決める | 決定 |
| IME-6 | 候補窓は OS の標準 UI。`GetTextExt` は範囲に対応する矩形を `measureComposition` から同期で返す | 決定 |
| IME-7 | 入力の方針は 3 値 `Normal`／`AsciiOnly`／`Disabled`。実現は優先順に ①**UI の迂回**: 方針が `AsciiOnly`／`Disabled` の間は、`routeRawKey` が印字できる文字キーを TSF に渡さず、`ToUnicodeEx` の字をそのまま中核へ送る（`wantsASCIIInput` は既に `ImeView` に入っているが `routeRawKey` が使っていない）。TSF の状態も利用者の IME の状態も書き換えないので R-10 を自明に満たし、L1 で試験できる。欠点は、IME の表示（「あ」）がそのままなこと ②`ITfThreadMgr::AssociateFocus(hwnd, nullptr)`（その窓の TSF を外す）③入力スコープ（`IS_ALPHANUMERIC_HALFWIDTH`）④`TS_SD_READONLY`（`GetStatus`）。OPENCLOSE 区画の書き換えは採らない。①が R-9・R-10・R-11 を満たすなら①だけを採る（②〜④は実装しない）。採用の基準: 利用者の開閉・変換モードが前後で不変・前面でない窓でも動く・失敗時に元に戻る。変換中に方針が変わる場合（窓の切り替え）は、先に変換を確定する | 仮（段 0-c で ①〜④ を実機の IME で測って確定） |
| IME-15 | モード行・タイトルには IME の状態を出さない。OS のタスクバーの入力方式の表示（「あ」「A」）があり、共通仕様のモード行の書式に IME の欄が無いため。状態は `ime-status`・`dump` の `ime:` 行・MCP で読む | 決定 |
| IME-8 | IME の状態（開閉・変換モード・変換中）は `ITfCompartmentEventSink` で購読し、`ImeEvent` として中核へ送る（OS ニュートラルな値）。中核は `ime-composing` のキー状態（キーマップ）と `ime-status` の戻り値に使う | 決定 |
| IME-9 | 変換中の `C-g` は、キーマップ `ime-composing` が `ime-cancel` に割り当てる（AD-1）。`ime-cancel` は境界を通って UI が `TerminateComposition` ＋未確定の破棄をする | 決定 |
| IME-10 | 前置きキー直後の速打ち（#11）は、保留を作らず**推測の変換と取り消し**で解く: 判定が古い可能性がある打鍵は IME に渡し、写しが追いついて前置きだったと分かったら未確定を捨てて字をキーとして中核へ送り直す。保留（b7 の失敗の方式）は使わない | 仮（段 3 で偽 TIP により遅延を注入して確定） |
| IME-11 | 修飾つきのキーは中核が先（Emacs のキーを OS の標準より優先）。IME の切り替えは、日本語配列のキー（半角/全角・無変換・変換・ひらがな）を TSF へ渡し、英語配列の `Alt+`` は `ime-toggle` の割り当てで受ける（共通仕様の変更案として出す） | 仮（段 2 で `Alt+`` の届き方を実測） |
| IME-12 | 文字を受けない場面（読み取り専用で、ミニバッファ・isearch・読み取り・端末の char モードのどれでもない）は方針 `Disabled`。中核が写しの `input.acceptsText` で答える | 決定 |
| IME-13 | TSF の障害は `ITfThreadMgrEventSink` で検知して再接続する。失敗しても素の字は通す（現行を維持） | 決定 |
| IME-14 | 縦書き・右から左・UIA への変換中の通知は扱わない（R-39） | 決定 |

---

## ⑷ 設計

### 構成

```
  OS（TSF・IME）
     ↑↓ COM
  src/shell/ime/
     ImeThread    ITfThreadMgr の Activate/Deactivate・手動の打鍵の供給(KeyFeeder)・障害の再接続・プロファイル/区画の購読
     ImeContext   窓ごと: ITfDocumentMgr + ITfContext + TextStore(ITextStoreACP2 + 合成の sink + 編集の sink)
     ImeAttr      表示属性の解決（差し替え可能な窓口）→ runs {start,end,下線の種類,太さ}
     ImeControl   方針(Normal/AsciiOnly/Disabled)・開閉・変換モードの読み書き（区画）
     ImeTrace     TSF の会話の記録（NEM_IME_TRACE）。検証の再生に使う
  src/boundary/ShellRules.cpp   routeRawKey（純関数。keys §2.1 の 1〜4。入口はここだけ）
     ↓ KeyEvent / TextEvent / ImeEvent{composing, open, mode}      ↑ Snapshot: wantsASCIIInput, acceptsText
  中核（UI 非依存）: handleText / キー状態 ime-composing / コマンド ime-*
     ↓ 写し: カーソル・行 → UI の measureComposition → 描画 / GetTextExt
```

- 現行の公開の形（`Ime::start/stop/attach/focus/keyDown/keyUp/commitComposition/layoutChanged/setAsciiOnly`）は段 1 では保つ（Shell の変更を小さく保ち、起動版を壊さずに中身を入れ替える）。段 2 で `ImeContext` を窓ごとに持つ形へ移し、旧 `ShellIme.cpp` を消す。

### AD-1・AD-5 への適合

| 操作 | コマンド | キーの割り当て（キーマップ） | 直接処理 |
|---|---|---|---|
| 確定列の挿入 | `self-insert-command`（既存。`text`） | 暗黙（文字・確定列） | 0 |
| 変換の取り消し | `ime-cancel`（新） | キーマップ `ime-composing`: `C-g` | 0（UI は `C-g` を比べない。変換中の IME が食べなかった打鍵は、キー名にして中核へ） |
| 入力方式の開閉 | `ime-on`・`ime-off`・`ime-toggle`（新） | 既定の割り当て無し（利用者が付ける。英語配列の `M-`` は共通仕様の変更案） | 0 |
| 状態の取得 | `ime-status`（新。`{open, mode, composing}`） | なし | 0 |
| 英字固定・入力不可 | コマンドでなく**状態**（`wantsASCIIInput`・`acceptsText` を写しで受け、UI が方針に変える）。キー名の比較は無い | — | 0 |

- コアと JS の界面（AD-5）: 上の 4 つのコマンドは中核の登録簿のコマンド。JS からも `nem.call` で呼べる。`ImeEvent` と `acceptsText` は OS ニュートラルな値で、TSF の語を中核へ出さない。
- `scripts/ad1-check.ps1` が通ること、追加した操作のコマンド名・キーマップの割り当て・直接処理が 0 であることを、各 issue の報告に書く。

### 打鍵の流れ（keys §2.1 に忠実に。入口は 1 つ）

1. メッセージ輪の前処理が `WM_KEYDOWN`／`WM_SYSKEYDOWN` を受ける（IME-2 が確定するまで現行のフックと同じ関数 `takeKey` を呼ぶ）。
2. `routeRawKey`（純関数）: 変換中→IME／修飾・名前キー→中核／前置きの後→中核（英字配列）／それ以外→IME。判定の材料は `ImeView`（写しの `keySequencePending` など）と `composing`。
3. IME へ渡すときは `TestKeyDown` → `KeyDown`。IME が食べなかったら、変換中でなければ `ToUnicodeEx` の字を `TextEvent` に、変換中なら**キー名にして中核へ**（`ime-composing` のキーマップが解決する。旧: 捨てていた）。
4. 確定列は `TextStore` が 1 回の `TextEvent` にする。中核の `handleText` が keys §2.4 の 1〜7 で行き先を決める。

### テキストストア（`ITextStoreACP2`）

- 保持: 未確定の文字列・選択（挿入点）・変換中かのフラグ・属性の runs。`GetStatus` は方針に従い `TS_SD_READONLY` を返せる。
- `RequestLock`・`OnLockGranted` の入れ子と非同期（`TS_S_ASYNC`）は現行の実機で通った形を保ち、試験（L2）で押さえる。
- `GetTextExt(acpStart, acpEnd)`: 範囲を `measureComposition` の矩形（画面の座標）に変換して返す。範囲が空・文書の外ならカーソルの矩形。`GetScreenExt` は窓のクライアント領域。
- `GetACPFromPoint`: 未確定の範囲の中の点なら ACP を返す（マウスでの文節の選択・ペン・タッチ）。段 3。
- 周辺文脈（段 4）: 文書を「カーソルの行を中心とした読み取り専用の窓」に広げ、未確定をその中に差す。再変換で IME が範囲を選んだら、`ime-replace-region` 相当のコマンド（新設の可能性。段 4 の issue で定義）で本文を置き換える。

### 描画

- `Composition` を `{text, caret, runs[]}` に広げる（`runs`: UTF-16 の範囲＋下線の種類〔なし・点線・実線〕＋太線）。`targetStart/End` は runs の太線から導く。
- 配置は `measureComposition`（文章の窓・ミニバッファ・isearch の検索語行・端末のセル）で 1 度だけ計算し、描画と `GetTextExt` が同じ値を使う。

### 共通仕様に足す案（OS ニュートラルな書き方。Windows の差分は `docs/osdepend/`）

- `keys.md` §7.4（新）: **IME の状態とコマンド** — `ime-on`・`ime-off`・`ime-toggle`・`ime-status`（戻り値 `{open: boolean, mode: string, composing: boolean}`。`mode` は `hiragana`・`katakana`・`fullwidth-alnum`・`halfwidth-alnum`・`halfwidth-katakana`・`direct`・`unknown`）。既定の割り当ては持たない。
- `keys.md` §7.5（新）: **入力を受けない場面**（読み取り専用でミニバッファ・isearch・読み取りが無い）は、OS の入力方式が変換を始めない。モードの 1 文字キーが入力方式の開閉に関わらず効く。
- `keys.md` §2.1: 1 に追記 — 変換中に IME が食べなかったキーは、キーマップ `ime-composing`（既定は `C-g` → `ime-cancel`）が決める。
- `display.md` §7: 未確定の部分ごとの下線の描き分け（入力中・変換済み・変換中の文節）と、未確定中のカーソル。
- `conformance.md`: 台本の語に `{"preedit": "文字列", "caret": n, "target": [a, b]}`・`{"ime-state": {...}}`・`{"ime-cancel": true}` を足す案（中核側だけで閉じる検証）。
- 追跡表 `docs/spec-sync.md` に S 番号の行を足す。
- `keys.md` §7.5 の「入力を受けない場面」は、読み取り専用で、ミニバッファ・isearch・読み取り・端末の char モードのどれでもない時（端末のバッファは読み取り専用だが、char モードでは日本語を受ける）。

---

## ⑸ 検証の仕組み（人でしか確かめられない項目を作らない）

`CLAUDE.md` と `docs/build-brief.md` の守り: `SendInput` 等の実入力の注入は使わない。利用者の nem・IME・`%USERPROFILE%\.nem` には触れない。前面を取らない。

### 5 つのレベル

| レベル | 何を | どう | 出来る段 |
|---|---|---|---|
| L1 論理 | `routeRawKey`・属性 → runs・ACP と UTF-16 と書記素の対応・方針の状態機械・`measureComposition` | 単体の試験（`tests/ime/unit`）。窓も TSF も無し | 1〜 |
| L2 偽の TIP | TSF の本物の合成（開始・更新・文節・確定・部分確定・取り消し・端末側からの終了・ロックの入れ子と非同期・属性・`GetTextExt` の呼ばれ方・障害） | 検証用の exe `ime-harness`（出荷しない。CMake の別ターゲット）。自分の隠れた窓（画面の外・非アクティブ）に `Ime` 層をつなぎ、**同じスレッドのもう 1 つの TSF クライアント**を「偽の TIP」として `AdviseKeyEventSink` し、`StartComposition` で合成を起こす。`TestKeyDown`／`KeyDown` は production と同じ経路 | 0 |
| L3 実 IME | 本物の Microsoft IME で `nihongo` → 変換 → 確定が `日本語` になる／属性が返る／`GetTextExt` が妥当／英字固定・入力不可の方針が効く／ホットキー | `ime-harness --real`: 検証用プロセスの中だけで `ITfInputProcessorProfileMgr::ActivateProfile(... TF_IPPMF_FORPROCESS)` により、このプロセスの全スレッドだけに日本語プロファイルを有効にし（ヘッダ・Learn の記述: 「そのプロセスの全スレッド」。**利用者の他のウィンドウには効かない見込みを段 0-a で実測して確定**）、`ITfKeystrokeMgr::KeyDown` に仮想キーを直接渡す。登録も前面も不要 | 0 |
| L4 drive・iface-diff | 確定列の行き先（keys §2.4 の 1〜7）・undo の束ね・マクロ・前置引数・`ime-*` コマンド・`dump` の `ime:`／`ascii-input`／`ime-suppressed` 行・登録簿 | `--drive` の新しい語: `preedit <文字列> [caret [始め 終わり]]`・`ime-event open|off|composing …`・`commit`（既存）。`scripts/iface-diff.ps1` に抽出器 `ime`（keys §7 の章）を足す。台本は `conformance/` に置く | 1〜 |
| L5 撮影 | 属性ごとの下線・候補窓の位置の根拠となる矩形・isearch／端末／ミニバッファの未確定の絵 | 既存の画面の外の撮影（`tests/display-shots`）。差し込み口 `NEM_TEST_COMPOSITION` に `NEM_TEST_COMPOSITION_RUNS=0-2:dotted,2-4:thick` を足す | 1 |

### b7 の方法で何が再現できるか

`docs/proto-logs/b7-real-ime-1〜3.log` の方法は、**利用者が実際に打つ**ことで本物の IME を通した記録（打鍵・合成の状態・確定の列）を取るもの。再現できるのは「その打鍵の列を `NEM_SHELL_LOG` の記録として読み、期待の列（確定「日本語」など）と照合する」ところまでで、利用者の打鍵を待つので回帰の自動化にはならない（人でしか確かめられない項目になる）。`docs/proto-results.md` の B7(a)（試作が自分のスレッドで日本語 IME を入れて自動で確かめる案）は、`ActivateProfile` が**入力方式を全部の窓で共有**している状態（`SPI_GETTHREADLOCALINPUTSETTINGS` が 0）を書き換えるので、安全の規則の中では組めない、と記録されている。今回の台座がそれと違う点は、`ActivateProfile` の `TF_IPPMF_FORPROCESS`（Learn: 「そのプロセスの全スレッド」に有効にする）で、**検証用プロセスだけ**に限る点。この限定が実際に効くかは未確認で、段 0-a が測る。測れるまで L3 を回帰に載せない。

**利用者の IME を変えないことの番人（段 0-a の必須）**: ① 検証の前後で、利用者の入力方式の状態（現在の入力言語と有効なプロファイルの一覧・既定の入力方式）を、検証用とは別の観測の手順で読んで保存し、差があれば検証を失敗にする。② 読めない場合は検証を始めない。③ 検証用プロセスは終了時に `Deactivate` して、異常終了でも OS 側の状態が残らないことを同じ番人で確かめる。

### 段 0 の試作が答えること（結果で計画を確定する）

- **0-a 実 IME をプロセス限りで動かせるか**: `FORPROCESS` の活性化が他のプロセスの入力の状態を変えない（上の番人で確かめる）／前面でなくても `KeyDown` が MS-IME に届く／検証の終わりに元へ戻る。**成り立たないなら**、代替として **TSF の会話の記録と再生**を採る: `NEM_IME_TRACE=<パス>` で `TextStore` への全呼び出し（ロック・`SetText`・`SetSelection`・`GetTextExt`・属性）を JSONL に記録し、`ime-replay` が記録を `TextStore` に当てて期待（確定列の並び・runs・矩形）と照合する。記録は、利用者が普段使いの中で一度オンにして取る（確かめの手作業ではなくデータの採取。以後の回帰は自動）。
- **0-b 偽の TIP**: 同じスレッドで 2 つ目のクライアントがキーの sink になれるか（`fForeground` の扱い）・合成を起こせるか・表示属性の GUID の解決（登録されていない GUID は `ITfDisplayAttributeMgr` で引けないので `ImeAttr` の窓口を差し替える）。
- **0-c 英字固定・入力不可の機構**: IME-7 の 4 案のうち、まず ①（UI の迂回: 印字できるキーを TSF に渡さず中核へ）が R-9・R-10・R-11 を満たすかを L1・L2 で確かめ、満たすなら ①だけを採る。満たさない場合だけ ②`AssociateFocus(nullptr)` ③入力スコープ ④`TS_SD_READONLY` を実機の IME で測る。採用の基準は IME-7 に書いたとおり。結果を `docs/decisions.md` へ（仮→確定。測定値を添える）。

### 回帰の保ち方

- `scripts/ime-check.ps1`: IMM32 の禁止・`DisableSystemKeystrokeFeed` の対の `EnableSystemKeystrokeFeed`・`Ime` 層の外で TSF の型を使っていない・`commitComposition` の呼び出し元の一覧。`scripts/regress.ps1` に載せる。
- `tests/ime/` の L1・L2 は毎回の `regress`。L3 は段の区切りごと（実 IME は遅いため）。
- `docs/review-checklist.md` の確かめ（AD-1・iface-diff・起動版の版）を各段の完了の前に別のレビュー役が通す。

---

## ⑹ 段階・所要・並列・移行

いずれも**起動版を壊さない**: 現行の `Ime` の公開の形を保って中身を入れ替え、旧の実装は置き換えが済んだ段で消す（残した分岐・環境変数の切り替えは作らない。戻すときは git）。着手時刻は未定なので、見込みは着手からの壁時計。

### 段 0: 検証の台座（約 1.5 時間・3 本並列）

| 作業 | 依存 | 出口 |
|---|---|---|
| 0-a 実 IME のプロセス限りの駆動 | なし | go／no-go。no-go なら記録・再生へ |
| 0-b 偽 TIP と `ime-harness` の骨格 | なし | L2 の最初の試験（「か」の合成と確定）が通る |
| 0-c 英字固定・入力不可の機構の測定 | 0-a の成否で実機の測り方が変わる（0-a が no-go でも偽 TIP で動きは見られるが、確定には実 IME が要る） | IME-7 の確定 |

### 段 1: 最初の動く版（約 2 時間。30 分刻みで出す）

| 起動版 | 作業 | 依存 | 並列 |
|---|---|---|---|
| I0（着手 +30 分） | `ime-on`・`ime-off`・`ime-toggle`・`ime-status`（中身が無ければ「未実装: 名前」）・`ImeEvent`・`dump` の `ime:` 行・`--drive` の `preedit`／`ime-event`・`scripts/ime-check.ps1`・iface-diff の `ime` 抽出器（#91） | なし | ○ |
| I1（+1 時間） | `ImeAttr` と runs・`Composition` の拡張・属性ごとの下線の描画・`NEM_TEST_COMPOSITION_RUNS`（#89） | なし | ○ |
| I2（+1.5 時間） | `measureComposition`・`GetTextExt` の範囲対応（#90） | I1 の runs | ○（描画の関数は I1 と衝突しないよう分ける） |
| I3（+2 時間） | 窓ごとの `ImeContext`・窓切替の確定（#88） | I2 | ○ |

### 段 2: 正常系（約 4 時間・3 本並列）

| 作業 | 依存 |
|---|---|
| 2-a 入口の一本化（フック廃止）・`ImeThread` と `KeyFeeder`・`routeRawKey` の整理・IME のモード切り替えのキーと `Alt+``（#12）の実測 | 段 0-a・段 1 |
| 2-b 方針（`Normal`／`AsciiOnly`／`Disabled`）の実装・`acceptsText`・区画の書き換えの撤去（#10 の残り・P-4・P-8） | 段 0-c |
| 2-c `ime-composing` のキーマップ・`ime-cancel`・確定列と undo／マクロ／前置引数の整合（L4 の台本）・各コマンドの中身 | I3 |

### 段 3: 準正常・異常（約 4 時間・2 本並列）

| 作業 | 依存 |
|---|---|
| 3-a 前置きキー直後の速打ち（推測の変換と取り消し）（#11） | 2-a |
| 3-b 窓切替・マウス・DPI・複数モニタ・書記素（絵文字・サロゲート・結合文字）・TSF の障害と再接続・`GetACPFromPoint` | 段 1・2 |

### 段 4: 品質（約 4 時間・2 本並列）

| 作業 | 依存 |
|---|---|
| 4-a 周辺文脈（読み取り専用の窓）・再変換・OS の入力パネルの位置 | 段 2 |
| 4-b 性能の測定（IME オン・オフで 1 打の処理時間）・上限の決定・計測の口（`perf`） | 段 2 |

### 危険と対策

| 危険 | 影響 | 対策 |
|---|---|---|
| TSF の COM のライフタイムの誤り（解放順・循環参照・`Deactivate` 後の呼び出し） | 終了時や窓の破棄で落ちる | 窓ごとの文脈の寿命を `ImeThread` が一括管理（窓の破棄 → `Pop` → `ITfContext` 解放の順を 1 か所に）。L2 で窓の作成と破棄を繰り返す試験。`ComPtr` のみ・生ポインタを持たない |
| スレッド: TSF は UI スレッド（STA）。中核は別スレッド | 古い写しで判定がずれる | TSF の呼び出しは UI スレッドだけ。中核とは入力の列（`Inbox`）と写しだけで往復。`GetTextExt` は写しの値だけで同期に返す（待たない）。#11 は IME-10 |
| WebView2 のメッセージ輪との相性 | WebView2 の内部の窓へ入る打鍵と取り合う | 打鍵の前処理は nem の窓にだけ効かせる（`find(m.hwnd)`）。JS ホストは非表示の窓で、キー入力を持たない。段 0-b で確認 |
| DPI・複数モニタ | 候補窓が違う位置に出る | `measureComposition` を DIP で持ち、スクリーン座標への変換を 1 か所に。段 3 で 100%・150%・別モニタを撮影と矩形で確かめる |
| 複数フレーム | 未確定が窓をまたぐ | IME-3（窓ごとの文脈）。L2 で 2 窓の試験 |
| 実 IME の自動駆動が成り立たない | 検証の穴 | 段 0-a で先に決める。代替は TSF の会話の記録と再生 |
| `AssociateFocus(nullptr)` が期待どおりに効かない・状態表示が変になる | 英字固定が効かない | 段 0-c で 3 案を測る。順に代替 |
| OS のアップデートで TIP の挙動が変わる | 将来の回帰 | L3 を段ごとに回し、結果を記録（`docs/proto-logs/`） |
| 作業の並列によるファイル衝突（`Shell.cpp` が大きい） | 取り込みの衝突 | 段 1 で `src/shell/ime/` に分け、`Shell.cpp` の変更を呼び出しの 1 行ずつに限る。各役は別の worktree で作業 |

---

## 実装の issue（ラベル `ime`）

親 #84。段 0: #85（実 IME のプロセス限りの駆動）・#86（偽 TIP と `ime-harness`）・#87（英字固定・入力不可の機構）。段 1: #89（属性ごとの下線・I1）・#88（窓ごとの文脈）・#90（候補窓の位置）・#91（`ime-*` の骨格・I3）。段 2: #92（入口の一本化・#12）・#93（方針・#10 の残り）・#94（変換中の `C-g`・整合）。段 3: #95（速打ち・#11）・#96（窓切替・DPI・障害）。段 4: #97（周辺文脈・再変換・入力パネル）・#98（性能）。共通仕様の変更案: #99。
