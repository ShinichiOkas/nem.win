# 実装メモ（nem.win）: 操作はすべて名前付きコマンド、キーは割り当てにすぎない（AD-1・AD-2 の適合）

状態: 実装メモ。**共通仕様の本文は [spec/ad1-commands.md](spec/ad1-commands.md)（OS ニュートラル。いずれ nem.mac の `docs/spec/` へ入る）**。この文書は、共通仕様に書かない物＝**nem.win の file:line・現状の違反の全数・基線・段ごとの対象ファイル・nem.mac の逸脱の file:line・検査の実装**を置く。移行時にこの文書は nem.win に残る。文中の「§番号」は、断りが無ければ共通仕様のもの。

大原則は `CLAUDE.md`、判定の質問は nem.mac の `docs/design-principles.md`、違いの一覧は [deviations.md](deviations.md)、追跡表は [spec-sync.md](spec-sync.md) の S-81〜S-86・S-92。

## 1. 適合の検査の実装（段 0。入れた）

- **`scripts/ad1-check.ps1`**（pwsh・UTF-8 BOM。`-Exe build\nem.exe` で登録簿の検査も走る。`-Root <木>` で別の木を検査する）。`src`・`include` の**全テキストファイル**（NUL を含まない物。`.inc`・`.def`・`.tbl`・`.rc` ほか新しい種類も。バイナリの拡張子だけ除く）を、コメントを落とし（文字列と桁は保つ）ファイル全体を 1 つの文字列として見る（2 行にまたがる式・行頭の `/* */` のあとの式も数える。`#if 0` の中も数える）。検出する物:
  - **R1 keylit**: キー名・1 字の直接比較／表／定数。
    - キー列（空白を含む `"C-x C-z"`）・キー名（`RET`・`DEL`・`SPC`・`TAB`・`ESC`・`LFD`・`<f1>`・`S-<insert>`）のリテラルを `==`・`!=`（左右どちらも・`L"…"s`・`std::wstring(L"…")` つき・2 行にまたがる式）・`compare`・`find`・`rfind`・`starts_with`・`ends_with`・`contains`・`count`・`wcscmp` 系の引数に置く
    - 接頭辞（`"C-"`・`"M-"`・`"S-"`…）の検査
    - キー名らしい変数（`k`・`ky`・`key`・`keys`・`seq`・`sequence`・`chord`・名前に `key` を含む物。`k[0]`・`.front()` つき）と 1 字のリテラル（`L"q"`・`L'q'`）の比較。**キーを扱うファイル**（`KeyReader`・`onKey`・`onText`・`handleKey`・`handleText`・`rawKey`・`keyName`・`KeyEvent`・`Keymap`・`keymap`・`key::` のどれかを含む）では、変数名によらず 1 字の文字列との比較と `case L'x':` も数える
    - キー名の表（`std::map`・`std::set`・`static const` の初期化子）・キー名の定数（`static const … = L"C-g";`）
  - **R2 onkey**: キーを受ける入口の実装。`KeyReader` の派生クラス（派生関係で数える）・`onKey`・`onText`（`bool`・`auto … -> bool`・`void` のどれでも）・`CellSource` の `key`・`text`・`mouse`（`Editor&` を取る入口）
  - **R3 handlekey**: `handleKey(…)` の呼び出し。**呼び元は `Core.cpp`（窓の事象）・`NemApi.cpp`（JS の `nem.keys`）・`Conformance.cpp`・`Drive.cpp`（検査用の実行器）だけが、リテラルでない引数で**許される。ほかのファイルの呼び出しは全部、許す呼び元でもリテラル（`handleKey(L"C-u")`・`std::wstring(L"…")`）は数える
  - **R5 shelledit**: `src/shell`・`src/app`・`src/jshost`・`src/boundary` が `setPoint`・`setMark`・`clearMark`・`setContent`・`setTextKeepingUndo`・`insertText`・`insertAtPoint`・`deleteRegion`・`killNew`・`killAppend`・`setReadOnly`・`setMajorMode`・`killBuffer` を直接呼ぶ（窓・OS の層がコマンドを経ずにバッファを変える）
  - **R6 eventedit**: 窓・OS の事象を受ける中核の入口（`View.cpp`・`Core.cpp`・`OpenRequest.cpp`・`Startup.cpp`）が `setPoint`・`setMark`・`selectWindow`・`deleteFrame`・`findFile`・`scrollRows`・`scrollColumns`・`setWindowPoint`・`leaveMinibuffer`・`selectMinibuffer` ほかを直接呼ぶ。**接頭辞なしの呼び出し（`Editor::` の内側の `selectWindow(…)`）も数える**。`Startup.cpp` は `*scratch*` の初期化（`setPoint`）を対象にせず、ファイルを開く物（`findFile`）だけ数える。`Core.cpp` の `selectFrame`（フォーカスの通知）は対象外（§4.2）
  - **R7 keytable**: コアのソースに**キー名とコマンド名の組の表**（`{L"C-x C-s", L"save-buffer"}`・1 字のキー `{L"d", L"dired-flag-file-deletion"}`・`bind(L"C-c C-c", L"cmd")`）を置く。AD-5「キーの割り当ては JS の宣言」・保留 D の解除（§5.5・段 8）。JS は走査しない
  - **R4 registry**（`-Exe`）: `registry.json` の**全コマンド**が `remote`（read・write・never）・`rec`・`int`（真偽）・`params`（各引数の name・type・doc）・`returnType`（null 以外は `returns` の説明も）・`doc` を持つ。`keymaps` が指すコマンドが全部あり、doc があり、実装済みか「未実装」と答える物（未実装の骨格は許す）。新しいコマンドも同じ検査を受ける（A5）
- **キーの翻訳層**（`Keymap.cpp`・`KeyName.cpp`・`ShellKeys.cpp`・`TerminalKeys.cpp`）は R1 だけ免除する。検査用の実行器（`Conformance.cpp`・`Drive.cpp`）は R1 と、リテラルでない `handleKey` だけ免除する（`handleKey(L"C-u")` の足し込み・`setPoint` などは数える）。免除は R1 以外に及ばない（R3・R5・R7 は全ファイルに掛かる）。
- **基線 `scripts/ad1-baseline.txt`**（TAB 区切り）: `ファイル` `行（目安）` `規則` `行の内容の要約` `理由`。
  - **照合は「ファイル・規則・行の内容の要約」**（行がずれても追える。同じ内容の行は数で数える）。1 件直して同じファイル・同じ規則に別の違反を足しても、足した行の内容が基線に無いので失敗する
  - 基線に無い違反 → 失敗。**基線にあるのに無くなった行（直した・行が書き換わった）→ 失敗**（基線を `-Update` で減らす。厳格が既定。`-Strict` は互換のため受け付けるだけ）。理由が空・「未記入」→ 失敗
  - `-Update` は今の違反から基線を作り直す。**新しい違反の行には `-Reason "誰がどう直すか・どの段か"` が要る。理由が無ければ拒否して基線を書き換えない**
  - 理由は「誰がどう直すか・どの段か」。基線は是正が進むたびに減らし、最後は §9 の終わりの状態にする
