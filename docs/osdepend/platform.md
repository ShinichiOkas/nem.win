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
| grep | 標準の grep が無い。既定値は仕様の既定（`grep -rnHI --exclude-dir=.git -e`）のまま、PATH に grep が無いときは nem 自身の grep が走らせる（W-5） |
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
| W-5 | grep の既定 | **仕様の既定のまま**。PATH に grep が無いときは nem 自身の grep（NativeGrep.cpp）が走らせる。git grep・findstr は既定にしない。本体は `docs/decisions.md` の W-5 |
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
| W-16 | 既知の「現状」を両版でどちらに揃えるか: 取り消しで modified を下ろさない（concepts.md §2.6）・位置のレジスタがバッファを名前で覚える（§11）・`kill-buffer` が確かめない（§2.5）・連続入力の結合に上限が無い（§6.1）・誤った呼び出しもマクロに残る／再生の中で直前のコマンドが変わらない（commands.md §9）・JS の型の変換の切り捨て（js-api.md §3.0）・isearch の向き替えを 2 つの呼び出しで再生したときのマーク（commands.md §9.3）（2026-11-30 に nem.mac を Emacs に寄せて直し、この行から外した: 検索と scroll が前置引数を捨てる〈concepts.md §12〉・isearch の向き替えの記録〈commands.md §9.3〉・revert-buffer が保存の文字コードの指定を上書きする〈files-state.md §3.6〉・query-replace の最後の y の後のポイント〈features.md §8〉） | すべて Emacs に寄せて nem.mac を直す（modified を下ろす・バッファを閉じたら位置を失う・確かめる・20 文字で区切る・誤ったら記録しない・再生でも直前のコマンドを変える・型違いは例外）。仕様は共通仕様（docs/spec）で、nem.mac の現状は仕様ではない（大原則 5・決め方。2026-12-03 に「直すまでは nem.mac の現状が仕様」を撤回。`docs/decisions.md` の W-16 が正） |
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

仕様に無い起動の引数・環境変数・インストーラの引数は、**仕様が実装固有と定めた領域**（`docs/spec/platform.md` §1 の部品の表で、自己検査・インストール・OS 連携は「実装が決めること」）に属する。これは OS の性能を生かす差ではなく、仕様が実装に委ねた領域なので、「OS の性能を生かす根拠」の表でなく、**仕様の委任の根拠**の表（`iface-diff-spec-delegated`）で宣言する。**前方一致は使わず、今ある名前を 1 件ずつ宣言する**（列挙に無い名前が出たら宣言なしの差で失敗）。根拠は `platform.md §1「<部品>」「<第 2 列の原文の一部>」` の形で、`scripts/iface-diff.ps1` が、(1) 機械の対応表（`scripts/iface/_delegation-rules.ps1`）に ID の規則が在る (2) 引いた表の行が `docs/spec/platform.md` §1 に実在し見出し行でない (3) その行が ID の範囲（検査と撮影の道具・OS の連携機能・導入の手順）を言っている、を機械で確かめる。判定の規則は `docs/spec-audit/iface-families.md` §3。

