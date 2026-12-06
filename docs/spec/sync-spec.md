# 仕様の同期記録（sync-spec）

この文書は、`docs/spec/*` 全体の仕様書バージョン（正は [`VERSION`](VERSION)）ごとの差分と、各実装が追従すべき項目をまとめる。実装間で `docs/spec/` を同期する際の基準であり、仕様書バージョンを 1 つ上げるたびに新しい節を追加する。

- 仕様書バージョンの形式: **`大.小.改訂`**（例 `0.1.1`）。同期の区切りで第 3 桁（改訂）を 1 つ上げ、`大.小` が上がったら改訂を 0 に戻す。
- 仕様書の正: `docs/spec/VERSION` と `docs/spec/` 配下の文書・機械出力 `generated/`・台本 `conformance/`。
- この文書は OS ニュートラルに保つ（OS 名・実装名・OS の API は書かない）。

---

## 0.1.2（予定。2026-12-07 に仕様を決定。版を上げるのは各実装が追従するとき）— 起動の引数（コマンドライン）の章 `cli.md`

### 背景と目的

`nem` には `--help`・`--version` などのコマンドラインオプションが無かった（`-q` と `+行` ファイルだけ）。利用者が最初に打つ引数と、起動中の nem へ渡す `-l`・`-f`・`--eval` を、共通仕様として 1 つの章（`cli.md`）に定めた。オプションは AD-1 のコマンドへの口とし、新しいコマンド・設定項目は足さない。

**版は 0.1.1 のまま**。`docs/spec/VERSION`・`nem.specVersion`・`M-x version`・`nem-mcp` の版・実装の版情報は、各実装の自己検査が互いの一致を見るので、実装が追従する commit で 0.1.2 へ同時に上げる（その commit が、この節を完了にする）。

### 新仕様の内容

| 項目 | 仕様 | 該当章 |
|---|---|---|
| 構文 | 完全一致の綴りだけ・短形は束ねない・値は `--名前=値` か次の引数・`--` 以降はすべてファイル・`-` 単独は不明・空の引数は無視 | cli.md §1 |
| オプション | `-h`/`--help`・`-V`/`--version`・`-q`/`--no-init-file`・`-l`/`--load FILE`・`-f`/`--funcall COMMAND`・`--eval JS`（別名 `--execute`）・`--chdir DIR`（別名 `--cwd`）・`+N`・`+N:M`・`--` | cli.md §2・§3 |
| `--help` | 固定の文（cli.md §4）を標準出力へ・終了コード 0。窓を作らず取り次がない | cli.md §4 |
| `--version` | 版の表記 1 行（features.md §22）を標準出力へ・終了コード 0。`version` コマンドの戻り値の先頭 `nem <版>` と同じ | cli.md §5 |
| 誤り | 標準エラーに 1 行（`nem: 不明なオプション: <引数>（nem --help で一覧）` ほか 3 種）・終了コード 2・左から出会った順（誤りが `--help` より先なら誤り） | cli.md §6 |
| 取り次ぎ | `-q` 以外は起動中の nem へ。要求の列（`find-file`・`load-file`・`call`・`eval-expression`）を**並べた順に**起動の最後（files-state.md §1.3 の 8）で実行。`nemac://` に載せない・本人だけの口・`remote-allow-write` に関係なく | cli.md §7 |
| 付属 | `nem-mcp`・`nem-agent` も `--help`・`--version`（`nem-mcp <serverInfo.version>` ほか） | cli.md §8 |
| 適合 | 台本 `conformance/cli/01-help`〜`04-attached`（引数・stdout・stderr・終了コードを比べる別の形。実行器は未対応） | cli.md §12 |

### 各実装が追うこと

