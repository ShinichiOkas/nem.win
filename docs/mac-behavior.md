# nem.mac の振る舞い（ソースから読んだ事実・2026-11-30）

読んだ物: `external/nem.mac/Sources`（NemScript/Scripting.swift、nem/FrameView.swift・AppDelegate.swift・Preview.swift、NemCore/Highlight.swift・Modes.swift・Completion.swift・Window.swift・Value.swift・Builtins.swift・CommandSystem.swift、NemAssist/Agent.swift）と nem-spec/Conformance.swift・nem-selftest/main.swift。どう動くかを知るためで、作りを写すためではない（nem.win の構造は architecture-win.md）。行番号は external/nem.mac の今の版。

## 結論

- **分かったこと:** JS の場（素の JSContext 1 つ・ブラウザの名前は無い）、評価の仕方、誤りの文言と形、値の変換、呼ばれる順（全部 UI の主スレッド・同期）、顔の既定と色の解決（16 色の表・明暗の規則まで）、色付けの重ね方、モードライン・ミニバッファ・補完・エコーの文字列の正確な形、カーソル・領域・isearch の出し方、プレビューの窓の扱い、AI のコマンドの有無。**画面の「どの文字が・どの行に・どの顔と色の規則で出るか」はソースから期待値を決められる**（中核の純粋な論理と FrameView の定数）。**横の位置（x）は決められない**: 普通のバッファは格子でなく CoreText の字形の幅で置く（下の §4）。
- **ソースでも分からないこと:** ① OS の描画に依るもの（システムの色〈textColor・systemBlue・linkColor・利用者が選ぶアクセント色〉の実際の値、SF Mono の寸法、全角・絵文字・結合文字・タブの x 位置〈CoreText の字形の幅で決まる〉、窓の画素の大きさから決まる見える行数・桁数）。② JavaScriptCore の作りに依るもの（入れ子の中でマイクロタスクが流れない、JS の値 → Swift の型の橋の端の値）。②はソースに無く、JSC の作りからの見立てで、Mac で測ってはいない。
- **nem.mac にコードの変更は要らない。** 残るのは②を測る台本 1 本（データ。`eval-expression` で文字列を返させ `current-message` を読む）を nem.mac に足して記録することだけ（../external/nem.mac/docs/spec/conformance-js-engine.md）。

## 1. JS の実行の場

| 問い | 答え | 根拠 | nem.win で要ること |
|---|---|---|---|
| 文脈 | `JSContext()` を 1 つ（name "nem"）。エディタ全体で同じ realm・同じ大域 | Scripting.swift:52-53 | 1 つの realm |
| 大域にある物 | ECMAScript の組み込み＋`nem`・`ne`（同じ物）・`var console = {log, error}`（エンジンの console を上書き）。`nem.platform` は書き換え・消せない値 | :440-448 | — |
| 無い物 | `window`・`document`・`location`・`name`・`top`・`self`・`setTimeout`（大域）。素の JSContext なので Web の名前は 1 つも無い | :52（WebKit を使わない） | WebView2 の頁の大域に残る名前を利用者の JS から見えなくする（B8） |
| ファイルの評価 | ファイル全体を文字列で読み `evaluateScript(src, withSourceURL: ファイルの URL)`。classic script・同じ大域 | :60-65・:89-92 | 同じ。sourceURL はファイルのパス |
| 2 度目の読み込み | 同じ大域にもう一度評価するだけ。`load-file` は先に**全部のタイマーを止める**（起動時の読み込みは止めない）。トップレベルの `let`/`const` は 2 度目に SyntaxError（言語の規則） | :63・:65 | 同じ |
| load-file の誤り | `JS error（N 行目）: <例外の文字列>`。N は例外の **`line` プロパティ**（JSC の Error が持つ。stack は読まない）。文字列を throw した等で line が無ければ行は付かない。成功は `Loaded <~ 付きのパス>`、戻り値 `"ok"` | :66-69、CommandSystem.swift:253-265 | V8 の Error に `line` は無いので、行は WebView2 の例外の詳細か stack から取る |
| 起動時の誤り | `<ファイル名>: <例外>` を貯め、最後に `JS の読み込みで誤り: a / b` を 1 つのエコーにまとめる（知らせは `／` でつなぐ） | :93-119 | 同じ |
| eval-expression | `evaluateScript(src)`（sourceURL なし）。結果は `toString()`、undefined は `"undefined"`、例外は `JS error: <例外>`。結果をエコーにも出して文字列で返す | :76-85、Builtins.swift:570-575 | 同じ |

