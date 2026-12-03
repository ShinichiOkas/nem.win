# 違いと逸脱

2026-12-03。nem.win と nem.mac・Emacs の違いを、大原則（`CLAUDE.md`。判定の質問は nem.mac の `docs/design-principles.md`）で分けた。表は 2 つと、足しただけの物の一覧（追加）。

- **許された違い**（表 1）: **Win と Mac の違いは、OS の性能の活用（大原則 1）との対立が書けるもの、または利用者が決めたもの**だけ。Emacs との違いは、仕様が沈黙のときの慣習の参照なので、**違えたことだけ**を書く（大原則 1・2 の帰結か、利用者の決定）。Win と Mac の違いは追跡表の「Windows 固有（nem.mac は対象外）」の表に載せ、対立の説明を `docs/decisions.md` の該当の W-* の行に書く
- **逸脱**（表 2）: 大原則に反する実装・仕様の文。nem.mac の物も逸脱で、直すのは nem.mac 側。nem.win は追従しない。追跡表の行（nem.mac を直す項目）と issue を載せる

大原則で決まる物は表に載せない。Emacs の慣習に合わせる決定（S-37 外で書き換わったファイルの確認・S-39 改行の判定・S-88 `*Messages*` と mark ring など）は、違いではなく追跡表の決定の行にある。

## 表 1 許された違い

