# 入力の確かめ（実キーボード・IME・実マウス・OS のドラッグ）

`CLAUDE.md` の守りにより、実入力の注入（`SendInput`・`SendKeys`・`keybd_event`・`SetCursorPos`・`mouse_event`）は使わない。利用者の nem・IME・`%USERPROFILE%\.nem` には触れず、窓の前面も取らない。
このため「実キーボード・IME・実マウス・OS のドラッグ」は、次の仕組みで確かめる。人でしか確かめられない項目は作らない（作らざるを得ないなら、仕組みの欠陥として直す）。
作った仕組みは `scripts/regress.ps1` から毎回走る（実 IME の項だけ手元で走らせる）。

## 1. 仕組みの一覧

| 入力 | 仕組み | 置き場 | 確かめる物 |
|---|---|---|---|
| 実マウス（押す・動かす・離す） | 窓へ `PostMessage`（`WM_LBUTTONDOWN`・`WM_MOUSEMOVE`・`WM_LBUTTONUP`）。窓は画面の外・非アクティブ。絵は中でスワップチェーンのバックバッファを BMP に書いたもの（`NEM_SNAPSHOT`。`PrintWindow` ではないので、エコー・モードラインも写る） | `tests/display-shots/verify.ps1`（`modeline-*`）・`shot-lib.ps1` | モードラインのクリック・押したまま本文へ引く: エコーに誤りが出ない・本文は変わらない。本文のドラッグ: 領域が強調される。ビープは窓なしの打鍵 `regress.ps1` の `mouse-modeline-drag`（`beeps: 0`） |
| 実キーボード（文字） | 窓へ `PostMessage(WM_CHAR)`（`scripts/launch-check.ps1 -Type`）。`WH_KEYBOARD` のフックは、メッセージの輪が `WM_KEYDOWN`/`WM_KEYUP` を取り出すときに呼ばれるので、`PostMessage` した `WM_KEYDOWN` も `keyboardHook`・`routeRawKey` を通る（`launch-check.ps1 -Keys`・`verify.ps1` の `keys-*`） | `scripts/launch-check.ps1`・`tests/display-shots/verify.ps1` | 文字・`RET`・`DEL`・矢印などの修飾なしのキーが、窓の入口からコアまで届く |
| 実キーボード（`C-`・`M-` の組） | 窓なしの打鍵 `nem --drive`（`key C-x`。コアの入口の `KeyEvent` を直接入れる）と、`nem.keys`（init.js・台本） | `scripts/regress.ps1`・`scripts/drive-check.ps1`・`tests/term-spec` | キーの解決・キーマップ・コマンドの呼び出し（AD-1）。`routeRawKey`（IME・コア・OS の振り分け）は純関数で、`src/boundary/ShellRules.cpp` |
| IME（TSF） | 検証用の台座 `nem-ime-harness`: 本物の `Ime` 層（`src/shell/ShellIme.cpp`。変更しない）を画面の外の窓につなぎ、同じスレッドのもう 1 つの TSF クライアントを「偽の TIP」にして、TSF の本物の合成（`StartComposition`・`ITfRange::SetText`・`SetSelection`・`EndComposition`・`ITfInsertAtSelection`・`ITfContextView::GetTextExt`・`GetScreenExt`）を起こす。テキストストア（`ITextStoreACP2`）へは msctf.dll が `RequestLock`・`OnLockGranted`・`GetText`・`SetText`・`GetTextExt` を呼ぶので、本物の IME が来たときと同じ道を通る | `tests/ime/main.cpp`・`tests/ime/run.ps1`・`CMakeLists.txt` の `nem-ime-harness` | 合成の開始・更新・変換・確定の通知の順と回数、`commitComposition`（マウスで場所が移るとき）の確定、取り消し（確定を出さない）、合成なしの直接の挿入、サロゲートペア・結合文字、候補窓の位置（`GetTextExt` が窓の `caretRect` を返す・`layoutChanged` の後は新しい矩形）、`GetScreenExt` が窓の画面の座標と一致、前後で利用者の入力の状態が変わらない（番人） |
| IME の未確定の見え方 | `NEM_TEST_COMPOSITION`（未確定の文字の代わりに見せる文字。`NEM_TEST_COMPOSITION_TARGET` で変換中の文節）で撮影 | `tests/display-shots/capture.ps1` | 未確定の下線・文節の太い下線・折り返し・端末のセル・ミニバッファ |
| OS のドラッグ＆ドロップ（受ける） | `IDropTarget` の `DragEnter`・`Drop` を、本物の登録と同じ持ち物（`dropCallbacks`）で直接呼ぶ（`DoDragDrop` は使わない）。`NEM_TEST_DROP`（テキスト）・`NEM_TEST_DROP_FILES`（ファイル・フォルダ。CF_HDROP） | `src/shell/Shell.cpp`（`testDrop`）・`tests/display-shots/verify.ps1`（`drop-*`） | ファイルを落とすと `find-file` で開く・フォルダを落とすと Dired になる（明暗）。テキストは落とした所へ `insert` |
| 端末のキー処理 | 偽の PTY（`NEM_TEST_FAKE_PTY`）と、子へ書くバイト列の記録（`NEM_TEST_PTY_LOG`）。変更前の版（0.1.20）を隔離ビルドして撮った絵とバイト列の基線と比べる | `tests/display-shots/term-compare.ps1`・`term-baseline/` | char モード・copy モードの打鍵が子へ行くバイト列と、描画が変更前と同じ |