- **検査自体の試験 `tests/ad1-check/run.ps1`**: 一時フォルダの小さな木へ違反を足して `ad1-check.ps1 -Root` が失敗することを確かめる（上の検出の種類ごとに、すり抜けた例〔キー列・接頭辞なしの `selectWindow`・`k.compare`・`starts_with`・`/* */` の行・2 行にまたがる比較・`auto onKey() -> bool`・`CellSource::key`・`handleKey(k)`・`.cxx`・`.inl`・`Drive.cpp` への `handleKey(L"C-u")`〕を含む 100 件超）。良い例（コメント・キー名でない比較・許す呼び元）が通ること、基線の作り（同じ内容の行の追加・直したのに基線に残る・理由なし・`-Update` の拒否）、実際の木の写しに基線済みのファイル・規則へ別の違反を足して失敗すること、偽の登録簿で R4 が各項目を見ること。**`scripts/regress.ps1` の先頭から走る**（約 100 秒）。
- **走る場所**: `scripts/regress.ps1` の先頭（`-Exe` つき。続けて上の変異試験）。ほかに、役の報告の必須項目（`docs/build-brief.md`「AD-1・AD-2 の適合の確認」）。
- 検査は静的で、見落とす物がある（例: キー名を実行時に組み立てて比べる物・キー名を別のファイルの定数から取る物・単一の文字を別の関数の戻り値と比べる物。マウスの座標から直にバッファを変える物は R5・R6 の語しか見ない）。**手動の監査（§4）を段 5 で全部閉じるまで、基線の「理由」に残す。** 見落としが見つかったら、検査と変異試験に規則を足す。

## 2. 現状の全数の洗い出し（2026-12-03）

### 2.1 nem.win の `src/core` と読み取りの状態

| 区分 | 場所 | 何をしているか | 状態 | Emacs の対応する作り | 大きさ | 段 |
|---|---|---|---|---|---|---|
| isearch | `SearchCommands.cpp`（`ISearch`＝`KeyState`。キーを受けない。コマンドが `Editor::keyState<ISearch>()` を操作） | **段 1 で直した（0.1.16）**。キーは `keymaps.isearch`（`bindings.js`）→ コマンド 7 つ。割り当ての無いキーは検索を終えて普通に処理（前置引数だけ状態を保つ） | ②適合 | `isearch-mode-map`＋`isearch-*` | 中 | 1（済） |
| query-replace | `QueryReplace.cpp`（`QueryReplaceState`＝`KeyState`。キーを受けない。コマンド 9 つが `Editor::keyState<QueryReplaceState>()` を操作） | **段 2 で直した（0.1.23）**。キーは `keymaps.query-replace`（`bindings.js`）→ `query-replace-act` ほか 9 コマンド。割り当ての無いキーは質問を終えて普通に処理（1 字も） | ②適合 | `query-replace-map`（`act`・`skip`・`act-and-show`・`automatic`・`backup`・`exit`・`act-and-exit`・`quit`・`help`） | 中 | 2（済） |
| y/n | `KeyStateCommands.cpp`（`YesNoState`＝`KeyState`）。`Editor::yOrN` が積む（いまの呼び手は無い。nem は `y-or-n-p` を使う機能をまだ持たない） | **段 2 で直した（0.1.23）**。キーは `keymaps.y-or-n-p` → `y-or-n-p-insert-y`・`-n`・`keyboard-quit`、割り当ての無いキーは `y-or-n-p-insert-other` | ②適合 | `y-or-n-p-map` | 小 | 2（済） |
| yes/no | ミニバッファの読み取り（`yes-or-no-p`） | ミニバッファの文字入力＋確定の文字列の比較 | ②（ミニバッファ。キーの比較ではない） | `yes-or-no-p`（ミニバッファ） | - | - |
| 前置引数 | `KeyStateCommands.cpp`（`UniversalArgumentState`。`Editor::universalArgument`・`universalArgumentMore`・`digitArgument`・`negativeArgument`）。`handleKey` の前半の直接処理は消した | **段 2 で直した（0.1.23）**。`C-u`・`M-数字`・`M--` は global の割り当て → コマンド（`handleKey` を呼ばず前置引数の状態を直接変える）。入力の途中はキー状態 `universal-argument`（`keymaps.universal-argument`。`-` は `when: prefix-not-integer`）。isearch の下でも積み重なる | ②適合 | `universal-argument`・`universal-argument-map` | 小 | 2（済） |
| マクロの `e` | `Macros.cpp`（`KmacroRepeatState`＝`KeyState`。キー列で対話の `call-last-kbd-macro` が積む） | **段 2 で直した（0.1.23）。繰り返しのキーを呼んだキー列の最後のキーに（0.1.46。#78）**。キーは `keymaps.kmacro-repeat`（仮のキー名 `<repeat-key>` → `call-last-kbd-macro`。状態に入るとき `Editor::pushKeyState` が `<repeat-key>` を入ったキーに解いた写しに、状態の間だけ差し替える）。ほかのキーは状態を終えて普通に処理 | ②適合 | `kmacro-call-macro` の `set-transient-map` | 小 | 2（済） |
| 補完の SPC・? | `Run.cpp`（`minibufferSpaceCompletes`）。空白で補完する問いのとき `ModeRegistry::keymapStack` が `minibuffer-completion` を選ぶ | **段 2 で直した（0.1.23）**。条件分岐（`completionKey`）を消し、キーマップ `minibuffer-completion`（親は `minibuffer`。`SPC`・`?`）へ | ②適合 | `minibuffer-local-completion-map` | 小 | 2（済） |
| 1 打の読み取り | `Run.cpp:699`（`OneChar`）・`Registers.cpp:43` | 次の 1 打を値として読む（レジスタ名）。`C-g` は quit、`SPC` を空白に直す | **段 3 で直した（0.1.20）**。基底は `KeyValueReader`（`KeyReader` とは別の名前・入口は `take`。R2 の対象外）。`C-g` は Editor が `key::isQuitKey` で 1 か所、`SPC` は `key::insertedText` | `read-char` | 小 | 3（済） |
| キー列の読み取り | `Help.cpp:11`（`KeySequenceReader`）・`Help.cpp:57` | `<f1> k` の 1 打ずつ読む・`C-x`・`M-x`・`C-c` の判定 | **段 3 で直した（0.1.20）**。`KeySequenceReader` は `KeyValueReader` の派生。`C-g` は Editor の 1 か所。端末の char モードの `where-is`・`describe-key` の判定（`Editor::effectiveKeys`）は、先頭のキーを `terminal-char` が取るか（割り当て・`null` の印）を引く（段 4 の直し 0.1.29 で `key::isTerminalEditorKey` を消した。コアにエディタキーの表は無い） | `read-key-sequence` | 小 | 3（済） |
| 全体のキー | `Keymap.cpp` の `installDefault*`・モードの `keys` | キーマップの割り当て | ②適合（登録簿の `keymaps`: `global`・`minibuffer`・`terminal`） | - | - | - |
| ミニバッファ | `Keymap.cpp:274`（`installDefaultMinibufferKeymap`） | `RET`・`TAB`・`SPC`・履歴・`C-g` をキーマップで | ②適合 | `minibuffer-local-map` | - | - |
| 端末の char モード | `TerminalSession.cpp:403`（`routeTerminalKey`）・`Run.cpp` の `cells->key` | `C-x`・`M-x`・`C-c`・`<f10>` はエディタ、`C-y`・`S-<insert>` は貼り付け、残りは端末へ | 対象外（キーを渡す）。**振り分けの規則はキーマップの割り当てに直す**（§2.1） | `vterm-mode-map`／`term-raw-map` | 小 | 4 |
| 端末の修飾の翻訳 | `Terminal.cpp:129-131` | キー事象の `M-`・`C-` の接頭辞を端末の送出へ | 翻訳層（鍵の層へ寄せる） | - | 小 | 4 |
| dired・customize・Help・バッファ一覧・compilation・grep・`*Packages*`・`doctor.js`・`tetris.js` ほかのモード | `defineMajorMode` の `keys`（C++ の `Modes.cpp:83`〔`ModeRegistry::defineMajorMode`。keys の割り当ては 109 行〕・`Modes.cpp:506`〔`registerBundledModes` の中の呼び出し。デッドコード〕・JS の `keys:`） | モードのキーマップでコマンドへ | ②適合（`list-buffers` の `RET`・`f`、dired の `d`・`x`・`n`、customize の `n`・`r` ほか） | 各モードの map | - | - |

