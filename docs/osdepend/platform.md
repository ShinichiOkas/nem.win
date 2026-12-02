# platform.md の Windows 差分（nem.win）

この文書は nem.win が Windows で選んだ実装の具体と、未決・仮の判断である。共通仕様 `docs/spec/platform.md`（nem.mac の `docs/spec/`）の「固有（実装が決める）の一覧」の各行に対応する。仕様ではなく、**Windows の差分だけ**を書く（macOS の差分は nem.mac の `docs/osdepend/platform.md`）。節番号は仕様の章に合わせる。

W-n の判断の**本体と確定の状態は [`docs/decisions.md`](../decisions.md) が正**である。この文書の §4 の表は、共通仕様の platform.md にあった W-1〜W-23 の問いと推奨を移したもので、確定したものは decisions.md に従う。

## 1. 部品ごとの実装（Windows）

| 部品 | nem.win |
|---|---|
| 言語・UI | C++20 ＋ Win32（＋必要なら WinUI の部品）。ビルドは CMake ＋ MSVC。x64 のみ（W-1 確定） |
| 描画 | DirectWrite ＋ Direct2D で自前 |
| 外観 | `named` 色を Windows の明暗テーマと UISettings のアクセント色に割り当てる |
| 既定のフォント | 空のときは `Cascadia Mono`、日本語の代替は `BIZ UDGothic`（`MS Gothic` などのレガシーのフォントは持たない） |
| JS エンジン | WebView2 ランタイム（Edge の V8）。同梱・自前のエンジンは置かない（W-2 確定） |
| キー入力 | WM_KEYDOWN／WM_SYSKEYDOWN。Alt＝Meta、Win キーは OS に残す |
| OS の標準の修飾キー | Ctrl と Alt はすべて Emacs のキー（`C-`・`M-`）に使う。メニューは同じコマンドを呼ぶ項目として作り、アクセラレータ（Ctrl+S など）は付けない。メニューへは F10・マウスで入る（keys.md §3）。Alt+F4・Alt+Space は OS に残す（W-15） |
| IME | ① は WM_KEYDOWN の仮想キーを英字配列で読み、IME に渡さない ② は TSF で IME を閉じ、終わったら戻す（IMM32 は使わない） |
| クリップボード | Win32 クリップボード（CF_UNICODETEXT） |
| ごみ箱相当 | IFileOperation（FOFX_RECYCLEONDELETE）でごみ箱へ |
| 資格情報の保管庫（API キー） | 資格情報マネージャー（CredWrite／CredRead、CRED_TYPE_GENERIC）。対象名は `app.nem.win.llm/<提供元>`、UserName は提供元の名前（ai.md §2.3） |
| LLM の設定の置き場 | `HKCU\Software\nem` の同じ名前の値を案とする（W-3: 状態の置き場の `llm.json` へ寄せるか） |
| 状態の置き場 | `%USERPROFILE%\.nem`（案。W-23） |
| 外部操作の口 | 未決 W-4。案は remote-mcp.md（AF_UNIX `%USERPROFILE%\.nem\nem.sock` か、名前付きパイプ） |
| 端末（PTY） | ConPTY（CreatePseudoConsole）。ConPTY が VT を出す |
| 既定のシェル | 端末は `pwsh.exe`（無ければ `powershell.exe`、それも無ければ `%ComSpec%`）。M-!・M-|・compile・grep・`M-! … &` は `cmd.exe /d /s /c`（W-11） |
| grep | 標準の grep が無い。既定値を `findstr /s /n` にするか、`git grep -n` にするか（W-5） |
| 起動の口 | `nem.exe` 自身が起動の口を兼ね、起動中の nem を名前付きの mutex で見つけて渡す（外部操作の口か WM_COPYDATA）。無ければ自分が起動する（files-state.md §4.2。決めるのは W-23） |
| URL スキーム | `nemac:` を `HKCU\Software\Classes\nemac` に登録する案（W-6: 名前を共通の `nem:` に改めるか） |
| インストール | リポジトリの根に `install.bat`。exe の置き先は ① `-InstallDir` ② 環境変数 `AGENT_INSTALL_DIR` ③ 既定 `%USERPROFILE%\.local\bin`。実行ファイルは `nem.exe`・`nem-mcp.exe` |
| プラグイン | MSIX のパッケージ拡張など。コアは素のツールチェーンだけでビルドできるようにする |
| 端末内の AI | 未決 W-7: Windows AI の API（Phi Silica。Copilot+ PC のみ）で提供元を作るか。当面は作らない |
| OS 連携 | エクスプローラーの「プログラムから開く」・ジャンプリスト・ドラッグ＆ドロップ・Windows の検索・共有・通知・ダーク/ライトに全部対応する。一覧と状態は `docs/os-integration.md` |
| 自己検査 | 同じ考えの selftest と撮影（`scripts/launch-check.ps1`）。台本の考え方は仕様の conformance.md |

