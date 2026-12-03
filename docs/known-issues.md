# 分かっている不具合（作り直し）

**2026-12-01 から課題は GitHub Issues で管理する（https://github.com/ShinichiOkas/nem.win/issues）。このファイルは過去の記録で、追記しない。**

## 票と issue の対応

| 票 | issue |
|---|---|
| K-1 | #11 |
| K-FEAT-1 | 起票せず（確かめていないだけ） |
| K-FEAT-2 | #25 |
| K-FEAT-3 | 起票せず（解消・確認済み） |
| K-FEAT-4 | #33 |
| K-JS-1 | 起票せず（解消・確認済み） |
| K-JS-2 | #17 |
| K-TEXT-1 | （解消・#101）後ろ向きの正規表現は、一致の終わりがポイント以下のうち頭が最も後ろのもの（Emacs の re-search-backward）。ポイントの行から始め、見つからなければ範囲を倍に広げる。400 万字の区切りは無くなった（約 210 万字の本文で、無い語の探索は 45 ms・詰まった一致は 1 ms） | next/src/text/Search.cpp search |
| K-TEXT-3 | 起票せず（解消・確認済み） |
| K-SH-1 | 起票せず（確かめていないだけ） |
| K-SH-2 | 起票せず（解消・確認済み） |
| K-SH-3 | 起票せず（解消・確認済み） |
| K-SH-4 | 起票せず（解消・確認済み） |
| K-SH-5 | 起票せず（確かめの道具の注意・片付け） |
| K-SH-6 | 起票せず（確かめていないだけ） |
| K-SH-7 | 起票せず（未着手の機能・作りの案） |
| K-ED-2 | 起票せず（未着手の機能・作りの案）。nem.mac も未実装 |
| K-ED-3 | #32 |
| K-AI-1 | 起票せず（確かめていないだけ） |
| K-AI-6 | 起票せず（解消・確認済み） |
| K-AI-2 | 起票せず（解消・確認済み） |
| K-AI-3 | 起票せず（仕様どおり、または意図して違えた物） |
| K-AI-4 | #25（中核が待つ所。残りは確かめていないだけ） |
| K-PV-1 | 起票せず（解消・確認済み） |
| K-PV-2 | 起票せず（仕様どおり、または意図して違えた物） |
| K-PV-3 | 起票せず（確かめていないだけ） |
| K-PV-4 | 起票せず（解消・確認済み） |
| K-CUST-2 | 起票せず（未着手の機能・作りの案） |
| K-CUST-3 | 起票せず（仕様どおり、または意図して違えた物） |
| K-OS-1 | 起票せず（確かめていないだけ） |
| K-OS-2 | 起票せず（未着手の機能・作りの案） |
| K-OS-3 | 起票せず（未着手の機能・作りの案） |
| K-OS-9 | 起票せず（確かめていないだけ） |
| K-OS-10 | #13 |
| K-OS-4 | #29 |
| K-OS-5 | #14 |
| K-PV-5 | #23 |
| K-TERM-1 | 起票せず（解消・確認済み） |
| K-TERM-2 | 起票せず（解消・確認済み） |
| K-TERM-3 | 起票せず（確かめていないだけ） |
| K-TERM-4 | #21 |
| K-TERM-5 | 起票せず（解消・確認済み） |
| K-TERM-6 | 起票せず（解消・確認済み） |
| K-SPEC-7 | 起票せず（nem.mac の文書・道具・コードへの直しの提案） |
| K-SPEC-1 | 起票せず（nem.mac の文書・道具・コードへの直しの提案） |
| K-OS-6 | 起票せず（確かめていないだけ） |
| K-CUST-4 | 起票せず（仕様どおり、または意図して違えた物） |
| K-OS-7 | #4 |
| K-SPEC-2 | 起票せず（確かめの道具の注意・片付け） |
| K-REMOTE-1 | #6 |
| K-REMOTE-2 | 起票せず（解消・確認済み） |
| K-REMOTE-3 | 起票せず（未着手の機能・作りの案） |
| K-SPEC-3 | 起票せず（解消・確認済み） |
| K-SPEC-4 | 起票せず（nem.mac の文書・道具・コードへの直しの提案） |
| K-M-1 | 起票せず（解消・確認済み） |
| K-OS-8 | 起票せず（解消・確認済み） |
| K-MCP-1 | 起票せず（解消・確認済み） |
| K-MCP-2 | #26 |
| K-MCP-3 | 起票せず（解消・確認済み） |
| K-N-2 | 起票せず（解消・確認済み） |
| K-N-4 | #22 |
| K-PV-6 | 起票せず（解消・確認済み） |
| K-PV-7 | 起票せず（確かめていないだけ） |
| K-PV-9 | 起票せず（解消・確認済み） |
| K-PV-8 | 起票せず（確かめていないだけ） |
| K-SH-8 | 起票せず（解消・確認済み） |
| K-DISP-1 | 起票せず（確かめていないだけ） |
| K-DISP-2 | 起票せず（解消・確認済み） |
| K-DISP-3 | 起票せず（解消・確認済み） |
| K-DISP-4 | 起票せず（解消・確認済み） |
| K-DISP-5 | 起票せず（解消・確認済み） |
| K-DISP-6 | 起票せず（解消・確認済み） |
| K-DISP-7 | 起票せず（解消・確認済み） |
| K-DISP-8 | 起票せず（解消・確認済み） |
| K-M-4 | #12 |
| K-PERF-1 | #30 |
| K-PERF-2 | #29 |
| K-PERF-3 | 起票せず（確かめていないだけ） |
| K-PERF-4 | 起票せず（解消・確認済み） |
| K-PERF-5 | #27 |
| K-PERF-6 | #31 |
| K-PERF-7 | #28 |
| K-DATA-1 | 起票せず（解消・確認済み） |
| K-DATA-2 | #1、#2 |
| K-DATA-3 | #3 |
| K-DATA-4 | 起票せず（解消・確認済み） |
| K-DATA-5 | #5 |
| K-DATA-6 | #24 |
| K-X-1 | 起票せず（確かめていないだけ） |
| K-X-2 | #18 |
| K-SPEC-5 | 起票せず（nem.mac の文書・道具・コードへの直しの提案） |
| K-SPEC-6 | 起票せず（nem.mac の文書・道具・コードへの直しの提案） |
| K-AI-5 | #9 |
| K-TOOL-1 | 起票せず（確かめの道具の注意・片付け） |

票の番号が無かった不具合:

| 内容 | issue |
|---|---|
| 安全: 端末への貼り付けで、貼り付けの終わりを表す制御列を取り除いていない | #7 |
| 安全: API キーの入力欄で切り取った文字が、kill ring とクリップボードに入る | #8 |
| y/n や yes/no の問いで日本語入力が閉じず、y が変換中の文字になる恐れがある | #10 |
| git が無い PC の grep は、日本語（UTF-8）を見つけられない | #16 |
| ①②③ や ☎★ などの記号と罫線の字が、隣と重なるか途切れて見える | #19 |
| 明るいテーマで warning の色（黄）の字が白地で読みにくい | #20 |
| M-!・M-\| のコマンドが壊れた exe を起こすと、Windows のダイアログが出る見込み | #34 |

K-FEAT-4 は下の表で解消の印があるが、コードを読むと直っていないので起票した。

## 元の票（過去の記録）

見つけたら 1 行足して先へ進む。調べ込まない。

