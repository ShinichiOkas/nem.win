# 配布パッケージ（ビルド環境の無い PC へ入れる）

nem.win 独自の仕様（nem.mac と揃えない。2026-12-07 利用者の依頼）。**zip を展開して `install.bat` を流すだけ**で、Visual Studio Build Tools・CMake・git・submodule の無い PC に入る。リポジトリ根の `install.bat`（道を選ぶ入口。開発環境の道は整えてビルドして置く）とは別の、パッケージ側の installer。

## 使う側（インストール）

**ビルド環境（Visual Studio Build Tools・CMake・git）が無い PC は、リポジトリを clone（または GitHub の Download ZIP）して、根の `install.bat` を流すだけ。** 根の `install.bat` は、ビルド環境が検出できなければ自動で `dist\nem-win-x64\` の事前ビルド済みを入れて終わる（ビルド・submodule・network は要らない。W-44）。`.git` の無い Download ZIP の木は、道具があっても事前ビルド済みの道になる。`install.bat -Binary` で明示、`install.bat -Dev`（`--binary` / `--dev` も可）で開発環境の道（従来どおり。ビルドして置く）。`-InstallDir` などの引数は installer へ渡る。

以下は zip だけを配る場合（同じ installer）:

1. zip（`dist\nem-win-x64-<版>.zip`）を空のフォルダーへ展開（または clone した `dist\nem-win-x64\` をそのまま使う）。
2. `install.bat`（引数 `-InstallDir <dir>` `-NoShortcut` `-NoPath`）。置き先は ① `-InstallDir` ② 環境変数 `AGENT_INSTALL_DIR` ③ `%USERPROFILE%\.local\bin`。
3. 取り除くときは同じフォルダーの `uninstall.bat`（別の置き先なら `-InstallDir`）。`~\.nem` には触れない。

`dist\nem-win-x64\install.bat` の中身（`install.ps1`）:

- 手順を `[n/5]` で出す。必須の手順の失敗は `exit /b 1`（Windows が x64 でない・展開が欠けている・SHA-256 が `nem-package.txt` と違う・置けない）。
- WebView2 ランタイムの有無を確かめ、無ければ入れ方を出す（インストールは止めない。nem は JS をそこで走らせるので、無いと起動後に動かない）。
- `nem.exe`・`nem-mcp.exe`・`nem-agent.exe` と `nem-resources\scripts\*.js`（built-in）を置く。置いた物を SHA-256 で照合。
- 稼働中の nem は止めない。置き先の exe が使用中なら名前を変えて退け（`*.deleteme`。次の install で消す）、新しい exe を置いて案内を出す（走っている窓は再起動まで古い版）。失敗にしない。
- ユーザーの `PATH`（HKCU）へ置き先を足す（`REG_EXPAND_SZ` のまま・重複しない・`WM_SETTINGCHANGE` を送る）。スタートメニューに `nem.lnk`。
- エクスプローラーの関連付け・右クリック・`nemac:` は nem が初回起動で自分で HKCU に登録する（`install.bat` はレジストリの PATH 以外を書かない。`docs/os-integration.md`）。`uninstall.bat` は `nem.exe --unregister-shell` で登録を消す。
- 再実行（上書き更新）が安全。開発の道の `install.ps1` と同じ `nem-install-manifest.txt` を使うので、同じ置き先に互いを入れても食い違わない。
- 配布の zip を展開した直後の `install.bat` は、まず `Unblock-File` で「インターネットから取得」の印を外す。

## 作る側

```
powershell -File scripts\make-package.ps1 [-Release] [-Test]
```

- `build.ps1 -NoInstall -BuildDir out\pkg`（本体の `build\` とは別の置き場）→ built-in JS が nem.mac の pin と同じか確かめる → `dist\nem-win-x64\` へ exe と `nem-resources\scripts\` を置く → **個人・PC の情報の混入検査**（`scripts\package-privacy-scan.ps1`。ユーザー名・コンピューター名・ホームの道・git の user.email・ソースの根の絶対パス・`C:\Users\<名前>\`・`.pdb` の道を、ASCII と UTF-16 の両方でバイト列から探す。検出したら zip を作らず失敗） → `nem-package.txt`（版・仕様の版・commit・全ファイルの SHA-256） → `dist\nem-win-x64-<版>.zip`。
- ソースの絶対パスを exe に焼かないために、`CMakeLists.txt` で `/experimental:deterministic /pathmap:<ソースの根>=nem.win` と `WINRT_NO_SOURCE_LOCATION`（C++/WinRT が `source_location` で道を焼く）を指定している。PDB は作らない。
- `-Release`: 配る版を作るときの印。未コミットの変更が無いことを先に確かめ、exe の版に `-dirty` が付いたら失敗にする。付けないと `-dirty` の exe もできる（試すだけの時）。
- `-Test`（= `scripts\package-test.ps1 -Zip …`）: 空の一時フォルダーへ zip を展開 → `install.bat`（置き先・スタートメニュー・PATH の枝は試験用）→ 置いた `nem.exe` を起動して撮影（前面・キー入力を奪わない）→ 版の照合 → `nem-mcp.exe` の initialize → 再実行 → **nem が走っている間の更新**（止めない・名前を変えて退ける）→ 壊れた展開を拒む → `uninstall.bat` で何も残らない。本物の置き先・PATH・スタートメニュー・レジストリには触れない。

## git に入れる物と運用（バイナリでリポジトリを肥えさせない）

- git に入れるのは `dist\nem-win-x64\`（手書きの `install.bat`・`install.ps1`・`uninstall.bat`・`README.txt` と、生成物の exe・JS・`nem-package.txt`）。**zip は生成物**（`.gitignore`。同じ中身から何度でも作れる。固定の更新時刻・名前順で固める）。バイナリを zip と展開物の二重に持たない。
- バイナリは圧縮しても 1 版で約 3.5 MB 増える。**`dist\` の commit は「配る版」を決めた時だけ**（version.txt を上げて `make-package.ps1 -Release`）。コミットごと・日ごとに溜めない。履歴の肥大が問題になったら、古い版の `dist\` を履歴から外す（書き換えは利用者の判断）か、GitHub の Release に zip を載せる運用へ移す（外部依存を足さず `gh release` だけ）。Git LFS は入れない。
- JS（built-in・user package）だけを更新した時は exe を作り直さず、版（修正番号）も上げない（CLAUDE.md の約束）。パッケージの JS を更新するだけでも `make-package.ps1` を流せば JS が入れ替わる。
