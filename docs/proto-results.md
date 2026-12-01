# 段 1 の試作の結果（2026-11-30）

> **`proto/` は 2026-12-02 に削除した**（利用者の指示）。試作のコードは git の履歴にある（削除の直前の版: `git show c87cbb4` の時点の `proto/`）。この文書と、コードのコメントの `proto/…` はその版を指す。

試作は `proto/`（ブランチ rewrite）。今の src を土台にしない 1 本の exe（C++20・MSVC・x64・CMake、外部の依存なし、WebView2 SDK 1.0.4370.26）。作り: UI スレッド（表示しない窓・WebView2・内側のメッセージの輪なし）、中核のスレッド（事象の列を 1 つずつ処理するアクター。JS の答えは `WaitForSingleObject` で待つ）、JS → 中核は `hostObjects.sync` の 1 つの口、入れ子は答え `C<関数>\x1f<引数>` の折り返し、入口の終わりは MessageChannel の 1 手（マイクロタスクを流し切った後）。試験の手順は JS（`proto/t-*.js`）が積み、中核が流す。窓の応答は、別スレッドが 1 ms ごとに自分の窓へ PostMessage した札の遅れの最大で測った。

比べる基準（JavaScriptCore の側）: nem.mac は素の `JSContext()`（`external/nem.mac/Sources/NemScript/Scripting.swift:52`）で、ファイルは `evaluateScript`（:65・:92）＝ classic script、`console` は :448 で置き換える。素の大域には `window`・`document`・`location`・`top`・`chrome` が無い。B8 の期待値は「素の大域での ECMAScript の意味」（JavaScriptCore はこの PC で測れない）。

## 第 2 回: worker の場（本命・`proto.exe <test> --worker`）

作り: 頁は `https://nem.invalid/`（WebResourceRequested が COOP/COEP つきで返す・cross-origin isolated）で、利用者の JS を走らせず取り次ぐだけ（`proto/relay.js`）。利用者の JS は専用の worker（`proto/worker.js`・`https://nem.invalid/worker.js`）の大域で、ファイルは `importScripts(blob)`＝ classic script。JS → 中核は、worker が要求を頁へ postMessage して SharedArrayBuffer の札を Atomics.wait で待つ（**待つのは worker だけ**）。頁は `chrome.webview.postMessage` で UI へ渡し、**UI は中核を待たずに列へ積む**。中核の答えは UI が `PostWebMessageAsString` で頁へ返し、頁が SharedArrayBuffer に書いて Atomics.notify で worker を起こす。入口（中核 → JS）は頁経由で worker へ postMessage、終わりは worker の MessageChannel の 1 手。入れ子は前と同じ折り返し。試験は `proto/t-w.js`・`t-w2.js`・`t-w3.js`。

