# nem.win の目標の構造（2026-11-30）

**結論**
1. **中核（NemCore）を UI スレッドから外し、専用のスレッドで動く 1 つのアクターにする。** UI スレッドは窓・入力・描画・WebView2 の受け口だけを持ち、内側のメッセージの輪は一切回さない。JS の答えは中核のスレッドが OS の待ちで待ち、入れ子（JS → nem → JS）は「この関数を呼べ」を JS へ返す折り返し（トランポリン）で解く。これで js-api.md §1.3・§2.2・§3.2 の同期の意味を、W-2（WebView2）のまま満たせる見込み。ただし賭けが 6 つあり、試作で先に確かめる。
2. **本文は行を単位にした平衡木に置き換える。** 書記素・行・UTF-16 の長さを節ごとに持ち、境界は編集した行だけを OS の ICU で切り直す。取り消しは差分だけ、検索は木の上で直接、描画は行ごとのグリフの並びのキャッシュにする。
3. **今のコードから残すのは、仕様の形を持つ純粋な論理（コマンドの面・キー・モード・文字コード・機能の本体・外部の口・AI の通信）と OS の葉だけ。** 本文・Editor・ミニバッファ・検索・JS の橋・窓・描画は書き直す。

基準: `external/nem.mac/docs/spec/*`（abb8b0b）・`docs/architecture.md` の AD-1〜AD-6・CLAUDE.md の「プロジェクトのコア」・W-1・W-2。decisions.md の W-3 以降の「仮」は引き継がない。測定の事実は docs/performance.md による（利用者の役の測定）。読むだけで書いた設計で、試作はしていない。

## 目標の構造

