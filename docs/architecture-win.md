# nem.win の目標の構造（2026-11-30）

**合格の中心の条件（利用者 2026-11-30）: nem.mac の JS（同梱の `Resources/modes/*.js` と利用者の init.js などの拡張）を 1 バイトも変えずに読み、API の名前・引数・戻り値・例外・呼ばれる時機と順序と、その結果の見た目まで同じに動くこと。** 構造はこの条件から逆に決める（下の「JS の同一性」）。

**構造の成立（2026-11-30 の通読の後）:** 構造そのものが成り立たないと確定した点は無い。**成り立たない恐れが 1 つある（B8）**: WebView2 の JS の大域は頁の `window` で、消せない名前（`window`・`document`・`location`・`top`）と、代入で値の型を変える名前（`name`・`status` など）を持つ。利用者の JS がトップレベルの `var`・`function` でこれらの名前を使うと、JavaScriptCore と違う動きになる（`var location = …` は頁を移って realm ごと失う。`var name = 1` は文字列 `"1"` になる。`function top() {}` は誤り）。同梱の 5 本は即時関数の中だけで名前を作るので当たらない（c-family.js:5・138-141、markdown.js:9・383-384）が、js-api §6（:634）は「トップレベルで `var`・`function` だけを使う」書き方を読み直しに強い形として挙げ、§3.8 の例（:515-521）もトップレベルの `var`・`function` で書いている。ここに書いた振る舞いは Web の仕様からの見立てで、まだ測っていない。B8 で当たる名前を機械で数え、違う動きになる名前が残れば、止めて名前の一覧と関わる節（js-api §1.1・§1.2・§6）を挙げて利用者に報告する。

**結論**
0. **JS が触れる口（35 個の関数・`platform`・§1.3 の入口・console）はすべて中核が一か所（JsPort）で受け、意味は中核のスレッドで決める。** V8 と JavaScriptCore の違いで差が出うる所は下に事実として挙げた。確かめは「同じ JS・同じ入力 → 戻り値・バッファ・色付けの区間・画面の文字・プレビューの HTML」を機械で比べる。期待値は nem.mac の今の口の記録と、ソースから読んだ事実（`docs/mac-behavior.md`）で決める。nem.mac に要るのはコードでなく、JavaScriptCore に依る所を測る台本 1 本（`external/nem.mac/docs/spec/conformance-js-engine.md`）。
1. **中核（NemCore）を UI スレッドから外し、専用のスレッドで動く 1 つのアクターにする。** UI スレッドは窓・入力・描画・WebView2 の受け口だけを持ち、内側のメッセージの輪は一切回さない。JS の答えは中核のスレッドが OS の待ちで待ち、入れ子（JS → nem → JS）は「この関数を呼べ」を JS へ返す折り返し（トランポリン）で解く。これで js-api.md §1.3・§2.2・§3.2 の同期の意味を、W-2（WebView2）のまま満たせる見込み。ただし賭けが 8 つ（B1〜B8）あり、中核の本体を書く前の試作（作る順の段 1）で全部確かめる。外れたら内側のメッセージの輪には戻さず、止めて章と節を挙げて利用者に報告する。
2. **本文は行を単位にした平衡木に置き換える。** 書記素・行・UTF-16 の長さを節ごとに持ち、境界は編集した行だけを OS の ICU で切り直す。取り消しは差分だけ、検索は木の上で直接、描画は行ごとのグリフの並びのキャッシュにする。
3. **今のコードから残すのは、仕様の形を持つ純粋な論理（コマンドの面・キー・モード・文字コード・機能の本体・外部の口・AI の通信）と OS の葉だけ。** 本文・Editor・ミニバッファ・検索・JS の橋・窓・描画は書き直す。

基準: `external/nem.mac/docs/spec/*`（abb8b0b）・`docs/architecture.md` の AD-1〜AD-6・CLAUDE.md の「プロジェクトのコア」と「ボトムライン」（AD-1〜AD-6・モードの仕組み・コアと JS の分担を nem.mac と同じに保つ。この設計はその分担を変えない）・W-1・W-2。decisions.md の W-3 以降の「仮」は引き継がない。測定の事実は docs/performance.md による（利用者の役の測定）。読むだけで書いた設計で、試作はしていない。

## 目標の構造

```
UI スレッド（薄い。中核のロジックを持たない）
  Shell    : HWND・DirectComposition＋DXGI flip model＋D3D11＋ID2D1DeviceContext。中核が出す「描画の写し」を描くだけ
  Input    : WM_KEYDOWN/WM_SYSKEYDOWN → キー名（keys.md §2）・TSF（未確定は描き、確定文字列は中核へ）・マウス → (窓, 表示行, 行の中の書記素)（写しの桁の位置で直す。display.md §8）
  OS       : メニュー・D&D・ジャンプリスト・関連付け・通知・クリップボード → どれもコマンドを名前で呼ぶ（AD-1）
JsHost のスレッド（段 2 で UI スレッドから分けた。窓なしで立てるため。自分の STA と見えない窓を持つ）
  JsHost   : WebView2（非表示）。頁は取り次ぎ、利用者の JS は worker（段 1 の第 2 回）。受けた物は中核の列に積むだけで、中核を待たない
        ▲ 描画の写し（不変・版つき）          │ 入力の列・JS から来た物・窓の大きさ（行と 'M' の幅の桁）
        │                                    ▼
中核のスレッド（UI に依存しない。1 つのアクター。事象の列を 1 つずつ処理する）
  Editor   : バッファ（行の木）・フレームと窓の木・ミニバッファ・kill ring・レジスタ・前置引数・マクロ
  Commands : 登録簿・call と run・引数の検査・execute（AD-1・AD-2）。キーマップ・設定項目・モード・フック・顔・色付け（宣言のデータ）
  JsPort   : JS を呼ぶ口。要求を出し、答えまで自分のスレッドで待つ。待つ間に処理するのは「いま走っている JS から来た nem.*」だけ
  Terminal（VT エミュ・AD-4）・Remote（AD-3）・AI の状態機械（AD-6）・Files（文字コード・~/.nem）
        ▲ 事象（出力・完了）
働き手のスレッド: ConPTY の読み・プロセス（compile・grep・M-!）・WinHTTP・AF_UNIX のソケット・大きいファイルの読み込み
```

## 部品

| 部品 | 役目 | 依存してよい先 | 満たす仕様 |
|---|---|---|---|
| Text（行の木） | 本文・書記素/行/UTF-16 の索引・目印・取り消しの差分 | Win32 の icu.dll（ubrk・uregex）だけ | concepts §2・§3・§6、platform §3、W-13 |
| Editor | 状態の持ち主。窓とフレームの木・ミニバッファ（Buffer＋専用の窓）・エコー | Text | concepts §1・§4・§5・§7〜§12 |
| Commands | 登録簿・execute の 7 段（5a の見張りを含む）・マクロの記録 | Editor | commands §2〜§9・§11、AD-1・AD-2 |
| Keys / Modes / Options / Hooks / Faces / Highlight | 引き順・モードの親子・設定項目・フック・顔・行ごとの色付け | Commands | keys §1・§4、options-modes §1〜§3・§7 |
| JsPort（中核）＋ JsHost（自分のスレッド・段 2 で UI から分けた） | nem.* の受け皿・呼び戻し・折り返し・タイマー（中核が持つ） | WebView2（JsHost だけ） | js-api §1〜§6、AD-5 |
| Files | 文字コード・改行の判定と保存・~/.nem の読み書き（書くのは 1 つの関数だけ・atomic） | Win32 | files-state §1・§3 |
| Terminal | VT エミュ（純粋）・バッファへの写し・ConPTY | Text・働き手 | terminal 全体、AD-4 |
| Remote / nem-mcp | 1 行 1 JSON・許可・ツール名の変換。要求は中核の列へ | 働き手 | remote-mcp §2・§3・§6.3、AD-3 |
| Assist | 提供元 5 つ・WinHTTP・資格情報マネージャー・M-x ai の輪（状態機械） | 働き手 | ai 全体、AD-6 |
| Shell / Input / OS（UI） | 描画の写しを描く・入力を名前にする・OS 連携 | 描画の写し・入力の列だけ（中核の内部を見ない） | keys §2・§3・§7、platform §1 |

境目の規則: UI は中核の内部（Buffer・Window）を参照しない。受け取るのは不変の「描画の写し」（見える行の文字と顔の区間・カーソル・モードライン・ミニバッファ・端末のカーソルの表示）だけ。中核は UI を待たない（新しいフレームの HWND も写しを見た UI が後から作る）。中核が待つのは JS の答えだけ。

## きつい制約の解き方

### 1. JS の意味と WebView2（別プロセス・非同期）

仕様（私が本文を読んだ所）: JS は 1 つの realm で、nem から JS への入口（読み込み・load-file・eval-expression・コマンドの本体・indent・preview・toggled・フック・プロジェクトの command・AI の組の system・nem.setTimeout）はどれも**同期に走り切り**、戻る前にマイクロタスクを流し切る（js-api §1.3 必須）。JS のコマンドは値を返し、例外・戻る時点で失敗した Promise はコマンドの誤り（§2.2・§3.2 必須）。nem.call は入れ子に呼べる（§3.2）。ファイルは classic script（§1.1 必須）。setTimeout・fetch などはグローバルに置かない（§1.2 必須）。