| # | 判定 | 数値・事実（worker の場） |
|---|---|---|
| B8 | **合格** | 起動の包みが消した後の worker の大域で、自分の名前 351 個は全部消せ、候補 320 個（自分＋鎖）すべてで 3 つの形が素の大域と同じ（違う名前 0） |
| B1 | **合格** | 1 万回の nem.* の入口: 打鍵 50 個は入口の後に key0〜key49 の順、タイマーは入口の後、マイクロタスクは入口の中（seq は頁と同じ）。窓の遅れの最大 0.97 ms、UI が待った時間 0。**中核の処理が 1 秒かかる nem.* の間も窓の遅れの最大 0.18 ms**（頁の作りでは 100 ms の処理で UI が 101 ms 止まった。直った）。中核が JS を待っていない時に worker の非同期の源（MessageChannel）から来た nem.* も列で順に処理され、その中の JS を要する呼び出し（indent-for-tab-command → cIndent）も折り返しで通った。知らない URL（favicon など）の WebResourceRequested は中核を待たずに 404 を返すように直した（第 2 回の最初の測りでは中核を待っていた） |
| B2 | **一部合格（2 つ外れ）** | 同期の呼び出し n=3000 p50 0.165・p95 0.215 ms（**条件 ≤ 0.2 ms を外れる**）。入口 n=1000 p50 0.212・p95 0.310 ms（≤ 1 ms 合格）。無改変の cIndent を indent-for-tab-command で 1 回（JS → nem.call → JS の cIndent。中で getOption 2・lineText 3〜5）p50 1.215・p95 1.505 ms（1 打が 1 コマに入る）。markdown.js:355-361 と同じ呼び方（1 行ごとに lineCount と lineText）の見出し探し 1 万行は **3,373 ms**（**1 秒を超える・外れ**。結果は同じで待ちが mac と違う。mac は同じプロセスの中の呼び出し） |
| B3 | **合格（ソースから導いた期待値で）** | 無改変の c-family.js の c-insert-block: 固まらない・nem.* の順は頁と同じ・窓の遅れの最大 0.09 ms、本文 `"int main(){\n    \n}"`・point 16 は、nem.mac のソースから導いた値と一致（nem.insert → insertText → self-insert-command で `}` が electric〈Scripting.swift:191・Editor.swift:461-498・Builtins.swift:192-202〉、newline の後の字下げ〈Builtins.swift:207-214〉、字下げは空白に書き換えポイントを字下げの後ろへ〈Modes.swift:247-273〉、previous-line は桁 1 を保つ〈Commands.swift:6-19〉。mac での実行の記録ではない）。findFile → prog-mode-hook → c-mode-hook（中で indent-for-tab-command → JS の cIndent。中核 → JS → 中核 → JS の 2 段）→ after-change-major-mode-hook → find-file-hook の順で通り、窓の遅れ 0.017 ms。c-mode のまま c-family.js を読み直すと、読み込みの中の defineMajorMode から当て直しとフックが入れ子で走る（遅れ 0.044 ms）。無改変の markdown.js の preview（中核 → JS）の中の nem.highlight（markdown.js:119）が通り、HTML 2,669 字・1.29 ms |
| B4 | **合格** | タイマーの await 5 回 → 描き直し、戻る時点で失敗は `JS error（async）: Error: boom`。入れ子の中の async のコマンドは null を返し、失敗は後でエコー `JS error（async）: Error: inner-boom`（docs/mac-behavior.md:33 の nem.mac の見立てと同じ形にした。mac は未測定） |
| B5 | **合格（確かめた範囲）** | トップレベルの let が後のファイルから見える、2 度目の const は SyntaxError、nem.* の誤り `Error: forward-char: 引数 count の 1.5（数は整数だけ）`、入れ子の JS コマンドの誤りは外で `Error: JS error: Error: boom`（mac-behavior.md:45 と同じ）。実行時の誤りの行は stack の `blob:…:3:7` から取れる。**構文の誤りの行は importScripts の例外に無い**ので、同じ文字列の末尾に決して構文が通らない 1 行（`@@@`）を足して頁の script 要素で構文だけ見ると、window の error の lineno で取れた（3 行目）。末尾の行で止まったら構文の誤りではない（2 度目の const など）として行を出さない。`const __cc = 2; globalThis.__leak = 1` で頁に何も走らないこと（leak=undefined）を確かめた。値の変換は nem.mac の Scripting.unconvertible（Scripting.swift:166-181・197-208）と同じ文言を包みで作り、`count の 1.5`・`count の nan`・`count の inf`・`a.b[1] の 2.5`・`引数はオブジェクトで渡す` が出る（nan・inf は NSNumber の書き方の見立て。mac で未測定）。台本 18 の全段は未実行。文言の後ろに `Failed to execute 'importScripts' on 'WorkerGlobalScope': ` が付く（§2.2 で後ろは固有。取り除くのは nem.win の側） |
| B6 | **一部合格** | 中核のスレッドを最初に起こし、装置を裏のスレッドで作った。**打鍵の受け付け: 合格**（起動直後に送った打鍵を中核が 32.4 ms で受けた・≤ 300 ms）。**最初の描画: 未確認**（表示しない窓に GDI のクラスの背景色を塗る処理は 21.7 ms に済むが、画面に出た時刻ではない。しかも試作は GDI で塗るために `WS_EX_NOREDIRECTIONBITMAP` を外しており、設計の Shell〈DirectComposition だけ〉と違う）。flip model の最初の 1 コマは 283 ms（装置の作成 248 ms は裏に出しても縮まない）。頁＋worker の準備 572 ms（それまでの打鍵は中核の列に残る） |
| B7 | **実機 2 回目: 画面は PASS、記録では不合格**（取り出してから後で TSF へ渡す方式は、離したキーが通らない）。1 回目は FAIL（手順 ③） | 下の「B7」。記録は `docs/proto-logs/b7-real-ime-1.log`・`b7-real-ime-2.log` |

調べ: WebView2 の `CreateSharedBuffer`（ICoreWebView2Environment12）＋`PostSharedBufferToScript` は、頁では普通の `ArrayBuffer`（SharedArrayBuffer ではない）として届き、worker へは写しになる。Atomics.wait に使えないので、中核と worker が直接共有する口にはならない（今の作りは頁が取り次ぐ）。

