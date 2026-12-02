# 共通仕様（決定）: 操作はすべて名前付きコマンド、キーは割り当てにすぎない（AD-1・AD-2 の適合）

状態: **決定済み。nem.win は未実装（段 0〜= 再発防止の検査だけ入れた。是正は段 1 から）。nem.mac は未反映で、Mac も同じにする**（`external/nem.mac` は書き換えていない。追跡表は S-81〜。課題は #54）。

この文書は、nem.mac の担当が `docs/spec/`（`keys.md`・`commands.md`・`concepts.md`・`features.md`・`conformance.md`・`js-api.md`）へ**そのまま取り込める**ように書いた。規範の語（必須・推奨・固有・現状・未実装・未決）は js-api.md の冒頭と同じ。コードは書いていない（検査の道具 `scripts/ad1-check.ps1` だけ入れた。製品の動作は変えない）。

## 0. 要約

- **決定**: nem の操作は、利用者がどの口から起こしても、**登録簿の名前付きコマンドを呼ぶ**。キーは `keymaps` の割り当て（キー列 → コマンド名）にすぎず、キー名の比較で操作を行うコードを置かない。これは AD-1・AD-2 の再確認で、新しい方針ではない。
- **現状の逸脱（全数は §4）**: nem.win も nem.mac も、**対話の状態（isearch・query-replace・y/n・前置引数・マクロの `e` の繰り返し）がキー名を直接比べて操作を行い、コマンドも keymaps も経ない**。キーが速く動くが、登録簿・MCP・AI のツール・マクロの記録・割り当ての変更に出てこない。マウス・OS のイベント・JS API の一部もコマンドを経ない（nem.mac で確認、nem.win は §4.2）。
- **是正の形（§5）**: 読み取りの状態を「**キーマップを持つ一時の状態**」に統一する（Emacs の `isearch-mode-map`・`query-replace-map`・`universal-argument-map` と `set-transient-map` の作り）。状態のキーマップは登録簿の `keymaps` に載り、各キーはコマンド（Emacs と同名）を呼ぶ。割り当ての無いキーの扱い（検索を終えて普通に処理する・自己挿入）は状態ごとの規則で決める。
- **再発防止（§3・段 0 で入れた）**: `scripts/ad1-check.ps1` が、キー名の直接比較・`onKey` の実装・コマンドからの `handleKey`・窓の層からの直接編集を検出し、**基線 `scripts/ad1-baseline.txt` にない違反があれば失敗**する。`scripts/regress.ps1` の先頭から必ず走る。基線は是正が進むたびに減らし、最後に空にする。
- **段階（§9）**: 段 1 isearch（共通の枠を最初に作る）→ 段 2 query-replace・y-or-n-p・前置引数・`e`・補完 → 段 3 読み取り（C-g・SPC の翻訳）→ 段 4 端末のキーの振り分け → 段 5 マウス・メニュー・窓・OS 連携 → 段 6 JS API。大きさは全体で **大**（段 1 が中、ほかは小〜中）。nem.mac も同じ段で直す。

## 1. 利用者の指示（原文）と動機

2026-12-03、`C-s C-w`（#53・起動版 0.1.10）の報告に「`isearch-yank-word-or-char` と同じです」とあったことについて:

> isearch-yank-word-or-charと同じです、という表現が引っ掛かった。isearch-yank-word-or-charを実装してキーをバインドしたんだよな？操作はすべてツールとして実装されていて、それにキーが割り当てられているだけという基本思想はちゃんと維持されているだよな？

事実: 修正は検索中のキーの処理（`onKey` の `if (k == L"C-w") yankWord(ed)` の連鎖）に足した物で、コマンド `isearch-yank-word-or-char` は登録簿にも keymaps にも無かった。共通仕様 `features.md` §9「検索中のキー（必須）」の表と nem.mac の `ISearch.swift` も同じ作り（表はキーと振る舞いだけでコマンド名が無い）。

続けて利用者の強い指示:

> ストップ。全部の実装を「基本思想（AD-1）」に従ったものに直せ。てっていてきに直せ。またか？また基本ルールを無視して作って丸ごとやり直すのか？

AD-1（`external/nem.mac/docs/architecture.md`）: 「**機能はまずコマンドとして登録する。キー・メニュー・JS・AppleScript・URL・LLM ツールは、登録簿のコマンドを名前で呼ぶだけ。口ごとに別の実装を持たない**」。AD-2: 「ツール ＝ コマンド。…プリミティブも含め、すべてのコマンドをツールとして定義する」「キーボードマクロは…コマンド名＋解決済みの引数の列」。利用者の方針: **操作はすべてコマンド（ツール）で、キーは割り当てにすぎない**。

## 2. 適合の基準（検査できる形）

次を**全部**満たす実装を適合とする。★は `scripts/ad1-check.ps1`（§3）が機械で見る。

| # | 基準 | 検査 |
|---|---|---|
| A1 | 利用者が起こせる操作は、どの口（キー・メニュー・マウス・M-x・JS・MCP・AI のツール・OS のイベント・コマンドライン）からでも、**登録簿の名前付きコマンドを呼ぶ**。口ごとに別の実装を持たない | 手動の監査（§4）。★R5（窓の層の直接編集） |
| A2 | **キーは keymaps の割り当て（キー列 → コマンド名）だけ**。キー名のリテラル比較（`k == L"C-s"`）で操作を行わない。キー名を扱ってよいのはキーの翻訳層（`Keymap.cpp`・`KeyName.cpp`・`ShellKeys.cpp`・`TerminalKeys.cpp`）だけ | ★R1 |
| A3 | **読み取りの状態（isearch・query-replace・y/n・前置引数・マクロの `e` ほか）は、専用のキーマップを持つ**。キーマップは登録簿の `keymaps` に載り、各キーはコマンドへ引く。`KeyReader::onKey` の連鎖を新しく作らない | ★R2 |
| A4 | コマンドがキーを呼ばない（`handleKey(L"C-u")` のような逆向きの呼び出しをしない）。コマンドが本体、キーはそれを呼ぶ側 | ★R3 |
| A5 | コマンドは登録簿に `remote`・`rec`（マクロへの記録）・`int`・引数・戻り値・doc が揃う。keymaps が指すコマンドは全部あり、実装済みか「未実装」と答える物で、doc がある | ★R4（`-Exe`） |
| A6 | マクロに記録できる操作は `rec` で、**記録はコマンド名＋解決済みの引数**（キー列ではない）。状態の中のキーは個別に記録せず、**結果を 1 つの構造化の呼び出し**で記録してよい（isearch の `search-forward {string,count}`・query-replace の `query-replace {from,to,answers}`。AD-2・features §5・§9） | 台本 12・20 |
| A7 | 状態の中のコマンドは、状態が無いときに呼ばれたら**誤り**（`call-command`・MCP・AI のツールから呼べるが、検索中でなければ `isearch is not active`）。状態のあるときだけ効く | 台本（§10） |
| A8 | 割り当ての変更が効く: `global-set-key`・`nem.bindKey`・モードの `keys` で、状態のキーマップのキーも付け替えられる（Emacs で `define-key isearch-mode-map` ができるのと同じ） | 台本 |
| A9 | **例外は理由つきで明示する**（§2.1）。例外以外にキーを直に処理する物を置かない | §4 の「対象外」の列 |

