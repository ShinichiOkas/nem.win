# nem.win — プロジェクトの指示

Windows 専用・ネイティブの Emacs 系エディタ。`../nem.mac`（macOS 版）と**同じコンセプト・同じ共通仕様**で作る。移植ではなくネイティブ実装（描画・入力・OS 連携は Windows のやり方）。外から見える面（コマンド・キー・JS API・`~/.nem`・外部操作の口・AI の組）は nem.mac の `docs/spec/` に揃える（2026-11-29 師匠。nem.mac の Skill `nem-win-shares-the-spec`）。

## 正はどこか

- **共通仕様の正は nem.mac**（`../nem.mac/docs/spec/`・`docs/architecture.md` AD-1〜AD-6・`docs/survival.md`・同梱の JS `Resources/modes/*.js`）。nem.win はこれを読んで作る。食い違いがバグなら nem.mac を直す提案を出す（片方だけ変えない）
- 揃っていることの確かめは `generated/registry.json` との突き合わせ（`scripts/spec-diff.py`）と、台本 `conformance/*.json` を nem.win の実行器で通すこと（conformance.md）
- Windows 固有の決定は本リポジトリの `docs/decisions.md`（W-1〜W-23。platform.md §4 の番号を引き継ぐ）

## 方針（2026-11-30 師匠の決定）

- **W-1: C++20 ＋ Win32 ＋ DirectWrite/Direct2D。ビルドは CMake ＋ MSVC（Visual Studio Build Tools だけ。IDE 不要）**。単一 exe・ランタイム配布なし（師匠「基本的に賛成」）
- **W-2: 拡張言語は JavaScript（QuickJS-ng を同梱。唯一の外部依存）**（師匠「JSで行きましょう」。Lua 等は共通仕様の必須〈同梱 JS を同じファイルで読む・js-api.md・台本 18〉を壊すため見送り）
- **W-3〜W-23 は platform.md §4 の推奨を仮採用し、完全決定とせず実装・測定して確定する**（師匠「あとは推奨通りですが、完全決定とせず実装、測定して確定してゆきましょう」）。確定したら `docs/decisions.md` の行を「仮」→「確定」に書き換え、根拠（測定値・実機の結果）を添える
- 軽快・軽量・快速が第一。依存を増やさない（QuickJS-ng 以外の外部ライブラリは入れない）
- Windows ネイティブとして、OS とアプリの連携機能にはすべて対応する（エクスプローラーの「プログラムから開く」・ジャンプリスト・D&D・Windows の検索・共有・通知・明暗テーマ）。一覧と状態は `docs/os-integration.md`
- LLM API はネイティブ対応（Ollama・Anthropic・OpenAI・Gemini・Grok）。SDK は使わず WinHTTP で直接呼ぶ。API キーは資格情報マネージャー（CredWrite／CredRead）

## 構成（nem.mac を写す）

| 場所 | 役 | nem.mac の対応 |
|---|---|---|
| `src/NemCore/` | UI 非依存の中核（Buffer・Command 登録簿・Keymap・Options・Modes・Highlight・TerminalEmulator・RemoteServer）。**Win32 の窓・描画に依存させない** | `Sources/NemCore`（AppKit 非依存） |
| `src/NemWin/` | Win32 の窓・DirectWrite 描画・WM_KEYDOWN→キー名・TSF・クリップボード・ConPTY・資格情報 | AppKit 側 |
| `src/NemScript/` | QuickJS-ng への `nem.*`（別名 `ne.*`）の束ね | `Sources/NemScript` |
| `src/nem-mcp/` | 標準入出力の MCP サーバー（nem の口へ取り次ぐ） | `Sources/nem-mcp` |
| `src/nem-selftest/` | 自己検査 | `Sources/nem-selftest` |
| `src/nem-spec/` | registry.json の出力と conformance の実行器 | `Sources/nem-spec` |
| `Resources/modes/` | **nem.mac の `Resources/modes/` を git submodule で取り込む**（W-9。手で写さない） | 同じファイル |
| `install.bat` / `build.ps1` | 環境と ビルド・配置（exe の置き先は ① `-InstallDir` ② `AGENT_INSTALL_DIR` ③ `%USERPROFILE%\.local\bin`） | `install.sh` |

## 作業の約束

- 作る順序は UI ファースト。窓・ミニバッファ・M-x が動く骨格を先に作り、中身が無いコマンドは `defineUnimplemented` で「未実装: 名前」と答えさせる（登録簿には `implemented: false` で載せる）
- 新しいファイルの既定は UTF-8・LF（Windows でも CRLF を既定にしない）。バッチだけ ASCII・CRLF（`.gitattributes`）。**`.ps1` だけは UTF-8 BOM 付き**（Windows PowerShell 5.1 が BOM 無しの日本語コメントを誤って読み構文エラーになるため。2026-11-30 骨格の役が確認）
- Emacs のキーを OS の標準キーより優先する。CUA（Ctrl+C／Ctrl+V）は持たない。Alt＝Meta。Alt+F4・Alt+Space は OS に残し、F10 はメニュー（W-15）
- 変更したら `nem-selftest` を通す。画面に関わる変更は `scripts/snapshot.ps1` で撮って確かめる
- 自動化・ビルドのスクリプトは PowerShell（`.ps1`）。bash は使わない
- 環境は `install.bat`（clone と pull の後はこれだけで整う。Build Tools・CMake・submodule の確認）
- `CLAUDE.md` と `GEMINI.md` は同じ内容に保つ
- 区切りごとに commit して `origin`（GitHub `ShinichiOkas/nem.win`）へ push する。作業の前に pull

## スプリントの現在地は作業ツリーごと

`.pair-agent/current/<鍵>-*.json`。鍵は `ホスト名 + git rev-parse --show-toplevel` の SHA-1 先頭 8 桁。
