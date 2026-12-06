# cli の Windows 差分（nem.win）

共通仕様 `docs/spec/cli.md`（起動の引数）の §10 に当たる、Windows（nem.win）の固有の決め方。節番号は仕様の章に合わせる。決定の本体は `docs/decisions.md`（W-n）。

## 10. 実装ごとの差分

### 起動用のコマンドの作り

- **本体 `nem.exe` が起動用のコマンドを兼ねる**（別の起動用の実行ファイルを持たない。files-state.md §4.2 と同じ）。付属の `nem-mcp.exe`・`nem-agent.exe` は別のコンソールの実行ファイル（cli.md §8）。
- 引数の解釈は UI に依らない純粋な関数（`src/features/os/CommandLine.cpp`。`parseCommandLine`・`parseAttachedLine`・`usageText`）。`nem.exe`・`nem-mcp.exe`・`nem-agent.exe` が同じ物を使う。単体の確かめは `tests/cli`（`build.ps1 -Target nem-cli-test`。`scripts\selftest.ps1` が走らせる）。
- `--help`・`--version`・誤りは `wWinMain` の最初（内部用の引数の次、窓・取り次ぎ・設定の読み込みの前）に処理して終わる（cli.md §6.1）。版の表記は `nem::core::runningVersionLine()`（`M-x version` の先頭と同じ値の元。`src/features/version/Version.cpp`）。

### 窓を持つ `nem.exe` が端末へ出す方法（cli.md §10）

`nem.exe` は GUI サブシステムなので、起動した時点では標準の入出力が付いていないことがある。出力の仕方（`src/features/os/StdOutput.cpp`）:

1. 標準出力・標準エラーのハンドルが有効ならそれに書く（リダイレクト・パイプを付けて起こした時はこの経路。`nem --version | cat`・`nem --version > file` も同じバイト列）。
2. 無ければ `AttachConsole(ATTACH_PARENT_PROCESS)` で親のコンソールにつなぎ、`CONOUT$` を開いて書く。親にコンソールが無い起動（エクスプローラー・スタートメニュー）では何も出さない（終了コードだけが返る）。つなぐのは「出して終わる」経路でだけで、通常の起動では呼ばない。
3. 書き方: 出力先がコンソールなら `WriteConsoleW`（UTF-16 のまま。コードページに依らず正しい文字が出る）、それ以外（ファイル・パイプ）は UTF-8 のバイト列（BOM なし・LF）を `WriteFile` で書く。
4. 既知の振る舞い: GUI サブシステムのため、対話のコマンドプロンプトは `nem.exe` の終了を待たずに次の入力を受ける（`nem --help` の出力は、プロンプトの後に出ることがある）。`cmd` のパイプ・リダイレクト・`start /wait`・PowerShell のパイプ・変数への代入・.NET の `Process` では終了まで待つので、出力は取り損なわない。

`nem-mcp.exe`・`nem-agent.exe` も同じ `writeStd` で出す（コンソールの実行ファイルなので 1 の経路）。

### OS が付ける起動の引数

- Windows が付ける起動のフラグは**無い**（飛ばす物は 0 個）。エクスプローラーの「プログラムから開く」・ドロップ・ジャンプリストは、パスを引数にして `nem.exe` を起こす。
- URL: `nemac://open?…`（OS に登録した URL スキーム。起動は `nem.exe "<URL>"` の 1 引数）は、**先頭の引数が `nemac:` ならその 1 つだけを読む**（後ろの引数は読まない。リンクの中の `"` で引数を足されても、`-l`・`--eval` などの扱いにしない。`parseCommandLine`）。`file://` はファイルの引数として読み、`parseUrl` でパスにする。
- 列挙に無い `-` 始まりの引数は不明なオプション（cli.md §6.2）で、黙って飛ばさない。

### 内部用の引数（仕様外・`--help` に出さない）

`wWinMain` が、**第 1 引数の位置だけで**、誤りの規則より先に読む（`--help`・`--version` と衝突しない）。利用者が使う前提にしない。

| 引数 | 意味 |
|---|---|
| `--dump-registry <パス>` | 登録簿（コマンド・設定項目など）を JSON で書いて終わる（窓を出さない。`scripts\iface-diff.ps1`） |
| `--conformance <出力> <台本.json…>` | 共通仕様の振る舞いの台本を流す（窓を出さない。`scripts\conformance.ps1`） |
| `--drive <台本> <出力>` | 自動の打鍵を流す（`scripts\drive-check.ps1`。`-q`・`--no-init-file` が後ろにあれば効く） |
| `--unregister-shell` | OS への登録（拡張子・URL スキーム・ジャンプリスト）を外して終わる |

### 環境変数の棚卸し（cli.md §10）

