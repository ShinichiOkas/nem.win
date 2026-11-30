# 外部操作の口と残りの章（remote-mcp.md・platform.md・conformance.md・README.md）の監査（役「口の監査」2026-12-01）

仕様は `external/nem.mac/docs/spec/`（0bd73ac）。Mac の側の確かめは `Sources/NemCore/RemoteServer.swift`・`Sources/nem-mcp/main.swift`・`Sources/nem-spec/Conformance.swift`・`Sources/nem-selftest/main.swift` を読んで突き合わせた。

結果の書き方: **合格**／**直した**（この監査で直し、確かめた）／**残り**（違いや抜けがある）／**未確認**。根拠の「台本」は `external/nem.mac/docs/spec/conformance/`、「30」は `next/tests/remote/30-mac-selftest-remote.json`、「口」は `next/tests/remote/socket-check.ps1`、M-xx は `docs/mcp-checklist.md`（別の役の確かめ。流し直していない行はそう読む）。

確かめはどれも、NEM_HOME・USERPROFILE・LOCALAPPDATA を一時フォルダに向け、窓なしか画面の外の窓で行った。外のコマンドは走らせていない（機能の確かめは偽の子）。クラウドの LLM は呼んでいない。`claude mcp add` は実行していない。

## remote-mcp.md

