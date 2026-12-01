# OS・アプリ連携の対応表（Windows）

方針（CLAUDE.md・nem.mac の師匠の宣言 2026-11-28 を引き継ぐ）: Windows ネイティブとして、OS とアプリの連携機能にはすべて対応する。手本は nem.mac の `docs/os-integration.md`。部品の対応は `docs/decisions.md`「固有の部品の対応」と nem.mac の `docs/spec/platform.md` §1。

状態の印（絵文字は使わない）:

- **済**: 対応済み・実機で確かめた
- **一部**: 実装したが未検証、または一部だけ
- **未着手**: まだ作っていない
- **対象外**: 作らない。理由を添える

状態の列は今の版のもの。登録の名前は作り直し前の nem.win と同じ。登録は nem が起動の時に自分で `HKCU` に行う（W-24。作り直し前の nem.win と同じ。2 つ目の起動は渡して終わるので登録しない。同じ値なら書かない。最後に起こした `nem.exe` を指す。`install.bat` はレジストリに書かない）。確かめと撮影の起動は `NEM_NO_SHELL_REGISTER=1` で止める（画面の外の試験の形でも書かない）。`NEM_SHELL_REGISTER_DUMP=<file>` は書くはずの中身を書き出すだけ。**実際のレジストリへの書き込みは未確認**（書き出しで中身だけ確かめた）。`nemac:` は `nem.exe` でない exe が持っていれば取らない。`nemac:` のリンクからのネットワーク上の場所（`\\` で始まるパス）は開かず、理由をエコーに出す（#6。コマンドライン・`file:`・ドロップは開く）。

リポジトリの根の `install.bat` は nem を組んで置く（引数は `install.ps1` へ。置き先は -InstallDir → AGENT_INSTALL_DIR → %USERPROFILE%\.local\bin。同じ置き先に前の nem があれば置き換える）。

登録を消す（取り除く時に使う。次に nem を起こすとまた登録する）: `install.ps1 -Unregister`（この置き先を指すスタートメニューの項目・`nem --unregister-shell` で HKCU の nem の登録とジャンプリストの最近。exe と資源は残す）。消す中身は `NEM_SHELL_REGISTER_DUMP=<file>` を立てて `nem --unregister-shell` で書き出せる（何も消さない）。実際に消すところは未確認。

試験の口: `NEM_OS_DUMP=<file>`（通知・共有・外へのドラッグを OS に出さず、中身を書き出す）・`NEM_TEST_DROP=<file>`（試験の形だけ。ファイルの文字を窓の受け口へ直接落とす）。

層: **コア** = Visual Studio Build Tools だけでビルドでき、`nem.exe` 本体に入る。**プラグイン** = MSIX のパッケージ拡張・パッケージ ID が要るもので、別にビルドして後から入れる。プラグインが無くてもコアは完全に動き、プラグインは外部操作の口（W-4）か URL スキーム（W-6）を呼ぶだけの薄いつなぎにとどめる（nem.mac の「コアとプラグインの分離」と同じ）。

不確かな API 名は「要確認」と書く。

## nem.mac との突き合わせ（external/nem.mac 083963f のコードを読んだ）

- **通知**: nem.mac は OS の通知を出さない（`Sources/` に UserNotifications・Dock の跳ねの呼び出しは無く、あるのは `NSSound.beep` だけ。nem.mac の `docs/os-integration.md` の通知は未着手）。nem.win の通知は nem.mac に手本の無い Windows 側の追加。
- **共有・ドラッグ＆ドロップ**: nem.mac のコードに窓へのドロップ（NSDraggingDestination）・共有（NSSharingServicePicker）の実装は無い（同じ表で未着手）。
- **メニュー**: nem.mac の `AppDelegate.buildMenu` の項目は、「nem を隠す」（Windows に当たる操作が無い）を除いて nem にある。「nem について」「設定…」「終了」は mac の nem メニューの代わりにヘルプとファイルに置いている。nem.mac に無かった「コマンドを実行…」「新しいフレーム」「ヘルプの一覧」「キーの説明」は外した（利用者に見える物は nem.mac と同じ、の決まり。コマンドは M-x とキーで使える）。「ファイル > 選択範囲を共有…」は Windows の共有のための項目（mac には無い）。