## 2. 呼ばれる時機と順序

| 問い | 答え | 根拠 |
|---|---|---|
| スレッド | JS は全部 UI の主スレッド。タイマーは `DispatchQueue.main.asyncAfter`（ms は 0 未満を 0） | Scripting.swift:384-399 |
| 入れ子 | JS → nem.* → コマンド → JS は同じスタックの直の呼び出し（待ちも往復も無い） | :197-219・:423-437 |
| フック | 足した順に同期で走る。同じ id は消してから末尾に足す（読み直すと順が後ろへ動く）。失敗したフックは**外され**、エコー `<フック> のフック <id> を外しました: <文言>`。モードを決めると親 → 子の `<モード>-hook` → `after-change-major-mode-hook`。ファイルを開くと 窓に出す → モード（とそのフック）→ `find-file-hook`。既に開いているファイルは窓に出すだけでフックは走らない | Modes.swift:220-234・:120-143、Editor.swift:265-284 |
| タイマー 1 本 | コールバック → （呼び出しが戻るときにマイクロタスク）→ 例外ならエコー `JS error（setTimeout）: …`、Promise の失敗なら `JS error（async）: …` → 描き直し | :387-395 |
| マイクロタスク | ソースは自分で流さない。JSC が**一番外の API 呼び出しから戻るとき**に流す。入れ子の中（JS から呼ばれた nem.call の中の JS）では外の JS が走っているので流れない（JSC の作り・見立て） | ソースに drain の呼び出しが無い |
| async のコマンドの失敗 | `catch` を付けて戻る前に失敗していればコマンドの誤り `JS error（async）: <理由>`、後ならエコー `JS error（async）: …`。外から呼ぶ（call-command）と即時の失敗は誤りになる（selftest :1785）。**入れ子の中では上の理由で「戻る前」に入らず、null を返して後でエコーに出る見込み**（selftest に無い・未測定） | :150-164・:430-433 |
| 例外とエコー | JS の外へ出た例外は**どの深さでも** exceptionHandler がエコーに `JS error: …` を出す。入れ子の内側の失敗を外の JS が catch しても、エコーには残る | :54-57 |

nem.win で要ること: 中核の 1 本のスレッドで同じ順に呼ぶ。マイクロタスクは「一番外の呼び出しが戻るとき」に流し、入れ子の中では流さない（mac の見立てに合わせる。台本で確かめるまでは B4 のまま）。エコーへの `JS error: …` は入れ子の各段で出す。

## 3. 値の変換と誤り

| 向き | 規則 | 根拠 |
|---|---|---|
| nem → JS | null → null、真偽・整数・文字列はそのまま、list → 配列、object → オブジェクト | Value.swift:27-36 |
| JS → nem（nem.call の引数） | undefined・null は引数なし。配列や非オブジェクトは誤り `<名前>: 引数はオブジェクトで渡す`。小数は誤り `<名前>: 引数 <道> の 1.5（数は整数だけ）`、使えない型は `… の値（<型>）は使えません` | Scripting.swift:197-210・:167-181 |
| JS → nem（defineCommand の戻り値） | undefined・null・**変換できない値（小数など）は黙って null** | :434-435 |
| 誤りの形 | nem の誤りは `new Error(<nem の文言>)` として投げる。`String(e)` は `Error: <文言>`。入れ子の JS コマンドの失敗は文言が `JS error: Error: boom` になり、外では `Error: JS error: Error: boom` | :211-218・:140-148 |
| 型付きの引数（message の文字列・gotoChar の整数など） | JSC の橋が変換する（ソースの外。数でない値の整数化など端の値は未確認） | :190-195 |
| setOption の値 | 変換できない値は null にしてから型を検査する | :248-251 |

nem.win で要ること: 包みの JS で同じ向きを作る（nem.call の引数の小数は誤り、defineCommand の戻り値・setOption の値の小数は黙って null）。型付きの引数の端の値は Mac の台本で記録してから合わせる。

## 4. 画面の見た目

**ソースから期待値を決められる物**（中核の論理と FrameView の定数）:

