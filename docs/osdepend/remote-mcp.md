# remote-mcp の Windows 差分（nem.win）

この文書は共通仕様 `docs/spec/remote-mcp.md`（nem.mac の `docs/spec/`）の OS 差分のうち、Windows（nem.win）の分だけを書く（macOS の差分は nem.mac の `docs/osdepend/remote-mcp.md`）。節番号は仕様の章に合わせる。決定の本体は `docs/decisions.md`（W-4・W-20）。

## 2.1 場所・権限・開く条件

| 項目 | 値 |
|---|---|
| 既定の場所 | `%USERPROFILE%\.nem\nem.sock`（AF_UNIX） |
| 種類 | AF_UNIX（`SOCK_STREAM`。Windows 10 1803 以降）か名前付きパイプ（§6） |
| 通信路の権限 | ACL で本人（と SYSTEM）だけに限る（mac の `0600` に当たる）。ソケットのファイルにも同じ ACL を付ける |
| 親ディレクトリ | `%USERPROFILE%\.nem` に本人（と SYSTEM）だけの ACL（mac の `0700` に当たる） |

- `sun_path` は 108 バイトまで。長すぎるときは誤り「ソケットのパスが長すぎます: <path>」。
- 行の長さの上限: 設けない（推奨）。設けるなら 16 MiB 以上（未決 W-20）。

## 3.2 `instructions`

- `<OS>` は `Windows`（`on Windows`）。

## 3.3 つなげないときの文

- 例: `nem が起動していないか、外からの口が閉じています（C:\Users\you\.nem\nem.sock）`

## 3.4 ツール名がぶつかった場合

- 後から来た方が表を上書きする（区別の規則は無い。未決 W-20）。

## 3.6 `listChanged`

- 未決（W-20）: `listChanged: true` にして変化を通知するか。

## 4. Claude Code への登録

```sh
claude mcp add nem -- %USERPROFILE%\.local\bin\nem-mcp.exe
```

置き先の決め方は全プロジェクト共通の規則: `-InstallDir` ＞ `AGENT_INSTALL_DIR` ＞ 既定 `%USERPROFILE%\.local\bin`。

## 6. 通信路の種類

### 6.1 選べる口

| 案 | 中身 | 長所 | 短所 |
|---|---|---|---|
| A. AF_UNIX ソケット | Windows 10 1803 以降の `AF_UNIX`（`SOCK_STREAM`）。`%USERPROFILE%\.nem\nem.sock` | 手順・場所の考え方・`NEM_SOCKET` の意味が nem.mac と完全に同じ。nem-mcp の作りもほぼ同じ。ファイルとして見えるので「開いているか」が分かりやすい | `chmod` が効かない（ACL で守る）。`sun_path` は 108 バイトまで。1803 より前・一部の言語処理系の標準ライブラリでは使いにくい |
| B. 名前付きパイプ | `\.\pipe\nem-<user>` | Windows で最も素直な口。ACL をパイプの作成時に付けられる。残骸のファイルが残らない | 場所の考え方が nem.mac と違う（ファイルではない）。別のユーザーが同じ名前を先に作る乗っ取り（squatting）を防ぐ手当てが要る（`FILE_FLAG_FIRST_PIPE_INSTANCE`・所有者の確認） |

### 6.2 推奨: A（AF_UNIX）を既定にする（W-4。仮）

理由:

- 仕様の多くを「場所が違うだけ」で共有できる。状態の置き場を `%USERPROFILE%\.nem\` に読み替えるだけで、`NEM_SOCKET`・残骸の削除・1 行 1 JSON の枠をそのまま書ける。
- nem.win の対象（Windows 10 1803 以降・Windows 11）なら使える。
- 守りは**ディレクトリの ACL** で行う。`%USERPROFILE%\.nem` を本人（と SYSTEM）だけに限る。ソケットのファイルにも同じ ACL を付ける。

B は、AF_UNIX が使えない環境のための代わりの口として**推奨**（任意）にとどめる。

### 6.3 つなぎ先の決め方

1. 環境変数 `NEM_SOCKET` があれば、それを使う。値が `\.\pipe\` で始まれば名前付きパイプ、そうでなければ AF_UNIX のパス。
2. 無ければ既定: `%USERPROFILE%\.nem\nem.sock`（AF_UNIX）。

- 名前付きパイプを既定にする実装を選ぶ場合も、名前は `\.\pipe\nem-<USERNAME>` に固定する。nem-mcp は「AF_UNIX の既定パスにつなげなければ、そのパイプを試す」順で探す（推奨）。

### 6.4 そのほか Windows で揃えること

- `instructions` の `<OS>` は `Windows`（§3.2）。
- 登録: `claude mcp add nem -- %USERPROFILE%\.local\bin\nem-mcp.exe`。
- `ui-key-event`・`ui-mouse-event` に当たる検証用のコマンドを作るなら、同じ名前にして neverCommands に入れる。

## 5. 例: 素のソケットで試す

- AF_UNIX のソケットに 1 行を送って 1 行を受ける道具は OS に標準では無い。nem-mcp を直接動かす例は、`nem-mcp.exe` の標準入力に仕様 §5 の 2 行を渡す。