### 2.1 例外（対象外）

| 物 | 理由 |
|---|---|
| 端末の char モードがキーをそのまま端末へ送る動き | 仕様上キーを渡す（terminal.md・AD-4）。ただし **「どのキーをエディタが取り、どのキーを端末へ渡すか」は端末のキーマップ（`terminal-char-mode-map` 相当）の割り当てで書く**（段 4。今は `TerminalSession.cpp` の比較） |
| `read-char`（レジスタ名の 1 打・`C-x r s a` の `a`）・`read-key-sequence`（`<f1> k`）が次の 1 打を読む動き | Emacs でも非コマンドの入力待ちで、キーの意味を決めない（キーそのものが値）。**ただし `C-g` は中断（quit）で、比較は鍵の層の関数 `key::isQuitKey` に 1 か所だけ置く**（段 3） |
| `ESC` を `Meta` の前置きに畳む・`C-g` が前置きの途中を取り消す処理（`Keymap.cpp` の `KeyDispatcher`） | キー列を解決する層で、Emacs の `esc-map`・入力層の quit にあたる。キーの翻訳層に入れる |
| IME の確定文字列・OS のキー事象からキー名への翻訳 | OS の入力をキー名に直す層（`ShellKeys.cpp`・nem.mac の `KeyTranslator.swift`） |
| 描画・再描画・プロセス出力のバッファへの反映・ファイルの変更の取り込み | 利用者の操作ではなく、状態の追従（Emacs の redisplay・process filter） |
| OS のアプリ・窓の標準操作（「nem を隠す」「しまう」など OS が持つ動き） | OS の操作で、nem の操作ではない |
| 宣言系 API（`defineOption`・`defineMajorMode`・`setFace`・`addHook` など）と読み取りだけの API | 登録簿への宣言と読み取りで、操作ではない |

## 3. 再発防止の仕組み（段 0。入れた）

- **`scripts/ad1-check.ps1`**（pwsh・UTF-8 BOM。`-Exe build\nem.exe` で登録簿の検査も走る）。検出する物:
  - **R1 keylit**: キー名のリテラルの直接比較（`L"C-x"`・`RET`・`<f1>` の比較／`k`・`key` などの変数を 1 字のリテラルと比較／`M-`・`C-` の接頭辞の検査）
  - **R2 onkey**: `KeyReader` の `onKey` の実装（読み取りの状態がキーを直接処理している）
  - **R3 handlekey**: `handleKey(L"…")` の呼び出し（コマンドがキーを呼ぶ逆向き）
  - **R5 shelledit**: `src/shell` が `setPoint`・`setMark`・`setContent`・`insertText` を直接呼ぶ（窓・OS の層がコマンドを経ずにバッファを変える）
  - **R4 registry**（`-Exe`）: `registry.json` の `keymaps` が指すコマンドが全部登録簿にあり、doc がある（実装は「未実装」でもよい。未実装の骨格は許す）
- **基線 `scripts/ad1-baseline.txt`**: 行は `ファイル|規則|件数|理由`。**基線を超える違反（基線に無い新しい違反）があれば失敗**。基線は是正が進むたびに `-Update` で減らし、段 5 の後に空にする。減らせるときは「基線を減らせる」と知らせ、`-Strict` なら失敗にする。
  - **R6 eventedit**: 窓・OS の事象を受ける中核の入口（`View.cpp`・`Core.cpp`・`OpenRequest.cpp`・`Startup.cpp`）が `setPoint`・`setMark`・`selectWindow`・`deleteFrame`・`findFile`・`scrollRows` を直接呼ぶ（マウス・窓の閉じる・OS からの open）
- **対象外のファイル**（キーの翻訳層・検査の実行器）: `Keymap.cpp`・`KeyName.cpp`・`ShellKeys.cpp`・`TerminalKeys.cpp`・`Conformance.cpp`・`Drive.cpp`。
- **走る場所**: `scripts/regress.ps1` の先頭（`-Exe` つき）。ほかに、役の報告の必須項目（`docs/build-brief.md`「AD-1 の適合の確認」）。
- 検査は静的で、見落とす物がある（例: マウスの座標から直にバッファを変える物は R5 の語しか見ない）。**手動の監査（§4）を段 5 で全部閉じるまで、基線の「理由」に残す。**

## 4. 現状の全数の洗い出し（2026-12-03）

### 4.1 nem.win の `src/core` と読み取りの状態

| 区分 | 場所 | 何をしているか | 状態 | Emacs の対応する作り | 大きさ | 段 |
|---|---|---|---|---|---|---|
| isearch | `SearchCommands.cpp:84`（`ISearch::onKey`） | `C-s`・`C-r`・`C-M-s/r`（正規表現のときだけ）・`DEL`・`RET`・`C-g`・`C-w`・`SPC`・自己挿入を直接処理。ほかは検索を終えて普通に処理する | ③直接処理（コマンド `isearch-*` は入口の 4 つだけ） | `isearch-mode-map`＋`isearch-*` | 中 | 1 |
| query-replace | `SearchCommands.cpp:480`（`QueryReplaceReader::onKey`） | `SPC/y`・`DEL/n`・`RET/q`・`,`・`!`・`.`・`^`・`C-g`・`?` を直接処理 | ③ | `query-replace-map`（`act`・`skip`・`act-and-show`・`automatic`・`backup`・`exit`・`act-and-exit`・`quit`・`help`） | 中 | 2 |
| y/n | `Run.cpp:719`（`YesNoKey`） | `y`・`SPC`・`n`・`DEL`・`C-g` | ③ | `y-or-n-p-map`（`y-or-n-p-insert-y/n/other`） | 小 | 2 |
| yes/no | ミニバッファの読み取り（`yes-or-no-p`） | ミニバッファの文字入力＋確定の文字列の比較 | ②（ミニバッファ。キーの比較ではない） | `yes-or-no-p`（ミニバッファ） | - | - |
| 前置引数 | `Run.cpp:172-224`（`handleKey` の前半）・`CoreCommands.cpp:273-279`（コマンドが `handleKey` を呼ぶ） | `C-u`・`M-数字`・`M--`・数字・`-` を直接処理。`universal-argument`・`negative-argument`・`digit-argument` は **`handleKey(L"C-u")` を呼ぶ逆向き** | ③＋④逆向き | `universal-argument`・`universal-argument-map`（`universal-argument-more`・`digit-argument`・`negative-argument`） | 小 | 2 |
| マクロの `e` | `Macros.cpp:246`（`AgainReader`） | `C-x e` の直後の `e` | ③ | `kmacro-end-and-call-macro` の `set-transient-map`（`e` → `kmacro-call-macro`） | 小 | 2 |
| 補完の SPC・? | `Run.cpp:327`（`completionKey`） | 補完のあるミニバッファで `SPC`・`?` を条件分岐で補完のコマンドへ | ②に近い（コマンドは経る。キーマップの外の条件分岐） | `minibuffer-local-completion-map`（SPC・? の割り当て） | 小 | 2 |
| 1 打の読み取り | `Run.cpp:699`（`OneChar`）・`Registers.cpp:43` | 次の 1 打を値として読む（レジスタ名）。`C-g` は quit、`SPC` を空白に直す | 対象外（§2.1）。`C-g`・`SPC` の比較は鍵の層へ | `read-char` | 小 | 3 |
| キー列の読み取り | `Help.cpp:11`（`KeySequenceReader`）・`Help.cpp:57` | `<f1> k` の 1 打ずつ読む・`C-x`・`M-x`・`C-c` の判定 | 対象外（`read-key-sequence`）。判定は鍵の層へ | `read-key-sequence` | 小 | 3 |
| 全体のキー | `Keymap.cpp` の `installDefault*`・モードの `keys` | キーマップの割り当て | ②適合（登録簿の `keymaps`: `global`・`minibuffer`・`terminal`） | - | - | - |
| ミニバッファ | `Keymap.cpp:275`（`installDefaultMinibufferKeymap`） | `RET`・`TAB`・`SPC`・履歴・`C-g` をキーマップで | ②適合 | `minibuffer-local-map` | - | - |
| 端末の char モード | `TerminalSession.cpp:403`（`routeTerminalKey`）・`Run.cpp` の `cells->key` | `C-x`・`M-x`・`C-c`・`<f10>` はエディタ、`C-y`・`S-<insert>` は貼り付け、残りは端末へ | 対象外（キーを渡す）。**振り分けの規則はキーマップの割り当てに直す**（§2.1） | `vterm-mode-map`／`term-raw-map` | 小 | 4 |
| 端末の修飾の翻訳 | `Terminal.cpp:130` | キー事象の `M-`・`C-` の接頭辞を端末の送出へ | 翻訳層（鍵の層へ寄せる） | - | 小 | 4 |
| dired・customize・Help・バッファ一覧・compilation・grep・`*Packages*`・`doctor.js`・`tetris.js` ほかのモード | `defineMajorMode` の `keys`（C++ の `Modes.cpp:109`・JS の `keys:`） | モードのキーマップでコマンドへ | ②適合（`list-buffers` の `RET`・`f`、dired の `d`・`x`・`n`、customize の `n`・`r` ほか） | 各モードの map | - | - |