```
UI スレッド（薄い。中核のロジックを持たない）
  Shell    : HWND・DirectComposition＋DXGI flip model＋D3D11＋ID2D1DeviceContext。中核が出す「描画の写し」を描くだけ
  Input    : WM_KEYDOWN/WM_SYSKEYDOWN → キー名（keys.md §2）・TSF（未確定は描き、確定文字列は中核へ）・マウス → 格子の (行, 桁)
  OS       : メニュー・D&D・ジャンプリスト・関連付け・通知・クリップボード → どれもコマンドを名前で呼ぶ（AD-1）
  JsHost   : WebView2（非表示・STA）。ExecuteScript を出し、hostObjects.sync の呼び出しを受けて中核へ中継する
        ▲ 描画の写し（不変・版つき）          │ 入力の列・JS の答え・窓の大きさ（行と桁）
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
| JsPort（中核）＋ JsHost（UI） | nem.* の受け皿・呼び戻し・折り返し・タイマー（中核が持つ） | WebView2（UI 側だけ） | js-api §1〜§6、AD-5 |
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
- **入れ子は折り返しで解く。** JS が `hostObjects.sync` で nem.* を呼ぶと、UI はそれを中核へ渡して答えを待つ（OS の待ち）。中核がその途中で JS を要したら、答えの代わりに `{"call": [種類, id, 引数]}` を返す。JS 側の `inv()` はそれを受けて関数を呼び、結果を `H.invoke("resume", …)` で返す。中核は自分のスタックのまま続く（中核が別スレッドなので fiber も要らない）。c-family.js の c-insert-block（JS → newline → JS の字下げ）がこの形で通る。
- **マイクロタスク:** JS 側の入口の包みが関数を呼んだ後、MessageChannel の 1 手で「流し切った」ことを知らせ、そこで Promise の状態（戻る時点で失敗か）を判定する。ブラウザ由来のタスクの源（setTimeout・setInterval・fetch・XMLHttpRequest・queueMicrotask）は起動時に消すので、間に割り込むものは無い。nem.setTimeout は中核がタイマーを持ち、時刻に JS を呼ぶ（入口 5）。
- **classic script:** 読み込みは間接 eval でなく ExecuteScript（または script 要素）で評価する。トップレベルの let/const が後のファイルから見える。
- **時間切れ:** 仕様は未実装（§1.3）。この作りでは暴走しても UI は止まらない。打ち切りは WebView2 のプロセスの作り直しでできる（下の「利用者に決めてもらう事」）。
- **満たせない必須は、今のところ見つかっていない。** 賭けが外れた場合は、その時点で章と節を挙げて報告する。

### 2. 位置の単位（書記素）と大きいファイル・描画・起動

事実（docs/performance.md）: 10 万行で 1 打 185〜255 ms（全体の境界の作り直し）、境界の表 75 MB、全置換と取り消しは件数×大きさ、日本語は 1 字ずつの DrawText で 1 コマ約 28 ms、JS の 1 往復 約 1.5 ms、起動は WebView2 の準備 約 310 ms と Direct2D の装置の作成 223 ms。

解き方:
- **本文:** 行を葉にまとめた B+ 木（葉は UTF-16 の塊）。節に UTF-16 の長さ・書記素の数・行の数の合計を持つ。書記素の位置 → (行, 行の中) は O(log n)。書記素は改行をまたがない（CR LF は行末の 1 書記素）ので、境界は**編集した行だけ** ICU で切り直し、行ごとに覚える。ASCII・かな・漢字だけの行は ICU を呼ばない速い道。
- **取り消し:** 差分（位置・入れた/消した文字列）だけを記録する。コマンドの前後で本文を写して比べない（版の番号で判定）。全置換は一致を 1 回で集め、新しい本文を 1 回で組み、取り消しは 1 件の束。
- **検索:** ICU の正規表現（uregex）を UText で木に直接当てる。本文を写さない。
- **色付け:** 行ごとの状態（jit-lock）を木の行の番号で持つ。描画のたびに JS を呼ばない（options-modes §3・AD-5）。
- **描画:** D3D11＋DXGI flip model＋DirectComposition＋ID2D1DeviceContext。行ごとに IDWriteTextAnalyzer で整形し、送りを格子の桁に合わせたグリフの並び（DrawGlyphRun）を行のキャッシュに置く。描くのは見える行の、変わった行だけ。桁の幅の表は中核に 1 つ（描画・端末・マウスで同じ表）。
- **大きいファイル:** 読み込み（文字コードの判定・変換・木の組み立て）は働き手のスレッドで行い、終わったら中核へ渡す。
- **起動:** WebView2 の環境の作成と描画の装置の作成を、プロセスの最初に裏で並べて始める。窓は即座に出し、テーマの背景色で塗る。JS の読み込みが終わるまでに来た打鍵は中核の列に残し、読み込み後に順に処理する（失わない・順を崩さない）。

### 先に試作で確かめる賭け（1 本の小さい試作で、中核の本体を書く前に）

| # | 確かめること | 合格 |
|---|---|---|
| B1 | hostObjects.sync の呼び出しが UI の普段の輪で届き、その中で UI が中核を OS の待ちで待てる（STA で問題が出ない） | 1 万回の往復で固まらない |
| B2 | 中核 → UI → V8 → UI → 中核の 1 往復の時間 | p95 で 1 ms 以下（TAB・electric の 1 打が 1 コマに入る） |
| B3 | 折り返しで入れ子が通る（c-insert-block と、JS から find-file を呼んで JS のフックが走る形） | 30 秒の待ちが起きず、順序が JavaScriptCore と同じ |
| B4 | MessageChannel でマイクロタスクを流し切った後に知らせられる | hanoi の await の連鎖・戻る時点で失敗した Promise が仕様どおり |
| B5 | ExecuteScript の評価が classic script（トップレベルの let/const が後から見える）・誤りの行番号が取れる | 台本 18 と js-api §2.2 の文言 |
| B6 | 起動: 窓と最初の描画が WebView2 を待たずに出る。D3D11/flip model の装置の作成の時間 | 最初の描画 ≤ 100 ms（案）、打鍵の受け付け ≤ 300 ms（performance.md の案） |

## 今のコードの採否（今日ゼロから書いても、この形になるか）

| モジュール | 採否 | 理由 |
|---|---|---|
| NemCore: Value・Command（登録簿・call/run・引数の検査） | 残す | commands §2〜§6 の形そのもの。5a の見張り・入れ子の記録の条件・JS のコマンドも execute を通す、を足す |
| NemCore: KeyName・Keymap・Options・Modes・Hooks・Faces | 残す | 読み手の照合で引き順・親子・フックが一致。C++ に重複して持つ JS の宣言（Modes.cpp:519-553）は消す |
| NemCore: Buffer・StyleTable | 書き直す | 本文 1 本の文字列と全体の境界の表（performance.md の遅さの根）。公開の API（書記素の位置）は残す |
| NemCore: Editor・Window・Frames | 書き直す | 中核のアクター化・本文の写しの比較（Editor.cpp:70-71）・窓とバッファのポイントの手の同期 |
| NemCore: Minibuffer・MinibufferCompletion・MinibufferHistory | 書き直す | 確定の口を窓が差し込む作り（Editor.h:217-218）。ミニバッファは中核の Buffer＋窓で閉じる |
| NemCore: Highlight | 書き直す | 行の木の番号に載せ替える（規則の解釈は流用してよい） |
| NemCore: RegexSearch・QueryReplace・SearchMacroCommands・Macros | 書き直す | 検索のたびに全文を写す・二乗の置換・独自の ArgValue と第 2 の JSON |
| NemCore: PartialEdit・Registers・Coding・FileIO・Persist | 残す | 書式と判定は仕様どおり（読み手の照合）。~/.nem の書き込みは Persist の 1 つに寄せる |
| NemCore: Dired・Compile・Grep・ShellCommand・ProcessRunner・ExternalTools・Help・Customize・Survival* | 残す（載せ替え） | 根は一致。出力は働き手 → 中核の列へ。末尾の追従は目印で直す |
| NemCore: TerminalEmulator・TerminalKeys・TerminalCommands・ConPtyProcess | 残す | VT の解析は純粋で一致。backtab・C-y・DECTCEM は直す |
| NemCore: TerminalSession | 書き直す | 新しい本文と幅の表 1 つに合わせる |
| NemCore: RemoteServer・AIPresets／nem-mcp・nem-agent | 残す | 手順・許可・名前の変換が一致。要求は中核の列へ。nem-mcp の小数で黙る所は直す |
| NemAssist: LLM・Http・Secrets・Agent | 残す | 提供元・要求の形・鍵の保管が一致。Agent は中核の状態機械に載せる |
| NemAssist: Json・ExternalAI | 書き直す／未確認 | Json は Value と二重の JSON。ExternalAI は誰も読んでいない |
| NemScript: ScriptHost・Bootstrap.js.h | 書き直す | 内側の輪（pumpUntil）・入れ子の対策なし・間接 eval・ブラウザ由来の名前が残る |
| NemScript: Bindings・Loader | 残す（載せ替え） | nem.* の受け皿の表と読み込み順は一致。中核のスレッドの JsPort に移す |
| NemWin: main.cpp・Renderer・ViewModel・Tsf・Mouse | 書き直す | 窓に中核のロジック（キー列と 1 文字の読み取りの KeyDispatcher main.cpp:427-533・モードラインの組み立て ViewModel.cpp:271-291）・1 字ずつの DrawText・幅の表が別・前置き後の IME の迂回が未配線・ドラッグが無い |
| NemWin: KeyTranslate・Clipboard・Dpi・DropTarget・FileAssoc・JumpList・Launch・Theme・InstallCheck・PerfProbe | 残す | OS の葉。コマンドを名前で呼ぶだけ。Shift＋名前キー・起動途中の要求の取りこぼしは直す |
| nem-spec | 残す（道具） | registry と台本の実行器。新しい中核の組み立てに合わせる |
| nem-selftest | 物差しにしない | 残してもよいが、完了の判定には使わない |

## 作る順（各段の完了の判定は仕様の物）

| 段 | 中身 | 完了の判定 |
|---|---|---|
| 0 | 道具を持ち越す: install.bat・build.ps1・scripts/perf.ps1・snapshot.ps1・環境の隔離・nem-spec | 動く |
| 1 | 賭け B1〜B6 の試作 | 上の表の合格 |
| 2 | 骨格: 中核のアクター＋描画の写し＋新しい描画の経路＋キー → コマンド＋M-x＋ミニバッファ（中核の中）。中身の無いコマンドは「未実装: 名前」 | spec-diff の必須 0（未実装は info）・台本 06・13・19 |
| 3 | 行の木・書記素の索引・取り消し・検索と置換 | 台本 01〜05・07・08・15・20・21、perf.ps1 で 10 万行の 1 打 p95 ≤ 50 ms・全置換 ≤ 1 秒 |
| 4 | JS の橋（本番）・同梱の JS・モード・色付け・字下げ | 台本 11・18、c-mode の TAB と C-c C-b |
| 5 | ファイル・文字コード・~/.nem・マクロ | 台本 09・10・12・16 |
| 6 | 外部の口・nem-mcp・AI・端末 | 台本 14・17、terminal §9 の terminal-screen の形 |
| 7 | 残すモジュールの機能（Dired・compile・grep・customize…）の載せ替え | spec-diff の必須 0 を保つ・features の各節 |
| 8 | OS 連携・メニュー・窓の見た目 | platform §1 の Windows の相当物 |

## 利用者にしか決められない事（推奨つき）

1. **JS の時間切れ:** 仕様は未実装（js-api §1.3）。推奨: 30 秒で WebView2 のプロセスを作り直してエコーに出す形を足し、同じものを nem.mac に提案する。
2. **既定の提供元:** ai §3 の既定は `apple`。Windows には無いので、そのままだと M-x llm・M-x ai が初期状態で失敗する（W-18 は未決）。推奨: `local-os` を未実装の名前として置き、既定は `ollama`。
3. **端末の F10:** keys §6.1 は F1〜F12 を端末へ送るのを必須とし、keys §3 の Windows 案は F10 をメニューに使う。推奨: char モードの端末では F10 も端末へ送り、メニューへはマウスで入る。
4. **性能の目標値:** performance.md の案（1 打 p95 1 コマ、10 万行 p95 50 ms、操作 1 秒、打鍵の受け付け 300 ms）を判定の値にしてよいか。推奨: この案のまま採る。