### B7（IME の保留）
- **(a) は安全の規則の中で組めない（この PC で確かめた）**: `SystemParametersInfo(SPI_GETTHREADLOCALINPUTSETTINGS)` を読むだけで調べると 0（「アプリ ウィンドウごとに異なる入力方式を設定する」が切）。入力方式は全部の窓で共有なので、試作が自分のスレッドで日本語 IME を入れると利用者の入力の状態を変える。前面を取らずに TSF がキーを受けるかも未確認。
- **(b) の proto-ime.exe を作った（第 3 回・`proto/ime.cpp`・判定は利用者の 1 分の打鍵待ち）**: 中核は別スレッドで 1 件 500 ms 遅らせる。打鍵の取り口は 2 層（スレッドの WH_KEYBOARD フックで IME より先に取って捨てる／`ITfConfigureSystemKeystrokeFeed::DisableSystemKeystrokeFeed` の後のメッセージループ。`--loop-only` でフックを外す）。中核に未処理の入力がある間は保留し、追いついたら前置きの途中・C-u の途中の数字は英字配列（スキャンコードの表。`LoadKeyboardLayout` は使わない）で中核へ、それ以外は `ITfKeystrokeMgr::TestKeyDown／KeyDown`（保留した時の Ctrl・Shift の状態をスレッドのキーの状態に入れて渡す）で IME へ。修飾・IME の切り替えのキー・Alt つきは保留も横取りもしない。窓が手順 ①〜④（にほんご 確定 → C-x b → C-u 4 a Enter → C-x b の直後に にほん 確定）を中核の処理の順で突き合わせ、PASS／FAIL（手順と期待と実際の 1 行）／未判定（保留が起きなかった）を出す。記録は `%TEMP%\nem-proto-ime.log`。
  - 自分で確かめた範囲: ビルド（MSVC・x64・静的 CRT・依存は OS の DLL だけ）。`--selftest`（窓を出さず、フックも KeyDown も使わず、偽の IME）で保留・振り分け・判定の論理が PASS、`--selftest-nohold`（保留を外す）が「C-x の後の b が IME の未確定に入った」で FAIL。TSF の立ち上げ（ThreadMgr の Activate・DisableSystemKeystrokeFeed・CreateContext・AssociateFocus・ITfKeystrokeMgr）はどれも S_OK。描画は画面の外に前面も入力も取らずに出して撮った。
  - 未確認: 本物の日本語 IME の経路全部（フックが IME より先か〈記録の `VK_PROCESSKEY` の数〉・保留した打鍵を後で KeyDown で渡して合成になるか・確定が text store に来るか）。IME の開閉の区画は前面でない窓からは読めなかった（窓に「読めない」と出る）。
- **実機 1 回目: FAIL（手順 ③: 期待 確定〈日本語・4 回〉、実際 キー a〈IME が食べず〉）。原因は未確定。** 記録は `docs/proto-logs/b7-real-ime-1.log`（利用者が打った列。`VK_PROCESSKEY` は 0）。記録から分かった事実:
  - 通った物: 保留していない打鍵の変換と確定（「日本語」「日本」）、Ctrl のキー、保留していない英字の迂回。
  - 保留してから IME へ渡した打鍵は 1 つも `eaten=1` にならなかった（COMMIT はすべて「保留から IME へ渡した打鍵 0」）。
  - 放す時点で次の打鍵がまだ押されたまま（down だけ保留。記録の 106・134・196・373 行）の 4 回は、すべて、直前の打鍵の **KeyUp** の呼び出しの中で次の打鍵の字の未確定が始まった（その KeyUp が `eaten=1`。111・138・200・377 行）。続く KeyDown の再生は `eaten=0` で中核にも届き、同じ打鍵が IME と中核の 2 か所に入った（「b日本」「ｂ日本」が確定した）。
  - 次の打鍵の up も保留済み（274・282・298 行）の回は、未確定は始まらず、英字の迂回は通ったが、IME 行きの a は `eaten=0` で中核へ ASCII で届いた。
  - MATCH 0〜4 は保留の合格の証拠ではない（b と 4 は中核の返事の後に打たれ、保留されていない）。
  - 仮説（未検証）: 再生のときに Ctrl・Shift だけを記録の値に差し替え、ほかのキーの押下は放す時点のスレッドの状態のままだった。まだ押されている次のキーが押下に見え（未確定が勝手に始まる）、もう離したキーは離れて見える（KeyDown を食べない）なら全部と合う。