1. 起動の引数の解析を cli.md §1〜§3 のとおりにする。**今の実装は `-` で始まる引数を黙って飛ばす**（不明なオプションは終了コード 2・標準エラーに 1 行にする。OS が付ける引数だけを osdepend に列挙して飛ばす）。`+N:M` を読む。
2. `--help`・`--version`・誤りを cli.md §4〜§6 のとおりに出す（窓を作る前に処理し、UTF-8・LF・端末の文字コードによらない）。窓を持つ実行ファイルが呼び出した端末へ出す方法は固有（`docs/osdepend/cli.md` に書く）。
3. `-l`・`-f`・`--eval`・`--chdir` を実装し、起動中の nem へ並べた順に取り次ぐ（口は固有。cli.md §7 の 4 の 3 条件）。
4. `nem-mcp`・`nem-agent` に `--help`・`--version` を足す。
5. `conformance/cli/*.json` の実行器を作り、台本を通す。
6. 全部そろったら `docs/spec/VERSION` を `0.1.2` にし、`nem.specVersion`・`M-x version`・`nem-mcp` の `serverInfo.version`・`registry.json` の `specVersion`・実装の版情報を揃える。

---

## 0.1.1（2026-12-06）— バージョン表記・API・MCP・登録簿に仕様書バージョンを含める

### 背景と目的

複数のネイティブ実装間で `docs/spec/*` を同期しながら開発する際、「動いている nem が `docs/spec/*` のどの版に基づいて実装されているか」をバージョンから一目で判別できるようにする。

### 新仕様の内容

| 項目 | 仕様 | 該当章 |
|---|---|---|
| 仕様書バージョンの正 | `docs/spec/VERSION`（1 行・LF、`大.小.改訂`）を正とする。同期ごとに第 3 桁を上げる（旧「文書の版: 1」を廃止して一本化） | README.md・sync-spec.md |
| `M-x version` の表記 | `nem <大版>.<小版>.<修正番号> (spec <仕様の版>, <commit>, <ビルドの日時（分まで）>)`（例: `nem 0.1.3 (spec 0.1.1, 9e8d507, 2026-12-06 13:30)`）。置き換え検知の同一判定にも仕様の版を含める | features.md §22 |
| `nem.specVersion` | `大.小.改訂`（`docs/spec/VERSION` の値、例 `"0.1.1"`）を返す。`Package-Requires: nem 0.1` のような 2 桁指定は欠けた桁を 0 とみなすため後方互換を保つ | js-api.md §3.12・packages.md §4.2・§4.5 |
| `nem-mcp` の `serverInfo.version` | `<大版>.<小版>.<修正番号>+spec.<仕様の版>`（例 `"0.1.3+spec.0.1.1"`） | remote-mcp.md §3.2・features.md §22 |
| `generated/registry.json` | トップレベルに `"specVersion": "<仕様の版>"` を出力する | conformance.md §1 |

### 各実装が追うこと

1. 実装が準拠している仕様書バージョンを `docs/spec/VERSION`（`0.1.1`）と揃える。
2. `M-x version` の表記の括弧内先頭に `spec <仕様の版>, ` を含め、実行物の版情報にも仕様の版を埋め込む（埋め込み方は固有）。仕様の版が無い旧版の実行物とも比較できることが望ましい。
3. `nem.specVersion` が `大.小.改訂`（`"0.1.1"`）を返すようにする。
4. `nem-mcp` の `initialize` 応答の `serverInfo.version` を `<大版>.<小版>.<修正番号>+spec.<仕様の版>` にする。
5. 登録簿生成ツールが `registry.json` に `"specVersion"` を出力するようにする。
6. 適合台本 `conformance/24-version.json`（`version` が `spec <nem.specVersion>, ` を含むこと）と `conformance/26-packages.json`（`nem.specVersion` が `"0.1.1"` であること）を通す。

---

## 0.1.0（2026-12-06）— 仕様書バージョン管理の基点（ベースライン）

- 2026-12-05 時点までの共通仕様（`README.md` の変更の記録 2026-11-29〜2026-12-05）を `0.1.0` の基点とする。
- この基点では `M-x version` に仕様書バージョンはまだ含まれず、`nem.specVersion` は `"0.1"`、`nem-mcp` の `serverInfo.version` は `<大版>.<小版>.<修正番号>` のみ。
