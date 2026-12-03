# インタフェースの機械比較（iface-diff）: 種類の一覧と枠組み

利用者の指示（2026-12-03・原文）: 「現時点でコアとJSの界面に見えているIFを列挙してバージョンとともに仕様書と比較せよ。機械的に比較せよ」「差分があればルール通りOSの性能を最大限生かすための差分であるか否かを問え、Yesならosdependに書き加える。Noならバグとして修正する。これをスクリプトにして常に検査させろ」「このやり方を仕様で定義されたあらゆるインタフェースに対して行え」「ルールへの適合検査はてっていてきに機械比較させろ。そして差分は警告ではなくエラー扱いにせよ。」「そもそもmacと比較するな、仕様書をOS非依存にして両方がもつことにしたのだからmacと比較する意味はもうないはずだ」

## 0. 方針（固定）

1. **比べるのは nem.win の実機 と 仕様（`docs\spec\`。OS ニュートラルな共通仕様）の二者だけ。** nem.mac のソースは抽出しない・三者の表も Mac 列も無い。Mac が仕様に適合しているかは nem.mac 自身が自分の実装を仕様に対して検査する（nem.win の検査は関知しない）。
2. **差分は全部エラー。** 警告・`info`・「既知」で exit 0 にしない。終了コードは差が 1 件でもあれば非 0（`scripts\iface-diff.ps1`）。
3. **差が許されるのは、`docs\osdepend\<章>.md` に宣言されている物だけで、宣言の種類は 2 つ**。① **OS の性能を最大限生かすための差**（根拠つき宣言。大原則 1・4）。② **仕様が実装固有と定めた領域**（仕様の委任の根拠つき宣言。自己検査の道具・インストーラの引数など、`docs\spec\platform.md` §1 が「実装が決めること」とする物）。②は「OS の性能を生かす根拠」を要さず、**仕様が委任していることを機械で確かめる**。仕様に「実装固有」と書かれていない差は①だけが許される。どちらにも載らない差は例外なくバグ（No）。迷う物は No 扱いで issue（根拠を示されたら Yes に変える）。
4. **一時的な許容の基線**（`docs\spec-audit\iface-diff-baseline.txt`。nem.win 自身の負債の一覧）は、既定の動き（regress・build・install・CI）では使わない。**エラーとして表示して exit 1**。`-AcceptDebt`（基線を許容して exit 0 にする旗）は人が手元で見るときだけで、regress・build・install から決して渡さない。基線の行は ID・issue 番号（`#nn` 必須）・期限・理由を持ち、**減る方向だけ**許す（古い基線・期限切れは失敗）。
5. **網羅**: 種類の全レコードを突き合わせる（サンプル・件数の比較で済ませない）。抽出器が拾えなかった仕様の行は「未抽出」としてエラー。抽出器の不在・失敗もエラー（黙って合格にしない）。
6. **仕様が nem.win の決定に古い物**は `docs\spec-audit\iface-spec-stale.txt`（`ID<TAB>#nem.mac の issue<TAB>理由`）に載せる。これは nem.mac の `docs/spec/` を直す項目で、nem.win を失敗にしない（失敗の原因を Mac に帰さない）。
7. **仕様の抽出器は `docs\spec\` の中身だけに依存する**（nem.mac が同じ抽出規則を自分の実装に向けて使えるように。抽出の規則は仕様側の形に置く）。

## 1. 種類の一覧（`scripts\iface-diff.ps1 -List` と同じ）

実機の取り方は、隔離環境（`NEM_HOME`・`USERPROFILE`・`LOCALAPPDATA` を `out\` の下、`NEM_NO_SHELL_REGISTER=1`・`NEM_NO_CLIPBOARD=1`・`NEM_SHELL_OFFSCREEN=1`）で nem を `--dump-registry`・`--conformance`（台本の実行器。`scripts\conformance.ps1`・`scripts\spec-test.ps1` の仕組みを再利用）・`--drive` で動かして取る。利用者の nem・`%USERPROFILE%\.nem` に触れない。

| 種類 | 仕様の章（抽出元） | 実機で取る方法 | 宣言の章（osdepend） | 抽出器 | 状態 |
|---|---|---|---|---|---|
| commands | commands.md・`generated\registry.json`（名前・引数・returnType・remote・recordable・implemented） | `--dump-registry`（`out\nem\registry.json`） | commands | `iface\registry.ps1` | 実装済（7 種類まとめて走る） |
| options | options-modes.md §1・`generated\registry.json` options（名前・型・既定・範囲） | 同上 | options-modes | registry | 実装済 |
| modes | options-modes.md §2・§4・registry の majorModes/minorModes（親・読み取り専用・indent/syntax/preview の有無・optionDefaults・filePatterns・electricChars・フック名） | 同上 | options-modes | registry | 実装済 |
| keymaps | keys.md §4・registry の keymaps と各モードの keymap（`キー → コマンド`） | 同上 | keys | registry | 実装済（`when`・状態のキーマップ〈段 1〉は未） |
| faces | options-modes.md §3・registry の faces（名前・style） | 同上 | options-modes | registry | 実装済 |
| hooks | js-api.md §3.5・registry の hooks | 同上 | options-modes | registry | 実装済 |
| remote | remote-mcp.md・registry の remote（read/never の集合） | 同上 | remote-mcp | registry | 実装済 |
| js-api | js-api.md §3・§4・§6（関数名・引数の数と型・戻り値・値・`defineMajorMode` ほかの鍵・generate の request 鍵・packages の行の鍵・ad1-commands.md の予定〔`defineKeymap`・`bindKey` 第 3 引数〕は planned） | 台本で `Object.keys(nem)`・`typeof`・`Function.length`・安全な呼び出しの戻り値の型を JSON で書き出す。静的に `js\worker.js`・`src\core\NemApi.cpp`（鍵の読み取り）・`src\core\JsPort.cpp`（ホストの口） | js-api | `iface\js-api.ps1` | 担当（私）が実装中 |
| features | js-api.md §3.12・packages.md §4.4（機能名と版）・`nem.specVersion`・README の仕様の版・`version.txt` との整合・features.md §22 | `nem.features()`・`nem.specVersion` | packages | `iface\features.ps1` | 実装済（実機の写し out/iface/win-features.json を -Static が読む。無い・実行ファイルの印が違うときは実機を起こして作り直す） |
| packages | packages.md（ヘッダの鍵・`nem.packages()` の行の鍵と順・状態の値・`package-load-list`・`-q`・要求の判定の文言） | `nem.packages()`・`list-packages` | packages | `iface\packages.ps1` | 実装済（実機の写し out/iface/win-packages.json を -Static が読む。無い・実行ファイルの印が違うときは実機を起こして作り直す） |
| mcp | remote-mcp.md §2〜§3（通信路の要求/応答の形・ツール名・スキーマ・読み取り/書き込みの区別・`tools/list`） | `nem-mcp.exe` の `tools/list`・口へ 1 行ずつ | remote-mcp | `iface\mcp.ps1` | 実装済 |
| external-open | external-tools.md・files-state.md §4（URL スキーム・OS のオープン要求・外部ツールの行の種類・失敗の表示） | 起動の口（`nem <file>`・`nem://`）と外部ツールの画面 | external-tools | `iface\external-open.ps1` | 実装済 |
| ai | ai.md・generate.md（提供元 6・設定項目・ツール・request/response の鍵・検査の順と文言） | 台本 `25-js-generate`（偽の提供元）・registry | ai | `iface\ai.ps1` | 実装済（仕様の表・文言・組のツール・要求の形を取る。-Static は静的な読みだけ。完全な回は偽の提供元で要求のパス・ヘッダ名・本体の鍵を実機から取り、文言・ミニバッファの問い・バッファ名は `_aimsg.ps1` の場面〈鍵あり・鍵なし・つながらない・保管庫・nem-agent。隔離した `--drive`・偽の提供元・クラウドは呼ばない〉が実際に出した出力〈`*Messages*`・`*AI*`・`*Generate*`・`*LLM Models*`・JS の誤り・ツールの結果・nem-agent の標準出力・llm.json の鍵〉に雛形が現れるかで見る。唯一の静的は資格情報の名札〈実際に書くと保管庫に残る〉） |
| terminal | terminal.md（状態・キー・制御列の対応表・`terminal-screen` の形） | registry の terminal 系・台本 | terminal | `iface\terminal.ps1` | 実装済（制御列・環境変数・定数・色・物理キー・文言は静的。完全な回は偽の端末の --drive でキー → バイト列・マウスの符号化・terminal-screen の形を実機から取る） |
| files-state | files-state.md（`~/.nem` の配置・ファイル名・永続ファイルの形式〈custom.json・macros.json・history.json〉・読み込みの順） | 隔離した `NEM_HOME` を起動して書き出させたファイルの鍵 | files-state | `iface\files-state.ps1` | 深く実装中（仕様の全行を rule・構造のレコードに取り、win は実機の検証で digest を返す。実機での検証は済（#75）。残る基線はインストーラの 2 件（#76）。基線が残る間は regress に入れない。実機の写し out/iface/win-files-state.json を -Static が読む） |
| display | display.md・options-modes.md §3（桁・顔の名前と既定・行番号・表の桁揃え・罫線） | registry の faces・display 台本 | display | `iface\display.ps1` | 実装済（§0 の表・§1.1 の桁数・§2 折り返し・§3 横スクロールの式とエコー・§6.3 の表の例。`--drive` の dump cells で観測。§5 行番号の欄は折り返しの字数で観測。§11 罫線は、仕様の 11.1 の表〈128 字の腕・破線・丸・字形〉と倍率を実機の `src\boundary\BoxDrawing.cpp` の表・定数と全行比べる〈静的〉。§6.1〜§6.3 は 6.5 の判定の例 13 件を実機の画面と比べる。item の集合は両方向〈§0 の表の名前の全部と、設定項目は登録簿の群 `display` に属する全部を、仕様の登録簿と実機の登録簿からそれぞれ数える。コマンド・顔の集合は commands・faces が両方向〉。§11 の線の位置は、128 字の腕の届き方と 11.2 の格子 10 字〈二重線の交点・通り抜け・T の字・角〉を `tests\box\main.cpp`〈nem-box-test。`nem::box::rects` の矩形だけを見る〉の観測と比べる。未観測は §11 の継ぎ目〈画素。実装が決める〉と §8 マウス〈Shell の当たり判定。#73〉） |
| minibuffer | concepts.md §9・keys.md（ミニバッファのキー・補完の形・`completing-read-candidates`） | registry の keymaps.minibuffer・台本 14 | concepts | `iface\minibuffer.ps1` | 実装済（§9.2 の表〈SPC・一致を要る・履歴の名前〉・§9.2.1 の「一覧」を読むコマンド 3 件・§9.2.2 の `*Completions*` を出す窓 3 例〈窓の数・選んでいる窓ごとの一覧後・閉じた後・選択・バッファが残らない〉・通知の文言・履歴の名前 15 個〈その名前で尋ねるコマンドを走らせ、確定した入力が履歴に入るかを実機で見る。ソースの静的な拾い出しは仕様に無い名前〈extra〉の検出だけ〉と上限・`*Completions*` の見出し。`--drive` で観測。キーは keymaps） |
| macros-registers | commands.md §9・features.md §5・§6（マクロ `{name,args}` の形・register・前置引数） | 台本 12・13 の実行 | commands | `iface\macros-registers.ps1` | 実装済（features §5・§6 の入口の表〈コマンドとキー〉と「誤り」「エコー」の文言。`--drive` で観測。§9.3.1 の記録の例 14 件〈isearch の結果 9・query-replace の応答の列 5〉を同じ操作で流して `kbd-macro-contents` と全件比べる。マクロの `{name,args}` の形は台本 12 が受け持つ） |
| conformance-scripts | conformance.md（台本の形・段の種類・`setup`・`expect`・必須の台本の一覧）・`docs\spec\conformance\*.json` | 実行器が受ける段の種類（`src\app` の実行器） | conformance | `iface\conformance-scripts.ps1` | 実装済（実行器 src/app/Conformance.cpp の静的抽出。#71 で setup.llm・home・args を実行器が受けるようになり差 0。regress の速い版に入る） |
| cli | files-state.md §4・packages.md §5（`-q`・`--no-init-file`・`--drive`・`--conformance`・`--dump-registry`・環境変数） | `nem.exe` の引数の解釈（ソースの静的抽出と実機） | platform | `iface\cli.ps1` | 実装済 |
| help-output | features.md §15・§22（`describe-*`・`where-is`・`apropos-command`・`version` の出力の形） | 台本で呼んだ戻り値の形 | features | `iface\help-output.ps1` | 実装済（§15 のキー表・文言の雛形・`describe-option` の 1 行目・`describe-command` の文の骨組み・§22 の版の表記と状態 1〜4 の文〈状態 2〜4 は実行ファイルの差し替えの握手で観測〉。`--drive` で観測） |