- **直し（第 4 回・実機 2 回目待ち）**: 打鍵を受けた時点の 256 バイトのキーボードの状態を打鍵ごとに記録し、TSF へ渡すとき（再生も即時も）は丸ごと使う。その打鍵自身のキーのビットは down／up に合わせて立てる／落とす（トグルの下位ビットは読んだまま）。down を TSF に渡していない打鍵（英字で迂回・Ctrl で中核へ）の up は TSF に渡さない（1 回目は `4` の down を中核へ渡したのに up を TSF に渡し、その KeyUp の中で「あ」が始まった）。TSF へ渡すたびに「渡す押下・差し替え前の押下・物理（GetAsyncKeyState）」の一覧を 1 行で記録する（IME が物理の状態を見ているなら、2 回目の記録で分かる）。記録は窓を開いたままでも読めるように開き、前の記録は時刻つきの名前に退避する。
- **実機 2 回目: 画面は PASS、記録では不合格（取り出してから後で TSF へ渡す方式は、離したキーが通らない）。** 記録は `docs/proto-logs/b7-real-ime-2.log`。
  - 保留から TSF へ渡した KeyDown は 10 打（134・161・173・184・193・207・216・225・307・428 行の RELEASE）。正しく食べられたのは 428 行の a の 1 打だけで、渡す時点で物理（GetAsyncKeyState）でもまだ押されていた（物理=[41]・保留 80 ms）。173 は食べられたが、未確定に出たのは渡した i ではなく、その時に物理で押していた n。残りの 8 打は、渡したキーが物理ではもう離されていて、`eaten=0` で中核へ ASCII で届き、nihon が崩れた。lParam は食べられた打鍵と同じ形（例 134 と 428 は同じ `001E0001`）。「渡した状態と物理の両方で押されているキーにだけ IME が反応する」とすれば 10 打すべてと合うが、仕組みは未確認。
  - 画面の PASS は判定の穴だった。合格した回で、IME 行きの保留は a の 1 打だけ。④ の nihon は中核の返事の約 1.4 秒後に打たれていて、保留されていない。1 回目の打ち始めは 3 の打ち間違いで FAIL に固定され、後の崩れが画面に出なかった。
- **直し（第 5 回・実機 3 回目待ち）**: 方式を替えた。中核の待ちの間は、キーのメッセージ（WM_KEYFIRST〜WM_KEYLAST）を取り出さずにキューに残す（PeekMessage の範囲を分けた 1 つのループ。待ちの間は MsgWaitForMultipleObjectsEx の起床の条件から QS_KEY を外す）。中核が追いついたら 1 打ずつ取り出し、その時点で英字の迂回か IME かを決める。中核へ何か送ったら、返事まで次を取り出さない。キーボードの状態はスレッドの自然な状態のまま（SetKeyboardState は使わない）。IME へ渡す方法は 2 通りを F6 で切り替える: **自然**（既定。システムの打鍵の供給を有効のまま TSF に処理させ、英字の迂回だけをスレッドの WH_KEYBOARD フックで IME より先に抜く）／**渡す**（DisableSystemKeystrokeFeed し、ITfKeystrokeMgr で渡す）。中核の遅れは 1500 ms。判定は、④ の nihon が保留されたこと（保留 2 打以上・離した後に取り出したもの 1 打以上）と、それが 1 つの未確定から日本語で確定したことを合格に要る条件にした。IME 行きの打鍵が中核へ届いたら FAIL、期待と違うキーは「打ち間違い」とする。
  - 自分で確かめた範囲: ビルドと `--selftest`。偽の IME と「渡す」方式で、自分の窓（非表示）へ置いたキーのメッセージを同じループで取り出す。保留 15 打で PASS し、④ は IME へ 7 打・保留 7 打・離した後に取り出し 7 打（5 打続けて保留する筋と、離した後に取り出す筋を含む）。`--selftest-nohold` は FAIL。**偽の IME で通っても本物の IME の証拠にはならない。**「自然」の方式はシステムの供給を通るので、自己検査では確かめられない。

## 賭けごとの結果（第 1 回: 頁の realm）