| 所 | 決まり | 根拠 |
|---|---|---|
| 顔の既定 | comment=8 斜体、string=2、keyword=5、type=6、constant・number=3、function-name・variable=4、preprocessor・error=1、builtin=6、warning=3、error-location=4 下線。文章の顔は named（secondary・tertiary・pink＋code-bg・link 下線・blue/purple/teal/indigo の太字の見出し・quote-bg など） | Highlight.swift:99-122 |
| 色の解決 | default → 文字色。indexed 0〜15 は固定の表（:508-513）。ただし 0・7・15 は明暗で切り替え（暗: 0.35 灰・0.80 灰・白、明: 黒・0.45 灰・0.25 灰）。太字かつ 0〜7 は +8（明るい側）。16〜231 は 6×6×6（0 か 55+40x）、232〜255 は灰（8+10n）。`#rrggbb` は sRGB。inverse は前景と背景を入れ替え、dim は不透明度 0.6 | FrameView.swift:538-565・:234-237 |
| 色付けの範囲 | 見えている最後の行まで行ごとに（jit-lock）。コードブロックの中は言語のモードの規則で付け、背景は code-block の bg、内の前景が無い所は顔の fg（`overlay`）。囲いの行は fenceFace＋背景 | Highlight.swift:151-216・:276-286 |
| 1 行の中の重なり | まず左から 1 回: ブロックコメント → 行コメント → 文字列 → 数 → 語（keywords）。ここで塗った字は「済み」。次に正規表現の patterns を宣言の順に当て、済みでない字だけ塗る（後の pattern が前を上書き。`exclusivePatterns` なら先に塗った pattern が勝つ） | Highlight.swift:288-355 |
| 背景の重ね順 | 色付けの bg → 領域 → isearch の一致（後が上） | FrameView.swift:143・:254 |
| 領域 | 選んでいる窓だけ、マークが active のとき。色はシステムの選択色 | :127-131・:84 |
| isearch | 選んでいる窓の**今の一致 1 つだけ**（他の一致は塗らない）。黄 55% | :132・:85 |
| カーソル | 選んでいる窓（今のフレーム）は塗りの箱＋下の字は白、他は枠だけ。幅は字形 1 つ（タブなら 1 字幅）。色はアクセント色 | :150-156・:276-326 |
| 行・桁 | 折り返さない（はみ出しは切る）。横のスクロールも無い。点が見えなくなったら点の行を中央に（recenter と同じ） | Window.swift:48-61、FrameView.swift:125 |
| モードライン | `" " + 文字コード(U/S) + 改行(:/\) + 印 + "  " + 名前 + "    " + 位置 + "  L" + 行 + "  C" + 桁 + "    (" + モード名 + ")"`。印は `--`/`**`、読み取り専用は `%%`/`%*`（端末は除く）。位置は All（全部見える）/Top/Bot/`n%`（n = 先頭行×100 / (行数−見える行数)）。桁は行頭からの**書記素の数**（タブも 1）。モード名は lighter＋接尾辞＋マイナーの lighter（空白区切り）＋記録中 ` Def`、端末は `Term:char`/`Term:copy`/`Term:exited` | FrameView.swift:160-188、Modes.swift:197-202、Buffer.swift:335 |
| モードラインの見た目 | 選んでいる窓は太め（semibold）・文字色、他は副の文字色。背景は文字色の 20%／7% | :86-88・:175-178 |
| ミニバッファ | `プロンプト + 入力（秘密は •）+ 知らせ`。プロンプトは青。知らせは ` [No match]`・` [Sole completion]`・` [Complete, but not unique]`・` [No completions]` | :190-207、Completion.swift:140-166 |
| 補完 | `*Completions*` という普通のバッファ（completion-list-mode・読み取り専用）に `N possible completions:` と、幅 = 最長＋2 で最大 4 列（窓の桁数で減る）。窓が 1 つなら上下に分けて出す | Completion.swift:175-212 |
| エコー | 最後の message 1 つ。今のフレームの下の行に出す（そのフレームがミニバッファを出している間は出さない） | :194-206、Editor.swift:343 |
| フォント・行 | 既定は等幅のシステムフォント（SF Mono）13pt、`font-size`・`font-family` で変わる。行の高さ = ceil(ascent+descent+leading)+2、モードライン = 行+4、ミニバッファ = 行+6、左の余白 4 | :25-53・:92・:115 |

**ソースから決められない物（OS の描画）:** システムの色の実際の値（文字色・背景・選択色・アクセント・systemBlue などの named）、SF Mono の寸法（行の高さ・"M" の幅）、**普通のバッファの全角・絵文字・結合文字・タブの x 位置**（CoreText の字形の幅で置く。格子ではない。2 桁固定の格子は端末のバッファだけ :282-292）、窓の画素から決まる見える行数・桁数（補完の列数もこれで変わる）、IME の未確定の描き方。

