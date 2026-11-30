# 外部操作の口と MCP の確かめの一覧（remote-mcp.md の「必須」）

仕様: `external/nem.mac/docs/spec/remote-mcp.md`。持ち主: 役 G。
状態の書き方: **OK**／**未対応**／**未確認**。「台本」は確かめの名前。

## 結果（2026-12-01）

- **起動版 04:51（`3b1fef0`）の写しでも、AF_UNIX と名前付きパイプの両方が通った（失敗 0・宣言は 224 コマンドで一致）。** パイプを開いたまま（何もしないつなぎ・待っている途中の `sleep-for`）窓を閉じて、約 0.2 秒で終わる。
- **04:2x（役「大きい機能の未確認」・枝のビルド）: 画面の外の窓と nem-mcp で、AF_UNIX と名前付きパイプの両方を確かめた（各 17 項目・失敗 0）。** 下の 01:35 の結果にある「説明文の 5 件」と、引数の説明 2 件（set-option の value・local）は直した。81 件の台本はリポジトリに無いので流し直していない。
- **起動版（`out\next\` の 01:31:43 の写し・01:35 に確かめた）: 81 件中 80 件が通った。** 読むだけのコマンドは 26/26。
- 落ちた 1 件: 5 コマンドの説明文が mac の登録簿と違う（get-option・list-options・mode-info・save-options・where-is）。引数・型・既定・必須は一致。役 A が K-MCP-1 に解消の印を付けたが、その後の組ではこの台本を流していない（メモリの空き待ちで時間切れ）。
- 直した物: `sleep-for` に本体が無く、読むだけの一覧が 25/26 だった（01:26 の版）。
- 一覧に出ることだけ確かめた物（呼んでいない）: shell-command・shell-command-on-region・compile・grep・terminal・shell。
- 件数: 読むだけで 26 個、書き換えを許すと 230 個（確かめ用に init.js で足した 8 個を含む。足さなければ 222 個）。

## 位置づけ・つなぎ先・開く条件（§1・§2.1・§6）

| 番号 | 必須の内容 | 節 | 状態 | 台本 |
|---|---|---|---|---|
| M-01 | nem が MCP のサーバー側（ツールを出す。クライアントは外） | §1 | OK | init-capabilities |
| M-02 | ツールは nem のコマンドそのもの。宣言はコマンドの宣言（schema）から機械的に作る。専用の別の API を作らない | §1 | OK（04:2x のビルドで、224 コマンドの説明と引数 153 個の型・説明・既定・必須が Mac の登録簿と一致） | schema-matches-registry |
| M-03 | 既定の場所は `%USERPROFILE%\.nem\nem.sock`（`NEM_HOME` があればその下）。本体と nem-mcp が同じ規則 | §2.1・§6.3 | OK | default-path-opens・nem-mcp-finds-default-path |
| M-04 | `NEM_SOCKET` で上書き（本体・nem-mcp の両方） | §2.1・§6.3 | OK | open-with-NEM_SOCKET |
| M-05 | 本人以外はつなげない（0600・0700 の意味。Windows は ACL） | §2.1・§6.2 | OK（ACL は本人と SYSTEM だけ。口のファイルと、nem が作ったディレクトリ） | socket-acl・dir-acl（目で見る） |
| M-06 | 生きている口は奪わず「ほかの nem が <path> で受けています」。残骸は消して開く | §2.1 | OK | no-steal+message・first-still-serving・removes-stale |
| M-07 | `NEM_SOCKET` があれば `remote-enabled` に関係なく開く | §2.1 | OK | NEM_SOCKET-ignores-remote-enabled |
| M-08 | 無ければ `remote-enabled`（既定 t）のときだけ開く。init.js の後に判定 | §2.1 | OK | default-path-opens・remote-enabled-nil-does-not-open |
| M-09 | 開けないときは起動を続け「外からの口を開けません: <理由>」。長いパスは「ソケットのパスが長すぎます: <path>」 | §2.1 | OK | long-path-message |
| M-10 | 終わるときに口のファイルを消す | §2.1 | OK | exit-removes-socket |

## 枠・要求と応答（§2.2・§2.3）

| 番号 | 必須の内容 | 節 | 状態 | 台本 |
|---|---|---|---|---|
| M-11 | 1 行 1 JSON・LF・UTF-8 | §2.2 | OK | ok-shape-utf8-one-line |
| M-12 | 一つの接続で複数の要求。応答の順は同じとは限らず `id` で対応づける | §2.2 | OK | multi-requests-one-connection・sleep-for-nonblocking-order |
| M-13 | 複数の接続を同時に受ける。各接続は独立 | §2.2 | OK | multi-connections-independent |
| M-14 | `id` は任意の JSON 値をそのまま。無ければ null | §2.3 | OK | id-any-json-echo・id-missing-null |
| M-15 | `method: "tools"` は `command` より優先。`write` は `remote-allow-write` の今の値 | §2.3 | OK | method-tools-precedes-command・tools-write-false／true |
| M-16 | ツールの一覧は今呼べるコマンドを名前の昇順 | §2.3 | OK | tools-sorted |
| M-17 | 宣言の形（name・description〈戻り値〉・input_schema の properties／required。any は type なし・null の既定は出さない） | §2.3 | OK（同上。戻り値の行と set-option の引数の説明を登録簿の文にそろえた） | schema-matches-registry |
| M-18 | `args` の省略・null は `{}`。応答は `{id, ok, result}`／`{id, ok:false, error}` | §2.3 | OK | args-null-ok |
| M-19 | 非対話で呼び、引数の検査は登録簿と同じ（知らない引数・型違い・必須の欠け） | §2.3 | OK | args-unknown-rejected・args-type-mismatch・args-required-missing |
| M-20 | 数は整数だけ（1.0 は 1）。違えば「<name>: args が読めません（オブジェクトで、数は整数だけ）」 | §2.3 | OK | args-non-integer・args-not-object・args-1.0-is-integer |
| M-21 | `call-command` の中の name にも同じ許可「<name> は外からは呼べません」 | §2.3 | OK | never-wrapped-*・call-command-wrap-ok |
| M-22 | 誤りの文言（JSON が読めません・command が要ります・定義されていません・許されていない・コマンドの誤り） | §2.3 | OK | err-* |

## 許可・sleep-for（§2.4・§2.5）

| 番号 | 必須の内容 | 節 | 状態 | 台本 |
|---|---|---|---|---|
| M-23 | 呼べる条件は 登録簿にある・実装済み・never でない・read か allow-write | §2.4 | OK | ro-list-only-readCommands・err-not-allowed |
| M-24 | readCommands の 26 個 | §2.4 | OK（直した: sleep-for が未実装で 25 個だった） | ro-list-all-26-readCommands |
| M-25 | never の 4 個は書き換えを許しても呼べない | §2.4 | OK | rw-excludes-never・never-direct-* |
| M-26 | `remote-allow-write`（boolean・nil）は呼ぶたびに判定 | §2.4 | OK | allow-write-off-immediately・write-allowed-insert |
| M-27 | `remote-enabled`（boolean・t）は起動時だけ。後から変えても開閉は変わらない | §2.1・§2.4 | OK（起動時の判定: 既定で開く・init.js の nil で開かない）。後から変えても開閉が変わらないことは未確認 | remote-enabled-default-t |
| M-28 | `sleep-for` は主スレッドを止めずに待って返す | §2.5 | OK（口。本体〈call-command 経由〉も 1 秒待って返る＝K-MCP-2） | sleep-for-nonblocking-order |
| M-29 | 秒は 0〜10 に丸め、省略・整数でない値は 1 | §2.5 | OK（-5・99・省略）。整数でない秒は未確認 | sleep-for-clamp-low／default-1s／clamp-10s |

## nem-mcp（§3）

| 番号 | 必須の内容 | 節 | 状態 | 台本 |
|---|---|---|---|---|
| M-30 | stdio で 1 行 1 メッセージ。通知には答えず、読めない行は飛ばす。stdin が閉じたら終わる | §3.1 | OK | notification-and-garbage-ignored+ping・mcp-exits-on-stdin-eof |
| M-31 | initialize・ping・tools/list・tools/call。ほかは -32601 `Method not found: <method>` | §3.1 | OK | method-not-found |
| M-32 | 口へは要求ごとに新しくつなぐ | §3.1 | OK（同じ nem-mcp が nem の起動の前後で使えることで間接に） | later-start-usable |
| M-33 | `protocolVersion` はそのまま返す（無ければ 2025-06-18） | §3.2 | OK | init-version-echo・init-version-default |
| M-34 | `serverInfo.name` は `nem`。`capabilities.tools.listChanged` は false。resources・prompts は出さない | §3.2 | OK | init-serverInfo・init-capabilities |
| M-35 | instructions は同じ英文で `on Windows` | §3.2・§6.4 | OK | init-instructions-windows |
| M-36 | tools/list は宣言を name・description・inputSchema に写す。ページ分けしない | §3.3 | OK | mcp-tool-shape・tools-list-no-cursor |
| M-37 | 口につなげないとき tools/list は -32000「nem が起動していないか、外からの口が閉じています（<path>）」 | §3.3・§3.7 | OK | down-tools-list-32000 |
| M-38 | ツール名の変換（`+`→plus・英数と `_` `-` はそのまま・ほかは `_`・64 文字）と逆変換（表は tools/list のたびに作り直し、無ければそのまま） | §3.4 | OK | name-convert-*・name-reverse-*・call-by-raw-name-without-list |
| M-39 | tools/call の誤りは `isError: true` の結果で返す | §3.5 | OK | text-command-error-isError・text-undefined-isError |
| M-40 | 本文の作り方（文字列・null は ok・配列とオブジェクトは鍵を整列・数と真偽はその文字） | §3.5 | OK | text-* |
| M-41 | つなげない／応答が無いときの本文 | §3.5 | OK（60 秒の受信の待ち時間〈推奨〉は未確認） | down-tools-call-isError・no-reply-text |
| M-42 | 許可の判定は nem の側で毎回。nem-mcp は判定しない | §3.6 | OK | stale-list-refused-by-nem |
| M-43 | nem が起動していなくても initialize・ping は答え、後から起動すれば使える | §3.7 | OK | init-*・later-start-usable |

## Windows の固有（§6）

| 番号 | 内容 | 節 | 状態 | 台本 |
|---|---|---|---|---|
| M-44 | `NEM_SOCKET` が `\\.\pipe\` で始まれば名前付きパイプ | §6.3 | OK（本人と SYSTEM だけの ACL・同じ名前が先にあれば開かない・つなぐ側は持ち主を確かめる。画面の外の窓と nem-mcp で確かめた。別のユーザーが先に作る場合は未確認） | — |
| M-45 | Claude Code への登録（下の手順） | §4・§6.4 | 未確認（利用者の設定は書き換えないので実行していない） | — |

## Claude Code への登録（利用者が自分で実行する）

起動版の nem-next を Claude Code から操作する場合の 1 例（PowerShell）:

```powershell
claude mcp add nem-next -- S:\work\develop\nem.win\out\next\nem-mcp.exe
```

- この形はいまのプロジェクトだけの登録。どのプロジェクトでも使うなら `claude mcp add -s user nem-next -- …`。
- 入れた版（`~/.local/bin`）なら `claude mcp add nem -- "$env:USERPROFILE\.local\bin\nem-mcp.exe"`。
- nem-next と入れてある nem は同じ口（`%USERPROFILE%\.nem\nem.sock`）を使う。先に起動した方が受ける（K-AI-3）。すでに `nem` を登録してあれば、そのままでも口を受けている方につながる。
- 分けて使うなら、nem-next を環境変数 `NEM_SOCKET` を付けて起動し、登録にも同じ値を付ける: `claude mcp add nem-next -e NEM_SOCKET=C:\Users\<名前>\.nem\next.sock -- …`
- 既定は読むだけ。書き換えも許すなら nem で `M-x set-option remote-allow-write t`。一覧は Claude Code が取り直すまで古いまま（§3.6）。