| 番号 | 節 | 必須の内容 | 結果 | 根拠 |
|---|---|---|---|---|
| R-01 | §1 | nem が MCP のサーバー側 | 合格 | M-01 |
| R-02 | §1 | ツールはコマンドそのもの。宣言はコマンドの宣言から作る | 合格 | M-02 |
| R-03 | §2.1 | 既定の場所 `%USERPROFILE%\.nem\nem.sock`（固有の読み替え） | 合格 | M-03 |
| R-04 | §2.1 | `NEM_SOCKET` で上書き（本体・nem-mcp） | 合格 | M-04・口 |
| R-05 | §2.1 | 本人以外はつなげない | 合格 | 口（口のファイルの ACL は本人と SYSTEM だけ）・M-05。別のユーザーからつなぐ試しはしていない |
| R-06 | §2.1 | 生きている口は奪わず「ほかの nem が <path> で受けています」。残骸は消す | 合格 | 口（2 つ目の起動。先の nem は受け続ける）・残骸は M-06 |
| R-07 | §2.1 | 開けないときは起動を続け「外からの口を開けません: <理由>」。長いパスの文言 | 合格 | 口・M-09 |
| R-08 | §2.1 | `NEM_SOCKET` があれば `remote-enabled` に関係なく開く。無ければ `remote-enabled` が t のとき。init.js の後に判定 | 合格 | M-07・M-08 |
| R-09 | §2.1 | 撮影の起動は `NEM_SOCKET` を与えたときだけ開く | 合格 | コード（RemoteCommands.cpp openSocket） |
| R-10 | §2.1 | `remote-enabled` を後から変えても開閉は変わらない | 合格 | 口（M-27 の未確認だった分） |
| R-11 | §2.1 | 終了でファイルを消す | 合格 | 口・M-10 |
| R-12 | §1・ai.md §7 | nem-agent・台本の実行器・登録簿の出力は口を開かない | 直した | `NEM_SOCKET` があると開いていた。口（登録簿の出力・nem-agent。nem-agent は知らない提供元で始める前に止め、LLM も資格情報も使わない） |
| R-13 | §2.2 | 1 行 1 JSON・LF・UTF-8 | 合格 | M-11 |
| R-14 | §2.2 | 一つの接続で複数の要求。順は同じとは限らず `id` で対応 | 合格 | M-12・口 |
| R-15 | §2.2 | 複数の接続は独立。実行は中核のスレッドで 1 件ずつ | 合格 | M-13・コード（runOnMain → Editor::post） |
| R-16 | §2.2 | 行の長さの上限なし（推奨） | 合格 | 口（17 MiB の 1 行） |
| R-17 | §2.2 | 相手が閉じたら片付け、ほかは使える | 合格 | 口（途中で切れた接続） |
| R-18 | §2.3 | `method:"tools"` は `command` より優先。`write` は今の値 | 合格 | M-15・台本 17（`sleep-for` と同時のときは nem.mac と同じく待つ側が先） |
| R-19 | §2.3 | 一覧は今呼べるコマンドの名前の昇順 | 合格 | M-16 |
| R-20 | §2.3 | 宣言の形（name・description・input_schema） | 合格 | M-17 |
| R-21 | §2.3 | `id` は任意の JSON 値をそのまま写す。無ければ null | 直した | 整数でない数（1.5、配列の中の 2.5）が null か目印の文字になっていた。30・口 |
| R-22 | §2.3 | `args` の省略・null は `{}`。応答の形。戻り値なしは null | 合格 | M-18・台本 17 |
| R-23 | §2.3 | 非対話。引数の検査は登録簿と同じ | 合格 | M-19・台本 06 |
| R-24 | §2.3 | 実行の後に描き直す | 合格 | コード（Core.cpp は入力・post のたびに写しを出す） |
| R-25 | §2.3 | 数は整数だけ（1.0 は 1）。違えば決まった文言 | 合格 | 30・台本 17・口（nem-mcp 経由も） |
| R-26 | §2.3 | `call-command` の中の名前にも許可 | 合格 | 30・口 |
| R-27 | §2.3 | 誤りの文言 | 合格 | 30（一字一句）・M-22 |
| R-28 | §2.4 | 呼べる条件の 4 つ | 合格 | M-23・30 |
| R-29 | §2.4 | readCommands の 26 個 | 合格 | M-24・spec-diff（remote.read） |
| R-30 | §2.4 | never は書き換えを許しても呼べない（`llm-set-api-key`・終了を含む） | 合格 | 30（直接と call-command）・spec-diff（remote.never） |
| R-31 | §2.4 | `remote-allow-write` は呼ぶたびに判定。`remote-enabled` と型・既定 | 合格 | M-26・spec-diff（options） |
| R-32 | 自己検査 | 読むコマンドの戻り値は returnType に合う | 合格 | 30（26 個を呼ぶ。状態で誤りになる terminal-screen は呼ばない・dired-list は誤りを確かめる） |
| R-33 | 自己検査 | 外から読むコマンドを呼んでも kill の結合と取り消しの単位を切らない | 合格 | 30 |
| R-34 | §2.5 | `sleep-for` は主スレッドを止めず、許可の判定を通さず返す | 合格 | M-28・コード |
| R-35 | §2.5 | 秒は 0〜10。省略・整数でない値は 1 | 合格 | 口（1.5・"3"・null。M-29 の未確認だった分）・M-29 |
| R-36 | §3.1 | stdio で 1 行 1 件。通知に答えず、読めない行は飛ばす。stdin が閉じたら終わる | 合格 | M-30・口 |
| R-37 | §3.1 | 4 メソッドだけ。ほかは -32601 | 合格 | M-31・口 |
| R-38 | §3.1 | 口へは要求ごとに接続。口へ送る id は 1 | 合格 | M-32・コード |
| R-39 | §3.1 | JSON-RPC の整数でない id もそのまま返す | 直した | 口 |
| R-40 | §3.2 | protocolVersion をそのまま・serverInfo.name は nem・listChanged false・resources/prompts なし・instructions は on Windows | 合格 | M-33〜M-35 |
| R-41 | §3.3 | tools/list の写し方・ページ分けなし・つなげないとき -32000 の文言 | 合格 | M-36・M-37 |
| R-42 | §3.4 | 名前の変換と逆変換。表は list のたびに作り直し、無ければそのまま | 合格 | M-38・口 |
| R-43 | §3.4 | 変換後の名前がぶつかれば後から来た方 | 合格 | 口 |
| R-44 | §3.5 | 誤りは `isError: true` の結果。本文の作り方 | 合格 | M-39・M-40・口 |
| R-45 | §3.5 | `arguments` の省略は `{}` | 合格 | 口 |
| R-46 | §3.5 | つなげない・応答なしの本文 | 合格 | M-41 |
| R-47 | §3.5 | 受信の待ち 60 秒（推奨） | 合格 | 口の `-Slow`（答えない偽の口。AF_UNIX。名前付きパイプはコードのみ） |
| R-48 | §3.6・§3.7 | 許可は nem の側で毎回。未起動でも initialize・ping は答え、後から起動すれば使える | 合格 | M-42・M-43 |
| R-49 | §4 | MCP のサーバー名 nem で登録（推奨） | 未確認 | 利用者の設定を書き換えるので実行していない（M-45） |
| R-50 | §6.3 | `\\.\pipe\` で始まれば名前付きパイプ。本体と nem-mcp が同じ規則。枠と許可は口の種類によらず同じ | 合格 | M-44（別の役が 04:51 の起動版で確かめた。流し直していない）。別のユーザーが先に同じ名前を作る場合は未確認 |
| R-51 | §6.4 | 検証用の事象のコマンドを作るなら同じ名前で never に | 合格 | 登録簿の nem.win だけのコマンドは 3 つ（customize-external-tools・global-set-key・local-set-key）で、検証用の物は無い |

## platform.md（§1 の「揃えること」・§2・§3）

| 番号 | 部品 | 結果 | 根拠 |
|---|---|---|---|
| P-01 | 中核を UI に依存させない | 合格 | CMakeLists（NemCore は NemText・NemBoundary と窓でない OS のライブラリだけ。プレビューの窓は別の部品） |
| P-02 | 等幅の格子・全角 2 桁・顔の意味 | 合格 | 台本 22・display-table 3/3・term-width 30/0・spec-diff（faces） |
| P-03 | 顔の名前・16 色番号・named の色名の集合 | 合格 | spec-diff（faces）。明暗の実際の色は `docs/appearance-parity.md` の持ち場 |
| P-04 | `font-family`・`font-size`（空は OS の既定） | 合格 | spec-diff（options）・コード（ShellRender.cpp。空は Cascadia Mono → Consolas、日本語は BIZ UDGothic） |
| P-05 | JS の API と意味・同梱の JS を同じファイルのまま | 合格 | 台本 18・spec-test 10/10。ビルドの出力の 6 本が submodule と 1 バイトも違わない |
| P-06 | キー名の文法と割り当て | 合格 | spec-diff（keymaps）・台本 19 |
| P-07 | Emacs のキーを OS より優先。CUA・メニューのアクセラレータなし。Alt+F4・Alt+Space は OS、F10 はメニュー | 合格 | コード（アクセラレータの表を持たない。ShellKeys.cpp）。実のキーボードは未確認 |
| P-08 | IME の 2 つの場面（keys §7） | 未確認 | 本物の IME で打っていない。章は `concepts-commands-keys.md` の監査の持ち場 |
| P-09 | kill・yank とクリップボード（CRLF で書き LF で読む） | 合格 | コード（ShellClipboard.cpp）・spec-test。OS のクリップボードは触らないので実物は未確認 |
| P-10 | `delete-by-moving-to-trash`（ごみ箱へ移せない物を黙って消さない） | 未確認 | コードは移せない時に止める（FileIO.cpp RecycleOnlySink）。ごみ箱の試験はしない決まり |
| P-11 | 秘密を `~/.nem` に書かない・提供元の名前・資格情報の名前 | 合格 | コード（Secrets.h）・`ai.md` の監査。本物の資格情報は未確認 |
| P-12 | LLM の設定の鍵の名前（llm.json） | 合格 | コード（LLM.h）・`ai.md` の監査 |
| P-13 | `~/.nem` のファイルの名前と形 | 合格 | state-test 60/60 |
| P-14 | 口の手順・許可・名前の変換 | 合格 | 上の表 |
| P-15 | 端末のコマンド・キー・写し方 | 未確認 | 端末の監査の持ち場 |
| P-16 | シェルの出力の行き先・タイムアウト・終了コード | 合格 | audit-features 14 本（偽の子）。本物のシェルは走らせない |
| P-17 | grep の `file:line:text`・`grep-command` と `grep-result-regexp` は 1 組 | 合格 | spec-diff（options。固有は grep-command の既定だけ）・audit-features |
| P-18 | `nem [+行] ファイル…`・無いファイルは新しいバッファ | 合格 | open-test 20/20 |
| P-19 | `nemac://open?path=&line=`（開くだけ） | 合格 | open-test。**UNC を確かめずに開く点は K-REMOTE-1（利用者の判断）** |
| P-20 | 根の install.bat・置き先の順・実行ファイルの名前 `nem`・`nem-mcp` | 残り | 試作の間は `nem-next.exe`・`nem-next-mcp.exe`（入れてある nem を置き換えないため）。切り替えの時に揃える。install.bat は別の役の持ち場 |
| P-21 | コアは素のツールチェーンだけでビルドできる | 合格 | この監査で next\build.ps1（Build Tools と CMake） |
| P-22 | `llm {provider:"apple"}` は理由つきの誤り。`siri` は在る | 合格 | `ai.md` の監査 |
| P-23 | OS 連携の対応表を持つ | 合格 | `docs/os-integration.md` |
| P-24 | 自己検査・振る舞いの台本を両版で通す | 合格 | 台本 22/22 |
| P-25 | §2 `~` はホーム（`%USERPROFILE%`） | 合格 | コード（FileIO.cpp expandTilde）・state-test（NEM_HOME が無ければ USERPROFILE\.nem） |
| P-26 | §3 新しいファイルは UTF-8・LF | 合格 | 30（readFile）・regress |
| P-27 | §3 既にあるファイルは文字コード・改行を保つ | 合格 | 台本 09・regress の保存のバイト一致 |
| P-28 | §4 未決（`docs/decisions.md` が推奨を仮に採る） | 直した | W-21 の知らせの文が無かった（口で確かめた）。ほかの W は各章の監査の持ち場 |