解き方:
- **同期の意味は中核のスレッドの待ちで作る。** 中核は JS を呼ぶとき、UI へ要求を出し、自分のスレッドで OS の待ちに入る。UI スレッドは普段の GetMessage の輪のまま ExecuteScript を出し、答えを中核へ渡す。内側の輪が無いので、途中の描画（今日の 2 コマ）も打鍵の混入も起きない。待つ間に来た打鍵・外部の口・タイマー・プロセスの出力は中核の列に順に残る。
- **入れ子は折り返しで解く。** JS が nem.* を呼ぶと、worker が SharedArrayBuffer の札を Atomics.wait で待ち、頁と JsHost はそれを中核の列へ積むだけで待たない（段 1 の第 2 回で `hostObjects.sync`〈UI が答えを待つ形〉から改めた）。中核がその途中で JS を要したら、答えの代わりに「この関数を呼べ」（折り返し）を返す。worker の `inv()` はそれを受けて関数を呼び、結果を次の要求として返す。中核は自分のスタックのまま続く（中核が別スレッドなので fiber も要らない）。c-family.js の c-insert-block（JS → newline → JS の字下げ）がこの形で通る。
- **マイクロタスク:** JS 側の入口の包みが関数を呼んだ後、MessageChannel の 1 手で「流し切った」ことを知らせ、そこで Promise の状態（戻る時点で失敗か）を判定する。§1.2 の名前（setTimeout・setInterval・fetch・XMLHttpRequest・queueMicrotask）は起動時に消す。それでも利用者の JS がブラウザ由来の非同期の源に届き、中核が JS を待っていない時に nem.* が来たら、その呼び出しは中核の列で順に処理する（その間に中核が JS を要しても同じ折り返しで返すので固まらない）。nem.setTimeout は中核がタイマーを持ち、時刻に JS を呼んで、その後で描き直す（入口 5・§3.8。sleep-for の間も走る）。
- **§1.3 の「主スレッド」は、この作りでは中核のスレッドに当たる。** JS が走る間は中核が待つので、1 本の流れで走り切るという意味は同じ。
- **IME（keys §7.1・§7.2 必須）:** 前置きの後の 1 打を IME に渡すかは、打鍵の時点の中核の状態（前置きの途中か・C-u の途中か）で決まる。中核が別スレッドだと UI の写しが古いことがある（先に打った C-x がまだ列にある時など）。解き方: 中核に未処理の入力がある間、UI は生の打鍵（仮想キー）を TSF に渡さず保留し、中核の写しが追いついてから TSF の keystroke manager（ITfKeystrokeMgr）で IME へ渡すか、英字配列で直して中核へ渡す。§7.2（英字だけの問いでは IME を閉じる）は写しの `wantsASCIIInput` で決める（仕様も「再描画のたびに見る」）。UI は中核を待たない（待つと JS の待ちと互いに止まる）。外れれば入力の作りが変わるので、確かめは段 1 の B7（自動の部分と、利用者の 1 分の打鍵）。
- **classic script:** 読み込みは間接 eval でなく ExecuteScript（または script 要素）で評価する。トップレベルの let/const が後のファイルから見える。
- **時間切れ:** 仕様は未実装（§1.3）。この作りでは暴走しても UI は止まらない。打ち切りは WebView2 のプロセスの作り直しでできる。推奨どおり 30 秒で作り直してエコーに出す形で進め、事後に報告する（下の「決め方」）。
- **sleep-for の間のタイマー（js-api §3.8 必須）:** sleep-for は中核のスレッドを止めず、答えを後で返す（外部の口の要求を保留にする）。中核の列はその間もタイマーと JS を処理する。
- **私が読んだ範囲（js-api 全文、options-modes §1〜§4・§7、conformance.md と台本 21 本、同梱の JS 5 本の全文、keys §3・§7、concepts §1・§3・§6〜§8、commands §5〜§6、remote-mcp §6）では、W-2 のままで満たせないと確定した必須は無い。** 満たせない恐れは B8（頁の大域の名前）。賭けが外れた場合は、内側のメッセージの輪に戻さず、止めて章と節を挙げて利用者に報告する。

### 2. 位置の単位（書記素）と大きいファイル・描画・起動

事実（docs/performance.md）: 10 万行で 1 打 185〜255 ms（全体の境界の作り直し）、境界の表 75 MB、全置換と取り消しは件数×大きさ、日本語は 1 字ずつの DrawText で 1 コマ約 28 ms、JS の往復はホスト → V8 → ホスト 0.25 ms（p95 0.32）・V8 → ホストの同期の呼び出し 1 回 0.12 ms（p95 0.18）（performance.md:125・1004-1005。「約 1.5 ms」は `.js` の字下げ 1 回〈`js.eval`。cIndent の中の nem.* の往復を含む 1 回の評価〉の値で、往復 1 回ではない・performance.md:154）、起動は WebView2 の準備 約 310 ms と Direct2D の装置の作成 223 ms。

解き方:
- **本文:** 行を葉にまとめた B+ 木（葉は UTF-16 の塊）。節に UTF-16 の長さ・書記素の数・行の数の合計を持つ。書記素の位置 → (行, 行の中) は O(log n)。書記素は改行をまたがない（CR LF は行末の 1 書記素）ので、境界は**編集した行だけ** ICU で切り直し、行ごとに覚える。ASCII・かな・漢字だけの行は ICU を呼ばない速い道。
- **取り消し:** 差分（位置・入れた/消した文字列）だけを記録する。コマンドの前後で本文を写して比べない（版の番号で判定）。全置換は一致を 1 回で集め、新しい本文を 1 回で組み、取り消しは 1 件の束。
- **検索:** ICU の正規表現（uregex）を UText で木に直接当てる。本文を写さない。
- **色付け:** 行ごとの状態（jit-lock）を木の行の番号で持つ。描画のたびに JS を呼ばない（options-modes §3・AD-5）。
- **描画:** D3D11＋DXGI flip model＋DirectComposition＋ID2D1DeviceContext。**文章のバッファもミニバッファも桁のマス目に置く**（2026-12-01 nem.mac の仕様 `external/nem.mac/docs/spec/display.md` で改めた。以前の「普通のバッファは字幅で進める」は無くなった）。桁の計算は 1 か所（`src/core/Cells`: 字の桁数は §1.1 の表で決め、フォントや OS に聞かない・表示行の折り返し・表の詰め物）。中核が表示行ごとに書記素の左端の桁（`Line::cellX`）と横のずれを写しに入れ、描画・カーソル・マウス・上下の移動・スクロールは同じ結果を使う（`src/core/Display`）。Shell（`src/shell/ShellText.cpp`）は字を桁の位置に置くだけ（整形は書記素か ASCII の続きごとに覚える。狭い字は桁の中央・広い字は縮めず桁の頭から。W-32 ①）。IME の未確定の文字だけは Shell が同じ `layoutLine` で置き直す。端末のバッファはエミュレータの幅の格子（2 桁の字の表は中核と同じ `wideScalar`）。
- **大きいファイル:** 読み込み（文字コードの判定・変換・木の組み立て）は働き手のスレッドで行い、終わったら中核へ渡す。
- **起動:** WebView2 の環境の作成と描画の装置の作成を、プロセスの最初に裏で並べて始める。窓は即座に出し、テーマの背景色で塗る。JS の読み込みが終わるまでに来た打鍵は中核の列に残し、読み込み後に順に処理する（失わない・順を崩さない）。

### 先に試作で確かめる賭け（作る順の段 1。中核の本体を書く前に、1 本の小さい試作で）

試作の形: 中核のスレッド（仮の Editor。本文は 1 本の文字列でよい）・UI スレッド（HWND と WebView2）・JsPort と JsHost の包みの JS。**同梱の 5 本は submodule のファイルを無改変で読む。** 外れた賭けがあっても、内側のメッセージの輪（今の ScriptHost の pumpUntil）には戻さない。止めて、外れた賭け・測った値・関わる章と節（js-api §1.3・§2.2・§3.2・§3.8、keys §7 など）を挙げて利用者に報告する。