| 番号 | 内容 | 相手（Mac・Emacs）の動き | nem.win の動き | 理由（OS の性能の活用との対立／利用者の決定） | 関連 |
|---|---|---|---|---|---|
| D-01 | CP932 の変換表 | nem.mac は macOS の文字コード変換（Foundation）を使う。仕様は [platform §4 W-14](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/platform.md) | Windows の変換 API `MultiByteToWideChar`（コードページ 932）を使う | 使う OS の機能: Windows 自身の CP932 変換。CP932 は Microsoft のコードページなので、Windows の表が元の定義であり、別の表（Apple の変換）に合わせると OS の API を使わず自前の変換に落ちる。波ダッシュ（U+301C／U+FF5E）や NEC・IBM 拡張の字で、結果が nem.mac と食い違いうる。Emacs の `cp932` との一致は一次資料で未確認 | W-14・S-12 |
| D-02 | Dired の自然順（名前順） | nem.mac は Finder と同じ自然順（`localizedStandardCompare`。features.md:49）。Emacs の Dired は `ls` の並び（自然順ではない） | `StrCmpLogicalW`（OS のエクスプローラーと同じ自然順） | 使う OS の機能: エクスプローラーと同じ並べ方を OS が提供している。Foundation の比較は Windows に無く、自前で作ると OS の並びと食い違う。記号・大文字小文字の端で nem.mac と違う名前の並びが出うる（台本には入れない） | W-19・S-10 |
| D-03 | Dired の権限の欄 | nem.mac は POSIX の 9 字（`rwxr-xr-x` など） | 読み取り専用なら `r-xr-xr-x`、ほかは `rwxrwxrwx`（属性は出さない） | 使う OS の機能: Windows のファイルは POSIX の権限を持たず、`FILE_ATTRIBUTE_READONLY` などの属性だけがある。OS が持たない値は出せないので、属性から作る 9 字になる。「41 桁目から名前」は守る | W-19 |
| D-04 | クリップボードの改行 | nem.mac は LF のまま渡す（[concepts §5.3](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/concepts.md)） | `CF_UNICODETEXT` に CRLF で書き、読むときは LF に直す。履歴に載せたくない内容（API キー）は履歴から除く（`ExcludeClipboardContentFromMonitorProcessing`。未実施の物は os-integration.md） | 使う OS の機能: Windows のクリップボードの規約（`CF_UNICODETEXT` は CRLF）。LF のまま書くと、メモ帳などの Windows のアプリで改行が崩れる | W-20・S-10 |
| D-05 | パスの表記と `~` | nem.mac は `/` 区切りの POSIX のパス（[platform §2](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/platform.md)） | 中も外も OS の表記（`\`・ドライブ文字は大文字・UNC）。`~` は `%USERPROFILE%`。システムの場所・ドライブのルートで起動したときの `*scratch*` のディレクトリはホーム | 使う OS の機能: Win32 のパス（`\`・ドライブ・UNC・`MAX_PATH` を超える長いパス）をそのまま使う。`/` に直して持つと OS の API に渡すたびに変換が要り、UNC・ドライブ相対と食い違う | W-10・S-07 |
| D-06 | シェル・引用・出力の文字コード | nem.mac は `$SHELL -l -c`（引用は `'…'`） | 端末は `pwsh.exe`→`powershell.exe`→`%ComSpec%`。M-!・M-\|・compile・grep・`&` は `cmd.exe /d /s /c "…"`（引用は `"…"`・`%`→`%%`）。出力は UTF-8→CP932 の判定、子には `chcp 65001` | 使う OS の機能: Windows の標準のシェル（`cmd.exe`・PowerShell）と `CreateProcessW`。POSIX のシェルは OS に無く、同梱もしない（外部依存ゼロ） | W-11・S-06 |
| D-07 | OS に残すキー | nem.mac の全体のキーに Alt+F4・Alt+Space・F10 は無い（macOS は ⌘ が別の層） | Alt+F4・Alt+Space は OS に残し（`M-<f4>`・`M-SPC` はキー名にしない）、F10 はメニューに使う | 使う OS の機能: Windows の窓の操作（閉じる・システムメニュー・メニューバーへ入る F10）は OS が提供し、全アプリで同じ。Meta を Alt に割り当てる以上、この 3 つだけは OS の標準を保つ。Emacs の `C-x C-c` などは変えない | W-15・S-05 |
| D-08 | 端末の子の終わりの表示 | nem.mac は「`killed by signal`」を出す（[terminal.md](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/terminal.md) の終了の表示の項） | 終了コードをそのまま出し、`killed by signal` の行は出ない（`TerminateProcess` の終了コード） | 使う OS の機能: ConPTY（`CreatePseudoConsole`）と `GetExitCodeProcess`。Windows にはシグナルが無い | terminal.md の固有の記述 |
| D-09 | `grep` の既定の道具 | nem.mac は `grep -rnHI --exclude-dir=.git -e`。仕様が `grep-command` の既定を固有（allow）と定める | git の管理下は `git grep --untracked -n`、管理外は `git grep --no-index -n`、git が無ければ `findstr /s /n`。出力の書式 `file:line:text` は同じ | 使う OS の機能: Windows 標準の `findstr`（OS 同梱）。標準の `grep` は OS に無く、外部の grep は同梱しない（外部依存ゼロ）。`findstr` は日本語（UTF-8）で取りこぼすので git があれば git を使う | W-5・S-03・#16 |
| D-10 | 既定のフォントと `named` の色 | nem.mac は SF Mono・システムの色 | `font-family` が空なら `Cascadia Mono`、日本語の代わりは `BIZ UDGothic`。`named` 色は Windows の明暗テーマと UISettings のアクセント色 | 使う OS の機能: DirectWrite と OS のフォント・テーマ・アクセント色。SF Mono は Windows に無い。字形の幅の差は桁の格子（全角は 2 桁）で吸収する | 決定の表「固有の部品」・S-09 |
| D-11 | `C-h` は DEL。ヘルプの前置きは `<f1>`（`C-h P` は nem.win では `<f1> P`） | `C-h` がヘルプの前置き | `C-h` は `delete-backward-char` | 2026-11-29 利用者「1.そのまま」（`external/nem.mac/docs/survival.md`・keys §8.2） | S-74・#51 |
| D-12 | Mail（rmail）を基本から外す | Survival Card に Mail がある | 作らない | 2026-11-29 利用者「2.基本からはずす」 | survival.md |
| D-13 | 正規表現は ICU・PCRE 系の書き方。Emacs 流（`\( \)`・`\|`・`\<`）は保留 | Emacs の正規表現 | `( )`・`\|`→`|`・`\b` など | 2026-11-29 利用者「3. OK」→「問い 1 に推奨案に同意」 | features.md の正規表現の項 |
| D-14 | 文字コードは UTF-8 と CP932、改行は LF と CRLF だけ。ほかの文字コード・language-environment は保留 | 多くの coding system | 2 つだけ | 2026-11-29 利用者「5, UTF-8とCP932は対応しておく,同様に改行コードもLFとCRLFに対応しておく。そのほかは推奨案に同意」 | survival.md |
| D-15 | 古い流儀の保留: Tags の中身（キーは残す）・Rectangles・入力方式（`C-\`）・Info（`C-h i`）・`C-z`・query-replace の `C-r`／`E`・Dired の `~`・ispell（`M-$`） | あり | 作らない（`M-.`・`M-,` のキーだけ残る） | 2026-11-29 利用者「Emacsの流儀で古すぎて今の流儀に合わないことは無理せず保留する。ispellなども今の流儀に合わないでしょう」「そのほかは推奨案に同意」 | survival.md・features の「既知の保留」 |
| D-16 | `M-x shell` は `M-x terminal` と同じ（行単位の shell-mode は保留） | `shell-mode` | 端末と同じ | 2026-11-29 利用者「そのほかは推奨案に同意」 | survival.md |
| D-17 | `compile` の既定のコマンドはプロジェクトの種類から決める（`make -k` ではない） | `make -k` | 種類から | 2026-11-29 利用者（features.md の compile の項・`project-types.js`） | features.md の compile の項 |
| D-18 | `<f1> t` は簡易な操作の一覧（Emacs の `TUTORIAL` は後） | チュートリアル | `*nem Survival Card*` | 2026-11-29 利用者（features.md の Survival Card の項） | features.md の Survival Card の項 |
| D-20 | JS の置き場の名前は `scripts` に一本化（nem.mac の `Resources/modes` を改める） | — | `nem-resources\scripts`・`~/.nem/scripts` | 2026-12-03 利用者「同じ種類のものを入れるのにmodesとscriptsが両方あるのはおかしい」「もちろんmac側もmodesはやめなくてはならない」 | W-37・S-79・#52 |
| D-21 | パッケージ管理（`package-install` など）は v1 の範囲外。`list-packages` は読み取りだけ | `package.el` 一式 | 範囲外 | 2026-12-02 利用者（U-1・U-2。ほかの未決は推奨のとおり。[spec/packages.md](spec/packages.md)・#51） | S-74・S-77 |
| D-22 | 設定・パッケージ・モード・フック・戻り値の宣言は JS（`defineOption`・`custom.json`・`init.js`・パッケージのヘッダ・`defineMajorMode`・`returnType`）。Lisp の変数・関数が無いので、`set-variable`・`describe-variable`・`describe-function` に当たる物は `set-option`・`describe-option`・`describe-command`。マイナーモードの `toggled` の誤りは入り切りを戻してコマンドの誤りにする（options-modes §2.7） | Emacs Lisp（`defcustom`・`custom-file`・`init.el`・`Package-Requires`・`define-minor-mode` など） | JS（`nem.*`）。モードとフックの界面は AD-5 の 2・4・6 | 大原則 1（「lispを捨てている時点でEmacsとは全く異なる」）・2（コアと JS の界面）。2026-11-30 利用者「JSで行きましょう」（D-19 を含めた。番号は使い回さない） | W-2・S-56・S-57 |
| D-23 | 「語」の定義: 語の文字は Unicode の文字・数字・`_`。日本語は漢字とかなを 1 語（形態素で区切らない）。`forward-word`・`isearch-yank-word-or-char` など語を使う動きすべて | Emacs の標準の構文表では `_` は語でなく（記号）、`isearch-yank-symbol-or-char` が `w` と `_` を扱う | 共通仕様どおり `_` を語の文字にする（`foo_bar` は 1 語） | 共通仕様 [concepts §3.4](spec/concepts.md)・[features §9](spec/features.md) が正（`CLAUDE.md` の決め方: 大原則 → 共通仕様 → Emacs の慣習）。2026-12-03 決定（独立レビューの指摘で S-80 の本文を共通仕様に合わせた） | S-80・#61 |

## 追加（Emacs・nem.mac に無い名前・引数・事象名を足した物。大原則 3（AD-1・AD-2）の帰結）

違いではなく**足しただけ**で、既にある動きは変えない。Emacs の内部の作り（答え・読み取りのループ・再帰編集）が nem に当てはまらないところを、設計思想（キーバインドはコマンドへの割り当て・AD-1・AD-2）で名前付きコマンド・キーマップに直した結果。見える面（`M-x` の補完・`apropos-command`・`describe-bindings`・AI のツールの一覧）が増える物は、そう書く。出どころは [spec/ad1-commands.md](spec/ad1-commands.md)（追跡表 S-82・S-84・S-85・S-92）。 **この追加は nem.mac も同じにする（決定。追跡表 S-82・S-84・S-85・S-92 の nem.mac 欄「未反映（決定済み。Mac も同じにする）」と一致）**: 追加の名前・引数・事象名は共通仕様の文で、両版で同じ。

| 番号 | 追加した物 | Emacs の作り | 見える面 | 根拠 |
|---|---|---|---|---|
| T-1 | query-replace の答えのコマンド 9 個: `query-replace-act`・`query-replace-skip`・`query-replace-act-and-show`・`query-replace-act-and-exit`・`query-replace-automatic`・`query-replace-backup`・`query-replace-exit`・`query-replace-quit`・`query-replace-help` | `query-replace-map` は「答え」（コマンドではない。`replace.el:2788`）を引く | `M-x`・`apropos-command`・`describe-bindings`・AI のツールの一覧に出る（状態があるときだけ有効）。キーを打ったときの動きは Emacs と同じ | 設計思想（キーバインドはコマンドへの割り当て）・AD-1・AD-2。§7.1 |
| T-2 | y-or-n-p の `C-g` は `keyboard-quit`（質問を `Quit` で終える） | `abort-recursive-edit` | 動きは同じ。`abort-recursive-edit` は足さない（nem に再帰編集は無い）。**内部の構造の差**で、違いではない | AD-1（キーはコマンドへ）。§7.2 |
| T-3 | キーマップの行の任意の `when`（語彙 `prefix-not-integer`）・`digit-argument` の引数 `digit` | `:filter` の menu-item・`last-command-event` | `where-is`・`describe-bindings` が条件つきの割り当てを見せる | AD-1・AD-2（解決済みの引数）。§5.1 |
| T-4 | マウスの事象名 `<drag-motion-mouse-1>`（押したまま動いた）・入口 `handleEvent`・コマンド `mouse-drag-region`・`mouse-set-point`・`mouse-set-region`・`mouse-select-window`・`mwheel-scroll` の引数 `window`・`position`・`start`・`click-count`・`rows`・`columns` | `mouse-drag-region` の中の読み取りのループ | `M-x` の補完・割り当ての変更に出る | AD-1（口ごとに別の実装を持たない）。§8.1 |
| T-5 | コマンド `message`・`set-buffer-text`・`share-region`・`drag-region`・`delete-frame {frame}`・`find-file {line, column}` | 無い（Lisp の関数や OS 連携の別の仕組み） | `M-x`・AI のツールに出る | AD-1・AD-2（JS API・窓の事象・OS 連携もコマンドを呼ぶ）。§8.1 |
| T-6 | `nem.bindKey` の第 3 引数 `{keymap, when}`・`nem.defineKeymap`（API の版を上げる）・built-in の `bindings.js`・`faces.js` | `define-key`・`bindings.el`・`faces.el` | JS API の追加 | AD-5（キーの割り当て・テーマは宣言）。§5.5 |

## 表 2 逸脱

| 番号 | 逸脱 | 直す側 | 追跡表 | issue |
|---|---|---|---|---|
| G-01 | 検索中のキーをコマンドにせず直接処理（nem.mac の `ISearch.swift` の `isearchHandle`・`Editor.swift` の `handleKey`）。大原則 3 に反する | nem.mac | S-81（`isearch-*` の 7 コマンド） | #54 |
| G-02 | query-replace の答え・y/n・前置引数・kmacro の `e`・補完のキーを直接処理（nem.mac の `QueryReplace.swift`・`CommandSystem.swift`・`Macros.swift`・`Editor.swift`） | nem.mac | S-82 | #54 |
| G-03 | 読み取りの `C-g`・`SPC` の比較、端末の char モードの振り分けを直接処理（nem.mac の `Editor.swift`・`EditingExtras.swift`・`Help.swift`） | nem.mac | S-83 | #54 |
| G-04 | マウス・窓の閉じる・OS からの open を登録簿を通さず直接操作（nem.mac の `FrameView.swift`・`AppDelegate.swift`・`ExternalOpen.swift`） | nem.mac | S-84 | #54 |
| G-05 | JS の API が登録簿を通さず直接操作（nem.mac の `Scripting.swift` の `nem.gotoChar`・`findFile`・`message`・`setBufferText`・`insert`） | nem.mac | S-85 | #54 |
| G-06 | 共通仕様の文が G-01〜G-05 を前提に書かれている（features §9 の検索のキーの表・query-replace のキー・keys §4 など）。仕様の誤り。直す箇所は [spec/ad1-commands.md](spec/ad1-commands.md) | nem.mac（仕様の文） | S-81・S-82 | #54 |
| G-07 | 同じ型の逸脱が nem.win にもある（`scripts/ad1-baseline.txt` の基線。検索中のキー・マウス・窓/OS の入口・JS の API の直接操作・機能のモードのキー表など） | nem.win | S-81〜S-86・S-95。**直した（2026-12-03・0.1.46）: 基線 0**。恒久の例外という種類は廃止。`ad1-check` の検出の限界は #69 | #54・#57 |
| G-08 | `grep`・`M-!`・`compile` の失敗のエコーで、標準の文言（`exited abnormally with code N` など）を変え、案内を同じ行に混ぜている（[spec/external-tools.md §3](spec/external-tools.md)）。大原則 4 に反する | nem.win | S-16（標準の文言は変えず、案内は別の行）。**直した（2026-12-03）** | — |
| G-09 | 選んだ範囲の中から引くと、選び直しにならず文字が外へ出る。大原則 4 に反する | nem.win | S-33 | #13 |