## conformance.md

| 番号 | 節 | 必須の内容 | 結果 | 根拠 |
|---|---|---|---|---|
| C-01 | §1 | 同じ形の registry.json を出す道具 | 直した | `implementation` が `nem.win-next` だった → `nem.win` |
| C-02 | §1 | 画面なし・同梱の JS の後。利用者の init.js を読まない | 直した | `--dump-registry` は利用者の init.js・custom.json・macros.json を読んでいた。口（種を置いて出し、入らないことを確かめる） |
| C-03 | §1 | spec-diff の必須の食い違いなし | 合格 | 0（固有の grep-command の既定を除く）。info は nem.win だけのコマンド 3 つ。未実装 0 |
| C-04 | §1 | 食い違えば終了コード 1 | 直した | conformance.ps1 は食い違っても 0 で終わっていた |
| C-05 | §1 | allow は理由つきの固有だけ | 合格 | spec-allow-win.json（1 件） |
| C-06 | §2 隔離 | 状態の置き場を与えない（読みも書きもしない） | 直した | macros.json・compile-commands.json は読み書きしうる作りだった（nem-agent も同じ）。実行器は台本ごとの空の NEM_HOME も使う |
| C-07 | §2 隔離 | クリップボードはメモリ上の物（空から） | 直した | 差し込んでいなかった（kill ring だけ） |
| C-08 | §2 隔離 | AI の鍵と OLLAMA_HOST の環境変数を消す | 合格 | コード（Conformance.cpp） |
| C-09 | §2 | 台本ごとに新しい中核・同梱の JS と AI のコマンド・一時ディレクトリの名前と cd・空の *scratch*・80 桁×20 行 | 合格 | 台本 22/22・コード |
| C-10 | §2 | setup.files（base64・UTF-8・サブディレクトリ） | 合格 | 台本 09 |
| C-11 | §2 | 段の type・keys・call・readFile | 合格 | 台本 22/22（type・keys の expect・error を見ないのは nem.mac と同じ） |
| C-12 | §2 | 段の remote（口の処理へ直接。応答を丸ごと比べる） | 直した | 要求の `{tmp}` を置き換えていなかった（nem.mac は置き換える）。小数を含む応答も比べられるようにした |
| C-13 | §2 | 判定（error・expect・null・returnType）・`{tmp}`・FAIL の形と終了コード | 合格 | 台本・コード |
| C-14 | §2 | いまの 22 本が全部通る | 合格 | 22/22 |
| C-15 | 冒頭 | CI で 2 つの段を回す | 残り | CI は無い（K-REMOTE-3）。手元の next\conformance.ps1 が両方を回す |