| # | 確かめること | 合格 | 結果（2026-11-30 試作 `proto/`・詳細は docs/proto-results.md） |
|---|---|---|---|
| B1 | hostObjects.sync の呼び出しが UI の普段の輪で届き、UI がその中で中核を OS の待ち（COM の modal の輪でない WaitForSingleObject）で待てる。**UI がホスト呼び出しの中で待っている間に** ① 打鍵（試作が自分の窓へ PostMessage）② 中核のタイマーの期限 ③ 非同期の源（MessageChannel・Promise の続き）から来る別の nem.* が届く | 1 万回の往復で固まらない。① は失われず順も崩れず、走っている JS の入口が終わった後に中核の列で処理される ② は入口の途中で JS を走らせず、入口が終わった後に走る ③ は中核の列で順に処理され、固まらない。1 万回の nem.* を呼ぶ JS のコマンドの間も、窓のメッセージの間隔の最大が 1 コマ（16 ms）以下で、窓が「応答なし」にならない | **合格（頁の realm）**。1 万回の nem.* の入口の間: 打鍵 50 個は入口の後に順に処理、タイマーは入口の後、マイクロタスクは入口の中。窓のメッセージの遅れの最大 1.75 ms、UI がホスト呼び出しの中で待った最大 0.146 ms。事実: 中核の処理が 100 ms かかる nem.* 1 回の間は UI も 101 ms 止まる（UI が答えを待つ作りのため） ／ **worker の場（第 2 回）: 合格**。同じ順で、窓の遅れの最大 0.97 ms・UI が待つ時間 0。中核の処理が 1 秒の nem.* の間も窓の遅れ 0.18 ms（UI は中核を待たない） |
| B2 | 往復の時間: 中核 → UI → V8 → UI → 中核（入口 1 回）と、V8 → 中核の同期の呼び出し 1 回。無改変の cIndent 1 回（getOption・lineText を含む）。markdown.js:355-361 の見出し探し（1 行ごとに lineCount と lineText）の 1 万行 | 入口 p95 ≤ 1 ms、同期の呼び出し p95 ≤ 0.2 ms（今の測定 0.32／0.18 ms）、TAB・RET・`}` の 1 打が 1 コマに入る。見出し探しの 1 万行の時間を記録し、1 秒を超えるなら報告（結果は同じでも待ちが mac と違う） | **一部合格**。細かい時計で入口 p50 0.294・p95 0.404 ms（≤ 1 ms 合格）、同期の呼び出し p50 0.135・p95 0.185 ms（≤ 0.2 ms 合格）。cIndent 1 回・見出し探し 1 万行は**未確認** ／ **worker の場: 一部合格**。同期 p50 0.165・p95 0.215 ms（≤ 0.2 を外れる）、入口 p95 0.310 ms、無改変の cIndent 1 回 p95 1.505 ms、markdown.js:355-361 の呼び方の見出し探し 1 万行 3,373 ms（> 1 秒・報告） |
| B3 | 折り返しで入れ子が通る。**無改変の c-family.js の c-insert-block**（c-family.js:46-54。insert "{" → newline〈cIndent〉×2 → insert "}"〈electric で cIndent〉→ indent-for-tab-command〈cIndent〉→ previous-line → indent-for-tab-command〈cIndent〉。JS → 中核 → JS が 5 回）、JS から nem.findFile して JS のフックが走る形、c-mode のバッファを開いたまま c-family.js を load-file し直す形（defineMajorMode が当て直してフックを走らせる・options-modes §2.1）、markdown の preview の中の nem.highlight（markdown.js:119・379）。**入れ子の途中で B1 の ①〜③ が届く場合も** | 固まらない。本文・ポイントが nem.mac と同じ（`int main()` の行末で C-c C-b した後の buffer-string と point を台本で比べる）。nem.* の呼ばれた順の記録が nem.mac と同じ。入れ子の間も B1 の窓の応答の条件を満たす | **一部合格**。無改変の c-family.js の c-insert-block が折り返し（JS → 中核 → JS を 5 回）で固まらずに通り、窓の遅れの最大 1.27 ms。結果 `"int main(){\n    \n}"`・point 16 は仮の Editor の値で、nem.mac の記録と**未照合**。findFile とフック・load-file のし直し・preview の highlight は**未確認** ／ **worker の場: 一部合格**。c-insert-block・findFile とフック（2 段の入れ子）・c-mode のまま読み直し・markdown.js の preview の中の nem.highlight が固まらずに通る（窓の遅れ ≤ 0.09 ms）。本文と point は nem.mac のソースから導いた値と一致（mac の実行の記録ではない） |
| B4 | マイクロタスクを流し切った後に知らせられる（MessageChannel）。非表示のまま・折り返しの入れ子の中でも。入れ子の中の async の JS のコマンド（JS → nem.call → async function）の「戻る時点で失敗」の判定 | hanoi（js-api §8.1）の await の連鎖がタイマー 1 回の中で進んでから描き直される。戻る時点で失敗した Promise が `JS error（async）: …` のコマンドの誤り。入れ子の中の判定が nem.mac と同じ（nem.mac の振る舞いも未確認。例の JS の束の `async.js` で記録する） | **合格（入れ子でない場合）**。タイマーの中の await 5 回の後に描き直し、戻る時点で失敗した Promise は `JS error（async）: Error: boom`。入れ子の中の async は**未確認** ／ **worker の場: 合格**。入れ子の中の async は null を返し失敗は後でエコー（mac-behavior.md:33 の見立てと同じ形） |
| B5 | ExecuteScript の評価が classic script（トップレベルの let/const が後から見える・2 度目の const が SyntaxError）・誤りの行番号が取れる・nem.* の誤りが JS に `Error: <nem の文言>` で届く（包みが `{ok: false, error}` を受けて JS の中で `new Error(文言)` を投げる）・値の変換の誤り（小数・NaN・Infinity）を JSON にする前に包みが見つける | 台本 18 の全段（#9 の `JS error: Error: forward-char: 引数 count の 1.5（数は整数だけ）` を含む）、js-api §2.2 の文言、load-file の `JS error（N 行目）` | **合格（確かめた範囲）**。トップレベルの let が後の script から見える、2 度目の const は SyntaxError、誤りの行 3 行目、nem.* の誤りは `Error: forward-char: 引数 count の 1.5（数は整数だけ）`。NaN・Infinity の変換と台本 18 の全段は**未確認** ／ **worker の場: 合格（確かめた範囲）**。構文の誤りの行は importScripts から取れず、決して通らない末尾を足して頁で構文だけ見て取れた（走らないことを確かめた）。値の変換は mac の Scripting.unconvertible と同じ文言 |
| B6 | 起動: 窓と最初の描画が WebView2 を待たずに出る。D3D11/flip model の装置の作成の時間 | 最初の描画 ≤ 100 ms、打鍵の受け付け ≤ 300 ms（performance.md の案）。読み込みの前の打鍵が失われず順に処理される | **不合格（この測り方で。装置は UI スレッドで同期に作った）**。窓 18〜38 ms、D3D11＋flip model＋DirectComposition＋D2D の装置の作成 239〜256 ms、最初の 1 コマ 270〜289 ms（> 100 ms）。WebView2 の頁と包みの準備 346〜412 ms。装置の作成を別スレッドに出す形・打鍵の受け付けの時刻は**未確認** ／ **設計の形（第 2 回）: 一部合格**。打鍵の受け付け 32 ms は合格。最初の描画は未確認（表示しない窓での GDI の塗りの時刻 22 ms だけ。試作は `WS_EX_NOREDIRECTIONBITMAP` を外した）。flip model の最初の 1 コマは 283 ms のまま |
| B7 | IME の保留: 中核が遅れている間の生の打鍵を保留し、写しが追いついた後で ITfKeystrokeMgr から IME へ渡せる（keys §7.1・§7.2） | 下の「B7 の確かめ方」の (a) が自動で合格し、(b) の利用者の 1 分の打鍵が合格 | **未確認**（B8 が外れたので止めた。proto-ime.exe は作っていない） ／ 第 2 回も**未確認**。(a) はこの PC で入力方式が全部の窓で共有（SPI_GETTHREADLOCALINPUTSETTINGS = 0）なので、安全の規則の中で組めない。(b) は作っていない（時間を項目 1 に使った。割り当てを果たしていない） |
| B8 | 頁の大域が JavaScriptCore の素の大域と同じに見えるか。`Object.getOwnPropertyNames` で window とそのプロトタイプの鎖の名前を全部数え、§1.2 の 5 つと消せる名前は起動時に消し、トップレベルの `var`・`function` が当たって違う動きになる名前（`location`・`top`・`window`・`document`・`name`・`status` など）を一覧にする | 違う動きになる名前が 0 なら合格。残れば一覧を添えて止めて報告する | **不合格（頁の realm）**。頁の大域とその鎖の名前 932 個のうち 927 個は起動時に消せて素の大域と同じに動く。違う動きが残るのは 5 個: `window`・`document`・`top`・`location`（消せない。`var N;` で undefined にならない、`var N = 1` が効かない〈location は URL への代入で DOMException〉、`function N(){}` が SyntaxError）と `chrome`（hostObjects の代理が大域の chrome を後から引くので消せない・消すと nem.* が ReferenceError）。W-2 の中の別の場: 専用の worker は名前の衝突 0・classic script を満たし、SharedArrayBuffer＋Atomics.wait の同期の呼び出し p95 0.215 ms（1 つの形で実測）。ShadowRealm は classic script を満たさない。詳細は docs/proto-results.md §B8 ／ **worker の場（第 2 回）: 合格**。worker の大域の名前 351 個は全部消せ、候補 320 個で違う名前 0。同期の口は SharedArrayBuffer＋Atomics.wait（待つのは worker だけ） |

