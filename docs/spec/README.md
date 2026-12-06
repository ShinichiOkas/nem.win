# nem 共通仕様

共通仕様の版: **0.1.1**（正は [`VERSION`](VERSION)・`nem.specVersion` が返す値） ／ 登録簿の形式: `nem-registry/1` ／ 正: この `docs/spec/`（機械出力 `generated/` と台本 `conformance/` を含む）

## 目的

nem は「ネイティブの Emacs 系エディタ」である。OS ごとにネイティブの実装を持つ（2026-11-29 利用者）。

- 各実装は**移植ではなくネイティブ実装**である。描画・入力・OS 連携は各 OS のやり方で作る。
- 一方で、**利用者・package（JS で書くもの）・外のエージェントから見える面はできる限り揃える**。揃っていれば、次のものがどの実装でもそのまま通じる。
  - 指の覚えたキー
  - 状態の置き場の設定と user package（init.js）
  - AI の組（preset）
  - MCP につないだエージェントの使い方
- この仕様は「揃えるもの」を名前・形・振る舞いの水準で定める。読み手は実装者（人と AI エージェント）である。どの実装のソースも読まずに同じ振る舞いを作れることを目標に書く。
- **この仕様は OS ニュートラルである。** OS 名・OS の API・実装のソースへの参照は書かない。

## 置き場

| 何 | どこ |
|---|---|
| 共通仕様（OS ニュートラル） | `docs/spec/`（この文書群）・`docs/architecture.md`・`docs/design-principles.md`。1 か所だけ |
| OS の差分 | 各実装の `docs/osdepend/<章>.md`。その実装の OS の差分だけ |
| 実装メモ（根拠のソース・実装の現状） | 各実装の文書（仕様ではない記述の置き場） |

## 規範の強さ

| 印 | 意味 |
|---|---|
| **必須** | 揃えないと互換が壊れる。名前・引数・型・既定値・戻り値の形・ファイル形式・手順（プロトコル）・キー割り当て |
| **推奨** | 揃えるのが望ましい。表示の細部（空白の量・強調）・速さの目標 |
| **参考** | 実装の作りの説明。外から見えない内部の数（端末の再描画の依頼の回数・色付けの範囲など）。揃えなくてよい |
| **固有** | OS ごと・実装ごとに違ってよい。章ごとに満たすべき条件だけを書き、具体は各実装の osdepend（platform.md にまとめる） |

**文言の扱い**（全章共通）: 台本に入る文言——コマンドの戻り値の文字列（`ok: …` など）・`buffer-lines`／`search-lines` の書式・`describe-command` の文・`*grep*`／`*compilation*`／`*AI*` の見出しと終わりの行・エコーの文言（誤りの文言を含む）——は**必須**（一字一句そろえる）。AI や外のエージェントが読む面だからである。それ以外の doc・説明・プロンプトの言い回しは比べない（commands.md §0・conformance.md §2・features.md §0 に同じ文）。

**既知の問題**: 章の中で「バグ（直す予定・まねしない）」と書いたものは、現状の振る舞いを仕様にしない。実装は正しい振る舞いで作る。

仕様と実装が食い違ったら、どちらが正しいかを決め、仕様か実装を直す（片方だけ変えない）。根拠のソースの対応は各実装の実装メモに置く。

## 仕様の範囲

共通仕様は次の 5 つでできている。どれも全実装が揃える対象（**必須**）。

| もの | 中身 |
|---|---|
| `docs/spec/`（この文書群） | 版番号 `VERSION`・各章・機械出力 `generated/`・振る舞いの台本 `conformance/*.json` |
| `docs/architecture.md` | アーキテクチャの決定 AD-1〜AD-6（コマンドの面・マクロと AI のツール・MCP・端末・コアと JS の境界・AI の三つの道） |
| `docs/design-principles.md` | 設計思想（大原則と AD の原文の引用・判定の質問） |
| `docs/survival.md` | 基本の操作（GNU Emacs Survival Card v31）の対応と、保留の一覧 |
| **同梱の JS `Resources/scripts/*.js`** | 共有物。全実装は**このファイルをそのまま読む**（書き写さない。OS で違う中身は `nem.platform` の分岐としてこのファイルの中に置く）。言語モード・プロジェクトの種類・AI の組・grep の既定を宣言する。どれがコアの宣言でどれが JS の宣言かは options-modes.md §7 |

## 章