## 表

| 連携 | 内容 | Windows の仕組み | nem.mac の対応物 | 状態 | W-* | 層 |
|---|---|---|---|---|---|---|
| エクスプローラーの「プログラムから開く」 | 右クリック > プログラムから開く に nem が出る | `HKCU\Software\Classes\Applications\nem.exe\shell\open\command`（`"%1"`）と `OpenWithList`／`SupportedTypes` | Finder の「このアプリで開く」（CFBundleDocumentTypes） | 一部（起動の時に登録。書く中身を出力して確認。レジストリへは未確認） | W-23 | コア |
| 既定のアプリ・ファイルの関連付け | 拡張子を nem に関連付けて、ダブルクリックで開く | `HKCU\Software\Classes\.ext` と ProgID（`nem.win.file`）。登録は初回起動時（`HKCU`。`install.bat` では触らない。W-24）。ユーザーの既定の選択は `UserChoice` が OS 保護でスクリプトから書けないため、設定アプリ（ms-settings:defaultapps）を開いて利用者が選ぶ | Finder のダブルクリック・CFBundleDocumentTypes | 一部（ProgID と候補の登録だけ。起動の時。既定は奪わない。レジストリへは未確認） | W-23 | コア |
| 「nem で開く」の右クリック項目 | 任意のファイル・フォルダーの右クリックに直接出す | `HKCU\Software\Classes\*\shell\nem`（クラシックメニュー。Windows 11 では「その他のオプション」の中）。Windows 11 の新しいメニューに直接出すのは IExplorerCommand＋パッケージ ID が要る（要確認） | Finder のサービス | 一部（クラシックメニュー。起動の時に登録。レジストリへは未確認） | W-23 | クラシックはコア／新メニューはプラグイン |
| URL スキーム `nemac:` | `nemac://open?path=…&line=…&column=…` で起動・既存の nem へ渡す | `HKCU\Software\Classes\nemac`（`URL Protocol`・`shell\open\command`）。引数は起動の口（W-23）へ流す | CFBundleURLTypes の `nemac://`（いまは open だけ） | 一部（引数で受ける側は画面の外の窓で確認。スキームの登録は起動の時・レジストリへは未確認。ネットワーク上の場所は開かない・#6） | W-6・W-23 | コア（プラグインの土台でもある） |
| コマンドライン起動と単一インスタンス | `nem.exe [+行] ファイル…`。起動中の nem があればそこへ `find-file` を送り、無ければ自分が立ち上がる | 名前付き mutex で起動中を見つける。渡す道は外部操作の口（AF_UNIX `%USERPROFILE%\.nem\nem.sock`。ダメなら名前付きパイプ）、口が無ければ `WM_COPYDATA`。`+行` は files-state.md §4.2 に従う | ランチャー `~/.local/bin/nem`（zsh）と URL 経由 | 一部（+行・フォルダー・無いファイル・2 つ目の起動の受け渡し〈WM_COPYDATA〉を画面の外の窓で確認。前面に出る所は未確認） | W-4・W-23 | コア |
| ジャンプリスト（最近使ったファイル） | タスクバーの nem の右クリックに最近のファイル | `SHAddToRecentDocs`（ファイルを開く・保存するたび）と `ICustomDestinationList`／自動の「最近」。ファイルの関連付けが登録済みのとき出る | 最近使った項目（NSDocumentController） | 一部（ファイルを開くたびに SHAddToRecentDocs。実機は未確認） | W-23 | コア |
| ジャンプリスト（タスク） | 新規バッファ・開いているバッファ・`*scratch*` などの固定タスク | `ICustomDestinationList` ＋ `IShellLink`（引数 `nem.exe --…`。実際の引数の文法は未決・要確認） | Dock メニュー（applicationDockMenu） | 未着手（引数なしの起動は前に出すだけで「新しい窓」にならない。K-OS-2） | W-23 | コア |
| タスクバーの進捗 | compile・grep・LLM 応答など長い処理の進み具合・エラーの色 | `ITaskbarList3::SetProgressValue`／`SetProgressState` | 該当なし（Dock のバッジに近い） | 未着手 | — | コア |
| タスクバーのサムネイル | 窓のサムネイルと、サムネイルのツールバー（任意）。ホバーのプレビュー | `DwmSetIconicThumbnail` は不要（通常の窓は自動）。`ITaskbarList3::ThumbBarAddButtons` は後回し（要確認） | 該当なし | 未着手 | — | コア |
| タスクバーのバッジ・点滅 | 外から完了を知らせる（通知を出さない軽い版） | `ITaskbarList3::SetOverlayIcon`・`FlashWindowEx` | Dock のバッジ | 一部（点滅は通知と一緒に出す。画面では未確認。バッジは未着手） | — | コア |
| ドラッグ＆ドロップ（ファイル） | エクスプローラーからファイルを窓へ。開く | `IDropTarget`（`CF_HDROP`）。窓側は `RegisterDragDrop`。管理者権限で動く nem に通常権限のエクスプローラーから落とせない OS の制限（UIPI）は注記する | NSDraggingDestination | 一部（IDropTarget の CF_HDROP で開く〈役 R で WM_DROPFILES から置き換え〉。実機のドラッグは未確認） | W-10 | コア |
| ドラッグ＆ドロップ（テキスト） | 他アプリから選択テキストを窓・ミニバッファへ。nem から外へ出す | `IDropTarget`（`CF_UNICODETEXT`）・`IDropSource`・`DoDragDrop` | 同上 | 一部（受ける: 落とした所に insert で入る。出す: 選んだ範囲の中を押して引くとコピーとして出る〈引かずに離せば普通のクリック〉。画面の外の窓で、受け口を直接呼んで確認し、出す側は出すはずの文字の書き出しで確認。実際のドラッグは未確認） | W-20 | コア |
| クリップボード | kill と yank が OS のクリップボードとつながる。CRLF の扱い | Win32（`CF_UNICODETEXT`）。W-20: 書くときは CRLF、読むときは LF に直す（入口で LF に直す）。他アプリのクリップボードの変化は `AddClipboardFormatListener`（kill ring との同期。要確認） | NSPasteboard | 一部（kill と yank が CF_UNICODETEXT とつながる。OS のクリップボードでは未確認。K-SH-6） | W-20 | コア |
| クリップボードの履歴・クラウド | Win+V の履歴・他の PC への同期 | OS 側の機能。nem は通常の書き込みをするだけで、履歴に載せたくない内容（API キーなど）は `ExcludeClipboardContentFromMonitorProcessing`／`CanIncludeInClipboardHistory`（要確認）で除外する | 該当なし | 未着手 | — | コア |
| Windows の検索（インデックス） | nem で書いたファイルの中身が検索で引ける | 通常のテキストは Windows Search のインデクサが拡張子の IFilter で索引する。**独自の索引・独自形式のプロトコルハンドラは作らない（対象外）**。`.nem` 配下の状態ファイルは検索から外れてよい | Spotlight（検索）。通常テキストは OS が索引 | 対象外（独自のインデクサ登録は作らない。通常のテキストは OS が索引） | — | — |
| Windows の検索・スタート（アクション） | スタートや検索から nem のコマンドを実行 | 公開された入口が無い（Windows 11 のコマンド系の入口は要確認）。当面は nem の URL スキーム（W-6）を検索結果から開く運用 | Spotlight（アクション）。App Intents | 未着手・調査 | W-6 | プラグイン（要確認） |
| 共有（Share contract） | 他アプリの共有メニューから nem へ。nem から選択範囲を他アプリへ | 受け取る側は ShareTarget（パッケージ ID が要る）、送る側は `IDataTransferManagerInterop::ShowShareUIForWindow`（要確認）。受け取った内容は外部操作の口の `find-file`／新しいバッファへ流す | 共有（NSSharingServicePicker）・サービス | 一部（送る側だけ: メニュー「ファイル > 選択範囲を共有…」で選んだ範囲を Windows の共有の画面へ。渡す文字の書き出しで確認。共有の画面は未確認。受ける側は未着手） | W-4・W-6 | プラグイン（受け取り）／コア（送る側。要確認） |
| 通知（トースト） | compile 完了・長い grep・LLM 応答・端末の終了など | `ToastNotificationManager`（WinRT。パッケージ ID が無い exe では AppUserModelID の登録＋スタートメニューのショートカットが要る。要確認）。無い場合は `Shell_NotifyIcon` のバルーンを代わりとする | UserNotifications | 一部（compile・grep の終わり、AI・llm の応答で、nem が前面でない時にタスクバーを点滅してトーストを出す。トーストは起動の時の AppUserModelId の登録で出る見込み。実際に出す確かめはしていない。端末の終了は未着手） | — | コア（AUMID 登録で。要確認） |
| 明暗テーマ | OS のライト／ダークに窓の外観が追従 | `HKCU\...\Themes\Personalize\AppsUseLightTheme` と `WM_SETTINGCHANGE("ImmersiveColorSet")`。タイトルバーは `DwmSetWindowAttribute(DWMWA_USE_IMMERSIVE_DARK_MODE)`。`named` 色は decisions.md の対応どおり割り当てる | ダークモード（動的な NSColor） | 一部（本文とタイトルバーが追従。メニューの帯は明るいまま。K-SH-4） | — | コア |
| アクセント色 | OS のアクセント色を `named` 色（link など）に反映 | `UISettings::GetColorValue(UIColorType::Accent)`（WinRT）か `DwmGetColorizationColor`。変更の通知は `WM_DWMCOLORIZATIONCOLORCHANGED` か `UISettings::ColorValuesChanged` | アクセントカラー | 未着手 | — | コア |
| ハイコントラスト | OS のハイコントラストのテーマでは、その色に従う | `SystemParametersInfo(SPI_GETHIGHCONTRAST)`・`GetSysColor`・`WM_SYSCOLORCHANGE`。`named` 色をシステム色へ割り当てる。テーマ（顔）より優先する | アクセシビリティの「コントラストを上げる」 | 未着手 | — | コア |
| 日本語 IME・TSF | 変換・候補窓の位置・変換中の下線。前置きキーの直後の 1 打は IME を通さない。英字だけのミニバッファでは IME を閉じる（keys.md §7） | TSF（`ITfThreadMgr`・`ITextStoreACP2`・`ITfContextOwnerCompositionSink`）。①前置きキー直後は `WM_KEYDOWN` の仮想キーを英字配列で読み IME に渡さない ②英字ミニバッファの間は `ImmSetOpenStatus` 相当で閉じ、終わったら戻す。候補窓の位置は `GetTextExt` で返す | NSTextInputClient・TIS（日本語 IME は実機で入力できた） | 未着手 | W-15・W-20 | コア |
| 音声入力 | Win+H の音声入力・音声アクセス | TSF の入力として届く（TSF が通れば同じ口。要確認） | 音声入力（fn fn） | 未着手・未検証 | — | コア |
| 絵文字・文字パレット | Win+. の絵文字パネル・変換候補への絵文字 | TSF の入力として届く（要確認）。パネルの表示位置は `GetTextExt` | テキスト置換・絵文字（⌃⌘Space） | 未着手・未検証 | — | コア |
| スクリーンリーダー（UI Automation） | Narrator・NVDA でバッファの内容・カーソル位置・選択が読める | UI Automation のプロバイダー（`IRawElementProviderSimple`、`ITextProvider`／`ITextProvider2`、`ITextRangeProvider`）と `WM_GETOBJECT`。ミニバッファの入力・モードラインの変化は LiveRegion 風の通知（`UiaRaiseNotificationEvent`）で出す | NSAccessibility（VoiceOver） | 未着手 | — | コア |
| DPI（Per-Monitor V2） | モニターの拡大率が違っても・移動しても文字がぼけず、格子が崩れない | マニフェストの `dpiAwareness=PerMonitorV2`・`WM_DPICHANGED`（窓の矩形の追従・フォントサイズの再計算）・`GetDpiForWindow`。Direct2D の DPI も合わせる | Retina（NSScreen の backing scale） | 未着手 | — | コア |
| 印刷 | バッファ・選択範囲を印刷／PDF に出す | `PrintDlgEx`・GDI の印刷（Direct2D の `ID2D1PrintControl` は要確認）。PDF は「Microsoft Print to PDF」プリンターで足りる | NSPrintOperation（⌘P）・PDF 書き出し | 未着手 | — | コア |
| 既定のシェルと端末 | 端末は `pwsh.exe`→`powershell.exe`→`%ComSpec%`。M-!・M-\|・compile・grep・`&` は `cmd.exe /d /s /c` | `CreateProcessW`・ConPTY（`CreatePseudoConsole`）。引用は cmd の `"…"`。出力は UTF-8→CP932 の判定 | `$SHELL -l -c`・openpty | 未着手 | W-11・W-5 | コア |
| Windows Terminal との連携 | nem の端末バッファの中で Windows Terminal と同じ操作感。nem のカレントのディレクトリから外の Windows Terminal を開く（コマンド `open-in-terminal` 相当）。Windows Terminal の既定のプロファイルを端末のシェルの既定として読むかは未決 | `wt.exe -d <dir>`（`wt` の実行エイリアス）。ConPTY は Windows Terminal と同じ仕組みなので、端末の中の VT の扱いは terminal.md に従う | 該当なし（外の Terminal.app を開く道） | 未着手 | W-11・W-8 | コア |
| WSL のパス | `\\wsl$\Ubuntu\…`・`\\wsl.localhost\…` をファイルとして開く・保存する。端末から WSL のシェルを開く | UNC パスはそのまま受ける（platform.md §2）。`wsl.exe -d <ディストリ>` で端末を開く道（要確認）。エラー行の `/mnt/c/…` を Windows のパスへ直すか、逆に `\\wsl$` へ直すかは未決（W-12 に近い） | 該当なし | 未着手 | W-10・W-12 | コア |
| 資格情報マネージャー（API キー） | LLM の API キーを OS に保管。ファイルに書かない | `CredWriteW`／`CredReadW`（`CRED_TYPE_GENERIC`）。対象名 `app.nem.win.llm/<提供元>` | キーチェーン | 未着手 | W-3 | コア |
| ごみ箱 | `delete-by-moving-to-trash` | `IFileOperation`（`FOFX_RECYCLEONDELETE`） | `FileManager.trashItem` | 未着手 | W-19 | コア |
| スタートアップ・自動起動 | ログオン時に nem を起動（常駐させる必要がある場合） | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`、または StartupTask（パッケージ ID が要る）。**既定は登録しない**。nem は常駐を前提にしないため、設定項目にして利用者が入れたときだけ書く | ログイン項目（SMAppService） | 未着手（既定は無効） | — | コア（Run キー）／プラグイン（StartupTask） |
| 外部での変更の検出 | 他のアプリが開いているファイルを書き換えたら知らせる | `ReadDirectoryChangesW`（または `FindFirstChangeNotification`）。ネットワークドライブ・WSL の UNC では届かないことがある（要確認） | NSFilePresenter / DispatchSource | 未着手 | — | コア |
| ファイルのロック・共有モード | 他のアプリが開いているファイルへ保存できるか | `CreateFileW` の共有モード（`FILE_SHARE_READ` を許す）。保存は一時ファイル＋`MoveFileExW`（`MOVEFILE_REPLACE_EXISTING`）か `ReplaceFileW`。ロックされていたら理由を表示（要確認） | 該当なし（macOS は排他が弱い） | 未着手 | — | コア |
| 長いパス・予約名 | `MAX_PATH` を超えるパス・`CON`・`NUL` などの予約名 | マニフェストの `longPathAware`・`\\?\` 接頭辞。予約名は開く時点で明示的に断る | 該当なし | 未着手 | W-10 | コア |
| OneDrive・クラウドのプレースホルダー | OneDrive 上のファイルを開くと実体が降りてくる。「オンライン専用」のファイルの扱い | ファイルの属性 `FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS`（Cloud Files API。要確認）。開く時に降りるのを待つ表示を出す | iCloud Drive（NSFileCoordinator） | 未着手 | — | コア（要確認） |
| 状態の復元 | 再起動・再ログオンで窓・バッファを戻す | nem 自身が `%USERPROFILE%\.nem` に保存して戻す。OS の `RegisterApplicationRestart`（クラッシュ・再起動後に OS が引数つきで再起動）を併用（要確認） | NSWindowRestoration | 未着手 | W-23 | コア |
| シャットダウン・サインアウト・再起動マネージャー | 未保存のファイルがあるとき、黙って終わらせない。OS の「終了を妨げているアプリ」の画面に理由を出す | `WM_QUERYENDSESSION`（FALSE）・`ShutdownBlockReasonCreate`／`Destroy`・`WM_ENDSESSION`。強制の終了は止められない | 対応物なし（nem.mac に `applicationShouldTerminate` が無い） | 一部（自分の窓へメッセージを送って確認。実際のシャットダウン・サインアウトは未確認） | W-29 | コア |
| 窓の標準機能 | スナップ・Win+矢印・仮想デスクトップ・全画面・複数モニター | 通常の Win32 の窓なら大半は OS が提供。全画面（F11 相当）とモニター間の移動の DPI 追従だけ作る。タブ（Windows 11 の Sets は廃止）は nem 自身のバッファ切り替えで足りる | フルスクリーン・タブ・Stage Manager | 未着手 | — | コア |
| 最近使ったファイル（nem 内） | `recentf` の相当を OS の最近使った項目と同期 | `SHAddToRecentDocs`（上のジャンプリスト）。nem 内の履歴は `~/.nem` に持つ | 最近使った項目 | 未着手 | W-23 | コア |
| メニューの検索 | メニューからコマンドを引く | 標準メニュー（全コマンドを載せる。アクセラレータは付けない。F10 とマウスで入る。keys.md §3・W-15） | ヘルプ > 検索 | 未着手 | W-15 | コア |
| Alt・システムキーの扱い | Alt+F4・Alt+Space・F10・Win キーは OS に残す。Alt を Meta にする | `WM_SYSKEYDOWN`・`WM_SYSCHAR` の処理。Alt 単独の押し離しでメニューバーが出ないようにする（`WM_SYSCOMMAND` の `SC_KEYMENU` の扱い。要確認） | ⌘ をキー名にしない | 未着手 | W-15・W-22 | コア |
| 端末内の AI（Windows AI） | `M-x siri` 相当（領域をモデルに渡して置き換える） | Windows AI API（Phi Silica。Copilot+ PC のみ。パッケージ ID が要るかを含め要確認）。提供元名は `local-os`（仮・W-18） | Apple Intelligence（M-x siri・FoundationModels） | 対象外（当面未実装として登録する。W-7） | W-7・W-18 | プラグイン候補 |
| 作文ツール | 書き直し・校正・要約を OS の機能で | 該当する公開 API は無い（Copilot の入口。要確認）。nem の LLM コマンド（`M-x llm`）で足りる | Writing Tools | 対象外（要確認） | W-7 | — |
| スペルチェック・辞書引き | 右クリックの綴り候補・辞書 | `ISpellChecker`（Windows Spell Checking API）。Emacs の ispell は保留（nem.mac の survival.md）なので、実装は保留 | NSSpellChecker・showDefinition | 対象外（nem.mac の保留に揃える） | — | コア |
| Quick Look（下見） | エクスプローラーのプレビューウィンドウ・PowerToys Peek で nem が書いたファイルを見る | ファイルの種類側の機能。nem は何もしなくてよい（プレビューハンドラーを作らない） | Quick Look | 対象外（OS のテキストのプレビューが使える） | — | — |
| Handoff | 他の PC・端末へ作業の受け渡し | 近い機能は無い（「近距離共有」は別。要確認）。作らない | Handoff（NSUserActivity） | 対象外（該当する機能が無い） | — | — |
| 自動化の口（AppleScript の相当） | 他のアプリ・PowerShell から nem を操作 | 外部操作の口（`nem.sock`／名前付きパイプ）に 1 行 1 JSON を送る。PowerShell からは `nem-mcp`・`nem.exe` を呼ぶか、口へ直接書く。**COM（IDispatch）の自動化は作らない（対象外）**。口の手順は remote-mcp.md | AppleScript の sdef・AD-3 | 未着手 | W-4 | コア |
| ショートカット類（Power Automate・PowerToys） | 他の自動化ツールから nem を呼ぶ | URL スキーム `nemac:`（W-6）か `nem.exe` の引数。専用のコネクタは作らない | ショートカット.app | 未着手（口は上の二つ） | W-4・W-6 | コア |
| Windows ハローなどの認証 | 資格情報の取り出しに生体認証を挟むか | 作らない（資格情報マネージャーで足りる） | キーチェーンの確認 | 対象外 | W-3 | — |

## 共有の受け取りと Windows の検索（2026-12-01 に調べた。利用者の PC には何も登録していない）

### 共有の受け取り（ShareTarget）: 登録せずには作れても確かめられない

出典: Microsoft Learn「Grant package identity by packaging with external location manually」（https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/grant-identity-to-nonpackaged-apps）。

- 共有先に出るには**パッケージ ID が要る**。今の exe のまま付けるには、外部の置き場を持つ ID パッケージ（AllowExternalContent）を作る。
- 要るもの: (1) ID パッケージのマニフェスト（共有先の宣言を含む）と画像 (2) Windows SDK の MakeAppx と SignTool での作成と署名 (3) **その PC で信頼された証明書**（自己署名なら公開の証明書を「信頼されたユーザー」の証明書の置き場に入れる。配るなら正式な証明書） (4) exe のマニフェストに msix の要素（packageName・publisher・applicationId） (5) `Add-AppxPackage -Path <署名した msix> -ExternalLocation <置き先>` で登録。
- (3) は証明書の置き場、(5) はアプリの登録で、どちらも利用者の PC の設定を変える。**利用者の判断が要る**（どの証明書で署名するか・登録してよいか）。登録しない形では、共有の画面に nem が出ず、受け取りの起動も起きないので、受け側のコードは一度も実行できない。このため作っていない。
- 受け取った後の行き先は今の起動の口（引数のファイル・nemac:・2 つ目の起動の受け渡し）と外部操作の口で足りる。登録なしで今できる渡し方は、ファイルのドラッグ＆ドロップ・文字のドラッグ＆ドロップ・「プログラムから開く」（起動の時の登録の後）。

### Windows の検索

出典: Microsoft Learn「Registering filter handlers」（https://learn.microsoft.com/en-us/windows/win32/search/-search-ifilter-registering-filters）。

- 中身の索引は、拡張子ごとのフィルターで OS が行う。nem が保存する物は普通のテキストなので、独自の形式も独自のフィルターも要らない。
- フィルターの登録は **HKEY_LOCAL_MACHINE（管理者の権限）**が要る（索引の側が SYSTEM で動くため。HKCU は読まれない）。同じ文書は、.txt などの組み込みのフィルターの置き換えを勧めていない。nem は登録しない（上の表の「対象外」のまま）。
- 利用者が .md などの中身を引けない場合に効くのは、Windows の「インデックスのオプション」の対象の場所とファイルの種類の設定。利用者の PC の設定なので nem は変えない。**この PC でどの拡張子が中身まで索引されるかは未確認**（レジストリと索引を見ていない）。
- nem の側で残るのは、検索・スタートから nem のコマンドを実行する入口（上の表の「アクション」）だけ。公開された入口を確かめられていないので未着手のまま。

## 作らないもの（対象外のまとめ）

- 独自の Windows Search のインデクサ・プロトコルハンドラ（通常のテキストは OS が索引する）
- COM／IDispatch の自動化サーバー（外部操作の口と URL スキームで代える）
- プレビューハンドラー・サムネイルプロバイダー（OS のテキストの扱いで足りる）
- Handoff に当たる受け渡し
- 端末内の AI（W-7。Windows AI の API が普通の PC に来たら再検討）
- スペルチェック（nem.mac が保留のため）

## コアとプラグインの分離（nem.mac の方針を引き継ぐ）

```
nem.exe（コア: Visual Studio Build Tools だけでビルド）  機能の本体はすべてここ
  外部操作の口 ①AF_UNIX `nem.sock`（または名前付きパイプ・W-4）
  外部操作の口 ②URL スキーム `nemac:`（W-6）
  外部操作の口 ③コマンドライン `nem.exe [+行] ファイル…`（W-23）