- 仕様にある物: `NEM_HOME`・`NEM_SOCKET`・`NEM_SNAPSHOT`・`NEM_JS_TIMEOUT_MS`。
- 内部用（仕様外・利用者が使う前提にしない。2026-12-07 にソースの `L"NEM_…"` を棚卸し）:
  - 試験の形: `NEM_SHELL_OFFSCREEN`（窓を画面の外に出す）・`NEM_NO_ACTIVATE`（前面に出さない）・`NEM_TEST_HANDOFF`（試験の形でも起動中の nem へ渡す）・`NEM_TEST_FAKE_PTY`・`NEM_TEST_PTY_LOG`（偽の端末）・`NEM_TEST_AI_ENDPOINT`（偽の AI の口）・`NEM_TEST_COMPOSITION`・`NEM_TEST_COMPOSITION_CARET`・`NEM_TEST_COMPOSITION_MS`・`NEM_TEST_COMPOSITION_TARGET`（IME の未確定の試験）・`NEM_TEST_DROP`・`NEM_TEST_DROP_FILES`・`NEM_TEST_DROP_MS`（ドロップの試験）・`NEM_TEST_SCALE`・`NEM_TEST_WINDOW_STATE`
  - 撮影・計測・記録: `NEM_DRIVE_FULL_HTML`・`NEM_CONFORMANCE_TRACE`・`NEM_CONFORMANCE_TRACE_CALLS`・`NEM_PERF_LOG`・`NEM_SHELL_LOG`・`NEM_STARTUP_LOG`・`NEM_OS_DUMP`・`NEM_PREVIEW_CLICK`・`NEM_PREVIEW_CLOAK`・`NEM_PREVIEW_SNAPSHOT`・`NEM_SCRIPT`・`NEM_SHELL_THEME`
  - OS・資格情報の抑止・出力: `NEM_NO_CLIPBOARD`・`NEM_NO_CREDENTIALS`・`NEM_NO_SHELL_REGISTER`・`NEM_SHELL_REGISTER_DUMP`
  - 増やすときはここに足す。

### `--chdir`

- `--chdir DIR`（`--cwd`）の `DIR` は、相対パスなら打ったディレクトリ（プロセスのカレントディレクトリ）から絶対にする。**存在するディレクトリでなければ**標準エラーに `nem: --chdir のディレクトリがありません: <絶対パス>`（終了コード 1。cli.md §6.3 の固有の理由）。新しく起動する nem の `startDirectory`（`*scratch*` のディレクトリ）になり、相対パスのファイルの基準になる。プロセスのカレントディレクトリは変えない。

### 起動して戻るか（cli.md §6.4）

- `nem.exe` は窓を閉じるまで戻らない（窓の実行ファイルなので、起動した端末のコマンドは終了を待たない場合がある。上の「既知の振る舞い」）。窓を閉じて正常に終われば 0。

### 起動中の nem への取り次ぎ（cli.md §7・#135）

- **起動中の nem の見つけ方・単一インスタンス**: 名前付きミューテックス `Local\nem[.<NEM_HOME のハッシュ>].instance`（`src/shell/ShellLaunch.cpp`。files-state.md §4.2・W-23。`NEM_HOME` を分けた起動は別の口）。ミューテックスを持つ nem が起動中の nem。`-q` は取り次がず新しい nem を起動する。
- **要求の列の渡し方**: **本人だけが開ける名前付きパイプ** `\.\pipe\nem[.<ハッシュ>].s<セッション>.launch`（`ShellLaunch.cpp` の `LaunchServer`・`forwardToInstance`）。1 通 = 先頭 `NEM1\n` の次に、要求を 1 行 1 JSON（UTF-8）で並べた物。受けた側は 1 バイトで答える（1 = 受け取った・0 = 起動の途中でまだ受けられない。送り手は 10 秒まで 100ms 間隔で繰り返す）。送り手は「渡せた」時点で終了コード 0 で戻る（結果は待たない。cli.md §6.4）。
- **§7 の 4 の 3 条件**:
  1. `nemac://` の URL に載せない: URL 起動の引数は先頭の 1 つだけを読む（`parseCommandLine`）ので、URL から `-l`・`-f`・`--eval` は作れない。URL で受けるのは開く要求だけのまま。
  2. 打った本人だけが送れる口: パイプの DACL は**本人の SID だけ**（`D:P(A;;GRGW;;;<本人の SID>)`。SYSTEM・Administrators にも与えない）・`PIPE_REJECT_REMOTE_CLIENTS`・最初のインスタンスを `FILE_FLAG_FIRST_PIPE_INSTANCE` で作る（同じ名前を先に取られたら受け口を作らない）。送り手は、接続したパイプの相手のプロセス（`GetNamedPipeServerProcessId`）が同じ利用者か確かめてから渡し、違えば渡さずに自分で起動する。本人の DACL を作れなければ受け口を作らない。**以前の WM_COPYDATA による受け渡しは廃止した**（窓のメッセージは同じセッションの他の利用者のプロセスも送れて、`-l`・`--eval` を運べないため。受け口は UI のスレッドへ「1 通届いた」と知らせるだけの内部メッセージで、中身は受け口のスレッドが置いた 1 通だけを読む）。
  3. 外の口（`nem.sock`）の `remote-allow-write`・`neverCommands`・`readCommands` に関係なく実行する: 実行は `Editor::call` で登録簿のコマンドを直に呼ぶ（外の口の許可の道を通らない。打った本人の起動）。
- **実行**: 起動の最後（files-state.md §1.3 の 8）に、並べた順に 1 件ずつ（`runRequests`）。ファイルを開く → `find-file {path, line?, column?}`、`-l` → `load-file {path}`、`-f` → 名前のコマンドを引数なしの非対話の `call`、`--eval` → `eval-expression {code}`。誤り（無いファイル・知らないコマンド・JS の例外）は 1 件ごとにエコー領域へ出して残りを続け、起動用のコマンドの終了コードには出さない。
- 確かめ: `scripts\open-test.ps1`（`NEM_HOME` を分けた 2 つの nem で、取り次ぎ・順序・`--chdir`・新しく起動する nem での実行）。
