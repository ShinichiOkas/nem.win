# nem.win

Windows 専用・ネイティブの Emacs 系エディタ。[nem.mac](https://github.com/ShinichiOkas/nem.mac)（macOS 版）と同じコンセプト・同じ共通仕様で作る。移植ではなくネイティブ実装（C++20 ＋ Win32 ＋ DirectWrite/Direct2D。単一 exe・ランタイム配布なし）。

## いまの状態（骨格）

- 窓 1 つ・等幅の格子・下 1 行のミニバッファ
- `Alt+x`（M-x）でコマンド名を打ち、RET で呼ぶ。中身が無いコマンドは「未実装: <名前>」と答える。無い名前は「コマンドがありません: <名前>」。`Ctrl+g` でやめる
- Survival Card の基本コマンド 30 件が未実装として登録簿に載っている（`src/NemCore/SurvivalCommands.cpp`）
- QuickJS-ng（拡張言語 JS）はまだ入れていない（次の段）

## ビルド

必要なもの: Visual Studio 2022 Build Tools（C++ ワークロード）と CMake。

```
winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

clone と `git pull` の後は `install.bat` だけで整う（submodule → WebView2 SDK の取得 → ツールの確認 → `build.ps1` → selftest → exe と同梱の JS の配置 → 置き先の nem の自己検査）。

JS エンジンは Windows 標準の WebView2 ランタイム（Edge の V8・W-2）。ヘッダと静的 loader は `install.bat` が NuGet `Microsoft.Web.WebView2` の `.nupkg` を `external/webview2-sdk/` に展開して使う（Windows SDK には同梱されていない。DLL は配布しない）。

WebView2 SDK が無いと `NemScript` と `nem` は作られない（`NemCore`・`nem-spec`・`nem-selftest`・`nem-mcp`・`nem-agent` は作られる。CMake は WARNING を出して続ける）。
SDK は `install.bat` の [3/5] で取得する。

```
install.bat
```

`nem.exe` の置き先は ① `build.ps1 -InstallDir <パス>` ② 環境変数 `AGENT_INSTALL_DIR` ③ 既定 `%USERPROFILE%\.local\bin`。同梱の JS は置き先の `nem-resources\modes` に置く（`install.bat` の引数は `build.ps1` へ渡る）。

画面の確かめ: `powershell -File scripts\snapshot.ps1` が nem.exe を起こして `M-x find-file` を送り、`out\snapshot.png` に撮る。

## nem.mac との関係

- 共通仕様の正は nem.mac の `docs/spec/`（`external/nem.mac` に submodule で取り込む）。コマンド名・キー・JS API・`~/.nem`・外部操作の口はそれに揃える
- Windows 固有の決定は `docs/decisions.md`（W-1〜W-23）
- 作業の約束は `CLAUDE.md`