registry 系（commands・options・modes・keymaps・faces・hooks・remote）: 実行ファイルは registry.json を埋め込まない（#74 は解消済み）。コマンドの宣言（returnType・params・recordable・remote）は `src/core/Declarations.cpp` の表が実装の正で、設定項目の宣言は `registerCoreOptions`（`src/core/Options.cpp`）が正（`Declarations.cpp` の設定項目の表には、`registerCoreOptions` が持たない物だけを書く。二重にすると起動が失敗する＝片方にしか効かない写しを作らない）。外の口が効かせる read／never の集合（`RemoteServer::readCommands`・`neverCommands`）も、`Declarations.cpp` の `remote` 区分（と予約名 `reservedNeverNames`）の 1 か所から作る。登録簿の比べは、実装が実際に持つ値と仕様の比べである。実機の登録簿は `nem --dump-registry` を毎回隔離環境で起こして取り（前の回の出力を消す・終了コード・更新時刻・JSON の形を確かめ、失敗は抽出器の失敗＝エラー）、変異試験は `tests\iface-diff\run-R.ps1`。

状態が「未着手」の種類は、抽出器の不在としてエラーになる（方針 5）。担当の役が抽出器を足すたびに、この表の状態を直す。

**件数の下限（#117）と regress の走り方（#118）**: 種類ごとに、仕様側・実装側それぞれのレコード数の下限（scripts\iface-diff.ps1 の種類の表の min。2026-12-03 の実測 〔仕様 = win〕 のおよそ半分）を持つ。抽出の正規表現が仕様・実装の両方で空振りして 0 件同士で合格になるのを防ぐ（0 件は常に失敗。-Static は実機の列挙を取らず減る種類があるので 0 件でないことだけ見る）。種類が大きく増減したときは min を実測に合わせて直す。egress.ps1 は全 21 種類を **実機つき（-Static なし）・写しの再利用なし（-Fresh）で 1 回**走らせる（-Fresh は out\iface\win-*.json・uild\iface-diff\live-*.json を使わず観測し直し、-Static と両立しない）。-Static で読む写しの有効判定は、exe の印に加えて scripts\iface\*.ps1（抽出器・共通の部品）と lock.ps1 の中身の SHA-256 が合うこと（live 系は、これらのどれかの更新時刻が写しより新しければ読まない）＝抽出器を直したら必ず観測し直す。

