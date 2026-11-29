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

clone と `git pull` の後は `install.bat` だけで整う（submodule → ツールの確認 → `build.ps1` → selftest → `nem.exe` の配置）。

```
install.bat
```

`nem.exe` の置き先は ① `build.ps1 -InstallDir <パス>` ② 環境変数 `AGENT_INSTALL_DIR` ③ 既定 `%USERPROFILE%\.local\bin`。

画面の確かめ: `powershell -File scripts\snapshot.ps1` が nem.exe を起こして `M-x find-file` を送り、`out\snapshot.png` に撮る。

### clang の代替経路（AI の確かめ用。配布は MSVC）

- Build Tools の無い PC では [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases)（zip を展開するだけ）で同じソースを静的リンク（`-static`）して通せる: `build.ps1 -Toolchain Clang -ClangRoot <llvm-mingw の展開先（bin の親）> -NoInstall`（`-ClangRoot` は環境変数 `NEM_CLANG_ROOT` でも可）
- cmake は必須（直接コンパイルの代替はしない）。無ければ `winget install Kitware.CMake`、winget が使えなければ [cmake-*-windows-x86_64.zip](https://github.com/Kitware/CMake/releases) をユーザー領域に展開し、環境変数 `NEM_CMAKE=<展開先>\bin\cmake.exe` で指す
- ジェネレータは Ninja があれば Ninja、無ければ `MinGW Makefiles`（llvm-mingw 同梱の `mingw32-make`）。clang-cl も CMake 上は MSVC 扱いで通る（未検証）

## nem.mac との関係

- 共通仕様の正は nem.mac の `docs/spec/`（`external/nem.mac` に submodule で取り込む）。コマンド名・キー・JS API・`~/.nem`・外部操作の口はそれに揃える
- Windows 固有の決定は `docs/decisions.md`（W-1〜W-23）
- 作業の約束は `CLAUDE.md`