## README.md

| 番号 | 内容 | 結果 | 根拠 |
|---|---|---|---|
| D-01 | 仕様の範囲: 章・generated・台本・同梱の JS をそのまま読む | 合格 | submodule 0bd73ac・P-05・C-03・C-14 |
| D-02 | 文言の扱い（台本に入る文言は一字一句） | 合格 | 台本・30 の範囲。台本に無い文言は各章の監査の持ち場 |
| D-03 | 核 1・2: 操作はコマンド・マクロと AI は同じ集合 | 合格 | spec-diff・台本 12・20・`ai.md` の監査 |
| D-04 | 核 3・追うこと③: コアと JS の境界。指示・既定モデル・エラーの行の正規表現をコアに書かない | 直した | コアは埋め込んだ nem.mac の registry.json から全部の設定項目を宣言していて、llm-instructions・llm-default-models・compilation-error-regexp・grep-result-regexp の値がコアに入っていた（JS が後から上書き）。この 4 つはコアで宣言しないようにした（c-basic-offset と同じ）。spec-diff 0・台本 22/22・spec-test・audit-features で確かめた。custom.json にあるこの 4 つの値が起動の後に効き、save-options の後も残ることは 口 |
| D-05 | 核 4: `nem`／`ne` の API | 合格 | 台本 18・spec-test（jsapi・jsapi2） |
| D-06 | 核 5: `~/.nem` の形式 | 合格 | state-test |
| D-07 | 核 6: 口 | 合格 | 上の表 |
| D-08 | 核 7: AI の提供元・組・鍵の置き場 | 合格 | `ai.md` の監査（流し直していない） |
| D-09 | 核 8: Survival Card・C-h は DEL・ヘルプは `<f1>` | 合格 | spec-diff（keymaps）・台本 19。カードの全項目は `docs/survival-todo.md` の持ち場 |
| D-10 | 核 9: 未実装は「未実装: 名前」 | 合格 | 台本 13。いま未実装のコマンドは 0 |
| D-11 | 追うこと（AD-5）: `setModeSyntax`・`setSurvivalCard`・同梱 6 本・JS が宣言する設定 3 つ・compilation/grep-mode の登録と色 | 合格 | spec-test（bundled・highlight）・spec-diff・P-05 |
| D-12 | 追うこと: モデル名が空なら HTTP を送らず誤り | 合格 | コード（LLM.cpp・AiCommands.cpp）・`ai.md` の監査 |
| D-13 | 追うこと: grep-result-regexp・組が足りなくても落ちない | 合格 | audit-features（grep の結果の読み方）・コード（Compile.cpp parseLine は組の有無を見る。利用者の組の足りない正規表現は流していない） |
| D-14 | 追うこと（display）①〜⑦ | 合格 | 台本 22・display-table・spec-diff。見た目は画面の監査の持ち場 |