### 2.2 nem.win の窓・OS・機能・JS（役の洗い出しの結果）

**総評**: 打鍵・`M-x`・メニュー・MCP・AI のツール・JS の `nem.call`・D&D のファイルと文字・IME の確定・dired/customize/Help/compile/grep/buffer-menu/markdown/c-mode/`doctor.js`/`packages.js`/`tetris.js` のモードのキーは登録簿を通っている（②適合）。逸脱は次の 4 群に集中する。(a) マウスの全部 (b) 窓のイベントと OS 連携の一部 (c) JS の直接 API (d) シェルが状態でコマンド名を差し替える所。

| 区分 | 場所 | 何をしているか | 状態 | Emacs の対応 | 大きさ | 段 |
|---|---|---|---|---|---|---|
| マウス（クリック・ドラッグ・離す・ダブルクリック） | `Shell.cpp:921-981`・`:523-559`（sendMouse）→ `Core.cpp:76-78` → `View.cpp:337-433`（`Editor::handleMouse`） | 押す・引く・離すをイベントのまま中核へ送り、中核が `setPoint`・`setMark`・`markActive`・`selectWindow` を**直に変える**（`View.cpp:405-407`・`427-430`）。ダブルクリックの語選択は `IsCharAlphaNumericW`・`_` の独自の規則（`forward-word` の定義と別） | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | `mouse-set-point`・`mouse-drag-region`・`mouse-set-region`・`mouse-select-window` | 大 | 5 |
| マウス（ホイール） | `Shell.cpp:982-998` → `View.cpp:358-370` | `scrollRows`・`scrollColumns` を直に呼ぶ（`scroll-up-command`・`scroll-left` を経ない）。横は `e.modifiers.find(L"S-")` の文字列検査 | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | `mwheel-scroll` | 小 | 5 |
| マウス（ミニバッファ・モードライン） | `View.cpp:338-349`・`:401-404` | クリックでミニバッファの `setPoint`・窓の選択を直に | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | `mouse-set-point`・`mouse-select-window` | 小 | 5 |
| マウス（端末） | `Terminal.cpp:116-190` | `sendMouse`・`sendKey`・`setInputMode(Copy)`・`setMark/setPoint` を直接。登録済みの `terminal-mouse`（`Terminal.cpp:627-649`）を経ない（符号化だけ共有） | ②適合（段 5 で直した。0.1.28。char モードの端末の窓の事象は、terminal-char に割り当ての無いものが terminal-mouse を呼ぶ。表示側の振る舞いは terminal-mouse の本体が他のコマンドを名前で呼んで行う） | `terminal-mouse`＋`terminal-copy-mode` | 中 | 5 |
| メニュー（コマンド項目） | `Shell.cpp:139-145`・`:913-919` → `onMenu` `:576-582` → `Core.cpp:117-125` | `CommandEvent` で名前呼びに集約 | ②適合 | - | - | - |
| メニュー（状態で差し替え） | `Shell.cpp:578` | `yank` で端末の char モードなら `terminal-paste` に差し替える（シェルが状態を見て名前を変える。仕様 terminal.md §6.2 どおりだが場所が窓の層） | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | `yank`（端末バッファ側で解決） | 小 | 5 |
| メニュー（コマンドでない項目） | `Shell.cpp:563-575` | `:minimize`・`:about` は OS の窓操作で**対象外**。`:share` は `OsRequestEvent::ShareRegion` を積むだけ | `:share` は③ | 新設 `share-region` | 小 | 5 |
| OS 連携（共有・ドラッグ出し） | `Core.cpp:101-116`・`Shell.cpp:741-755`（`doShare`・`doDrag`）・発火 `:570-574`・`:966-972` | 領域の取り出しと `platform.shareText`・`dragText` をイベント処理に直書き | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | 新設 `share-region`・`drag-region` | 小 | 5 |
| 窓イベント（閉じる） | `Shell.cpp:1008-1010` → `Core.cpp:85-94` | `editor.deleteFrame(x.frame)` を直接。最後のフレームだけ `save-buffers-kill-terminal`。`delete-frame`（`Commands.cpp:444`）は引数なしで「現在のフレーム」を消す（現在でないフレームの閉じるを表せない） | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | `delete-frame`（`frame` 引数を足す） | 小 | 5 |
| 窓イベント（コマンド名リテラル） | `Core.cpp:120` | `x.name == L"save-buffers-kill-terminal"` なら `leaveTransientInput()`（ポートがコマンド名を知っている） | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | コマンド側で呼ぶ | 小 | 5 |
| 窓イベント（フォーカス・リサイズ・テーマ・通知・終了/サインアウト・SYSCOMMAND・DPI・TIMER） | `Core.cpp:79-84`・`:95-100`・`Shell.cpp:602-615`・`:825-912`・`:1016-1031` | OS の環境の変化・OS の終了のプロトコルを中核へ伝える | 対象外（状態の通知。保存の確認は `save-buffers-kill-terminal` が担う） | - | - | - |
| OS 連携（OS からの open・nemac:・ジャンプリスト・関連付け） | `OpenRequest.cpp:186-208`（`openRequests`）← `main.cpp:202-207`・`Shell.cpp:618-631`（2 つ目の起動の WM_COPYDATA） | `ed.findFile(path)` ＋ `setPoint`・`recenter` を直接。`find-file`（`Commands.cpp:470`）は `path` しか持たず `line`・`column` を受けない。`parseOpenArgs`（`FileIO.cpp:458`）は**どこからも呼ばれていない** | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | `find-file {path,line,column}` または `find-file`＋`goto-line` | 小 | 5 |
| 起動（コマンドラインのファイル） | `Startup.cpp:215-221` | `findFile(f)` を直接 | ②適合（段 5 で直した。0.1.19。マウスは事象名→コマンド（bindings.js）、窓・OS はコマンドを名前で呼ぶ） | `find-file` | 小 | 5 |
| D&D（ファイル・文字） | `Shell.cpp:633-645`・`:657-672` | `find-file`・`insert` を `pushCommand`（ポイント移動はマウス経由で上に従属） | ②適合 | - | - | - |
| JS API（直接） | `NemApi.cpp` の `dispatch`（`gotoChar`・`setBufferText`・`message`・`insert`） | **段 6 で直した（0.1.19）**。`gotoChar`→`goto-char {position}`（`withBuffer(いまのバッファ)` の中。範囲外は丸める）・`message`→`message {text}`・`setBufferText`→`set-buffer-text {name,text}`（`message`・`set-buffer-text` は新設。いずれも `quiet`＝last-command・取り消しの区切りに触れない）・`insert`→`Editor::insertFromScript`（待機中は `self-insert-command {text}` を対話の経路で。前置き・前置引数・キー状態・読み取り・ミニバッファ・端末 char モードの途中は `handleText` で状態の処理へ）・`findFile`→`find-file`（元から） | ②適合 | `goto-char`・`message`・`set-buffer-text`・`self-insert-command` | 小 | 6（済） |
| JS API（キー・挿入・呼び出し） | `NemApi.cpp:512`（`insert`→`handleText`）・`:555`（`keys`→`handleKey`）・`:539-557`（`findFile`・`call`・`commands`・`runCommand`・`bindKey`） | 打鍵と同じ経路か `ed_.call`・`runCommand` | ②適合 | - | - | - |
| JS のモード | `doctor.js:49-55`・`packages.js:34-43`・`tetris.js:206-215`・同梱 nem.mac 由来の JS | キーは `keys:` でコマンド名へ。`nem.defineCommand` で登録 | ②適合 | - | - | - |
| 外の口・AI | `RemoteCommands.cpp:41`・`RemoteServer.cpp:353-361`・`AiCommands.cpp:517-560` | `ed_.call(name, args)`（`call-command` の包みも never を検査） | ②適合 | - | - | - |
| 端末の char モードのキー | `Terminal.cpp:91-106`・`TerminalSession.cpp:403-408` | 先頭の `C-x`・`M-x`・`C-c`・`<f10>` はエディタ、`C-y`・`S-<insert>` は貼り付け、残りは `terminal-send-key`・`terminal-send-string`（`ed.call`）。**段 4 で直した（0.1.21）**: 振り分けは `bindings.js` の `terminal-char`（割り当て・`null` の印）。`where-is` 系の「効くキー」も同じ `terminal-char` の引きから導く（0.1.29。直書きの表 `isTerminalEditorKey` を消した） | 対象外（terminal.md §6.2・§7）。表は端末のキーマップ（`terminal-char`）| - | 小 | 4（済） | - | 小 | 4 |
| プレビュー窓 | `src/features/preview/window/PreviewWindow.cpp:589-596`・`:364-397` | 別窓の WebView2 の閉じる・リンクを押した事象 | 対象外（エディタの操作面の外）。ただしプレビューを閉じるコマンドが無い | `kill-buffer` 系 | 小 | 5 |
| デッドコード | `Modes.cpp:560-593`（`registerBundledModes`）・`FileIO.cpp:458`（`parseOpenArgs`） | `registerBundledModes` は 8a で削除済み。`parseOpenArgs` はどこからも呼ばれていない（段 5 の OS 連携で `find-file {path,line,column}` に置き換えるとき消す） | AD-5 の逸脱（未使用） | - | 小 | 6（前者済）・5（後者） |