### 4.2 nem.win の窓・OS・機能・JS（役の洗い出しの結果）

**総評**: 打鍵・`M-x`・メニュー・MCP・AI のツール・JS の `nem.call`・D&D のファイルと文字・IME の確定・dired/customize/Help/compile/grep/buffer-menu/markdown/c-mode/`doctor.js`/`packages.js`/`tetris.js` のモードのキーは登録簿を通っている（②適合）。逸脱は次の 4 群に集中する。(a) マウスの全部 (b) 窓のイベントと OS 連携の一部 (c) JS の直接 API (d) シェルが状態でコマンド名を差し替える所。

| 区分 | 場所 | 何をしているか | 状態 | Emacs の対応 | 大きさ | 段 |
|---|---|---|---|---|---|---|
| マウス（クリック・ドラッグ・離す・ダブルクリック） | `Shell.cpp:921-981`・`:523-559`（sendMouse）→ `Core.cpp:76-78` → `View.cpp:337-433`（`Editor::handleMouse`） | 押す・引く・離すをイベントのまま中核へ送り、中核が `setPoint`・`setMark`・`markActive`・`selectWindow` を**直に変える**（`View.cpp:405-407`・`427-430`）。ダブルクリックの語選択は `IsCharAlphaNumericW`・`_` の独自の規則（`forward-word` の定義と別） | ③逸脱 | `mouse-set-point`・`mouse-drag-region`・`mouse-set-region`・`mouse-select-window` | 大 | 5 |
| マウス（ホイール） | `Shell.cpp:982-998` → `View.cpp:358-370` | `scrollRows`・`scrollColumns` を直に呼ぶ（`scroll-up-command`・`scroll-left` を経ない）。横は `e.modifiers.find(L"S-")` の文字列検査 | ③逸脱 | `mwheel-scroll` | 小 | 5 |
| マウス（ミニバッファ・モードライン） | `View.cpp:338-349`・`:401-404` | クリックでミニバッファの `setPoint`・窓の選択を直に | ③逸脱（W-30 固有） | `mouse-set-point`・`mouse-select-window` | 小 | 5 |
| マウス（端末） | `Terminal.cpp:116-190` | `sendMouse`・`sendKey`・`setInputMode(Copy)`・`setMark/setPoint` を直接。登録済みの `terminal-mouse`（`:629-649`）を経ない（符号化だけ共有） | ③逸脱（一部） | `terminal-mouse`＋`terminal-copy-mode` | 中 | 5 |
| メニュー（コマンド項目） | `Shell.cpp:139-145`・`:913-919` → `onMenu` `:576-582` → `Core.cpp:117-125` | `CommandEvent` で名前呼びに集約 | ②適合 | - | - | - |
| メニュー（状態で差し替え） | `Shell.cpp:578` | `yank` で端末の char モードなら `terminal-paste` に差し替える（シェルが状態を見て名前を変える。仕様 terminal.md §6.2 どおりだが場所が窓の層） | ③逸脱 | `yank`（端末バッファ側で解決） | 小 | 5 |
| メニュー（コマンドでない項目） | `Shell.cpp:563-575` | `:minimize`・`:about` は OS の窓操作で**対象外**。`:share` は `OsRequestEvent::ShareRegion` を積むだけ | `:share` は③ | 新設 `share-region` | 小 | 5 |
| OS 連携（共有・ドラッグ出し） | `Core.cpp:101-116`・`Shell.cpp:741-755`（`doShare`・`doDrag`）・発火 `:570-574`・`:966-972` | 領域の取り出しと `platform.shareText`・`dragText` をイベント処理に直書き | ③逸脱（登録簿に無い操作） | 新設 `share-region`・`drag-region` | 小 | 5 |
| 窓イベント（閉じる） | `Shell.cpp:1008-1011` → `Core.cpp:85-94` | `editor.deleteFrame(x.frame)` を直接。最後のフレームだけ `save-buffers-kill-terminal`。`delete-frame`（`Commands.cpp:444`）は引数なしで「現在のフレーム」を消す（現在でないフレームの閉じるを表せない） | ③逸脱（部分） | `delete-frame`（`frame` 引数を足す） | 小 | 5 |
| 窓イベント（コマンド名リテラル） | `Core.cpp:120` | `x.name == L"save-buffers-kill-terminal"` なら `leaveTransientInput()`（ポートがコマンド名を知っている） | ③逸脱（軽） | コマンド側で呼ぶ | 小 | 5 |
| 窓イベント（フォーカス・リサイズ・テーマ・通知・終了/サインアウト・SYSCOMMAND・DPI・TIMER） | `Core.cpp:79-84`・`:95-100`・`Shell.cpp:602-615`・`:825-912`・`:1016-1031` | OS の環境の変化・OS の終了のプロトコルを中核へ伝える | 対象外（状態の通知。保存の確認は `save-buffers-kill-terminal` が担う） | - | - | - |
| OS 連携（OS からの open・nemac:・ジャンプリスト・関連付け） | `OpenRequest.cpp:186-208`（`openRequests`）← `main.cpp:202-207`・`Shell.cpp:618-631`（2 つ目の起動の WM_COPYDATA） | `ed.findFile(path)` ＋ `setPoint`・`recenter` を直接。`find-file`（`Commands.cpp:470`）は `path` しか持たず `line`・`column` を受けない。`parseOpenArgs`（`FileIO.cpp:458`）は**どこからも呼ばれていない** | ③逸脱 | `find-file {path,line,column}` または `find-file`＋`goto-line` | 小 | 5 |
| 起動（コマンドラインのファイル） | `Startup.cpp:215-221` | `findFile(f)` を直接 | ③逸脱（軽） | `find-file` | 小 | 5 |
| D&D（ファイル・文字） | `Shell.cpp:633-645`・`:657-672` | `find-file`・`insert` を `pushCommand`（ポイント移動はマウス経由で上に従属） | ②適合 | - | - | - |
| JS API（直接） | `NemApi.cpp:511-512`（`gotoChar` が `cur.setPoint` を直接）・`:527-528`（`setBufferText`）・`:500-501`（`message`） | 登録簿を経ない（js-api §3.1 の仕様どおりで nem.mac も同じ）。`goto-char`・`insert`・`replace-text` で同じことはできるが、`setBufferText` は等価な単一コマンドが無い（「バッファ作成＋取り消し履歴を保つ全置換」）。`message` コマンドは無い | ③逸脱（軽） | `goto-char`・`message`・`set-buffer-text`（新設） | 小 | 6 |
| JS API（キー・挿入・呼び出し） | `NemApi.cpp:502-508`（`insert`→`handleText`）・`:545-546`（`keys`→`handleKey`）・`:529-544`（`findFile`・`call`・`commands`・`runCommand`・`bindKey`） | 打鍵と同じ経路か `ed_.call`・`runCommand` | ②適合 | - | - | - |
| JS のモード | `doctor.js:49-55`・`packages.js:34-43`・`tetris.js:206-215`・同梱 nem.mac 由来の JS | キーは `keys:` でコマンド名へ。`nem.defineCommand` で登録 | ②適合 | - | - | - |
| 外の口・AI | `RemoteCommands.cpp:41`・`RemoteServer.cpp:353-361`・`AiCommands.cpp:517-560` | `ed_.call(name, args)`（`call-command` の包みも never を検査） | ②適合 | - | - | - |
| 端末の char モードのキー | `Terminal.cpp:91-106`・`TerminalSession.cpp:403-408` | 先頭の `C-x`・`M-x`・`C-c`・`<f10>` はエディタ、`C-y`・`S-<insert>` は貼り付け、残りは `terminal-send-key`・`terminal-send-string`（`ed.call`）。振り分けの表はコード直書き（`Keymap.cpp:284` の端末のキーマップとは別） | 対象外（terminal.md §6.2・§7）。表は端末のキーマップへ（段 4） | - | 小 | 4 |
| プレビュー窓 | `PreviewWindow.cpp:589-596`・`:364-397` | 別窓の WebView2 の閉じる・リンクを押した事象 | 対象外（エディタの操作面の外）。ただしプレビューを閉じるコマンドが無い | `kill-buffer` 系 | 小 | 5 |
| デッドコード | `Modes.cpp:559-593`（`registerBundledModes`）・`FileIO.cpp:458`（`parseOpenArgs`） | どこからも呼ばれていない。前者は言語モードをコアに直書き（AD-5 の逸脱。言語モードは JS） | AD-5 の逸脱（未使用） | - | 小 | 6 |