プラグイン（MSIX のパッケージ拡張。パッケージ ID が要るものだけ）
  ShareTarget・StartupTask・新しい右クリックメニュー（IExplorerCommand）・Windows AI など
  ①②③を呼ぶだけの薄いつなぎ
```

- プラグインが無くても、コアは完全に動く。PowerShell・Power Automate からはコアの口を直接呼べる
- プラグインは別プロセスなので、エディタの状態に直接触れない。口を呼ぶ
- トースト通知と、パッケージ ID が無い exe の扱い（AUMID の登録で足りるか）は未検証

## 未検証・要確認の一覧（探針で確かめる）

- パッケージ ID が無い（アンパッケージの）exe でトースト通知・ジャンプリストの「最近」・共有の送る側がどこまで動くか
- Windows 11 の新しい右クリックメニューに出すのに、プラグイン（IExplorerCommand＋パッケージ ID）が本当に要るか
- UIPI: 管理者権限で動く nem に通常権限のエクスプローラーからドロップできない件の表示
- Alt 単独の押し離しでメニューが出る動作の抑止（W-15 の F10 との両立）
- OneDrive のプレースホルダー・WSL の UNC での `ReadDirectoryChangesW` の挙動
- TSF 経由で音声入力・絵文字パネルが同じ口に入るか

## 新しい未決の候補（decisions.md への追記を提案）

- W-24（仮）: ファイルの関連付けを登録するタイミング（`install.bat` か初回起動か）と、登録する拡張子の範囲
- W-25（仮）: ジャンプリストのタスクの引数の文法
- W-26（仮）: パッケージ ID を持たない exe のトースト通知の方式（AUMID の登録か、`Shell_NotifyIcon` のバルーンか）
- W-27（仮）: WSL のパス（`/mnt/c/…`・`\\wsl$`）のエラー行・端末での扱い（W-12 と合わせて）
