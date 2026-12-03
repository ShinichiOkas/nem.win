# 外部ツールの状態の画面（Windows の差分）

共通仕様は `docs/spec/external-tools.md`。この文書は Windows の差分だけを書く。決定の経緯・状態は `docs/decisions.md` の W-28 と追跡表 S-16（[../spec-sync.md](../spec-sync.md)）。

## 1. 依存の棚卸し（2026-11-30 にコードから）

### 画面に出すもの（共通仕様 §1 の 9 行。この順）

| 行（id） | 使うコマンド・機能 | 依存するもの | 見るもの |
|---|---|---|---|
| grep（`grep`） | `grep`・`*grep*` の `g`・AI と MCP の `grep` | `git`・`findstr`・`grep-command` のプログラム（同梱の `grep.js` は ripgrep があれば既定を替える） | この場所で使うコマンドと選んだ理由、場所と版 |
| シェルのコマンド（`shell`） | `shell-command`（M-!）・`shell-command-on-region`（M-\|） | `cmd.exe` | 場所と版、起こし方 |
| 端末（`terminal`） | `terminal`・`shell`・`shell-command` の末尾 `&`・`terminal-*` | ConPTY（OS）・`pwsh.exe` → `powershell.exe` → `%ComSpec%` | 選んだシェルの場所と版 |
| ビルド（`compile`） | `compile`・`recompile`・`next-error` | `cmd.exe`・プロジェクトの種類ごとの道具（`cmake`・`make`・`cargo`・`go`・`npm`・`pnpm`・`yarn`・`swift`・`gradlew.bat`） | この場所の既定のコマンドと理由（種類・覚えたコマンド・make）、先頭の道具の有無、道具の一覧 |
| JS エンジン（id は `js-engine`。2026-12-03 に `webview2` から直した） | `init.js`・同梱の JS（色付け・字下げ・プロジェクトの種類・AI の組・`grep.js`）・`eval-expression`・`load-file`・`preview-buffer` | WebView2 ランタイム・同梱の `Resources/modes/*.js` | ランタイムの版、JS が動いているか、同梱の JS の置き場と本数、読み込みの誤り |
| AI の提供元（`llm`） | `llm`・`ai`・`llm-select-provider`・`llm-set-model`・`llm-list-models` | `~/.nem/llm.json` の提供元とモデル | 提供元・モデル・ツール呼び出しの可否・鍵の有無・（ollama なら）接続 |
| ollama（`ollama`） | 提供元を ollama にした `llm`・`ai` | ローカルの ollama | 接続先（利用者名と合言葉は伏せる）、`ollama` コマンドの有無、接続と選んでいるモデルの有無 |
| クラウドの鍵（`llm-keys`） | `llm-set-api-key`、anthropic・openai・gemini・grok の `llm`・`ai` | 資格情報マネージャー・環境変数 | 提供元ごとの有無と置き場の名前だけ |
| 外からの口（`remote`） | `nem-mcp`（MCP）・`nem-agent` | `nem-mcp.exe`・`nem-agent.exe`・nem の口（`nem.sock`） | exe の場所、この nem の口が開いているか |

### 画面に出さないもの

| もの | 出さない理由 |
|---|---|
| OS の ICU（正規表現・端末の文字幅）、DirectWrite とフォント、TSF（IME）、クリップボード、ごみ箱（`IFileOperation`。Dired の `x`）、WinHTTP、資格情報マネージャーそのもの、AF_UNIX、ファイルの関連付け・ジャンプリスト・D&D | Windows に組み込みで、利用者が入れたり直したりする対象ではない |
| ispell 系 | コマンドが無い（サバイバルの保留） |
| git を使う他の機能 | 無い（git を使うのは grep だけ） |

## 2. 起こせないファイルを起こさない（共通仕様 §2.4 の具体）

- 版を尋ねる前にファイルの頭を読み、起こせない物は「壊れている／この PC で動かない」と書く。シェルを経由せずに直接起こし、OS のダイアログを出さない。
- 版を尋ねてよい道具は、外へ出ないと分かっているものだけ。`.cmd`・`.bat` は起こさない。
- 版を尋ねるときは、システムのディレクトリで起こす（go は `GOTOOLCHAIN=local`、rustup は `RUSTUP_AUTO_INSTALL=0`）。

## 3. grep の既定（W-5）

- 既定: `grep-command` は仕様の既定 `grep -rnHI --exclude-dir=.git -e`（nem.mac と同じ）。Windows に標準の grep は無いので、PATH に grep が無いとき、grep の選択肢（`-r -R -n -H -h -I -i -E -F -w -e --exclude-dir --include --exclude`）と語と場所だけの命令は nem 自身の grep（`src/features/compile/NativeGrep.cpp`）が走らせる。UTF-8 の日本語を探せ、`.gitignore` には従わない（仕様の既定と同じ集合）。パイプなどシェルの機能を含む命令は従来どおり `cmd.exe` へ渡す（その場合 PATH に grep が無ければ「grep が見つかりません」）。
- 利用者が `grep-command` を `rg` や `git grep` に替えたときは、その値のまま走らせる（外部の道具は利用者が選ぶ）。状態の画面は「nem 内蔵の grep」と出す。

## 4. 失敗の表示（共通仕様 §3）の Windows の具体

- 先頭の語が `cmd.exe` の内部コマンド・変数を含む語なら「無い」と言わない（共通仕様 §3 の原因の決め方）。
- 提供元 `apple` は Windows では「`Windows では使えません。M-x llm-select-provider で提供元を選んでください`」に言い替える。
- JS を起こせないとき（WebView2 ランタイムが無い）: `eval-expression`・`load-file` は「WebView2 ランタイムが使えないので JavaScript を実行できません」と答える。

## 5. 実装の現状の直し（nem.win）

- 共通仕様 §3 の「標準の文言は変えず、案内は別の行」に合わせて、grep・M-!・compile の標準の文言を置き換えている箇所を直した（2026-12-03。`docs/deviations.md` G-08。追跡表 S-16）。別の行 = エコーは文字列の改行（描画は 1 行に畳む。`current-message` は改行つきで返す）、`*grep*`・`*compilation*` は終わりの行の続きの行。`pattern` を渡す grep の誤りは「grep が失敗しました（終了コード N）: <出力>」の後ろに改行で案内、道具が無いときは出力の前に原因の行。
- JS エンジンの行の id は `js-engine`（2026-12-03 に直した。iface-diff の external-open が見つけた）。