登録簿に**無い操作**（コマンドにする）: マウス（`mouse-set-point`・`mouse-set-region`・`mouse-select-window`・`mwheel-scroll`）・`share-region`・`drag-region`・`delete-frame {frame}`・`find-file {line,column}`・`message`・`set-buffer-text`・プレビューを閉じる。

確認できなかった所（役の報告）: `Commands.cpp`・`Display.cpp`・`Editor.cpp` の個々のコマンドが非対話でも動くか、`ShellIme.cpp` の再変換の経路、`ShellRender.cpp` の `hitTest` の `lineIndex` の取り決め（-1・-2・-3）、`ai`・`externaltools`・`persist`・`version` の対話外の挙動、`Dired.cpp`・`Compile.cpp`・`Customize.cpp` の各コマンド内部。**これらは段 5 の前に再度監査する**（R6 の検出語はマウスと OS の入口だけ）。

### 4.3 nem.mac（読むだけ。`Sources/` の洗い出し）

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

## 5. 是正の仕様（共通の枠）

### 5.1 決定

**読み取りの状態は「キーマップを持つ一時の状態」（キー状態、key state）に統一する。** Emacs の `overriding-terminal-local-map`（isearch）・`set-transient-map`（`universal-argument-map`・kmacro の `e`）・ミニバッファの `minibuffer-local-map` と同じ作り。

- キー状態は **名前**（例 `isearch`）と**キーマップ**（登録簿の `keymaps.<名前>`）と**未割り当てのキーの規則**と**エコー（prompt）**と**終了の処理**を持つ。状態のスタックはエディタが持つ。
- **キーの引き順（keys.md §4.2 に 0 番を足す）**: ① **有効なキー状態のキーマップ**（あれば。最上位 1 つ）→ ② ミニバッファ → ③ 端末 → ④ マイナーモード → ⑤ メジャーモード → ⑥ 全体。キー状態は、割り当てがあればそのコマンドを呼び、無ければ**未割り当ての規則**に従う。
- **未割り当てのキーの規則**（状態ごとに 1 つ。Emacs の `search-exit-option` などに対応）:
  - `exit-and-process`: 状態を終えて、そのキーを普通に処理する（isearch の既定。`search-exit-option` = t）
  - `self-insert`: 文字キー・IME の確定文字列・`SPC` に、状態の「**文字のコマンド**」（`isearch-printing-char`）を割り当てる。global の暗黙の `self-insert-command` と同じ形で、keymaps には載せない（`describe-key a` は検索中なら `isearch-printing-char`）
  - `ignore-beep`: 鳴らして無視する（y-or-n-p・query-replace で 1 字の無効なキー。Emacs は query-replace で未知のキーを終えて再入力するが、現状の nem の振る舞い〈1 字は鳴らす・複数字は終えて処理〉を保つ）
