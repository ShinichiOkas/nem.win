# 仕様の同期記録（sync-spec）

この文書は、`docs/spec/*` 全体の仕様書バージョン（正は [`VERSION`](VERSION)）ごとの差分と、各実装が追従すべき項目をまとめる。実装間で `docs/spec/` を同期する際の基準であり、仕様書バージョンを 1 つ上げるたびに新しい節を追加する。

- 仕様書バージョンの形式: **`大.小.改訂`**（例 `0.1.1`）。同期の区切りで第 3 桁（改訂）を 1 つ上げ、`大.小` が上がったら改訂を 0 に戻す。
- 仕様書の正: `docs/spec/VERSION` と `docs/spec/` 配下の文書・機械出力 `generated/`・台本 `conformance/`。
- この文書は OS ニュートラルに保つ（OS 名・実装名・OS の API は書かない）。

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
