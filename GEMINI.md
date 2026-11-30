# nem.win — プロジェクトの指示

Windows 専用・ネイティブの Emacs 系エディタ。`../nem.mac`（macOS 版）と**同じコンセプト・同じ共通仕様**で作る。移植ではなくネイティブ実装（描画・入力・OS 連携は Windows のやり方）。外から見える面（コマンド・キー・JS API・`~/.nem`・外部操作の口・AI の組）は nem.mac の `docs/spec/` に揃える（2026-11-29 師匠。nem.mac の Skill `nem-win-shares-the-spec`）。

## プロジェクトのコア（絶対・2026-11-30 師匠。すべての W-* と作業の約束の上位）

師匠の言葉（原文）: 「何のためにネイティブ実装するかよく考えろ。最新のOSのパワーを余すところなく活用するためだ。そのためにレガシーや互換性、移植性といったものを完全に切り捨てるところにこのプロジェクトのコアがある。それを外す選択肢は一切許さん。」

- **ネイティブ実装の目的は、最新の Windows のパワーを余すところなく活用すること。** 技術の選択はすべてこの一点で判断する
- **レガシー・互換性・実装の移植性は完全に切り捨てる。** 対象は最新の Windows（x64）だけ。古い Windows への配慮・別のコンパイラやツールチェーンへの配慮・レガシーの API／ライブラリ／フォント／エンジンは持たない。「念のため」「動く環境を広げるため」の分岐は作らない
- **このコアを外す選択肢は一切無い。** AI が推奨・代案として出すことも許されない（2026-11-30 の逸脱: clang/mingw の代替経路・QuickJS-ng 同梱・JS サブセットの自前実装。いずれもコアに反し却下）
- コアに触れそうな判断（OS の版の下限・使う API の世代・エンジン・ツールチェーン）は、コアに照らして自明なら「最新・ネイティブ」の側を採り、どの判断に拠ったかを 1 行で報告する。自明でないときだけ師匠に推奨つき 1 行で聞く
- 共通仕様（nem.mac と揃える「外から見える面」。2026-11-29 師匠）はこのコアと別の層。揃えるのはコマンド・キー・JS API・`~/.nem`・口の手順であり、実装の作りは Windows 最新のやり方で作る

## ボトムライン（絶対・2026-11-30 師匠）: nem.mac と同じ仕様

師匠の言葉（原文）: 「アイコンもな、Macと同じ仕様。ともかくそれをまずボトムライとして徹底して。」