登録簿に**無い操作**（コマンドにする）: マウス（`mouse-set-point`・`mouse-set-region`・`mouse-select-window`・`mwheel-scroll`）・`share-region`・`drag-region`・`delete-frame {frame}`・`find-file {line,column}`・`message`・`set-buffer-text`・プレビューを閉じる。

確認できなかった所（役の報告）: `Commands.cpp`・`Display.cpp`・`Editor.cpp` の個々のコマンドが非対話でも動くか、`ShellIme.cpp` の再変換の経路、`ShellRender.cpp` の `hitTest` の `lineIndex` の取り決め（-1・-2・-3）、`ai`・`externaltools`・`persist`・`version` の対話外の挙動、`Dired.cpp`・`Compile.cpp`・`Customize.cpp` の各コマンド内部。**これらは段 5 の前に再度監査する**（R6 の検出語はマウスと OS の入口だけ）。

### 2.3 nem.mac（読むだけ。`Sources/` の洗い出し）

**対話の状態機械 5 つが `handleKey`（`Editor.swift:366`）でキーマップを引く前にキー名を直接処理している**（nem.win と同じ作り）。マウスとウィンドウの OS イベントは AppKit 側がバッファを直接操作し、コマンドを経ない。メニュー・MCP・AI のツール・JS の `nem.call`・`nem.runCommand`・IME の文字・マクロは登録簿を通っている（適合）。

| 区分 | 場所 | 何をしているか | 状態 | Emacs の対応 | 大きさ |
|---|---|---|---|---|---|
| 状態機械 | `Editor.swift:378`・`QueryReplace.swift:114-178` | `queryReplaceHandle` の `switch key`（SPC・y・,・DEL・n・!・.・^・RET・q・C-g・?） | 逸脱 | `query-replace-map` | 中 |
| 状態機械 | `Editor.swift:379-381`・`ISearch.swift:156-208` | `isearchHandle` の `switch key`（C-s・C-r・C-M-s・C-M-r・DEL・C-g・RET・1 文字追記。ほかは検索を終えて `false`） | 逸脱 | `isearch-mode-map` | 中 |
| 状態機械 | `Editor.swift:382`・`CommandSystem.swift:224-236` | `prefixHandleDigit`（C-u の後の数字・`-`）。`digit-argument`・`negative-argument` のコマンドはあるが数字がそこを通らない | 逸脱 | `universal-argument-map` | 小 |
| 状態機械 | `Editor.swift:372-375`・`:475-478`・`Macros.swift:70-72` | `macroRepeatArmed`（`C-x e` の後の `e`）。`insertText` 側にも同じ処理 | 逸脱 | `set-transient-map`（`e` → `kmacro-call-macro`） | 小 |
| 状態機械 | `Editor.swift:392-398` | 前置きの途中の `C-g` を直接処理（`message`・`beep` を自前で出す） | 逸脱（軽い）。鍵の層へ | `keyboard-quit` | 小 |
| 補完 | `Editor.swift:482-487` | ミニバッファで `s == " " \|\| s == "?"` のとき補完のコマンドを直接呼ぶ（`?` はキーマップに割り当てが無い） | 逸脱（軽い） | `minibuffer-local-completion-map` | 小 |
| 1 打の読み取り | `Editor.swift:376`・`EditingExtras.swift:21-30`（`charReader`）・`Help.swift:13-38`（`keyDescriber`） | `C-g` の比較・SPC の直し | 対象外（§2.1）。`C-g` は鍵の層へ | `read-char`・`read-key-sequence` | - |
| 端末 | `Editor.swift:384-389`・`:492-495` | char モードで `["C-x","M-x","C-c"]` 以外を `terminal-send-key` へ | 対象外。振り分けをキーマップへ（段 4） | - | 中 |
| マウス | `FrameView.swift:678`・`688-689`・`690-696`・`714-720` | クリック・ダブルクリック・ドラッグで `selectWindow`・`editor.point`・`b.mark` を**直接代入** | 逸脱 | `mouse-select-window`・`mouse-set-point`・`mouse-drag-region` | 小 |
| マウス | `FrameView.swift:737-771` | ホイールで `scrollWindow(w, byRows:)` を直接呼ぶ | 逸脱 | `mwheel-scroll` | 小〜中 |
| 窓イベント | `AppDelegate.swift:250-254`・`:256-266` | フォーカス変更で `selectFrame(f)`・閉じるで `deleteFrame(f)` を直接呼ぶ | 逸脱（軽い） | `handle-switch-frame`・`delete-frame` | 小 |
| OS 連携 | `AppDelegate.swift:160-170`・`ExternalOpen.swift:68` | Finder・URL スキーム・コマンドライン引数が `editor.open(OpenRequest)` を直接呼ぶ（`find-file`・`dired` を名前で呼ばない） | 逸脱 | `find-file`・`dired`・`goto-line` | 小 |
| JS API | `Scripting.swift:193`・`:224-227`・`:190`・`:264-272`・`:191` | `nem.gotoChar` が `e.point = n`・`nem.findFile` が `e.findFile`・`nem.message` が `e.message`（`message` コマンドが無い）・`nem.setBufferText` が読み取り専用を外して直接書く（コマンドが無い）・`nem.insert` が `e.insertText`（状態に触れうる） | 逸脱（軽い） | `goto-char`・`find-file`・`message`・`insert` | 小 |
| 適合 | キー・メニュー（`runCommand` → `editor.run(name)`）・MCP（`RemoteServer`・`nem-mcp`）・`nem.call`・`nem.runCommand`・`defineCommand`・AI のツール（`Agent.swift:218`）・IME・撮影用の `ui-key-event` | 登録簿のコマンドを名前で呼ぶ | ②適合 | - | - |

