# nem.win

Windows 専用・ネイティブの Emacs 系エディタ。[nem.mac](https://github.com/ShinichiOkas/nem.mac)（macOS 版）と同じコンセプト・同じ共通仕様で作る。移植ではなくネイティブ実装（C++20 ＋ Win32 ＋ DirectWrite/Direct2D・MSVC。単一 exe・ランタイム配布なし）。

## ビルドとインストール

開発（ビルド）に必要なもの: Visual Studio 2022 Build Tools（C++ ワークロードと CMake）と git。

```
winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

**ビルド環境が無い人**（Build Tools・CMake・git が無い PC）は、リポジトリを clone するか GitHub の Download ZIP で展開して、根の `install.bat` を流すだけ。ビルド環境が検出できなければ自動で、`dist\nem-win-x64\` の事前ビルド済みを入れる（ビルドも submodule も不要。W-44・[docs/package.md](docs/package.md)）。`install.bat -Binary` で明示、`install.bat -Dev` で下の開発環境の道。

clone と `git pull` の後は、ビルド環境がある PC では `install.bat` だけで整う（submodule → WebView2 SDK の取得 → 道具の確認 → ビルド → `nem.exe`・`nem-mcp.exe`・`nem-agent.exe` と `nem-resources\` の配置 → 置いた物の確かめ → スタートメニュー）。

```
install.bat
```

置き先は ① `-InstallDir <パス>` ② 環境変数 `AGENT_INSTALL_DIR` ③ 既定 `%USERPROFILE%\.local\bin`（`install.bat` の引数は `install.ps1` へ渡る）。前に入れた nem が同じ置き先にあれば置き換える。起動中の exe は止めず、名前を変えて退ける。

JS エンジンは Windows 標準の WebView2 ランタイム（Edge の V8・W-2）。ヘッダーと静的 loader は `install.bat` が NuGet `Microsoft.Web.WebView2` の `.nupkg` を `external/webview2-sdk/` に展開して使う（Windows SDK には同梱されていない。DLL は配布しない）。

開発中のビルドは `build.ps1`（ビルドして置き先へ置く。`-NoInstall` か `-Target <名前>` ならビルドだけで、出力は `build\`）。

版は `M-x version` で確かめる。表記は `0.1.1 (commit, ビルドの日時)`。番号の置き場は根の `version.txt`（先頭の 2 つは対応している共通仕様の版、3 つ目はその中の修正番号）。

## 確かめ

試験と起動版を置く台本は `scripts\` にある。根に置くのはビルドとインストールの入口（`build.ps1`・`install.bat` と、それが呼ぶ `install.ps1`）。ビルドとアプリを起こす試験の順番待ちは `scripts\lock.ps1`。

| 台本 | 中身 |
|---|---|
| `scripts\conformance.ps1` | 共通仕様の台本と、登録簿の突き合わせ（窓を出さない） |
| `scripts\conformance.ps1 -ScriptDir tests\display-table -SkipRegistry` | 表の見え方の台本 |
| `scripts\regress.ps1 -Exe build\nem.exe` | 全体の回帰。`exit 0` は「使う exe が今の作業ツリーのコアのソースから作られた物（`scripts\lib\exe-fresh.ps1`）で、全 69 段が通った」の意味。使う exe の隣の built-in JS が pin と 1 バイトも違わないこと（`exe-builtin-bytes`・#121）、孤児の検査は構文木で取った呼びの形だけを数える（#123）、drive の失敗は全入口が判定する（#122）、応答しない exe は上限内に失敗（`tests\regress-exe`）。iface-diff は全 21 種類を実機つき・写しの再利用なし（`-Fresh`。約 7 分）で 1 回、tests・scripts の試験の入口は regress が呼ぶか先頭の EXCLUDE の表に理由つきで載るか（孤児 0）、Run-Case は drive の失敗も失敗。**所要は約 42 分**（2026-12-03 のクリーンビルド後の実測 2,530 秒・69 段・取り直し 0。前の 2,221 秒〔60 段〕に、速さ・軽さの予算の段 `tests\perf-budget`〔約 40 秒〕と、仕様の監査 `docs\spec-audit\ck` の 7 段〔`ck-run` 台本 30 本・`ck-drive` 18 場面・`ck-ai-fake`・`ck-mcp-tools`・`ck-persist`・`ck-keys-os` 2 種。計約 3.5 分。#124〕と変異試験 `tests\ck-run`〔約 30 秒〕を足した。クリーンビルド別に約 40 秒。前は 23〜35 分）。各段の出力は `out\regress-logs\<段>.log`、最後に失敗段の末尾 40 行・取り直し（RETRY）・段ごとの所要を出す |
| `scripts\spec-test.ps1`（pwsh） | 手元の振る舞いの台本（`scripts\spec-tests\`） |
| `tests\long-line-ime\check.ps1`（pwsh） | 長い行の日本語入力 |
| `tests\builtin-bytes\check.ps1` | built-in の JS が nem.mac の pin の blob（と、nem.win が足した `resources\scripts\`）と 1 バイトも違わないこと（作業ツリーでなく pin） |
| `tests\build-dep\run.ps1` | built-in の JS の出どころが pin であること（古い submodule の作業ツリーの JS を新しい exe に載せない）。`-Worktree <作業ツリー>` で実機の差分ビルドも |
| `build.ps1 -Target nem-term-test` / `nem-term-spec` | 端末の単体の確かめ（できた exe を走らせる） |
| `scripts\version-test.ps1` | `M-x version` と版の情報 |
| `scripts\launch-check.ps1`・`tests\display-shots\capture.ps1`（pwsh） | 画面の外の窓で撮る |

起動版を置くのは `scripts\deploy.ps1`（本体の checkout の `out\nem\`）。

## nem.mac との関係

- 共通仕様の正は nem.mac の `docs/spec/`（`external/nem.mac` に submodule で取り込む）。コマンド名・キー・JS API・`~/.nem`・外部操作の口はそれに揃える
- Windows 固有の決定は `docs/decisions.md`
- 部品の分け方は `docs/architecture-win.md`、課題は GitHub Issues
- 作業の約束は `CLAUDE.md`