| 番号 | 内容 | 根拠 |
|---|---|---|
| K-1 | B7（IME の保留）は未解決。利用者の指示で、保留を作らずに進む（2026-12-01）。中核が前置きのキーに返事をする前に次の字を打つと、IME に入りうる。本物の中核は速いので起きにくい見込みだが、確かめていない | `docs/proto-logs/b7-real-ime-1.log`〜`3.log` |
| K-FEAT-1 | compile・grep・M-!・M-\| の本物の子を走らせる道（起動・引用・読みのスレッド・時間切れと中止で子を止める）は一度も実行していない（作業環境の自動の権限判定で拒否され、利用者の判断が出ていない）。子の出力と終了コードを受けた後の扱い（出力のバッファ・終わりの行・next-error・g・kill-compilation・戻り値）は偽の子（next/include/nem/FakeProcess.h・--drive の fake の行）で確かめた（役 Y・next/audit-features.ps1）。本物で試す手: M-x compile で echo a.txt:1:3: error: boom（a.txt のある所で）→ C-x の次に `、M-x grep で語を打つ → M-g n | next/src/features/compile・grep・terminal/ShellCommands.cpp・docs/spec-audit/features.md |
| K-FEAT-2 | pattern を渡した grep（AI・MCP 向け）は中核のスレッドで終わるまで待つ（最大 shell-command-timeout 秒、その間は打鍵に応じない） | next/src/features/grep/Grep.cpp |
| K-FEAT-3 | （解消・役 票の掃除が確認）道具が無いときの原因の文言は features/externaltools の missingToolNote で載っている（compile・grep・M-!）。確かめ: 偽の子の終了コード 9009 で M-x compile すると、エコーに「zzz-no-such-tool-nem が見つかりません（PATH）。M-x customize-external-tools」（本物の子は走らせていない・K-FEAT-1） | next/src/features/externaltools/Programs.cpp missingToolNote |
| K-FEAT-4 | （解消・役 A）エラーの行の判定は行ごとに本文と正規表現を作り直し、終わりの件数・next-error は全行を中核のスレッドで走る。出力が大きいと打鍵が止まる見込み（未測定） | next/src/features/compile/Compile.cpp parseLine・countErrors・seekError |
| K-JS-1 | （解消・役 Z）eval-expression のトップレベルの const・let・class は次の eval からも見える（宣言を含む本文は最後の式の手前までを classic script として読む。1 つの行の中で宣言の直後に改行も ; も無い式が続く形などは未確認） | next/js/worker.js evalValue |
| K-JS-2 | JS が 30 秒答えない（暴走）と realm を使えない扱いにし、以後の JS は全部誤りになる（作り直し JsPort::resetRealm は中核が呼ぶ。呼ぶ所はまだ無い）。WebView2 のプロセスが落ちた時も同じ | next/src/core/JsPort.cpp |
| K-TEXT-1 | （解消・#101・#15）後ろ向きの正規表現の検索は、一致の終わりがポイント以下のうち頭が最も後ろのもの。ポイントの行から始め、見つからなければ範囲を倍に広げる。400 万字の区切りは無くなった（約 760 万字の本文で、改行をまたぐ一致が正しく見つかる） | next/src/text/Search.cpp search |
| K-TEXT-3 | （解消・役 票の掃除が確認）「+」を含む内部の顔は customize の一覧・@faces・登録簿の出力に出ない。確かめ: 7a8ef15 の確かめを含む next\state-test.ps1 が 59/59 | next/src/features/customize/Customize.cpp layered・next/src/core/RegistryDump.cpp |
| K-SH-1 | 日本語入力（TSF）は本物の IME で未確認。組は実機で通った形（フック＋打鍵の供給を止める＋ITfKeystrokeMgr、テキストストアは proto/ime.cpp）。調べる時は NEM_SHELL_LOG に打鍵の振り分けと IME の出来事が出る（打った字が残る） | next/src/shell/Shell.cpp・ShellIme.cpp |
| K-SH-2 | （解消）プレビューの窓は Shell とは別のスレッドの窓（NemPreview）が出す | next/src/features/preview/window |
| K-SH-3 | （解消・役 W）文章のバッファは行ごとの整形をやめ、書記素か ASCII の続きごとの整形を覚えて桁に置く。打鍵の描画は画面の外の窓で p95 3ms 前後（`next\perf.ps1 -Select keys`、日本語を含む場面）。端末の格子は 1 字ずつ組むまま（未測定） | next/src/shell/ShellText.cpp |
| K-SH-4 | （解消・役 D）暗い表示ではメニューの帯も暗くする（W-33）。帯は画面の外の窓の撮影で確かめた。**開いたメニュー・帯の上にマウスを置いた色・前面の窓の字の色は未確認**（試験の形ではメニューを開かず前面にしない） | next/src/shell/ShellMenuDark.cpp |
| K-SH-5 | scripts/snapshot.ps1・perf.ps1 は古い src の exe 向けのまま（nem-next の測定は next/perf.ps1）。nem-next は NEM_SHELL_OFFSCREEN=1・NEM_SNAPSHOT=<bmp> で絵を撮れる | next/src/shell/Shell.cpp 冒頭 |
| K-SH-6 | 本物のキーボードの道（WH_KEYBOARD フック）は実行して確かめていない（積んだメッセージはフックを通らない。確かめたのは輪の側の同じ関数 takeKey）。OS のクリップボードの読み書きと、英字だけの問いで IME を閉じる書き込み（keys §7.2）も未確認 | next/src/shell/Shell.cpp |
| K-SH-7 | 窓に WS_EX_NOREDIRECTIONBITMAP を付けていない（architecture-win.md の案と違う）。Win32 のメニューの帯は GDI で描かれるので、付けると帯が出ない見込み（未確認） | next/src/shell/Shell.cpp createFrame |
| K-ED-2 | upcase-word・downcase-word・capitalize-word・redo は nem.mac でも未実装（registry.json implemented:false・台本 13）なので未実装のまま。矩形は nem.mac で保留で、コマンドが無い | docs/spec/commands.md §8 |
| K-ED-3 | dabbrev-expand と auto-fill は本文・行を書記素の並びに写して調べる。ASCII の行は写すだけにした（役 票の掃除・ef65117。10 万行 4.8 MB の M-/ は 2025 → 240 ms）。残り: 本文の全部を写すので大きさに比例する（非 ASCII の行は前と同じ速さ・未測定）。dabbrev は 200 万字を超える他のバッファを見ない | next/src/features/edit/EditCommon.h graphemes・Dabbrev.cpp・Fill.cpp |
| K-AI-1 | 鍵の要る提供元（anthropic・openai・gemini・grok）の本物との通信と、資格情報マネージャーの実際の読み書きは未確認。要求と応答の形・llm-set-api-key の流れは、試験の形の口（NEM_TEST_AI_ENDPOINT）と偽の相手で確かめた（docs/spec-audit/ai.md） | next/src/features/ai/LLM.cpp・Secrets.cpp |
| K-AI-6 | （解消・役 票の掃除・beaeed1）要求の handle を送る前に覚えるので、応答の頭を待つ間の ai-stop・C-g でも接続を閉じる。測り: 頭を返さない 127.0.0.1 の偽の相手で、直し前は要求の 11.1 秒後（nem の終了の時）まで開いたまま、直し後は 2.0 秒（C-g を打った時）で閉じる。ai-fake は失敗 0 | next/src/features/ai/Http.cpp openAndSend |
| K-AI-2 | （解消・役 A）next/deploy.ps1 は nem-next.exe だけを置く。nem-mcp.exe と nem-agent.exe は next/build にあるだけで out/next に届かない（役 A の持ち場） | next/deploy.ps1 |
| K-AI-3 | nem-next は普通に起動すると ~/.nem/nem.sock を開く（仕様どおり・入れてある nem と同じ場所）。先に開いた方が持ち、後の方は「外からの口を開けません: ほかの nem が … で受けています」。nem-next が持っている間は、登録済みの nem-mcp は nem-next につながる | next/src/features/remote/RemoteCommands.cpp |
| K-AI-4 | M-x ai の grep・shell-command の結果は、偽の相手と偽の子で、終わってからモデルへ返ることを確かめた（役 票の掃除。shell-command は {output, status, timedOut}、grep は実在しないファイルの行を結果に数えず「（見つかりません）」。当たりの行が返る形と、本物の子は未確認）。その間は中核のスレッドが待つ（K-FEAT-2）。sleep-for だけは止めずに待つ。AI のツールは呼んだ時の作業のバッファに働く（ai.md §8 の W-17 の後半は未決） | next/src/features/ai/AiCommands.cpp executeTools |
| K-PV-1 | （解消・役 V）編集画面の表は Mac の仕様 display.md §6（nem.mac 0bd73ac）で両版とも桁をそろえて見せる。プレビュー（C-c C-c p）は別の物で変えていない | next/src/core/Tables.cpp・docs/spec/display.md |
| K-PV-2 | プレビューのリンクで開くのは http・https・mailto と、実行されない種類のローカルのファイルだけ（Mac は何でも OS の既定で開く）。相対の参照で返すのは画像と CSS だけ。リンクを押して実際に開くところは未確認（試験の形では何も起こさない） | next/src/features/preview/window/PreviewWindow.cpp openExternally |
| K-PV-3 | 追従は 250 ms ごとに本文の版を見る形。大きい Markdown は作り直しのたびに全文を JS に渡し、写しにも HTML が載る（性能は未測定）。作り直しは頁の読み直しなので、ちらつきが出うる（画面に出した状態では未確認） | next/src/features/preview/Preview.cpp |
| K-PV-4 | （解消・役 Y）表示側の無い実行（--drive・外の口だけ）の preview-buffer は「未実装: preview-buffer（表示側が無い）」。--drive は preview-windows の行で表示側があることにできる | next/src/features/preview/Preview.cpp |
| K-CUST-2 | Ctrl+, で customize を開くキーの割り当てが無い（features §17 の固有の案）。メニューの「設定…」は customize を呼ぶ（押すことは未確認）。M-x customize でも開く | next/src/shell/Shell.cpp |
| K-CUST-3 | custom.json が起動のときに読めなかった起動では、直しても保存しない（nem の起動し直しが要る。nem.mac は上書きする）。型の合わない値・読めない顔を保存で落とすのは nem.mac に合わせた（役 Z） | next/src/core/Options.cpp saveOptions |
| K-OS-1 | エクスプローラーの連携（プログラムから開く・右クリックの「nem-next で開く」・nemac:・最近使ったファイル）は実機のレジストリでは未確認。試作の間は利用者が選んだ時だけ働く（next\install.ps1 -Register が置く印 nem-next.register か NEM_SHELL_REGISTER=1）。書く中身は NEM_SHELL_REGISTER_DUMP=<file> で見られる。登録を消す口は next\install.ps1 -Unregister（nem-next --unregister-shell）。確かめは消すはずの中身の書き出しと NEM_NO_SHELL_REGISTER で何もしないことまでで、実際のレジストリでは消していない | next/src/features/os/ShellIntegration.cpp |
| K-OS-2 | ジャンプリストは OS の自動の「最近」だけ。W-25 の固定タスク「新しい窓」は付けていない（引数なしの 2 つ目の起動は spec files-state §4.2 では「前に出すだけ」で、新しい窓にならないため） | next/src/features/os/ShellIntegration.cpp |
| K-OS-3 | 共有を受ける側（ShareTarget）は未着手。署名した ID パッケージと利用者の PC への登録が要り、登録せずには確かめられない。Windows の検索の中身の索引は OS の仕事で、独自のフィルターは HKLM（管理者）が要るので登録しない（どちらも docs/os-integration.md「共有の受け取りと Windows の検索」）。ドラッグ＆ドロップ（ファイル・テキストの受け口、外へのドラッグ）と共有の画面は実機では未確認。端末の char モードへのテキストのドロップは未実装（エコーで知らせる）。ミニバッファや分けた窓へ落とした時の位置も未確認 | next/src/shell/ShellDrop.cpp・Shell.cpp onDropText |
| K-OS-9 | 通知は実際に出していない（NEM_OS_DUMP の書き出しの口だけで、compile・grep・AI を走らせていないので呼び出しの道は未確認）。トーストはパッケージ ID の無い exe では HKCU の AppUserModelId の登録で出る見込み（未確認。登録を選んでいなければタスクバーの点滅だけ）。押しても nem は前に出ない見込み。短い compile・grep でも前面でなければ知らせる。nem.mac は通知を出さない（Windows 側の追加） | next/src/shell/ShellWinRt.cpp・Shell.cpp doNotify |
| K-OS-10 | 外へのドラッグのため、選んだ範囲の字の上を左ボタンで押した時は、離すまで（または引くまで）中核へ送らない。nem.mac は範囲の中から引くと選び直しになるが、nem-next は文字を外へ出す（Shift・Ctrl・Alt を押していれば今まで通り）。端末のバッファは対象外。nem から出した文字を nem の窓（別のフレームも）に落としても何も入れない（nem の中での移動・コピーは無い） | next/src/shell/Shell.cpp onRegion |
| K-OS-4 | 起動の後に引数のファイルが開くまで、まっさらな LOCALAPPDATA の試験では数秒かかった（JS の場の立ち上げの後に開く。仕様の順どおり。性能は未測定） | next/src/core/Core.cpp run |
| K-OS-5 | マウス: 2 回押しの語の判定は IsCharAlphaNumericW（サロゲートの字は全部語とみなす）。文章の窓の最後の表示行より下を押すと、最後の表示行のその桁（nem.mac と同じ。役 W）。確かめは --drive の mouse の手と、自分の画面の外の窓へのマウスのメッセージ（2 回押し・ドラッグ・窓の外へのドラッグ・横送りの行・ミニバッファ）。実物のマウス・拡大率の違う画面・IME の変換中のクリックは未確認 | next/src/core/View.cpp handleMouse |
| K-PV-5 | 窓の試験で 1 回だけ（00:54・メモリが逼迫した時間）、プレビューの窓が出なかった。打った字を足す回だったのにバッファは未変更のまま終了しており、積んだ打鍵が届いていない見込み（プレビューの窓の側とは限らない）。原因は未調査。同じ版のその後の起動では出た。再発したら NEM_SNAPSHOT で主窓を撮ると切り分けられる | next/src/shell/Shell.cpp |
| K-TERM-1 | （解消・役 W が表を 1 つにし、役 D が実行で確認）端末の中身（termCharWidth）と窓の格子は同じ表（nem/Cells.h wideScalar）。エミュレータの中核にバイト列を直接渡す単体の確かめ next/tests/term-width が 30 件通過（全符号位置を terminal.md §3.7 の範囲と OS の ICU の Emoji_Presentation に突き合わせ。違いは OS の ICU で未割り当ての 7 件だけ）。窓の格子は本文の書記素ごとに数えるので、ZWJ でつないだ絵文字は中身のセル数より狭くなる（nem.mac も 1 文字として数える）。端末の窓の描画は、偽の端末（NEM_TEST_FAKE_PTY。子は起こさない）の撮影で確かめた（next/tests/display-shots/capture.ps1 -Only terminal） | next/tests/term-width/main.cpp |
| K-TERM-2 | （解消・役 票の掃除・3cdd2b4。打ち消し線は役「大きい機能の未確認」）端末の色の顔「term:…」は customize の一覧・custom.json の @faces・登録簿の出力に出さない。顔の表が 16000 を超えた後の新しい色は既定の色で出し、16 ビットの番号を使い切らない。確かめ: nem.setFace で term: の顔と利用者の顔を足して customize-group faces を開くと利用者の顔だけが出る。**未確認**: 上限に当たる出力。真色が多い時に顔を順に引く遅さは残る | next/src/features/terminal/Terminal.cpp faceName・next/src/features/customize/Customize.cpp layered |
| K-TERM-3 | 端末の色（16・256・トゥルーカラー）・太字・下線・反転・斜体・薄い・打ち消し・全角・罫線と、変換中の文節の下線は、偽の端末の画面の外の窓を明暗・100 と 150% で撮って確かめた（役「大きい機能の未確認」）。**未確認**: 本物の IME の変換中の表示・マウス・本物の子の出力・全画面の道具 | next/src/features/terminal/Terminal.cpp |
| K-TERM-4 | kill-buffer と終了で子を終わらせる順が terminal.md §2.8 の案と逆（先に TerminateProcess してから ClosePseudoConsole）。子は後始末の知らせ（CTRL_CLOSE_EVENT）を受ける前に止まる。直し方の案: 先に ClosePseudoConsole し、少し待って残っていれば TerminateProcess。本物の子を起こせないので確かめられず、直していない（役「端末の監査」） | next/src/features/terminal/ConPtyProcess.cpp |
| K-TERM-5 | （解消・役「端末の監査」・コードだけ）端末のアプリへ右ボタンのドラッグを送る。本物のマウスでは未確認 | next/src/shell/Shell.cpp |
| K-TERM-6 | （解消・役「端末の監査」。単体の確かめと偽の端末の撮影）端末で 2 セル以上が 1 つの書記素になる字の後ろの桁のずれ。桁はエミュレータが使ったマスの数で数える（nem/Cells.h gridCells。nem.mac は先頭の字の幅で数える） | next/src/boundary/Cells.cpp |
| K-SPEC-7 | 端末の 2 つを nem.mac と違えて直した（内容と表示を守るため）。nem.mac にも同じ直しを提案する: ①代替画面の間に行を減らす時、本画面は下を残し、上の行は捨てずに履歴へ（mac の `mainScreen.suffix` は上を捨てる）②2 セル以上が 1 つの書記素になる字の桁は、使ったマスの数で数える（mac は先頭の字の幅）（役「端末の監査」） | external/nem.mac/Sources/NemCore/TerminalEmulator.swift |
| K-SPEC-1 | external/nem.mac の scripts/spec-diff.py は `--allow <ファイル>` を渡すと使い方を出すだけ（引数の数を数えるのが allow のパスを除く前）。nem.mac への直しの提案。next/conformance.ps1 は固有の分を自分で除く | external/nem.mac/scripts/spec-diff.py main |
| K-OS-6 | 最初の窓の位置と大きさは %LOCALAPPDATA%\nem-next\window.txt に覚える。画面の外の試験の形で大きさの保存と復元だけを確かめた（実際の画面の位置・最大化・複数の画面・拡大率の違う画面は未確認） | next/src/shell/ShellPlacement.cpp |
| K-CUST-4 | 起動の知らせの順と「読めなかったもの:」を 1 つにまとめるのは仕様どおりにした（役 Z）。違いは、読めない custom.json もこの知らせに入れること（options-modes §1.6 と nem.mac は黙る。K-CUST-3 の上書きしない決まりを利用者に知らせるため） | next/src/core/Startup.cpp |
| K-OS-7 | Windows の終了と未保存（W-29）は、自分の画面の外の窓へ WM_QUERYENDSESSION／WM_ENDSESSION を送って確かめた（未保存なしは 1・ありは 0 で理由が OS に登録・取りやめで下りる・エコーに理由）。実際のシャットダウン・サインアウトの画面は未確認。打った直後で中核がまだ処理していない打鍵は、最新の写しに入らない。OS の画面で「このまま続ける」・強制の終了は止められない | next/src/shell/Shell.cpp onQueryEndSession・next/src/core/View.cpp sessionEndBlockReason |
| K-SPEC-2 | （一部解消・役 口の監査・fae47cf）nem-next --conformance は台本ごとの空の状態の置き場（NEM_HOME）とメモリのクリップボードを自分で使う。**残り**: USERPROFILE（`~` の展開先）と LOCALAPPDATA（WebView2 の場）は next/conformance.ps1 が一時フォルダに向ける。素で起こさない | next/src/app/Conformance.cpp |
| K-REMOTE-1 | nemac://open?path= は UNC（`\\ホスト\共有`）も確かめずに開く（files-state §4.3 の Windows の案のとおり）。Web ページのリンクから他所の SMB サーバーへつながせると、Windows の認証の情報が相手に送られうる。nemac: を登録するのは利用者が選んだ時だけ（K-OS-1）。**利用者の判断が要る**（推奨: nemac: の URL からの UNC は開かず理由をエコーに出す。コマンドラインと file: とドロップは今のまま） | next/src/features/os/OpenRequest.cpp parseUrl |
| K-REMOTE-2 | （解消・役 口の監査）W-21 の知らせ「マクロ <名前> を JS のコマンドが置き換えました」を起動の知らせに足した。確かめ: next/tests/remote/socket-check.ps1（macros.json と同じ名前を init.js が定義した起動の current-message） | next/src/features/edit/Macros.cpp・next/src/core/Startup.cpp |
| K-REMOTE-3 | conformance.md「nem.win は CI でこの 2 つを回す」の CI が無い（手元の next\conformance.ps1 が 2 つとも回し、どちらかの失敗で終了コード 1） | next/conformance.ps1 |
| K-SPEC-3 | （解消・役 票の掃除・eaebbc5）conformance.ps1 は一時フォルダが放されるまで待って消す（最大 15 秒）。確かめ: 走らせた後に自分の %TEMP%\nem-next-spec-<pid> が残らない。前の版が残したフォルダは消していない | next/conformance.ps1 finally |
| K-SPEC-4 | js-api §3.4 の nem.highlight の例は f-type だが、見た目が同じ顔は名前の順で先の物になる（Mac の Highlight.swift highlightHTML を読むと f-builtin になりうる。nem.win も同じ。Mac では実行して確かめていない）。nem.mac への文書の直しの提案 | docs/spec/js-api.md §3.4 |
| K-M-1 | （解消・役 Q）set-option の値の問いは `Set <名> to (<型>, now <今の値>): ` で入力は空。終わるとエコーに `<名> = <値>`（--drive で fill-column に 20・33 を打って確かめた） | next/src/features/customize/Customize.cpp |
| K-OS-8 | （解消・役 Q）横に送っている長い行は、前の送り量でカーソルが見える間は送りを変えない（押した字が動かない。自分の画面の外の窓へのマウスのメッセージで、同じ所を 2 回押して同じ位置・引くと続いた範囲・2 回押しのメッセージでその語が選ばれることを確かめた。実物のマウスは未確認） | next/src/core/View.cpp（横のずれは display.md §3 の式。役 W が windowShift を置き換えた。置き換え後も、横にずれた行を押すと字は動かずカーソルが押した字へ移ることを画面の外の窓へのマウスのメッセージで確かめた） |
| K-MCP-1 | （解消・役 A）外の口・M-x ai のツールの説明文が mac と違うコマンドが 11 個（auto-fill-mode・describe-key・describe-key-briefly・describe-mode・get-option・list-options・mode-info・read-only-mode・save-options・set-option・where-is）。中核が登録簿の doc を上書きしている。引数の形は一致 | next/src/core/Keymap.cpp・Modes.cpp・Options.cpp |
| K-MCP-2 | sleep-for の本体（キー・M-x・JS・call-command）は中核のスレッドで待つ。タイマーと描き直しは回る（役 Y が描き直しを足した）が、待つ間の打鍵は処理しない。外の口と M-x ai は止めずに待つ | next/src/features/remote/RemoteCommands.cpp |
| K-MCP-3 | （解消・役「大きい機能の未確認」）NEM_SOCKET が \\.\pipe\ で始まれば名前付きパイプ（本人と SYSTEM だけ・同じ名前が先にあれば開かない・つなぐ側は持ち主が本人かを確かめる）。画面の外の窓と nem-mcp で、AF_UNIX と同じ項目を確かめた。別のユーザーが同じ名前を先に作る場合は未確認。M-02・M-17（戻り値と引数の説明が Mac と違った 7 か所）も直し、224 コマンドの宣言が一致 | next/src/features/remote/RemoteServer.cpp・next/src/core/Registry.cpp |
| K-N-2 | （解消・役 Q）ミニバッファの窓を C-x o の輪に入れた。`*Completions*` に居る間の C-g は Quit だけで閉じず、打鍵はその窓に向く。C-x o で入力へ戻る。ESC ESC ESC（前から効いていなかった・M-ESC の後の ESC を前置きに取っていた）も直した。開いている間にマウスで押した窓も選べる。閉じた時に戻るのは、ミニバッファの窓から移った先の窓（nem.mac の selectWindow）。確かめは --drive の自動の打鍵と mouse の手（実物のマウスは未確認） | next/src/core/Run.cpp otherWindow・Keymap.cpp KeyDispatcher |
| K-N-4 | 【再現せず・役 Q】画面の外の窓で ファイルを開き → customize-external-tools → quit-window → 新しいフレーム を 3 回（外の口）と、q を字で送って新しいフレームの後にフレームの作成・削除・分割・状態の画面を乱数で 150 手 × 4 回、どれも落ちない（c654943 のビルド）。元の観測は空きコミット 0.6 GB の 1 回だけ。メモリが逼迫した状態は再現していない（試したのは空きが十分な時）。コードで読んで、写しの反映中に反映がもう一度入っても壊れないようにした（再現はしていないので原因かは不明） | next/src/shell/Shell.cpp applySnapshot |
| K-PV-6 | （解消・16e057d）大きい表の打鍵。行ごとの測りを本文の差分で持ち越し、置き方は尋ねられた行だけ作る。画面の外の窓・差し込みの打鍵の中央値: 1 万行の表の .md は 65.5 → 4.6 ms（同じ中身の .txt は 2.4〜3.1 ms）、10 万行の表の .md は 11.9 ms（直しの前の 10 万行は測っていない）。開いてから最初の描画は 10 万行で 1.2 秒 | next/src/core/Tables.cpp |
| K-PV-7 | 編集画面の表（display.md §6・役 V 2026-12-01 03:00）: 画面の外の窓の撮影と自作の台本で、§6.3 の例・寄せ・字下げ・閉じないセル・コードブロック・§6.4 の横送り・押下・窓の分割・領域・顔 table の色・打ち直しの桁揃えを確認（台本は next/tests/display-table。next\\conformance.ps1 -SkipRegistry -ScriptDir next\\tests\\display-table）。その後に画面の外の窓の撮影で確認: 表の行の未確定の文字（左寄せ・右寄せのセル・区切りの行・横にずらした広い表・truncate-lines。IME に触れず、試験の形だけの差し込み口 NEM_TEST_COMPOSITION で出す）・isearch の一致がセルと詰め物をまたぐ時・暗い表示。直し 1 件: 長い未確定で横にずれる時、その行だけがずれて列が崩れた（2afe660。同じ表の行・横にずらす表示は窓の全部の行を同じ H に）。**未確認**: 本物の IME の変換中の表の行（差し込み口は表示の口から先だけを通る）・実物のマウス。撮り直しは next\\tests\\display-table\\capture.ps1、持ち越した測りと測り直しの一致は同じ場所の fuzz.py。22-display の台本に表の手順は無い。国旗の絵文字は Windows のフォントに字形が無く英字 2 つの形で出る（桁は 2 で表はそろう） | next/src/core/Tables.cpp・external/nem.mac/Tests/ui/markdown-sample.md |
| K-PV-9 | （解消・ffec283〈役 Z: nem.insert は打鍵の経路〉の後に役 V が確認）nem.mac の Tests/ui/display-table-scroll.js を中身のまま（ファイルの道だけ絶対にして）init.js から流すと、M-h の行の末尾へ行き、その表だけが横にずれる（直す前は nem.insert が本文に入った） | external/nem.mac/Tests/ui/display-table-scroll.js |
| K-PV-8 | プレビューの窓の普通の道は、窓を覆った状態（NEM_PREVIEW_CLOAK=1）で、置き場が作業領域の内側・焦点と前面を取らないことまで確認。nem が前面の時に前へ出す手順・右隣に並ぶ見え方・拡大率の違うモニタへの移動は未確認 | next/src/features/preview/window/PreviewWindow.cpp |
| K-SH-8 | （解消・役 D）撮影の道だけの現象。画面の外の窓の 1 回目の PrintWindow（PW_RENDERFULLCONTENT）がメニューの帯を白で返すことがある（直す前は 22 回中 8 回前後が白）。同じ窓を PrintWindow の 0 で撮るか 2 回目を撮ると 4 項目が写る（4 回の起動・各 9 枚で確認）。窓の側は帯を描いている。next/launch-check.ps1 は 1 回目を捨てる（直した後 10 回中 10 回写った） | next/launch-check.ps1 |
| K-DISP-1 | 画面（display.md・役 W・役 D）で**未確認**: 本物の IME での未確定の表示・変換中の文節・候補窓の位置（撮影は試験の形の差し込み口で描画だけ）・実物のマウスと横ホイール・等幅でないフォントを font-family に指定した時・拡大率の違うモニタの間を実際に移すこと（WM_DPICHANGED）。端末のバッファの描画は偽の端末の撮影で確かめた（K-TERM-3）。暗い表示と 100・125・150・200% は、画面の外の窓を試験の指定（NEM_SHELL_THEME・NEM_TEST_SCALE）で撮って確かめた（役 D・next/tests/display-shots/capture.ps1） | next/src/shell/ShellText.cpp |
| K-DISP-2 | （解消・役 D）IME の変換中の文節の太い下線（display.md §7）: TSF の表示属性（GUID_PROP_ATTRIBUTE が「対象」か太い下線の範囲。属性が無ければ選択の範囲）を編集の終わりに読み、文章の窓（折り返し・横送り・表の行）・ミニバッファ・端末に 2px の下線を引く。**描画は試験の形の差し込み口 NEM_TEST_COMPOSITION_TARGET の撮影で確かめた。本物の IME から属性を読む道は未確認**（実機の変換が要る）。端末の下線も偽の端末の撮影で確かめた | next/src/shell/ShellIme.cpp readTarget・next/tests/display-shots/capture.ps1 |
| K-DISP-3 | （解消・役 速さ。残りは K-PERF-5）とても長い 1 行（数 MB）の移動は 1〜8 ms（色付きの長い行で初めて行末へ移る時は除く。K-PERF-5）、打鍵は 4 MB までの英字と 3 MB の日本語で 3〜15 ms（直し前 20〜141。詰めた .js 1 MB の行頭の近くは 162 → 10） | docs/performance-next.md「速さの役の直し」・next/src/core/Display.cpp・View.cpp・next/src/text/Highlight.cpp |
| K-DISP-4 | （解消・役 D）窓の先頭は nem.mac と同じく本文の位置の目印で持ち、その位置のある表示行を先頭にする。幅を変えても、先頭より上をほかの窓で書き換えても同じ本文が先頭に残る（--drive の resize と 2 つの窓で確かめた。狭めてから戻すと、先頭が元の表示行より前の行になることがあるのは nem.mac の置き方と同じ）。合わせて nem.mac と同じく、分けた窓の先頭は本文の先頭から・バッファを出した窓は次の描画でポイントを中央にする。端末の格子は行の番号のまま | next/src/core/Display.cpp ScreenLines::top・setTop |
| K-DISP-5 | （解消・役 速さ・768262a）10 万行の .md の M->（初回）776 → 44 ms。原因はコードブロックの中の 1 行ごとに言語のモードを引き直し、ファイル名の規則の正規表現を組み立てていたこと | next/src/text/Highlight.cpp HighlightEngine::embeddedSeen |
| K-DISP-6 | （解消・役 速さ・6989ba5）日本語の多い 10 万行の .txt の 1 字の挿入 4.7 → 2.5 ms・C-f 4.6 → 2.7 ms。同じ顔の全角の続きを 1 つの並びで描く（撮った絵は直しの前後で同じ画素。明るい表示 100%） | next/src/shell/ShellText.cpp wideRun |
| K-DISP-7 | （解消・役「大きい機能の未確認」）init.js で開いて分けた左上の窓の先頭が 1 行ずれた。原因は、init.js が仮の 22 行の窓で走り、最初の描画がその大きさで中央に置くこと。Shell が先に積んだ最初の大きさを startup() の前に反映する（Inbox::takeInitialSize）。直した後、numbers-split の撮影で 1 行目からになることを確かめた | next/src/core/Core.cpp run・next/src/boundary/Inbox.cpp |
| K-DISP-8 | （解消・役 票の掃除・337a5f7）折り返さない行を手で横に送ってカーソルが窓の左の外にある時、変換中の文字が出なかった（横の位置を寄せ直すのが右の外へ出る時だけだった）。左の外でも寄せ直す。確かめ: 画面の外の窓の撮影で、短い行（直し前は何も出ず、直し後は行の頭に戻って未確定が見える）と、2 万字の長い行の途中（直し後に未確定が見える）。本物の IME は未確認（K-DISP-1） | next/src/shell/ShellText.cpp drawTextWindow |
| K-M-4 | 【役 K】打鍵の道をコードで読んだ結果の未確認（本物のキーボードが要る）: 英語配列で日本語入力の入り切りに使う Alt+` が VK_KANJI でなく Alt＋VK_OEM_3 で届くと、nem が M-` として取り IME に渡らない見込み。日本語配列はいまの配列の字を使うので記号と「ろ」(VK_OEM_102) は通る見込み。Shift+0 だけは配列に字が無く、前置きの後・Ctrl/Alt つきでは英語配列の ) になる | next/src/boundary/ShellRules.cpp routeRawKey・next/src/shell/ShellKeys.cpp asciiBase |
| K-PERF-1 | 起動で時々、打鍵が効くまで約 6 秒（役 P が起動版 02:00 の写しで 7 回の中に 6035・6103ms）。役 U は再現できず: 起動版の写しを WM_CLOSE／強制終了 × 間隔 700ms／0ms（閉じてすぐ開く・落ちた後に開く）で約 110 回起こして最大 1.9 秒、その後の約 150 回で最大 3.0 秒。2〜3 秒の遅い回は、どれか 1 つの段で止まるのではなく WebView2 の制御と頁（子プロセスの起動）と後ろの段が全部伸びていた（ほかのビルドが並ぶ時）。6 秒の原因は未確認。手掛かり（未確認）: 道具は起こす直前に同梱の JS を一時フォルダへ写すので、書いた直後の JS の初回の読みが OS の側で約 5.9 秒止まる現象（docs/performance-next.md の「測り方の注意」）と同じ可能性がある。もう一度出たら perf.ps1 が 2 秒を超えた回の全部の段を出す（js.<ファイル> の段で空くか、WebView2 の段で空くかで分かる） | docs/performance-next.md「起動の段」・next/perf.ps1 -Select startup |
| K-PERF-2 | 起動 → 打鍵が効くまでが旧版（397ms）より遅い。WebView2 の準備を窓と並べて先に始めて縮めたが（交互の測定で中央値 686→589ms。負荷の高い時）、まだ旧版より遅い。残りの大きい段は WebView2 の制御の作成（約 300ms）・頁（約 90ms。うち HTML を返してから relay.js を求めるまで約 80ms）・同梱の JS 6 本（約 40〜80ms。nem.* 1 回ごとに worker と中核を往復）。ブラウザの引数（--no-proxy-server・--disable-gpu・SmartScreen や背景の通信の停止・サイトの分離の停止）は、差が測定のばらつきの内で採っていない | docs/performance-next.md「起動の段」・next/src/jshost/WebView2Host.cpp・next/src/core/JsPort.cpp |
| K-PERF-3 | 速さは画面の外の窓で測った。画面に出した状態の打鍵 → 描き終わり（合成と垂直同期を含む）は未確認 | docs/performance-next.md |
| K-PERF-4 | （確認済み・役 速さ）末尾へ直に飛んだ色は、頁を送って通った時と同じ（--drive の写しで、複数行のコメントとコードブロックのある .js・.md の両方に出た 103 行の色の違い 0） | next/src/text/Highlight.cpp HighlightCache::lines |
| K-PERF-5 | とても長い 1 行で打鍵が 1 コマ（16 ms）を超える所: 長い .md の 1 行（1 MB）の行末の方は約 35 ms・初回の C-e は約 50 ms（式ごとの並列の前は 250〜290）。詰めた .js の行末の方は 1 MB で約 76 ms（初回の C-e 約 107）・4 MB で約 280〜300 ms（C-e 約 417）（行の頭から塗り直す。.js の色の式は 1 本で、1 MB の内訳は正規表現の段 約 45・コメントと文字列と語の段 約 20〜25・区間をまとめる所 約 6）。詰めた .js 4 MB の横送りの行頭の近くは約 30 ms（次の行の頭の状態を求めて行の全部を読む）。**直し前より遅い**: 詰めた .js の長い行で初めて行末へ移る C-e は、長い行の直しの前の 1 MB 49・4 MB 257 ms に対して約 107・約 417 ms（塗るのを、開く時から初めて行く時へ移したため。開くのは速くなった）。測っていない・確かめていない所: 手で遠くへ横に送った時は写しがポイントから窓までを載せる（4,000,000 字。直し前の 1 打の費用に戻る）・切れ目の先に一致が密に並ぶ行（.md の | の長い続きなど）は行末まで一致を数える・切り出した長い行のマウスの当たり・4096 字を超える表の行・長い行のメモリ | docs/performance-next.md「速さの役の直し」・next/src/text/Highlight.cpp paintLine・next/src/boundary/Cells.cpp layoutLine |
| K-PERF-6 | 字下げのキー（200 行の .js・.c の RET・TAB）で 1 回だけ長い値が出た回がある（.js の TAB 623・.c の TAB 344・.js の RET 177 ms。中央値は 5〜9）。すぐ後の測り直しでは最大 30 ms で再現せず。その後に js・c だけを 3 回繰り返した中で、.c の TAB の 19 打目が 63.6 ms（うち描画 1.3 ms。時間は描画でなく中核か JS の側）。原因は未確認 | next/perf.ps1 -Select keys -KeyKinds js,c（50 ms を超えた打鍵は何打目かを出す） |
| K-PERF-7 | 10 万行で、逐次検索の 1 打目が遠くの一致まで探すと 1 コマを超える（C-s の後の 1 字で末尾の語を探す: 日本語の .txt で 46〜54 ms・.md で約 20 ms。2 打目からは 1〜2 ms）。検索は ICU の正規表現を文字どおりの指定で本文に当てている。直すなら、行ごとの素の探し方に分ける（大小の畳み方と書記素の境目の扱いを ICU と同じにする決めが要る。置換も同じ道なので、本文の書き換えに響く） | next/src/text/Search.cpp scan |
| K-DATA-1 | （解消・役 票の掃除・5a52da5）CP932 で符号化し直すと変わる行（NEC 13 区・NEC 選定 IBM 拡張）は読んだ時の元のバイトを覚え、直していない行は保存で元のバイトのまま書く。確かめ: --drive で 87 90・ed 40・87 54・81 e0 の行を持つ CRLF のファイルの末尾に打って 2 回保存し、元の行のバイトがすべて同じ（同じ本文で形の違う 2 行も出た順に保つ）。直した行は Windows の表の形になる。read-only の道具: next\regress.ps1・conformance 22/22 | next/src/core/Coding.cpp cp932Originals・encodeFileBytesKeeping |
| K-DATA-2 | 保存は確かめずに上書きする: 開いた後に外で書き換わったファイル（FileIO の modifiedOutside はどこからも呼ばれない）・write-file と「File to save in:」の既存のファイル。kill-buffer も未保存を確かめない（W-16）。仕様と nem.mac（Editor.save）も確かめないので変えていない | next/src/core/Commands.cpp・external/nem.mac/Sources/NemCore/Editor.swift save（役 S） |
| K-DATA-3 | 改行が混ざったファイル（CR LF が 1 つでもあれば）は保存で単独の LF も CR LF になる（files-state §3.2 の仕様どおり）。CP932 として読めてしまうバイナリも同じ形でバイトが変わる | next/src/core/Coding.cpp normalizeLineEndings（役 S） |
| K-DATA-4 | （解消・役 票の掃除・5a52da5・ceb0de9）在るファイルの置き換えを ReplaceFileW にし、個別の権限・代替データストリーム・作成日時を引き継ぐ（使えない置き場は前の MoveFileExW）。確かめ: Everyone の読みを足し代替ストリームを付けたファイルを開いて保存し、SDDL・ストリーム・作成日時が前と同じ。他のプロセスが掴んだファイルと読み取り専用のファイルは「書けません」で元の中身が残り、一時ファイルも残らない。Dired の長いパス（369 字）の一覧と写しは働く（削除は走らせていない）。**未確認**: シンボリックリンク（作るのに管理者の権限が要る）・ネットワークの共有・Dired 以外の一覧の長いパス | next/src/core/FileIO.cpp writeFileAtomic・next/src/features/dired/Dired.cpp |
| K-DATA-5 | nem.setBufferText をファイルのバッファに当てると、仕様どおり（js-api §3.4「書いた後は変更なし」）変更の印が下りる。打った分は C-/ で戻せるが、戻さないままだと終了もシャットダウンも確かめない。変えるなら nem.mac と仕様への提案 | docs/spec/js-api.md setBufferText・next/src/core/Editor.cpp setTextKeepingUndo（役 S） |
| K-DATA-6 | 正規表現の打ち切りの上限は本文の長さに比べて広げる（小さい本文は数秒で止まる。大きい本文で戻り読みが爆発すると分の単位で待ちうる。未測定）。色付けの正規表現にも上限を付けた（役 票の掃除。直し前は (a+)+b の色付けを利用者のモードに入れて a を 40 字打つと中核が固まり、90 秒の打ち切りで落とした。直し後は続けて打てる。爆発する式が多くの行に当たる時の合計の待ちは未測定）。llm の置き換えの後の取り消しは偽の相手で確かめた（ai-fake）。ディスク一杯は実行して確かめていない（2 つ目の起動の受け渡しは役 Z が確かめた・options-js-files §4.2）。閉じていない記号が並ぶ 10 万字の Markdown の 1 行は、上限の前は 90 秒の打ち切りまでに終わらず、後は終わる。対になった記号の 10 万字の行と、記号が並ぶ 1 万字の行の末尾の色は、上限の有無で同じ | next/src/text/Search.cpp attach・next/src/text/Highlight.cpp LineRegex::bind（役 S） |
| K-X-1 | 概念・コマンド・キーの必須で、動かして確かめていない物が 5 行（端末の実プロセスの終了・OS の本物のクリップボード・本物の IME（keys §2.1・§7.2）・AltGr で字が出る配列）。この作業の守りの内では確かめられず、合格に数えていない | docs/spec-audit/concepts-commands-keys.md（役 X） |
| K-X-2 | JS で定義したコマンドは宣言の戻り値の型が null だが、JS の関数の戻り値を返す（nem.mac の Scripting.swift も同じ）。共通の台本の実行器は call の段で型の違いとして落とす。仕様（commands §11.0）か nem.mac への直しの提案 | external/nem.mac/Sources/NemScript/Scripting.swift defineCommand（役 X） |
| K-SPEC-5 | js-api §2.2 の表は「マイナーモードの toggled の誤りはエコーに出し、入り切りは済んでいる」、options-modes §2.7 と Mac のソース（Modes.swift setMinorMode）は「入り切りを戻してコマンドの誤り」。nem.win はソースに合わせた。nem.mac への文書の直しの提案（役 Z） | docs/spec/js-api.md §2.2 |
| K-SPEC-6 | js-api §2.2 は preview の誤りを「呼んだコマンドの誤り」とするが、Mac の表示側（Preview.swift render）は誤りをプレビューの頁の <pre> に出し、コマンドは成功する。nem.win は表示側があれば Mac と同じ。nem.mac への文書の直しの提案（役 Z） | external/nem.mac/Sources/nem/Preview.swift |
| K-AI-5 | LLM の提供元の既定が nem.mac と同じ apple で、Windows には無いので、選ぶ前の M-x ai は「未実装: apple のツールコール（M-x llm-select-provider で …）」になる。Windows の既定を何にするかは利用者の判断が要る見込み（役 Z が気づいた。直していない） | next/src/features/ai/LLM.cpp |
| K-TOOL-1 | 利用者の %TEMP% に、確かめの道具の残した nem-next-spec-<pid> が 300 個を超えて残っていた（05:00 前）。どれが走っている物か分からないので消していない。conformance.ps1 の新しい分は残らない（K-SPEC-3）。drive-check.ps1 などほかの道具の消し方は 1 回きりで、残ることがあるかは未確認 | next/conformance.ps1・next/drive-check.ps1（役 票の掃除） |

## 残る票の整理（役 票の掃除・2026-12-01 05:20 の時点）

表の「解消」「確認済み」以外を、利用者への響きの順に並べる。右は今回直していない理由。

### 1. 内容を失う・壊す恐れ

| 番号 | 直していない理由 |
|---|---|
| K-DATA-2 | 仕様と nem.mac が確かめずに上書きする。外で書き換わったファイルの保存と未保存の kill-buffer に確かめを足すかは利用者の判断（推奨: 外で書き換わった時の保存だけは確かめる） |
| K-DATA-3 | 改行をそろえるのは files-state §3.2 の仕様（Mac と同じ作り） |
| K-DATA-5 | 変更の印を下ろすのは js-api §3.4 の仕様。変えるなら nem.mac と仕様の側から |
| K-DATA-6 | 検索の側の上限を詰めるには大きい本文で暴走する式の測りが要る。ディスク一杯は本物の一杯の置き場が要る |
| K-JS-2 | 上限があるのは固まって保存できなくなるのを避けるため（Mac は上限なし）。realm を自動で作り直すと init.js が 2 回走るので、扱いの決めが要る |
| K-CUST-3 | 読めなかった custom.json を上書きしない側に倒してある（内容は失わない） |
| K-FEAT-1 | 本物の子を走らせる試験は権限の判定で拒否され、利用者の判断が出ていない |
| K-REMOTE-1 | 安全にかかわる。nemac: の URL の UNC を開くかは利用者の判断（推奨: 開かずに理由をエコーに出す）。nemac: の登録を選んだ時だけ起きる |

### 2. よく使う操作で見える違い

| 番号 | 直していない理由 |
|---|---|
| K-1 | 本物の IME で打つ確かめが要る（保留を作らないのは利用者の指示） |
| K-SH-1 | 本物の IME が要る（IME の設定の変更と打鍵の合成はしない） |
| K-SH-6 | 本物のキーボードと OS のクリップボードが要る |
| K-M-4 | 本物のキーボードで Alt+` がどう届くかを見る必要がある |
| K-DISP-1 | 本物の IME・実物のマウス・拡大率の違うモニタが要る |
| K-AI-5 | 仕様の既定は apple で、W-7 は Windows に apple を作らないと決めている。Windows の既定は利用者の判断（推奨: ollama） |
| K-PERF-1 | 再現しない。出た時の段の記録が要る |
| K-PERF-2 | 残りは WebView2 の立ち上がりの時間で、起動の作りの見直しが要る（今回は手を付けていない） |
| K-PERF-5 | 行の途中から塗り直せる色付けの作りが要る（大きいファイルの速さの持ち場） |
| K-PERF-6 | 再現しない。原因が中核か JS かの段の記録が要る |
| K-PERF-7 | 素の文字の検索を分けるには、大小の畳み方と書記素の境目を ICU とそろえる決めが要る（置換の道にも響く） |
| K-CUST-2 | customize とメニューは別の役の持ち場（メニューの「設定…」と M-x customize で開ける） |
| K-FEAT-2 | 中核のスレッドで待つ作り（nem.mac も pattern の grep は終わるまで待つ）。直すには非同期の戻りが要る |
| K-MCP-2 | 中核のスレッドで待つ作り。直すにはコマンドを途中で中断して続ける仕組みが要る |
| K-OS-10 | 外への文字のドラッグを取るか、Mac と同じ選び直しを取るかは利用者の判断（OS との連携の持ち場） |