| # | 判定 | 数値・事実 | 未確認 |
|---|---|---|---|
| B1 | 合格（頁） | 1 万回の nem.* の入口: 打鍵 50 個は入口の後に key0〜key49 の順、タイマーは入口の後で走り描き直し、マイクロタスクは入口の中。窓の遅れの最大 1.75 ms、UI がホスト呼び出しで待った最大 0.146 ms。worker からの非同期の nem.* も固まらずに処理 | — |
| B1 の事実 | — | 中核の処理が 100 ms の nem.* を 1 回呼ぶと、UI も 101 ms 止まる（UI が Invoke の中で答えを待つ作り）。中核の処理の本体が 1 コマを超える nem.* は窓を止める | — |
| B2 | 一部合格 | 細かい時計（cross-origin isolated の頁・`--https`）で: 入口（中核 → UI → V8 → UI → 中核）n=1000 p50 0.294・p95 0.404・p99 0.569 ms、同期の呼び出し n=3000 p50 0.135・p95 0.185 ms（≤ 0.2 ms 合格）。窓の遅れの最大 0.40 ms。粗い時計（NavigateToString の頁・0.1 ms 刻み）では入口 p95 0.551・同期 p95 0.200 | cIndent 1 回、markdown の見出し探し 1 万行 |
| B3 | 一部合格 | 無改変の c-family.js を ExecuteScript で読み、`int main()` の行末で c-insert-block: 固まらない。nem.* の順は insert { → newline → indent(1)〈getOption・lineText…〉→ newline → indent(2) → insert } → indent(2)（electric）→ indent-for-tab-command → indent(2) → previous-line → indent-for-tab-command → indent(1)。窓の遅れの最大 1.27 ms。本文 `"int main(){\n    \n}"`・point 16 | 本文と順の nem.mac との照合（仮の Editor の newline・字下げは仮。mac の記録なし）、findFile とフック、c-mode のまま load-file し直し、preview の highlight、入れ子の途中の B1 の ①〜③ |
| B4 | 合格（入れ子でない） | タイマーの async 関数: `timer-begin → await-done → timer-end → redraw`。戻る時点で失敗: `JS error（async）: Error: boom` | 入れ子の中の async、hanoi そのもの |
| B5 | 合格（確かめた範囲） | `let __lx = 1` の後の script で `__lx + 1` = 2、2 度目の `const` は `SyntaxError: Identifier '__cc' has already been declared`、3 行目の throw は line 3、nem.* の誤りは `Error: forward-char: 引数 count の 1.5（数は整数だけ）` | NaN・Infinity の変換、台本 18 の全段、load-file の `JS error（N 行目）` の文言 |
| B6 | 不合格（この測り方で） | 試作は装置を UI スレッドで同期に作った（設計の「裏で並べて始める」形ではない）。窓 18〜38 ms、D3D11＋flip model＋DirectComposition＋D2D の装置の作成 239〜256 ms、最初の 1 コマ 270〜289 ms（条件 ≤ 100 ms）。WebView2 の環境 6 ms、頁と包みの準備 346〜412 ms | 装置の作成を別スレッドで並べる形、打鍵の受け付けの時刻（試作は中核を装置の後に起こした） |
| B7 | 未確認 | B8 が外れたので止めた。proto-ime.exe は第 3 回で作った（上の「B7」） | (a)(b) とも（(b) は利用者の打鍵待ち） |
| B8 | **不合格（頁の realm）** | 下 | — |

## B8: 頁の大域の名前（止めた理由）

確かめ方: 起動の包み（`proto/bootstrap.js`、文書の作成時に最初に走る）が大域の名前を記録して、ECMAScript の組み込み以外を `delete` で消す。その後、名前ごとに 3 つの形を別々の classic script（ExecuteScript）で評価した: F1 `var N; N === undefined`、F2 `var N = 1; N === 1`、F3 `function N(){}; typeof N === "function"`。

- 頁の大域の自分の名前 991 個、鎖（Window.prototype 3・WindowProperties 0・EventTarget.prototype 5）。候補 932 個のうち **927 個は消せて 3 つの形とも素の大域と同じ**。
- **違う動きが 5 個残る**（js-api §1.1 の 1 つの realm・classic script、§1.2 の大域、§6 のトップレベルの var・function の書き方に当たる）:

| 名前 | F1 `var N;` | F2 `var N = 1` | F3 `function N(){}` | 消せない理由 |
|---|---|---|---|---|
| `window`・`document`・`top` | false | false（代入が効かない） | SyntaxError（already been declared） | Web IDL の LegacyUnforgeable（構成不可） |
| `location` | false | DOMException（URL への代入。頁を移ろうとする） | SyntaxError | 同上 |
| `chrome` | false | true | true（ただし nem.* が壊れる） | hostObjects の代理が大域の `chrome` を後から引く。消すと nem.* が `ReferenceError: chrome is not defined`（実測） |