mcp・cli・external-open（`scripts\iface\_live.ps1` が隔離した nem・nem-mcp.exe を起こす。NEM_HOME・USERPROFILE・LOCALAPPDATA は TEMP の下の短い名前＝WebView2 のユーザーデータと AF_UNIX の道が長い道で壊れるため）は、実機の観測を `build\iface-diff\live-<種類>.json` に残す。`-Static` は、残しが nem.exe・抽出器・`_live.ps1` より新しければそれを読み、無い・古ければ実機を起こして作り直す（フルの回は常に実機）。抽出の規則と ID の形は各抽出器の頭に書いてある。変異試験は `tests\iface-diff\run-mcp-cli-open.ps1`（残しと docs を一時フォルダに写して、仕様の文・表・観測を壊して検出されることを確かめる。nem は起こさない）。

## 2. 抽出器の契約

`scripts\iface\<抽出器>.ps1` は次の形のスクリプトで、`iface-diff.ps1` が `-Party spec` と `-Party win` で 1 回ずつ呼ぶ（1 つの抽出器が複数の種類を出してよい）。

```powershell
param([string]$Party, [hashtable]$Ctx)      # $Party: "spec" か "win"。$Ctx: Root・Exe・Static・OutDir・WinRegistry（キャッシュ）
. (Join-Path $PSScriptRoot "_lib.ps1")      # New-IfaceRec・ConvertTo-Canon・Read-Utf8・Get-SpecRegistry・Get-WinRegistry
# 戻り値: レコードの配列。レコード = New-IfaceRec -Family <種類> -Id <種類の中で一意の ID> -Attrs @{ 属性名 = 文字列値 } [-Planned]
```