#### B7 の確かめ方

PostMessage・SendMessage は TSF を通らない。SendInput などの実入力の注入は利用者の窓に漏れるので使わない。2 つに分ける。

- **(a) 自動（試作の中だけで閉じる）:** 試作は自分のスレッドで ITfInputProcessorProfileMgr::ActivateProfile により Microsoft IME（日本語）を入れ、保留の列に仮想キーを直接積む（打鍵の到着を模す）。中核をわざと 200 ms 遅らせ、写しが追いついた時点で、本物と同じ関数で保留を ITfKeystrokeMgr::TestKeyDown／KeyDown に渡す。合格: `C-x` の後の `b` が IME の未確定に入らず中核へキーとして届く、`C-u 4` の `4` が前置引数になる、続く `nihon` ＋ Space ＋ RET が「日本」で確定して本文に入る（本文と、合成の開始・確定の記録で比べる）。ここで確かめられるのは「保留を後で IME へ渡す経路」。IME を入れるのは試作の自分のスレッド（またはプロセス）だけに限り、利用者のセッションの IME の状態を変えない。前面でない窓へ TSF がキーを受けるかは未確認（試作は自分の窓を前面に出して走らせる）。(a) が組めなければ、B7 は (b) だけで判定する。
- **(b) 利用者の 1 分（実際の打鍵でしか確かめられない部分: 打鍵が届いた瞬間に TSF より先に保留できるか）:** 試作の exe（proto-ime.exe）を利用者に渡す。① 起動すると、窓に打つ列が出る（中核は 200 ms 遅らせてある）② 日本語入力のまま、表示どおり `C-x b` → `C-u 4 a` → `nihon` Space RET を速く打つ ③ 窓に PASS／FAIL と、ずれた打鍵が出る。記録は `%TEMP%\nem-proto-ime.log` に残り、エージェントがそれを読む。利用者がするのは打つことと、画面の 1 行を伝えることだけ。

### 段 1 の外れ 2 つの解き方（2026-11-30・段 2 で決めた）

外れは 2 つ（proto-results.md 第 2 回 B2）: ① 同期の呼び出し 1 回 p95 0.215 ms（条件 0.2 ms）② markdown.js:355-361 と同じ呼び方の見出し探し 1 万行 3,373 ms。

**条件の出所:** 「同期の呼び出し p95 ≤ 0.2 ms」は仕様にも利用者の決定にも無い。この文書の B2 の行が、その時の測定（0.32／0.18 ms）に合わせて置いた**試作の案**である（external/nem.mac/docs/spec・docs/decisions.md・CLAUDE.md に 0.2 ms は無い。grep で確かめた）。見出し探しの「1 秒」も同じ B2 の行の報告の線で、performance.md の「目安（案）」の「1 回の操作は 1 秒以内」（目標値を決めるのは利用者）と同じ値。利用者に見えるのは呼び出し 1 回の時間ではなく、操作の時間（1 打が 1 コマ・1 回の操作）。**だから呼び出し 1 回の p95 は記録するが合格の条件にしない。** 合格の条件は操作の単位で置く（下の「判定」）。

**解き方: worker の側に読み取りの写しを持つ（意味と順序は mac と同じまま往復を減らす）。**
- 根拠（仕様と mac の作り）: js-api §1.3 は、nem から JS への入口がどれも同期に走り切ると定める。mac では JS → nem.* → コマンド → JS が同じスタックの直の呼び出しで、走っている間に打鍵・タイマー（`DispatchQueue.main.asyncAfter`）・プロセスの出力は処理されない（mac-behavior.md §2）。nem.win の中核も、JS を待つ間は「いま走っている JS から来た nem.*」だけを処理し、ほかは列に残す（B1 で確かめた順）。**したがって入口の間、本文と状態は JS 自身の nem.* でしか変わらない。** 読むだけの関数の答えは、前の答えの後に JS が何かを変えない限り同じになる。
- 形: 中核から JS への答え（戻り値・誤り・折り返し・入口の始まり）には必ず印 `StateStamp`（作業のバッファ・その Text の版・状態の版）を載せる（`include/nem/JsPort.h`）。状態の版は、ポイント・選んでいる窓・ミニバッファ・設定など、中核の観測できる物が変わるたびに増える。worker の包みは、`lineText(l)`・`lineStart(l)`・`lineCount()` を、写しに l があれば写しから答え、無ければ l を含む行の塊（`LineBlock`。数千行・数百 KiB まで。SharedArrayBuffer は 4 MiB）を中核から 1 回で取る。答えの印が写しの印と違えば写しを捨てる。
- 写しを使うのは**一番外の入口の中（入れ子を含む）だけ**。入口が終われば捨てる。入口の外（worker の非同期の源から来た nem.*）では使わない（その間に中核が打鍵を処理しうる）。
- 写しから答えるのは上の 3 つだけ。範囲の外の行（端の行に寄せる・js-api §3.1）と、引数の型の変換（§3.0 の現状: 小数は 0 へ切り捨て）は、写しを引く前に包みが中核と同じ規則を当てる。範囲の外は写しを使わず中核へ回す。`charCount` は写さない（中核の icu.dll と V8 の ICU は版が違いうる・W-13）。`readFile`・`fileExists` は写さない（ファイルは外から変わる）。書く関数（insert・call・gotoChar…）は先回りして送らない（electric の字下げなど、入れ子の JS と誤りの文言が同期に起きるため）。
- 同梱の JS の呼び方への効き目（見積り・**未測定**）: markdown の見出し探しは 1 行ごとの lineCount と lineText（1 万行で 2 万回の往復）が、塊の取得の数回になる。cIndent（c-family.js:27-44。getOption 2・lineText 3〜5）は lineText が塊 1 回の取得になり、中の往復は 5〜7 回から 3 回（getOption 2・塊 1）へ。
- 呼ばれた順の記録（B3 の比べ方）は、中核でなく包みの側で取る（写しで答えた読み取りも記録に入れる）。
- 判定（段 5。scripts\perf.ps1 に場面を足す）: c-mode の TAB・RET・`}` の 1 打 p95 ≤ 1 コマ（16.7 ms）、markdown-next-heading の 1 万行 ≤ 100 ms、無改変の 5 本で台本 11・18 と B3 の本文・point が同じ。100 ms は performance.md の 0.1 秒の目安（案）による案で、利用者が決める目安が来たらそれに替える。
- 往復 1 回そのものも縮める余地はあるが（JsHost の専用のスレッドで UI の輪を経ない・塊の符号）、測ってから採る。

### 起動の最初の描画（案）

flip model の装置の作成（D3D11＋DXGI＋DirectComposition＋D2D）は裏のスレッドに出しても 248 ms で縮まず、最初の 1 コマは 283 ms（B6）。「最初の描画 ≤ 100 ms」は B6 の行に置いた試作の案で、performance.md の目安（案）にあるのは「起動 → 打鍵の受け付け 300 ms」だけ。案: 窓は `WS_EX_NOREDIRECTIONBITMAP` で作り、DWM の cloak（`DWMWA_CLOAK`）をかけたまま、中核のスレッド（打鍵は 32 ms から受ける・B6）・装置の作成・WebView2 の環境の作成をプロセスの最初に並べて始める。装置ができたら、その時の最新の写し（それまでの打鍵を処理した後の画面）を描いて Commit し、その後で cloak を外す。利用者には空の窓・白い窓・透けた窓を見せず、最初に見える画面が本物になる。条件は「見えた時に中身が描かれている・見えるまで ≤ 300 ms・その前の打鍵を失わない」に置き換える案とする（目安の値は利用者が決める）。248 ms の内訳（D3D11・DXGI・DirectComposition・D2D のどれか）は未測定で、段 3 で perf の印を入れて測り、縮められる所があれば採る。GDI で先に塗る形は採らない（DirectComposition だけで描く・コア）。

## 境目（段 2・2026-11-30）

作り直し前の `src/` を土台にせず、独立の CMake で作った（当時は rewrite ブランチの `next/`。2026-12-02 の切り替えで根へ移し、作り直し前のコードは除いた。#38）。境目は `include/nem/` の 4 つと共通の型 `Base.h`。中身は「未実装」を返す骨組みだけで、VsDevCmd（x64）の下で `cmake -S . -B build -G Ninja` → `cmake --build build --parallel 8` が通る（`nem.exe` は各部品の「未実装: …」を出して終わる）。

