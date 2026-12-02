# アーキテクチャの OS 差分（Windows）

この文書は Windows の差分だけを書く。決定そのもの（AD-1〜AD-6）は nem.mac の `docs/architecture.md`（OS ニュートラルな共通仕様。`external/nem.mac/docs/architecture.md`）が正で、ここは AD ごとに、Windows ではどう実現するかを記す。Windows の実装の構造（部品・スレッド・境目）は [../architecture-win.md](../architecture-win.md)（実装メモ。現状維持）。決定の本体と根拠は [../decisions.md](../decisions.md)（W-*）。

## 共通の言い換えの対応（Windows）

| 共通仕様の言い方 | Windows での実体 |
|---|---|
| ネイティブ | C++20 ＋ Win32 ＋ DirectWrite/Direct2D（CMake ＋ MSVC・x64 のみ。W-1） |
| アプリ本体 | `nem.exe`（単一 exe） |
| 状態の置き場 | `%USERPROFILE%\.nem`（W-23。環境変数 `NEM_HOME` で既定と違う所にできる） |
| ローカルの通信路 | AF_UNIX `%USERPROFILE%\.nem\nem.sock`（既定）。代わりは名前付きパイプ `\\.\pipe\nem-<sid>`（W-4） |
| 資格情報の保管庫 | 資格情報マネージャー（`CredWrite`・`CredRead`） |
| OS のスクリプトの口 | 無い（OS のスクリプトの口は置かない）。外部操作の口は URL スキームとローカルの通信路と `nem.exe` の起動の口 |
| URL の口 | URL スキーム `nemac:`（`HKCU\Software\Classes\nemac`。W-6） |
| OS 標準のコマンドキー | 無い（Ctrl は Emacs の `C-`、Alt は Meta。Alt+F4・Alt+Space は OS に残し、F10 はメニュー。W-15） |
| JS エンジン | WebView2 ランタイム（Edge の V8。非表示の ICoreWebView2。W-2） |
| OS のウェブ表示の窓（プレビュー） | WebView2 |
| 疑似端末（PTY） | ConPTY（`CreatePseudoConsole`） |

## AD-1 外からの操作の口

- 図の「OS のスクリプト・URL の口」のうち、URL は `nemac:` スキーム（W-6）。ファイルの関連付けは初回起動時に `HKCU\Software\Classes` へ登録（install.bat では触らない。W-24）。ジャンプリストのタスクは `nem.exe [+行] ファイル…` の文法だけを使う（W-25）
- 起動の口は `nem.exe` 自身が兼ね、起動中の nem へは外部操作の口（ローカルの通信路）で `find-file` を送る。口が無ければ `WM_COPYDATA`（W-23）
- メニュー・D&D・ジャンプリスト・関連付け・通知・クリップボードなどの OS の事象も、コマンドを名前で呼ぶだけ（AD-1）

## AD-3 MCP サーバー

- 待ち受けの口: AF_UNIX `%USERPROFILE%\.nem\nem.sock`（W-4）。ソケットは自分だけが読み書きできるようにする（権限は ACL で作る。Windows 10 1803 以降の AF_UNIX を使う。使えなければ名前付きパイプ `\\.\pipe\nem-<sid>` に切り替える）
- 中継の実行ファイル `nem-mcp.exe` は標準入出力の MCP サーバーとして、nem の口へ取り次ぐ。置き場はビルドの配置の規則に従う（`-InstallDir`・環境変数 `AGENT_INSTALL_DIR`・既定 `%USERPROFILE%\.local\bin`）
- `NEM_HOME` で置き場を既定と違う所にした起動は、起動の口（ミューテックス名・主窓のクラス名）も別にして、利用者の nem へ渡さない（W-23）

## AD-4 端末

- 疑似端末は ConPTY。子のシェルは `pwsh.exe` → `powershell.exe` → `%ComSpec%` の順に探す。M-!・M-|・compile・grep・`&` は `cmd.exe /d /s /c "…"`（引用は `"…"`、`%` は `%%`）。出力は UTF-8 → CP932 の判定、子には `chcp 65001` 相当（W-11）
- 端末の中の Ctrl+V は `C-v` として端末へ送る。貼り付けは Shift+Insert と `C-y`（W-8・W-15）
- エディタに残すキーは C-x・M-x。OS 標準のコマンドキーに当たる物は無い
- 子の終了は終了コードをそのまま出す（Windows にシグナルが無いので `killed by signal` は出ない）

## AD-5 コアと JS の境界

- ネイティブ（コア）の言語は C++20。JS は WebView2 の V8 で動かし、ホスト⇄V8 の往復は JsHost が束ねる（W-2・[../architecture-win.md](../architecture-win.md)）
- 資格情報の保管庫は資格情報マネージャー。JS はキーを読めず、コアが差し込む。LLM の設定は `%USERPROFILE%\.nem\llm.json`（秘密は入れない。W-3）
- 同梱の JS は共通仕様の同梱 JS を git submodule（`external/nem.mac`）で取り込み、配布先の `nem-resources\scripts` へ写す（手で写さない。W-9）
- 端末内 AI の提供元は `local-os`（仮）で、`siri` は当面未実装として登録する（W-7・W-18）
- 色・テーマは Windows の明暗テーマと UISettings のアクセント色に追従する。既定のフォントは `Cascadia Mono`、日本語の代わりは `BIZ UDGothic`（deviations.md D-10）

## AD-6 AI を使う三つの道

- ③ の端末で動かす CLI のエージェントは、AD-4 の ConPTY の中で起動する
- ② の外のエージェントからの接続は AD-3 の `nem-mcp.exe`
- LLM API は WinHTTP で直接呼ぶ（SDK は使わない）。API キーは資格情報マネージャー