- **キー状態のコマンド**: 登録簿に載る普通のコマンド。`keys` の欄は `C-s (isearch)` のように状態名を括弧で付ける（ミニバッファの `RET (minibuffer)` と同じ）。`remote: write`・`rec: false`（§5.3）・`int: false`・引数と戻り値と doc を持つ。**状態が無いときに呼ぶと誤り**（`isearch is not active`。§6.3）。
- **`KeyReader::onKey` は新しく作らない**（R2）。既存の `ISearch`・`QueryReplaceReader`・`YesNoKey`・`AgainReader` は、**状態のオブジェクト（キーマップの名前・状態の持ち物・コマンドの本体が使う関数）**に作り替える。
- **キー状態のコマンドの置き場**: 状態の持ち主（例 `SearchCommands.cpp`）が、コマンドを `ed.implement` で登録し、本体は「いまの状態を取り出して操作する」関数。取り出しは `Editor::keyState<ISearchState>()`（スタックの最上位、または検索から外に出た状態を含めた最近の有効な 1 つ）で行い、無ければ誤り。
- **前置引数**: 状態 `universal-argument`（キーマップ: `C-u`→`universal-argument-more`・`0`〜`9`→`digit-argument`・`-`→`negative-argument`）。**`universal-argument`・`negative-argument`・`digit-argument` は `handleKey` を呼ばず、前置引数の状態を直接変える**（R3）。`M-0`〜`M-9`・`M--`・`C-0`〜`C-9`・`C--` は global の割り当てから `digit-argument`・`negative-argument` を呼ぶ（今の `Keymap.cpp:255` の割り当てがそのまま効くようになる。`handleKey` の前半の直接処理を消す）。
- **kmacro の `e`**: `call-last-kbd-macro` を対話で呼んだとき、**1 回限りの状態 `kmacro-repeat`**（キーマップ `e`→`call-last-kbd-macro`。ほかのキーが来たら捨てて普通に処理する）を積む。
- **補完の `SPC`・`?`**: ミニバッファの要求が「空白で補完する」ときは、キーマップ **`minibuffer-completion`**（親は `minibuffer`。`SPC`→`minibuffer-complete-word`・`?`→`minibuffer-completion-help`）を使う（`Run.cpp:327` の条件分岐を消す。Emacs の `minibuffer-local-completion-map`）。

### 5.2 registry.json の形

- `keymaps` に新しいキーマップの名前を足すだけ（`format` は `nem-registry/1` のまま。`spec-diff.py` は名前ごとに比べるので変更不要）。名前: `isearch`・`query-replace`・`y-or-n-p`・`universal-argument`・`kmacro-repeat`・`minibuffer-completion`・`terminal-char`（段 4）。各要素は今と同じ `{key, command}`。暗黙の割り当て（文字キーの自己挿入）は載せない。
- `generated/keys.md` にキーマップごとの節、`generated/commands.md` の `キー` 欄に `C-s (isearch)`。
- `where-is`・`describe-key`・`describe-bindings`・`apropos-command` は、**有効なキー状態のキーマップも引く**（commands.md §11.5 の「いまのバッファで実際に効くキーだけ」の考え方: 検索中は `isearch-repeat-forward` が `C-s`、検索中でなければ `null`）。

### 5.3 マクロ・AI・MCP からの見え方（AD-2）

- キー状態のコマンドは **`rec: false`**（個別には記録しない）。**状態の結果は今までどおり 1 つの構造化の呼び出しで記録する**（isearch は features §9・commands.md §9.3 の `search-forward {string, count}`、query-replace は `query-replace {from, to, answers}`）。理由: 1 打ごとの記録にすると、再生が検索の開始位置・失敗した途中の状態に依存し、`C-s foo DEL` のように結果に効かない打鍵まで残る。AD-2 の「解決済みの値の列」に沿うのは結果の記録。
- **AI・MCP・`call-command` から呼べる**（検索中だけ有効）。AI は構造化の `search-forward` を使えばよく、状態のコマンドは主に割り当ての変更・`where-is`・外の口からの再現（`isearch-forward` → `isearch-printing-char {text}` → `isearch-repeat-forward` → `isearch-exit`）のために公開する。ツールの説明に「検索中だけ」と書く。

### 5.4 Emacs の根拠（一次資料で確かめた）

- GNU Emacs `lisp/isearch.el`（master。`https://raw.githubusercontent.com/emacs-mirror/emacs/master/lisp/isearch.el` の 4780 行を読んだ）。`isearch-mode` は `(setq overriding-terminal-local-map isearch-mode-map)`（行 1337）で状態のキーマップを最優先にし、`(add-hook 'pre-command-hook 'isearch-pre-command-hook)`（行 1350）で、**`isearch-mode-map` にあるキーは検索を続け、ないキーは `(isearch-done)` して通常どおり実行する**（`search-exit-option` が `t`。行 70-77・3195 以降）。
- `replace.el` の `query-replace-map`（行 2788）: 「The "bindings" in this map are not commands; they are answers.」 `subr.el` の `y-or-n-p-map`（行 4042）は答え（`act`・`skip`…）を `y-or-n-p-insert-y` などの**コマンド**へ remap する。`simple.el` の `universal-argument-map`（行 5518）: `C-u`→`universal-argument-more`・数字→`digit-argument`・`-`→`negative-argument`。

## 6. 章 1: isearch（段 1）

### 6.1 Emacs の `isearch-mode-map`（`isearch.el` 行 576-690。キー → コマンド）と nem の現状