| 章 | 内容 |
|---|---|
| [concepts.md](concepts.md) | データモデル: バッファ・位置の単位・mark と領域・kill ring・取り消し・窓・フレーム・ミニバッファ・レジスタ・前置引数 |
| [commands.md](commands.md) | コマンドの仕組み（AD-1・AD-2）: 宣言・値の型・引数の検査・call と run・マクロの記録・主なコマンドの戻り値 |
| [ad1-commands.md](ad1-commands.md) | 操作はすべて名前付きコマンド、キーは割り当てにすぎない（AD-1・AD-2 の適合） |
| [keys.md](keys.md) | キーの書き方・OS のキーから名前への変換・キーマップの引き順・端末のキー・IME の制御 |
| [options-modes.md](options-modes.md) | 設定項目・customize・メジャー/マイナーモード・フック・色付け・顔 |
| [js-api.md](js-api.md) | JavaScript の API（グローバル `nem`）・読み込み順・同梱の JS |
| [generate.md](generate.md) | `nem.generate`: JS から LLM を 1 回呼ぶ |
| [packages.md](packages.md) | ユーザーの JS の置き場・パッケージ・機能の版 |
| [external-tools.md](external-tools.md) | 外部ツールの状態の画面と、依存が足りないときの失敗の表示 |
| [remote-mcp.md](remote-mcp.md) | 外部操作の口（AD-3）: 通信路の手順・許可・nem-mcp・ツール名の変換 |
| [ai.md](ai.md) | LLM の提供元・API キー・M-x ai のエージェント・AI の組（preset）・AD-6 |
| [terminal.md](terminal.md) | バッファの中の端末（AD-4）: 制御列・キー・マウス・画面の写し方 |
| [display.md](display.md) | 画面: 桁（全角は 2）・折り返しと横スクロール・上下の移動・行番号・表の桁揃え |
| [files-state.md](files-state.md) | 状態の置き場の中身と JSON の形・文字コードと改行・起動の口・インストール |
| [cli.md](cli.md) | 起動の引数（コマンドライン）: オプションの構文・`--help`・`--version`・誤りと終了コード・起動中の nem への取り次ぎ |
| [features.md](features.md) | 機能ごとの振る舞い: Dired・compile・grep・shell-command・マクロ・検索と置換・ヘルプ・customize ほか |
| [platform.md](platform.md) | 固有（実装が決める）の一覧と、揃えること（必須） |
| [conformance.md](conformance.md) | 揃っていることの確かめ方: 登録簿の突き合わせ（spec-diff）と振る舞いの台本 |
| [conformance-js-engine.md](conformance-js-engine.md) | 画面・JS エンジンの適合の台本（見た目の読み出しの口は不要） |
| [sync-spec.md](sync-spec.md) | 仕様書バージョン（[`VERSION`](VERSION)）ごとの同期記録と、各実装が追従すべき項目 |
| [generated/](generated/) | **機械出力**（実装の登録簿の出力）: コマンド・設定項目・モード・顔・フック・キー割り当ての表と registry.json |

OS の差分は各実装の `docs/osdepend/<章>.md` にある。

## 共通の核（一目で）

全実装が必ず揃えるもの。詳細は各章。

1. **操作はすべて名前付きコマンド**（AD-1）。キー・M-x・JS・外部の口・LLM のツールは、どれもコマンドを名前で呼ぶだけである。
   - コマンドの名前・引数（名前・型・既定値・必須）・戻り値の形は、`generated/registry.json` と一致させる。
   - 比べ方は `scripts/spec-diff.py`。
2. **キーボードマクロと AI のツールは同じコマンドの集合**（AD-2）。マクロは `{name, args}` の列で記録する。既定値のままの引数は記録に入れない。
3. **コアと JS の境界は「何度も走るか」**（AD-5）。
   - コア: 一打ごと・描画ごとに走るもの、処理の本体、OS・秘密・プロセスに触れるもの。ネイティブで書く。
   - JS: 宣言（設定値・文法・キー割り当て・テーマ）と、たまにしか走らない処理（言語モード・プロジェクトの種類・AI の組）。
   - 境界はどの実装でも同じにする。同梱の JS（`Resources/scripts/*.js`）は仕様の一部で、**全実装が同じファイルを読む**（必須。「仕様の範囲」）。
4. **JS の API**（グローバル `nem`、別名 `ne`）は名前・引数・意味を揃える。JS エンジンは何でもよい（固有）。
5. **状態の置き場の形式**（init.js・custom.json・macros.json・compile-commands.json・history.json）を揃える。ある実装で作った設定を、別の実装へ写して使えるようにする。
6. **外部操作の口**（AD-3）。
   - 1 行 1 JSON の手順、既定は読むだけ、`remote-allow-write`、MCP のツール名の変換規則を揃える。
   - 通信路の種類は固有。ただし nem-mcp からの見つけ方は決めて揃える。
7. **AI**（AD-6）。三つの道は ① `M-x ai`（手軽・育てない）、② 外のエージェント＋MCP、③ 端末の中の CLI エージェント。
   - 提供元の名前・設定の名前・組（preset）の形・ツールの定義の作り方を揃える。
   - API キーは OS の資格情報の保管庫に置く（固有）。