## 流した確かめ（2026-12-01 05:01〜05:32）

| 確かめ | 結果 | いつの版 |
|---|---|---|
| spec-diff（next\conformance.ps1） | 必須 0（固有を除く） | 最後の版（6561ccd を含む組） |
| 共通の台本 22 本 | 22/22 | 最後の版 |
| next\tests\remote（30。nem.mac の自己検査の口の部分を移した） | 1/1 | 最後の版 |
| next\tests\remote\socket-check.ps1 `-Slow`（窓なし・AF_UNIX・nem-mcp・nem-agent・60 秒の待ち） | 32/32（1 回の実行） | 05:29（最後の直しを含む） |
| next\spec-test.ps1（nem.mac の自己検査から移した分。pwsh で流す） | 10/10 | 最後の版 |
| next\regress.ps1 | 失敗 0 | 最後の版 |
| next\state-test.ps1 | 60/60 | a392aee の直しの組（05:23） |
| next\open-test.ps1 | 20/20 | d5bcf4f の直しの組（05:16） |
| next\audit-features.ps1（偽の子だけ） | 14 本・失敗 0 | d5bcf4f の直しの組（05:15） |
| next\tests\display-table の台本 3 本 | 3/3 | ad34d20 の直しの組（05:04） |
| next\tests\term-width（nem-term-test。lock.ps1 を通さず 1 回起こした単体の確かめ） | 30/0 | ad34d20 の直しの組（05:04） |

流していない物: 撮影の台本（display-shots・display-table の capture.ps1。目で見る物で画面の監査の持ち場）・fuzz.py・quit-check.ps1（仕様の章でなく W-29）・nem.mac の `Tests/ui/*.js`（conformance §3 の参考）。nem.mac の nem-selftest（826 件）のうち nem.win に移していない分は流せない（移したのは 30 と spec-tests）。