### 3. その他

| 番号 | 直していない理由 |
|---|---|
| K-AI-1 | 本物の API の鍵と通信が要る（クラウドは呼ばない・資格情報に触れない） |
| K-AI-3 | 仕様どおりの置き場。試作の間に分けるかは利用者の判断 |
| K-AI-4 | 本物の子は利用者の判断待ち（K-FEAT-1）。当たりの行が返る形は未確認 |
| K-ED-2 | nem.mac も未実装（Mac と同じ） |
| K-ED-3 | 残りは本文を写さずに調べる作り直し。非 ASCII の大きい本文は未測定 |
| K-TEXT-1 | （解消・#101・#15）400 万字の区切りは無くなった。約 760 万字の本文でも正しく働く |
| K-SH-5 | 古い src 向けの道具。利用者の操作には出ない |
| K-SH-7 | 付けるとメニューの帯が出ない見込みで、作りの判断が要る |
| K-PV-2 | リンクを押して利用者のブラウザを起こす確かめはしない。開く種類を絞るのは安全のための違い |
| K-PV-3 | 性能とちらつきは画面に出した状態の測りが要る |
| K-PV-5 | 1 回だけで再現しない |
| K-PV-7 | 残りは本物の IME と実物のマウスが要る |
| K-PV-8 | 前面に出る動きは実の画面が要る |
| K-OS-1 | 利用者の PC のレジストリへの登録が要る |
| K-OS-2 | 固定タスクが新しい窓にならないのは仕様の起動の振る舞いのため |
| K-OS-3 | 署名した ID パッケージと利用者の PC への登録が要る |
| K-OS-4 | まっさらな場の最初の起動の速さで、未測定（起動の速さの作り） |
| K-OS-5 | 実物のマウスと拡大率の違う画面が要る |
| K-OS-6 | 実の画面・複数の画面が要る |
| K-OS-7 | 実際のシャットダウンの画面が要る |
| K-OS-9 | 利用者の画面に通知を出す確かめと、登録が要る |
| K-TERM-3 | 本物の子の出力・本物の IME・実物のマウスが要る |
| K-N-4 | 再現しない |
| K-PERF-3 | 画面に出した状態の測りは利用者の画面と前面を使う |
| K-CUST-4 | 利用者の内容を守るために Mac と違えてある |
| K-X-1 | 端末の実プロセス・OS のクリップボード・本物の IME・AltGr の配列が要る |
| K-X-2 | nem.mac と同じ。仕様か nem.mac の側の直しの提案（submodule は変えない） |
| K-SPEC-1 | nem.mac の道具の直しの提案（submodule は変えない） |
| K-SPEC-2 | 道具の使い方の注意（conformance.ps1 を通せば隔離される） |
| K-SPEC-4 | nem.mac の文書の直しの提案 |
| K-SPEC-5 | nem.mac の文書の直しの提案 |
| K-SPEC-6 | nem.mac の文書の直しの提案 |
| K-TOOL-1 | 走っている役の物と区別できないので消さない |
| K-REMOTE-3 | CI を置くかと実行環境は利用者の判断（手元の next/conformance.ps1 で 2 つとも回る） |