8. **基本の操作は GNU Emacs Survival Card v31**（2026-11-29 利用者）。カードと違える点はどの実装でも同じにする。
   - C-h は後ろの 1 文字を消すまま、ヘルプは `<f1>`。
   - Mail は外す。
   - 正規表現は ICU 流。
   - 文字コードは UTF-8・CP932、改行は LF・CRLF。
   - 保留の一覧は docs/survival.md。
9. **UI ファースト・未実装は「未実装: 名前」と答える**。登録簿には載せる（`implemented: false`）。

## 揃えないもの（固有）

- 描画
- 窓の仕組み
- OS 連携（検索・共有・ランチャー・ドラッグ＆ドロップ・通知など）
- 資格情報の保管庫
- PTY（疑似端末）
- 既定のシェルとフォント
- インストーラ
- JS エンジン

一覧と、揃えること（必須）は [platform.md](platform.md)。具体は各実装の `docs/osdepend/platform.md`。

## 仕様の更新の約束

- コマンド・設定項目・モード・キーを変えたら、実装の道具で `generated/` を作り直してコミットする。
  - 生成物は手で直さない。
  - 差分がそのまま全実装への変更通知になる。
- 振る舞いや仕様を変えたら、該当の章を直し、実装間へ同期する区切りで `docs/spec/VERSION` を上げ、[`sync-spec.md`](sync-spec.md) に差分と各実装が追うことを記述する。
  - 共通仕様の版は **`大.小.改訂`**（正は `docs/spec/VERSION`、1 行・LF）。`大.小` は大きな区切り（いまは `0.1`）、`改訂` は `docs/spec/*` を同期する単位の改訂ごとに 1 つ上げる（`大.小` が上がったら 0 に戻す）。
  - 各実装は、自分が準拠している仕様の版を `nem.specVersion`・`M-x version`（`(spec <仕様の版>, ...)`）・`nem-mcp` の `serverInfo.version`・`registry.json`（`specVersion`）に出す。
  - 変更は下の「変更の記録」にもその版で 1 行足す（過去の行の `1` は旧「文書の版」の履歴）。
- ある実装が先に良い形を見つけたら、仕様に提案して全実装を直す（片方だけを変えない）。
- 仕様に OS 名・OS の API・実装のソースへの参照を書かない。OS の差分は osdepend、実装メモは各実装の文書へ。

## 変更の記録

過去の行は履歴である。実装名・OS 名・ソースの参照は中立の言い方に直してある。