- **`spec`**: `docs\spec\` の中身だけから取る（表・コードブロック・見出しの規則的な形。手で書き写さない。規則は抽出器に書く）。取れなかった行は、種類 `_unextracted:<種類>`・ID = 行の抜粋のレコードで返す（エラーになる）。仕様が「予定」と書いた物は `-Planned`（実装に無くても欠けとは数えない）。
- **`win`**: 実機（`$Ctx.Exe` を隔離環境で動かして列挙）。`-Static`（`$Ctx.Static`）のときは実機を起こさず、`out\nem` の既存の出力とソースだけから取る。実機が要る種類は取れなければ例外（エラー）。
- 比較は種類ごとに ID で突き合わせ、仕様にあって win に無い（`missing`）・win にあって仕様に無い（`extra`）・属性値の違い（`attr`）を差とする。属性の値は文字列（型・既定値・引数の数など）。
- 差の ID: `win:<種類>.<missing|extra|attr>.<レコードの ID>[.<属性名>]`。**この ID が宣言・基線・仕様が古い物の一覧の鍵**。

## 3. osdepend の宣言の形式

`docs\osdepend\<章>.md` に、章ごとに 1 つ、次の表を置く（マーカーの間だけが機械可読）。

```markdown
<!-- iface-diff:begin -->
| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |
|---|---|---|---|---|
| `win:js-api.attr.nem.insert.arity` | nem.insert | 引数の数が 1 でなく 2 | どの OS 機能で何が速く・強くなるか（測定値があれば） | W-12 |
<!-- iface-diff:end -->
```

- **前方一致（ID の `*`）は書けない**（将来増える名前を黙って受けないため）。今ある名前を 1 件ずつ宣言し、列挙に無い名前が出たら「宣言なし」の差で失敗する。
- 判定（`iface-diff.ps1`）: (a) 差が宣言に載っていれば合格 (b) 載っていない差は失敗（宣言なし＝バグ） (c) 宣言があるのに差が実在しない（古い宣言）は失敗 (d) 根拠・出典が空・「未記入」は失敗。
- **宣言の種類 ②（仕様が実装固有・条件つきと定めた領域）**: 別の表（`<!-- iface-diff-spec-delegated:begin -->`〜`end`。列: ID・IF 名・仕様の委任の根拠）で宣言する。根拠の書き方は 2 通りで、**どちらを使うかは ID ごとに機械の対応表 `scripts\iface\_delegation-rules.ps1` が決める**（宣言の自己申告を信じない）:
  - 表の行: `<章>.md §<節>「<部品>」「<第 2 列の原文の一部>」`（例 `platform.md §1「自己検査」「実装が持つ検査と撮影の道具」`）
  - 文: `<章>.md §<節>「<仕様の原文>」`（例 `terminal.md §2.7「シグナルの仕組みが無い OS では、この行は出ない」`）
  `iface-diff.ps1` が機械で確かめる: ⑴ 対応表に ID の規則が在る（無ければ「対応表に無い」で失敗。規則の無い宣言は委任でない） ⑵ 章・節が規則と同じで `docs\spec\<章>.md` のその節の見出しが在る ⑶ 引いた表の行（第 1 列が部品名と一致し、見出し行でない）か原文がその節に実在する ⑷ その行・原文が規則の語（ID の範囲。例: 検査と撮影の道具・OS の連携機能・導入の手順・シグナルの仕組みが無い OS では、この行は出ない）を言っている。どれかが外れれば失敗（「仕様の委任の根拠が検証できない」）。差が実在しない古い宣言も失敗。結果では「仕様が実装固有と定めた領域」として①と別の件数で数える。新しい委任を足すときは対応表にも規則を足す。
- **種類 ①（OS の性能を生かす差）として宣言してよいのは、OS の性能を最大限生かすための差だけ**（大原則 1・4）。利用者が決めた違いは「決定」として出典に W-n を書く。実装の都合・未実装・移植の手間は根拠にならない（バグ）。
- 宣言は nem.win の `docs\osdepend\` だけを読む。

## 4. 運用

- `scripts\iface-diff.ps1`（入口）。`-Family`・`-Static`（実機を起こさない速い版）・`-Json`・`-Out <md>`・`-List`。regress は `-Static` 相当の速い版、フルの回は実機つき。基線は作らず「未宣言＝失敗」。
- 検査自体の変異試験（宣言の欠落・古い宣言・根拠なしを検出すること）は `tests\iface-diff\run.ps1`。
- 結果は `docs\spec-audit\iface-diff-<日付>.md`（`-Out`）。差ごとに GitHub issue（公開リポジトリ。個人情報・攻撃手順を書かない）を重複を確かめて起票し、種類ごとに 1 本にまとめてよい。
