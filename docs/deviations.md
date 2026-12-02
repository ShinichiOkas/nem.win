# 意図した違いの一覧（Emacs・nem.mac の仕様と違える物）

2026-12-03 に、nem.win が GNU Emacs の操作慣習・nem.mac の共通仕様と違えている物を全数で洗い出し、分類した（同日、設計思想の厳格な定義〔[design-principles.md](design-principles.md)〕に合わせて分類の基準を直した）。行の根拠は、docs・コード・issue・`external/nem.mac/docs/spec/` を読んで確かめた範囲で書き、読んでいない物は「未確認」と書いた。動かして確かめた物は無い（文書だけの作業）。

## 規則（利用者の決定 2026-12-03）

利用者の指示（原文）: 「Emacsの仕様や、nem.macの仕様と、意図して変えていいルールをはっきりしておく・OSの性能を最大限に引き出すという本プロジェクトの根幹ルールと対立する場合のみ」

`CLAUDE.md`「意図して違えてよい場合」の本文（原文のまま）:

> GNU Emacs の仕様・nem.mac の共通仕様と意図して違えてよいのは、**本プロジェクトの根幹ルール（「プロジェクトのコア」: 最新の OS のパワーを余すところなく活用する）と対立する場合のみ**。それ以外の理由（実装が楽・安全側にしたい・独自の方が良さそう・利用者の判断待ち・記録が無い）では違えない。違えるときは、**どの OS の機能を使うために、Emacs／nem.mac のどの仕様とどう対立するか**を `docs/decisions.md` に書き、`docs/deviations.md`（意図した違いの一覧）に載せ、追跡表に「nem.mac も同じにする（未反映）」の行を足す。対立が書けない違いは作らず、Emacs／nem.mac のとおりにする。これまでに利用者自身が決めた違い（Survival Card との違い・C-h は DEL など）は、`docs/deviations.md` に記録済みの例外として残る。AD-1 は nem.mac 自身のアーキテクチャなので、見える動きを変えずに内部をコマンド経由にすることは違いに当たらない

設計思想（`CLAUDE.md`「設計思想」・[design-principles.md](design-principles.md)）の要点: **nem は Emacs のクローンではない**（Lisp を捨てた時点で別物）。**コア ＝ JS でない部分**で、コアと JS の界面は AD-5（nem.mac と同一）。JS で作られた物は Win・Mac で完全互換。操作は名前付きコマンド、キーバインドはコマンドへの割り当て。**設計思想に反する実装は nem.mac の物でも「逸脱」**で、直すのは nem.mac 側、nem.win は追従しない。**解釈の優先順位は ①設計思想（根幹ルールを含む）②共通仕様 ③Emacs の操作慣習**。したがって:

- Win と Mac の違い・共通仕様に対する違いは、**根幹ルール（OS のパワーの活用）と対立する場合のみ (b)**
- Emacs との違いは、**設計思想の帰結 (f)**・根幹ルールとの対立 (b)・利用者の決定 (c) のどれかでなければ (d)（慣習に戻す）。「Emacs と違う」だけでは (d) にしない（Emacs は基準ではなく参照）
- 設計思想に反する実装・仕様の文は、理由があっても許されない**逸脱 (e)**。nem.mac の物は nem.mac を直す項目で、nem.win は追従しない

## 分類

| 記号 | 意味 | 扱い |
|---|---|---|
| (a) | **違いではない**: ① Emacs・nem.mac と同じ動き（実装が違うだけ） ② nem.mac の仕様が OS ごとに違ってよいと定めた範囲（**固有**）で、見える動きが仕様の中に収まる ③ AD-1 など nem.mac 自身の原則の実装 | 載せるだけ（表 4） |
| (b) | **根幹ルールとの対立が説明できる違い**: OS の機能を使うために、Emacs／nem.mac の見える動きと食い違う | 表 1。対立の説明を `decisions.md` の W-* の行にも書く |
| (c) | **利用者が過去に決めた違い**（記録済みの例外）: 利用者の発言（原文・日付）か承認した決定がある | 表 2 |
| (d) | **根拠の無い違い**: Emacs の慣習との違いで、(b)(c)(f) のどれにも入らない（慣習・共通仕様に戻す）。nem.win が共通仕様と違う物も、(b)(c) でなければ (d) | 表 5 の「戻す」 |
| (e) | **逸脱**: 設計思想に反する実装・仕様の文（nem.mac の物も、nem.win の物も）。理由があっても許されない。直すのは nem.mac の物は nem.mac 側で、nem.win は追従しない | 表 7（追跡表の行 = nem.mac を直す項目） |
| (f) | **設計思想の帰結**: Lisp でなく JS・コアと JS の界面・コマンドとキーバインドの構造から生じる、Emacs との差。「違い」ではない | 表 8 |
| 要確認 | 一次資料を読んでも決まらず、判断が付かない物。確かめた事実と推奨を書き、追跡表では「未決」 | 表 5 の「要確認」 |
| 追加 | Emacs・nem.mac に無い物を**足しただけ**で、既にある動きは変えていない。違いではない | 表 3 |

(b) の対立の書き方: 「どの OS の機能を使うか／Emacs・nem.mac のどの仕様とどう対立するか」を 1〜3 文。書けない物・こじつけになる物は (b) に入れず、(d) か要確認にした。

## 件数