## 2. パスの書き方（Windows）

- `~` は利用者のホーム（`%USERPROFILE%`）に展開する。
- 区切りを `\` で表示する。入力では `/` も受ける。ドライブ文字（`C:`）と UNC（`\\server\share`）を受ける。
- 戻り値・JSON・台本に出すパスの表記（区切り・ドライブ文字の大小・`~` の縮め方）は W-10。
- 台本の実行器は、パスの区切りを `/` にそろえてから `{tmp}` に置き換える（conformance.md §2）。

## 3. 改行と文字コードの既定（Windows）

Windows でも CRLF を既定にしない（仕様どおり UTF-8・LF）。

## 4. 未決の判断（利用者に聞く）

各章の「未決」はここを指す。決めたら行を「決定」に書き換え、該当の章を直す。確定の状態は `docs/decisions.md`。

| 番号 | 問い | 推奨 |
|---|---|---|
| W-1 | nem.win の実装言語と UI の土台 | **確定**: C++20 ＋ Win32 ＋ DirectWrite/Direct2D。CMake ＋ MSVC（Build Tools だけ）。x64 のみ。コンパイラは MSVC のみ。外部依存はゼロ（本体は `docs/decisions.md` の W-1） |
| W-2 | JS エンジン | **確定**: Windows 標準の WebView2 ランタイム（Edge の V8。OS 側で更新され続ける）。同梱・自前の JS エンジンは置かない（本体は `docs/decisions.md` の W-2） |
| W-3 | LLM の設定の置き場 | 両版とも `~/.nem/llm.json` に寄せる（持ち運べる・秘密は入れない）。当面は nem.mac が UserDefaults のままでも、nem.win は llm.json で始める |
| W-4 | 外部操作の口の通り道 | remote-mcp.md §6.2 の推奨（AF_UNIX `%USERPROFILE%\.nem\nem.sock` を既定、名前付きパイプは代わり） |
| W-5 | grep の既定 | `git grep` があればそれを使い、無ければ `findstr /s /n` を使う。`grep-command` の既定値は固有として allow に入れる。道具を決めるときは `grep-result-regexp` の既定も組で決める |
| W-6 | URL スキームの名前 | 互換のため両版とも `nemac:` を残す（名前は macOS 由来だが、改名で壊すほどの益が無い） |
| W-7 | 端末内の AI（提供元 `apple` の相当） | 当面は nem.win に作らない（`llm {provider: "apple"}` は使えない理由の誤りを返す。`siri` は同梱の JS なので在る）。Windows AI の API が普通の PC に来たら作る |
| W-8 | 端末の中で Ctrl+V をどうするか（mac は ⌘V が貼り付け、C-v は端末へ送る） | Ctrl+V は `C-v` として端末へ送る（Emacs 流・mac と同じ）。貼り付けは Shift+Insert と `C-y` に置く（terminal.md） |
| W-9 | 同梱の JS（`Resources/modes/*.js`）を nem.win へどう取り込むか（仕様の一部・必須。README「仕様の範囲」） | nem.win のリポジトリに nem.mac の `Resources/modes/` を git の submodule（または subtree）で取り込み、手で写さない。nem.win の CI で「同梱の JS が nem.mac の版と同じ」を確かめる。OS で違う中身は `nem.platform` の分岐として nem.mac 側のファイルに足す |
| W-10 | パスの正規化と外へ出す表記（戻り値・JSON・台本の `{tmp}`・バッファ名・`*grep*` の行） | 中では OS の表記で持ち、外へ出すときも OS の表記（Windows は `\`・ドライブ文字は大文字）。台本の実行器だけが比べる前に `/` へ揃える。`~` の縮めはどちらも `~/`＋残りを OS の区切りで |
| W-11 | Windows のシェル・引用・出力の文字コード（M-!・M-|・compile・grep・`M-! … &`・端末を 1 つの方針に） | 端末は対話のシェル `pwsh.exe`（無ければ `powershell.exe`→`%ComSpec%`）。それ以外（M-!・M-|・compile・grep・`&`）はすべて `cmd.exe /d /s /c "<コマンド行>"` に揃える（同梱の project-types.js の `gradlew.bat build`・`cmake … && …` がそのまま動く）。引用は cmd の `"…"`（中の `"` は `\"`、`%` は `%%`）。出力は両版と同じく UTF-8 → CP932 の判定で読み、子には `chcp 65001` 相当を先に当てる |
| W-12 | 場所の行の正規表現（`compilation-error-regexp`・`grep-result-regexp`。features.md）を、両版で Windows のパス（`C:\a.c:12:5`）と MSVC の形（`a.c(12,5): error`。compile 用）に広げるか | 両版で広げる（同梱の JS の既定値なので、直せば両版に効く。mac でも MSVC の出力を読むことがあるため）。決めるまでは今の正規表現のまま |
| W-13 | ICU と Unicode の版（書記素の境界・正規表現の文字クラス） | 「OS の ICU を使い、版は揃えない」。台本には版で変わる文字（新しい絵文字の ZWJ 列など）を入れない |
| W-14 | CP932 の変換表（0x8160 〜・0x815F・0x817C などの WAVE DASH 系、NEC/IBM 拡張） | Windows の CP932（MultiByteToWideChar の表）に両版で揃える（nem.mac の `CFStringEncoding` の windows-31j の表と食い違う字を台本 16 に足して確かめる） |
| W-15 | Windows で OS に残すキー（Alt+F4・Alt+Space・F10）と W-8 の両立（端末の char モードで貼る道） | Alt+F4・Alt+Space は OS に残す（`M-<f4>`・`M-SPC` はキー名にしない）。F10 はメニューに使う（`<f10>` を割り当てない）。char モードの貼り付けは Shift+Insert と `C-y` |
| W-16 | 既知の「現状」を両版でどちらに揃えるか: 取り消しで modified を下ろさない（concepts.md §2.6）・位置のレジスタがバッファを名前で覚える（§11）・`kill-buffer` が確かめない（§2.5）・連続入力の結合に上限が無い（§6.1）・誤った呼び出しもマクロに残る／再生の中で直前のコマンドが変わらない（commands.md §9）・JS の型の変換の切り捨て（js-api.md §3.0）・isearch の向き替えを 2 つの呼び出しで再生したときのマーク（commands.md §9.3）（2026-11-30 に nem.mac を Emacs に寄せて直し、この行から外した: 検索と scroll が前置引数を捨てる〈concepts.md §12〉・isearch の向き替えの記録〈commands.md §9.3〉・revert-buffer が保存の文字コードの指定を上書きする〈files-state.md §3.6〉・query-replace の最後の y の後のポイント〈features.md §8〉） | すべて Emacs に寄せて nem.mac を直す（modified を下ろす・バッファを閉じたら位置を失う・確かめる・20 文字で区切る・誤ったら記録しない・再生でも直前のコマンドを変える・型違いは例外）。直すまでは nem.mac の現状が仕様で、nem.win もそれに合わせる |
| W-17 | 非同期のツールが終わったときに書く対象のバッファ（`M-x ai` でも `call-command` の中の名前に never を当てるかは、2026-11-30 に当てる側で nem.mac を直して決着。ai.md §5.4） | 非同期のツールは呼んだ時点のバッファを目印で覚え、そのバッファへ書く |
| W-18 | 端末内 AI の提供元の名前（`apple` を Windows で何と呼ぶか） | 提供元は `local-os`（仮）を両版に足し、mac では `apple` の別名にする。そのとき同梱の JS の `siri` を `local-os` に向ける |
| W-19 | Dired の Windows の権限の欄と自然順 | 権限は読み取り専用なら `r-xr-xr-x`、ほかは `rwxrwxrwx` を出す（属性は出さない）。自然順は `StrCmpLogicalW`。mac の自然順（`localizedStandardCompare`）と食い違う名前は台本に入れない |
| W-20 | 細かいもの: 入口（挿入・貼り付け）で CRLF を LF に直すか（concepts.md §3.3）・クリップボードの改行（§5.3）・`*Messages*` を作るか（§2.2）・mark ring と `C-u C-SPC`（§4.2）・`nem.setBufferText` を取り消しに残すか（js-api.md）・init.js の BOM（js-api.md §5）・AltGr の判別（keys.md §3）・`<help>`／Insert の扱い（keys.md）・単発と ai の anthropic の要求の違い・`nem-agent` の終了コード・gemini のツールコール（ai.md）・MCP の細部（行の長さの上限・ツール名のぶつかり・`listChanged`・二つ目の nem の口。remote-mcp.md）（2026-11-30 に直して外した: ツールの結果の一番外の真偽を `M-x ai` も MCP と同じ `true`／`false` に〈commands.md §3.3〉・`where-is` がいまのバッファで実際に効くキーだけを返す〈commands.md §11.5〉） | 入口で LF に直す・Windows のクリップボードは CRLF で書き LF で読む・`*Messages*` は作らない・mark ring は作らない・`setBufferText` は取り消しに残さない・BOM は読み飛ばす・AltGr で文字が出るなら文字入力・Insert は `<insert>`。AI の 3 つは nem.mac で揃えてから決める |
| W-21 | `macros.json` の名前付きマクロと JS のコマンドの名前のぶつかり（起動時は macros.json が先に読まれ、後から同梱の JS・init.js が同じ名前を定義すると黙って置き換わる） | JS の定義が勝つのは今のまま（後勝ち）。ただし置き換えたときは起動のまとめの文言に「マクロ <名前> を JS のコマンドが置き換えました」を足す |
| W-22 | Ctrl+Shift+文字のキー名（Windows では Ctrl+Shift+A が届く。mac は Shift を文字に畳む） | `C-S-a` とは書かず、mac と同じく Shift を落とした `C-a` として扱う（keys.md §2 の「Shift は文字に畳む」に揃える）。char モードの端末だけ `C-S-…` を残す |
| W-23 | Windows の状態の置き場と起動の口 | 状態は `%USERPROFILE%\.nem`。起動の口は `nem.exe` 自身が兼ね、起動中の nem へは外部操作の口（W-4）で `find-file` を送る（口が無ければ WM_COPYDATA） |


### 保留している AD-5 の整理（後でまとめてやる・2026-11-30 利用者「nem.winを現状の仕様で作り始めてしまったので今変更すると混乱するDEは後でやる」）

AD-5 の線では同梱の JS の宣言になるが、**今はコアの宣言のまま**にするもの。nem.win は今の仕様どおりコア（ネイティブ）で宣言してよい。移すときは全実装を同時に直し、変更の記録に書く。

| # | もの | いまの正 |
|---|---|---|
| D | 全体・ミニバッファのキー割り当て（Survival Card のキーほか） | `generated/keys.md`・registry.json。コアのソースにキー名とコマンド名の組の表を置かない（`scripts/ad1-check` の R7。基線は Keymap.cpp・Modes.cpp） |
| E | 組み込みの顔の既定の見た目（テーマ） | `generated/modes.md`「既定の顔」・registry.json |

## iface-diff の宣言（cli: 起動の引数・環境変数・インストーラの引数）

仕様に無い起動の引数・環境変数・インストーラの引数のうち、OS の機能を使う入口（OS 連携の登録・解除・窓なしの実機検査）の宣言。出典の `仕様 platform.md §1` は「自己検査: 実装が持つ検査と撮影の道具」を実装ごとに決めてよいとする固有の領域。判定の規則は `docs/spec-audit/iface-families.md` §3。

<!-- iface-diff:begin -->
| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |
|---|---|---|---|---|
| `win:cli.extra.flag/--drive` | `nem.exe --drive <台本> <出力>` | 窓なしで台本（打鍵・撮影）を実行する入口 | DWM・Direct2D・TSF・WebView2・ConPTY の実機を画面の外で通せる（利用者の窓・入力を奪わず、本物の OS 部品の上で検査できる） | 仕様 platform.md §1 自己検査・W-1 |
| `win:cli.extra.flag/--conformance` | `nem.exe --conformance <台本…>` | 振る舞いの台本の実行器（conformance.md）の入口 | 同上（台本を実機の上で通す。実行器は実装ごとに持つと conformance.md が定める） | 仕様 platform.md §1 自己検査・conformance.md §3 |
| `win:cli.extra.flag/--dump-registry` | `nem.exe --dump-registry <出力>` | 登録簿（registry.json）を書き出す入口 | 実機が持つ名前と形を機械で突き合わせる（conformance.md §1）。窓を作らずに済む | 仕様 conformance.md §1・platform.md §1 自己検査 |
| `win:cli.extra.flag/--unregister-shell` | `nem.exe --unregister-shell` | HKCU への OS 連携の登録（「プログラムから開く」・右クリックの項目・nemac: スキーム・ジャンプリスト）を消す入口 | エクスプローラー・ジャンプリストへの Windows の OS 連携（os-integration.md）を、取り除くときに残さず消す | W-24 |
| `win:cli.extra.env/NEM_TEST_*` | `NEM_TEST_…` | 試験の形だけで効く入力・描画・端末・AI の置き換え（IME の組み立て・ドロップ・偽の ConPTY・窓の状態・拡大率・受け渡し・偽の AI の口） | TSF・OLE ドロップ・ConPTY・DPI・単一インスタンスの受け渡しなど Windows の OS 部品を、利用者の環境に触れずに実機で確かめられる | 仕様 platform.md §1 自己検査 |
| `win:cli.extra.env/NEM_SHELL_*` | `NEM_SHELL_OFFSCREEN` ほか | 窓を画面の外に置く・テーマを固定する・OS 連携の登録を書かずに写す・窓の記録 | 同上（DWM の窓を前面・キー入力を取らずに撮影できる） | 仕様 platform.md §1 自己検査 |
| `win:cli.extra.env/NEM_NO_*` | `NEM_NO_ACTIVATE` ほか | 試験の起動で、前面化・クリップボード・資格情報マネージャー・レジストリ／スタートメニューへの登録に触れない | 利用者の本物の OS の状態（資格情報・クリップボード・HKCU）を試験が壊さない | 仕様 platform.md §1 自己検査・W-24 |
| `win:cli.extra.env/NEM_PREVIEW_*` | `NEM_PREVIEW_SNAPSHOT` ほか | プレビューの窓（WebView2）の撮影・クリック・隠しの確かめ | WebView2 のプレビューを画面の外で通す | 仕様 platform.md §1 自己検査 |
| `win:cli.extra.env/NEM_PERF_LOG` | `NEM_PERF_LOG` | 起動の段の時間の記録の出力先 | 起動の性能（WebView2・Direct2D の準備）を測って最適化するため | docs/performance.md |
| `win:cli.extra.env/NEM_OS_DUMP` | `NEM_OS_DUMP` | OS 連携（シェル登録）の結果の書き出し | OS 連携の登録の中身を機械で確かめる | W-24 |
| `win:cli.extra.env/NEM_DRIVE_FULL_HTML` | `NEM_DRIVE_FULL_HTML` | `--drive` で WebView2 のプレビューの HTML 全体を書き出す | プレビュー（WebView2）の描画結果を機械で確かめる | 仕様 platform.md §1 自己検査 |
| `win:cli.extra.install.param/-BuildDir` | `install.ps1 -BuildDir` | ビルドの出力先の指定 | MSVC・CMake のビルド出力を置き場から分けて並列に使える | 仕様 files-state.md §5.1（インストーラは固有） |
| `win:cli.extra.install.param/-NoBuild` | `install.ps1 -NoBuild` | ビルドを省いて置くだけ | 同上（置き直しだけを速く回す） | 仕様 files-state.md §5.1（インストーラは固有） |
| `win:cli.extra.install.param/-NoShortcut` | `install.ps1 -NoShortcut` | スタートメニューのショートカット（.lnk）を作らない | スタートメニュー・検索への登録は Windows の OS 連携（os-integration.md）。作らない入口が要る | W-24 |
| `win:cli.extra.install.param/-StartMenuDir` | `install.ps1 -StartMenuDir` | ショートカットを置くスタートメニューの場所 | 同上（検査で本物のスタートメニューを汚さない） | W-24 |
| `win:cli.extra.install.param/-Unregister` | `install.ps1 -Unregister` | 登録（ショートカット・レジストリ・ジャンプリスト）を消す | 同上 | W-24 |
<!-- iface-diff:end -->
