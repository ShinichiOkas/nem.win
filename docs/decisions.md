# nem.win の固有の決定（W-1〜W-38）

番号は nem.mac の `docs/spec/platform.md` §4 を引き継ぐ。**状態**は「確定」か「仮」。

- **確定**: 師匠が決めた、または実装・測定の結果で裏付けた。変えるときは師匠の判断を取る
- **仮**: platform.md の推奨を仮に採用して実装を進める。実装・測定して確定する（2026-11-30 師匠「完全決定とせず実装、測定して確定してゆきましょう」）。確定したら状態を書き換え、根拠（測定値・実機の結果・日付）を添える

| 番号 | 問い | 採る案 | 状態 | 根拠・測定の予定 |
|---|---|---|---|---|
| W-1 | 実装言語と UI の土台 | **C++20 ＋ Win32 ＋ DirectWrite/Direct2D。CMake ＋ MSVC（Visual Studio Build Tools だけ。IDE 不要）。x64 のみ（32 ビットは作らない）。コンパイラは MSVC のみ（clang・mingw などの代替経路は置かない）。外部依存はゼロ（W-2）。過去の遺物（32 ビット・mingw・IMM32・レガシーのフォントや API）は持たない** | 確定 | 2026-11-30 師匠「基本的に賛成」。2026-11-30 師匠「32ビットも完全に捨てろよ、64ビットしかありえないからな」「過去のしがらみは完全に捨てろ」「そういう過去の遺物みたいなくそライブラリに依存させるとかありえない、Windows Native のモダンな実装と言ってるだろうが」（AI が独断で足した clang/llvm-mingw の代替経路 a7267be は 5ec46cc で revert。その測定値も破棄）。理由: 軽量・依存なし・Win32 API（ConPTY・CredWrite・TSF・IFileOperation）を直接叩ける。測定: MSVC x64 での exe の大きさ・ビルド時間は**未測定**（この PC に Build Tools が無い。入ったら install.bat を通して測る） |
| W-2 | 拡張言語・JS エンジン | **JavaScript（標準の完全な JS。サブセット・JS 風の自前言語は作らない）。エンジンは Windows 標準の WebView2 ランタイム（Edge の V8。Windows 11 に同梱され OS 側で更新され続ける）。同梱・自前の JS エンジン（QuickJS-ng を含む）は置かない。外部依存はゼロ** | 確定 | 2026-11-30 師匠「JSで行きましょう」→「なるほどWebView2に決定しよう。いろいろ検討する時間が無駄でバカバカしい、もう決定で進め」。JS を採る理由は言語の好みではなく、mac で OS 標準のエンジン（JavaScriptCore）があり**メンテフリーで常に最新の実装が得られる**から（師匠「スクラッチで作ったらメンテが必要になって無駄なコストが発生する」）。Windows でこの理由を満たすのは WebView2 だけ。QuickJS-ng（同梱・版を自分で追う）と自前実装（サブセット＝仕様の矮小化）は却下。測る: ホスト〈nem〉⇄ V8 の往復の遅さ（TAB の字下げ・フックが 1 コマ 16 ms に収まるか）、WebView2 の起動時間、ランタイム不在時の案内（Evergreen ブートストラップ）。結果は決定を覆さず、作り方（呼び出しの束ね方・非表示の WebView2 の持ち方）に反映する |
| W-3 | LLM の設定の置き場 | `~/.nem/llm.json`（レジストリは使わない。秘密は入れない） | 仮 | nem.mac が UserDefaults のままでも nem.win は llm.json で始める。持ち運びの実機で確かめる |
| W-4 | 外部操作の口の通り道 | AF_UNIX `%USERPROFILE%\.nem\nem.sock` を既定、名前付きパイプは代わり | 仮 | 測る: Windows 10 1803+ の AF_UNIX の可用性、権限（0600 相当を ACL でどう作るか）、nem-mcp からの見つけ方。ダメなら名前付きパイプ `\\.\pipe\nem-<sid>` に切り替える |
| W-5 | grep の既定 | `grep-command` の宣言の既定は `git grep -n`（git が無ければ `findstr /s /n`）。**宣言の値のままなら走らせる場所で選ぶ**: git の管理下は `git grep --untracked -n`（作ったばかりの未追跡のファイルも探す。nem.mac の `grep -r` に合わせる。.gitignore の物は除く。2026-12-01）、管理外は `git grep --no-index -n`、git が無い（起こせない）ときは `findstr /s /n`。利用者の値と同梱の `grep.js` が替えた既定は変えない | 仮 | 出力の書式 `file:line:text` は features.md に合う。`grep-command` の既定値は固有として spec-diff の allow に入れる。2026-11-30 実測（git 2.52.0・Windows 11。nem と同じ `cmd /d /s /c "chcp 65001>nul & …"`、UTF-8 のファイル、git の外）: ① `findstr /s /n "日本語" *` は行があるのに終了コード 1（0 件） ② `findstr /s /n "alpha only" *` は語ごとの OR で 2 行に当たる（該当は 0 行） ③ `git grep -n "日本語" .` は `fatal: not a git repository` で終了コード 128 ④ `git grep --no-index -n "日本語" .` は見つかる ⑤ `git grep --no-index -n "alpha only" .` は 0 件（正しい） ⑥ `git grep --no-index -n "beta only" .` は該当の 1 行。nem の窓でも ④⑥ と pattern を渡す形を確認。確定の前に測る: 大きい非 git の木での速さ |
| W-6 | URL スキームの名前 | 両版とも `nemac:` を残す（`HKCU\Software\Classes\nemac`） | 仮 | 改名の益が無ければそのまま確定 |
| W-7 | 端末内の AI（`M-x siri` 相当） | 当面作らない（未実装として登録） | 仮 | Windows AI の API（Phi Silica）が普通の PC に来たら作る |
| W-8 | 端末の中の Ctrl+V | `C-v` として端末へ送る。貼り付けは Shift+Insert と `C-y` | 仮 | 実機で Claude Code を動かして確かめる |
| W-9 | 同梱の JS の取り込み | nem.mac の built-in の JS（今は nem.mac の `Resources/modes/`。`Resources/scripts/` に改める決定済みの同期項目。W-37）を git submodule で取り込み、配布先の `nem-resources\scripts` へ写す。手で写さない | 仮 | CI（selftest）で「同梱の JS が nem.mac の版と同じ」を確かめる。OS で違う中身は `nem.platform` の分岐として nem.mac 側に足す |
| W-10 | パスの正規化と外へ出す表記 | 中も外も OS の表記（`\`・ドライブ文字は大文字）。台本の実行器だけが比べる前に `/` へ揃える。`~` は `~/`＋残りを OS の区切りで | 仮 | 台本 09・13 を通して決める。台本 21 本は全部通る（2026-11-30）。役E の仮の採用: ① ファイル名の問いの初期値はいまのディレクトリ。その後ろに打ち足したドライブ指定・`~`・UNC はそこから採る（`substituteTypedPath`。nem.mac には無い。Windows のパスの途中に `C:` は現れない。履歴には打ったままが残る） ② 起動時の `*scratch*` のディレクトリは concepts.md §2.8 の Windows の案（システムの場所・ドライブや共有のルートはホーム）。2026-12-02（nem.mac 72bc637・S-52）: 起動用のコマンドで起こせば、ルートやシステムの場所でも打った場所のまま。Windows では起動用のコマンドが `nem.exe` そのものなので、起こした親がコンソールを持つ起動をコマンドからとみなす（`AttachConsole` で調べてすぐ放す。置き換わる時だけ調べる。親がコンソールを持つ場合・持たない場合の起動で確かめた。実物のエクスプローラー・スタートメニューからは未確認） |
| W-11 | シェル・引用・出力の文字コード | 端末は `pwsh.exe`→`powershell.exe`→`%ComSpec%`。M-!・M-\|・compile・grep・`&` は `cmd.exe /d /s /c "…"`。引用は cmd の `"…"`（`"`→`\"`、`%`→`%%`）。出力は UTF-8→CP932 の判定、子には `chcp 65001` 相当 | 仮 | 同梱 project-types.js の `gradlew.bat build`・`cmake … && …` が動くかで確かめる |
| W-12 | 誤りの行の正規表現を Windows パス・MSVC 形に広げるか | 両版で広げる。決めるまでは今の正規表現 | 仮 | nem.mac も同じにするときに同時に |
| W-13 | ICU と Unicode の版 | OS の ICU（`icu.dll`）を使い、版は揃えない。台本に版で変わる文字を入れない | 仮 | 書記素の境界・正規表現の文字クラスを台本 01・07 で確かめる |
| W-14 | CP932 の変換表 | Windows の CP932（MultiByteToWideChar）に両版で揃える | 仮 | WAVE DASH 系・NEC/IBM 拡張を台本 16 に足して確かめる |
| W-15 | OS に残すキー | Alt+F4・Alt+Space は OS に残す（`M-<f4>`・`M-SPC` はキー名にしない）。F10 はメニュー。char モードの貼り付けは Shift+Insert と `C-y` | 仮 | 実機で確かめる |
| W-16 | 既知の「現状」の揃え方 | すべて Emacs に寄せて nem.mac を直す。直すまでは nem.mac の現状が仕様 | 仮 | nem.mac 側の進み次第 |
| W-17 | 非同期のツールが書くバッファ | 呼んだ時点のバッファを目印で覚えてそこへ書く | 仮 | ai.md §5.4 に従う |
| W-18 | 端末内 AI の提供元の名前 | 提供元 `local-os`（仮）を両版に足し、mac では `apple` の別名。コマンド名 `siri` は残す | 仮 | W-7 と一緒に |
| W-19 | Dired の権限の欄と自然順 | 読み取り専用なら `r-xr-xr-x`、ほかは `rwxrwxrwx`。自然順は `StrCmpLogicalW` | 仮 | mac と食い違う名前は台本に入れない |
| W-20 | 細かいもの | 入口で CRLF→LF・クリップボードは CRLF で書き LF で読む・`*Messages*` は作らない・mark ring は作らない・`setBufferText` は取り消しに残さない・BOM は読み飛ばす・AltGr で文字が出るなら文字入力・Insert は `<insert>` | 仮 | AI の 3 つ（anthropic の要求・nem-agent の終了コード・gemini のツールコール）は nem.mac で揃えてから |
| W-21 | macros.json と JS コマンドの名前のぶつかり | JS が勝つ（後勝ち）。置き換えたら起動のまとめに「マクロ <名前> を JS のコマンドが置き換えました」 | 仮 | — |
| W-22 | Ctrl+Shift+文字 | Shift を落として `C-a` として扱う（mac と同じ）。char モードの端末だけ `C-S-…` を残す | 仮 | keys.md §2 に従う |
| W-23 | 状態の置き場と起動の口 | 状態は `%USERPROFILE%\.nem`。起動の口は `nem.exe` 自身が兼ね、起動中の nem へは外部操作の口（W-4）で `find-file` を送る（口が無ければ WM_COPYDATA）。`NEM_HOME` で置き場を既定と違う所にした起動は、起動の口（ミューテックス名・主窓のクラス名）も別にして、利用者の nem へ渡さない（2026-11-30 実機で確認） | 仮 | W-4 の結果に連動 |
| W-24 | ファイルの関連付けを登録する時期と拡張子の範囲 | 初回起動時に `HKCU\Software\Classes` へ登録（install.bat では触らない）。拡張子は built-in のメジャーモードが知る物（.c/.h/.cpp/.java/.js/.swift/.md/.txt）＋「プログラムから開く」の候補に `nem` を載せる | 仮 | 2026-11-30 os-integration.md の役が見つけた未決。実機で確かめる |
| W-25 | ジャンプリストのタスクの引数の文法 | `nem.exe [+行] ファイル…`（W-23）だけを使い、独自の `--…` は作らない。タスクは「新しい窓」のみ | 仮 | 同上 |
| W-26 | パッケージ ID を持たない exe のトースト通知の方式 | AUMID をレジストリに登録してトースト（WinRT）。要確認。ダメなら `Shell_NotifyIcon` のバルーン | 仮 | 同上。compile 完了の通知で測る |
| W-27 | WSL のパス（`/mnt/c/…`・`\\wsl$`）の扱い | `\\wsl$\<distro>\…` は UNC として普通に開く。端末の出力の `/mnt/c/…` は誤りの行の正規表現に足さない（W-12 と一緒に決める） | 仮 | 同上 |
| W-28 | 外部ツールの状態の画面と、依存が足りないときの失敗の表示 | コマンド `customize-external-tools` と `*Customize External Tools*`（`customize-mode`。`*Customize*` の 3 行目から RET でも開く）に依存 9 行を出す。足すコマンドは 1 つで、設定項目・モード・キーは足さない。クラウドは呼ばず鍵の有無だけ、接続はループバックの ollama だけ。版の確認は起こせる exe だけを cmd を通さず直接起こす。nem.mac にはまだ無い（共通仕様の文書は `docs/spec-external-tools.md`。画面は決定、失敗の表示は未決） | 仮 | 2026-11-30 利用者の依頼「M-x grepなど外部ツールに依存するコマンドがいくつかあるよね、それらについては、custmomizeなどでステータス確認ができたほうがいい」。nem-selftest と窓の撮影で確認。spec-diff の変化は `info: command extra: customize-external-tools` だけ（必須の食い違いは増えない）。確定は利用者が使ってから |
| W-29 | Windows のシャットダウン・サインアウト・再起動マネージャーと、未保存のファイル | 未保存のファイルがあれば `WM_QUERYENDSESSION` で `ShutdownBlockReasonCreate` に件数と名前（255 字以内）を登録して FALSE を返し、エコー領域にも同じ理由を残す。ハンドラでは尋ねない・窓を出さない。`WM_ENDSESSION`（FALSE＝取りやめ）で理由を下ろす。未保存が無ければ TRUE。利用者が OS の画面で「このまま続ける」を選ぶ・強制の終了（`ENDSESSION_CRITICAL`）は止められず、未保存は失われる（復旧用の写しは作らない） | 仮 | 2026-11-30 役I。実装の根拠は Windows の作法（ShutdownBlockReason）。確かめは自分の nem の窓へメッセージを送り、返り値と `ShutdownBlockReasonQuery` の理由を読んだ。実際のシャットダウン・サインアウトの画面は未確認。nem.mac に対応物は無い（`applicationShouldTerminate` が無い） |
| W-30 | マウス（ホイール・クリック） | nem.mac の `FrameView.swift` の scrollWheel・mouseDown に合わせる。違い: ① 開いているミニバッファの入力を押すとポイントを置く（nem.mac は扱わない） ② 端末のホイールは指している窓の端末へ直接送る（nem.mac はいまのバッファのコマンドを通す） ③ 窓を替える・ポイントを置く押下は、先に isearch・query-replace と前置きキーを終え、直前のコマンドを忘れる（前後の kill をつながない） ④ 1 目盛りの行数は Windows の設定（`SPI_GETWHEELSCROLLLINES`）。座標はメッセージのものだけを使う。ドラッグと 2 回押しは未対応 | 仮 | 2026-11-30 役I。nem-selftest（MouseTests）と、自分の nem の窓へメッセージを送る撮影で確認。実物のマウス・タッチパッドと拡大率 100% 以外は未確認 |
| W-31 | 編集画面の Markdown の表 | **Mac の仕様 `external/nem.mac/docs/spec/display.md` §6 に置き換わった（nem.win だけの決定は無い）。** 文法の宣言の鍵 `alignTables` が真のモードで揃える。ポイントの行も揃えたまま・表の行は折り返さない・独自の設定項目 `markdown-table-display` は消した | 確定（共通仕様） | 2026-12-01 利用者の決定（原文は docs/spec-markdown-table.md）。nem.mac 0bd73ac |
| W-32 | 画面（桁・折り返し・横スクロール・行番号） | **正は nem.mac の仕様 `external/nem.mac/docs/spec/display.md`。** ① 桁の幅より広い字形（Windows のフォントでは 1 桁と決まる ①※ など）は、**縮めずに桁の頭からそのまま描く**（nem.mac の `FrameView.swift` drawGrid と同じ。右の桁に字があれば重なって見える。2026-12-01 の「縮めて桁に収める」の仮の決めは、利用者の決定「見た目も含めて Mac と完全に同じ」から自明なので取り下げた）。nem.win だけの決め: ② 横のホイールと Shift+ホイールは 1 目盛り 4 桁、縦は 3 表示行 ③ IME の未確定の折り返し直しは Shell が同じ `layoutLine` で行う（窓の下へ出る時は上の行を詰めて見せる）。変換中の文節の太い下線は TSF の表示属性から取る | 確定（①は Mac と同じ・②③は仮） | 2026-12-01 利用者の決定と nem.mac 0bd73ac。`scripts\conformance.ps1` 22/22（22-display を含む）・画面の外の窓の撮影（役 W） |
| W-33 | 暗い表示のメニュー | nem.mac のメニューは OS の明暗に従うので同じにする。Win32 には公開の口が無いので、帯は uxtheme が送る WM_UAHDRAWMENU・WM_UAHDRAWMENUITEM を受けて描き、開いたメニューは uxtheme の序数 135（SetPreferredAppMode）・136（FlushMenuThemes）を使う（どれも非公開）。メニューは OS の標準のまま（項目の動き・ニーモニックは変えない）で、口が使えなくなっても明るいメニューに戻るだけ。公開の口だけで済ませる案（帯を MFT_OWNERDRAW にする。開いたメニューは明るいまま・ニーモニックは自前）は採らなかった | 仮 | 2026-12-01 役 D。帯は撮影で確認。開いたメニューは未確認 |
| W-34 | 今動いている版の確かめ（`M-x version`） | **nem.win の追加**（共通仕様の章と `generated/registry.json` に版を表示するコマンドは無い。利用者の依頼で名前は `version`）。引数なし・戻り値の型 `string`（エコーと同じ文）・対話で呼ぶとエコーに出す・remote は既定の `write`（`read`・`never` の集合は共通仕様のまま。`spec-diff.py` では `info: command extra` だけ）。版の表記は `<番号> (<commit>, <ビルドの日時（分まで）>)`（例 `0.1.1 (abc1234, 2026-12-02 00:32)`）。番号の置き場は根の `version.txt` の 1 つ: 先頭の 2 つ（大.小）は対応している共通仕様の版（nem.win と nem.mac で同じなら同じ仕様に対応）、3 つ目は同じ仕様の版の中の修正番号（修正版を配るたびに上げ、Windows と Mac は別々に数え、仕様の版が上がったら 0 に戻す）。1.0 にする時期は利用者が決める。今の仕様の版は 0.1。文面: ① `nem <番号> (<commit>, <日時>) 置かれた版と同じ <場所>` ② 起動の後に新しい版が置かれた時 `この起動より新しい版が置かれています（<番号> (<commit>, <日時>)）。閉じて起動し直してください 起動中: <番号> (<commit>, <日時>) <場所>` ③ 置かれた版のビルドが起動中より前 `この起動と違う版（起動中より前のビルド）が置かれています（…）。閉じて起動し直してください …` ④ 読めない時 `nem <番号> (<commit>, <日時>)・置かれている版は読めません（<理由>） <場所>`。未コミットの変更があるビルドは `<commit>（未コミットの変更あり）`、git が使えないビルドは `commit 不明`。置かれている版より後に作られた版は分からないので「最新」とは言わない。commit と日時は毎回のビルドで `cmake/build-info.cmake` が書く。番号は exe の版の情報（`FILEVERSION`・`NemVersion`・`ProductVersion`）・nem-mcp の `serverInfo.version`・「nem について」にも同じ値が入り、`NemCommit`・`NemBuildTime`（秒まで。置き換えの検知に使う）も版の情報に入る。ディスクの exe は実行せずファイルのバイトから版のリソースを読む（`GetFileVersionInfo` は自分の起動した場所を渡すと、置き換えた後も読み込み済みの自分の版を返した）。確かめは `scripts\version-test.ps1` | 仮 | issue #35。nem.mac に同じコマンドが入るなら、名前と文面をそちらに合わせる |
| W-35 | JS から LLM を 1 回呼ぶ `nem.generate`（仮） | **利用者の決定 2026-12-02**: `js-generate` の既定は「オン」（[共通仕様の文書](spec-generate.md) §5・§9 の J-1。送るたびにエコーと `*Generate*` へ記録）。取り消しは tag ＋ `nem.cancelGenerate(tag)`（J-2 は推奨のまま）。nem.win が先に実装（起動版 0.1.6）。検査 1〜5 は `js/worker.js`、6 以降と通信・鍵・提供元ごとの形はコア（`src/features/ai/Generate*.cpp`）。`maxTokens` の欄: ollama は `options.num_predict`、openai は `max_completion_tokens`、grok は `max_tokens`、gemini は `generationConfig.maxOutputTokens`（本物では ollama だけ確認）。nem.mac は未反映（決定済み。Mac も同じにする） |
| W-36 | パッケージ（`~/.nem/scripts/`・ヘッダ・機能の版・`-q`・`package-load-list`）（仮） | **利用者の決定 2026-12-02**（[共通仕様の文書](spec-packages.md)・#51。U-1: 要求の判定は `nem` が「以上」・機能が「大版が同じで小版が以上」。U-2: `-q` は `custom.json` も読まない。ほかの未決も推奨のとおり）。nem.win が先に実装（起動版 0.1.8）。読み込みの処理・ヘッダの解析・要求の判定・読み込みの記録はコア（`src/core/Packages.cpp`・`Startup.cpp`）、`list-packages` の表示は同梱の `resources\scripts\packages.js`、`describe-package` は名前の確認と補完をコア（`src/features/help/PackageCommands.cpp`）・表示を JS の `package-describe`。`C-h P` は nem.win では C-h が DEL なので `<f1> P`。JS だけの更新は `scripts\deploy.ps1 -ScriptsOnly`（修正番号は上げない）。nem.mac は未反映（決定済み。Mac も同じにする） | 仮 | 台本は `scripts\packages-test.ps1`・単体は `tests\packages`。実物のキーボードでの打鍵は未確認 |
| W-37 | JS の置き場の名前（`modes` を撤廃し `scripts` に一本化）（仮） | **利用者の決定 2026-12-03**（#52。「同じ種類のものを入れるのにmodesとscriptsが両方あるのはおかしい」）。built-in は実行ファイルの隣の `nem-resources\scripts\`、user は `~/.nem/scripts/`（`user-scripts-directory`）。読む順は built-in → user → init.js のまま。nem.win は旧 `nem-resources\modes\` を読まない（空のときの誤りに旧い置き場がある旨を足した）。`install.ps1`・`deploy.ps1` は前の台本が置いた物を移した後に消す。リポジトリ内の nem.win だけの built-in は `resources\scripts\`。台本は `copy-builtin-scripts.ps1`・`deploy.ps1 -ScriptsOnly`・`tests\builtin-bytes`。**nem.mac も `Resources/modes/` を `Resources/scripts/` に改める（決定済みの同期項目。[spec-sync S-79](spec-sync.md#s-79)）**。意味が別の「モード」（メジャー・マイナーモード）は変えない | 仮 | 実装は起動版 0.1.9。新しい置き場の確かめは `scripts\packages-test.ps1`・`tests\builtin-bytes\check.ps1`・`install.ps1` を一時の置き先で通した結果 |
| W-38 | 文書・issue・commit の用語: 「決定」と「未決」（仮） | **利用者の決定 2026-12-03**（原文: 「spec-sync.mdに書いてあることは提案ではないよ、提案を書いてくれといった覚えは無い。winで実装を決定したことはmacでも決定でなくてはならない。誤解のある書き方はしないで」）。追跡表・共通仕様の文書・issue・commit に「提案」「提案中」と書かない。**決まったことは「決定」**（nem.mac の欄は「未反映（決定済み。Mac も同じにする）」）、**利用者の判断待ちだけ「未決」**。決定の根拠は、利用者が決めた・nem.win に実装して起動版に入れた・この表の W-*（仮を含む）のどれか。この表の「仮」（実装・測定して確定する）は別の語で、決定の一種。語の表は [spec-sync.md の「状態の語」](spec-sync.md#追記の仕方)。共通仕様の文書は `docs/spec-<主題>.md`（`proposal-*.md` から改めた） | 仮 | 2026-12-03 に spec-sync.md の全行を分類し直した（決定 32・未決 19）。CLAUDE.md の「正はどこか」にも同じ決まりがある |
| W-39 | 共通仕様で決まっていない物は、まず GNU Emacs の動きを一次資料で確かめて決める（仮） | **利用者の指摘 2026-12-03**（原文: 「いや、、ほとんどemacsの仕様を確認すればいいだけのものじゃないか。調べもせずに未決にしてないか？基本的にemacs互換のプロジェクトなんだがな」）。「利用者が決めた記録が無い」だけで未決に置かない。順序: ① Emacs の動きを一次資料（公式マニュアル・Emacs のソースの関数の定義。`master` と最新の安定版）で確かめ、根拠（URL・関数名・要点）を記録する ② 決まらなければ、決まっている原則（Emacs 互換・AD-1〜AD-6・共通仕様）から導く ③ 仕様の文と nem.mac のコードが違うときは、Emacs の動きと AD に照らして正しい側に合わせ、文が曖昧・不足ならコードの動きを文にする。**未決にしてよいのは、Emacs でも既に決まった原則でも共通仕様でも決まらない物だけ**で、何を確かめて決まらなかったかを書く。違えてよいのは決まった物だけ（`C-h` は DEL・正規表現は ICU・文字コード・改行・Mail は基本から外す・ispell は保留など）。決める動きは名前付きコマンド（Emacs と同名）の動きとして書き、Emacs の名前と nem の登録簿の名前を添える（AD-1） | 仮 | 2026-12-03 に spec-sync.md の旧・未決 19 件（S-16・S-20・S-26〜S-29・S-33・S-36・S-37・S-39・S-48・S-54〜S-58・S-60・S-62・S-63）を調べて全件決定に移した（未決は 0）。実装は AD-1 の是正の後 |

## 固有の部品の対応（platform.md §1 の Windows 側）

| 部品 | nem.win |
|---|---|
| 描画 | DirectWrite ＋ Direct2D で自前。等幅の格子・全角は 2 桁 |
| 外観 | `named` 色を Windows の明暗テーマと UISettings のアクセント色に割り当てる |
| 既定のフォント | `font-family` が空なら `Cascadia Mono`、日本語の代替は `BIZ UDGothic`（Windows 10 1809 以降に同梱。`MS Gothic` などレガシーのフォントには落とさない） |
| キー | WM_KEYDOWN／WM_SYSKEYDOWN。Alt＝Meta。Win キーは OS に残す。⌘ に当たる修飾は置かず、メニューにアクセラレータは付けない |
| IME | TSF。前置きキーの直後の 1 打は仮想キーを英字配列で読み IME に渡さない。英字だけのミニバッファの間は IME を閉じ、終わったら戻す |
| クリップボード | Win32（CF_UNICODETEXT） |
| ごみ箱 | IFileOperation（FOFX_RECYCLEONDELETE） |
| 秘密 | 資格情報マネージャー（CredWrite／CredRead、CRED_TYPE_GENERIC）。対象名 `app.nem.win.llm/<提供元>` |
| HTTP | WinHTTP（SDK は使わない） |
| 端末（PTY） | ConPTY（CreatePseudoConsole） |
| インストール | `install.bat`・`build.ps1`。置き先は ① `-InstallDir` ② `AGENT_INSTALL_DIR` ③ `%USERPROFILE%\.local\bin`。置くのは `nem.exe`・`nem-mcp.exe`・`nem-agent.exe` とbuilt-in の JS（submodule の `external\nem.mac\Resources\modes`〔nem.mac の置き場の名前〕と `resources\scripts\` → 置き先の `nem-resources\scripts`。W-9・W-37）。置き先は他の道具と共有する bin フォルダなので、フォルダ名は nem のものと分かる `nem-resources`（nem.exe も汎用の `Resources` は探さない: 他の道具の `*.js` を読んで走らせない）。置いた物は `nem-resources\nem-install-manifest.txt` に記録し、掃除（nem は `*.js` を全部読むので、上流で消えた物を残さない）はそこに載った物だけ。印の無いフォルダ・リンク・稼働中の exe は何も書かずに失敗し、稼働中の nem は殺さない。置いた後に置き先の `nem.exe` を `NEM_INSTALL_CHECK` で起こし（窓なし・`~/.nem` は読まない）、読んだ場所が置き先で、全部が誤りなく読めて、中身が submodule と同じことを確かめる |
| プラグイン | コアは Build Tools だけでビルド。パッケージ拡張（MSIX）が要るものはプラグイン。プラグインが無くてもコアは完全に動く |

## 変更の記録

| 日付 | 内容 |
|---|---|
| 2026-11-30 | 初版。W-1・W-2 を師匠の決定で確定、W-3〜W-23 を仮採用 |
| 2026-11-30 | W-1 に最初の測定値（exe 858 KB・clang）、W-24〜W-27 を仮で追加 |
| 2026-11-30 | W-1 の文から QuickJS-ng の残存を削除（W-2 に揃える）。os-integration.md の関連付けの登録時期を W-24 に揃える |
| 2026-11-30 | W-28（外部ツールの状態の画面）を仮で追加。W-5 を実測で書き直し、git の管理外の既定を `git grep --no-index -n` に |
| 2026-11-30 | W-29（Windows の終了・サインアウトと未保存のファイル）を仮で追加 |
| 2026-11-30 | インストールの行に同梱の JS の置き場（`nem-resources\modes`）・掃除・自己検査を追記（W-9 の導入側） |
| 2026-11-30 | W-30（マウス）を仮で追加 |
| 2026-12-02 | W-34（`M-x version`）を仮で追加 |
| 2026-12-03 | W-37（`modes` の撤廃・`scripts` への一本化）を仮で追加。W-9・W-36・インストールの行を新しい置き場の名前に。上のインストールの行の記録（2026-11-30）は当時のまま（置き場は `nem-resources\modes` だった） |
| 2026-12-03 | W-38（文書・issue・commit の用語: 決定と未決）を仮で追加。`proposal-*.md` を `spec-*.md` に改名 |
| 2026-12-03 | W-39（共通仕様の未決は、まず Emacs の動きを一次資料で確かめて決める）を仮で追加。spec-sync.md の旧・未決 19 件を決定に移した |