| 分類 | 件数 | 表 |
|---|---:|---|
| (a) 違いではない | 24 | [表 4](#表-4-a-違いではない記録の突き合わせ) |
| (b) 根幹ルールとの対立が説明できる違い | 10 | [表 1](#表-1-b-根幹ルールとの対立が説明できる違い) |
| (c) 利用者が決めた違い | 10 | [表 2](#表-2-c-利用者が過去に決めた違い) |
| (e) 逸脱（Mac の物 6・nem.win の物 1） | 7 | [表 7](#表-7-e-逸脱設計思想に反する物直すのは-nemmac-の物は-nemmac-側) |
| (f) 設計思想の帰結（違いではない） | 7 | [表 8](#表-8-f-設計思想の帰結違いではない) |
| 追加（違いではない） | 12 | [表 3](#表-3-追加違いではない) |
| (d) 戻す（新しく見つけた物） | 3 | [表 5-1](#表-5-1-d-戻す新しく見つけた物) |
| (d) 戻す・直す（決定済み。nem.win の今の動きが共通仕様・慣習と違う） | 13 | [表 5-2](#表-5-2-d-戻す決定済みnemwin-の今の動きが-emacs-nemmac-と違う) |
| 要確認（追跡表では「未決」）・利用者の確認待ち | 7 | [表 5-3](#表-5-3-要確認) |
| nem.mac の仕様が Emacs の慣習と違える物（nem.win は仕様に従っている） | 17 | [表 6](#表-6-nemmac-の仕様が-emacs-と違える物) |
| **全件** | **110** | |

## 表 1 (b) 根幹ルールとの対立が説明できる違い

どれも nem.mac の仕様が OS ごとに違ってよいと定めた範囲（固有）の中だが、**見える結果が Mac と食い違いうる**ので、使う OS の機能と対立を明記する。「nem.mac も同じにする」の扱いは、追跡表（[spec-sync.md](spec-sync.md)）の該当行に従う。

| 番号 | 内容 | Emacs／nem.mac の仕様 | nem.win の動き | 根幹ルールとの対立の説明 | 関連 |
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

## 表 2 (c) 利用者が過去に決めた違い

利用者の発言か承認した決定がある物。多くは nem.mac の決定で、nem.win も従う。

| 番号 | 内容 | Emacs の仕様 | nem の動き | 利用者の決定（原文・日付） | 関連 |
|---|---|---|---|---|---|
| D-11 | `C-h` は DEL。ヘルプの前置きは `<f1>`（`C-h P` は nem.win では `<f1> P`） | `C-h` がヘルプの前置き | `C-h` は `delete-backward-char` | 2026-11-29 利用者「1.そのまま」（`external/nem.mac/docs/survival.md`・keys §8.2） | S-74・#51 |
| D-12 | Mail（rmail）を基本から外す | Survival Card に Mail がある | 作らない | 2026-11-29 利用者「2.基本からはずす」 | survival.md |
| D-13 | 正規表現は ICU・PCRE 系の書き方。Emacs 流（`\( \)`・`\|`・`\<`）は保留 | Emacs の正規表現 | `( )`・`\|`→`|`・`\b` など | 2026-11-29 利用者「3. OK」→「問い 1 に推奨案に同意」 | features.md の正規表現の項 |
| D-14 | 文字コードは UTF-8 と CP932、改行は LF と CRLF だけ。ほかの文字コード・language-environment は保留 | 多くの coding system | 2 つだけ | 2026-11-29 利用者「5, UTF-8とCP932は対応しておく,同様に改行コードもLFとCRLFに対応しておく。そのほかは推奨案に同意」 | survival.md |
| D-15 | 古い流儀の保留: Tags の中身（キーは残す）・Rectangles・入力方式（`C-\`）・Info（`C-h i`）・`C-z`・query-replace の `C-r`／`E`・Dired の `~`・ispell（`M-$`） | あり | 作らない（`M-.`・`M-,` のキーだけ残る） | 2026-11-29 利用者「Emacsの流儀で古すぎて今の流儀に合わないことは無理せず保留する。ispellなども今の流儀に合わないでしょう」「そのほかは推奨案に同意」 | survival.md・features の「既知の保留」 |
| D-16 | `M-x shell` は `M-x terminal` と同じ（行単位の shell-mode は保留） | `shell-mode` | 端末と同じ | 2026-11-29 利用者「そのほかは推奨案に同意」 | survival.md |
| D-17 | `compile` の既定のコマンドはプロジェクトの種類から決める（`make -k` ではない） | `make -k` | 種類から | 2026-11-29 利用者（features.md の compile の項・`project-types.js`） | features.md の compile の項 |
| D-18 | `<f1> t` は簡易な操作の一覧（Emacs の `TUTORIAL` は後） | チュートリアル | `*nem Survival Card*` | 2026-11-29 利用者（features.md の Survival Card の項） | features.md の Survival Card の項 |
| D-20 | JS の置き場の名前は `scripts` に一本化（nem.mac の `Resources/modes` を改める） | — | `nem-resources\scripts`・`~/.nem/scripts` | 2026-12-03 利用者「同じ種類のものを入れるのにmodesとscriptsが両方あるのはおかしい」「もちろんmac側もmodesはやめなくてはならない」 | W-37・S-79・#52 |
| D-21 | パッケージ管理（`package-install` など）は v1 の範囲外。`list-packages` は読み取りだけ | `package.el` 一式 | 範囲外 | 2026-12-02 利用者（U-1・U-2。ほかの未決は推奨のとおり。[spec-packages.md](spec-packages.md)・#51） | S-74・S-77 |

## 表 3 追加（違いではない）

Emacs・nem.mac に無い物を足しただけで、既にある動きは変えない。

| 番号 | 内容 | 由来 |
|---|---|---|
| A-01 | `global-set-key`・`local-set-key`（Emacs の名前。nem.mac には JS の `nem.bindKey` だけ） | S-01 |
| A-02 | `customize-external-tools`（外部ツールの状態の画面） | 利用者の依頼 2026-11-30・W-28・S-15 |
| A-03 | `version`（今動いている版の確かめ。Emacs の `emacs-version` に当たる。名前は利用者の依頼） | 利用者の依頼 2026-12-02・W-34・S-66・#35 |
| A-04 | `M-x doctor`（LLM とのチャット。Emacs の `doctor` は ELIZA で別物。名前は利用者の依頼） | 利用者の依頼・S-70・#49 |
| A-05 | `M-x tetris`（同梱の built-in package） | S-68・#45 |
| A-06 | `nem.generate`・`nem.cancelGenerate`・設定項目 `js-generate`（JS から LLM を 1 回呼ぶ） | 利用者の決定 2026-12-02（J-1）・W-35・S-69 |
| A-07 | パッケージの仕組み: `user-scripts-directory`・ヘッダ・`nem.features()`・`-q`・`package-load-list`・`list-packages`・`describe-package`（Emacs の名前に倣う） | W-36・S-71〜S-76 |
| A-08 | OS 連携: 「プログラムから開く」・関連付け・ジャンプリスト・ドラッグ＆ドロップ・共有・通知・タスクバーの点滅・暗い表示のメニュー | os-integration.md・S-32・S-34・S-35・W-33 |
| A-09 | 未保存があるとき、OS の終了・サインアウトを止めて理由を出す | W-29・S-18 |
| A-10 | ファイル名の問いで、打ち足したドライブ指定・`~`・UNC から採り直す（Emacs の `file-name-shadow-mode` に当たる） | W-10 ① |
| A-11 | 外部ツールが足りないときの `grep`・`compile` の失敗に、標準の文言とは**別の行**で案内（原因と `M-x customize-external-tools`）を足す。標準の文言（`exited abnormally with code N` など）は変えない | S-16 |
| A-12 | `NEM_HOME` で置き場を分けた起動は、起動の口（ミューテックス名・主窓のクラス名）も分ける。JS のコマンドがマクロを置き換えたときの起動の知らせ | W-23・W-21・S-61 |

## 表 4 (a) 違いではない（記録の突き合わせ）

| 番号 | 内容 | 分類の理由 |
|---|---|---|
| N-01 | S-02 LLM の設定を `~/.nem/llm.json` に置く | [ai §2.3](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md) が「レジストリを避けるなら `llm.json`」と定めた範囲（固有）。nem.mac も `llm.json` にそろえる決定（鍵の名前は同じ） |
| N-02 | S-04 提供元 `apple` を作らない | [ai §1.4・§2.3](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md) が固有と定め、使えない理由の誤りを返す形も定めてある |
| N-03 | S-05 Alt が Meta・Ctrl+V は端末へ `C-v` | [keys §9](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/keys.md) の Windows の対応。Emacs の `term` も `C-y` で貼り付ける（`term-paste`） |
| N-04 | S-08 外部操作の口の通り道（AF_UNIX・名前付きパイプ）・状態の置き場 | [remote-mcp §6](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/remote-mcp.md) が固有と定める。見える動き（1 行 1 JSON）は同じ |
| N-05 | S-09 API キーを資格情報マネージャーへ | [ai §2](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/ai.md)「API キーは OS の秘密の保管庫に置く（固有）」 |
| N-06 | S-17 閉じるボタンの終了の問いの前に検索・置換・ミニバッファを終える | Emacs でも、検索中に `delete-frame` の事象が来ると isearch を終えてから走る（`isearch-pre-command-hook`。一次資料は未確認）。nem.mac のコードが検索中の閉じるを読めるという指摘（コードを読んだだけ） |
| N-07 | S-19 ミニバッファの入力を押してポイントを置く・端末のホイールは指した窓へ | Emacs の `mouse-set-point`（ミニバッファの中でも使える）・`mwheel`（`mouse-wheel-follow-mouse` が既定で真）と同じ。nem.mac のコードに無かっただけ |
| N-08 | S-55 `C-s` の連打（検索語が空なら前回の語・失敗後の回り込み） | Emacs の `isearch-repeat` と同じ。nem.mac のコードを直す |
| N-09 | S-80 `C-s C-w` | Emacs の `isearch-yank-word-or-char` と同じ |
| N-10 | S-37・S-39・S-48・S-56・S-62 | Emacs の動きに合わせる決定（実装前は表 5-2） |
| N-11 | S-59 端末の行を減らすとき上の行を履歴へ・複数セルの字の桁 | [terminal §3.9](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/terminal.md) の「上の行を履歴へ送る」と同じ（nem.mac のコードが仕様に合っていなかった） |
| N-12 | S-54 `nem.highlight` の例の顔の名前の書き直し | options-modes §3.5 が既に「同じ見た目の顔は名前の順で最初の名前」と定めている（仕様の文の②）ので、js-api の例の方を §3.5 に合わせる。コードの動きを文にするのではない（設計思想の適合の判定: 色付けの処理本体はコア・顔は宣言＝AD-5 界面 3・9。Q1〜Q7 に反しない）。S-57・S-58・S-63 は分類し直した（表 8 の F-05・表 5-3 の R-21・R-22） |
| N-13 | S-36 `spec-diff.py` の `--allow` の不具合 | 確かめの道具の直し |
| N-14 | S-40〜S-53・S-64・S-65 nem.mac で変えた物の反映 | nem.mac の最新の仕様に合わせただけ |
| N-16 | W-1 C++20・Win32・DirectWrite・CMake・MSVC。W-2 の実装の側 | 作り方（実装）。見える動きに出ない |
| N-17 | W-4 外部操作の口（AF_UNIX 既定・名前付きパイプ） | N-04 と同じ |
| N-18 | W-6 URL スキーム `nemac:` | 両版で同じ名前 |
| N-19 | W-7・W-18 端末内 AI（`siri`）は未実装 | nem.mac の固有（Apple の端末内モデル）の相当物がまだ無いだけ。コマンド名 `siri` は同梱の JS で両版にある |
| N-20 | W-8 端末の `C-v`・貼り付けは Shift+Insert と `C-y` | N-03 と同じ |
| N-21 | W-13 OS の ICU を使い、版は揃えない | nem.mac も macOS の ICU を使うので、両版とも OS の ICU。同じ作り |
| N-22 | W-20 AltGr・BOM・`<insert>` | AltGr は Emacs（w32）の `w32-recognize-altgr` と同じ考え（既定は文字入力。一次資料は未確認）。BOM の読み飛ばしは nem.mac の `String(contentsOfFile:)` と同じ（設定の JSON・`init.js` の読み込み。ファイルの訪問では `-with-signature` を扱う） |
| N-23 | W-21・W-22 のうち Ctrl+Shift+文字を Shift を落として `C-a` として扱う | nem.mac と同じ動き（nem.win の違いではない）。nem.mac 自身が Emacs と違える物は表 5-3 の R-16 |
| N-24 | W-23・W-24・W-25・W-26・W-27 起動の口・関連付け・ジャンプリスト・トースト・WSL のパス | OS 連携の実装。見える動きは nem.mac の os-integration と同じ向き |
| N-25 | W-30・S-49・W-32 マウスとホイールの量 | 仕様に量の定めが無い（display §10 の固有） |

## 表 5 (d) 戻す・要確認

### 表 5-1 (d) 戻す（新しく見つけた物）

| 番号 | 内容 | Emacs／nem.mac の仕様 | 今の nem.win | 理由（根拠が無い） | 戻し方 |
|---|---|---|---|---|---|
| R-01 | S-26 API キーなどの伏せ字の入力欄で、`kill-region`・`kill-line`・`kill-word`・`backward-kill-word` を**削除だけ**にし、kill ring にも OS のクリップボードにも入れない（#8） | Emacs の `read-passwd` は `minibuffer-local-map` の子（`read-passwd-map`）で、`C-k`・`C-w` は通常の kill のまま。kill ring を止める処理は無い（`lisp/subr.el`・`auth-source.el` を 2026-12-03 に読んだ。動かして確かめてはいない） | 未実装（決定のみ）。今は Emacs と同じ（切った字は kill ring に入る） | 「Emacs の実装より安全側に、意図して違える」は、規則の「安全側にしたい」に当たる。OS の機能との対立が書けない | **決定を「Emacs のとおりに戻す」に直す**（S-26）。実装しない。安全に関わる懸念は、利用者が根幹ルールとの対立を書ける形（例: 資格情報マネージャーの `ExcludeClipboardContent…` を使うクリップボードの扱い）で別に決める |
| R-02 | W-20 `*Messages*` を作らない | Emacs には `*Messages*`（`message` の履歴）がある。nem.mac の現状も無い（[concepts §2.2](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/concepts.md)。未決 W-20） | 作らない（`current-message` だけ） | Emacs に在る物を作らない根拠が OS 機能と対立しない | Emacs のとおり `*Messages*` を作る（nem.mac も。追跡表 S-88） |
| R-03 | W-20 mark ring を作らない（`C-u C-SPC`） | Emacs には `mark-ring`・`C-u C-SPC`（`set-mark-command` の引数付き）がある。nem.mac の現状も無い（[concepts §4.2](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/concepts.md)） | 作らない | 同上 | Emacs のとおり mark ring を作る（nem.mac も。追跡表 S-88） |

### 表 5-2 (d) 戻す（決定済み。nem.win の今の動きが Emacs・nem.mac と違う）

追跡表で決定済みの物。nem.win の今の動きは Emacs・nem.mac の仕様と違い、AD-1 の是正の後で直す。

| 番号 | 内容 | 今の nem.win | 戻す先 | 追跡表・issue |
|---|---|---|---|---|
| R-04 | JS の実行に 30 秒の上限があり、超えると以後 JS が全部使えなくなる（#17） | 上限あり。超えた後に JS の状態が戻らない | **上限は残す**（AD-5 界面 12「コア: JS の処理に時間の上限を設けて打ち切る」。設計思想①）。直すのは、超えても JS が使えなくなる不具合: 走っている JS を中断して JS の状態を回復する（Emacs の慣習〔上限なし〕より設計思想が優先） | S-28・#17 |
| R-05 | pattern を渡した `grep` は終わるまで打鍵に応じない | 同期 | 非同期の子（Emacs の `compilation-start`） | S-29・#25 |
| R-06 | 選んだ範囲の中から引くと文字が外へ出る | 引きずる | 既定は選び直し（`mouse-drag-and-drop-region` が真のときだけ引きずる） | S-33・#13 |
| R-07 | `warning` の顔が黄色（明るいテーマで読めない） | 黄 | Emacs と同じ橙の太字 | S-27・#20 |
| R-08 | 開いた後に外で書き換わったファイルを確かめずに上書き保存する | 確かめない | Emacs の `basic-save-buffer` の問い | S-37・#1 |
| R-09 | `kill-buffer` が未保存を確かめない | 確かめない（nem.mac の現状） | Emacs のとおり確かめる | S-38・#2 |
| R-10 | 改行が混ざったファイルを保存すると全行 CR LF になる | CR LF が 1 つでもあれば `crlf` | Emacs の `detect_eol`（最初の 3 つ） | S-39・#3 |
| R-11 | `nem.setBufferText` の後が「変更なし」 | 変更なし | ファイルのバッファは変更あり | S-48・#5 |
| R-12 | JS のコマンドの宣言の戻り値の型が `null` なのに値を返す | `null` | 既定 `any` | S-56・#18 |
| R-13 | y/n・yes/no の問いで日本語入力が閉じない | 閉じない | 閉じる（Emacs は入力メソッドを継承しない） | S-62・#10 |
| R-14 | `list-packages` の `g`・`r` が Emacs と違う（`package-menu-refresh` は Emacs では `revert-buffer` の旧名） | 違う | Emacs と同じ | #55 |
| R-15 | nem.mac の現状に合わせている物: 取り消しで変更の印が下りない・位置のレジスタがバッファを名前で覚える・連続入力の結合に上限が無い・誤った呼び出しもマクロに残る | nem.mac の現状 | すべて Emacs に寄せる（nem.mac も直す） | S-13・W-16 |
| R-23 | `grep`・`M-!`・`compile` の失敗のエコーで、標準の文言（`exited abnormally with code N` など）を変え、先頭のコマンドが無いときの案内を同じ行に混ぜている（[spec-external-tools.md §3](spec-external-tools.md) の「nem.win の今」） | 標準の文言を変えている（共通仕様 features の必須の文言と Emacs の `grep-exit-message` に反する） | 標準の文言は変えず、案内は別の行に足す（S-16 の決定。#62） | S-16 |

### 表 5-3 要確認

追跡表では「未決」に置く。確かめた事実と推奨を書く。

| 番号 | 内容 | 確かめた事実 | 推奨 |
|---|---|---|---|
| R-16 | W-22 Ctrl+Shift+文字を Shift を落として `C-a` にする（nem.mac の仕様。nem.win も同じ） | Emacs（GUI）は `C-S-a` と `C-a` を別のキーとして扱う（`C-S-a` を割り当てられる）。nem.mac の [keys §2](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/keys.md) は「Shift は文字に畳む」と定める。**利用者の決定の記録は見つからなかった**（原文の引用が無い） | Emacs のとおり `C-S-a` を別のキーにする方向（Windows でも Ctrl+Shift+A は届く）。nem.mac の決定を利用者に確かめる（nem.mac 側の記録の確認が先） |
| R-17 | S-60 端末への貼り付けから `ESC [ 201 ~` を取り除く（#7） | Emacs 本体の `term` は bracketed paste を使わない（`term-paste` は生のまま送る）。xterm は貼る字の `ESC` などの制御文字を空白に置き換える（`disallowedPasteControls`）。nem.mac の [terminal §7.5](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/terminal.md) の必須の手順は、囲むだけで取り除かない。取り除きは Emacs にも nem.mac の仕様にも無い。OS の機能との対立は書けない | 「違い」でも「追加」でもなく、端末エミュレーションの標準（xterm）に合わせる**仕様の補足**として nem.mac の terminal §7.5 に書き、nem.mac も同じにする。ただし xterm は全部の `ESC` を空白にするので、nem は `201~` だけを取る点が xterm とも違う。利用者に、xterm 流（`ESC` を空白に）か取り除かない（nem.mac のまま）かを確かめる |
| R-18 | S-30 読めない `custom.json` を上書きせず、起動の知らせに出す | nem.mac の動きは「読めないファイルは中身を使わずに続ける」（[files-state §1](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md)・必須）で、保存時に上書きする（コードを読んだだけ）。Emacs の `customize-save-variable` は `custom-file` の `custom-set-variables` ブロックだけを書き換え、ほかの内容は残す（一次資料は未確認） | 上書きしない動きは Emacs の「ほかを壊さない」に近い。OS の機能との対立は書けないので「違い」には置かない。nem.mac の仕様（保存時の扱い）に書き足して両版で同じにする方向を推す。利用者に確かめる |
| R-19 | S-31 プレビューのリンクで開く種類を、http・https・mailto と実行されない種類のローカルのファイルだけに絞る | nem.mac は何でも OS の既定で開く（`NSWorkspace`。コードを読んだだけ）。Emacs の `browse-url` は `file:` なども開く（一次資料は未確認）。絞る理由は安全で、規則の「安全側にしたい」に当たる | 安全に関わる。nem.mac も同じ絞りを入れる（両版の決定）か、nem.mac のまま全部を開くかを利用者に確かめる。決まるまで今の絞りを残す |
| R-20 | S-08 `nemac:` のリンクで UNC（`\\` で始まる）のパスを開かず、理由をエコーに出す（#6） | nem.mac の [files-state](https://github.com/ShinichiOkas/nem.mac/blob/72bc637/docs/spec/files-state.md) は、Windows の絶対パスを「ドライブ文字か UNC で始まる」と定める（UNC を許す）。nem.win が断る理由は、UNC を開くと OS が資格情報を相手に渡す（NTLM）ため。これは OS の仕組みに由来するが、「使う OS の機能」ではなく「OS の危険を避ける」理由 | 安全に関わる。R-19 と同じく利用者に確かめる（nem.mac の仕様に「Windows は UNC を断る」と書き足すか、断らないか）。決まるまで今の断りを残す |
| R-21 | S-58 `preview` の誤りを「プレビューの頁の `<pre>` に出し、コマンドは成功する」にする（nem.mac の表示側のコード） | js-api §2.2 の表は「呼んだコマンドの誤り」。設計思想: コマンドの誤りは呼び手へ返る（AD-1 の 2。登録簿・`call` の戻り値）。プレビューの描画は表示側で、JS の `preview` は描画のときに走る（architecture.md の AD-5 の状態の表 3'）。この動きが AD-1 に反する逸脱か、表示側の責務として許されるかは、原文から導けない | **利用者の確認待ち**（[design-principles.md §10](design-principles.md#10-利用者の確認待ち) の 9）。決まるまで、仕様の文を「コードに合わせる」決定にしない |
| R-22 | S-63 画面の章の 4 点（右の `$` の条件・本文の最後の行より下の押下・桁の幅より広い字形・台本 22 の横のずれ） | 描画・マウスはコアで、設計思想に反しない。共通仕様は沈黙。③Emacs の慣習（`src/xdisp.c` の継続・打ち切りの印、`lisp/mouse.el` の `mouse-set-point`）を**読んでいない**（#63）。W-39 の手順 ① を飛ばして「コードの動きを文にする」にしていた | Emacs の一次資料を読んで決める。決まるまで未決（追跡表 S-63 を表 3 へ移した） |

## 表 6 nem.mac の仕様が Emacs と違える物

nem.win は nem.mac の仕様に従って同じに作っている。設計思想に反する物ではなく（反する物は表 7）、共通仕様が決めている物だが、Emacs の慣習との差には「設計思想の帰結・根幹ルールとの対立・利用者の決定」のどれかが要る（規則）。利用者が決めた物（表 2）と設計思想の帰結（表 8）以外は、Emacs の慣習のとおりに直す対象として扱った。共通仕様（②）が慣習（③）より上なので、仕様の文を直す扱いが正しいかは利用者の確認待ち（[design-principles.md §10](design-principles.md#10-利用者の確認待ち) の 6）。**nem.mac の側の直し**なので、追跡表では S-90（決定済み。Mac も同じにする）として 1 件にまとめた。

| 番号 | 内容（nem.mac の仕様の節） | Emacs の動き | 分類 |
|---|---|---|---|
| E-01 | 取り消しで元に戻っても変更の印が下りない（concepts.md の modified の項） | 保存した時点まで戻ると下ろす | (d)・W-16 で決定済み |
| E-02 | 位置のレジスタがバッファを名前で覚える（concepts.md のレジスタの項） | バッファを閉じると位置を失う | (d)・W-16 で決定済み |
| E-03 | `kill-buffer` が未保存を確かめない（concepts.md のバッファを閉じる項） | 確かめる | (d)・W-16・S-38 で決定済み |
| E-04 | 連続入力の結合に上限が無い（concepts.md の取り消しの項） | 20 文字で区切る | (d)・W-16 で決定済み |
| E-05 | 誤った呼び出しもマクロに残る・再生の中で直前のコマンドが変わらない（commands.md のマクロの項） | 誤りは記録しない | (d)・W-16 で決定済み |
| E-06 | 「取り消しの取り消し」（undo の連鎖）と `redo` が無い（concepts.md:334） | `undo` の連鎖・`undo-redo` | (d) 戻す |
| E-07 | `scroll-up-command`・`scroll-down-command` がバッファの端でも誤りにしない（concepts.md:362） | `End of buffer`／`Beginning of buffer` の誤り | (d) 戻す |
| E-08 | `recenter-top-bottom`（`C-l`）が中央にだけ置く（concepts.md:362） | 中央・上・下へ回る | (d) 戻す |
| E-09 | `M--` だけで `scroll-up-command` は −1 行（concepts.md:362） | 逆向きに 1 画面 | (d) 戻す |
| E-10 | `<f3>` が記録の開始と終了の切り替え（features.md:966） | 記録中でなければ開始、記録中はカウンタを入れる | (d) 戻す（コマンド名 `kmacro-start-or-end` も Emacs に無い） |
| E-11 | 大小を合わせる置き換え（`case-replace`）が無い（features.md:368・416） | 既定で働く | (d) 戻す |
| E-12 | `comment-dwim` が `comment-line` を呼ぶだけ（行末のコメントを入れない）（features.md:543） | 行末のコメントを挿入する | (d) 戻す |
| E-13 | Buffer Menu の `d`・`x`・`s`・`%`・`o` が無い（features.md:893） | ある | (d) 戻す |
| E-14 | `redo`（未実装）の名前が Emacs の `undo-redo` と違う（commands §10.1）。`describe-function`・`describe-variable`・`set-variable` に当たる名前は表 8 の F-06 | `undo-redo` | (d) 戻す |
| E-15 | Dired の並びが自然順（features.md:49） | `ls` の並び | (d)。nem.mac の決定の記録は見つからない。要確認だが D-02 の根拠にもなるので、利用者に確かめる |
| E-16 | CRLF が 1 つの書記素になる・入口で LF に直さない（concepts.md の書記素の項）。W-20 の「入口で LF に直す」は nem.win の決定 | Emacs は貼り付けで CR を変換しない（文字のまま）。書記素の規則は Unicode のとおり | 要確認（一次資料は未確認） |
| E-17 | `ai` の AI の提供元の既定が `apple`（Windows では使えない。#9） | — | 要確認（利用者に聞く問い。#9 に既にある） |

## 表 7 (e) 逸脱（設計思想に反する物。直すのは nem.mac の物は nem.mac 側）

nem.win は逸脱に追従しない。詳しい全数・場所・段階は [spec-ad1-commands.md](spec-ad1-commands.md)（nem.mac の担当が取り込めるように書いた文書）と追跡表 S-81〜S-86。判定は [design-principles.md §9](design-principles.md#9-判定の手順検査できる質問の列) の Q1・Q2（操作は名前付きコマンド。口ごとに別の実装を持たない）。

| 番号 | 側 | 内容 | 設計思想のどこに反するか | 直す所・追跡表 |
|---|---|---|---|---|
| G-01 | nem.mac | 検索中のキーをコマンドにせず直接処理（`ISearch.swift` の `isearchHandle`・`Editor.swift` の `handleKey`） | Q1・Q2（AD-1 の 1: 口ごとに別の実装を持たない） | nem.mac を直す・S-81（段 1: `isearch-*` の 7 コマンド） |
| G-02 | nem.mac | query-replace の答え・y/n・前置引数・kmacro の `e`・補完のキーを直接処理（`QueryReplace.swift`・`CommandSystem.swift` の `prefixHandleDigit`・`Macros.swift`・`Editor.swift`） | Q1・Q2 | nem.mac を直す・S-82 |
| G-03 | nem.mac | 読み取りの `C-g`・`SPC` の比較、端末の char モードの振り分け（`Editor.swift`・`EditingExtras.swift`・`Help.swift`） | Q1・Q2 | nem.mac を直す・S-83 |
| G-04 | nem.mac | マウス・窓の閉じる・OS からの open を直接操作（`FrameView.swift`・`AppDelegate.swift`・`ExternalOpen.swift`） | Q1・Q2（AD-1 の図: 外からの操作の口はどれも登録簿を通す） | nem.mac を直す・S-84 |
| G-05 | nem.mac | JS API が登録簿を通さず直接操作（`Scripting.swift` の `nem.gotoChar`・`findFile`・`message`・`setBufferText`・`insert`） | Q1・Q2（AD-1 の図: JS も登録簿を通す） | nem.mac を直す・S-85 |
| G-06 | nem.mac（仕様の文） | 共通仕様の文が、上の逸脱を前提に書かれている（features §9 の検索のキーの表・query-replace のキー・keys §4 など。コマンド名の列が無い）。仕様の誤り | Q7（文が Q1〜Q6 に反する） | 仕様の文を直す・S-81・S-82・S-90（spec-ad1-commands.md に直す箇所の一覧） |
| G-07 | nem.win | 同じ型の逸脱が nem.win にもある（`scripts/ad1-baseline.txt` の基線 50 件。検索中のキー・マウス・窓/OS の入口・JS の API の直接操作など） | Q1・Q2 | nem.win を直す・S-81〜S-86（段 1 から。`ad1-check` の基線を減らして最後に空にする） |

nem.mac の逸脱は、nem.mac に `ad1-check` に当たる検査の台本が無い（S-86）ことでも見つからなかった。この表は nem.mac のコードを動かさず、`docs/spec-ad1-commands.md`（nem.mac のコードを読んで作った一覧）による。

## 表 8 (f) 設計思想の帰結（違いではない）

Emacs との差だが、設計思想から生じるので「違い」に数えない。理由は設計思想で、根幹ルールとの対立の説明は要らない。

| 番号 | 内容 | Emacs の慣習 | どの設計思想の帰結か |
|---|---|---|---|
| F-01 | 拡張言語は JavaScript（`nem.*`）。エンジンは WebView2 の V8 | Emacs Lisp | Lisp を捨てている（利用者の原文: 「そもそもlispを捨てている時点でEmacsとは全く異なるものだ」）。W-2 の決定 |
| F-02 | 設定は型付きの登録簿（`defineOption`）と JSON（`custom.json`）・`init.js`。読み込みの順は 既定値 → `custom.json` → built-in → user package → `init.js` | `defcustom`・`custom-file`・`init.el` | Lisp でなく JS。AD-5 界面 1・11 |
| F-03 | パッケージのヘッダは JS のコメント。`Package-Requires` はカンマ区切り（Lisp の組にしない） | `Package-Requires: ((emacs "27.1"))` | Lisp でなく JS。[spec-packages.md](spec-packages.md)「Lisp の書き方を JS に持ち込まない」 |
| F-04 | モードは JS の宣言（`defineMajorMode`・`defineMinorMode`）。フックの誤りはそのフックだけを外してエディタを止めない | `define-derived-mode`・`add-hook` | AD-5 界面 2・4 |
| F-05 | マイナーモードの `toggled` が誤りを出したら、入り切りを戻してコマンドの誤りにする（S-57。決めた根拠は options-modes §2.7 という共通仕様の文であり、nem.mac のコードの動きではない） | `define-minor-mode` は誤りでも変数を戻さない | JS の関数の誤りをコアが受けて状態を保つ（AD-5 界面 2・6）。追跡表 S-57 の「Emacs の動き: 該当なし」を「Emacs は戻さない。設計思想（界面）の帰結」に直した |
| F-06 | Lisp の変数・関数が無いので、`set-variable`・`describe-variable`・`describe-function` に当たる物を `set-option`・`describe-option`・`describe-command` と呼ぶ（commands §10.1） | `set-variable`・`describe-variable`・`describe-function` | Lisp でなく JS の見込み。**利用者の確認待ち**（[design-principles.md §10](design-principles.md#10-利用者の確認待ち) の 1。commands §10 の必須「名前は GNU Emacs に従う」との関係） |
| F-07 | JS で定義したコマンドの宣言（`returnType`・引数の型）。戻り値の型の既定は `any`（S-56） | 関数に型の宣言は無い | AD-5 界面 6・AD-1 の 2（引数の宣言と戻り値） |

## 分類の変更（2026-12-03 の設計思想の基準による見直し）

最初の骨子（commit d474cc5・e081a82）からの動き。

| 行 | 前 | 後 | 理由 |
|---|---|---|---|
| D-19（拡張言語は JS） | (c) 利用者の決定 | **(f) 設計思想の帰結**（表 8 の F-01） | Lisp を捨てた帰結。違いではない |
| N-15（S-81〜S-86 操作はすべて名前付きコマンド） | (a) AD-1 の実装 | **(e) 逸脱**（表 7 の G-01〜G-07） | nem.mac も nem.win も設計思想に反する実装を持つ。逸脱は直すのが nem.mac 側（nem.mac の物）・nem.win 側（G-07） |
| R-04（S-28 JS の 30 秒の上限） | (d) 上限を外す（Emacs に上限が無い） | (d) **上限は残し、超えた後に JS が使えなくなる不具合を直す** | AD-5 界面 12「JS の処理に時間の上限を設けて打ち切る」（設計思想①）が Emacs の慣習③より優先 |
| N-12 のうち S-57（マイナーモードの `toggled` の誤り） | (a) コードの動きを文にする | **(f)**（表 8 の F-05） | 決めた根拠を、nem.mac のコードではなく共通仕様の options-modes §2.7 に置いた。Emacs と違う点は JS の関数の誤りを扱う界面の帰結 |
| N-12 のうち S-58（`preview` の誤り） | (a) コードの動きを文にする | **要確認**（R-21。利用者の確認待ち） | 「コードの動きを仕様にする」はしない。AD-1（誤りは呼び手へ返る）に反するか原文から導けない |
| N-12 のうち S-63（画面の章の 4 点） | (a) コードの動きを文にする | **要確認 → 追跡表では未決**（R-22） | Emacs の一次資料を読んでいない（#63）。決まるまで決定にしない |
| N-12 のうち S-54 | (a) | (a)（根拠を言い直した） | options-modes §3.5（共通仕様）が既に定めている規則に js-api の例を合わせる |
| E-14（名前: `describe-function` など） | (d) 戻す | **(f) の見込み・利用者の確認待ち**（F-06）。`undo-redo` だけ (d) に残る | Lisp が無い帰結の見込み。commands §10 の必須との関係は確認待ち |
| R-01〜R-03・R-16〜R-20・表 6 の E-01〜E-13・E-15〜E-17 | (d)・要確認 | 変えない | 設計思想・共通仕様が沈黙している Emacs の慣習との違いで、(b)(c)(f) に入らない |

件数: 前 95 件 → 110 件（R-23〔S-16 の標準の文言を変えている物〕も足した。(e) 7 件・(f) 7 件を足し、D-19・N-15 を移し、R-21・R-22 を足した。表 6 の 17 件は E-14 の名前を F-06 に移し、数は変わらない）。

## 全数の数え方と確かめられなかったこと

- 洗い出した範囲: `docs/decisions.md`（W-1〜W-40）・`docs/spec-sync.md`（S-01〜S-86）・`docs/known-issues.md`・`docs/os-integration.md`・`docs/spec-*.md`・`docs/mac-behavior.md`・GitHub issue（#1〜#56 の題と該当の本文）・`src`・`js`・`resources`・`scripts` の「違う」「固有」「nem.mac は」などのコメント（5 件しか無かった）・`external/nem.mac/docs/spec/` と `docs/survival.md` の「固有」「Emacs と違う」「既知の保留」。
- **コードの全行は読んでいない**。コードのコメントに違いが書かれていない違い（無意識の違い）は、洗い出せていない。レビュー役が動かす確かめで見つかった物は、その都度この表に足す。
- Emacs の動きは、追跡表の補足にある一次資料（2026-12-03 に読んだ `master`・`emacs-30`・`emacs-29`）と、この作業で読んだ範囲に限る。「一次資料は未確認」と書いた物は、Emacs のソースを読んでいない。
- 件数の数え方: 表 1〜3・表 5 の番号つきの行は 1 行 1 件。表 4 の N-nn は記録（S・W の番号）のまとまりで、複数の S・W を含む。全件 110 は、表 1（10）・表 2（10）・表 3（12）・表 4（24）・表 5-1（3）・表 5-2（13）・表 5-3（7）・表 6（17）・表 7（7）・表 8（7）の合計。
- 動かして確かめた物は無い（文書だけの作業。`git diff --stat` で、コード・コマンド・キーマップの変更が 0 であることを確認する）。