- **利用者に見える・使えるものは、すべて nem.mac と同じにする。** コマンドやキーだけでなく、機能・画面の見せ方・メニュー・アイコン・OS との連携まで含む。nem.mac にあるものが nem.win に無ければ、それは抜けであり、まず埋める。違えてよいのは上の「コア」（Windows のネイティブの作り方）と、利用者が決めた違いだけ
- **アーキテクチャも nem.mac と同じにし、崩さない**（師匠「アーキテクチャは崩すなよ？メジャーモードとマイナーモード、コアとJSの関係もきれいにMacと同じにするんだぞ？」）。`../nem.mac/docs/architecture.md` の AD-1〜AD-6 に従う。メジャーモード・マイナーモードの仕組みと、コアと JS の分担（AD-5: 一打・描画ごとに走るもの、処理の本体、OS・秘密・プロセスに触れるものはコア。宣言と、たまにしか走らない変化の多い処理＝言語モードなどは JS）を同じにする。早く出すために、JS が受け持つものをコアに書き込まない（逆も同じ）。役に頼むときもこの制約を書く
- **実装の出発点は共通仕様の章**（師匠「Mac側で同じ構造を守れるようにちゃんと仕様化したはずだ。仕様を守れ」）。作る前に `external/nem.mac/docs/spec/` の該当の章を読み、「必須」を書かれたとおりに作る。独自の設計をしない。役への依頼には章と節を指定する。仕様の確かめ方（`spec-diff.py` の必須の食い違い・台本 `conformance/*.json`）の赤は、固有と決めた物を除いて残さない（報告だけして放置しない）
- **合格の条件: Mac で作った JS は、見た目も含めて完全に同じに動く**（師匠「チェックの意味もかねて、Macで作ったJSは完璧に見た目も含めて同じに動作することを条件にする。JSは完全にコピーで完全に同じに動作するように作れ」）。JS は nem.mac のファイルを 1 バイトも変えずに使う（書き換え・パッチ・差し替えをしない。利用者が Mac で書いた拡張も同じ）。差が出たら直すのは nem.win の側。API の意味・呼ばれる順序・その結果の見た目のすべてが対象
- **順番: 大きい抜けを先に、動く形で全部そろえる（Done is better than perfect）。** 細かい確認・準正常系・性能は、そろえて利用者が使った後。確かめは、ビルドが通る・既存の selftest が通る・正常系を窓で 1 回見る、まで。細かい不具合は利用者が試して見つけたものを直す
- **進捗は nem.mac の大きい機能の単位で数える**（`docs/parity-plan.md`）。コマンドの件数やキーの件数を全体の進捗にしない。役に頼むときも、締め切りと最小の確認を依頼に書き、件数の決まらない追加を出さない
- **作るのを止める関門を作らない**（2026-12-01 師匠「一個を完璧にするよりまず全仕様をさっさと作り終わってくれないか？一日無駄にしたんだぞ」）。通らないものは `docs/known-issues.md` に 1 行足して、ほかを作る。止めて聞くのは、作り全体が成り立たないと分かった場合だけ。利用者に手で試してもらうのは、起動して使えるアプリができてから
## 正はどこか

- **共通仕様の正は nem.mac**（`../nem.mac/docs/spec/`・`docs/architecture.md` AD-1〜AD-6・`docs/survival.md`・同梱の JS `Resources/modes/*.js`）。nem.win はこれを読んで作る。食い違いがバグなら nem.mac を直す提案を出す（片方だけ変えない）
- 揃っていることの確かめは `generated/registry.json` との突き合わせ（`scripts/spec-diff.py`）と、台本 `conformance/*.json` を nem.win の実行器で通すこと（conformance.md）
- Windows 固有の決定は本リポジトリの `docs/decisions.md`（W-1〜W-30。platform.md §4 の番号を引き継ぐ）

## 方針（2026-11-30 師匠の決定）

- **Windows ネイティブのモダンな実装。過去のしがらみは完全に捨てる**（師匠「過去のしがらみは完全に捨てろ」「Windows Native のモダンな実装」）。**x64 のみ**（32 ビットは作らない。師匠「64ビットしかありえない」）。レガシーの API・ライブラリ・フォント・ツールチェーン（mingw・IMM32・MS Gothic など）は持たない
- **W-1: C++20 ＋ Win32 ＋ DirectWrite/Direct2D。ビルドは CMake ＋ MSVC（Visual Studio Build Tools だけ。IDE 不要）。コンパイラは MSVC のみ（clang・mingw などの代替経路は置かない）**。単一 exe・ランタイム配布なし（師匠「基本的に賛成」）
- **W-2: 拡張言語は JavaScript（標準の完全な JS。サブセット・JS 風の自前言語は作らない）。エンジンは Windows 標準の WebView2 ランタイム（Edge の V8。OS 側で更新され続ける）。同梱・自前の JS エンジンは置かない**（師匠「WebView2に決定しよう。もう決定で進め」）。JS を採る理由は、mac で OS 標準のエンジンがあり**メンテフリーで常に最新の実装が得られる**から（師匠「スクラッチで作ったらメンテが必要になって無駄なコストが発生する」）。QuickJS-ng（同梱・版を自分で追う）と自前実装（仕様の矮小化）は却下
- **W-3〜W-27 は platform.md §4 の推奨を仮採用し、完全決定とせず実装・測定して確定する**（師匠「あとは推奨通りですが、完全決定とせず実装、測定して確定してゆきましょう」）。確定したら `docs/decisions.md` の行を「仮」→「確定」に書き換え、根拠（測定値・実機の結果）を添える
- 軽快・軽量・快速が第一。**外部依存はゼロ**（OS 同梱の物だけを使う。外部ライブラリ・代替ツールチェーンは入れない）。技術の選択（言語・コンパイラ・エンジン・ライブラリ）を変える・広げるのは師匠にしか決められない判断。検証の都合で広げない（確かめられないなら「未確認」と書いて待つ）
- Windows ネイティブとして、OS とアプリの連携機能にはすべて対応する（エクスプローラーの「プログラムから開く」・ジャンプリスト・D&D・Windows の検索・共有・通知・明暗テーマ）。一覧と状態は `docs/os-integration.md`
- LLM API はネイティブ対応（Ollama・Anthropic・OpenAI・Gemini・Grok）。SDK は使わず WinHTTP で直接呼ぶ。API キーは資格情報マネージャー（CredWrite／CredRead）