| 日付 | 版 | 内容 |
|---|---|---|
| 2026-11-29 | 1 | 初版。nem への改名後の状態を写した |
| 2026-11-29 | 1 | 不具合を直した: apply-patch の `---`／`+++` の行とずれ・構造化の grep（directory・時間切れ・件数）・正規表現のエスケープと大小・shell-command の `timedOut`・compile の出力の読み方・文字コードの名前の往復と BOM・revert-buffer の判定・list-buffers の RET／f・fill-paragraph の接頭辞（features.md・files-state.md） |
| 2026-11-29 | 1 | 章の食い違いを解消し、規範の強さを整えた: 仕様の範囲（architecture・survival・同梱の JS）を明記、文言の扱いを 1 つに（台本に入る文言は必須）、`returnType` と spec-diff の比較の広がり・台本の実行器の隔離と段 `remote`（台本 21 本）を conformance に、JSON の正規形と describe-command の文法を commands.md に、コアと同梱の JS の振り分け表を options-modes.md §7 に、未決の判断を各実装の osdepend に集めた。直した後の振る舞い（call-command の never・整数でない数・custom.json の型・grep.js・setFace・faces の順・revert-buffer・apply-patch の戻り値・describe-command・defineProjectType・kill-line の 0）を全章にそろえた |
| 2026-11-30 | 1 | AD-5 のとおり `siri` をコアから同梱の JS（ai-presets.js）へ移した。コアは汎用の `llm {provider?}` だけ。`siri` の引数の形が `args:object=null` に変わる（ai・commands・features・platform・js-api・options-modes・conformance） |
| 2026-11-30 | 1 | AD-5 を決める前からコアに残っていたものを同梱の JS へ移した。**実装が追うこと**: ① JS の API を 2 つ足す `nem.setModeSyntax`・`nem.setSurvivalCard`（js-api §3.6） ② 同梱のファイルが 6 つに（`survival-card.js` を追加。`<f1> t` の中身はここ） ③ 設定項目 3 つを同梱の JS が宣言する `llm-instructions`・`llm-default-models`（ai-presets.js）・`compilation-error-regexp`（project-types.js）。コアはこの値を読み、指示・既定モデル・エラーの行の正規表現をコアに書かない ④ `compilation-mode`・`grep-mode` の色付けの規則は JS が宣言する。⑤ `compilation-mode`・`grep-mode` は同梱の JS を読む前にコアで登録しておく（js-api §7.7） ⑥ ollama と端末内の提供元以外でモデル名が空なら、HTTP を送らずに誤り。`M-x ai` は提供元を問わず始める前に同じ誤り（ai.md。文言もそこ）。足した宣言はファイルの末尾の別の即時関数なので、API が未対応の版でも前半の宣言は読める。キー割り当てと顔の既定の JS への移動は保留 |
| 2026-11-30 | 1 | grep の結果の行の読み方を compile 用の設定から分けた。**実装が追うこと**: ① 同梱の `grep.js` が設定項目 `grep-result-regexp` を宣言する。コアは `grep-mode`（とその子）のバッファをこれで、ほかを `compilation-error-regexp` で読む ② 利用者の正規表現で組が足りない・当たらないときも落ちない（組 3 は任意）。既定の読み方そのものは変えていない |
| 2026-11-30 | 1 | OS に標準の grep が無い場合を明記した。道具（`grep-command`）と出力の読み方（`grep-result-regexp`）は 1 組で扱い、どちらも設定項目にする。既定値は OS ごとでよい（features §3 の頭） |
| 2026-12-01 | 1 | 画面の章 display.md を新しく書いた（テキストエディタの範囲で、端末でできる程度の表示と、長い行の折り返し・横スクロール、行番号）。**実装が追うこと**: ① 字は桁のマス目に置く（全角 2 桁。幅の規則は display.md §1） ② 折り返し（既定）と横スクロール: 設定項目 `truncate-lines`、`toggle-truncate-lines`（`C-x x t`）、`scroll-left`（`C-x <`）・`scroll-right`（`C-x >`） ③ **`next-line`・`previous-line` の振る舞いが変わる**: 折り返しの表示では画面の行で動き（`line-move-visual`、既定 true）、保つ桁は表示の桁。`scroll-up-command` 系の `lines` も表示行 ④ 行番号: `display-line-numbers`（既定 false）・`display-line-numbers-mode`。fundamental-mode の層の基本の機能 ⑤ 表の桁揃え: 文法の宣言の鍵 `alignTables`、同梱の `markdown.js` が true にする ⑥ 顔 `bold-italic` と `markdown.js` の `***` の規則 ⑦ 画面の無い環境の窓は本文 80 桁 × 20 行。台本 22-display を足した。名前は GNU Emacs に従う（commands.md §10） |
| 2026-12-01 | 1 | 不具合を直した。**実装が追うこと**: ① 起動用のコマンドで起こしたとき、`*scratch*` のディレクトリはコマンドを打ったディレクトリ（concepts.md §2.8・files-state.md §4.2） ② 端末へ基の文字 `<`・`M-<` を送れる（terminal.md §7.2） ③ 罫線 U+2500〜257F は全部の字を線で引く（display.md §11） ④ Markdown のプレビュー: 詰めたリストと入れ子・脚注の定義・GitHub の注記・参照の形のリンク・`\` のエスケープ・表の中の `\|`（共有の markdown.js）、**同じ文書の中へのリンクはプレビューの中で移る**（表示側の仕事。features.md §18） |
| 2026-12-02 | 1 | C 系の字下げの不具合を直し、共有の `c-family.js` の字下げを書き直した（引数を分けた後の行がずれたまま・コメントの中の `{`・波括弧の無い `if`・続きの行・`switch` の `case`。規則は options-modes.md §4.2）。**実装が追うこと**: ① `defineMajorMode` の新しい鍵 **`electricWhen`**（1 文字 → 正規表現。打った後の行が合うときだけ字下げ。options-modes.md §2.9・§4.1） ② 字下げの関数は `nem.bufferString()` で全文を読む ③ 台本 `conformance/23-indent.json` を通す |
| 2026-12-02 | 1 | 版の表記 `nem 大版.小版.修正番号 (commit, 日時)` と、修正番号は実行ファイルを作り直して配るときだけ上げる（JS だけでは上げない）決まりを足した（features.md §22）。**実装が追うこと**: ① 版の表記 ② コマンド `version`（引数なし・`string`・remote は `write`・recordable）。文面の場所は実装が決める。台本 `conformance/24-version.json`（型だけを見る） |
| 2026-12-02 | 1 | isearch の連打を仕様の文に合わせて直した: 失敗した後の `C-s`／`C-r` は前の一致が残っていても回り込む・正規表現の後ろ向きの連打はいまの一致の頭から探す（features.md §9） |
| 2026-12-02 | 1 | 終了の確かめを揃えた（concepts.md §8）: ① 閉じる操作・メニューの終了・OS の終了の求めでは、問う前に isearch・query-replace・キーの読み取り・前置きを終える ② OS のログアウト・システム終了で未保存があれば止めて問う |
| 2026-12-02 | 1 | 読めない `custom.json` を上書きしないようにした（options-modes.md §1.6・files-state.md §1.3・§1.4）。起動の知らせの「読めなかったもの」に `custom.json` を並べ、保存は決まった文言の誤りにする。BOM は読み飛ばし、空白だけは空のオブジェクト |
| 2026-12-02 | 1 | プレビューのリンクで開く種類を絞った（features.md §18）: 開くのは `http`・`https`・`mailto` と実行されない種類のローカルのファイルだけ、相対の参照で返すのは画像と CSS だけ。頁の JS を止めるかは未決の提案（`javascript:` のリンクが頁を書き換えるのを確かめた）。基準の場所はプレビュー専用の仮のスキームのディレクトリにする（相対の画像が出るように） |
| 2026-12-02 | 1 | JS から LLM を 1 回呼ぶ `nem.generate(request)`（Promise）と `nem.cancelGenerate(tag)`、設定項目 `js-generate`（既定 t）、送信のエコーと `*Generate*` を足した（js-api.md §3.11・ai.md §5.6・generate.md）。台本 `25-js-generate`・`25b-js-generate-nokey` を足し、実行器に `setup.llm`（偽の提供元）・`setup.llmKeys`・段 `sleep` を足した（conformance.md §2）。**実装が追うこと**: ① 実行器に `setup.llm`・`setup.llmKeys`（資格情報の保管庫・環境変数・利用者の LLM の設定を読まない隔離を含む）を足し、この 2 本を通す ② 端末内の提供元が無い実装は、その提供元の指定を「使えません」で棄却する（固有） |
| 2026-12-02 | 1 | 同梱の JS に `doctor.js`（`M-x doctor`。`nem.generate` で LLM とチャット）と `tetris.js`（`M-x tetris`）を足した（js-api.md §5・§7.8・§7.9。登録簿にコマンド 18・設定項目 2・モード 2 が増える）。コアを直さずに動く。台本 `30-doctor` を足した。**実装が追うこと**: 実装側に同じ名前の写しがあれば、同梱の JS を取り込み直すときに消す |
| 2026-12-02 | 1 | パッケージを足した。① user package の置き場 `user-scripts-directory` と読み込みの順（既定値 → custom.json → built-in package → user package → init.js → コマンドラインのファイル。files-state.md §1.3）② `package-load-list`（custom.json だけが効く）③ パッケージのヘッダ（`Version`・`Package-Requires`・`Keywords`・`URL`・`Author`）と要求の判定・読まなかった物の知らせ ④ `nem.packages()`（`notes` つき）・`nem.features()`（12 の機能・全部 1.0）・`nem.specVersion`（`"0.1"`）（js-api.md §3.12） ⑤ 同梱の `packages.js` の `M-x list-packages`・コアの `describe-package`（`<f1> P`）⑥ 起動の引数 `-q`・`--no-init-file`（custom.json・user package・init.js を読まず、custom.json に書かない）。検証用に環境変数 `NEM_HOME`（状態の置き場）を足した。台本 `26-packages`（packages.md）。**実装が追うこと**: 台本 26-packages を通す |
| 2026-12-02 | 1 | **版の言葉の突き合わせ**: この README の先頭にあった「仕様の版: 1」は**この文書の版**（変更の記録の版の列）で「文書の版」と呼び直した。**共通仕様の版**（大.小。`nem.specVersion` と `Package-Requires` の `nem`・実行ファイルの版の大.小）とは別物。先頭に共通仕様の版を足した。共通仕様の版はいま **`0.1`**（どの実装の `nem.specVersion` もこの値を返す） |
| 2026-12-03 | 1 | **仕様を OS ニュートラルにした**: `docs/spec/` から OS 名・OS の API・実装のソースへの参照を除いた。platform.md は「固有（実装が決める）の一覧と、揃えること（必須）」に。OS の差分は各実装の `docs/osdepend/<章>.md`、実装メモは各実装の文書へ移した。節番号・見出し・必須／推奨／固有の区分・台本・`generated/` は変えない。新しい章 generate.md・packages.md・external-tools.md・conformance-js-engine.md・ad1-commands.md と `docs/design-principles.md` を目次に足した |
| 2026-12-03 | 1 | **キーの割り当てを宣言へ**（ad1-commands.md §5.5・S-92 の 8a）。`nem.defineKeymap(name, {parent?, keys})` を足し（関数 42 個）、`nem.bindKey` に第 3 引数 `{keymap?, when?}` を足した（機能 `command` 1.1）。同梱の JS に `bindings.js`（`global`・`minibuffer`・`terminal` の既定の割り当て。最初に読む。`nem.defineKeymap` が無い実装では何もしない）。登録簿の `keymaps` の行に任意の `when`。割り当ての内容は変えていない。**実装が追うこと**: `nem.defineKeymap`・`bindKey` の第 3 引数・`bindings.js` を最初に読む・コアのキーの表を消す。台本 26-packages の同梱の一覧（`bindings` が先頭に増える）と機能の版（`command` 1.1）は追従待ち |
| 2026-12-03 | 1 | **機能のモードのキーの割り当ても宣言へ**（ad1-commands.md §5.5 の 3）。`special-mode`・`customize-mode`・`dired-mode`・`buffer-menu-mode`・`compilation-mode` のキー 37 件を `bindings.js` の `nem.defineKeymap("<モード名>", …)` に置く。**キーマップの名前がメジャーモードの名前のときは、そのモードのキーマップに足す**（`nem.defineKeymap`・`nem.bindKey` の `keymap`。js-api.md §3.2。機能 `command` 1.1 の一部）。「コアのままでよいと判断: 機能のモードとそのキー」は根拠が過去の整理だけで AD-1・大原則に根拠が無いので改めた（処理の本体は名前付きコマンドでコア、キーの割り当ては JS の宣言。恒久の例外という種類は無い）。登録簿 `majorModes` の `keymap` の内容は変えていない。**実装が追うこと**: キーマップの名前がモードの名前のときにそのモードのキーマップを指す・コアの機能のモードのキーの表を消す・基線を空にする。他の実装が未追従の間は、`bindings.js` の宣言が余分なキーマップ名として見える（情報） |
| 2026-12-03 | 1 | **登録簿 generated/ を仕様の文のとおりに直した**（各実装の機械比較が見つけた古い所。実装の側ではなく仕様を直す）: ① `package-menu-refresh` を廃止（packages.md §6.2。一覧の読み直しは `revert-buffer`。`package-menu-mode` のキーは `RET`・`?`・`r` と予約の `i`・`d`・`x`・`U`。`g`・`q` は親の `special-mode` から受け継ぐ） ② 予約の `package-menu-mark-install`・`-mark-delete`・`-mark-upgrades`・`package-menu-execute` を `implemented: false`・引数なし・マクロに記録しない に ③ コマンド `customize-external-tools`（external-tools.md §5）・`package-user-directory`（packages.md §6.2）・`global-set-key`・`local-set-key`（keys.md §4.1）を登録簿に足した。実装が追うこと: 各実装は自分の登録簿を再生成して差が無いことを確かめる |
| 2026-12-03 | 1 | **登録簿の hooks を決定として固定**: JS が定義したメジャー／マイナーモードの `<mode>-hook` も `generated/registry.json` の `hooks` に載せる（js-api §3.5。`doctor-mode-hook`・`package-menu-mode-hook`・`tetris-mode-hook` を戻した。hooks 26）。前の変更（5ac335c）で除いたのは誤り。実装が追うこと: モードを定義したとき `<mode>-hook` を宣言する |
| 2026-12-03 | 1 | **決定済みの 2 件**: 端末への貼り付け（2004 が on）は本文の `ESC [ 201 ~` を取り除いてから囲む（terminal.md §7.5）。場所の行の正規表現（`compilation-error-regexp`・`grep-result-regexp`）を広げた（features.md §2・§3。ボリューム名 `C:` と MSVC の `a.c(12,5):`。同梱の `project-types.js`・`grep.js`・生成物 registry.json・options.md を同じ文字列に直した）。**実装が追うこと**: 貼り付けの `201~` の除去・同梱の JS の取り込み（生成物は再生成） |
| 2026-12-03 | 1 | **顔の既定を宣言へ**（ad1-commands.md §5.5・S-92 の 8b。AD-5 の保留 E の解除）。同梱の JS に `faces.js`（顔の既定 32 件を `nem.setFace` で宣言。`bindings.js` の次に読む。js-api §7.12）。新しい API は無い: `nem.setFace` を同梱の JS の評価の中で呼ぶと「既定の宣言」になる。機能 `face` を **1.1**（小版。packages.md §4.4・conformance 26-packages の `nem.features()`）。`custom.json` の `@faces` は `faces.js` の直後に当てる（js-api §5）。顔の値・名前・名前の順は変えていない。**実装が追うこと**: ① `nem.features().face` を `"1.1"` にし、`faces.js` を同梱の置き場へ（Resources/modes）② 顔の既定をネイティブの表から外し、同梱の JS の `setFace` を「既定」として扱う（customize の `[既定]`・`r`・`@faces` の比べる相手）③ `@faces` を `faces.js` の直後に当てる ④ `faces.js` が読めなければ起動の誤り。追従前の実装では `faces.js` は何もしない（`face` が 1.1 未満なら戻る） |
| 2026-12-03 | 1 | **後ろ向きの正規表現を Emacs の `re-search-backward` に揃えた**（features §9・§12）: 一致の終わりがポイント以下のうち、頭が最も後ろのものを採る（以前は頭から重ならない一致を並べて頭がポイントより前の最後を採った）。`re-search-forward` は探し始めの位置の空の一致を飛ばさず採る。isearch の続けての検索は空の一致のとき向きへ 1 文字進め（後ろ向きは戻り）、始めた直後は進めない。マクロの記録（commands §9.3.1 の 3.）は、空の一致を重ねた検索を、空の一致の次の探し始めの前に `forward-char`・`backward-char` を挟んだ呼び出しの列にする。**実装が追うこと**: 上のとおり。台本 `36-search-regex-backward` |
| 2026-12-03 | 1 | **JS の引数の型違いは例外・isearch と query-replace の残りの決定・入力法・用語の統一**（実装と同時に決めた）: ① js-api §3.0 の「引数の型の変換」を「型違いは `TypeError`」に改めた（文言 `nem.<関数>: 引数 <名前> は <型> です（<値>）`。台本 `24-js-engine` を直した。**実装が追うこと**: 型違いの引数を変換せず例外にする。S-90 の項目 7） ② files-state §3.3: 外で書き換わったファイルの確かめを、バッファへのすべての変更の入口で働かせる（Emacs の `prepare_to_modify_buffer`） ③ ad1-commands §6.7・§7.4: `C-q` の 8 進は桁数に上限なし・`RET` だけ捨てる／`C-u M-y`（`isearch-yank-from-kill-ring`・`isearch-yank-pop`）／`C-u M-%`・`M-- M-%`（`query-replace` の `delimited`・`backward`）／文字の折り畳みは Emacs の `char-fold` の表／入力法（`toggle-input-method`〔`C-\`〕・`isearch-toggle-input-method`・`isearch-toggle-specified-input-method`〔`C-^`〕。nem の入力法は OS の入力ソース）／`M-s i` は nem に見えない範囲が無いので完全な動き／`query-replace` の `answers` に `e`・`r`・`w` を足し、引数 `edits` と新しいコマンド `query-replace-continue` で再生が元の操作と一致する ④ ad1-commands §5.5・§8.1: 宣言の写しは置かない（測定済み）・マウスの `rec` は `false`（決定） ⑤ 用語の統一（packages.md §1）を仕様の文・同梱の JS の文言まで進めた（「拡張」を JS の意味で使わない）。台本 `36-isearch-final`・`37-query-replace-macro` を足した。`generated/` に新しい 6 コマンドと割り当て 3 つ（`C-\`）を足した。**実装が追うこと**: 上の ①〜③ と、同梱の `bindings.js` の割り当て 3 件（`C-\`・isearch の `C-\`・`C-^`）が指すコマンドの実装 |
| 2026-12-03 | 1 | **後ろ向きの正規表現の探す頭は文字（書記素）の境目だけ**（features §12）: サロゲートペアの後半・結合文字などの途中から始まる一致は採らない（採ると頭が次の文字の頭に丸められ、ポイントの位置の空の一致になる）。**kmacro の繰り返しのキーは、引数なしか正の数のときだけ**（ad1-commands §5.1・commands §9.5・features §14）: `C-u 0 C-x e`・負の数では状態を作らず、「`(Type e to repeat macro)`」はエコーに文言が出ていれば出さない。**実装が追うこと**: 上のとおり。台本 `36-search-regex-backward`・`12-macros` の末尾 |
| 2026-12-03 | 1 | **全コマンドが台本から「確かめられる」（走るだけでは足りない）**（conformance.md §2）: ① 台本の段に **`check`**（段のすぐ後に、効果を読む call・readFile・remote を同じ段の中で `expect`・`error` と比べる配列）を足した。`keys`・`type`・`event`・`sleep` の効果は `check` で比べる ② `keys`・`type`・`event`・`sleep` の段に `expect` を書くのは FAIL（実行器が黙って無視しない）。`type`・`event`・`sleep` の `error` も同じ。`keys` の `error` は、キー列が読めないことを期待する段 ③ 「全コマンドが台本から走る」を「確かめられる」に改めた: 登録簿の実装済みの全コマンドが、`setup` の外の段（`expect`・`error`・`check` を持ち、合格した台本の段）で本体に入ること。落ちた台本のコマンドは確かめていない。戻り値が `null` だけのコマンドの `"expect": null` は何も比べないので確かめに数えない ④ 台本の `expect` を持たなかった段の多くを `check` へ直した（観測の段を直前の段にまとめた。意味は同じ）。**実装が追うこと**: 実行器が `check` を実行し、確かめたコマンドの名前を書き出す（実装メモは docs/impl の申し送り §4） |
| 2026-12-05 | 1 | **ファイル名補完のパス置換とホームを指す記号の補完を明記した**（concepts.md §9.2）: 入力の途中にパスの区切りに続いて絶対パスの始まりやホームを指す記号（直後が末尾またはパスの区切り）が現れたときはそこから後ろを有効な入力として扱い（Emacs の `substitute-in-file-name`）、有効な入力がホームを指す記号のみのときは「ホームを指す記号＋パスの区切り」を候補とする。`TAB` でパス置換が起きたときは共通の頭が元の入力より短くても置換後のパスでミニバッファを置き換える |
| 2026-12-05 | 1 | **`C-x 4` 系統（別の窓で開く・閉じる）を足した**（concepts.md §7.4・commands.md §11.2・`bindings.js`・`generated/`・台本 `61-other-window`）: `find-file-other-window`（`C-x 4 f`・`C-x 4 C-f`）・`find-file-read-only-other-window`（`C-x 4 r`）・`switch-to-buffer-other-window`（`C-x 4 b`）・`display-buffer`（`C-x 4 C-o`）・`dired-other-window`（`C-x 4 d`）・`kill-buffer-and-window`（`C-x 4 0`）の 6 コマンド・7 割り当て。**実装が追うこと**: 6 コマンドの実装と同梱 `bindings.js` の取り込み・台本 `61-other-window` の通過 |
| 2026-12-05 | 1 | **コーディングエージェント連携用の `auto-revert-buffer-mode` を足した**（files-state.md §3.7・`generated/`・台本 `62-auto-revert-buffer-mode`）: 読み取り専用（`read-only-mode`）かつ `text-mode` 派生（`text-mode`・`markdown-mode` 等）のファイルバッファで、ディスク上の更新を自動で読み直すマイナーモード（`lighter: "ARev"`・フック `auto-revert-buffer-mode-hook`）。**実装が追うこと**: マイナーモードと自動読み直しの実装・台本 `62-auto-revert-buffer-mode` の通過 |
| 2026-12-05 | 1 | **built-in package の置き場を `scripts` へ一本化**（packages.md §1・§2.1・S-79）: ソース・配布物の同梱 JS ディレクトリを `Resources/modes/` から `Resources/scripts/` に改名し、`modes` の名称を廃止した（`options-modes.md`・`js-api.md`・`features.md`・`platform.md`・`ai.md`・`generated/options.md`・`registry.json`）。各実装は配布物の `scripts` のみを読む |
| 2026-12-06 | 0.1.0 | **仕様書バージョン管理の基点（ベースライン）**（`docs/spec/VERSION`・`sync-spec.md`）: 2026-12-05 時点までの共通仕様を `0.1.0` として基点化（旧「文書の版: 1」を廃止し、`docs/spec/VERSION` の `大.小.改訂` に一本化） |
| 2026-12-06 | 0.1.1 | **バージョンに仕様書バージョンを含める新仕様**（`sync-spec.md`・features.md §22・packages.md §4/§6.2/§7・js-api.md §3.12・remote-mcp.md §3.2・conformance.md §1・台本 `24-version`・`26-packages`）: ① `nem.specVersion` を `大.小.改訂`（`"0.1.1"`、`docs/spec/VERSION` と一致）にする（`Package-Requires: nem 0.1` は後方互換） ② `M-x version` の版の表記を `nem <大版>.<小版>.<修正番号> (spec <仕様の版>, <commit>, <ビルドの日時（分まで）>)` にする ③ `nem-mcp` の `serverInfo.version` を `<大版>.<小版>.<修正番号>+spec.<仕様の版>` にする ④ `generated/registry.json` に `"specVersion"` を出力する。**実装が追うこと**: `sync-spec.md` 0.1.1 の ①〜⑥ と台本 `24-version`・`26-packages` の通過 |
| 2026-12-07 | 0.1.2（予定） | **起動の引数（コマンドライン）の章 `cli.md` を新設**（`cli.md`・`conformance/cli/*.json`・files-state.md §4.2 の参照・conformance.md §2 の参照・`sync-spec.md` の 0.1.2）: `--help`・`-h`／`--version`・`-V`（出力の文と出力先・終了コード 0）・不明なオプションと値の誤り（標準エラーに 1 行・終了コード 2）・`-q`・`-l`/`--load`・`-f`/`--funcall`・`--eval`/`--execute`・`--chdir`/`--cwd`・`+N[:M]`・`--`。オプションは AD-1 のコマンド（`load-file`・`call`・`eval-expression`・`find-file`）への口で、起動中の nem へ並べた順に取り次ぐ（`nemac://` に載せない）。`nem-mcp`・`nem-agent` も `--help`・`--version` を受ける。**実装が追うこと**: sync-spec.md の 0.1.2。版（`docs/spec/VERSION`）は実装が追従するときに 0.1.2 へ上げる |