## 2. IME: 偽の TIP でできること・できないこと

- できる（`nem-ime-harness`。regress に載る）: 上の表のとおり。TSF の合成・確定の経路と、`Ime` 層の通知（`commit`・`composition`）・候補窓の位置の答えまでを、実キーボードも実 IME も無しで通す。
- 実 IME（Microsoft IME）で `nihongo` → 変換 → 確定を通す道（`nem-ime-harness --real`）: このプロセスだけに日本語のプロファイルを有効にする（`ITfInputProcessorProfileMgr::ActivateProfile(... TF_IPPMF_FORPROCESS)`）ところまでは**通る**（`GetActiveProfile` が 0x0411・Microsoft IME を返す。前後で入力の状態が変わらないことは番人が確かめる）。しかし、打鍵を渡しても IME が食べない（`ITfKeystrokeMgr::TestKeyDown` の `eaten` が 0。`GetForeground` が `S_FALSE` = 前面のキーボード TIP が無い）。**原因: TIP は、そのスレッドが OS の前面の入力スレッドでないと前面のキーボード TIP にならず、打鍵を食べない。前面を取ることは、利用者の作業を奪うので許されない。** TSF の側で窓を前面にしない前面化（`SetForeground`）の口は無い（`ITfKeystrokeMgr` に `SetForeground` は無く、`GetForeground` だけ）。実 IME の変換結果の確かめは、変換の列そのものを偽の TIP が起こす（上の表）ことと、過去の実機の記録（`docs/proto-logs/b7-real-ime-*.log`。利用者が実際に打った列の記録）の読み合わせで代える。
- 変換中の文節の属性（`TF_ATTR_TARGET_CONVERTED` の太い下線）: `readTarget` は `ITfDisplayAttributeMgr` が表示属性の GUID を引けることを前提にする。引けるのは、表示属性の提供者として TIP がレジストリに登録されている場合だけで、偽の TIP を HKCR へ登録するのは利用者の環境を書き換えるので行わない。代わりに、`NEM_TEST_COMPOSITION_TARGET` の撮影（`tests/display-shots/capture.ps1`）で文節の描画を確かめる。
- 既知の差（直す計画あり）: `GetTextExt` は引数の範囲を見ず、直前の描画のキャレットの矩形を返す（2 文節目を選んでも位置が動かない）。`docs/design/ime-rebuild-plan.md` の P-3・issue #90 で直す。直したら `nem-ime-harness` に範囲ごとの矩形の確かめを足す。

## 3. OS のドラッグ: できること・できないこと

- できる: 受ける側（上の表）。`IDropTarget` の登録（`RegisterDragDrop`）が窓にあることと、受けた後の `find-file`・`insert` までは通る。
- できない: **OS が窓の座標から受け口を選ぶ段（OLE の当たり判定）と、出す側の `DoDragDrop` の輪**。原因: `DoDragDrop` は左ボタンの実際の押下の状態（`QueryContinueDrag` の `MK_LBUTTON`）で続け・落とすので、実マウスの押下の注入が要る（`SendInput` を使えない）。出す側（`drag-region` → `dragTextOut`）は、ボタンを押していない状態では輪がすぐ落とす扱いになり、確かめにならない。受ける側のコアの経路（`CommandEvent` の `find-file`）と、出す側が呼ぶコマンド（`drag-region`）の入口は、窓なしの打鍵で確かめる（`regress.ps1` の `mouse-*`）。

## 4. 実キーボード: できること・できないこと

- できる: 修飾なしのキー（`PostMessage(WM_KEYDOWN)` がフックを通る）・文字（`WM_CHAR`）・コアの入口の `KeyEvent`（`--drive`）。
- できない: **Ctrl・Alt・Shift の実際の押下の状態**（`routeRawKey` が参照する `GetKeyState`。`PostMessage` では変えられず、`SendInput` は使えない）。原因: OS のキー状態の表は入力のキューが持ち、メッセージを投げても変わらない。修飾つきのキーの振り分けの論理は `routeRawKey`（純関数。`src/boundary/ShellRules.cpp`）の単体の確かめと、`--drive` の `key C-x C-f`（コアの入口）で代える。