## 構成（nem.mac を写す）

| 場所 | 役 | nem.mac の対応 |
|---|---|---|
| `src/NemCore/` | UI 非依存の中核（Buffer・Command 登録簿・Keymap・Options・Modes・Highlight・TerminalEmulator・RemoteServer）。**Win32 の窓・描画に依存させない** | `Sources/NemCore`（AppKit 非依存） |
| `src/NemWin/` | Win32 の窓・DirectWrite 描画・WM_KEYDOWN→キー名・TSF・クリップボード・ConPTY・資格情報 | AppKit 側 |
| `src/NemScript/` | WebView2（非表示・ICoreWebView2）の V8 への `nem.*`（別名 `ne.*`）の束ね。ホスト⇄V8 の往復はここで束ねる | `Sources/NemScript`（JavaScriptCore） |
| `src/nem-mcp/` | 標準入出力の MCP サーバー（nem の口へ取り次ぐ） | `Sources/nem-mcp` |
| `src/nem-selftest/` | 自己検査 | `Sources/nem-selftest` |
| `src/nem-spec/` | registry.json の出力と conformance の実行器 | `Sources/nem-spec` |
| `Resources/modes/` | **nem.mac の `Resources/modes/` を git submodule で取り込む**（W-9。手で写さない） | 同じファイル |
| `install.bat` / `build.ps1` | 環境と ビルド・配置（exe の置き先は ① `-InstallDir` ② `AGENT_INSTALL_DIR` ③ `%USERPROFILE%\.local\bin`） | `install.sh` |

## 作業の約束

- 作る順序は UI ファースト。窓・ミニバッファ・M-x が動く骨格を先に作り、中身が無いコマンドは `defineUnimplemented` で「未実装: 名前」と答えさせる（登録簿には `implemented: false` で載せる）
- 新しいファイルの既定は UTF-8・LF（Windows でも CRLF を既定にしない）。バッチだけ ASCII・CRLF（`.gitattributes`）。**`.ps1` だけは UTF-8 BOM 付き**（Windows PowerShell 5.1 が BOM 無しの日本語コメントを誤って読み構文エラーになるため。2026-11-30 骨格の役が確認）
- Emacs のキーを OS の標準キーより優先する。CUA（Ctrl+C／Ctrl+V）は持たない。Alt＝Meta。Alt+F4・Alt+Space は OS に残し、F10 はメニュー（W-15）
- 変更したら `nem-selftest` を通す。画面に関わる変更は `scripts/snapshot.ps1` で撮って確かめる
- 自動化・ビルドのスクリプトは PowerShell（`.ps1`）。bash は使わない
- 環境は `install.bat`（clone と pull の後はこれだけで整う。Build Tools・CMake・submodule の確認）
- `CLAUDE.md` と `GEMINI.md` は同じ内容に保つ
- 区切りごとに commit して `origin`（GitHub `ShinichiOkas/nem.win`）へ push する。作業の前に pull

## スプリントの現在地は作業ツリーごと

`.pair-agent/current/<鍵>-*.json`。鍵は `ホスト名 + git rev-parse --show-toplevel` の SHA-1 先頭 8 桁。