| Emacs のキー | Emacs のコマンド | nem.win | nem.mac | 決定（nem） |
|---|---|---|---|---|
| `C-s` | `isearch-repeat-forward` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `C-r` | `isearch-repeat-backward` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `C-M-s`・`C-M-r` | `isearch-repeat-forward`・`isearch-repeat-backward`（**検索の種類によらず**） | **正規表現の検索のときだけ**繰り返し。文字列の検索では検索を終えて `isearch-forward-regexp` を始める | 同じ | **Emacs に合わせ、種類によらず繰り返す**（段 1。見えるが小さな変更。Emacs のコメント「Define M-C-s and M-C-r like C-s and C-r so that the same key combinations can be used to repeat regexp isearches」） |
| `DEL`（`\177`） | `isearch-delete-char` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `RET`・`<return>` | `isearch-exit` | `RET` だけ直接処理 | 同じ | `RET`・`C-m` を割り当て（段 1） |
| `C-g` | `isearch-abort` | 直接処理 | 直接処理 | 割り当て（段 1） |
| `ESC ESC ESC` | `isearch-cancel` | 検索を終えて `keyboard-escape-quit` | 同じ | 段 7（追加） |
| `C-w` | `isearch-yank-word-or-char` | 直接処理（#53） | 無い（保留） | 割り当て（段 1） |
| 文字・`SPC`・`S-SPC` | `isearch-printing-char`（`(char count)`） | 直接処理（`isSelfInsertable`・`SPC`） | 直接処理 | 暗黙の割り当て（§5.1。段 1） |
| `C-j`・`TAB` | `isearch-printing-char`（改行・タブを検索語へ） | 検索を終えて処理 | 同じ | 割り当て（段 1。Emacs と同じ） |
| `C-q` | `isearch-quote-char` | 検索を終えて処理 | 同じ | 段 7 |
| `C-y` | `isearch-yank-kill` | 検索を終えて `yank` | 同じ | 段 7 |
| `M-y` | `isearch-yank-pop-only` | 検索を終えて `yank-pop` | 同じ | 段 7 |
| `M-n`・`M-p` | `isearch-ring-advance`・`isearch-ring-retreat` | 検索を終えて処理 | 同じ（保留） | 段 7 |
| `C-M-w`・`C-M-d`・`C-M-y`・`C-M-z`・`M-s C-e` | `isearch-yank-symbol-or-char`・`isearch-del-char`・`isearch-yank-char`・`isearch-yank-until-char`・`isearch-yank-line` | 無い | 無い | 段 7 |
| `M-c`・`M-s c`／`M-r`・`M-s r`／`M-s w`・`M-s _`・`M-s '`・`M-s SPC`・`M-s i` | `isearch-toggle-case-fold`・`isearch-toggle-regexp`・`isearch-toggle-word`・`-symbol`・`-char-fold`・`-lax-whitespace`・`-invisible` | 無い | 無い | 段 7 |
| `M-e`・`M-s e` | `isearch-edit-string` | 無い（保留） | 無い（保留） | 段 7 |
| `M-%`・`C-M-%` | `isearch-query-replace`・`isearch-query-replace-regexp` | 無い（保留） | 無い（保留） | 段 7 |
| `M-s o`・`M-s h r`・`M-s h l`・`M-s M-<`・`M-s M->` | `isearch-occur`・`isearch-highlight-regexp`・`isearch-highlight-lines-matching-regexp`・`isearch-beginning-of-buffer`・`isearch-end-of-buffer` | 無い | 無い | 段 7 |
| `C-h` ほか（`isearch-help-map`・`<f1>`・`?`） | `isearch-help-for-help` ほか | 無い | 無い | 段 7 |
| `C-\`・`C-^`・`C-x \`・`C-x 8 RET`・`M-TAB`・マウス 2・貼り付け | 入力法・文字名・補完・貼り付け | 無い | 無い | 対象外（入力法・OS の貼り付けは nem の仕様に合わせて別に決める） |

**確認できず**: 本文中の `isearch-other-control-char`・`isearch-other-meta-char`（旧い版にあった「割り当てのない制御文字を扱う」関数）は、**この版（master）に存在しない**。現行の仕組みは `isearch-pre-command-hook` の `search-exit-option`（上記）。Emacs マニュアルの該当節（gnu.org）は、規約により直列の取得が要るため今回は読んでいない（ソースで足りた）。

### 6.2 決定: 検索用のキーマップとコマンド

検索用のキーマップを **`isearch`**（Emacs の `isearch-mode-map` に相当）として登録簿の `keymaps` に置き、段 1 で次を割り当てる。コマンド名は Emacs と同じ。

| キー（`isearch`） | コマンド | 引数 | 振る舞い（今の実装と features §9 の表に同じ） |
|---|---|---|---|
| `C-s`・`C-M-s` | `isearch-repeat-forward` | `count`: integer=1（負は逆向き） | 次の一致へ。向きを替えたときは同じ一致から逆向き。検索語が空なら前回の語。失敗した後にもう一度で先頭から回り込む |
| `C-r`・`C-M-r` | `isearch-repeat-backward` | `count`: integer=1 | 前の一致へ（同上） |
| `DEL` | `isearch-delete-char` | なし | 検索語の最後の 1 文字（`C-w` で足した分は 1 まとまり）を消して始めた位置から探し直す |
| `RET`・`C-m` | `isearch-exit` | なし | 終える（ポイントは動かさない。マークを置く。結果を記録する） |
| `C-g` | `isearch-abort` | なし | 失敗している部分があれば成功するところまで削る。成功していれば始めた位置に戻ってやめる（`Quit`・鳴らす。記録しない） |
| `C-w` | `isearch-yank-word-or-char` | `count`: integer=1 | ポイントの語（語でなければ 1 文字）を検索語へ足す（S-80 の決定） |
| 文字・`SPC`・`S-SPC`・`C-j`・`TAB`・IME の確定列（暗黙） | `isearch-printing-char` | `text`: string, `count`: integer=1 | 検索語の末尾に足し、いまの一致の頭から探し直す。`C-j` は改行・`TAB` はタブ |

- 未割り当てのキーの規則: **`exit-and-process`**（検索を終えて、そのキーを普通に処理する。今の動き）。
- すべて `remote: write`・`rec: false`・`int: false`。戻り値は `null`（Emacs と同じ）。doc の頭に「検索中だけ」と書く。
- **入口の 4 つ**（`isearch-forward` など）は今のまま。検索を始めたとき `isearch` の状態を積む。
- 名前の根拠: `isearch.el` の `isearch-repeat-forward`（行 2035）・`isearch-delete-char`（行 2592）・`isearch-exit`（行 1651）・`isearch-abort`（行 1934）・`isearch-yank-word-or-char`（行 2791）・`isearch-printing-char`（行 3333）。

### 6.3 状態が無いときに呼ばれたら

Emacs の挙動（`isearch.el` を読んだ）: `isearch-yank-kill`（行 2655）と `isearch-toggle-*`（行 2139）は `(unless isearch-mode (isearch-mode t))` で**検索を始めてから**動く。**ほかのコマンド（`isearch-repeat-*`・`isearch-delete-char`・`isearch-exit`・`isearch-abort`・`isearch-printing-char`・`isearch-yank-word-or-char`）には検索中かの確認が無い**（古い変数の値のまま動いて予期しない結果になる。ガードが無いのは意図ではなく未定義）。

**決定（nem）**: 段 1 の 7 コマンドは、検索中でなければ **誤り `isearch is not active`**（`call-command`・MCP・AI のツール・`M-x` のどこから呼んでも。状態は変えない）。段 7 で足す `isearch-yank-kill`・`isearch-toggle-*` は Emacs と同じく**文字列の前向きの検索を始めてから**効く。

### 6.4 キーボードマクロ（AD-2）

- 今の記録: **キー列ではなくコマンド**。`C-s foo RET` は終えたとき `search-forward {string:"foo"}`（正規表現なら `re-search-forward {regexp}`）として **1 つ**記録（`SearchCommands.cpp` の `record`。features §9・commands.md §9.3）。向きを替えた・一周した検索は 2 つの呼び出し。失敗したまま抜けた検索・`C-g` は記録しない。
- **段 1 でもこれを変えない**。新しいコマンドは `rec: false`。検索中の `isearch-printing-char` などは個別に記録されず、`isearch-exit`（または検索を終えるキー）の結果として `record` が 1 回走る。
- 再生は構造化の `search-forward` で、検索の状態を使わない。

### 6.5 共通仕様 `features.md` §9 の変更箇所（nem.mac が取り込む文）

- 「**検索中のキー（必須）**」の表に **コマンド名の列**を足す（上の表。`C-M-s`・`C-M-r` は種類によらず繰り返す。`C-w`・`C-j`・`TAB` を足す）。「そのほかのキー」の行は「検索用のキーマップに無いキーは、検索を終えてから普通に処理する」。
- 「**モードのキー**」: `isearch` のキーマップ（検索の最中だけ）を足す。
- 「既知の保留」から `C-w` を消し（S-80）、残りは段 7 の表（§6.1）へのリンクにする。
- `commands.md`: コマンド 7 つを足す（`generated/commands.md` に載る。`remote: write`・`rec: false`）。§9.2 の「記録しないもの」に `isearch-*` の全部を含める。§11.5（where-is）に「有効なキー状態のキーマップも引く」。
- `keys.md` §4.1 のキーマップの表に **`isearch`** を足し、§4.2 の引き順に「0. 有効なキー状態のキーマップ」。
- `concepts.md`: 「キーの優先順位」にキー状態を足す（キー状態があれば、キー状態のキーマップが先）。
- `generated/registry.json`・`generated/keys.md`・`generated/commands.md`: `nem-spec` で作り直す（手で直さない）。
- `conformance`: 台本の案は §10。

## 7. 章 2: query-replace・y/n・前置引数・マクロの `e`・補完（段 2）

### 7.1 query-replace（Emacs の `query-replace-map`）

Emacs では答えはコマンドではなく「答え」（`act`・`skip` など。`replace.el` 行 2788）だが、**nem は利用者の方針（操作はすべてコマンド）に沿って、答えをコマンドにする**。名前は答えの名前に `query-replace-` を付ける（これは nem の命名で、**利用者に見える動きは Emacs と同じ**）。

| キー（`query-replace`） | コマンド（Emacs の答え） | 備考 |
|---|---|---|
| `SPC`・`y`・`Y` | `query-replace-act`（`act`） | 置換して次へ |
| `DEL`・`n`・`N` | `query-replace-skip`（`skip`） | 置換せず次へ |
| `,` | `query-replace-act-and-show`（`act-and-show`） | 置換して留まる |
| `.` | `query-replace-act-and-exit`（`act-and-exit`） | 置換して終わる |
| `!` | `query-replace-automatic`（`automatic`） | 残りを全部 |
| `^` | `query-replace-backup`（`backup`） | 戻る |
| `RET`・`q` | `query-replace-exit`（`exit`） | 終わる（変更は残す） |
| `C-g`・`C-]` | `query-replace-quit`（`quit`） | `Quit`・終わる |
| `?`・`C-h`・`<f1>` | `query-replace-help`（`help`） | 答えの一覧をエコーへ（今は `?` のみ） |
| `e`・`E`・`C-r`・`C-w`・`C-l`・`u`・`U`・`d`・スクロール | `edit-replacement`・`edit`・`delete-and-edit`・`recenter`・`undo`・`undo-all`・`diff`・`scroll-up` … | 段 7（今は nem に無い）。**割り当てが無い間は未割り当ての規則**（1 字は鳴らす・複数字は終えて処理） |

- 状態の結果の記録は今のまま: `query-replace {from, to, answers}`（answers は答えの文字列）。答えの文字（`y n , . ! ^ q`）は `answers` の語彙として**変えない**（AD-2・features §8）。
- 状態が無いとき: 誤り `query-replace is not active`。

### 7.2 y-or-n-p

Emacs の `y-or-n-p-map`（`subr.el` 行 4042）: 答え `act`系→`y-or-n-p-insert-y`、`skip`→`y-or-n-p-insert-n`、その他→`y-or-n-p-insert-other`（「Please answer y or n.」）、quit→`abort-recursive-edit`。nem のキーマップ **`y-or-n-p`**: `y`・`SPC`→`y-or-n-p-insert-y`、`n`・`DEL`→`y-or-n-p-insert-n`、`C-g`→`keyboard-quit`（`Quit`）、ほか→`y-or-n-p-insert-other`（`Please answer y or n.`）。未割り当ての規則は `ignore-beep` ではなく「割り当ての既定が `y-or-n-p-insert-other`」。

### 7.3 前置引数・`e`・補完（§5.1 のとおり）

- 状態 `universal-argument`、`kmacro-repeat`、キーマップ `minibuffer-completion` を作る。`universal-argument`・`negative-argument`・`digit-argument` は `handleKey` を呼ばない。
- 共通仕様の変更: `keys.md` §6（前置引数）・commands.md §2（`count`）・features §5（`call-last-kbd-macro` の `e`）に、状態のキーマップと名前を書く。

## 8. 章 3: マウス・メニュー・窓・OS・JS（段 3〜6）

### 8.1 決定

- **マウスはキー事象にして keymaps に割り当てる**（Emacs の `<down-mouse-1>`・`<mouse-1>`・`<double-mouse-1>`・`<drag-mouse-1>`・`<wheel-up>`・`<wheel-down>`）。窓の層はマウスのメッセージを**位置つきのキー事象**に翻訳して `handleKey` に流す（翻訳層。R5 の対象外にはしない）。global の割り当て: `<down-mouse-1>`→`mouse-set-point`、`<drag-mouse-1>`→`mouse-set-region`、`<double-mouse-1>`→`mouse-set-point` ＋語の選択（`mouse-drag-region` の double-click 分岐に相当）、`<wheel-up>`・`<wheel-down>`→`mwheel-scroll`。コマンドは**位置（窓・バッファ位置・列と行）を引数**に取る（AI・マクロからも呼べる）。端末のバッファでは端末用の割り当て（`terminal-mouse`・既にコマンド）。
- **メニュー項目は、コマンド名を呼ぶだけ**（nem.mac は適合）。nem.win のメニュー（`WM_COMMAND`）が独自処理を持つ所があれば、同じにする（§4.2）。
- **窓のイベント**（閉じる・フォーカスの変更・D&D・OS 連携・コマンドライン・`nemac:`・ジャンプリスト）は、**対応するコマンドを名前で呼ぶ**: 閉じる→`delete-frame`／最後の 1 つなら `save-buffers-kill-terminal`（W-29 の終了の問いを含む）、ファイルを開く→`find-file`・`dired`・`goto-line`、D&D→`find-file`（ファイル）／`insert`（文字）、共有→対応するコマンド。`open(OpenRequest)` のような直接の関数を呼ばない。
- **JS API**: 操作を行う `nem.*`（`insert`・`gotoChar`・`findFile`・`message`・`setBufferText` など）は、**登録簿のコマンドを呼ぶ**（`nem.call` と同じ道）。裏口の操作（`setBufferText`）は**コマンド `set-buffer-text`**（`remote: write`・`rec: false`）にして、`nem.setBufferText` はそれを呼ぶ。`message` は**コマンド `message`**（引数 `text`）。宣言系・読み取りの API は対象外（§2.1）。

### 8.2 共通仕様の変更箇所

`keys.md`（マウス事象の名前と §4.1 の割り当て）・`commands.md`（`mouse-set-point`・`mouse-set-region`・`mwheel-scroll`・`message`・`set-buffer-text` を足す）・`js-api.md`（`nem.insert` ほかが「コマンドを呼ぶ」こと）・`display.md` §8（マウス）・`platform.md`（メニュー・OS 連携）・`os-integration`。

## 9. 段階（優先順・対象ファイル・試験・大きさ）

| 段 | 内容 | 対象ファイル（nem.win） | 試験 | 大きさ |
|---|---|---|---|---|
| **0（済）** | 再発防止: `ad1-check.ps1`・基線・`regress.ps1` から実行 | `scripts/ad1-check.ps1`・`scripts/ad1-baseline.txt`・`scripts/regress.ps1` | `ad1-check` が通る（基線 50 件）・新しい違反で失敗することを確かめた | 小 |
| **1** | **共通の枠（キー状態・`keymaps.<名前>`・引き順の 0 番・`where-is`・`describe-key`）と isearch 7 コマンド** | `include/nem/core/Editor.h`・`src/core/Run.cpp`（`handleKey`）・`Keymap.cpp`/`.h`（`KeymapService::isearch`・`KeymapStack`）・`SearchCommands.cpp`・`RegistryDump.cpp`・`Help.cpp` | `regress.ps1` の isearch 一式（`isearch-cw` ほか）・`conformance` 台本 07・20＋新しい台本（§10）・`ad1-check`（R1 −13・R2 −1 を基線から減らす）・registry の突き合わせ | **中** |
| **2** | query-replace（コマンド 9 つ）・y-or-n-p・前置引数（`handleKey` の前半を消す）・kmacro の `e`・補完のキーマップ | `SearchCommands.cpp`・`Run.cpp`・`CoreCommands.cpp`・`Macros.cpp`・`Keymap.cpp` | 台本 04（前置引数）・07・12・19 ＋ regress | 中 |
| 3 | 1 打の読み取りの `C-g`・`SPC`・`Help.cpp` の判定を鍵の層の関数へ | `Run.cpp`・`Help.cpp`・`Registers.cpp`・`KeyName.cpp` | regress | 小 |
| 4 | 端末のキーの振り分けを `terminal-char` のキーマップに・修飾の翻訳を鍵の層へ | `TerminalSession.cpp`・`Terminal.cpp`・`Keymap.cpp` | 台本 14・19・端末の試験 | 小〜中 |
| 5 | マウス・メニュー・窓・OS 連携（§8.1） | `src/shell/*`・`src/app/*`・`Keymap.cpp` | 撮影・合成のマウス・台本 22 | 中〜大 |
| 6 | JS API の直接操作をコマンド経由に・`message`・`set-buffer-text` を足す | `NemApi.cpp`・`js/worker.js`・`CoreCommands.cpp` | 台本 18 | 小 |
| 7 | Emacs の isearch・query-replace の残りのキー（§6.1・§7.1 の「段 7」）。**機能の追加で、AD-1 の是正ではない** | 同上 | 台本の追加 | 中 |

各段の完了の条件: `ad1-check` が通り、基線の該当の行が減っている（最後に基線が空）。nem.mac も同じ段で直す（Mac 側の逸脱は §4.3。`ISearch.swift`・`QueryReplace.swift`・`Editor.swift`・`CommandSystem.swift`・`Macros.swift`・`FrameView.swift`・`AppDelegate.swift`・`Scripting.swift`）。

## 10. 確かめ方（台本の案。`conformance/*.json`）

- **26-isearch-commands**（新規）: ① `C-s foo`・`C-s`・`DEL`・`RET` が今と同じ位置に着く（回帰）。② 検索中に `where-is {name:"isearch-repeat-forward"}` が `C-s`、検索外では `null`。③ 検索中に `call-command {name:"isearch-printing-char", args:{text:"x"}}` で語が足され、`isearch-exit` で抜ける。④ 検索外で `call-command {name:"isearch-delete-char"}` が誤り `isearch is not active`。⑤ `global-set-key` ではなく**検索用のキーマップへ割り当てを足す方法**（`nem.bindKey` の第 3 引数 `keymap: "isearch"`。js-api の変更）で `C-n` を `isearch-repeat-forward` にし、検索中の `C-n` が次の一致へ行く。⑥ 文字列の検索で `C-M-s` が次の一致へ行く（Emacs と同じ）。⑦ マクロ: `C-x ( C-s foo RET C-x )` の記録が `search-forward {string:"foo"}` 1 つ（台本 20 と同じ）。
- **27-query-replace-commands**・**28-prefix-argument-commands**: 同じ形。
- **registry の突き合わせ**: `spec-diff.py` が `keymaps.isearch` を比べる（必須の食い違い 0）。
- **`ad1-check`**: 段ごとに基線が減る。最後に基線が空で通る。

## 11. 決定の細部・未決

| 点 | 決定 | 根拠 |
|---|---|---|
| キーマップの名前 | `isearch`（Emacs の `isearch-mode-map`）・`query-replace`・`y-or-n-p`・`universal-argument`・`kmacro-repeat`・`minibuffer-completion` | 既存の `global`・`minibuffer`・`terminal` の命名（`-map` を付けない）に揃える |
| 割り当ての変更の口 | `nem.bindKey(sequence, command, {keymap})` に第 3 引数（`keymap`: 省略で global）を足す。`global-set-key` は変えない（Emacs でも `define-key isearch-mode-map`） | A8 |
| 状態のコマンドの `remote` | `write`（今の `isearch-forward` と同じ） | 既存の登録簿 |
| 文字キーの暗黙の割り当て | keymaps に載せない（global の `self-insert-command` と同じ） | 既存の作り（`Keymap.cpp` のディスパッチャ） |
| `C-M-s`・`C-M-r` | Emacs に合わせ、検索の種類によらず繰り返す | `isearch.el` 行 605-606 |
| 検索外の呼び出し | 誤り `isearch is not active`（Emacs はガード無し＝未定義） | §6.3 |
| query-replace の答えをコマンドにする | する（`query-replace-act` ほか。Emacs では「答え」でコマンドではない） | 利用者の方針（操作はすべてコマンド）。利用者に見える差は無い |
| マウスをキー事象にして keymaps に | する | Emacs の `<down-mouse-1>` の作り・A1・A8 |
| **利用者の判断が要る点** | なし（上は全部、AD-1・AD-2・Emacs・利用者の方針から決まる）。**ただし 2 点は見える変更なので報告する**: ⑴ 文字列の検索で `C-M-s`・`C-M-r` が「検索を終えて正規表現の検索を始める」でなく「繰り返す」になる ⑵ 検索中の `C-j`・`TAB` が検索語に入る（今は検索を終えて改行・字下げ） | Emacs の `isearch-mode-map` |
| 確認できなかった点 | gnu.org のマニュアルは読んでいない。`isearch-other-control-char` は現行にない（§6.1） | — |

## 12. 記録

- 追跡表 `docs/spec-sync.md` の S-81〜（決定。nem.mac は「未反映（決定済み。Mac も同じにする）」）。S-80（`C-w`）の補足にコマンド化は S-81 で行うと書いた。
- 課題 #54（bug・AD-1 の逸脱の全体）と、段ごとの子 issue の案（issue の本文に書いた）。
- `docs/decisions.md` の W-40（仮・利用者の決定 2026-12-03・原文）。
- 根拠にした一次資料: GNU Emacs `lisp/isearch.el`・`replace.el`・`subr.el`・`simple.el`（master・2026-12-03 に取得して読んだ）、`external/nem.mac/docs/architecture.md` AD-1・AD-2・AD-5、`docs/spec/features.md` §9・§5、`keys.md` §4、`commands.md` §9・§11。nem.win の読んだ所: `SearchCommands.cpp`・`Run.cpp`・`CoreCommands.cpp`・`Help.cpp`・`Macros.cpp`・`Keymap.cpp`・`Registers.cpp`・`TerminalSession.cpp`。nem.mac の読んだ所: `ISearch.swift`・`Editor.swift`（役の洗い出しで `Sources/` 全体）。