nem.win で要ること: 比べる単位は「行ごとの文字列と、書記素の位置の区間ごとの顔の名前」（桁ではない）・モードラインとミニバッファとエコーの文字列・カーソルの書記素の位置・`*Completions*` の中身。どれも中核の値で、文字・位置は今の口（buffer-lines・current-message・point など）で mac から記録でき、顔の区間（mac に読む口は無い）は上の規則から期待値を決める。色は顔 → 規則（上の表）までを揃え、named とシステムの色は Windows の相当の色を選ぶ（固有）。

## 5. プレビュー

| 問い | 答え（Preview.swift・AppDelegate.swift:54-61・:227-233） |
|---|---|
| 窓 | 別の NSWindow（タイトル `Preview: <バッファ名>`）。大きさは本体の窓と同じ（無ければ 800×700）、本体の右 8pt に置き、前に出すだけ。同じバッファでもう一度呼ぶと前に出して作り直す。バッファを閉じると窓も閉じる |
| 表示 | WKWebView（既定の設定）に `loadHTMLString(html, baseURL: <バッファの既定のディレクトリ>/)`。**nem は CSS を足さない**（HTML は markdown.js の preview の返す物そのまま） |
| 暗い表示 | nem は何もしない。WebKit がアプリの外観に従い、markdown.js の `prefers-color-scheme` が効く |
| 更新 | 描き直しのたびに changeTick を見て、変わっていれば 0.25 秒待って作り直す（打っている間は待ちが延びる）。読み直しの前に `window.scrollY` を取り、読み込みの後に戻す |
| リンク | 押したリンクは既定のブラウザで開き、プレビューは移らない |
| 誤り | `<pre>文言</pre>`（**エスケープしない**）。preview が無いモードは `<p>このモードにはプレビューがありません</p>` |

nem.win で要ること: WebView2 を別の窓に置き、同じ HTML を `NavigateToString` 相当で出す（baseURL の代わりにバッファのディレクトリを相対の起点にする仕掛けが要る）。明暗は WebView2 の PreferredColorScheme を nem の明暗に合わせる。0.25 秒の待ち・位置の保持・リンクを外のブラウザへ、は同じにする。

## 6. AI（このソースの事実）

- `siri`（Builtins.swift:606、提供元 apple・領域を応答で置き換える）と `llm`（:609）は中核のコマンド。口が無いと `未実装: siri`／`未実装: llm`（Commands.swift:77）。
- `ai`・`ai-stop` は NemAssist（Agent.swift:237・:254）。`ai` は対話では `AI task: ` を尋ねる（:244）。
- メニュー（AppDelegate.swift:343-371）にも既定のキー（Commands.swift）にも、`ai`・`llm`・`siri` は無い。M-x だけ。SurvivalCard.swift:70 と README・spec ai.md §4.1 に `siri` が載る。

nem.win で要ること: `siri`・`llm`・`ai`・`ai-stop` の 4 つの名前を登録簿に置く（spec ai.md の W-18 は未決のまま。端末内の AI が無ければ同じ形の誤りで返す）。

## 仕様（docs/spec）との食い違い・抜け（README:30 により、ソースが正）

1. js-api §1.3 は「nem から JS への 1 回の呼び出しが戻る前にマイクロタスクを流し切る」を必須とするが、入れ子の中（JS から呼んだ nem.call の中の JS）では流れない（JSC は一番外で流す）。入れ子の中の async のコマンドの即時の失敗は誤りにならず、後でエコーに出る見込み。**未測定**なので Mac で台本を 1 本記録して確かめる（../external/nem.mac/docs/spec/conformance-js-engine.md）。また「入口は次の 6 つ」に 5 つしか挙げていない。
2. js-api §2.2 に、入れ子の内側の例外が外で catch されてもエコーに `JS error: …` が残ることが無い。
3. モードラインの文字の全体の形（空白の数・`L`・`C`・位置の規則）は spec に無い（印・文字コード・lighter の部分だけ）。上の §4 がソースの形。
4. defineCommand の戻り値の小数が黙って null になることは spec に無い。

（2026-12-03 に `proposal-<主題>.md` を `spec-<主題>.md` に改めた。この文書の中の旧いファイル名は新しい名前に直した。文の中身は変えていない。）
