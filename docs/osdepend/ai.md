# ai.md の Windows 差分

この文書は nem.win（Windows）だけの差分を書く。共通仕様は `docs/spec/ai.md`。節番号はそちらに合わせる。決定の本体は [decisions.md](../decisions.md)（W-*）。

## 状態の置き場

- 状態の置き場は `%USERPROFILE%\.nem`。`init.js`・`custom.json` などはここに置く（ai.md §6.1・§7）。

## §1.4 提供元 `apple`（端末内モデル）

- 端末内モデルの相当（Windows の端末内 AI の API。Phi Silica など）が使える環境なら、提供元 `apple` の位置に置く。提供元の名前を `apple` のままにするか、Windows 用の名前を足すかは未決 W-18（decisions.md。仮: 提供元 `local-os` を両版に足し、mac では `apple` の別名にする）。使えなければ、使えない理由を共通仕様の形の誤りで返す。**2026-12-03 に実装した最小の形（S-14）**: 提供元の名前 `local-os` を、引数（`llm {provider}`・`ai {provider}`・`llm-select-provider {provider}`）と `llm.json` の `llm.provider` で `apple` の別名として受ける。選ぶと表示・補完・保存の名前は共通仕様の `apple` のまま（共通仕様 ai.md §1 の 6 つの名前を変えない）。Windows には端末内モデルの口が無いので、使うと `apple` と同じ誤り。共通仕様に別名を足すのは nem.mac の仕様の変更で、nem.win の pin が追いついてから（追跡表 S-14）。
- コマンド `siri` は同梱の JS（ai.md §4.1）なので両版に同じ名前で在る。
- 表示名（§4.1）は実装が決める。

## §2 API キーの保管（資格情報マネージャー）

### §2.1 探す順

1. 資格情報マネージャーの汎用資格情報（下の §2.3）。
2. （nem.mac の名前替えの引き継ぎは nem.win には不要）
3. 環境変数（共通仕様のとおり）。

### §2.3 資格情報マネージャー（固有・案）

資格情報マネージャー（Credential Manager）の汎用資格情報（`CRED_TYPE_GENERIC`）に置く。名前の規則は nem.mac と同じ形にする:

| nem.mac（キーチェーン） | nem.win（資格情報マネージャー・案） |
|---|---|
| サービス `app.nem.mac.llm` | `TargetName` = `app.nem.win.llm/<提供元>` |
| アカウント `<提供元>` | `UserName` = `<提供元>` |
| ラベル `nem LLM API key (<提供元>)` | `Comment` = 同じ文 |
| 値 | `CredentialBlob`（UTF-8）・`Persist = CRED_PERSIST_LOCAL_MACHINE` |

- **必須**（共通仕様）: アカウント（`UserName`）が提供元の名前であること・探す順（保管庫 → 環境変数）・環境変数の名前。
- **推奨**: `TargetName` は `app.nem.win.llm/<提供元>`（nem.mac のサービス名に対応する。仕様の中の対象名はこれ 1 つに揃えた。platform.md §1・files-state.md §1.9 も同じ）。

### §4.5 の文言

- 結果の `キーチェーン` は `資格情報マネージャー` に読み替える。

## §3 設定（llm.*）の保管

- `HKEY_CURRENT_USER\Software\nem` の下に、共通仕様と**同じ名前**の文字列値（`llm.provider`・`llm.model.anthropic`・`llm.ollama.host` …）として置く。レジストリを避けるなら `%USERPROFILE%\.nem\llm.json`（`{"llm.provider": "anthropic", "llm.model.anthropic": "…"}`）でもよい。どちらでも鍵は置かない。

## §5.3 gemini のツールコール

- 未実装。nem.win で先に作るなら、同じ往復・同じ結果の文字列の規則で作り、nem.mac に知らせる（未決。W-20 の細かいもの）。

## §5.4 非同期のツールの書き込み先

- 非同期のツール（`grep`・`shell-command` の待ちなど）が終わったときに書き込む対象のバッファ: 呼んだ時点のバッファを目印で覚えてそこへ書く（W-17。仮）。直したのは never の名前を組のツールの一覧から外す前半（2026-11-30）。

## §6.2 同梱の組 default

- 指示の OS 名（`macOS`／`Windows`）は同梱の JS が実行環境に応じて入れる（nem.mac の `Resources/modes/ai-presets.js` を書き換えない）。

## §7 nem-agent

- 実行ファイルは `nem-agent.exe`（置き先は `install.bat`・`build.ps1`。decisions.md「インストール」）。同じ名前・同じ引数。
- 例: `nem-agent C:\work\demo "hello.js を作って load-file で読み込んで" anthropic`。
- API キーと `llm.*` の設定は nem.exe と同じところ（資格情報マネージャー・`HKEY_CURRENT_USER\Software\nem`）を読む。
- 時間切れでも終了コード 0 のまま。自動化で区別したい（未決。W-20 の細かいもの）。

## 未決（ai.md §8 の関連）

- **単発（M-x llm）と ai の anthropic の要求が違う**: 単発だけ `anthropic-beta`・`fallbacks` を付ける。揃えるかは未決（W-20 の細かいもの）。