| 境目 | ヘッダー | 固定したこと |
|---|---|---|
| ① 本文の API | `Text.h` | 位置は書記素・行は 0 始まり・UTF-16 との変換（書記素の途中は次の頭へ）・版の番号・行の塊の読み出し・UText 用の塊（写さない）・目印（Stay／Advance・concepts §3.5）・取り消し（差分・区切り・記録しないバッファ・concepts §6）・差分の購読（`changesSince`）・`graphemeCount`（nem.charCount。中核の icu.dll）・検索（1 件と全件。全文を 1 本で返す口は置かない） |
| ② 描画の写し | `Snapshot.h` | 不変・版つき・行は版をまたいで共有（変わった行だけ整形）。行ごとの文字・書記素 → UTF-16 の対応・顔の区間と重ね（書記素の位置で）。**文章のバッファは表示行ごとの桁の位置（`cellX`・`hscroll`。display.md）、`Layout::Cells` は端末**。カーソル（箱／枠）・モードラインは中核が組んだ文字列・ミニバッファ・エコー・プレビュー・顔の表と色の解決の規則（純粋な関数）・入力の振り分けに要る中核の状態（処理し終えた通し番号・前置き・C-u・wantsASCIIInput） |
| ③ 入力の列 | `Input.h` | 事象の型（キー名・確定文字列・マウスは (窓, 見える行, 書記素, 写しの版)・大きさは行と 'M' の幅の桁・OS 連携はコマンド名・JS から来た物は符号を開かない・働き手の完了・外部の口）。`Inbox`（積む側は待たない・`takeJs` は JS から来た物だけを取りほかを順に残す）。**IME の保留（`RawKey`・`Route`・`routeRawKey`）は B7 の結果で変わりうる**と明記 |
| ④ JsPort | `JsPort.h` | 入口 11 種（js-api §1.3）・関数の札（`Base.h` の `Value::Kind::Function`。JsPort の境目だけで使い、コマンドの引数・戻り値には出ない）・`NemApi::call` の op は js-api §3 の関数名そのもの・入口の結果（Ok／Error／AsyncError と load-file の行）・**読み取りの写しの印 `StateStamp` と `LineBlock`**・差し替えられる時計（`SystemClock`／`ManualClock`）・`JsHost`（窓なし・自分のスレッド・`newRealm` で worker を作り直す・送るだけで待たない）・`NemApi`（nem.* の意味は中核が持つ）・`JsPort`（enter は中核のスレッドで待つ・入口の外の nem.*・タイマー）。線の符号と包みの JS は同じ役の持ち場にし、境目にしない |

部品と依存の向き（`CMakeLists.txt` の頭にも書いた）: NemBoundary・NemText は何にも依存しない。NemCore は NemText と NemBoundary だけ（Win32 の窓・描画・WebView2 を include しない）。NemJsHost と NemShell は NemBoundary だけ（中核の内部を見ない）。`nem` がつなぐ。

### 並列に書く役の分担（この境目の上で）

規則: 境目のヘッダー（`include/nem/`）は**足すだけ**にする。消す・意味を変える必要が出たら、止めて境目の名前と理由を報告する。`CMakeLists.txt` は自分の部品の行だけを触り、衝突は両方を残す。どの役も作る前に、受け持ちの仕様の章を読み、「必須」を書かれたとおりに作る（ボトムライン）。中身の無いコマンドは「未実装: 名前」。

| 役 | 持ち場 | 中身 | 段の完了の判定 |
|---|---|---|---|
| A 中核 | `src/core/`（`JsPort.cpp` を除く）・`src/boundary/Inbox.cpp`（Inbox。B・D も使うが持ち主は A）・`src/app/`・`src/spec/`（nem-spec の実行器を窓なしで・registry.json の出力） | 中核のアクター（Inbox の輪）・登録簿と execute・キーマップと引き順・前置き・C-u・M-x・ミニバッファ（中核の中）・写しを作る（モードラインの形は mac-behavior.md §4）。段 0 の道具のうち nem-spec と `external/nem.mac/scripts/spec-diff.py` の突き合わせを nem へ向ける | 段 3: `external/nem.mac/scripts/spec-diff.py` の必須 0（未実装は info）・台本 06・13・19 を窓なしで |
| B Shell | `src/shell/`・`src/boundary/ShellRules.cpp`（`resolveColor`・`routeRawKey`） | 窓・DirectComposition＋flip model・DirectWrite で写しを描く（桁のマス目・display.md）・キー名（keys §2）・マウス → 書記素・大きさ・起動の cloak（上の案）・TSF の確定文字列。IME の保留は B7 の後。段 0 の道具のうち `scripts/perf.ps1`・`scripts/snapshot.ps1`（今は src の exe 向け）を nem へ向ける | 段 3: `scripts/snapshot.ps1` で撮ってモードライン・カーソル・領域が mac-behavior.md §4 の形、keys §1.2・§2 のキー名の単体試験、`scripts/perf.ps1` で 1 打 p95 ≤ 1 コマ・起動 → 打鍵の受け付け ≤ 300 ms |
| C 本文 | `src/text/` | 行の木・書記素の索引（編集した行だけ icu.dll）・目印・取り消し・検索と全置換（uregex＋UText） | 段 4: Text の単体試験（concepts §3・§6 の例）、A の登録簿に載せた上で台本 01〜05・07・08・15・20・21、`scripts\perf.ps1` で 10 万行の 1 打 p95 ≤ 50 ms・全置換 ≤ 1 秒 |
| D JS の橋 | `src/core/JsPort.cpp`・`src/jshost/`・`js/`（頁と worker の包み。出発点は `proto/relay.js`・`proto/worker.js`） | WebView2 を自分のスレッドで窓なしに・worker・SharedArrayBuffer＋Atomics.wait・折り返し・MessageChannel の 1 手・値の変換と文言（mac-behavior.md §1〜§3）・読み取りの写し・タイマー・realm の作り直し | 段 5: 台本 11・18、無改変の c-family.js の TAB と C-c C-b（本文と point が B3 の値）、上の「段 1 の外れ 2 つの解き方」の判定（scripts\perf.ps1） |

段 6〜9（ファイル・~/.nem・マクロ／外部の口・AI・端末／残すモジュールの載せ替え／OS 連携）は、A の登録簿と C の本文が入った後に同じ形で割る（5 本目以降の役）。

## JS の同一性（合格の中心の条件）

規則: 同梱の JS は submodule の同じファイルを、書き換え・パッチ・差し替え・読み込み時の変換なしで評価する。利用者の init.js も同じ。合わせるのは常に nem.win の側（JS 側を直す案は出さない）。

読んだ範囲（2026-11-30 に全文を通読。`external/nem.mac` の下）: `Resources/modes/` の ai-presets.js（64 行）・c-family.js（141 行）・grep.js（18 行）・markdown.js（384 行）・project-types.js（27 行）、`docs/spec/js-api.md`（803 行）、`docs/spec/conformance.md`（204 行）と台本 21 本（01〜21。計 1,991 行）、`docs/spec/options-modes.md` §1〜§3（1〜478 行）。下の表のファイル:行はこの通読による。

### JS が触れる口と、満たす部品（js-api §3.0〜§3.10・§4 の 35 個と §1.3 の入口）