<!-- iface-diff-spec-delegated:begin -->
| ID | IF 名 | 仕様の委任の根拠（章・節・「部品」「原文の一部」） |
|---|---|---|
| `win:cli.extra.flag/--drive` | `nem.exe --drive <台本> <出力>` | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.flag/--conformance` | `nem.exe --conformance <台本…>` | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.flag/--dump-registry` | `nem.exe --dump-registry <出力>` | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.flag/--unregister-shell` | `nem.exe --unregister-shell` | platform.md §1「OS 連携」「OS の連携機能」 |
| `win:cli.extra.env/NEM_CONFORMANCE_TRACE` | `NEM_CONFORMANCE_TRACE`（台本の実行の記録の出力先） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_CONFORMANCE_TRACE_CALLS` | `NEM_CONFORMANCE_TRACE_CALLS`（台本の実行の記録に残す呼び出し名） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_DRIVE_FULL_HTML` | `NEM_DRIVE_FULL_HTML`（`--drive` の出力を全文にする） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_JS_TIMEOUT_MS` | `NEM_JS_TIMEOUT_MS`（JS の実行の時間切れの上書き（検査用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_NO_ACTIVATE` | `NEM_NO_ACTIVATE`（窓を前面にしない（試験の窓）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_NO_CLIPBOARD` | `NEM_NO_CLIPBOARD`（クリップボードに触れない（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_NO_CREDENTIALS` | `NEM_NO_CREDENTIALS`（資格情報の保管庫に触れない（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_NO_SHELL_REGISTER` | `NEM_NO_SHELL_REGISTER`（OS へのシェル登録をしない（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_OS_DUMP` | `NEM_OS_DUMP`（OS 連携の状態を書き出す（検査用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_PERF_LOG` | `NEM_PERF_LOG`（描画の測定の記録の出力先） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_PREVIEW_CLICK` | `NEM_PREVIEW_CLICK`（プレビュー窓の撮影の操作（撮影用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_PREVIEW_CLOAK` | `NEM_PREVIEW_CLOAK`（プレビュー窓を隠す（撮影用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_PREVIEW_SNAPSHOT` | `NEM_PREVIEW_SNAPSHOT`（プレビュー窓の撮影の出力先） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_SHELL_LOG` | `NEM_SHELL_LOG`（窓の層の記録の出力先（検査用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_SHELL_OFFSCREEN` | `NEM_SHELL_OFFSCREEN`（窓を画面の外で動かす（試験・撮影）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_SHELL_REGISTER_DUMP` | `NEM_SHELL_REGISTER_DUMP`（シェル登録の内容を書き出す（検査用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_SHELL_THEME` | `NEM_SHELL_THEME`（明暗テーマを強制する（撮影用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_STARTUP_LOG` | `NEM_STARTUP_LOG`（起動の段の時刻の記録の出力先（`scripts\perf.ps1` の測定用）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_AI_ENDPOINT` | `NEM_TEST_AI_ENDPOINT`（AI の接続先の差し替え（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_COMPOSITION` | `NEM_TEST_COMPOSITION`（IME の変換中の文字列を注入する（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_COMPOSITION_CARET` | `NEM_TEST_COMPOSITION_CARET`（同・キャレット位置（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_COMPOSITION_MS` | `NEM_TEST_COMPOSITION_MS`（同・注入までの時間（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_COMPOSITION_TARGET` | `NEM_TEST_COMPOSITION_TARGET`（同・対象の範囲（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_DROP` | `NEM_TEST_DROP`（ドラッグ＆ドロップの文字列を注入する（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_DROP_FILES` | `NEM_TEST_DROP_FILES`（ドラッグ＆ドロップのファイルを注入する（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_DROP_MS` | `NEM_TEST_DROP_MS`（ドロップを注入するまでの時間（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_FAKE_PTY` | `NEM_TEST_FAKE_PTY`（疑似端末の代わりに偽の子を使う（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_HANDOFF` | `NEM_TEST_HANDOFF`（起動中の本体への受け渡しを試験で有効にする） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_PTY_LOG` | `NEM_TEST_PTY_LOG`（疑似端末への入出力の記録の出力先（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_SCALE` | `NEM_TEST_SCALE`（表示倍率の強制（試験）） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.env/NEM_TEST_WINDOW_STATE` | `NEM_TEST_WINDOW_STATE`（窓の位置の記憶を試験で有効にする） | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |
| `win:cli.extra.install.param/-BuildDir` | `install.ps1 -BuildDir` | platform.md §1「インストール」「置き場と導入の手順」 |
| `win:cli.extra.install.param/-NoBuild` | `install.ps1 -NoBuild` | platform.md §1「インストール」「置き場と導入の手順」 |
| `win:cli.extra.install.param/-SelfTest` | `install.ps1 -SelfTest` | platform.md §1「インストール」「置き場と導入の手順」 |
| `win:cli.extra.install.param/-NoShortcut` | `install.ps1 -NoShortcut` | platform.md §1「OS 連携」「OS の連携機能」 |
| `win:cli.extra.install.param/-StartMenuDir` | `install.ps1 -StartMenuDir` | platform.md §1「OS 連携」「OS の連携機能」 |
| `win:cli.extra.install.param/-Unregister` | `install.ps1 -Unregister` | platform.md §1「OS 連携」「OS の連携機能」 |
<!-- iface-diff-spec-delegated:end -->