nem.mac には AppleScript・サービス・Dock メニュー・ドラッグ＆ドロップが**実装そのものが無い**（`docs/os-integration.md` で未着手）。AD-1 の図にある AppleScript は `Sources/` に無い。


## 3. isearch の現状の動き（共通仕様 §6.1 の表の「今の動き」の列。Emacs の `isearch-mode-map`（`isearch.el` 行 576-690。キー → コマンド）と 2 実装の現状）

| Emacs のキー | Emacs のコマンド | nem.win | nem.mac | 決定（nem） |
|---|---|---|---|---|
| `C-s` | `isearch-repeat-forward` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `C-r` | `isearch-repeat-backward` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `C-M-s`・`C-M-r` | `isearch-repeat-forward`・`isearch-repeat-backward`（**検索の種類によらず**） | **正規表現の検索のときだけ**繰り返し。文字列の検索では検索を終えて `isearch-forward-regexp` を始める | 同じ | **Emacs に合わせ、種類によらず繰り返す**（段 1。見えるが小さな変更。Emacs のコメント「Define M-C-s and M-C-r like C-s and C-r so that the same key combinations can be used to repeat regexp isearches」） |
| `DEL`（`\177`） | `isearch-delete-char` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `RET`・`<return>` | `isearch-exit` | `RET` だけ直接処理 | 同じ | `RET`・`C-m` を割り当て（段 1） |
| `C-g` | `isearch-abort` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `C-u`・`M-0`〜`M-9`・`M--`（`isearch-allow-prefix`。`isearch.el:3119`・`3195-3270`） | `universal-argument`・`digit-argument`・`negative-argument`（`isearch-mode-map` には無く、`isearch-pre-command-hook` が前置引数のコマンドなら検索を終えない） | 検索を終えて処理 | 同じ | **検索を終えず、前置引数だけ積む**（段 1。§5.1 の規則。続く `C-s` が `count` を使う。見える変更） |
| `ESC ESC ESC` | `isearch-cancel` | 検索を終えて `keyboard-escape-quit` | 同じ | **実装済（段 7・0.1.35〜0.1.36）** |
| `C-w` | `isearch-yank-word-or-char` | 直接処理（#53） | 無い（保留） | 割り当て（段 1） |
| 文字・`SPC`・`S-SPC` | `isearch-printing-char`（`(char count)`） | 直接処理（`isSelfInsertable`・`SPC`） | 直接処理 | 暗黙の割り当て（§5.1。段 1） |
| `C-j`・`TAB` | `isearch-printing-char`（改行・タブを検索語へ） | 検索を終えて処理 | 同じ | 割り当て（段 1。Emacs と同じ） |
| `C-q` | `isearch-quote-char` | 検索を終えて処理 | 同じ | **実装済（段 7・0.1.35〜0.1.36）** |
| `C-y` | `isearch-yank-kill` | 検索を終えて `yank` | 同じ | **実装済（段 7・0.1.35〜0.1.36）** |
| `M-y` | `isearch-yank-pop-only` | 検索を終えて `yank-pop` | 同じ | **実装済（段 7・0.1.35〜0.1.36）** |
| `M-n`・`M-p` | `isearch-ring-advance`・`isearch-ring-retreat` | 検索を終えて処理 | 同じ（保留） | **実装済（段 7・0.1.35〜0.1.36）** |
| `C-M-w`・`C-M-d`・`C-M-y`・`C-M-z`・`M-s C-e` | `isearch-yank-symbol-or-char`・`isearch-del-char`・`isearch-yank-char`・`isearch-yank-until-char`・`isearch-yank-line` | 無い | 無い | **実装済（段 7・0.1.35〜0.1.36）** |
| `M-c`・`M-s c`／`M-r`・`M-s r`／`M-s w`・`M-s _`・`M-s '`・`M-s SPC`・`M-s i` | `isearch-toggle-case-fold`・`isearch-toggle-regexp`・`isearch-toggle-word`・`-symbol`・`-char-fold`・`-lax-whitespace`・`-invisible` | 無い | 無い | **実装済（段 7・0.1.35〜0.1.36）** |
| `M-e`・`M-s e` | `isearch-edit-string` | 無い（保留） | 無い（保留） | **実装済（段 7・0.1.35〜0.1.36）** |
| `M-%`・`C-M-%` | `isearch-query-replace`・`isearch-query-replace-regexp` | 無い（保留） | 無い（保留） | **実装済（段 7・0.1.35〜0.1.36）** |
| `M-s o`・`M-s h r`・`M-s h l`・`M-s M-<`・`M-s M->` | `isearch-occur`・`isearch-highlight-regexp`・`isearch-highlight-lines-matching-regexp`・`isearch-beginning-of-buffer`・`isearch-end-of-buffer` | 無い | 無い | **実装済（段 7・0.1.35〜0.1.36）** |
| `C-h` ほか（`isearch-help-map`・`<f1>`・`?`） | `isearch-help-for-help` ほか | 無い | 無い | **実装済（段 7・0.1.35〜0.1.36）** |
| `C-\`・`C-^`・`C-x \`・`C-x 8 RET`・`M-TAB`・マウス 2・貼り付け | 入力法・文字名・補完・貼り付け | 無い | 無い | 対象外（入力法・OS の貼り付けは nem の仕様に合わせて別に決める） |

**確認できず**: 本文中の `isearch-other-control-char`・`isearch-other-meta-char`（旧い版にあった「割り当てのない制御文字を扱う」関数）は、**この版（master）に存在しない**。現行の仕組みは `isearch-pre-command-hook` の `search-exit-option`（上記）。Emacs マニュアルの該当節（gnu.org）は、規約により直列の取得が要るため今回は読んでいない（ソースで足りた）。


## 4. 段ごとの対象ファイルと試験（共通仕様 §9 の段）

| 段 | 対象ファイル（nem.win） | 試験 | 基線の行の動き |
|---|---|---|---|
| **0（済）** | `scripts/ad1-check.ps1`・`scripts/ad1-baseline.txt`・`tests/ad1-check/run.ps1`・`scripts/regress.ps1` | `tests/ad1-check/run.ps1`（変異試験 161 件） | 基線 149 件（R1 〜 R7。理由つき・場所で照合） |
| **8a（済 0.1.12・2026-12-03）** | `src/core/Keymap.cpp`（`installDefault*` の表を消し、登録簿・引きの仕組みだけ）・`resources/scripts/bindings.js`（新規。nem.mac の同じファイルを使う）・`src/core/NemApi.cpp`・`include/nem/JsPort.h`・`js/worker.js`（`nem.defineKeymap`・`nem.bindKey` の第 3 引数。0.1.12）・`src/core/Startup.cpp`（読み込みの順序・**宣言を読み終えた記録で起動の誤りを判定**・割り当てに宣言した所を付ける。0.1.17）・`src/core/Run.cpp`（`when` の判定。**起動前の打鍵の待ち行列は新しく作らず、既存の `Inbox`〔`takeJs` は JS の答えだけを取り打鍵は列に残す〕で満たす**）・`src/core/RegistryDump.cpp`（`when`・`keymaps` の新しい名前）・`src/core/Help.cpp`・`src/features/help/HelpCommands.cpp`（`describe-key` の「定義した場所」。0.1.17）・`tests/builtin-bytes` | `scripts/bindings-test.ps1`（regress 組み込み。そのまま起動・起動前の打鍵・bindings.js を抜いた／壊した資源の起動の誤り・`describe-key` の定義した場所・init.js の割り当て。0.1.17）・起動の測定（今のコアの表との差。W-40 は仮のまま実測で確定）・`tests/builtin-bytes`（共通仕様の台本 30 は doctor で、8a の台本ではない） | R7（`Keymap.cpp`）の行を全部消す |
| **1（済 0.1.16・2026-12-03。commit c0a4570・88d0601・6e99f74。88d0601 のメッセージの「version 0.1.14」は誤記で、版は 0.1.15 → 0.1.16。履歴は書き換えない。独立レビューの直しは 0.1.24）** | `include/nem/core/Editor.h`・`src/core/Run.cpp`（`handleKey`）・`Keymap.cpp`/`.h`（`KeymapStack`）・`SearchCommands.cpp`・`RegistryDump.cpp`・`Help.cpp`・`resources/scripts/bindings.js`（割り当て） | `regress.ps1` の isearch 一式（`isearch-cw` ほか）・台本 07・20＋26・`ad1-check`・registry の突き合わせ | R1（`SearchCommands.cpp` の isearch の行）・R2（`ISearch`）を消す |
| **2（済 0.1.23・2026-12-03）** | `QueryReplace.cpp`（新規。置換の進行と `QueryReplaceState`）・`KeyStateCommands.cpp`（新規。前置引数の状態・コマンドと `YesNoState`）・`SearchCommon.h`（新規）・`SearchCommands.cpp`・`Run.cpp`（`handleKey`・補完のキーマップの選択）・`CoreCommands.cpp`・`Macros.cpp`・`KeyName.cpp`（`eventDigit`・`prefixArgumentEcho`）・`Command.cpp`（`isPrefixCommand`）・`resources`＝nem.mac の `bindings.js`（5 つのキーマップ） | 台本 04・07・12・19・27（新規 `27-query-replace-commands`）＋ regress・`ad1-check` | R1（`Run.cpp` の前置引数・`YesNoKey`・補完・`SearchCommands.cpp` の query-replace・`Macros.cpp`）・R2（`QueryReplaceReader`・`YesNoKey`・`AgainReader`）・R3（`CoreCommands.cpp`）を消す。基線 88 → 51 |
| **3（済 0.1.20・2026-12-03）** | `include/nem/core/Editor.h`（`KeyValueReader`・`pushKeyValueReader`・`popKeyValueReader`・`dispatchKey`）・`src/core/Run.cpp`・`Help.cpp`・`HelpCommands.cpp`・`View.cpp`・`EditorImpl.h`・`src/features/edit/Registers.cpp`・`KeyName.cpp`/`.h`（`key::isQuitKey`・`fromText`・`isTerminalEditorKey`）・`scripts/ad1-check.ps1`（`KeyValueReader` をキーを扱うファイルの語に）・`tests/ad1-check/run.ps1` | `regress.ps1` の `read-key-value`（describe-key・レジスタ名の 1 打・C-g の中断）・`ad1-check` の変異試験（基底が `KeyValueReader` の派生は R2 でない・その中のキー名の比較は R1）・registry の突き合わせ | R1（`Help.cpp` の `C-g`・`C-x/M-x/C-c`・`Registers.cpp` の `SPC`・`Run.cpp` の `OneChar` の `C-g`・`handleText` の `SPC`）・R2（`OneChar`・`KeySequenceReader`）・R3（`handleText` の `handleKey`）を消した（10 行。基線 88 → 78） |
| **4（済 0.1.21・2026-12-03）** | `include/nem/core/Editor.h`（`CellSource::charInput`。`key`・`text` を消す）・`src/core/Run.cpp`（`handleCharModeKey`・`handleText`）・`Keymap.cpp`/`.h`（`Kind::Pass`・`bindPass`・`KeymapStack::terminalChar`）・`Command.cpp`（`eventKey`）・`Modes.cpp`・`Registry.cpp`・`RegistryDump.cpp`（`command: null`）・`NemApi.cpp`（`defineKeymap` の `null`）・`KeyName.cpp`（`modifiersOf`）・`TerminalSession.cpp`/`.h`（`routeTerminalKey` を消す）・`Terminal.cpp`・`bindings.js`（`terminal-char` 6 件）・`scripts/ad1-check.ps1`（R4 が `null` を許す）・`Help.cpp`（`effectiveKeys` が `terminal-char` から導く。0.1.29 の直し。`KeyName.cpp` の `isTerminalEditorKey` を消す） | `iface-diff -Family terminal`（偽の端末の `--drive`）・台本 14・19・`regress.ps1` | R1（`Terminal.cpp` の修飾 3 行・`TerminalSession.cpp` の 2 行）・R2（`Terminal.cpp` の `key`・`text`）を消す（`mouse` は段 5） |
| **5（0.1.18 窓・OS の open・メニュー・共有、0.1.25 マウス、0.1.28 端末のマウス）** | `src/shell/*`・`src/app/*`・`src/core/View.cpp`（`mouseEvent`＝翻訳・`handleEvent`）・`Core.cpp`・`src/features/event/EventCommands.cpp`（`share-region`・`drag-region`・`mouse-*`・`mwheel-scroll`）・`src/features/os/OpenRequest.cpp`・`Startup.cpp`・`bindings.js` | 台本 29（`event` 段）・22・撮影・合成のマウス（`--drive` の `mouse`）・ad1-check R3 に handleEvent | R6（`View.cpp` 13 行・`Core.cpp`・`OpenRequest.cpp`・`Startup.cpp`）・R1（`View.cpp`）を消した（基線 92 → 75）。R2（`Terminal.cpp` の `mouse`・`Editor.h` の `CellSource::mouse`）も消した（基線 92 → 13） |
| **6（済 0.1.19・2026-12-03）** | `src/core/NemApi.cpp`（`dispatch`）・`src/core/Commands.cpp`（`message`・`set-buffer-text`）・`src/core/Run.cpp`/`include/nem/core/Editor.h`（`insertFromScript`）・`src/app/Conformance.cpp`（始まりの状態をコマンドで作る）。`js/worker.js`（JS→ホストの op の名前はそのまま）・`CoreCommands.cpp`・`Modes.cpp` は変更なし（`registerBundledModes` は 8a で削除済み・`Modes.cpp` の R7 の 11 行は 8c〔0.1.46〕で消した） | 台本 18＋新しい台本 31（`31-js-api-commands`） | R5（`Conformance.cpp` の 4 行）を消す。`NemApi.cpp` に基線の行は元から無い（`handleKey(k)` は許す呼び元の `nem.keys` だけ） |
| 7 | 同上 | 台本の追加 | （基線に影響しない） |
| **8b（済 0.1.33・2026-12-03）** | `faces.js`（nem.mac の `Resources/modes/faces.js`。nem.mac の同じファイルを使う）・`src/core/Registry.cpp`（顔の既定を登録簿から入れる経路〔§5〕と、登録簿の majorModes のキーをもう 1 度入れる経路〔§4〕を消した）・`src/core/Startup.cpp`（`bindings.js`・`faces.js` の順に最初に読み、`faces.js` の直後に `onFaceDefaultsDeclared` を走らせる。読めなければ起動の誤り）・`src/features/customize/Customize.cpp`（既定の顔を `faces.js` の後に控え、`custom.json` の `@faces` を保留して後に当てる）・`src/core/Packages.cpp`（機能 `face` 1.1）・`include/nem/core/Editor.h` | `scripts/bindings-test.ps1`（faces.js を抜いた・壊した資源）・`state-test`（`@faces`・customize の `[既定]`）・`iface-diff -Static`・明暗の撮影（前と同じ）・`ad1-check` | R7 の 11 行（機能のモードのキー表）は 8b では残した（理由は「恒久: AD-5 …」）。**8c で撤回して消した**（根拠が過去の整理だけで AD-1 に無い） |
| **8c（済 0.1.46・2026-12-03）** | `src/core/Modes.cpp`（`registerCoreModes` はモードの定義だけ。キー表 37 件を消す。`ModeRegistry` が `KeymapService::modeKeymap` を入れる）・`src/core/Keymap.cpp`・`include/nem/core/Keymap.h`（キーマップの名前がメジャーモードの名前のとき、そのモードのキーマップを指す。`parent` は付けられない）・nem.mac の `bindings.js`（5 つの宣言）・`scripts/ad1-check.ps1`（理由が「恒久」で始まる基線の行を失敗にする）・`tests/ad1-check/run.ps1` | `iface-diff -Family keymaps,modes,commands,js-api`・`bindings-test`・`conformance`・`spec-test`・`state-test`・`builtin-bytes`・`audit-features`・`regress`・移行前後の `--dump-registry` の突き合わせ（majorModes・keymaps ほか全部同一）・`--drive` で dired・customize・buffer-menu・help・compilation のキーが移行前と同じ | R7 の 11 行を消した（基線 11 → **0**）。恒久の例外という種類は廃止 |

各段の完了の条件: `ad1-check` が通り、基線の該当の行が減っている。nem.mac も同じ段で直す（nem.mac の逸脱は §2.3。`ISearch.swift`・`QueryReplace.swift`・`Editor.swift`・`CommandSystem.swift`・`Macros.swift`・`FrameView.swift`・`AppDelegate.swift`・`Scripting.swift`・キー割り当ての Swift の表）。

## 5. 記録

- 追跡表 `docs/spec-sync.md` の S-81〜S-86・S-92（決定。nem.mac は「未反映（決定済み。Mac も同じにする）」。nem.mac の同様の表・直接処理は逸脱で「nem.mac を直す項目」）。S-80（`C-w`）の補足にコマンド化は S-81 で行うと書いた。S-92 がキー割り当て・顔の既定の宣言を JS へ（段 8）。
- 課題 #54（bug・AD-1 の逸脱の全体）と、段ごとの子 issue の案（issue の本文に書いた）。#57（検査の抜け）・#58（文書の壊れ）・#59（仕様の矛盾）・#60（Emacs と違える決定の根拠）。
- `docs/decisions.md` の W-40（仮）。**根拠欄は 2 つに分ける**: 利用者の指示（原文・2026-12-03: 「全部の実装を『基本思想（AD-1）』に従ったものに直せ」・大原則・キー割り当ての宣言を JS へ）と、設計の決定（キー状態の統一・`when`・`digit` 引数・マウスのキー事象化・query-replace の答えのコマンド化・`nem.bindKey` の第 3 引数ほか。根拠は大原則・AD-1・AD-2・AD-5・Emacs の一次資料）。
- 根拠にした一次資料: GNU Emacs `lisp/isearch.el`・`replace.el`・`subr.el`・`simple.el`・`kmacro.el`（master・2026-12-03 に取得して読んだ）、`external/nem.mac/docs/architecture.md` AD-1・AD-2・AD-5、`docs/spec/features.md` §9・§5、`keys.md` §4、`commands.md` §9・§11、`display.md` §8、`js-api.md` §3。nem.win の読んだ所: `SearchCommands.cpp`・`Run.cpp`・`CoreCommands.cpp`・`Help.cpp`・`Macros.cpp`・`Keymap.cpp`・`Registers.cpp`・`TerminalSession.cpp`。nem.mac の読んだ所: `ISearch.swift`・`Editor.swift`（役の洗い出しで `Sources/` 全体）。
- 基線の場所と理由は `scripts/ad1-baseline.txt`（場所で照合。理由は誰がどう直すか・どの段か）。

### 5.1 共通仕様から移した実装の進み・決定の出どころ（2026-12-03・OS ニュートラルの検査 `spec-neutral-check` の違反 35 件の是正）

共通仕様（docs/spec）の本文に書かれていた nem.win の進み・Windows の決定番号・追跡表の番号を、本文から外してここに残す。仕様の意味は変えていない。

- 実装の進み（ad1-commands §6.1・§6.7・§7.4・§9 の表の「段」）: 段 2 は nem.win 0.1.23 で実装・段 7（isearch の残り 30 コマンド・query-replace の残り 12）は 0.1.29 で実装（その後 0.1.35〜0.1.36 で §6.7 を直した）・段 8b（`faces.js`・機能のモードのキーの監査）と 8c（機能のモードのキーも `bindings.js` の宣言へ・基線を空に。0.1.46）も実装済み。Mac は未追従（nem.mac の issue）。
- 決定の出どころ（W-16・S-90）: concepts の「変更の印が下りる」（S-90 の 1）・concepts のレジスタはバッファの同一性（S-90 の 2）・concepts の連続入力の結合（S-90 の 4）・commands のマクロの誤りで記録を捨てる（S-90 の 5）・commands の再生で last-command（S-90 の 6）。台本は `35-decided-c`（S-33・S-39・S-48・S-88・S-90）。
- 決定の出どころ（W-20・S-88）: `*Messages*`（concepts §10）と mark ring（concepts §4.2）は、W-20 の「作らない」を取り下げ、Emacs と同じに作ると 2026-12-03 に決めた。
- 決定の出どころ（W-32 ①・S-63 の 3）: display §1 の、桁より広い字形は桁の頭から描き右へはみ出してよい。
- 決定の出どころ（W-12・S-11）: features §2・§3 の場所の行の正規表現（ボリューム名 `C:`・MSVC の `a.c(12,5):`）。README の変更履歴の同じ項。
- 決定の出どころ（S-60）: terminal §7.5 の貼り付けの終わりの制御列 `ESC [ 201 ~` の除去。
- find-file の行つきの口（commands §11・registry.json の `find-file` の doc）の Windows の具体（ジャンプリストなど）は `docs/osdepend/ad1-commands.md`。

## 6. 例外・免除の再判定（2026-12-03・0.1.46。利用者の指示: 「過去がそうだったからそうする、は、理由にしない。AD-1 に照らして判断しなおし」）

判定の基準は AD-1（操作は名前付きコマンド・キーは割り当て）・大原則 1〜5・共通仕様だけ。「過去にそう整理された」「Mac がそうだから」「従来どおり」は根拠にしない。**恒久の例外という種類は廃止**（`ad1-check` は理由が「恒久」で始まる基線の行を失敗にする）。

| 項目 | 場所 | 旧い理由 | AD-1 に照らした判定 | 扱い |
|---|---|---|---|---|
| 機能のモードのキー表（37 件・R7 の 11 行） | `src/core/Modes.cpp` | 「恒久: AD-5 のコアのままでよいと判断（処理の本体と一体）」 | **根拠なし**。「処理の本体と一体」はコマンドの本体がコアという意味で、キーの表がコアに要る理由ではない。キーは割り当て（AD-1）・割り当ては宣言＝JS（AD-5 の決定・大原則 2・3） | **是正した（0.1.46）**: `bindings.js` の宣言へ。基線 0 |
| R1 免除: キーの翻訳層 | `Keymap.cpp`・`Keymap.h`・`KeyName.cpp`・`KeyName.h` | 「キー名の比較が仕事」 | 根拠あり: キー名の列を解決してコマンド名を返す層で、操作を実装しない。`C-g`・文字の自己挿入は割り当ての表でなく規則（§5.5 の 1）。共通仕様 §2.1「ESC を Meta に畳む・C-g が前置きの途中を取り消す」 | 残す（R1 だけ免除。R3・R5・R7 は掛かる） |
| R1 免除: OS の事象 → キー名 | `ShellKeys.cpp`・`Shell.cpp` の `onKeyDown`（R2 の名前つき免除） | 「OS のキー事象の翻訳層」 | 根拠あり: OS の入力をキー名に直して中核へ渡すだけで、操作を実装しない（共通仕様 §2.1「OS のキー事象からキー名への翻訳」） | 残す |
| R1 免除: キー → 端末へ渡す符号 | `TerminalKeys.cpp` | 「キー名を扱うのが仕事」 | 根拠あり: `terminal-send-key` の本体の端末の入力の符号化（端末の仕様・AD-4）。エディタの操作を決める割り当てではない（どのキーを端末へ渡すかは `terminal-char` の宣言） | 残す |
| R1・非リテラル `handleKey` の免除: 検査用の打鍵の実行器 | `Conformance.cpp`・`Drive.cpp` | 「台本の語を比べる」 | 根拠あり: 台本の動詞（`key`・`type`）を読み、窓の層と同じ入口へ打鍵を渡すだけ。操作を実装しない。リテラルの `handleKey`・R5 は数える | 残す |
| `handleKey`・`handleEvent` の許す呼び元 | `Core.cpp`・`NemApi.cpp`・`Conformance.cpp`・`Drive.cpp` | 「窓の事象の入口」 | 根拠あり: 窓・JS の `nem.keys`・検査が、事象を中核の唯一の入口へ渡す。入口の先は登録簿（AD-1） | 残す |
| R2 対象外: `KeyValueReader` | `Editor.h`・`Run.cpp`・`Help.cpp`・`Registers.cpp` | 「read-char は非コマンドの入力待ち」 | 根拠あり: キーそのものが値で、キーの意味（操作）を決めない（共通仕様 §2.1）。`C-g` の判定は 1 か所 | 残す |
| R6 対象外: `*scratch*` の初期化 | `Startup.cpp` の `setContent`・`setPoint`（`$words6Open` の外） | 「起動の初期化は対象外」 | **根拠が弱い**。残す根拠: AD-1 が対象にするのは発起人（利用者・外の口・OS の事象）がいる操作で、起動時の初期状態の構築は含まない。コマンド（`set-buffer-text`）経由にすると取り消しの記録が付き、「変更の印なし・取り消しの記録なし」の初期状態が変わる | 残す（根拠を上に書いた）。取り消しに載らない初期化のコマンド（`quiet` の初期化口）が要るなら別の issue で決める |
| R6 対象外: `selectFrame`（フォーカスの通知） | `Core.cpp` | 「§4.2 の対象外」 | 根拠あり: OS の環境の変化の通知（共通仕様 §2.1）。操作でなく状態の通知 | 残す |
| 検査の見落とし（静的に見えない物） | `ad1-check.ps1` の「検出の限界」 | 「静的な検査の限界」 | 免除でなく**未達**。実行時に組み立てる名前・別のファイルの定数経由などは見えない | 追跡（#69。期限 2026-12-10） |
| D-01〜D-10（OS 固有の違い） | `docs/deviations.md` | OS の API・規約 | 根拠あり: 大原則 1（OS の性能の活用・OS が提供する物を使う） | 残す |
| D-11〜D-18・D-20・D-21（利用者の決定） | 同上 | 利用者の決定（日付つき） | 根拠あり: 大原則 4「利用者が決めた違い」 | 残す |
| D-22・D-23・T-1〜T-6 | 同上 | 大原則・共通仕様・AD-1・AD-2 | 根拠あり（大原則 1・2／共通仕様 concepts §3.4／AD-1・AD-2） | 残す |
| G-07（nem.win にも同じ型の逸脱） | 同上 | 基線が残る | 基線 0 になり、`ad1-check` の見える範囲では解消 | **解消と記した**（検査の限界は #69） |
| W-3（`llm.json`） | `docs/decisions.md` | 「nem.mac が UserDefaults のままでも」 | 根拠あり: 共通仕様 files-state.md の「状態の置き場」の表（LLM の選択の行）の推奨（両実装とも `<状態の置き場>/llm.json`）。理由を Mac の現状にしない | 根拠を共通仕様に書き直した |
| W-6（`nemac:` を残す） | 同上 | 「改名の益が無ければそのまま」 | 根拠は大原則 4（両版同じ・OS の性能と対立しない）。「そのまま」は理由にならない | 根拠を書き直した |
| W-5（`git grep --untracked` を nem.mac の `grep -r` に合わせる） | 同上 | 「Mac に合わせる」 | 根拠あり: 大原則 4（見える動き＝探す範囲を同じにする）。OS の道具の選び方は D-09。理由は「Mac がそうだから」でなく、利用者に見える結果を同じにするため | 残す |
| W-22（Ctrl+Shift+文字は `C-a` として扱う〔mac と同じ〕） | 同上 | 「mac と同じ」 | 根拠あり: 共通仕様 keys.md §2 と大原則 4 | 残す |
| W-32（画面: 桁より広い字形は縮めず桁の頭から描く） | 同上 | 「nem.mac の `FrameView.swift` と同じ」 | 根拠あり: 共通仕様 display.md §1（決定。S-63 の 3）。実装の写しを理由にしていない | 残す |
| W-33（暗い表示のメニュー） | 同上 | 「nem.mac のメニューは OS の明暗に従うので同じにする」 | 根拠あり: 大原則 4（見た目を同じにする）と 1（OS の明暗に従う） | 残す |
| W-16 の osdepend の行（「直すまでは nem.mac の現状が仕様で、nem.win もそれに合わせる」） | `docs/osdepend/platform.md`・nem.mac の `docs/osdepend/platform.md` | 「Mac の現状が仕様・基準」 | **根拠なし**（上の W-16 と同じ） | **撤回して書き直した**（両方） |
| W-16（「直すまでは nem.mac の現状が仕様」） | 同上 | 「Mac の現状が仕様」 | **根拠なし**。仕様は共通仕様（docs/spec）で、Mac の現状は仕様でない（大原則 5・決め方） | **撤回して書き直した**（共通仕様と Emacs が正） |
| W-30（マウス「nem.mac の `FrameView.swift` に合わせる」） | 同上 | 「Mac の実装に合わせる」 | **根拠なし**。正は共通仕様 display.md §8・ad1-commands §8.1。違い①②③（ミニバッファのクリック・端末のホイール・押下で状態を終える）は OS の性能と対立しない物で、共通仕様か Emacs の慣習に照らして決め直す。④（ホイールの 1 目盛りの行数は OS の設定）は大原則 1 で残す | **issue #83 と追跡表（S-95）**（期限 2026-12-10） |

検索の範囲: `ad1-check.ps1`・`ad1-baseline.txt`・`deviations.md`・`decisions.md`・`spec-sync.md`・`docs/osdepend/`・`docs/spec-audit/`・`src`・`include`・`tests` を「恒久」「従来どおり」「今までどおり」「Mac がそう」「Mac に合わせ」「過去の整理」「免除」「例外」「現状が仕様」で検索した（上の表が、当たった物の全部）。未確認: `docs/spec-audit/options-js-files.md` の「利用者の内容に関わる振る舞いの変化（どれも nem.mac に合わせた）」は、過去の記録（変更の経緯）で例外の宣言ではないので再判定していない。`docs/spec-audit/iface-diff-baseline.txt` の負債は issue と期限つきで別に管理されている（過去を理由にした例外ではない）。W-20 の「細かいもの」（CRLF・BOM・AltGr など）は項目ごとに根拠が違い（D-04・D-14・Windows のキーボード配列など）、今回の検索の語には当たらなかったので再判定していない。