| 口 | 同梱の JS が使う所（ファイル:行） | 満たす部品 | 同じにするための要点 |
|---|---|---|---|
| 入口: 起動時の読み込み・load-file | 5 本すべて。読む順は ai-presets → c-family → grep → markdown → project-types（js-api §5。バイトの順） | JsPort＋JsHost | classic script を同じ realm で評価（§1.1）。1 本の誤りで次を止めず、init.js の後で 1 つの文言にまとめる（§2.2）。load-file は評価の前にタイマーを全部止める（§3.8）。2 度読んでも誤りにならない（§6。5 本とも即時関数: c-family.js:5・grep.js:3・markdown.js:9・ai-presets.js:7・project-types.js:6） |
| 入口: コマンドの本体 | c-family.js:46-54（c-insert-block）、markdown.js:282-364（9 個） | Commands＋JsPort | 引数は `args` 1 つ・既定 `{}`（§3.2）。同期の例外は `JS error: ` ＋ `String(e)`。戻り値は §3.0.1。書き換えたら領域の強調をやめる |
| 入口: indent | c-family.js:27-44・86（cIndent）。TAB・RET（newline）・electric `}` の 3 つから呼ばれる（options-modes §2.9） | Modes＋JsPort | 中で getOption（:11・:28）と lineText（:30・:32・:42）を 1 回に数回〜十数回呼ぶ（同期の往復）。数以外なら字下げを変えない。誤りは `indent: JS error: …` でタブを入れる |
| 入口: preview | markdown.js:379（`preview(text)`。中で nem.highlight を呼ぶ・markdown.js:119＝入れ子） | Modes＋JsPort | 第 2 引数 directory も渡す（§3.4）。文字列以外は誤り |
| 入口: AI の組の system | ai-presets.js:17-62（ctx.cwd :21、nem.platform :18・:20・:39） | Assist | ctx は `{cwd, buffer}` の 2 つの鍵。M-x ai を始めるたびに呼ぶ |
| 入口: プロジェクトの command | project-types.js:13-21（readFile :15、fileExists :17、JSON.parse） | Files（Compile） | 根に `"/package.json"` をつないだ形を受ける。null・誤りは「この種類ではない」 |
| 入口: フック・toggled・eval-expression・setTimeout | 同梱は使わない（台本 18・19、js-api §8.1〜§8.4） | Hooks・JsPort・中核のタイマー | フックは根 → 子 → after-change-major-mode-hook、find-file では窓に出した後（options-modes §2.5）、誤りは外す。eval-expression は `String(結果)`。タイマーは番号 1 から、走った後で描き直す |
| defineOption・getOption | c-family.js:6・11・28、grep.js:13 | Options | 同じ名前は宣言だけ置き換え、値を残す（grep.js は既定値だけを rg に変える・§7.3） |
| defineMajorMode | c-family.js:80-135（5 個。親 prog-mode・c-mode）、markdown.js:368-380（親 text-mode） | Modes・Highlight | 親はコアが先に登録（§7.6 の 5）。同じ名前のコマンドもできる。syntax の正規表現は ICU（後読み markdown.js:46-48）・`faces` は組の番号の数の順・`exclusive`・`codeBlock` の aliases（markdown.js:16-21）。定義し直すとそのモードのバッファに当て直し、フックも走る（入れ子） |
| call | c-family.js:48-53（newline・indent-for-tab-command・previous-line）、markdown.js:289・290・294・299-304・314・327-344（newline・delete-region・region）、grep.js:6（list-options を**引数なしで**） | Commands | 例外の文言は nem の文言そのもの（§3.2）。newline と indent-for-tab-command は字下げの JS を呼ぶ（入れ子）。region は `null` か `{active, start, end, text}`。list-options の要素は `{name, type, value, default, doc, scope, group, local}` |
| insert | c-family.js:47・50（`}` は electric → cIndent が入れ子で走る）、markdown.js:295・301・315・321・331・334・346・350 | Editor（self-insert-command の対話の経路） | 誤りはエコーだけ。前置き・C-u の途中なら 1 字はキーになる（§3.1）。連続は 1 つの取り消しの単位にまとまりうる |
| point・gotoChar・currentLine・lineText・lineStart・lineCount・charCount・message | markdown.js:279・284・287・298・311-322・335・347・351・356-361 | Editor・Text | 位置は書記素・行は 0 始まり（§3.0）。charCount は中核の ICU と同じ数え方（markdown.js:7 の注のとおり .length と混ぜない）。「いまのバッファ」と「作業のバッファ」の違い（§3.0） |
| highlight | markdown.js:119 | Highlight | `<span class="f-<顔>">`、`&` `<` `>` だけをエスケープ。同じ見た目の顔は名前の順で最初の名前（options-modes §3.5。`number` → `f-constant`）。markdown.js:260-270 の CSS がこのクラス名に頼る |
| fileExists・readFile | grep.js:12（`C:/ProgramData/chocolatey/bin/rg.exe`）、project-types.js:15・17 | Files | `/` 区切り・`~`・作業のバッファのディレクトリからの相対（§3.7）。readFile は無い・UTF-8 でない時に null |
| defineProjectType | project-types.js:7-26 | Files（Compile） | 同じ name は同じ位置で置き換え。markers の `*` は 1 つ |
| defineAIPreset | ai-presets.js:8-63 | Assist | tools の名前は定義の時点で検めない |
| platform | ai-presets.js:18、grep.js:8、markdown.js:238、project-types.js:8・23 | JsHost の起動の包み | 読み込みの時点で在り、代入しても変わらない |
| defineCommand | c-family.js:46、markdown.js:282・308・337-341・363-364 | Commands＋JsPort | 同じ名前は置き換え（組み込みも）。doc を省けば `"JavaScript で定義"`。引数は `args`（object・省略可）1 つ。Promise は待たずに null、戻る時点で失敗なら `JS error（async）`（§3.2）。マクロに `{name, args}` で記録 |
| 以下は同梱が使わない口（台本 18・19、js-api §8.1〜§8.4。js-api §8 の例と ../external/nem.mac/docs/spec/conformance-js-engine.md の台本で nem.mac と比べる） | | | |
| setBufferText | hanoi（§8.1） | Editor | いまのバッファ・窓・ポイントの選択を変えない。読み取り専用にも書く。書いた後は modified=false。無ければ作る（ディレクトリは作業のバッファから） |
| findFile・bufferString・bufferName | §8・台本 | Editor・Files | findFile は窓に出した後でモードとフック（§3.1）、誤りはエコーだけ |
| commands・runCommand・keys・bindKey | 台本 19 | Commands・Keys | commands() はツール定義の形（`input_schema`・`default` は null でない時だけ）。runCommand は対話で、ミニバッファを待たずに戻る。keys は 1 キーずつ。bindKey は全体の表・存在を検めない |
| setOption | §8.3・§8.4 | Options | 値は §3.0.1 で変換、local は scope: buffer だけ、表示を更新し custom.json には書かない |
| defineMinorMode・addHook・removeHook | §8.3・§8.4 | Modes・Hooks | 同じ hook と id は置き換え。誤ったフックは外す。toggled の誤りはモードを元に戻す（options-modes §2.7） |
| setFace | 台本なし | Faces → 描画の写し | 顔を**丸ごと**置き換え（省いた鍵は「なし」）。fg・bg の検査と例外の文言（§3.6）。色付け済みのバッファを塗り直す |
| setTimeout・clearTimeout・clearAllTimers | hanoi（§8.1）・§3.8 の例 | 中核のタイマー | 番号は 1 から増え読み直しでも戻らない。走った後で描き直す。load-file で全部止める。sleep-for の間も走る |
| console・ne | 台本 18 | JsHost の起動の包み | `nem === ne`。console は `{log, error}` だけで、引数を `' '` でつないでエコーへ |

呼ばれる順（同じにする順。ここがずれると本文・エコー・色が変わる）:
- 起動: コアの設定項目とモード → custom.json → 同梱の 5 本 → init.js → 外の口とコマンドラインのファイル（js-api §5）。grep.js:6 はコアの `grep-command` の宣言が先にあることに頼る。
- c-insert-block の 1 回: insert "{" → newline（→ cIndent）→ newline（→ cIndent）→ insert "}"（electric → cIndent）→ indent-for-tab-command（→ cIndent）→ previous-line → indent-for-tab-command（→ cIndent）。
- find-file: 読む → バッファ → ファイルを結び付ける → 窓に出す → `<mode>-hook`（根 → 子）→ after-change-major-mode-hook → find-file-hook（options-modes §2.5）。
- モードを変える: options-modes §2.3 の 8 段（バッファごとの値を消す → options を根から → 読み取り専用 → 色付けをやり直す → フック）。
- タイマー: コールバック → マイクロタスクを流し切る（await の続き）→ 描き直す（js-api §1.3・§3.8）。

### V8（WebView2）と JavaScriptCore で差が出うる所（事実）

