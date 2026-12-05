# files-state の Windows 差分（nem.win）

この文書は共通仕様 `docs/spec/files-state.md`（nem.mac の `docs/spec/`）の OS 差分のうち、Windows（nem.win）の分だけを書く（macOS の差分は nem.mac の `docs/osdepend/files-state.md`）。節番号は仕様の章に合わせる。決定の本体は `docs/decisions.md`（W-n）。

## 1.1 状態の置き場の場所

- 状態の置き場は `%USERPROFILE%\.nem\`（W-23。決める根拠は platform.md §1）。nem.mac と同じ中身を持ち運べるよう、`%APPDATA%` ではなくホームの直下。
- `NEM_HOME` を与えて置き場を既定と違う所にした起動は、起動の口（ミューテックス名・主窓のクラス名）も別にして、利用者の nem へ渡さない（W-23）。
- 自分だけが読み書きできる権限: ディレクトリの ACL で本人（と SYSTEM）だけに限る。
- `scripts/`（user package の既定）は `%USERPROFILE%\.nem\scripts`。

## 1.2・1.8 `nem.sock`（外の口）

- 既定は `%USERPROFILE%\.nem\nem.sock`（AF_UNIX。Windows 10 以降）。名前付きパイプ `\.\pipe\nem-<user>` は代わり（W-4。仮）。権限は ACL で守る（mac の 0700・0600 に当たる）。
- 外の口の詳細は `remote-mcp.md`（本ディレクトリ）を見る。

## 1.3 `-q` の渡し方

- `nem -q`（`nem.exe` が起動の口を兼ねる。§4.2）。

## 1.4 `@名前` の色

- 知らない名前は既定の色として扱う（案）。

## 1.6 `compile-commands.json` の鍵

- 鍵は Windows の絶対パス（例 `C:\Users\me\work\tool`）。区切りの表記（`\`／`/`）と大小文字の正規化の規則は W-10（仮: 中も外も OS の表記・ドライブ文字は大文字）。nem.mac の鍵とは重ならないので、同じファイルに両方の項目が並んでよい（どちらも知らない鍵を消さない）。

## 1.7 `history.json` の例

```json
{
  "file": ["C:\Users\me\work\tool\README.md"],
  "shell-command": ["dir"]
}
```

## 1.9 状態の置き場の外にある状態

| もの | Windows での場所 |
|---|---|
| LLM の選択（`llm.provider`・`llm.model.<提供元>`・`llm.ollama.host`） | `%USERPROFILE%\.nem\llm.json`（W-3。レジストリは使わない・秘密は入れない） |
| API キー | 資格情報マネージャー。対象名 `app.nem.win.llm/<提供元>`（ai.md §2・platform.md §1） |
| 最初の窓の位置と大きさ | **既定で保存・復元しない**（2026-12-05 決定）。起動時は常に既定の大きさとプライマリ画面の作業領域中央で開く（Windows のマルチヘッド構成の変化や DPI 差による画面外表示・異常サイズを防ぐための安全策。Windows 固有仕様。試験時のみ `NEM_TEST_WINDOW_STATE=1` で記憶経路を有効にできる） |

## 2. 旧い名前からの引き継ぎ

- nem.win には旧い名前の利用者がいないので、この引き継ぎは不要。

## 4.2 起動用のコマンド

- platform.md §1 の案と同じ。`nem.exe [+行] ファイル ...` を同じ意味で受け、**`nem.exe` 自身が起動の口を兼ねる**（別の起動用コマンドは置かない）。起動中の nem を名前付きのミューテックスで見つけ、要求を外部操作の口（`find-file`）か `WM_COPYDATA` で渡して自分は終わる。無ければ自分が起動する。渡し方を決めるのは W-23（platform.md §4）。

## 4.3 URL スキーム `nemac://`

- スキーム名は同じ `nemac`（W-6。`HKCU\Software\Classes\nemac`、`URL Protocol`・`shell\open\command`。登録は nem が起動のときに自分で行う〈W-24〉）。
- `path` の絶対パスの判定は、ドライブ文字（`C:\`・`C:/`）か UNC（`\server\share`）で始まるもの。区切りの扱いは W-10。

## 4.4 外部操作の口

- Windows での相当物（COM・URL・PowerShell からの操作・Power Automate・PowerToys など）は未決（W-20）。URL スキーム `nemac:`（W-6）か `nem.exe` の引数、外部操作の口（`nem.sock`／名前付きパイプ）に 1 行 1 JSON を送る形で足りる。一覧は `docs/os-integration.md`。

## 5.2 `install.bat`（案）

CLAUDE.md の全プロジェクト共通の規則（install.bat の作法・exe の置き場所の決定順）に従う。

| 置くもの | 置き先の決め方 |
|---|---|
| `nem.exe`（本体） | 置き場所は未決 W-23（`%LOCALAPPDATA%\Programs\nem` などを推す） |
| 起動用の `nem`（`nem.exe` 自身が兼ねるなら不要。§4.2） | 1) `-InstallDir <パス>` 2) 環境変数 `AGENT_INSTALL_DIR` 3) 既定 `%USERPROFILE%\.local\bin` |
| `nem-mcp.exe` | 同上 |

- リポジトリの根に `install.bat` を置く。先頭で `cd /d "%~dp0"`。手順を `[n/N]` で出す。必須の手順の失敗は `exit /b 1`。
- 稼働中の `nem.exe`（編集中の本体）があれば**止めずに**失敗で終える（実装済み。`install.ps1` の `[1/6]`。置き先の `nem.exe` を実行中のプロセスがあれば、何もビルドも配置もせず exit 1。別の場所の nem は見ない）。補助プロセス `nem-mcp.exe`（Claude Code などが起こす）・`nem-agent.exe` は、置き先のパスのものだけを `Stop-Process` で止めて先へ進む（使用中の実行ファイルは消せないため。2026-12-03 利用者の指示「kill しろ」。別の置き先で走っているものは止めない。本体が稼働中なら補助も止めずに致命）。
- selftest を通してからビルドし、置く（実装済み。`[2/6]` で `scripts\selftest.ps1`: 窓も WebView2 も要らない単体の確かめ `nem-package-test`・`nem-term-test`・`nem-term-spec` を作って走らせ、失敗なら exit 1・何も置かない）。実行ファイルは上書きでなく消してから置く（`[5/6]`。使用中の物を退けて続ける作りはしない）。試験は `tests\install\run.ps1`（隔離。`regress.ps1` から走る）。
- URL スキーム `nemac` を `HKCU\Software\Classes\nemac` に登録する。
- バッチは ASCII・CRLF（`.gitattributes` で `*.bat text eol=crlf`）。
- `C:\bin` のようなマシン固有の置き先を既定に焼き込まない（`AGENT_INSTALL_DIR` で各自が与える）。