### W-2（WebView2 の V8）の中の別の場の実測

| 案 | 名前の衝突 | classic script（§1.1） | 同期のホスト呼び出し | 判定 |
|---|---|---|---|---|
| ShadowRealm | （`--js-flags=--harmony-shadow-realm` を付けた時だけ在る） | **満たさない**: evaluate ごとにトップレベルの let が見えない（`__a is not defined`） | 包んだ関数で同期に呼べる | 不可 |
| 専用の worker（同じ WebView2 の中） | **0**。1 つの形（`--https` の cross-origin isolated の頁・worker の包みは即時関数で要る物を閉包に取ってから名前を消す・同じ worker で続けて同期の呼び出し）で: 自分の名前 351 個は全部消せ、候補 320 個で 3 つの形とも同じ（`proto/t-sab.js`） | 満たす（`importScripts(blob)` で let が後から見える・2 度目の const は SyntaxError）。throw の `String(e)` に行は入らない（行の取り方は未確認） | worker に `chrome.webview` は無い。SharedArrayBuffer＋Atomics.wait で、頁が hostObjects.sync で中核へ取り次ぐ（頁は `https://nem.invalid/` を WebResourceRequested が COOP/COEP つきで返す）: 上と同じ 1 回で n=2000 **p50 0.160・p95 0.215・最大 0.995 ms**。別の口の同期の XHR → WebResourceRequested は p50 1.3・p95 1.7 ms（遅い） | 名前と classic script は満たし、同期は頁の hostObjects（p95 0.185 ms）とほぼ同じ。入口・折り返し・タイマー・打鍵（B1〜B5）をこの場で通したかは**未確認** |

worker の案は JsHost の作り（JS は worker、頁は取り次ぎだけ）と W-2 の使い方を変えるので、試作では採らず、ここで止めた。決めるのは利用者。

## nem.mac の振る舞い（docs/mac-behavior.md と突き合わせ）

- B8 の基準: mac は素の `JSContext()` 1 つで Web の名前は 1 つも無い（mac-behavior.md:15-17、Scripting.swift:52）。試作の期待値（素の大域の ECMAScript の意味）と一致。
- 入れ子: mac は同じスタックの直の呼び出し（mac-behavior.md:29、Scripting.swift:197-219・:423-437）。試作の折り返しも同じ順に呼ぶ（B3 の順の記録）。入れ子の中ではマイクロタスクを流さない（mac-behavior.md:32-33 の見立て）点も試作の折り返しは同じ（入れ子の関数は同期に呼んで MessageChannel の 1 手を挟まない）。どちらも未測定。
- 入れ子の JS コマンドの失敗の文言 `JS error: Error: boom`・外で `Error: JS error: Error: boom`（mac-behavior.md:45）は試作の包みの形で同じになる作りだが、走らせていない。どの深さでもエコーに `JS error: …` を出す（mac-behavior.md:34）は試作に無い。
- c-insert-block の本文と point の期待値は mac-behavior.md にも台本にも無い。B3 の本文は**未照合**のまま。

## 安全

窓は表示しない（`WS_EX_NOACTIVATE`・ShowWindow を呼ばない）。実入力の注入なし（打鍵は自分の窓への PostMessage）。WebView2 のユーザーデータは `%TEMP%\nem-proto-udf-<pid>`。外への通信なし（頁は NavigateToString か WebResourceRequested が返す `.invalid`）。スクリプトのダイアログを切り、Job（KILL_ON_JOB_CLOSE）と見張りの時限で子を必ず終わらせた。走らせた後に `nem-proto-udf` の msedgewebview2 は 0 本。

## 走らせ方

`proto/build/proto.exe proto/t-b8.js`（B8・worker・ShadowRealm は `--args "--js-flags=--harmony-shadow-realm"`）、`proto/t-b1.js`（B1〜B6・worker の XHR）、`proto/t-sab.js --https`（worker の SharedArrayBuffer）、第 2 回は `proto/t-w.js --worker`（B1〜B5・B8）・`proto/t-w2.js --worker`（findFile とフック・読み直し・preview）・`proto/t-w3.js --worker`（構文の誤りの行）。ビルドは VsDevCmd（x64）の下で `cmake -S proto -B proto/build -G Ninja -DCMAKE_BUILD_TYPE=Release` と `cmake --build proto/build --parallel 8`。