| 所 | 事実 | 同梱の JS への影響 |
|---|---|---|
| `nem.platform` | 仕様どおり "win" を返す。同梱の 4 ファイルはこれで分岐し、AI の指示の文（ai-presets.js:18）・rg の場所（grep.js:8）・プレビューの CSS のフォント（markdown.js:238）・gradle と xcode（project-types.js:8・23）が mac と**意図して違う**（js-api §7・固有） | あり（仕様の上での違い） |
| ブラウザのグローバル | WebView2 の頁の大域は `window`。`window`・`document`・`location`・`top` は消せない（Web IDL の Unforgeable）。`name`・`status` などは代入を文字列にする setter。mac は素の `JSContext()` 1 つで、Web の名前は 1 つも無い（大域は ECMAScript の組み込み＋`nem`・`ne`・`console`。Scripting.swift:52・:440-448。mac-behavior.md §1）。§1.2 の 5 つは消せる | 同梱の 5 本は即時関数の中だけで名前を作り、大域へは `globalThis.<名前> =` の代入だけ（c-family.js:138-140・markdown.js:383。通読で確認）なので当たらない。利用者の JS がトップレベルで `var name`・`var location`・`function top` などを書くと違う（location は頁を移る）。WebView2 の側は B8 で測った（上の賭けの表） |
| nem.* の誤りの形 | hostObjects の例外は WebView2 の文言と型で JS に届く。js-api §2.2 は `String(e)` が `Error: <nem の文言>` であることを求める（台本 18 #9） | 包みが `{ok: false, error}` を受けて JS の中で `new Error(文言)` を投げれば同じ。B5 |
| 値の変換 | JSON.stringify は NaN・Infinity を null にし、関数のプロパティを落とす。3.0 と 3 は区別しない。mac は向きで違う: `nem.call` の引数の小数は誤り `<名前>: 引数 <道> の 1.5（数は整数だけ）`、defineCommand の戻り値と setOption の値の小数は**黙って null**（Scripting.swift:197-210・:248-251・:434-435） | 包みが JSON にする前に、引数の側だけ小数・NaN・Infinity を探して同じ文言の例外にし、戻り値の側は null にする。型付きの引数（gotoChar の整数など）の端の値は JSC の橋が決めるので、../external/nem.mac/docs/spec/conformance-js-engine.md の台本で記録してから合わせる |
| 1 回の nem.* の費用 | JavaScriptCore は同じプロセスの中の呼び出し。WebView2 は別プロセスへの同期の往復で 1 回 0.12 ms（performance.md:1005） | 結果は同じで、待ち時間が違う。markdown.js:356-360 の見出し探しは 1 行ごとに lineCount（:357）と lineText（:358）の 2 回を呼ぶので、1 万行で約 2.4 秒（見積り）。B2 |
| 入れ子の中のマイクロタスク | 入れ子（JS → nem.call → JS のコマンド）の中ではスタックが空でないのでマイクロタスクは流れない。mac のソースは自分で流さず（drain の呼び出しが無い）、JSC が一番外の API 呼び出しから戻るときに流す。async のコマンドの判定は `catch` を付けた直後の 1 回（watchPromise・Scripting.swift:150-164） | 見立て: mac も入れ子の中では「戻る前の失敗」にならず、null を返して後でエコー `JS error（async）: …` に出る（js-api §1.3 と食い違う。外から呼ぶと誤りになるのは selftest :1785 で確か）。未測定なので ../external/nem.mac/docs/spec/conformance-js-engine.md の台本で記録する。B4 |
| 入れ子の内側の例外とエコー | mac は JS の外へ出た例外を**どの深さでも** exceptionHandler がエコー `JS error: …` に出す。内側の失敗を外の JS が catch してもエコーに残る。入れ子の JS コマンドの失敗は外では `Error: JS error: Error: <文言>`（Scripting.swift:54-57・:140-148・:211-218） | 包みも入れ子の各段でエコーに出す。js-api §2.2 に無いので、記録の後に仕様へ足すかを未決として挙げる |
| プレビューの明暗 | markdown.js:263 は `prefers-color-scheme: dark` で色を変える | WebView2 の PreferredColorScheme を nem の明暗に合わせる（mac の WebKit が外観に従うのと同じ） |
| highlight のクラス名 | 同じ見た目の顔は名前の順で最初の名前になる（options-modes §3.5） | 顔の既定の見た目が 1 つでも違えばクラス名が変わり、markdown.js:260-270 の色が変わる。顔の表は spec-diff の faces で一致させる |
| 例外の文言と `e.stack` の形 | エンジンが作る文（例 `Cannot read properties of undefined` と `undefined is not an object`）が違う。仕様は接頭辞を必須、後ろを固有とする（§2.2）。load-file の「N 行目」は mac では例外の **`line` プロパティ**（JSC の Error が持つ。stack は読まない。Scripting.swift:68）。V8 の Error に `line` は無い | エコーの文が違う（固有として許されている）。行は WebView2 の例外の詳細か stack から取り、mac と同じ数にする |
| 末尾呼び出し | JavaScriptCore は strict mode で末尾呼び出しを最適化し、V8 はしない。スタックの深さの上限も違う | 同梱の JS は深い再帰をしない。利用者の JS では RangeError の出方が違いうる |
| Unicode と ICU の版 | 正規表現の `\p{…}`・`toLowerCase`・`trim` の空白の集合はエンジンの Unicode の版による。charCount と位置は中核（Windows の icu.dll）で数える（W-13 と同じ問題） | 新しい絵文字などの境目でだけ違いうる |
| Date・Intl・`toLocale*`・`localeCompare` | ICU のデータと既定のロケールの扱いがエンジンで違う。`Date.parse` の非標準の書式の受け方も違う | 同梱の JS は使わない。利用者の JS では違いうる |
| 正規表現の機能 | 後読み・後方参照・非 ASCII の範囲（`u` なし）は両方にある（§1.1 の表） | 無い |
| 文字列の単位 | どちらも UTF-16。`.length` と書記素の食い違いは両方で同じ（§3.0） | 無い |

### プレビューと画面の見た目

- 画面（バッファ・モードライン・ミニバッファ・補完）の見た目は、中核が作る「描画の写し」（行ごとの文字と顔の区間・カーソル・モードラインの文字）で決まる。ここを nem.mac と同じにすれば、違いは OS の描き方（フォントの形・`named` の色の実際の値。platform §1 で固有）だけになる。
- **mac で決まっている事（ソースから読んだ。全部 `docs/mac-behavior.md` §4）:** 顔の既定と色の解決（16 色の表、0・7・15 の明暗の切り替え、太字の 0〜7 は明るい側、256 色）、1 行の色付けの重なり（コメント・文字列・数・語の走査で塗った字は patterns で塗らない。patterns は宣言の順）とコードブロックの背景の重ね、背景の順（色付け → 領域 → isearch）、領域は選んでいる窓だけ、isearch は今の一致 1 つだけ、カーソルは選んでいる窓で塗りの箱・他は枠、**モードラインの正確な形**（`" U:--  名前    All  L1  C0    (モード)"`。C は行頭からの書記素の数）、ミニバッファは `プロンプト＋入力＋知らせ`（` [No match]` など）、補完は `*Completions*` という普通のバッファ、エコーは最後の message 1 つ、既定のフォントは等幅のシステムフォント 13pt と行の高さの式。
- **格子は無い:** mac の普通のバッファは CoreText の字形の幅で置き、折り返さず、横のスクロールも無い（はみ出しは切る）。全角を 2 桁に置く格子は端末のバッファだけ（FrameView.swift:282-292）。だから「桁で比べる画面の格子」は mac に相手が無い。比べるのは行ごとの文字と書記素の区間の顔で、x の位置・画素・システムの色の実際の値は比べない。（**2026-12-01 追記: nem.mac が画面の章 `display.md` を出し、文章のバッファも桁のマス目になった。この項の字幅の話は当時の nem.mac の記録で、今の形は上の「描画」の項と display.md が正。**）
- プレビューは markdown.js が作る HTML を、mac は WebKit、nem.win は WebView2（Blink）で描く。mac は別の窓（`Preview: <名前>`・本体の右）に HTML をそのまま出し（CSS を足さない・baseURL はバッファのディレクトリ）、暗い表示は WebKit が外観に従うだけ、0.25 秒待って作り直し、スクロールの位置を保ち、リンクは外のブラウザで開く（Preview.swift）。HTML の文字列は同じにできるが、描かれた画素はエンジンとフォント（markdown.js 自身が OS で分ける）で違う。これは事実で、画素の一致は条件にできない。

### 確かめ方（完了の判定に入れる）

1. **同じ JS・同じ入力で、機械で比べる。** 台本（conformance の形）に「同梱の JS と例の init.js を読んだ状態でキー・call を流す」段を足し、比べるのは ① 戻り値 ② `buffer-string`・`point`・`buffer-info`・`current-message`・`*Completions*` の中身 ③ 色付けの区間（書記素の位置で。期待値は mac-behavior.md §4 の規則から決める）④ 画面の文字（モードライン・ミニバッファ・エコーの文字列、カーソルと領域と isearch の書記素の範囲。**桁の格子では比べない**）⑤ `preview-buffer` の HTML の文字列。（**2026-12-01 追記: nem.mac が画面の章 `display.md` を出し、文章のバッファも桁のマス目になった。この項の字幅の話は当時の nem.mac の記録で、今の形は上の「描画」の項と display.md が正。**）
2. **nem.mac 側に要る物はコードでなく台本 1 本だけ**（`external/nem.mac/docs/spec/conformance-js-engine.md`）: JavaScriptCore に依る所（入れ子の中のマイクロタスク・入れ子の例外のエコー・型付きの引数の端の値・大域の名前）を今の実行器の `call` 段で記録する。前の版の読み出しのコマンド 3 つと台本の段は、ソースから期待値を決められるので外した。それ以外の期待値は mac で今の口（①②）を記録するか、mac-behavior.md の事実から決める。
3. **nem.platform の枝**（ai-presets.js:18-39・grep.js:8-10・markdown.js:238-240・project-types.js:8・23）は、比べる前に両方の文字列を同じ印に置き換える（nem.win の比べる側でやる。mac の実行器は変えない）。それ以外の差は全部 FAIL。

## 今のコードの採否（今日ゼロから書いても、この形になるか）

