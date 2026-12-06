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
