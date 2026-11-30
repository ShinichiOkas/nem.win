# 分かっている不具合（作り直し）

見つけたら 1 行足して先へ進む。調べ込まない。

| 番号 | 内容 | 根拠 |
|---|---|---|
| K-1 | B7（IME の保留）は未解決。利用者の指示で、保留を作らずに進む（2026-12-01）。中核が前置きのキーに返事をする前に次の字を打つと、IME に入りうる。本物の中核は速いので起きにくい見込みだが、確かめていない | `docs/proto-logs/b7-real-ime-1.log`〜`3.log` |
| K-FEAT-1 | compile・grep（役 E）は子プロセスを走らせる道（出力の取り込み・終わりの行・next-error の移動・grep の結果・g の再実行・kill-compilation）を一度も実行していない（実行する --drive の試験が作業環境の自動の権限判定で拒否された）。通したのはビルド・--dump-registry・M-x grep と M-x compile の問いが出るところまで。試す手: M-x compile で echo a.txt:1:3: error: boom（a.txt のある所で）→ C-x の次に ` 、M-x grep で語を打つ → M-g n | next/src/features/compile・grep |
| K-FEAT-2 | pattern を渡した grep（AI・MCP 向け）は中核のスレッドで終わるまで待つ（最大 shell-command-timeout 秒、その間は打鍵に応じない） | next/src/features/grep/Grep.cpp |
| K-FEAT-3 | コマンドが見つからないときの原因の文言（main の ExternalPrograms の missingProgram・W-28）は載せ替えていない。*compilation*・*grep* に cmd の出力は出る | next/src/features/compile/Compile.cpp finished |
| K-FEAT-4 | （解消・役 A）エラーの行の判定は行ごとに本文と正規表現を作り直し、終わりの件数・next-error は全行を中核のスレッドで走る。出力が大きいと打鍵が止まる見込み（未測定） | next/src/features/compile/Compile.cpp parseLine・countErrors・seekError |
| K-JS-1 | eval-expression は間接 eval なので、トップレベルの let・const が次の eval や後のファイルから見えない（mac は見える。var・function・globalThis への代入は見える） | next/js/worker.js evalSource |
| K-JS-2 | JS が 30 秒答えない（暴走）と realm を使えない扱いにし、以後の JS は全部誤りになる（作り直し JsPort::resetRealm は中核が呼ぶ。呼ぶ所はまだ無い）。WebView2 のプロセスが落ちた時も同じ | next/src/core/JsPort.cpp |
| K-TEXT-1 | 後ろ向きの正規表現の検索は行の頭から区切って走査する。前の行から始まり改行をまたぐ一致は、先頭からの走査と違うことがある。見つからないときは大きいバッファで走査を何度か繰り返す | next/src/text/Search.cpp search |
| K-TEXT-3 | コードブロックの背景は「中の顔+code-block」という名前の顔を setFace で足して表す。顔の一覧・customize・custom.json の @faces は名前に + を含む顔を除く必要がある | next/src/text/CoreHighlighter.cpp layered |
| K-SH-1 | 日本語入力（TSF）は本物の IME で未確認。組は実機で通った形（フック＋打鍵の供給を止める＋ITfKeystrokeMgr、テキストストアは proto/ime.cpp）。調べる時は NEM_SHELL_LOG に打鍵の振り分けと IME の出来事が出る（打った字が残る） | next/src/shell/Shell.cpp・ShellIme.cpp |
| K-SH-2 | （解消）プレビューの窓は Shell とは別のスレッドの窓（NemPreview）が出す | next/src/features/preview/window |
| K-SH-3 | （解消・役 W）文章のバッファは行ごとの整形をやめ、書記素か ASCII の続きごとの整形を覚えて桁に置く。打鍵の描画は画面の外の窓で p95 3ms 前後（`next\perf.ps1 -Select keys`、日本語を含む場面）。端末の格子は 1 字ずつ組むまま（未測定） | next/src/shell/ShellText.cpp |
| K-SH-4 | メニューの帯は暗い表示でも明るいまま | next/src/shell/Shell.cpp buildMenu |
| K-SH-5 | scripts/snapshot.ps1・perf.ps1 は古い src の exe 向けのまま（nem-next の測定は next/perf.ps1）。nem-next は NEM_SHELL_OFFSCREEN=1・NEM_SNAPSHOT=<bmp> で絵を撮れる | next/src/shell/Shell.cpp 冒頭 |
| K-SH-6 | 本物のキーボードの道（WH_KEYBOARD フック）は実行して確かめていない（積んだメッセージはフックを通らない。確かめたのは輪の側の同じ関数 takeKey）。OS のクリップボードの読み書きと、英字だけの問いで IME を閉じる書き込み（keys §7.2）も未確認 | next/src/shell/Shell.cpp |
| K-SH-7 | 窓に WS_EX_NOREDIRECTIONBITMAP を付けていない（architecture-win.md の案と違う）。Win32 のメニューの帯は GDI で描かれるので、付けると帯が出ない見込み（未確認） | next/src/shell/Shell.cpp createFrame |
| K-ED-2 | upcase-word・downcase-word・capitalize-word・redo は nem.mac でも未実装（registry.json implemented:false・台本 13）なので未実装のまま。矩形は nem.mac で保留で、コマンドが無い | external/nem.mac/docs/spec/commands.md §8 |
| K-ED-3 | dabbrev-expand と auto-fill は本文・行を書記素の並びに写して調べる（大きいバッファで遅い）。dabbrev は 200 万字を超える他のバッファを見ない。性能は未測定 | next/src/features/edit/Dabbrev.cpp・Fill.cpp |
| K-AI-1 | 鍵の要る提供元（anthropic・openai・gemini・grok）の通信と llm-set-api-key は未確認（利用者の資格情報マネージャーに触れる確かめはしていない）。偽の相手で確かめたのは ollama の道だけ。要求と応答の形は main の部品の載せ替え | next/src/features/ai/LLM.cpp・Secrets.cpp |
| K-AI-2 | （解消・役 A）next/deploy.ps1 は nem-next.exe だけを置く。nem-mcp.exe と nem-agent.exe は next/build にあるだけで out/next に届かない（役 A の持ち場） | next/deploy.ps1 |
| K-AI-3 | nem-next は普通に起動すると ~/.nem/nem.sock を開く（仕様どおり・入れてある nem と同じ場所）。先に開いた方が持ち、後の方は「外からの口を開けません: ほかの nem が … で受けています」。nem-next が持っている間は、登録済みの nem-mcp は nem-next につながる | next/src/features/remote/RemoteCommands.cpp |
| K-AI-4 | M-x ai の同期でないツール（grep・shell-command の待ち）の結果の扱いは未確認。sleep-for だけは止めずに待つ。AI のツールは呼んだ時の作業のバッファに働く（ai.md §8 の W-17 の後半は未決） | next/src/features/ai/AiCommands.cpp executeTools |
| K-PV-1 | （解消・役 V）編集画面の表は Mac の仕様 display.md §6（nem.mac 0bd73ac）で両版とも桁をそろえて見せる。プレビュー（C-c C-c p）は別の物で変えていない | next/src/core/Tables.cpp・external/nem.mac/docs/spec/display.md |
| K-PV-2 | プレビューのリンクで開くのは http・https・mailto と、実行されない種類のローカルのファイルだけ（Mac は何でも OS の既定で開く）。相対の参照で返すのは画像と CSS だけ。リンクを押して実際に開くところは未確認（試験の形では何も起こさない） | next/src/features/preview/window/PreviewWindow.cpp openExternally |
| K-PV-3 | 追従は 250 ms ごとに本文の版を見る形。大きい Markdown は作り直しのたびに全文を JS に渡し、写しにも HTML が載る（性能は未測定）。作り直しは頁の読み直しなので、ちらつきが出うる（画面に出した状態では未確認） | next/src/features/preview/Preview.cpp |
| K-PV-4 | 窓なしの実行（--drive・外の口だけ）では preview-buffer は true を返すだけで何も出ない（仕様は「未実装: preview-buffer（表示側が無い）」） | next/src/features/preview/Preview.cpp |
| K-CUST-2 | Ctrl+, で customize を開く口（メニュー「設定」・features §17 の固有の案）が無い。M-x customize で開く | next/src/shell/Shell.cpp |
| K-CUST-3 | custom.json が起動のときに読めなかった起動では、直しても保存しない（nem の起動し直しが要る。nem.mac は上書きする）。型の合わない値・読めない顔を保存で落とすのは nem.mac に合わせた（役 Z） | next/src/core/Options.cpp saveOptions |
| K-OS-1 | エクスプローラーの連携（プログラムから開く・右クリックの「nem-next で開く」・nemac:・最近使ったファイル）は実機のレジストリでは未確認。試作の間は利用者が選んだ時だけ働く（next\install.ps1 -Register が置く印 nem-next.register か NEM_SHELL_REGISTER=1）。書く中身は NEM_SHELL_REGISTER_DUMP=<file> で見られる。登録を消す口は next\install.ps1 -Unregister（nem-next --unregister-shell）。確かめは消すはずの中身の書き出しと NEM_NO_SHELL_REGISTER で何もしないことまでで、実際のレジストリでは消していない | next/src/features/os/ShellIntegration.cpp |
| K-OS-2 | ジャンプリストは OS の自動の「最近」だけ。W-25 の固定タスク「新しい窓」は付けていない（引数なしの 2 つ目の起動は spec files-state §4.2 では「前に出すだけ」で、新しい窓にならないため） | next/src/features/os/ShellIntegration.cpp |
| K-OS-3 | Windows の検索と、共有を受ける側（ShareTarget。パッケージ ID が要る）は未着手。ドラッグ＆ドロップ（ファイル・テキストの受け口、外へのドラッグ）と共有の画面は実機では未確認。端末の char モードへのテキストのドロップは未実装（エコーで知らせる）。ミニバッファや分けた窓へ落とした時の位置も未確認 | next/src/shell/ShellDrop.cpp・Shell.cpp onDropText |
| K-OS-9 | 通知は実際に出していない（NEM_OS_DUMP の書き出しの口だけで、compile・grep・AI を走らせていないので呼び出しの道は未確認）。トーストはパッケージ ID の無い exe では HKCU の AppUserModelId の登録で出る見込み（未確認。登録を選んでいなければタスクバーの点滅だけ）。押しても nem は前に出ない見込み。短い compile・grep でも前面でなければ知らせる。nem.mac は通知を出さない（Windows 側の追加） | next/src/shell/ShellWinRt.cpp・Shell.cpp doNotify |
| K-OS-10 | 外へのドラッグのため、選んだ範囲の字の上を左ボタンで押した時は、離すまで（または引くまで）中核へ送らない。nem.mac は範囲の中から引くと選び直しになるが、nem-next は文字を外へ出す（Shift・Ctrl・Alt を押していれば今まで通り）。端末のバッファは対象外。nem から出した文字を nem の窓（別のフレームも）に落としても何も入れない（nem の中での移動・コピーは無い） | next/src/shell/Shell.cpp onRegion |
| K-OS-4 | 起動の後に引数のファイルが開くまで、まっさらな LOCALAPPDATA の試験では数秒かかった（JS の場の立ち上げの後に開く。仕様の順どおり。性能は未測定） | next/src/core/Core.cpp run |
| K-OS-5 | マウス: 2 回押しの語の判定は IsCharAlphaNumericW（サロゲートの字は全部語とみなす）。文章の窓の最後の表示行より下を押すと、最後の表示行のその桁（nem.mac と同じ。役 W）。確かめは --drive の mouse の手と、自分の画面の外の窓へのマウスのメッセージ（2 回押し・ドラッグ・窓の外へのドラッグ・横送りの行・ミニバッファ）。実物のマウス・拡大率の違う画面・IME の変換中のクリックは未確認 | next/src/core/View.cpp handleMouse |
| K-PV-5 | 窓の試験で 1 回だけ（00:54・メモリが逼迫した時間）、プレビューの窓が出なかった。打った字を足す回だったのにバッファは未変更のまま終了しており、積んだ打鍵が届いていない見込み（プレビューの窓の側とは限らない）。原因は未調査。同じ版のその後の起動では出た。再発したら NEM_SNAPSHOT で主窓を撮ると切り分けられる | next/src/shell/Shell.cpp |
| K-TERM-1 | 端末の全角の判定が中身（termCharWidth・terminal.md §3.7）と窓の格子（ShellRender の isWide）で別の表。絵文字・一部の記号で桁がずれうる | next/src/shell/ShellRender.cpp isWide |
| K-TERM-2 | 端末の顔は「term:…」という名前で顔の表に足す。顔の一覧・customize に出うる。真色を大量に使う出力では顔が増え続ける（引くのは順に比べるので遅くなる・番号は 16 ビット）。打ち消し線は描かない | next/src/features/terminal/Terminal.cpp faceName |
| K-TERM-3 | 端末の日本語の変換中の表示・マウス・色の見え方は実の窓で確かめていない（確かめたのは窓なしの --drive） | next/src/features/terminal/Terminal.cpp |
| K-SPEC-1 | external/nem.mac の scripts/spec-diff.py は `--allow <ファイル>` を渡すと使い方を出すだけ（引数の数を数えるのが allow のパスを除く前）。nem.mac への直しの提案。next/conformance.ps1 は固有の分を自分で除く | external/nem.mac/scripts/spec-diff.py main |
| K-OS-6 | 最初の窓の位置と大きさは %LOCALAPPDATA%\nem-next\window.txt に覚える。画面の外の試験の形で大きさの保存と復元だけを確かめた（実際の画面の位置・最大化・複数の画面・拡大率の違う画面は未確認） | next/src/shell/ShellPlacement.cpp |
| K-CUST-4 | 起動の知らせの「読めなかったもの:」はファイルごとに別の項目で出る（仕様は 1 つにコンマ区切り。files-state §1.3）。読めない custom.json も知らせに入れる（options-modes §1.6 の読みは黙る） | next/src/core/Startup.cpp |
| K-OS-7 | Windows の終了と未保存（W-29）は、自分の画面の外の窓へ WM_QUERYENDSESSION／WM_ENDSESSION を送って確かめた（未保存なしは 1・ありは 0 で理由が OS に登録・取りやめで下りる・エコーに理由）。実際のシャットダウン・サインアウトの画面は未確認。打った直後で中核がまだ処理していない打鍵は、最新の写しに入らない。OS の画面で「このまま続ける」・強制の終了は止められない | next/src/shell/Shell.cpp onQueryEndSession・next/src/core/View.cpp sessionEndBlockReason |
| K-SPEC-2 | nem-next --conformance は自分では隔離しない（NEM_HOME・USERPROFILE・LOCALAPPDATA は next/conformance.ps1 が一時フォルダに向ける。conformance.md は実行器が守ることとしている）。素で起こさない | next/src/app/Conformance.cpp |
| K-SPEC-3 | next/conformance.ps1 は実行のたびに %TEMP%\nem-next-spec-<pid> が残ることがある（終わった直後は消せず、黙って残す。後からは消せる） | next/conformance.ps1 finally |
| K-SPEC-4 | js-api §3.4 の nem.highlight の例は f-type だが、見た目が同じ顔は名前の順で先の物になる（Mac の Highlight.swift highlightHTML を読むと f-builtin になりうる。nem.win も同じ。Mac では実行して確かめていない）。nem.mac への文書の直しの提案 | external/nem.mac/docs/spec/js-api.md §3.4 |
| K-M-1 | （解消・役 Q）set-option の値の問いは `Set <名> to (<型>, now <今の値>): ` で入力は空。終わるとエコーに `<名> = <値>`（--drive で fill-column に 20・33 を打って確かめた） | next/src/features/customize/Customize.cpp |
| K-OS-8 | （解消・役 Q）横に送っている長い行は、前の送り量でカーソルが見える間は送りを変えない（押した字が動かない。自分の画面の外の窓へのマウスのメッセージで、同じ所を 2 回押して同じ位置・引くと続いた範囲・2 回押しのメッセージでその語が選ばれることを確かめた。実物のマウスは未確認） | next/src/core/View.cpp（横のずれは display.md §3 の式。役 W が windowShift を置き換えた。置き換え後も、横にずれた行を押すと字は動かずカーソルが押した字へ移ることを画面の外の窓へのマウスのメッセージで確かめた） |
| K-MCP-1 | （解消・役 A）外の口・M-x ai のツールの説明文が mac と違うコマンドが 11 個（auto-fill-mode・describe-key・describe-key-briefly・describe-mode・get-option・list-options・mode-info・read-only-mode・save-options・set-option・where-is）。中核が登録簿の doc を上書きしている。引数の形は一致 | next/src/core/Keymap.cpp・Modes.cpp・Options.cpp |
| K-MCP-2 | sleep-for の本体（キー・M-x・JS・call-command）は中核のスレッドで待つ。タイマーは回るが、待つ間は画面を描き直さず打鍵も処理しない。外の口と M-x ai は止めずに待つ | next/src/features/remote/RemoteCommands.cpp |
| K-MCP-3 | NEM_SOCKET に名前付きパイプ（\\.\pipe\…）を与える形は未対応（口は AF_UNIX だけ・remote-mcp.md §6） | next/src/features/remote/RemoteServer.cpp |
| K-N-2 | （解消・役 Q）ミニバッファの窓を C-x o の輪に入れた。`*Completions*` に居る間の C-g は Quit だけで閉じず、打鍵はその窓に向く。C-x o で入力へ戻る。ESC ESC ESC（前から効いていなかった・M-ESC の後の ESC を前置きに取っていた）も直した。開いている間にマウスで押した窓も選べる。閉じた時に戻るのは、ミニバッファの窓から移った先の窓（nem.mac の selectWindow）。確かめは --drive の自動の打鍵と mouse の手（実物のマウスは未確認） | next/src/core/Run.cpp otherWindow・Keymap.cpp KeyDispatcher |
| K-N-4 | 【再現せず・役 Q】画面の外の窓で ファイルを開き → customize-external-tools → quit-window → 新しいフレーム を 3 回（外の口）と、q を字で送って新しいフレームの後にフレームの作成・削除・分割・状態の画面を乱数で 150 手 × 4 回、どれも落ちない（c654943 のビルド）。元の観測は空きコミット 0.6 GB の 1 回だけ。メモリが逼迫した状態は再現していない（試したのは空きが十分な時）。コードで読んで、写しの反映中に反映がもう一度入っても壊れないようにした（再現はしていないので原因かは不明） | next/src/shell/Shell.cpp applySnapshot |
| K-PV-6 | 編集画面の表（display.md §6）の速さは未測定。見えている行が `\|` を含むと、その行を含む塊（`\|` を含む行の続き）を本文の版ごとに 1 回読む（塊の行の数に比例） | next/src/core/Tables.cpp |
| K-PV-7 | 編集画面の表（display.md §6・役 V 2026-12-01 03:00）: 画面の外の窓の撮影と自作の台本で、§6.3 の例・寄せ・字下げ・閉じないセル・コードブロック・§6.4 の横送り・押下・窓の分割・領域・顔 table の色・打ち直しの桁揃えを確認（台本は next/tests/display-table。next\\conformance.ps1 -SkipRegistry -ScriptDir next\\tests\\display-table）。**未確認**: 表の行での日本語の変換中（コードを読んだだけ。区切りの行の - の埋めを未確定の幅だけ後ろへずらす直しも画面では未確認）・isearch の一致が表に重なる時（領域と同じ描き方）・暗い表示・実物のマウス。22-display の台本に表の手順は無い。国旗の絵文字は Windows のフォントに字形が無く英字 2 つの形で出る（桁は 2 で表はそろう） | next/src/core/Tables.cpp・external/nem.mac/Tests/ui/markdown-sample.md |
| K-PV-9 | （解消・ffec283〈役 Z: nem.insert は打鍵の経路〉の後に役 V が確認）nem.mac の Tests/ui/display-table-scroll.js を中身のまま（ファイルの道だけ絶対にして）init.js から流すと、M-h の行の末尾へ行き、その表だけが横にずれる（直す前は nem.insert が本文に入った） | external/nem.mac/Tests/ui/display-table-scroll.js |
| K-PV-8 | プレビューの窓の普通の道は、窓を覆った状態（NEM_PREVIEW_CLOAK=1）で、置き場が作業領域の内側・焦点と前面を取らないことまで確認。nem が前面の時に前へ出す手順・右隣に並ぶ見え方・拡大率の違うモニタへの移動は未確認 | next/src/features/preview/window/PreviewWindow.cpp |
| K-SH-8 | 窓の撮影でメニューの帯が写らない・一部だけ写ることがある（0e8d355 と a67c58b を同じ条件で 4 回ずつ撮ると、どちらも 3 回は帯が白で 1 回は 4 つ。a67c58b の後退ではない。撮影の道だけか実の窓でもかは未確認） | next/launch-check.ps1 の撮影（役 A）。**調べた結果（役 T・bb5c18b・02:12）: 再現しない。** 撮影の前の待ち 100ms で 8 回・2500ms で 8 回・6000ms で 4 回、20 回すべて帯の 4 項目が写った（代表 1 枚を目で確認・残りは帯の行の暗い画素の数が同じ）。コードは、メニューを CreateWindowExW の時に全項目ごと付けて後で作り替えず、WM_NC* は処理せず DefWindowProc に任せている（next/src/shell/Shell.cpp）。直す所は見つからず、コードは変えていない。実の窓で起きるかは未確認のまま。また欠けたら、その時の撮影の引数を添える |
| K-DISP-1 | 画面（display.md・役 W）で**未確認**: 本物の IME での未確定の表示と候補窓の位置（撮影は手元の一時の差し込み口で描画だけを見た）・実物のマウスと横ホイール・等幅でないフォントを font-family に指定した時・暗い表示・拡大率の違う画面・**端末のバッファ**（写し・押下・描画の道に手が入り、2 桁の判定は桁の計算と同じ表に替えた。端末を走らせる試験は役の決まりで走らせていない） | next/src/shell/ShellText.cpp |
| K-DISP-2 | IME の変換中の文節の太い下線（display.md §7 推奨）が無い（TSF の表示属性を読んでいない。全体が細い下線） | next/src/shell/ShellIme.cpp |
| K-DISP-3 | とても長い 1 行（数 MB）は、描くたびに行の全部の桁を置き直す（未測定） | next/src/core/Display.cpp ScreenLines::line |
| K-DISP-4 | 窓の先頭は「行の番号と、その中の何番目の表示行か」で持つ（nem.mac は本文の位置の目印）。窓の幅を変えた時や、先頭より上をほかの窓で書き換えた時は、見える先頭がずれることがある | next/include/nem/core/Editor.h Window::top |
| K-DISP-5 | 10 万行の .md の M->（初回）が 520〜820 ms（前の記録は直し後 165・起動版 02:00 で 160）。**時間は色付け**: 一時に入れた計り（8e31460・--drive）で、表示行の置き方 0.1 ms に対し `highlighter_->spans(先頭の行, 行の数)` が 818.8 ms（呼び方は役 W の作り直しで変えていない）。前の行の状態を求める所（d37c14d の省き方）が効かなくなった見込み（同じ間に上がった nem.mac の markdown.js か Highlight の変更。どちらかは未確認）。同じ測定の .txt・.js・.c の 10 万行は開く 38〜120 ms・M-> 3〜49 ms、打鍵は p95 11 ms 以下（next\perf.ps1 -Select big） | next/src/text/Highlight.cpp |
| K-DISP-6 | 桁に置く描画の費用: 日本語の多い 10 万行の .txt で、1 字の挿入が中央値 2.3 → 4.6 ms、C-f が 1.9 → 4.6 ms（うち描画 3.8〜3.9 ms。前の値は上の大きいファイルの表。.js は遅くなっていない）。1 コマには収まる。既定の窓の大きさでだけ測った（画面の全角の字が多いほど増える）。直しの候補は、送り幅の同じ全角の続きをまとめて描く（まだ入れていない） | next/src/shell/ShellText.cpp drawRow |
| K-M-4 | 【役 K】打鍵の道をコードで読んだ結果の未確認（本物のキーボードが要る）: 英語配列で日本語入力の入り切りに使う Alt+` が VK_KANJI でなく Alt＋VK_OEM_3 で届くと、nem が M-` として取り IME に渡らない見込み。日本語配列はいまの配列の字を使うので記号と「ろ」(VK_OEM_102) は通る見込み。Shift+0 だけは配列に字が無く、前置きの後・Ctrl/Alt つきでは英語配列の ) になる | next/src/boundary/ShellRules.cpp routeRawKey・next/src/shell/ShellKeys.cpp asciiBase |
| K-PERF-1 | 起動で時々、打鍵が効くまで約 6 秒（役 P が起動版 02:00 の写しで 7 回の中に 6035・6103ms）。役 U は再現できず: 起動版の写しを WM_CLOSE／強制終了 × 間隔 700ms／0ms（閉じてすぐ開く・落ちた後に開く）で約 110 回起こして最大 1.9 秒、その後の約 150 回で最大 3.0 秒。2〜3 秒の遅い回は、どれか 1 つの段で止まるのではなく WebView2 の制御と頁（子プロセスの起動）と後ろの段が全部伸びていた（ほかのビルドが並ぶ時）。6 秒の原因は未確認。手掛かり（未確認）: 道具は起こす直前に同梱の JS を一時フォルダへ写すので、書いた直後の JS の初回の読みが OS の側で約 5.9 秒止まる現象（docs/performance-next.md の「測り方の注意」）と同じ可能性がある。もう一度出たら perf.ps1 が 2 秒を超えた回の全部の段を出す（js.<ファイル> の段で空くか、WebView2 の段で空くかで分かる） | docs/performance-next.md「起動の段」・next/perf.ps1 -Select startup |
| K-PERF-2 | 起動 → 打鍵が効くまでが旧版（397ms）より遅い。WebView2 の準備を窓と並べて先に始めて縮めたが（交互の測定で中央値 686→589ms。負荷の高い時）、まだ旧版より遅い。残りの大きい段は WebView2 の制御の作成（約 300ms）・頁（約 90ms。うち HTML を返してから relay.js を求めるまで約 80ms）・同梱の JS 6 本（約 40〜80ms。nem.* 1 回ごとに worker と中核を往復）。ブラウザの引数（--no-proxy-server・--disable-gpu・SmartScreen や背景の通信の停止・サイトの分離の停止）は、差が測定のばらつきの内で採っていない | docs/performance-next.md「起動の段」・next/src/jshost/WebView2Host.cpp・next/src/core/JsPort.cpp |
| K-PERF-3 | 速さは画面の外の窓で測った。画面に出した状態の打鍵 → 描き終わり（合成と垂直同期を含む）は未確認 | docs/performance-next.md |
| K-PERF-4 | 色付けの速さの直し（d37c14d。画面より前の行は状態だけ求める。起動版 02:00 に入った）は、飛んだ先の色の見え方を確かめていない（確かめたのは本文・検索・保存）。確かめ方: 複数行のブロックコメントとコードブロックのあるファイルで、M-> で直に飛んだ絵と、C-v で全部通ってから M-> した絵を NEM_SNAPSHOT で比べる | next/src/text/Highlight.cpp HighlightEngine::state・HighlightCache::lines |
| K-DATA-1 | CP932 で同じ字に符号が 2 つ以上ある字（NEC 13 区・NEC 選定 IBM 拡張）は、編集していない行も保存でバイトが変わる（字は同じ。確かめた: 87 90→81 e0・ed 40→fa 5c。87 54 は変わらない）。開くときの知らせは無い | next/src/core/Coding.cpp（Windows の 932 の表・役 S） |
| K-DATA-2 | 保存は確かめずに上書きする: 開いた後に外で書き換わったファイル（FileIO の modifiedOutside はどこからも呼ばれない）・write-file と「File to save in:」の既存のファイル。kill-buffer も未保存を確かめない（W-16）。仕様と nem.mac（Editor.save）も確かめないので変えていない | next/src/core/Commands.cpp・external/nem.mac/Sources/NemCore/Editor.swift save（役 S） |
| K-DATA-3 | 改行が混ざったファイル（CR LF が 1 つでもあれば）は保存で単独の LF も CR LF になる（files-state §3.2 の仕様どおり）。CP932 として読めてしまうバイナリも同じ形でバイトが変わる | next/src/core/Coding.cpp normalizeLineEndings（役 S） |
| K-DATA-4 | 保存は一時ファイルとの置き換えなので、ファイルに個別に付けた権限（ACL）・代替データストリームは引き継がない（隠し・システムの属性は引き継ぐ）。シンボリックリンクは指す先へ書くようにしたが、リンクを作る試験はしていない（未確認）。長いパス（240 字以上）は開く・保存を確かめた。Dired・一覧など他の道の長いパスは未確認 | next/src/core/FileIO.cpp writeFileAtomic・osPath（役 S） |
| K-DATA-5 | nem.setBufferText をファイルのバッファに当てると、仕様どおり（js-api §3.4「書いた後は変更なし」）変更の印が下りる。打った分は C-/ で戻せるが、戻さないままだと終了もシャットダウンも確かめない。変えるなら nem.mac と仕様への提案 | external/nem.mac/docs/spec/js-api.md setBufferText・next/src/core/Editor.cpp setTextKeepingUndo（役 S） |
| K-DATA-6 | 正規表現の打ち切りの上限は本文の長さに比べて広げる（小さい本文は数秒で止まる。大きい本文で戻り読みが爆発すると分の単位で待ちうる。未測定）。色付けの正規表現（Highlight.cpp）には上限が無い。llm の置き換えの後の取り消し・ディスク一杯・2 つ目の起動の受け渡しは実行して確かめていない（受け渡しはコードを読んだだけ） | next/src/text/Search.cpp attach（役 S） |