| モジュール | 採否 | 理由 |
|---|---|---|
| NemCore: Value・Command（登録簿・call/run・引数の検査） | 残す | commands §2〜§6 の形そのもの（Command.h:31-52・checkArguments）。5a の見張り・入れ子の記録の条件・JS のコマンドも execute を通す、を足す |
| NemCore: KeyName・Keymap・Options・Modes・Hooks | 残す | 引き順・親子・フックが一致（Keymap.cpp:24-146・Modes.cpp:48-309・Hooks.cpp:20-91）。C++ に重複して持つ JS の宣言（Modes.cpp:519-553）は消す |
| NemCore: Buffer・StyleTable | 書き直す | 本文 1 本の文字列と全体の境界の表（performance.md の遅さの根）。書記素の位置で受け渡す API の形は保つが、**本文全体を 1 本で返す `text()` は残さない**。`.text()` を呼ぶ所（grep で NemCore 13・NemWin 3・NemScript 1 ファイル、約 38 か所。他の型を含み得る）は全部載せ替え |
| NemCore: Editor・Window・Frames | 書き直す | 中核のアクター化・本文の写しの比較（Editor.cpp:70-71）・窓とバッファのポイントの手の同期 |
| NemCore: Minibuffer・MinibufferCompletion・MinibufferHistory | 書き直す | 確定の口を窓が差し込む作り（Editor.h:217-218）。ミニバッファは中核の Buffer＋窓で閉じる |
| NemCore: Highlight | 書き直す | 行の木の番号に載せ替える（規則の解釈は流用してよい） |
| NemCore: RegexSearch・QueryReplace・SearchMacroCommands・Macros | 書き直す | 検索のたびに全文を写す・二乗の置換・独自の ArgValue と第 2 の JSON |
| NemCore: Coding・FileIO・Persist | 残す | 判定と保存が一致（Coding.cpp:94-243・FileIO.cpp:232-256）。~/.nem の書き込みは Persist の writeStateText（:129）1 つに寄せる |
| NemCore: Dired・Compile・Grep・ShellCommand・ProcessRunner・Help・SurvivalCommands・PartialEditCommands | 残す（載せ替え） | 根は一致（Dired.cpp・Compile.cpp:102-470・Grep.cpp:119-180・ShellCommand.cpp:51-128）。出力は働き手 → 中核の列へ。末尾の追従は目印で直す |
| NemCore: コマンドの本体（Builtins・EditingCommands・FileCommands・FeatureCommands・InteractiveCommands・FrameCommands・MouseInput） | 載せ替え | 形はコマンドの面のまま。`text()` を使う所は新しい本文の API へ。Builtins・EditingCommands・FrameCommands（C-x 5 は対応中）は誰も通して読んでいない |
| NemCore: TerminalKeys・TerminalCommands／TerminalEmulator | 残す | TerminalKeys・TerminalCommands は全文で一致。TerminalEmulator は terminal §3.3・§3.4・§3.6 だけ一致を確かめ、残りは未確認。backtab・C-y・DECTCEM は直す |
| NemCore: TerminalSession | 書き直す | 新しい本文と幅の表 1 つに合わせる |
| NemCore: RemoteServer・AIPresets／nem-mcp | 残す | 手順・許可・名前の変換が一致（RemoteServer.cpp:194-310・McpBridge.cpp:60-169）。要求は中核の列へ。nem-mcp の小数で黙る所は直す |
| NemAssist: LLM・Secrets・Agent | 残す | 提供元・要求の形・鍵の保管が一致（LLM.cpp:66-100・258-329）。Agent は中核の状態機械に載せる |
| NemAssist: Json | 書き直す | Value と二重の JSON |
| NemScript: ScriptHost・Bootstrap.js.h | 書き直す | 内側の輪（ScriptHost.cpp:34-54・279-302）・入れ子の対策なし・間接 eval（Bootstrap.js.h:212）・ブラウザ由来の名前が残る |
| NemScript: Bindings・Loader | 残す（載せ替え） | nem.* の受け皿の表と読み込み順は一致（Loader.cpp:85-157）。中核のスレッドの JsPort に移す |
| 未確認（誰も読んでいない・grep だけ）: Faces・Registers・PartialEdit・Customize・ExternalTools・ExternalToolProbes・ExternalPrograms・SurvivalCard・ConPtyProcess・Http・ExternalAI・nem-agent・NemWin の Clipboard・Dpi・DropTarget・FileAssoc・JumpList・Theme・InstallCheck・PerfProbe・RuntimeStatus | 未確認 | 段ごとに spec-diff と台本で判定し、迷ったら書き直す |
| NemWin: main.cpp・Renderer・ViewModel・Tsf・Mouse | 書き直す | 窓に中核のロジック（キー列と 1 文字の読み取りの KeyDispatcher main.cpp:427-533・モードラインの組み立て ViewModel.cpp:271-291）・1 字ずつの DrawText・幅の表が別・前置き後の IME の迂回が未配線・ドラッグが無い |
| NemWin: KeyTranslate・Launch | 残す | OS の葉（全文・Launch.cpp:159-260 を読み手が照合）。Shift＋名前キーの `S-` と backtab・起動途中の要求の取りこぼし（Launch.cpp:329-330）は直す |
| nem-spec | 残す（道具） | registry と台本の実行器。新しい中核の組み立てに合わせる |
| nem-selftest | 物差しにしない | 残してもよいが、完了の判定には使わない |

## 作る順（各段の完了の判定は仕様の物）

| 段 | 中身 | 完了の判定 |
|---|---|---|
| 0 | 道具を持ち越す: install.bat・build.ps1・scripts/perf.ps1・snapshot.ps1・環境の隔離・nem-spec | 動く |
| 1 | 試作: 賭け B1〜B8（B7 の利用者の 1 分を含む）。中核の本体を書く前に | 上の表の合格。外れたら内側の輪に戻さず、止めて章と節を挙げて報告 |
| 2 | **境目の固定**（並列で書き始める前に、ヘッダーと型だけを書く。中身は書かない）: ① 本文の API（Text: 書記素の位置・行・UTF-16 の区間との変換・版の番号・差分の記録・ICU の境界）② 描画の写し（不変・版つき: 窓ごとの見える行の文字と顔の区間〈書記素の位置で〉・カーソル・モードライン・エコー・ミニバッファ・端末のカーソル。mac-behavior.md §4 の文字と書記素の区間の形。桁の格子にしない）③ 入力の列（事象の型: キー名・確定文字列・マウスの (窓, 行, 書記素)・窓の大きさ・JS から来た物・働き手の完了・外部の口の要求）④ JsPort のヘッダー（入口の種類・呼び戻しの id・折り返し `{"call": [種類, id, 引数]}`・誤りの形 `{ok, error}`・値の変換・包みの JS。JsHost は窓なしで立ち上がり、台本ごとに新しい realm を作れ、タイマーの時計を差し替えられること〈conformance.md §2 の 1・台本で仮の時計を使うため〉） | 4 つのヘッダーが段 1 の試作の結果と合い、段 3 以降の役がヘッダーだけを見て並列に書ける。**済（2026-11-30）: `include/nem/`・下の「境目（段 2）」** |
| 3 | 骨格: 中核のアクター＋描画の写し＋新しい描画の経路＋キー → コマンド＋M-x＋ミニバッファ（中核の中）。中身の無いコマンドは「未実装: 名前」 | spec-diff の必須 0（未実装は info）・台本 06・13・19 |
| 4 | 行の木・書記素の索引・取り消し・検索と置換 | 台本 01〜05・07・08・15・20・21、scripts\perf.ps1 で 10 万行の 1 打 p95 ≤ 50 ms・全置換 ≤ 1 秒 |
| 5 | JS の橋（本番）・同梱の JS・モード・色付け・字下げ | 台本 11・18、c-mode の TAB と C-c C-b、nem.mac で記録した JS の台本（../external/nem.mac/docs/spec/conformance-js-engine.md の 24-js-engine と mac-behavior.md の事実） |
| 6 | ファイル・文字コード・~/.nem・マクロ | 台本 09・10・12・16 |
| 7 | 外部の口・nem-mcp・AI・端末。既定の AI の提供元はこの段で決める | 台本 14・17、terminal §9 の terminal-screen の形 |
| 8 | 残すモジュールの機能（Dired・compile・grep・customize…）の載せ替え | spec-diff の必須 0 を保つ・features の各節 |
| 9 | OS 連携・メニュー・窓の見た目 | platform §1 の Windows の相当物 |
| 合格 | JS の同一性 | nem.mac で記録した JS の台本（上の「確かめ方」の ①〜⑤）が全部一致。段 5 から段ごとに回す |

## 決め方（見た目の確かめについて利用者に聞く事は無い。B8 の報告は段 1 の結果〈proto-results.md〉による）

- **決定済みとして扱う:** nem.platform の枝の違い（AI の指示の文・プレビューのフォント・rg の場所・gradle と xcode）。js-api §3.10・§7（固有）から導ける。比べる側で両方の文字列を同じ印に置き換える（上の「確かめ方」の 3）。
- **推奨どおり進めて事後に報告する:** JS の時間切れ（仕様は未実装・js-api §1.3。30 秒で WebView2 のプロセスを作り直してエコーに出し、同じ形を nem.mac にも入れるかは未決）。性能の目標値（performance.md の案: 1 打 p95 1 コマ、10 万行 p95 50 ms、操作 1 秒、打鍵の受け付け 300 ms）。
- **段 7 で決める:** 既定の AI の提供元（ai §3 の既定 `apple` は Windows に無い。W-18 は未決。推奨: `local-os` を未実装の名前で置き、既定は `ollama`）。
- **前の「利用者に聞く 1 つ」（nem.mac に読み出しの口を足してよいか）は無くなった。** ソースの分析（mac-behavior.md §4）で、画面の文字・顔の区間・プレビューの扱いはソースから期待値を決められ、mac の普通のバッファに格子が無いことが分かったため。残る nem.mac の台本 1 本（データだけ・../external/nem.mac/docs/spec/conformance-js-engine.md）は README「仕様とソースが食い違ったら」の手順の中の記録で、コードを変えない。（**2026-12-01 追記: nem.mac が画面の章 `display.md` を出し、文章のバッファも桁のマス目になった。この項の字幅の話は当時の nem.mac の記録で、今の形は上の「描画」の項と display.md が正。**）
