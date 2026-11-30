# 分かっている不具合（作り直し）

見つけたら 1 行足して先へ進む。調べ込まない。

| 番号 | 内容 | 根拠 |
|---|---|---|
| K-1 | B7（IME の保留）は未解決。利用者の指示で、保留を作らずに進む（2026-12-01）。中核が前置きのキーに返事をする前に次の字を打つと、IME に入りうる。本物の中核は速いので起きにくい見込みだが、確かめていない | `docs/proto-logs/b7-real-ime-1.log`〜`3.log` |
| K-FEAT-1 | compile・grep（役 E）は子プロセスを走らせる道（出力の取り込み・終わりの行・next-error の移動・grep の結果・g の再実行・kill-compilation）を一度も実行していない（実行する --drive の試験が作業環境の自動の権限判定で拒否された）。通したのはビルド・--dump-registry・M-x grep と M-x compile の問いが出るところまで。試す手: M-x compile で echo a.txt:1:3: error: boom（a.txt のある所で）→ C-x の次に ` 、M-x grep で語を打つ → M-g n | next/src/features/compile・grep |
| K-FEAT-2 | pattern を渡した grep（AI・MCP 向け）は中核のスレッドで終わるまで待つ（最大 shell-command-timeout 秒、その間は打鍵に応じない） | next/src/features/grep/Grep.cpp |
| K-FEAT-3 | コマンドが見つからないときの原因の文言（main の ExternalPrograms の missingProgram・W-28）は載せ替えていない。*compilation*・*grep* に cmd の出力は出る | next/src/features/compile/Compile.cpp finished |
| K-FEAT-4 | Dired の q（quit-window）は Dired をバッファの一覧の古い側へ回さない（中核に回す口が無い・features.md §1） | next/src/core/Commands.cpp quit-window |
| K-FEAT-5 | エラーの行の判定は行ごとに本文と正規表現を作り直し、終わりの件数・next-error は全行を中核のスレッドで走る。出力が大きいと打鍵が止まる見込み（未測定） | next/src/features/compile/Compile.cpp parseLine・countErrors・seekError |
| K-JS-1 | eval-expression は間接 eval なので、トップレベルの let・const が次の eval や後のファイルから見えない（mac は見える。var・function・globalThis への代入は見える） | next/js/worker.js evalSource |
| K-JS-2 | JS が 30 秒答えない（暴走）と realm を使えない扱いにし、以後の JS は全部誤りになる（作り直し JsPort::resetRealm は中核が呼ぶ。呼ぶ所はまだ無い）。WebView2 のプロセスが落ちた時も同じ | next/src/core/JsPort.cpp |
| K-TEXT-1 | 後ろ向きの正規表現の検索は行の頭から区切って走査する。前の行から始まり改行をまたぐ一致は、先頭からの走査と違うことがある。見つからないときは大きいバッファで走査を何度か繰り返す | next/src/text/Search.cpp search |
| K-TEXT-2 | 描画の写しの顔（view::FaceStyle）に打ち消し（strike・options-modes §3.6）の欄が無い | next/include/nem/Snapshot.h |
| K-TEXT-3 | コードブロックの背景は「中の顔+code-block」という名前の顔を setFace で足して表す。顔の一覧・customize・custom.json の @faces は名前に + を含む顔を除く必要がある | next/src/text/CoreHighlighter.cpp layered |
| K-SH-1 | 日本語入力（TSF）は本物の IME で未確認。組は実機で通った形（フック＋打鍵の供給を止める＋ITfKeystrokeMgr、テキストストアは proto/ime.cpp）。調べる時は NEM_SHELL_LOG に打鍵の振り分けと IME の出来事が出る（打った字が残る） | next/src/shell/Shell.cpp・ShellIme.cpp |
| K-SH-2 | （解消）プレビューの窓は Shell とは別のスレッドの窓（NemPreview）が出す | next/src/features/preview/window |
| K-SH-3 | 行は行ごとの IDWriteTextLayout（DrawGlyphRun のキャッシュではない）。端末の格子は 1 字ずつ組むので遅い。性能は未測定 | next/src/shell/ShellRender.cpp |
| K-SH-4 | メニューの帯は暗い表示でも明るいまま | next/src/shell/Shell.cpp buildMenu |
| K-SH-5 | scripts/snapshot.ps1・perf.ps1 は古い src の exe 向けのまま。nem-next は NEM_SHELL_OFFSCREEN=1・NEM_SNAPSHOT=<bmp> で絵を撮れる | next/src/shell/Shell.cpp 冒頭 |
| K-SH-6 | 本物のキーボードの道（WH_KEYBOARD フック）は実行して確かめていない（積んだメッセージはフックを通らない。確かめたのは輪の側の同じ関数 takeKey）。OS のクリップボードの読み書きと、英字だけの問いで IME を閉じる書き込み（keys §7.2）も未確認 | next/src/shell/Shell.cpp |
| K-SH-7 | 窓に WS_EX_NOREDIRECTIONBITMAP を付けていない（architecture-win.md の案と違う）。Win32 のメニューの帯は GDI で描かれるので、付けると帯が出ない見込み（未確認） | next/src/shell/Shell.cpp createFrame |
| K-ED-1 | isearch と対話の query-replace の結果がマクロに記録されない（commands §9.3。抜けるときに `ed.commands().invocationObserver` へ search-forward などの {name,args} を流せば入る） | next/src/core/SearchCommands.cpp ISearch・QueryReplace::finish |
| K-ED-2 | upcase-word・downcase-word・capitalize-word・redo は nem.mac でも未実装（registry.json implemented:false・台本 13）なので未実装のまま。矩形は nem.mac で保留で、コマンドが無い | external/nem.mac/docs/spec/commands.md §8 |
| K-ED-3 | dabbrev-expand と auto-fill は本文・行を書記素の並びに写して調べる（大きいバッファで遅い）。dabbrev は 200 万字を超える他のバッファを見ない。性能は未測定 | next/src/features/edit/Dabbrev.cpp・Fill.cpp |
| K-AI-1 | 鍵の要る提供元（anthropic・openai・gemini・grok）の通信と llm-set-api-key は未確認（利用者の資格情報マネージャーに触れる確かめはしていない）。偽の相手で確かめたのは ollama の道だけ。要求と応答の形は main の部品の載せ替え | next/src/features/ai/LLM.cpp・Secrets.cpp |
| K-AI-2 | next/deploy.ps1 は nem-next.exe だけを置く。nem-mcp.exe と nem-agent.exe は next/build にあるだけで out/next に届かない（役 A の持ち場） | next/deploy.ps1 |
| K-AI-3 | nem-next は普通に起動すると ~/.nem/nem.sock を開く（仕様どおり・入れてある nem と同じ場所）。先に開いた方が持ち、後の方は「外からの口を開けません: ほかの nem が … で受けています」。nem-next が持っている間は、登録済みの nem-mcp は nem-next につながる | next/src/features/remote/RemoteCommands.cpp |
| K-AI-4 | M-x ai の同期でないツール（grep・shell-command の待ち）の結果の扱いは未確認。sleep-for だけは止めずに待つ。AI のツールは呼んだ時の作業のバッファに働く（ai.md §8 の W-17 の後半は未決） | next/src/features/ai/AiCommands.cpp executeTools |
| K-PV-1 | Markdown の表がバッファの中で表の形にならないのは Mac も同じ（バッファは `|` と区切りの行に顔 table の色だけ。表の形はプレビュー C-c C-c p） | external/nem.mac/Resources/modes/markdown.js mdSyntax・Sources/nem/FrameView.swift drawLine |
| K-PV-2 | プレビューのリンクで開くのは http・https・mailto と、実行されない種類のローカルのファイルだけ（Mac は何でも OS の既定で開く）。相対の参照で返すのは画像と CSS だけ。リンクを押して実際に開くところは未確認（試験の形では何も起こさない） | next/src/features/preview/window/PreviewWindow.cpp openExternally |
| K-PV-3 | 追従は 250 ms ごとに本文の版を見る形。大きい Markdown は作り直しのたびに全文を JS に渡し、写しにも HTML が載る（性能は未測定）。作り直しは頁の読み直しなので、ちらつきが出うる（画面に出した状態では未確認） | next/src/features/preview/Preview.cpp |
| K-PV-4 | 窓なしの実行（--drive・外の口だけ）では preview-buffer は true を返すだけで何も出ない（仕様は「未実装: preview-buffer（表示側が無い）」） | next/src/features/preview/Preview.cpp |
| K-CUST-1 | 顔の strike は custom.json の @faces に残すが、画面には打ち消し線を引かない（K-TEXT-2 と同じ欄が無いため）。nem.setFace の strike は覚えない | next/src/features/customize/Customize.cpp |
| K-CUST-2 | Ctrl+, で customize を開く口（メニュー「設定」・features §17 の固有の案）が無い。M-x customize で開く | next/src/shell/Shell.cpp |
| K-CUST-3 | custom.json が起動のときに読めなかった起動では、直しても保存しない（nem の起動し直しが要る）。型の合わない値は、利用者が変えるまでファイルに残す（mac は落とす） | next/src/core/Options.cpp saveOptions |
| K-OS-1 | エクスプローラーの連携（プログラムから開く・右クリックの「nem-next で開く」・nemac:・最近使ったファイル）は実機のレジストリでは未確認。試作の間は利用者が選んだ時だけ働く（next\install.ps1 -Register が置く印 nem-next.register か NEM_SHELL_REGISTER=1）。書く中身は NEM_SHELL_REGISTER_DUMP=<file> で見られる。登録を消す口はまだ無い | next/src/features/os/ShellIntegration.cpp |
| K-OS-2 | ジャンプリストは OS の自動の「最近」だけ。W-25 の固定タスク「新しい窓」は付けていない（引数なしの 2 つ目の起動は spec files-state §4.2 では「前に出すだけ」で、新しい窓にならないため） | next/src/features/os/ShellIntegration.cpp |
| K-OS-3 | テキストのドラッグ＆ドロップ・共有・トースト通知・Windows の検索は未着手（docs/os-integration.md） | next/src/shell/Shell.cpp onDrop |
| K-OS-4 | 起動の後に引数のファイルが開くまで、まっさらな LOCALAPPDATA の試験では数秒かかった（JS の場の立ち上げの後に開く。仕様の順どおり。性能は未測定） | next/src/core/Core.cpp run |
| K-OS-5 | マウス: 2 回押しの語の判定は IsCharAlphaNumericW（サロゲートの字は全部語とみなす）。最後の行より下を押すとバッファの末尾（nem.mac は最後の行のその桁）。実際のマウスでの確かめは未実施（中核は --drive の mouse の手で確かめた） | next/src/core/View.cpp handleMouse |
| K-PV-5 | 窓の試験で 1 回だけ（00:54・メモリが逼迫した時間）、プレビューの窓が出なかった。打った字を足す回だったのにバッファは未変更のまま終了しており、積んだ打鍵が届いていない見込み（プレビューの窓の側とは限らない）。原因は未調査。同じ版のその後の起動では出た。再発したら NEM_SNAPSHOT で主窓を撮ると切り分けられる | next/src/shell/Shell.cpp |
| K-TERM-1 | 端末の全角の判定が中身（termCharWidth・terminal.md §3.7）と窓の格子（ShellRender の isWide）で別の表。絵文字・一部の記号で桁がずれうる | next/src/shell/ShellRender.cpp isWide |
| K-TERM-2 | 端末の顔は「term:…」という名前で顔の表に足す。顔の一覧・customize に出うる。真色を大量に使う出力では顔が増え続ける（引くのは順に比べるので遅くなる・番号は 16 ビット）。打ち消し線は描かない | next/src/features/terminal/Terminal.cpp faceName |
| K-TERM-3 | 端末の日本語の変換中の表示・マウス・色の見え方は実の窓で確かめていない（確かめたのは窓なしの --drive） | next/src/features/terminal/Terminal.cpp |
| K-TERM-4 | M-!・M-\| の失敗の文言に、原因（先頭のコマンドが見つからない）を足していない（main の ExternalPrograms を載せ替えていない） | next/src/features/terminal/ShellCommands.cpp |
| K-SPEC-1 | external/nem.mac の scripts/spec-diff.py は `--allow <ファイル>` を渡すと使い方を出すだけ（引数の数を数えるのが allow のパスを除く前）。nem.mac への直しの提案。next/conformance.ps1 は固有の分を自分で除く | external/nem.mac/scripts/spec-diff.py main |
| K-SPEC-A1 | 【役 A】`insert` が null を返す。仕様は挿入した後のポイント（integer）。台本 21 本中 12 本がこれで落ちる | 台本 03・06〜09・11・13・15・17・18・20・21 |
| K-SPEC-A2 | 【役 A】戻り値が宣言（null）と違う: save-buffer がパス・set-mark が 0・kill-buffer が true・auto-fill-mode と read-only-mode が文字列 | 台本 05・09・10・11・16 |
| K-SPEC-A3 | 【役 A】buffer-list が名前だけの配列。仕様は {name, file, size, modified} の配列（並びも違う） | 台本 09 #13・10 #3 #12 |
| K-SPEC-A4 | 【役 A】isearch の結果がキーボードマクロに記録されない（K-ED-1 と同じ） | 台本 20 #8 #24 |
| K-SPEC-A5 | 【役 A】call-command の入れ子が誤りにならない | 台本 06 #10 |
| K-SPEC-A6 | 【役 A】transpose-chars が本文を書き換える。仕様の台本では誤り（未実装） | 台本 13 #12 |
| K-SPEC-A7 | 【役 A】completing-read-candidates が未実装 | 台本 14 #5 |
| K-SPEC-E1 | 【役 E】kill-compilation が未実装（apropos-command の一覧に出ない） | 台本 14 #4 |
| K-SPEC-E2 | 【役 E】compilation-mode・grep-mode・dired-mode の色付け（syntax）が登録簿に無い | next/conformance.ps1 の MUST |
| K-SPEC-H1 | 【役 H】save-options の recordable が仕様（true）と違う | next/conformance.ps1 の MUST |
| K-OS-6 | 最初の窓の位置と大きさは %LOCALAPPDATA%\nem-next\window.txt に覚える。画面の外の試験の形で大きさの保存と復元だけを確かめた（実際の画面の位置・最大化・複数の画面・拡大率の違う画面は未確認） | next/src/shell/ShellPlacement.cpp |
| K-CUST-4 | 起動の知らせの「読めなかったもの:」はファイルごとに別の項目で出る（仕様は 1 つにコンマ区切り。files-state §1.3）。読めない custom.json も知らせに入れる（options-modes §1.6 の読みは黙る） | next/src/core/Startup.cpp |
