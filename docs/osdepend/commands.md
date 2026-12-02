# commands.md の Windows 差分（nem.win）

共通仕様 `docs/spec/commands.md`（nem.mac の `docs/spec/`）に対する Windows 版の差分だけを書く。

## 状態の置き場（§3.3・§9.6）

- 状態の置き場は `%USERPROFILE%\.nem`。custom.json・名前付きマクロの macros.json（§9.6）などはここに置く。

## パスの表記（§2・§11.1）

- パスの区切りは `\` と `/` のどちらも受ける。引数 `path`・`directory` の `~` はホーム（`%USERPROFILE%`）を指す（`src/core/FileIO.cpp`）。
- `pwd` は絶対パス（ドライブ文字つき）を返し、末尾に区切りを付けない。

## 起動の引数 `-q`（§11.6）

- `nem.exe -q`（別名 `--no-init-file`）。custom.json・user package・init.js を読まずに起動する（`src/app/main.cpp`）。

## 外の口（§3.1・§5.1）

- 外の口のローカルの通信路は AF_UNIX のソケット（`%USERPROFILE%\.nem\nem.sock`。環境変数 `NEM_SOCKET` で上書き。`src/features/remote/RemoteServer.h`）。MCP サーバーが標準入出力と取り次ぐ。

## 入力メソッド（§5.3）

- 入力メソッドで確定した文字列は TSF から 1 回の `self-insert-command` として入る。

## 決定番号

- 本文から除いた未決の参照（W-16・W-21）と W-17 は `docs/decisions.md`・`docs/spec-gaps.md` にある（macros.json の名前の衝突・誤りを出したコマンドの記録・再生中の「直前のコマンド」・`call-command` の許可）。
