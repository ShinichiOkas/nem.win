# 共通仕様（決定）: 操作はすべて名前付きコマンド、キーは割り当てにすぎない（AD-1・AD-2 の適合）

状態: **決定済み**。この文書は OS・実装言語・描画の仕組みによらない共通仕様で、`docs/spec/`（`keys.md`・`commands.md`・`concepts.md`・`features.md`・`conformance.md`・`js-api.md`）へ**そのまま取り込める**ように書いた。規範の語（必須・推奨・固有・現状・未実装・未決）は js-api.md の冒頭と同じ。**実装ごとの現状（逸脱の全数・場所・基線・段ごとの対象ファイル・追跡）は、各実装の実装メモに置き、この文書に書かない**。

## 0. 要約

- **決定**: エディタの操作は、利用者がどの口から起こしても、**登録簿の名前付きコマンドを呼ぶ**。キーは `keymaps` の割り当て（キー列 → コマンド名）にすぎず、キー名の比較で操作を行うコードを置かない。これは AD-1・AD-2 の再確認で、新しい方針ではない。
- **逸脱の型（分類は §4）**: 対話の状態（isearch・query-replace・y/n・前置引数・マクロの `e` の繰り返し）がキー名を直接比べて操作を行い、コマンドも keymaps も経ない。マウス・OS の事象・JS API の一部もコマンドを経ない。キーが速く動いても、登録簿・外の口・AI のツール・マクロの記録・割り当ての変更に出てこない。**この型の実装は、どの実装でも逸脱で、直す**。
- **是正の形（§5）**: 読み取りの状態を「**キーマップを持つ一時の状態**」に統一する。状態のキーマップは登録簿の `keymaps` に載り、各キーはコマンドを呼ぶ。割り当ての無いキーの扱いは状態ごとの規則で決める。**キーの割り当て（データ）は built-in の JS の宣言**にする（§5.5）。
- **再発防止（§3）**: 機械検査（規則 R1〜R7・登録簿の検査 R4）と、**基線**（場所と理由つき）と、検査自体の変異試験を、各実装が回帰の先頭から走らせる。
- **段階（§9）**: 宣言の土台（8a）→ 段 1 isearch（共通の枠）→ 段 2 query-replace ほか → 段 3 読み取り → 段 4 端末のキー → 段 5 マウス・窓・OS 連携 → 段 6 JS API → 段 7 残りのキー → 8b 顔の既定。

## 0.1 設計思想への適合（この文書の根拠）

この文書は、利用者の設計思想（2026-12-03。原文は §1）と AD-1〜AD-6 の原文だけを根拠にする。**このエディタは Emacs のクローンではない**。Emacs は操作の慣習の参照で、構造の手本ではない。決める順は **①設計思想 ②共通仕様 ③Emacs の操作慣習**（①②が沈黙のときだけ Emacs を一次資料で確かめて決める）。

- **コア ＝ JS でない部分**（ネイティブで実装）。**コアと JS の界面は AD-5 の表（12 行）**。この文書の各決定が界面のどの行に当たるかを下の表に書く
- **操作の単位は名前付きコマンド。キーバインドはコマンドへの割り当て**（AD-1）。コマンドの実装がコアか JS かで分かれ、コマンド（名前・引数・戻り値・doc・`remote`・`rec`・`int`）は実装によらず互換。JS で作った物もコマンドになる
- **設計思想に反する実装・共通仕様の文は「逸脱」**。理由があっても許されず、直す。**実装は他の実装の逸脱に追従しない**。共通仕様の文が逸脱を前提に書かれているなら、仕様の誤りとして直す（例: 検索中のキーを直接処理する前提で書かれたキーの表。§6.5・§7・§10）
- 見える動きは Emacs と同じにする（慣習）。**内部の構造（コマンドとキーマップ）は Emacs でなく設計思想に従う**。構造が Emacs と違うだけでは「違い」と扱わない。Emacs に無い名前を足すときは「追加」として違いの一覧の追加の項に載せる

**界面表（AD-5）への当てはめ**（「一打ごと・描画ごと・処理の本体・OS／秘密／プロセスに触れる」はコア、「宣言と、たまにしか走らない処理」は JS）:

| この文書の決定 | AD-5 の界面 | 側 | 理由 |
|---|---|---|---|
| キー状態・`keymaps.<名前>`・キーの引き順（§5.1） | 2 モードの仕組み（モードごとのキー割り当てと優先順位） | **コア** | キー入力は一打ごとに走る |
| 状態のコマンドの本体（`isearch-*`・`query-replace-*`・`y-or-n-p-insert-*`・前置引数・`kmacro-repeat`） | AD-5 の決定「コア ＝ 一打ごと・描画ごとに走るもの（キー入力・補完・検索）」 | **コア** | 検索・補完・キー入力 |
| キーの割り当て（`C-s`→`isearch-repeat-forward` など）の**既定** | 同 2（キーの割り当ては宣言）。AD-5 決定「JS ＝ 宣言: …キーの割り当て…」 | **JS**（built-in の `bindings.js`。§5.5） | 宣言（データ）。コアは仕組みだけ |
| 顔の既定（テーマ） | 9 見た目 | 値は **JS**（`faces.js`）、名前の登録簿と描画はコア | 宣言 |
| マウスのキー事象化・`mouse-*`・`mwheel-scroll`（§8） | AD-5 の決定「OS・プロセスに触れるもの」・一打ごと | **コア** | OS の入力・描画の座標に触れる |
| `message`・`set-buffer-text`・`share-region`・`drag-region`・`delete-frame {frame}`・`find-file {line,column}` | 同上 | **コア** | OS の窓・ファイル・プロセスに触れる |
| `nem.bindKey` の第 3 引数・`nem.defineKeymap`・`nem.*` が登録簿を呼ぶ形（§8.1） | 12（`nem.*` の API に版を付け、外部との契約として扱う） | **JS 側の契約** | API の変更なので版を上げ、`js-api.md` に書く（§6.5・§8.2）。built-in の JS はどの実装でも 1 バイトも違わない |

**逸脱の扱い**: 逸脱は追跡し、直す。ある実装が先に直すとき、他の実装の追従を待たず、見える動きは変えない（割り当ては今と同じ）。

## 1. 利用者の指示（原文）と動機

2026-12-03、`C-s C-w` の変更の報告に「`isearch-yank-word-or-char` と同じです」とあったことについて:

> isearch-yank-word-or-charと同じです、という表現が引っ掛かった。isearch-yank-word-or-charを実装してキーをバインドしたんだよな？操作はすべてツールとして実装されていて、それにキーが割り当てられているだけという基本思想はちゃんと維持されているだよな？

事実: 修正は検索中のキーの処理（キー名を比べる条件分岐の連鎖）に足した物で、コマンド `isearch-yank-word-or-char` は登録簿にも keymaps にも無かった。共通仕様 `features.md` §9「検索中のキー（必須）」の表もキーと振る舞いだけでコマンド名が無い。

続けて利用者の強い指示:

> ストップ。全部の実装を「基本思想（AD-1）」に従ったものに直せ。てっていてきに直せ。またか？また基本ルールを無視して作って丸ごとやり直すのか？

> 今はキーバインドが一部コアにハードコードされている部分もあるはずだ。そこも修正対象

設計思想（`CLAUDE.md`「設計思想」の原文）: 「Emacs colneを作っているわけじゃないんだぞ？…コア部分というものを定義して、そこまでをネイティブ言語で実装することにした…コアとJSの界面は定義したな？…JSで作られたものはどの実装でも完全互換…キーバインドはコマンドに割り当てられるものと決めた。コマンドはJSからも呼ばれるし、JSで作ったものもコマンドになりうる。…コマンドの実装がコアか、JSか、で別れる構造…設計思想に反するものは逸脱として取り扱うべきで、追従してはならない」。

AD-1: 「**機能はまずコマンドとして登録する。キー・メニュー・JS・OS のスクリプトの口・URL・LLM ツールは、登録簿のコマンドを名前で呼ぶだけ。口ごとに別の実装を持たない**」。AD-2: 「ツール ＝ コマンド。…プリミティブも含め、すべてのコマンドをツールとして定義する」「キーボードマクロは…コマンド名＋解決済みの引数の列」。利用者の方針: **操作はすべてコマンド（ツール）で、キーは割り当てにすぎない**。

## 2. 適合の基準（検査できる形）

次を**全部**満たす実装を適合とする。★は機械検査（§3）が見る。

| # | 基準 | 検査 |
|---|---|---|
| A1 | 利用者が起こせる操作は、どの口（キー・メニュー・マウス・M-x・JS・MCP・AI のツール・OS のイベント・コマンドライン）からでも、**登録簿の名前付きコマンドを呼ぶ**。口ごとに別の実装を持たない | 手動の監査（§4）。★R5・R6 |
| A2 | **キーは keymaps の割り当て（キー列 → コマンド名）だけ**。キー名のリテラル比較（`key == "C-s"`）で操作を行わない。キー名を扱ってよいのは**キーの翻訳層**（キー名の構文・OS の入力からキー名への翻訳・キー列を引く層）だけ | ★R1 |
| A3 | **読み取りの状態（isearch・query-replace・y/n・前置引数・マクロの `e` ほか）は、専用のキーマップを持つ**。キーマップは登録簿の `keymaps` に載り、各キーはコマンドへ引く。キーを直接受ける入口（キーを横取りして条件分岐で処理する仕組み）を新しく作らない | ★R2 |
| A4 | コマンドがキーを呼ばない（コマンドの中から `handleKey("C-u")` のような逆向きの呼び出しをしない）。コマンドが本体、キーはそれを呼ぶ側 | ★R3 |
| A5 | コマンドは登録簿に `remote`（read・write・never）・`rec`（マクロへの記録）・`int`・引数（名前・型・doc）・戻り値の型（null 以外は説明も）・doc が揃う。keymaps が指すコマンドは全部あり、実装済みか「未実装」と答える物で、doc がある | ★R4（全コマンドを見る。新しいコマンドも同じ） |
| A6 | マクロに記録できる操作は `rec` で、**記録はコマンド名＋解決済みの引数**（キー列ではない）。状態の中のキーは個別に記録せず、**結果を 1 つの構造化の呼び出し**で記録してよい（isearch の `search-forward {string,count}`・query-replace の `query-replace {from,to,answers}`。AD-2・features §5・§9） | 台本 12・20 |
| A7 | 状態の中のコマンドは、状態が無いときに呼ばれたら**誤り**（`call-command`・MCP・AI のツールから呼べるが、検索中でなければ `isearch is not active`）。状態のあるときだけ効く | 台本（§10） |
| A8 | 割り当ての変更が効く: `global-set-key`・`nem.bindKey`・モードの `keys` で、状態のキーマップのキーも付け替えられる（Emacs で `define-key isearch-mode-map` ができるのと同じ） | 台本 |
| A9 | **例外は理由つきで明示する**（§2.1）。例外以外にキーを直に処理する物を置かない | §4 の「対象外」の列 |
| A10 | **キーの割り当て（キー名とコマンド名の表）はコア（ネイティブのソース）に置かない**。全体・ミニバッファ・端末・検索中などのキーマップの既定の割り当ては、built-in の JS の宣言（AD-5 は「キーの割り当て」を宣言＝JS とする。保留 D の解除。§5.5）。機能のモード（ファイラ・コンパイル出力・grep・ヘルプ・バッファ一覧・設定・special-mode など）のキーも同じ（処理の本体は名前付きコマンドでコア、キーの割り当ては宣言。§5.5 の 3）。**恒久の例外という種類は無い**（根拠が「過去にそう整理された」だけの例外は置かない） | ★R7 |

### 2.1 例外（対象外）

| 物 | 理由 |
|---|---|
| 端末の char モードがキーをそのまま端末へ送る動き | 仕様上キーを渡す（terminal.md・AD-4）。ただし **「どのキーをエディタが取り、どのキーを端末へ渡すか」は端末のキーマップ（`terminal-char` 相当）の割り当てで書く**（段 4） |
| `read-char`（レジスタ名の 1 打・`C-x r s a` の `a`）・`read-key-sequence`（`<f1> k`）が次の 1 打を読む動き | Emacs でも非コマンドの入力待ちで、キーの意味を決めない（キーそのものが値）。**ただし `C-g` は中断（quit）で、比較は鍵の層の関数 1 か所に置く**（段 3）。**この入力待ちの基底は、キーの意味を決める基底と名前を分け、機械検査の R2 の対象外に置く**（段 3。基線に残さない） |
| `ESC` を `Meta` の前置きに畳む・`C-g` が前置きの途中を取り消す処理 | キー列を解決する層で、Emacs の `esc-map`・入力層の quit にあたる。キーの翻訳層に入れる |
| IME の確定文字列・OS のキー事象からキー名への翻訳 | OS の入力をキー名に直す層 |
| 描画・再描画・プロセス出力のバッファへの反映・ファイルの変更の取り込み | 利用者の操作ではなく、状態の追従（Emacs の redisplay・process filter） |
| OS のアプリ・窓の標準操作（「隠す」「しまう」など OS が持つ動き） | OS の操作で、エディタの操作ではない |
| 宣言系 API（`defineOption`・`defineMajorMode`・`setFace`・`addHook` など）と読み取りだけの API | 登録簿への宣言と読み取りで、操作ではない |
| OS の環境の変化の通知（フォーカス・大きさ・明暗・通知・終了のプロトコル・DPI・タイマー） | 状態の通知。保存の確認は終了のコマンドが担う |

## 3. 再発防止の仕組み（段 0）

各実装は、次の**機械検査**と**基線**と**変異試験**を持ち、回帰の先頭から走らせる。

- **検査の規則**（ソース全体を、コメントを落として 1 つの文字列として見る。2 行にまたがる式・行頭の複数行コメントのあとの式・条件付きコンパイルで無効にした中・拡張子で絞らず全テキストファイルを走査する（バイナリの拡張子だけ除く））:
  - **R1 keylit**: キー名・1 字の直接比較／表／定数。キー列（空白を含む `"C-x C-z"`）・キー名（`RET`・`DEL`・`SPC`・`TAB`・`ESC`・`LFD`・`<f1>`・`S-<insert>`）のリテラルを等号・不等号（左右どちら・文字列の接尾辞つき・型の包みつき・2 行にまたがる式）と、文字列の比較・検索・先頭一致・末尾一致・包含の関数の引数に置く／接頭辞（`"C-"`・`"M-"`・`"S-"`）の検査／キー名らしい変数と 1 字のリテラルの比較（キーを扱うファイルでは変数名によらず 1 字の比較・`case 'x':` も）／キー名の表（連想配列・集合・定数配列の初期化子）・キー名の定数
  - **R2 onkey**: キーを受ける入口の実装（キーを横取りする基底の派生・`onKey`・`onText` 相当・端末の格子バッファの `key`・`text`・`mouse` の入口）。派生関係で数える（別名・戻り値の書き方によらない）
  - **R3 handlekey**: `handleKey(…)` の呼び出し。**許す呼び元は、窓の事象を中核へ渡す層・JS の `nem.keys`・検査用の打鍵の実行器だけが、リテラルでない引数で**。リテラルを渡す呼び出し（`handleKey("C-u")`）はどこでも数える
  - **R5 shelledit**: 窓・OS の層（窓・描画・OS 連携・JS のホスト・境目）が、バッファのポイント・マーク・本文・キルリング・読み取り専用・モード・バッファの削除を直接変える
  - **R6 eventedit**: 窓・OS の事象を受ける中核の入口（マウス・窓の事象・OS からの open・起動のコマンドライン）が、コマンドを経ずに窓の選択・スクロール・フレームの閉じる・ファイルを開く・ポイント・マークを直接行う。**接頭辞なし（自分のメンバーとして呼ぶ）の呼び出しも数える**
  - **R7 keytable**: コアのソースに**キー名とコマンド名の組の表**（`{"C-x C-s", "save-buffer"}`・1 字のキー `{"d", "dired-flag-file-deletion"}`・`bind("C-c C-c", "cmd")`）を置く。JS は走査しない（A10）
  - **R4 registry**（実行ファイルから出した登録簿に対して）: **全コマンド**が `remote`（read・write・never）・`rec`・`int`（真偽）・引数（各 name・type・doc）・戻り値の型（null 以外は説明）・doc を持つ。keymaps が指すコマンドが全部あり、doc があり、実装済みか「未実装」と答える（A5）
- **免除は最小**: キーの翻訳層は R1 だけ免除する。検査用の打鍵の実行器は R1 と、リテラルでない `handleKey` だけ免除する。免除は R1 以外に及ばない（R3・R5・R7 は全ファイルに掛かる）。
- **基線**: 検査が今は通せない既存の違反の一覧。行は**ファイル・規則・行の内容の要約・理由**（行番号は目安）。**照合は「ファイル・規則・行の内容の要約」**で、同じ内容の行は数で数える。1 件直して同じファイル・同じ規則に別の違反を足しても、足した行が基線に無いので失敗する。
  - 基線に無い違反 → 失敗。**基線にあるのに無くなった行（直した・行が書き換わった）→ 失敗**（基線を減らす。厳格が既定）。理由が空・「未記入」→ 失敗
  - 基線を作り直す操作は、**新しい違反の行に理由（誰がどう直すか・どの段か）を要求し、無ければ拒否して基線を書き換えない**
  - 基線は是正が進むたびに減らし、最後は §9 の「最後の状態」にする
- **検査自体の変異試験**: 違反を足して検査が失敗することを再実行できる形で持つ。種類ごとに、すり抜けた例（キー列・接頭辞なしの呼び出し・先頭一致・複数行コメントの行・2 行にまたがる比較・別の書き方の入口・リテラルでない `handleKey`・新しい拡張子・検査用の実行器への `handleKey("C-u")`・キー名の表・基線に同じ規則の別の違反を足す）を含める。良い例（コメント・キー名でない比較・許す呼び元）が通ること、基線の作り（同じ内容の行の追加・直したのに基線に残る・理由なし・理由なしの基線更新の拒否）、偽の登録簿で R4 が各項目を見ることも確かめる。**変異試験は回帰の先頭から走る**。
- 検査は静的で、見落とす物がある（キー名を実行時に組み立てて比べる物・キー名を別のファイルの定数から取る物。マウスの座標から直にバッファを変える物は R5・R6 の語しか見ない）。**手動の監査（§4）を段 5 で全部閉じるまで、基線の「理由」に残す。** 見落としが見つかったら、検査と変異試験に規則を足す。
- 役への依頼・報告には、操作を足した・変えたときの適合の確認（コマンド名と割り当て・直接比較の新規 0・検査が通ること）を必ず書く。

## 4. 逸脱の分類（監査の枠）

実装の監査は次の区分で全数を洗い出す。各区分の「状態」は ①適合 ②キー・メニュー経由でコマンドを呼ぶ（キーマップの外の条件分岐を除く）③直接処理（逸脱）④コマンドがキーを呼ぶ逆向き（逸脱）⑤対象外（§2.1）。

| 区分 | 何を見るか | 適合の形 |
|---|---|---|
| 読み取りの状態機械 | isearch・query-replace・y/n・前置引数・マクロの `e`・補完の `SPC`・`?`・前置きの途中の `C-g` | キー状態のキーマップ＋コマンド（§5〜§7）。Emacs の対応: `isearch-mode-map`・`query-replace-map`・`y-or-n-p-map`・`universal-argument-map`・`set-transient-map`・`minibuffer-local-completion-map` |
| 1 打の読み取り・キー列の読み取り | `read-char`・`read-key-sequence` | 例外（§2.1）。判定の比較は鍵の層の関数へ |
| 端末の char モード | どのキーをエディタが取り、どのキーを端末へ渡すか | 端末用キーマップの割り当て（段 4） |
| キー・メニュー・モードのキー・外の口・AI・JS の `nem.call`・`defineCommand`・D&D・IME の確定文字列 | 登録簿を通っているか | 適合（変更なし） |
| マウス（クリック・ドラッグ・離す・ダブルクリック・ホイール・ミニバッファ・モードライン・端末） | 事象をコマンドを経ずにポイント・マーク・窓の選択・スクロールへ直接反映していないか | キー事象にして keymaps へ（§8.1。段 5） |
| メニュー | コマンド名を呼ぶだけか。状態を見て名前を差し替えていないか。コマンドでない項目（共有・ドラッグ出し） | 名前を呼ぶ。差し替えはコマンド側で解決。共有・ドラッグ出しは `share-region`・`drag-region`（§8.1） |
| 窓の事象・OS 連携・起動 | 閉じる・OS からの open・コマンドラインのファイル・共有が、直接の関数でバッファ・窓・ファイルを操作していないか | 対応するコマンドを名前で呼ぶ（`delete-frame {frame}`・`find-file {path,line,column}`・`dired`。§8.1） |
| JS API | `nem.*` の操作系が登録簿を経ているか | 登録簿のコマンドを名前で呼ぶ（§8.1）。宣言系・読み取りは対象外 |
| キーの割り当ての表 | ネイティブのソースにキー名とコマンド名の表がないか | built-in の JS の宣言（§5.5） |
| 使われていないコード | 言語モードなどをネイティブに直書きした未使用の定義 | 消す（AD-5） |

登録簿に**無い操作**（コマンドにする）: マウス（`mouse-drag-region`・`mouse-set-point`・`mouse-set-region`・`mouse-select-window`・`mwheel-scroll`）・`share-region`・`drag-region`・`delete-frame {frame}`・`find-file {line,column}`・`message`・`set-buffer-text`・プレビューを閉じる。

**監査の漏れの扱い**: 個々のコマンドが非対話でも動くか・IME の再変換・ヒットテストの取り決め・AI・外部ツール・永続化・版の対話外の挙動・機能ごとの各コマンドの内部は、段 5 の前に再度監査する（検査の R6 の検出語はマウスと OS の入口だけ）。

## 5. 是正の仕様（共通の枠）

### 5.1 決定

**読み取りの状態は「キーマップを持つ一時の状態」（キー状態、key state）に統一する。** Emacs の `overriding-terminal-local-map`（isearch）・`set-transient-map`（`universal-argument-map`・kmacro の `e`）・ミニバッファの `minibuffer-local-map` と同じ**作り**（構造の手本としてでなく、AD-1 の「キーはコマンドへの割り当て」を状態の中でも守る形として採る）。

- キー状態は **名前**（例 `isearch`）と**キーマップ**（登録簿の `keymaps.<名前>`）と**未割り当てのキーの規則**と**エコー（prompt）**と**終了の処理**を持つ。状態のスタックはエディタが持つ。**状態の仕組み・コマンドの本体はコア、キーの割り当て（データ）は JS の宣言**（§0.1・§5.5）
- **キーの引き順（keys.md §4.2 に 0 番を足す）**: ① **有効なキー状態のキーマップ**（あれば。最上位 1 つ）→ ② ミニバッファ → ③ 端末 → ④ マイナーモード → ⑤ メジャーモード → ⑥ 全体。キー状態は、割り当てがあればそのコマンドを呼び、無ければ**未割り当ての規則**に従う。
- **未割り当てのキーの規則**（状態ごとに 1 つ。見える動きは Emacs の一次資料に合わせる）:

| 状態 | 規則 | 見える動き（Emacs の根拠） |
|---|---|---|
| `isearch` | `exit-and-process`。**ただし**前置引数のコマンド（`universal-argument`・`negative-argument`・`digit-argument`）に当たるキーは検索を終えず、前置引数だけを積んで状態を保つ（次の `isearch-*` が `count` に使う）。スクロール・移動のコマンドは終える | `search-exit-option` = t・`isearch-allow-prefix` = t（既定）・`isearch-allow-scroll`・`isearch-allow-motion` = nil（`isearch.el:3119`・`3195-3270`。`isearch-pre-command-hook`）。今の nem は前置引数でも終えるので**見える変更**（§11 の ⑶） |
| `query-replace` | `exit-and-process`（状態を終え、そのキーを普通に処理する） | `replace.el:3674-3682`（割り当ての無いキーは `mode-exited` にして終え、`unread-command-events` で再入力する）。今の nem の「1 字は鳴らす・複数字は終えて処理」は Emacs と違うので**見える変更**（§11 の ⑷） |
| `y-or-n-p` | 割り当ての既定が `y-or-n-p-insert-other`（`Please answer y or n.` を出して質問を続ける）。`y`・`SPC`→`y-or-n-p-insert-y`、`n`・`DEL`→`y-or-n-p-insert-n`、`C-g`・`C-]`→`keyboard-quit`（質問を `Quit` で終える） | `subr.el:4042-4065`（`y-or-n-p-map`: `[remap self-insert-command]`・`ignore`→`y-or-n-p-insert-other`、`quit`・`exit-prefix`・`[escape]`→`abort-recursive-edit`）。nem に再帰編集は無く、質問を `Quit` で終える `keyboard-quit` が同じ見える動き（`abort-recursive-edit` は足さない） |
| `universal-argument` | `exit-and-process`（状態を終え、そのキーを前置引数つきで普通に処理する。`C-u 3 C-f` は `forward-char {count: 3}`） | `simple.el:5555-5557`（`set-transient-map universal-argument-map nil`＝`keep-pred` なし。割り当ての無いキーでマップが外れる） |
| `kmacro-repeat` | `exit-and-process` | `kmacro.el`（`set-transient-map` を繰り返しのたびに積み直す。割り当ての無いキーでマップが外れ、そのキーは普通に実行される） |
| `minibuffer-completion` | キーマップの継承: 親 `minibuffer` へ（さらに文字キーは自己挿入）。状態でなくミニバッファの要求が選ぶキーマップ | `minibuffer-local-completion-map`（`SPC`・`?` を足して親の `minibuffer-local-map` を引く） |
| `terminal-char` | **端末へ送る**（`terminal-send-string {text}`〔文字・`SPC`・IME の確定列〕／`terminal-send-key {key}`〔ほか。呼んだキーが `key`〕）。ただし割り当てか `null` の印（エディタが取る。下位のキーマップへ譲る）があるキーは、状態の外の普通のキー引きへ。状態でなく、端末のバッファが char モードのときだけ `terminal` の前に付くキーマップ（§9 段 4・terminal.md §6.2）。`where-is` などは先頭のキーを `terminal-char` が取る列だけを返す（commands.md §11.5） | `vterm-mode-map` の `vterm-keymap-exceptions`・`term-raw-map`（割り当てを持たないキーは端末の入力）。キー → バイト列の変換は `TerminalKeys`（鍵の層） |

  `ignore-beep`（鳴らして無視する）の規則は作らない。
- **文字キーの暗黙の割り当て**: `isearch` は文字キー（印字できる文字）・`SPC`・`S-SPC`・IME の確定文字列に状態の「文字のコマンド」`isearch-printing-char` を**暗黙に**割り当てる。global の `self-insert-command` と同じ**内部の作り**（登録簿の `keymaps.isearch` は文字キーを 1 つずつ並べない）。**見える差を作らない**: `describe-key a` は検索中なら `isearch-printing-char`（検索中に `describe-key` を呼ぶと、その読み取りは状態より新しいので次の 1 打を先に受け、状態のキーマップで引く。`<f1> k` のキーで呼ぶ場合は、`<f1>` が `isearch` に割り当てが無いので検索を終えて普通に引く。`<f1>` を検索中のヘルプにするのは段 7 の `isearch-help-for-help`）、`describe-bindings`（`*Help*` の先頭に状態のキーマップの節 `isearch:` を出し、続けて端末・マイナー・メジャー・全体）と `where-is isearch-printing-char` は文字キーを範囲の 1 行（`SPC .. ~` と、範囲に入らない文字）にまとめて出す（Emacs の `describe-bindings` も連続する範囲をこの形でまとめる）。Emacs は `make-keymap` で全文字を明示的に割り当てる（`isearch.el:576-590`）が、見える物は同じ。
- **キー状態のコマンド**: 登録簿に載る普通のコマンド。`keys` の欄は `C-s (isearch)` のように状態名を括弧で付ける（ミニバッファの `RET (minibuffer)` と同じ）。`remote: write`・`rec: false`（§5.3）・`int: false`・引数と戻り値と doc を持つ。**状態が無いときに呼ぶと誤り**（`isearch is not active`。§6.3）。
- **キーを直接受ける入口（キーを横取りして条件分岐で処理する仕組み）は新しく作らない**（R2）。既存の isearch・query-replace・y/n・マクロの `e` の読み取りは、**状態のオブジェクト（キーマップの名前・状態の持ち物・コマンドの本体が使う関数）**に作り替える。
- **キー状態のコマンドの置き場**: 状態の持ち主（検索の実装など）が、コマンドを登録簿に登録し、本体は「いまの状態を取り出して操作する」関数。取り出し（`keyState<T>()`）が返すのは、**スタックの最上位にある、その型の状態だけ**（状態が終わったあと〔`exit-and-process` で終えた直後・`isearch-exit` のあと〕は無い。無ければ誤り）。「検索から外に出た状態」は含めない（§6.3 の「検索中でなければ誤り」と同じ定義）。状態を終えるのは、そのキーのコマンドが終わって**から**状態を外す（コマンドの中では状態が有効）。
- **前置引数**: 状態 `universal-argument`（キーマップ: `C-u`→`universal-argument-more`・`0`〜`9`→`digit-argument`・`-`→`negative-argument`〔**条件つき**: 前置引数がまだ整数でないときだけ。下記〕）。**`universal-argument`・`negative-argument`・`digit-argument` は `handleKey` を呼ばず、前置引数の状態を直接変える**（R3）。`M-0`〜`M-9`・`M--`・`C-0`〜`C-9`・`C--` は global の割り当てから `digit-argument`・`negative-argument` を呼ぶ（今のコアの割り当てがそのまま効くようになる。`handleKey` の前半の直接処理を消す）。
  - **`-` の条件**（`simple.el:5516-5522`・`5530`: `(menu-item "" negative-argument :filter (lambda (cmd) (if (integerp prefix-arg) nil cmd)))`。数字が既にあれば `-` は普通のキー〔`C-u 3 -` は `---`〕）: **キーマップの行に任意の `when`（閉じた語彙。この文書で定めるのは `prefix-not-integer` の 1 つ）を足す**（`keymaps` の `{key, command, when?}`。`format` は `nem-registry/1` のまま、`when` は省略可）。`when` が偽の行は割り当てが無い物として扱い、未割り当ての規則（`exit-and-process`）に落ちる。コマンドの中で判定する案は採らない（`negative-argument` を `M--` で数字の後に呼ぶと符号を反転する〔`simple.el:5586-5594`〕のでコマンドの意味と食い違い、`where-is`・`describe-bindings` が条件を見せられない）
  - **`digit-argument` の引数**: 登録簿に `digit`（integer 0〜9。省略可）を足す。キーから呼ばれたときは**呼んだキー（`last-command-event` に当たる物）の数字**（Emacs は `last-command-event` から読む。`simple.el:5596-5612`）。省略されて呼んだキーも数字でなければ誤り（`digit-argument needs a digit`）。`call-command`・MCP・AI のツールからは `digit-argument {digit: 5}` と明示できる。前置引数そのものはマクロに記録しない（`rec: false`。AD-2 の 5「前置引数は引数の一部」: 続くコマンドの `count` に解決済みの値として入る）ので、再生は `digit` に依らない
- **kmacro の繰り返しのキー**（issue #78。**決定**）: `call-last-kbd-macro` を**キー列（2 打以上）で**対話で呼んだとき、**1 回限りの状態 `kmacro-repeat`**（キーマップ `<repeat-key>`→`call-last-kbd-macro`。Emacs の `kmacro-call-macro` が繰り返しのたびに `set-transient-map` を積み直すのと同じ。ほかのキーが来たら捨てて普通に処理する）を積み、「`(Type <キー> to repeat macro)`」を出す。**繰り返しのキーは、呼んだキー列の最後のキー**（`C-x e` なら `e`・`C-c m` なら `m`。Emacs の `repeat-key` = `last-input-event`。`kmacro.el` の `kmacro-call-macro` は `(> (length (this-single-command-keys)) 1)` のときだけ作る）。**引数も `kmacro-call-macro` と同じ**: 状態を作るのは引数なし（または前置引数が正の数）のときだけで、`C-u 0 C-x e`（0）・負の数では作らない（次の `e` は普通の文字。直前の繰り返しの状態は引数に関わらず外す）。「`(Type <キー> to repeat macro)`」は、エコーにすでに文言が出ていれば出さない（`(unless (current-message) (message …))`。`call-last-kbd-macro` も `kmacro-end-or-call-macro` も同じ）。1 打の呼び出し（`F4` の `kmacro-end-or-call-macro` など）・`M-x`・`call-command`・外の口からは状態を作らない（`F4` は何度打っても全体の割り当てが同じ働きをする）。繰り返しの中の 1 打（状態のキー）で呼ばれたときは、同じキーでまた積み直す（`C-x e e e`）。キー名はコアに書かない: 登録簿のキーマップには仮のキー名 `<repeat-key>`（**予約**: その状態に入ったキーに当たる。状態に入ったキーが無いときはどのキーにも当たらない）で宣言し、状態に入るとき、その状態の間だけ `<repeat-key>` を入ったキーに解いたキーマップに差し替える（`where-is`・`describe-key`・`describe-bindings` は解いたキーで答える）。
- **補完の `SPC`・`?`**: ミニバッファの要求が「空白で補完する」ときは、キーマップ **`minibuffer-completion`**（親は `minibuffer`。`SPC`→`minibuffer-complete-word`・`?`→`minibuffer-completion-help`）を使う（キーマップの外の条件分岐を置かない。Emacs の `minibuffer-local-completion-map`）。

### 5.2 registry.json の形

- `keymaps` に新しいキーマップの名前を足し、各行に**任意の `when`** を足せるようにする（`format` は `nem-registry/1` のまま。突き合わせは名前ごとに比べるので変更不要。順序は §10 の最後）。名前: `isearch`・`query-replace`・`y-or-n-p`・`universal-argument`・`kmacro-repeat`・`minibuffer-completion`・`terminal-char`（段 4）。各要素は今と同じ `{key, command}`（`when` は省略可）。**`kmacro-repeat` だけ、キー名が仮の `<repeat-key>` の行を持つ**（§5.1「kmacro の繰り返しのキー」。登録簿・`generated/keys.md` には仮のキー名のまま載る）。**`terminal-char`（段 4）だけ `command` が `null` の行を持つ**: 「このキーはこのキーマップでは割り当てを持たず、下位のキーマップ（`terminal`・モード・`global`）へ譲る」＝エディタが取るキーの印（Emacs の `vterm-keymap-exceptions`。`nem.defineKeymap` の `keys` の値に `null` を書く）。`where-is`・`describe-bindings` には出さない（コマンドでないので）。暗黙の割り当て（文字キーの自己挿入）は載せない。
- `generated/keys.md` にキーマップごとの節、`generated/commands.md` の `キー` 欄に `C-s (isearch)`。
- `where-is`・`describe-key`・`describe-bindings`・`apropos-command` は、**有効なキー状態のキーマップも引く**（commands.md §11.5 の「いまのバッファで実際に効くキーだけ」の考え方: 検索中は `isearch-repeat-forward` が `C-s`、検索中でなければ `null`）。`when` つきの行は、その条件が今成り立つときだけ答えに出す。

### 5.3 マクロ・AI・MCP からの見え方（AD-2）

- キー状態のコマンドは **`rec: false`**（個別には記録しない）。**状態の結果は今までどおり 1 つの構造化の呼び出しで記録する**（isearch は features §9・commands.md §9.3 の `search-forward {string, count}`、query-replace は `query-replace {from, to, answers}`）。理由: 1 打ごとの記録にすると、再生が検索の開始位置・失敗した途中の状態に依存し、`C-s foo DEL` のように結果に効かない打鍵まで残る。AD-2 の「解決済みの値の列」に沿うのは結果の記録（AD-2 の 4「モードのある操作はコマンドに分解する。インクリメンタル検索は…結果を `search-forward` などの形で記録する」）。
- **AI・MCP・`call-command` から呼べる**（状態があるときだけ有効）。AI は構造化の `search-forward` を使えばよく、状態のコマンドは主に割り当ての変更・`where-is`・外の口からの再現（`isearch-forward` → `isearch-printing-char {text}` → `isearch-repeat-forward` → `isearch-exit`）のために公開する。ツールの説明に「検索中だけ」と書く。

### 5.4 Emacs の根拠（一次資料で確かめた）

- GNU Emacs `lisp/isearch.el`（master。`https://raw.githubusercontent.com/emacs-mirror/emacs/master/lisp/isearch.el` の 4780 行を読んだ）。`isearch-mode` は `(setq overriding-terminal-local-map isearch-mode-map)`（行 1337）で状態のキーマップを最優先にし、`(add-hook 'pre-command-hook 'isearch-pre-command-hook)`（行 1350）で、**`isearch-mode-map` にあるキーは検索を続け、ないキーは `(isearch-done)` して通常どおり実行する**（`search-exit-option` が `t`。行 70-77・3195 以降）。
- `replace.el` の `query-replace-map`（行 2788）: 「The "bindings" in this map are not commands; they are answers.」 `subr.el` の `y-or-n-p-map`（行 4042）は答え（`act`・`skip`…）を `y-or-n-p-insert-y` などの**コマンド**へ remap する。`simple.el` の `universal-argument-map`（行 5518）: `C-u`→`universal-argument-more`・数字→`digit-argument`・`-`→`negative-argument`。

### 5.5 キーの割り当て・顔の既定の宣言を JS へ（段 8。AD-5 の保留 D・E の解除）

**根拠は 2 つで、分けて書く。**

1. **キーの割り当て（保留 D の解除）**: 利用者の指示（原文・2026-12-03）「今はキーバインドが一部コアにハードコードされている部分もあるはずだ。そこも修正対象」。AD-5 の決定「JS＝宣言と、たまにしか走らない処理: 設定値、文法の規則・キーワード、**キーの割り当て**、テーマなどの宣言（データ）」に照らし、コアにある全体・ミニバッファ・端末のキーの既定の割り当ての表は逸脱（どの実装でも）。AD-5 の「保留」（全体のキー割り当て〔D〕を後で JS へ）を、この指示で**解く**。
2. **顔の既定（テーマ。保留 E の解除）**: **利用者の指示（キーバインド）には含まれない**。根拠は AD-5 の本文だけ: 決定の節が「JS＝宣言…**テーマ**などの宣言（データ）」と定め、界面表の 9 行目（見た目）が「コア: face の名前付き登録簿・描画／JS: テーマ」と分けている。顔の既定の値をコアが持つのは AD-5 の基準に反する（保留は「今変更すると混乱する」という時期の理由で、基準の例外ではない）。設計思想「設計思想に反するものは逸脱」に従って解く。利用者の意図と違うなら覆せる点として、追跡表に決定の根拠を分けて書く。

現状の逸脱の型: 全体・ミニバッファ・端末のキーの既定の割り当ての表と、顔の既定の値が、ネイティブのコアにハードコードされている（どの実装でも逸脱）。

**決定**（設計思想から決まる。利用者に確認しない）:

1. **コアは仕組みだけを持つ**: キーマップの登録簿・優先順位（キー状態 → ミニバッファ → 端末 → マイナー → メジャー → 親 → 全体。§5.1）・キー列の引き・キーの翻訳（`KeyName`・`ShellKeys`）・文字キーを `self-insert-command` に引く**規則**（表でなく規則）・コマンドの呼び出し。
2. **割り当て（キー名とコマンド名の組＝データ）は、built-in の JS の宣言**にする。新しい built-in の JS を足す（**どの実装も同じファイルを使う**。実装によって 1 バイトも違わない共通の built-in。配置は built-in の JS の置き場 `scripts`）:
   - **`scripts/bindings.js`**（Emacs の `bindings.el`「標準のキーの割り当て」に倣う名前）: キーマップ `global`・`minibuffer`・`minibuffer-completion`・`terminal`・`terminal-char`（段 4）・キー状態の `isearch`・`query-replace`・`y-or-n-p`・`universal-argument`・`kmacro-repeat`（§5.1〜）の割り当て。**AD-1 の新しいキーマップ（段 1〜4 で足す物）も最初からここに置く**（コアの表に足さない。R7 が止める）
   - **`scripts/faces.js`**（Emacs の `faces.el` に倣う）: 顔の既定（テーマ。明暗の両方）。AD-5 の保留 E の解除（根拠は AD-5 の本文。利用者の指示はキーバインドだけ）。顔の**名前の登録簿と描画**はコア、**値の宣言**が JS。**決定（段 8b。先行実装済み）**: ① `faces.js` は `nem.setFace` を既定の顔の数（32）だけ呼ぶ宣言で、色は 0〜15・`"@名前"` だけを書く（実装ごとに違う本物の色の値〔`@secondary`・`@code-bg`・16 色の明暗の値など〕は実装の描画の層が持つ。OS の色に合わせる値で、共通の宣言には入らない。js-api §3.6）。② 新しい API は足さない。`nem.setFace` を**同梱の JS の評価の中で呼ぶと「既定の宣言」になる**（customize の `[既定]`・`r`・保存する `@faces` の比べる相手）。機能 `face` を **1.1**（小版）にする（packages.md §4.4）。③ `custom.json` の `@faces` は **`faces.js` の直後に当てる**（顔の既定の宣言が先・利用者の保存値が後。さもないと保存した顔が既定で上書きされる。`@faces` の読めない顔の知らせの順は今のまま）。④ 宣言の仕組み（`face` 1.1）を持たない実装では `faces.js` は何もしない（自分の顔の表が効く。`nem.features()` で判定）
3. **機能のモード**（Dired・compilation・grep・help・buffer-menu・customize・special など）: **処理の本体は名前付きコマンド（コア。`dired-next-line`・`compile-goto-error` など）で、キーの割り当てはコアに置かず、`bindings.js` の宣言**（`nem.defineKeymap("dired-mode", {keys: {…}})`）にする。**キーマップの名前がメジャーモードの名前のときは、そのモードのキーマップ**（登録簿 `majorModes` の `keymap`）に足す。モードの定義（名前・親・説明・フック）はコアが持つ。子のモード（help・completion-list・grep など）は親のキーマップを引く。根拠は AD-1（操作は名前付きコマンドで、キーは割り当てにすぎない）と大原則 2・3: 「処理の本体と一体」はコマンドの本体がコアという意味で、キーの表がコアに要る理由ではない。AD-5「2026-11-30 の整理」の「コアのままでよいと判断: 機能のモードとそのキー」は、**根拠が過去の整理だけで AD-1 にも大原則にも根拠が無い**ので、2026-12-03 に「処理の本体はコア・キーの割り当ては JS の宣言」へ改めた（利用者の指示 2026-12-03: 「過去がそうだったからそうする、は、理由にしない」）。言語モード・markdown・doctor・packages・tetris・grep なども JS が宣言する（AD-5。ネイティブに言語モードを直書きした未使用の定義は、段 6 で消す）。コアにキー名とコマンド名の表を持つ物は無い（`special-mode`〔q・g・SPC・DEL・< >・h〕・`customize-mode`・`dired-mode`・`buffer-menu-mode`・`compilation-mode` の 37 件も `bindings.js`）。登録簿の `majorModes` の `keymap` は宣言から導く（出どころは 1 つ）。**恒久の例外は無い**
4. **JS の API**（`docs/spec/js-api.md` の変更。**API の版を上げる**＝AD-5 界面 12）: `nem.defineKeymap(name, {parent?, keys: {"C-s": "isearch-repeat-forward", …}})`（キーマップを作り、割り当てを足す。同じ名前を後から呼ぶと足す・上書きする）と、`nem.bindKey(seq, cmd, {keymap?, when?})`（第 3 引数は §8.1。省略で `global`）。`bindings.js` は `nem.defineKeymap` の表の形で書く（宣言＝データ）。利用者の `init.js` は同じ API で付け替える（`nem.bindKey`）。`global-set-key`・`local-set-key` は今のとおり。
5. **宣言が読み込めないとき**（AD-5 の「宣言は JS」を崩さない最小の形）: built-in の JS は実行ファイルの資源として入っていて（built-in の JS の同一を確かめる試験が 1 バイトずつ確かめる）、読み込めないのは**インストールの破損**で、実行時に起きる条件ではない。コアに最小の割り当ての表は**残さない**（R7 に反する）。**起動の誤りとして扱う**: エコー領域とダイアログに「built-in の宣言（bindings.js）を読めない。インストールの破損。nem を入れ直してください」と出す。メニュー（F10・マウス。コマンドを名前で呼ぶ）と窓の閉じるは動くので、利用者は終了できる（キーの割り当てが無いと打鍵は文字の自己挿入だけ）。**顔の既定（`faces.js`）も同じ**: コアに最小の顔の表は残さず、読めなければ起動の誤り（「built-in の宣言（faces.js）を読めない。インストールの破損。…」）。顔の表が空でも描画は落ちない（見た目の無い顔として描く）。
6. **起動の順序**: 既定値 → `custom.json` → **built-in（`bindings.js`・`faces.js` を最初に。続けて既存の built-in）** → user → `init.js`（keys.md の優先順位・concepts.md の読み込みの順序に、built-in の中の順を 1 行足す）。利用者の `init.js`・`nem.bindKey`・モードの `keys` は built-in の宣言の後に読まれるので、付け替えが勝つ。
7. **`where-is`・`describe-key`・`describe-bindings`・`apropos-command`・`generated/keys.md`**: 割り当ては宣言の読み込みでコアのキーマップの登録簿に入るので、**答えは今と変わらない**（`describe-key` の「定義した場所」に `built-in: bindings.js` を出す）。キーボードマクロは記録がコマンド名＋解決済みの引数なので影響を受けない。`registry.json` の `keymaps` は同じ形（§5.2）。
8. **起動の速さ・一打ごとの処理**:
   - **一打ごとの処理は遅くならない**。宣言は起動時に 1 回評価され、コアのキーマップ（ハッシュ表）に入る。**打鍵のたびに JS を呼ばない**（AD-5 の基準「何度も走るものはコア」。割り当ての検索はコアの表の引き）。付け替えも同じ登録簿への書き込みで、次の打鍵から効く
   - 起動: JS のホストが立ち上がるまでの打鍵は、窓の層が**入力の待ち行列に積み**、宣言の読み込みの後に流す（落とさない。順序を保つ）。`bindings.js` を built-in の最初に読むので、割り当てはほかの built-in より先に効く。**起動から最初の打鍵が効くまでの時間を、実装して測り**（今のコアの表との差・目標は差が体感できない大きさ。測定で確定する）、**足りなければ**宣言を評価した結果の写しを利用者のデータの置き場に作り（宣言のファイルのハッシュで無効にする）、JS のホストを待たずにコアが読む形にする。写しは宣言の写しで、正は JS の宣言（写しが無い・古いときは JS を評価する）。**決定（2026-12-03。測定済み）: 写しは置かない**。測定（実装の 1 つ。空の起動の初回・2 回目以降の中央値。ほかの作業が走る PC で CPU 25〜40%）: 最初の描画の終わり 0.62 秒・0.74 秒、最初の打鍵が画面に出る 0.71 秒・0.75 秒で、**その差は 0.1 秒未満**（体感できない大きさ）。宣言（`bindings.js`）の評価そのものは数十 ミリ秒で、待つ時間の大半は JS のホストの立ち上がり（写しを置いても縮まらない）。**再測定の条件**: 宣言の評価が 100 ミリ秒を超えた・最初の描画と最初の打鍵の差が 0.2 秒を超えたら、写しを置く（ここに書いた作りで）
9. **検査**: 機械検査の **R7**（コアのソースにキー名とコマンド名の組の表を置かない。A10）。今ある表を基線に理由つきで載せ、**段 8 で表を `bindings.js` へ移して基線の行を消す**。機能のモードの表も同じ（§5.5 の 3）で、**基線は空にする**（恒久の例外という種類は無い）。台本: 起動直後に `M-x`・`C-g`・`C-x C-c`・`C-s` が効く・`nem.bindKey` で付け替えた割り当てが `where-is` に出る・`bindings.js` を壊した資源での起動の誤り（試験用に別の資源を指す）。
10. **逸脱の扱い**: ネイティブに同様の表を持つ実装は、設計思想（AD-5 の基準）に反する**逸脱**で、直す（追跡する）。`bindings.js`・`faces.js` はどの実装でも同じファイル。ある実装が先に直しても、見える動きは変えない（割り当ては今と同じ。`C-s`・`M-x` などの表を JS へ移すだけ）。

**段の位置**: **段 8**。実施の順は、**8a（宣言の土台: `nem.defineKeymap`・`nem.bindKey` の第 3 引数・`bindings.js` の読み込み・今の全体・ミニバッファ・端末の表の移し替え・起動の測定）を段 1 より先に**行い、段 1〜5 の新しいキーマップは最初から `bindings.js` に置く。**8b（`faces.js`・機能のモードのキーの監査・基線の R7 を恒久の行だけにする）は段 5 の後**。大きさ: **8a は中〜大**（コアの読み込みの順序・API・約 140 件の移し替え・起動の測定・台本）、**8b は中**。

## 6. 章 1: isearch（段 1）

### 6.1 Emacs の `isearch-mode-map`（`isearch.el` 行 576-690。キー → コマンド）と決定

| Emacs のキー | Emacs のコマンド | 決定 |
|---|---|---|
| `C-s` | `isearch-repeat-forward` | 割り当て（段 1） |
| `C-r` | `isearch-repeat-backward` | 割り当て（段 1） |
| `C-M-s`・`C-M-r` | `isearch-repeat-forward`・`isearch-repeat-backward`（**検索の種類によらず**） | **Emacs に合わせ、種類によらず繰り返す**（段 1。見えるが小さな変更。Emacs のコメント「Define M-C-s and M-C-r like C-s and C-r so that the same key combinations can be used to repeat regexp isearches」） |
| `DEL`（`\177`） | `isearch-delete-char` | 割り当て（段 1） |
| `RET`・`<return>` | `isearch-exit` | `RET`・`C-m` を割り当て（段 1） |
| `C-g` | `isearch-abort` | 割り当て（段 1） |
| `C-u`・`M-0`〜`M-9`・`M--`（`isearch-allow-prefix`。`isearch.el:3119`・`3195-3270`） | `universal-argument`・`digit-argument`・`negative-argument`（`isearch-mode-map` には無く、`isearch-pre-command-hook` が前置引数のコマンドなら検索を終えない） | **検索を終えず、前置引数だけ積む**（段 1。§5.1 の規則。続く `C-s` が `count` を使う。見える変更） |
| `ESC ESC ESC` | `isearch-cancel` | 割り当て（段 7。実装済み） |
| `C-w` | `isearch-yank-word-or-char` | 割り当て（段 1） |
| 文字・`SPC`・`S-SPC` | `isearch-printing-char`（`(char count)`） | 暗黙の割り当て（§5.1。段 1） |
| `C-j`・`TAB` | `isearch-printing-char`（改行・タブを検索語へ） | 割り当て（段 1。Emacs と同じ） |
| `C-q` | `isearch-quote-char` | 割り当て（段 7。実装済み。決定は §6.7） |
| `C-y` | `isearch-yank-kill` | 割り当て（段 7。実装済み。決定は §6.7） |
| `M-y` | `isearch-yank-pop-only` | 割り当て（段 7。実装済み。決定は §6.7） |
| `M-n`・`M-p` | `isearch-ring-advance`・`isearch-ring-retreat` | 割り当て（段 7。実装済み。決定は §6.7） |
| `C-M-w`・`C-M-d`・`C-M-y`・`C-M-z`・`M-s C-e` | `isearch-yank-symbol-or-char`・`isearch-del-char`・`isearch-yank-char`・`isearch-yank-until-char`・`isearch-yank-line` | 割り当て（段 7。実装済み。決定は §6.7） |
| `M-c`・`M-s c`／`M-r`・`M-s r`／`M-s w`・`M-s _`・`M-s '`・`M-s SPC`・`M-s i` | `isearch-toggle-case-fold`・`isearch-toggle-regexp`・`isearch-toggle-word`・`-symbol`・`-char-fold`・`-lax-whitespace`・`-invisible` | 割り当て（段 7。実装済み。決定は §6.7） |
| `M-e`・`M-s e` | `isearch-edit-string` | 割り当て（段 7。実装済み。決定は §6.7） |
| `M-%`・`C-M-%` | `isearch-query-replace`・`isearch-query-replace-regexp` | 割り当て（段 7。実装済み。決定は §6.7） |
| `M-s o`・`M-s h r`・`M-s h l`・`M-s M-<`・`M-s M->` | `isearch-occur`・`isearch-highlight-regexp`・`isearch-highlight-lines-matching-regexp`・`isearch-beginning-of-buffer`・`isearch-end-of-buffer` | 割り当て（段 7。実装済み。決定は §6.7） |
| `C-h` ほか（`isearch-help-map`・`<f1>`・`?`） | `isearch-help-for-help` ほか | 割り当て（段 7。実装済み。決定は §6.7） |
| `C-\`・`C-^` | 入力法（OS の入力ソース） | 割り当て（`toggle-input-method`〔global〕・`isearch-toggle-input-method`・`isearch-toggle-specified-input-method`。実装済み。決定は §6.7） |
| `C-x \`・`C-x 8 RET`・`M-TAB`・マウス 2・貼り付け | 一時の入力法・文字名・補完・貼り付け | 対象外（OS の貼り付けは nem の仕様に合わせて別に決める） |

**確認できず**: 本文中の `isearch-other-control-char`・`isearch-other-meta-char`（旧い版にあった「割り当てのない制御文字を扱う」関数）は、**この版（master）に存在しない**。現行の仕組みは `isearch-pre-command-hook` の `search-exit-option`（上記）。Emacs マニュアルの該当節（gnu.org）は、規約により直列の取得が要るため今回は読んでいない（ソースで足りた）。

### 6.2 決定: 検索用のキーマップとコマンド

検索用のキーマップを **`isearch`**（Emacs の `isearch-mode-map` に相当）として登録簿の `keymaps` に置き、段 1 で次を割り当てる。コマンド名は Emacs と同じ。

| キー（`isearch`） | コマンド | 引数 | 振る舞い（今の実装と features §9 の表に同じ） |
|---|---|---|---|
| `C-s`・`C-M-s` | `isearch-repeat-forward` | `count`: integer=1（負は逆向き） | 次の一致へ。向きを替えたときは同じ一致から逆向き。検索語が空なら前回の語。失敗した後にもう一度で先頭から回り込む |
| `C-r`・`C-M-r` | `isearch-repeat-backward` | `count`: integer=1 | 前の一致へ（同上） |
| `DEL` | `isearch-delete-char` | なし | 検索語の最後の 1 文字（`C-w` で足した分は 1 まとまり）を消して始めた位置から探し直す |
| `RET`・`C-m` | `isearch-exit` | なし | 終える（ポイントは動かさない。マークを置く。結果を記録する） |
| `C-g` | `isearch-abort` | なし | 失敗している部分があれば成功するところまで削る。成功していれば始めた位置に戻ってやめる（`Quit`・鳴らす。記録しない） |
| `C-w` | `isearch-yank-word-or-char` | `count`: integer=1 | ポイントの語（語でなければ 1 文字）を検索語へ足す（Emacs の `isearch-yank-word-or-char` と同じ） |
| 文字・`SPC`・`S-SPC`・`C-j`・`TAB`・IME の確定列（暗黙） | `isearch-printing-char` | `text`: string, `count`: integer=1 | 検索語の末尾に足し、いまの一致の頭から探し直す。`C-j` は改行・`TAB` はタブ |

- 未割り当てのキーの規則: **`exit-and-process`**（検索を終えて、そのキーを普通に処理する）。**ただし前置引数のコマンドに当たるキー（`C-u`・`M-0`〜`M-9`・`M--` ほか global の割り当てが `universal-argument`・`digit-argument`・`negative-argument` を指すキー）は検索を終えない**（`isearch-allow-prefix` の既定 t。§5.1 の表）。`isearch-allow-scroll`・`isearch-allow-motion`・`isearch-yank-on-move` は既定の nil のとおり（スクロール・移動のキーは検索を終える。今の動き）。
- すべて `remote: write`・`rec: false`・`int: false`。戻り値は `null`（Emacs と同じ）。doc の頭に「検索中だけ」と書く。
- **入口の 4 つ**（`isearch-forward` など）は今のまま。検索を始めたとき `isearch` の状態を積む。
- 名前の出どころ: `isearch.el` の `isearch-repeat-forward`（行 2035）・`isearch-delete-char`（行 2592）・`isearch-exit`（行 1651）・`isearch-abort`（行 1934）・`isearch-yank-word-or-char`（行 2791）・`isearch-printing-char`（行 3333）。

### 6.3 状態が無いときに呼ばれたら

Emacs の挙動（`isearch.el` を読んだ）: `isearch-yank-kill`（行 2655）と `isearch-toggle-*`（行 2139）は `(unless isearch-mode (isearch-mode t))` で**検索を始めてから**動く。**ほかのコマンド（`isearch-repeat-*`・`isearch-delete-char`・`isearch-exit`・`isearch-abort`・`isearch-printing-char`・`isearch-yank-word-or-char`）には検索中かの確認が無い**（古い変数の値のまま動いて予期しない結果になる。ガードが無いのは意図ではなく未定義）。

**決定（nem）**: 段 1 の 7 コマンドは、検索中でなければ **誤り `isearch is not active`**（`call-command`・MCP・AI のツール・`M-x` のどこから呼んでも。状態は変えない）。段 7 で足す `isearch-yank-kill`・`isearch-toggle-*` は Emacs と同じく**文字列の前向きの検索を始めてから**効く。

**根拠と状態の寿命**: Emacs がガード無し（未定義）の所は、設計思想（AD-1: コマンドは外の口から構造化して呼ばれ、結果と誤りを呼び手へ返す）で決める。「検索中」の定義は §5.1 の `keyState` と同じ: **スタックの最上位にその型の状態があるときだけ**。`exit-and-process` で検索を終えた直後・`isearch-exit` のあと・`isearch-abort` のあとに呼べば誤り（検索から外に出た状態は含めない）。状態を終えるキーのコマンドが走っている間は、その状態は有効（`isearch-exit` の本体の中で `keyState` が取れる）。

### 6.4 キーボードマクロ（AD-2）

- 今の記録: **キー列ではなくコマンド**。`C-s foo RET` は終えたとき `search-forward {string:"foo"}`（正規表現なら `re-search-forward {regexp}`）として **1 つ**記録（features §9・commands.md §9.3）。向きを替えた・一周した検索は 2 つの呼び出し。失敗したまま抜けた検索・`C-g` は記録しない。
- **段 1 でもこれを変えない**。新しいコマンドは `rec: false`。検索中の `isearch-printing-char` などは個別に記録されず、`isearch-exit`（または検索を終えるキー）の結果として `record` が 1 回走る。
- 再生は構造化の `search-forward` で、検索の状態を使わない。

### 6.7 段 7 の決定（実装済み。Emacs の `isearch.el`・`replace.el` の master を読んだ）

利用者の指示「朝 9 時までに完全に仕様書通りに」（2026-12-03）により、§6.1 の「段 7」の行を全部実装した。判断は設計思想・Emacs の一次資料で決めた（利用者への確認は要らない）。

| 点 | 決定 | 根拠 |
|---|---|---|
| コマンド名 | Emacs と同じ（`isearch-cancel`・`isearch-quote-char`・`isearch-yank-kill`・`isearch-yank-pop-only`・`isearch-ring-advance`・`isearch-ring-retreat`・`isearch-edit-string`・`isearch-yank-char`・`isearch-yank-symbol-or-char`・`isearch-yank-until-char`・`isearch-yank-line`・`isearch-del-char`・`isearch-toggle-{case-fold,regexp,word,symbol,char-fold,lax-whitespace,invisible}`・`isearch-beginning-of-buffer`・`isearch-end-of-buffer`・`isearch-query-replace`・`isearch-query-replace-regexp`・`isearch-occur`・`isearch-highlight-regexp`・`isearch-highlight-lines-matching-regexp`・`isearch-help-for-help`・`isearch-describe-{bindings,key,mode}`）。いずれも `remote: write`・`rec: false`・`int: false`。`isearch-yank-kill` と `isearch-toggle-*` は検索中でなければ文字列の前向きの検索を始めてから効く（§6.3）。ほかは検索中でなければ誤り `isearch is not active`（ヘルプの 4 つは検索中でなくても使える） | `isearch.el` 576-690・2123-2201 |
| `ESC` の前置き | キー状態のキーマップに `M-…` の割り当てがあれば、`ESC` は Meta の前置きとして状態で引く（`ESC c` → `M-c`）。`ESC ESC ESC` は `M-ESC ESC`（keys §4.3）。`ESC` で始まる列が状態のキーマップの外のコマンドに当たったら、検索を終えてから処理する | keys §4.3・`exit-and-process` |
| `M-p`・`M-n` | Emacs の既定（`search-ring-update` = nil）どおり、履歴の語（文字列と正規表現は別の履歴。最大 16・重複は新しい方へ寄せる）にしてミニバッファで編集する（`isearch-edit-string`）。履歴は検索を終えるたびに更新する | `isearch.el` 3394-3417 |
| `M-e`・`M-s e` | 検索を一時やめ、ミニバッファ（問いは `[Regexp ]I-search[ backward]: `・初期値は検索語）で検索語を編集する。RET で、編集した語で同じ向き・方式のまま、いまの一致の頭（後ろ向きは末尾）から検索を続ける。空なら前回の語。`C-g` は `Quit`（始めた位置に戻る） | `with-isearch-suspended`（`isearch.el` 1695-1858） |
| 切り替え | `M-c`: 大小の区別を「検索語から決める」↔強制（現在の実効の反対）。`M-r`: 正規表現。`M-s w`・`M-s _`・`M-s '`: 語・記号・文字の折り畳み（互いに、また正規表現と排他）。`M-s SPC`: 空白のゆるい照合（文字列の検索と正規表現の検索で別のフラグ。**既定は Emacs のとおり、文字列の検索は「する」（`isearch-lax-whitespace` t）・正規表現の検索は「しない」（`isearch-regexp-lax-whitespace` nil）**。独立レビュー N5 で直した決定: 以前の「両方しない」「`[ \t\n]+`」は Emacs と違い、OS の性能の活用との対立も無いので認めない）。「する」のとき、検索語の空白の連なり 1 つが `search-whitespace-regexp` の既定 `[ \t]+`（空白とタブ。**改行を含まない**。`isearch.el` 118）に一致する。正規表現の検索では、`[...]` の中・逃がした空白・空白の連なりの後ろが `*`・`+`・`?`・`\{` のときは字面のまま（`regex-emacs.c` の `' '` の扱い）。`M-s i`: 見えない文字（nem に属性が無いので、フラグを切り替えるだけで結果は変わらない）。切り替えたら、いまの一致の頭（後ろ向きは末尾）から探し直す。エコーの頭に `Regexp `・`Word `・`Symbol `・`Char-fold ` を出す。大小・空白の切り替えは `[case sensitive]` などをエコーの後ろに出す | `isearch.el` 2123-2212 |
| 語・記号・文字の折り畳みの照合 | 語: Emacs の `word-search-regexp`（語を非語の連なりでつなぎ前後を語の境目に。`\b`・`\W+`）。記号: 前後が語の字（`_` を含む）でない一致（`(?<!\w)…(?!\w)`）。**文字の折り畳み: Emacs の `char-fold-to-regexp`（`char-fold.el`）と同じ表と照合**。表は Unicode の分解（1 段。UnicodeData の分解の欄）から Emacs の `char-fold--make-table` と同じ手順で作る: 書式タグの無い分解（正準分解）は字と列が互いに一致し、書式タグつき（互換分解。`<compat>`・`<noBreak>`・`<super>` など）は列→字だけ、分解の最初の字がさらに分解されるならその字からも元の字へ、結合記号を除いた列（`a` に対する `ä`）も元の字に一致する。既定の追加（`'` ⇄ 曲がった引用符、`"`、`` ` ``、`ß` ⇄ `ss`、`ι`・`υ` ほか）と除外（`и` に `й` を一致させない）。多字の列（合字 `ﬁ` ⇄ `fi`）は続きの字の照合（最後の字の合字の部分一致は、直前の操作が文字の入力・`isearch-del-char`・貼り付けのときだけ。Emacs の `isearch--lax-regexp-function-p`）。`char-fold-symmetric` は nil（既定）。ハングルの音節は表に無い。空白の連なりは、ゆるい照合なら `[ \t]+`、そうでなければ空白とその一致の表の列 | `isearch.el` 2215 以降・`char-fold.el` |
| 結果の記録 | 切り替えを使った検索は、実効の正規表現（先頭に `(?i)` か `(?-i)`）の `re-search-forward`・`re-search-backward` で記録する（再生しても同じ位置に着く）。使わなければ今までどおり | AD-2 |
| `C-y`・`M-y` | `C-y`: キルリングの先頭を検索語へ（検索語に大文字がまだ無ければ小文字にして足す。正規表現の検索では記号を逃がす）。`M-y`: 直前が `C-y`・`M-y` なら、足した分を取り消して（始めた位置から探し直す）ひとつ前の kill を足す。そうでなければ `C-y` と同じ。**`C-u M-y`（引数が `C-u` 1 つ）は `isearch-yank-from-kill-ring`**: 検索を一時やめ、ミニバッファ `Yank from kill-ring: `（キルリングの全部が候補で部分一致。空の RET は先頭。打った文字列もそのまま使える）で選んだ文字列を、`C-y` と同じに検索語へ足して検索を続ける（`C-g` は `Quit`）。**`isearch-yank-pop`**（直前が yank 系なら足した分を取り消してひとつ前の kill を足し、そうでなければ `isearch-yank-from-kill-ring`）も足した（Emacs にも割り当ては無い） | `isearch.el` 2640-2705 |
| `C-q` | 次の 1 打を字として足す（`C-q C-j` は改行・`C-q TAB`・`C-q RET` は `\r`）。数字 0〜7 は 8 進の字コード（**桁数に上限は無い**。8 進でない打が終える。終わりが `RET` なら捨て、ほかの打〔`SPC` を含む〕は字を足してから、その打を普通に処理する）。`count` 回足す | `read-quoted-char` |
| `C-M-y`・`C-M-w`・`C-M-z`・`M-s C-e`・`C-M-d` | 検索語へ、ポイント（後ろ向きは一致の末尾）の文字・語（`C-M-w` は記号＝語の字と `_`。`C-w` の語は `_` を含めない。features §9）・次の `char` の手前まで・行末まで（行末にいれば次の行の末尾まで）を足す。失敗している間は前に足した所の続きから。`C-M-d`: 検索語の最後の `count` 文字だけを消し、いまの一致の頭から探し直す（`DEL` と違い、ほかの操作は取り消さない） | `isearch-yank-internal`・`isearch-del-char` |
| `M-s M-<`・`M-s M->` | 先頭（末尾）から `count` 個目の一致へ。向きは変えない。負は反対側 | `isearch.el` 2081-2119 |
| `M-%`・`C-M-%` | 検索を終え（結果は記録しない）、検索語を `from` にして `query-replace`（`C-M-%` は `query-replace-regexp`）の `to` をミニバッファで尋ねる。ポイントは一致の頭（後ろ向きは末尾）へ。切り替えを使っていれば実効の正規表現で `query-replace-regexp`。**前置引数**: `C-u M-%` は語の境目に挟まれた一致だけ（引数 `delimited`）、負の前置引数（`M-- M-%`）は後ろ向きの置換（引数 `backward`。ポイントは一致の末尾へ）。Emacs は `M--` の `-` だけを後ろ向きにする（`-3` は語の境目）が、nem の前置引数は数なので、負の数を後ろ向きとして docstring の文に合わせる。読み取り専用のバッファでは誤り | `isearch-query-replace`（`isearch.el` 2399-2473） |
| `M-s o`・`M-s h r`・`M-s h l` | 検索を終えて、検索語（文字列は逃がした正規表現・切り替えは実効の正規表現）で `occur`・`highlight-regexp`・`highlight-lines-matching-regexp`（顔を尋ねる。既定 `hi-yellow`）を呼ぶ。**これらのコマンドと `unhighlight-regexp`・`occur-mode`・`occur-mode-goto-occurrence`・顔 `hi-yellow`・`hi-pink`・`hi-green`・`hi-blue` は nem に無かったので、Emacs と同名で足した**（`M-s o`・`M-s h r`・`M-s h l`・`M-s h u` を全体に割り当てる） | `isearch.el` 2475-2589・`replace.el` の `occur`・`hi-lock.el` |
| `occur` | 正規表現に合う行を `*Occur*`（`occur-mode`。`special-mode` の子。`RET`・`C-c C-c` で元のバッファのその行の最初の一致へ）に出す。見出しは `N match(es) for "re" in buffer: 名前`（一致が行より多ければ `N matches in M lines for …`）、行は `%7d:行の中身`。`nlines` で前後の行（`-` 区切り）。合う行が無ければ `No matches for `re'` をエコーに出すだけで何も作らない。戻り値は一致の数 | `replace.el` の `occur-engine` |
| `highlight-regexp`・`highlight-lines-matching-regexp`・`unhighlight-regexp` | バッファごとの強調（合う所・行を顔で塗る。見える行だけ照合する）。`unhighlight-regexp` は `regexp` を省くと全部外す。戻り値は正規表現・外した数 | `hi-lock.el` |
| ヘルプ | `C-h`・`<f1>`・`<help>` に続けて `C-h`・`<f1>`・`<help>`・`?`（`isearch-help-for-help`: 一覧を `*Help*` に出して次の 1 打 `b`・`k`・`m`・`?`・`q` を読む）・`b`（`isearch-describe-bindings`: `Isearch Mode Bindings:`）・`k`（`isearch-describe-key`: 次の 1 打を状態のキーマップで引いて説明）・`m`（`isearch-describe-mode`: `isearch-forward` の説明）。検索は続く。**`help-quit` は足さない**（help-for-help の中の `q` が一覧を閉じる） | `isearch.el` 489-549 |
| 入力法 | `C-\`・`C-^`: nem の入力法は OS の入力ソース（IME・キーボード配列。独自の入力法は持たない）。global の **`C-\` は `toggle-input-method`**: 引数 `method`（入力ソースの名前）を与える（`C-u C-\` は `Input method: ` で尋ねる）とその入力ソースに切り替え、無ければ IME の開閉を切り替える（誤り `No input method is available`・``Can't activate input method `名前'``）。isearch 中の **`C-\` は `isearch-toggle-input-method`**（切り替えて検索を続ける）、**`C-^` は `isearch-toggle-specified-input-method`**（検索を一時やめて、入力ソースの名前をミニバッファ `Input method: `〔補完・一致必須〕で選び、切り替えて検索を続ける）。Emacs の `toggle-input-method`・`isearch-toggle-input-method`・`isearch-toggle-specified-input-method` と同名で、同じ動き（入力法を切り替えて検索は続く） | `isearch.el` 656-657・`toggle-input-method`（`mule-cmds.el`） |
| 見えない文字（`M-s i`） | `isearch-toggle-invisible` は `isearch-invisible`（`search-invisible`）を切り替える。Emacs では `invisible` テキストプロパティ・オーバレイの範囲にある一致を検索に含めるかを決める（`isearch-range-invisible`）。**nem のバッファには `invisible` の範囲を作る口が無い**（`nem.*` に属性の API が無く、画面の折り畳み・隠しも持たない）ので、どの一致も常に見える。切り替えの状態・エコー（`[match also invisible text]`・`[match only visible text]`）は Emacs と同じで（**初期値は真**＝`search-invisible` の既定 `open`。1 回目の `M-s i` のエコーは `[match only visible text]`、2 回目が `[match also invisible text]`。`isearch.el` の `isearch-invisible`・`isearch-toggle-invisible`）、検索の結果が変わる場面が nem に無い（Emacs でも、見えない範囲の無いバッファでは結果が変わらない）。**簡約ではなく完全な動き**。nem が `invisible` の範囲を作る口を足すときは、その章がこの切り替えを結果に反映する | `isearch.el` の `isearch-range-invisible`・`isearch-toggle-invisible` |
| 対象外 | `C-x \`・`C-x 8 RET`・`M-TAB`・`<mouse-2>`・`xterm-paste`（一時の入力法・文字名・補完・貼り付け）。`isearch-complete` は足さない | §6.1 の「対象外」 |
| キー状態の拡張 | キー状態に `passesThrough`（割り当ての無いキーで終えず普通に処理する）を足した（再帰編集の状態のため。§7.4） | — |

### 6.5 共通仕様 `features.md` §9 の変更箇所

- 「**検索中のキー（必須）**」の表に **コマンド名の列**を足す（上の表。`C-M-s`・`C-M-r` は種類によらず繰り返す。`C-w`・`C-j`・`TAB` を足す）。「そのほかのキー」の行は「検索用のキーマップに無いキーは、検索を終えてから普通に処理する」。
- 「**モードのキー**」: `isearch` のキーマップ（検索の最中だけ）を足す。
- 「既知の保留」から `C-w` を消し、残りは段 7 の表（§6.1）へのリンクにする。
- `commands.md`: コマンド 7 つを足す（`generated/commands.md` に載る。`remote: write`・`rec: false`）。§9.2 の「記録しないもの」に `isearch-*` の全部を含める。§11.5（where-is）に「有効なキー状態のキーマップも引く」。
- `keys.md` §4.1 のキーマップの表に **`isearch`** を足し、§4.2 の引き順に「0. 有効なキー状態のキーマップ」。
- `concepts.md`: 「キーの優先順位」にキー状態を足す（キー状態があれば、キー状態のキーマップが先）。
- `generated/registry.json`・`generated/keys.md`・`generated/commands.md`: 実装の生成の道具で作り直す（手で直さない）。
- `js-api.md`（**API の版を上げる**。AD-5 界面 12）: `nem.bindKey(sequence, command, {keymap?, when?})`（第 3 引数の追加。省略は今のとおり `global`）と `nem.defineKeymap(name, {parent?, keys})`（§5.5）。`§3.2` の表・`§7`（互換の記録）に書く。built-in の JS は 1 バイトも変えない（既存の呼び出しは第 3 引数なしで動く）
- `keys.md` §4.1・registry の形（§5.2）: `keymaps` の行の任意の `when`（語彙 `prefix-not-integer`）。`generated/registry.json` の `keymaps` に新しい名前（反映の順序は §10）
- `commands.md`: `digit-argument` に引数 `digit`（§5.1）
- `conformance`: 台本の案は §10。

## 7. 章 2: query-replace・y/n・前置引数・マクロの `e`・補完（段 2）

### 7.1 query-replace（Emacs の `query-replace-map`）

**決定（設計思想による。利用者への確認は要らない）**: Emacs の `query-replace-map` は「答え」（`act`・`skip` など。コマンドではない）を引く（`replace.el:2788-2840`: 「The "bindings" in this map are not commands; they are answers.」）。これは Emacs の**内部の作り**で、nem には当てはまらない。設計思想（利用者の原文: 「キーバインドはコマンドに割り当てられるものと決めた。コマンドはJSからも呼ばれる…コマンドの実装がコアか、JSか、で別れる構造」）と AD-1・AD-2（ツール ＝ コマンド。プリミティブも含め、すべてをコマンドにする）により、**答えをコマンドにする**。**query-replace の各キーはコマンドに割り当てる**（キーバインドはコマンドへの割り当て）。

- 名前は答えの名前に `query-replace-` を付ける。**Emacs に無い名前の「追加」**で、違いの一覧の追加の項に載せる（9 個: `query-replace-act`・`-skip`・`-act-and-show`・`-act-and-exit`・`-automatic`・`-backup`・`-exit`・`-quit`・`-help`）。**見える面が増える**（`M-x` の補完・`apropos-command`・`describe-bindings`・AI のツールの一覧に出る。「見える差が無い」とは言わない）。キー（`y`・`n`・`!` など）を打ったときの**見える動き**は Emacs と同じ
- 追加の名前は、状態がある間だけ有効（ツールの説明に「query-replace 中だけ」と書く）。`remote: write`・`rec: false`・`int: false`

| キー（`query-replace`） | コマンド（Emacs の答え） | 備考 |
|---|---|---|
| `SPC`・`y`・`Y` | `query-replace-act`（`act`） | 置換して次へ |
| `DEL`・`n`・`N` | `query-replace-skip`（`skip`） | 置換せず次へ |
| `,` | `query-replace-act-and-show`（`act-and-show`） | 置換して留まる |
| `.` | `query-replace-act-and-exit`（`act-and-exit`） | 置換して終わる |
| `!` | `query-replace-automatic`（`automatic`） | 残りを全部 |
| `^` | `query-replace-backup`（`backup`） | 戻る |
| `RET`・`C-m`・`q` | `query-replace-exit`（`exit`） | 終わる（変更は残す）。`C-m` は `RET` と同じキー（isearch・minibuffer の割り当てに揃える。段 2 で決定） |
| `C-g`・`C-]` | `query-replace-quit`（`quit`） | `Quit`・終わる |
| `?`・`C-h`・`<f1>` | `query-replace-help`（`help`） | 答えの一覧をエコーへ（今は `?` のみ） |
| `e` | `query-replace-edit-replacement`（`edit-replacement`） | 置換する文字列を編集して、この一致をそれで置換して次へ（段 7。§7.4） |
| `E` | `query-replace-edit-replacement-exact-case` | `e` と同じ（nem に case-replace は無い） |
| `C-r` | `query-replace-edit`（`edit`） | 再帰編集に入る（§7.4） |
| `C-w` | `query-replace-delete-and-edit`（`delete-and-edit`） | 一致を消して再帰編集に入る |
| `C-l` | `query-replace-recenter`（`recenter`） | `recenter-top-bottom` |
| `u`・`U` | `query-replace-undo`・`query-replace-undo-all`（`undo`・`undo-all`） | 置換を取り消す |
| `d` | `query-replace-diff`（`diff`） | これからの置換を diff で出す |
| `C-v`・`<next>`／`M-v`・`<prior>` | `query-replace-scroll-up`／`-scroll-down` | 窓のスクロール |
| `C-M-v`・`M-<next>`／`C-M-S-v`・`M-<prior>` | `query-replace-scroll-other-window`／`-scroll-other-window-down` | ほかの窓のスクロール |

- **未割り当てのキー**: `exit-and-process`（状態を終え、そのキーを普通に処理する）。Emacs（`replace.el:3674-3682`: 未知のキーは `this-command` を `mode-exited` にして終え、`unread-command-events` へ戻して再入力する）に合わせる。**「1 字は鳴らして無視・複数字は終えて処理」とする実装は Emacs と違うので直す。見える変更**（§11 の ⑷）。
- 状態の結果の記録は今のまま: `query-replace {from, to, answers}`（answers は答えの文字列）。答えの文字（`y n , . ! ^ q`）は `answers` の語彙として**変えない**（AD-2・features §8）。語彙は段 7 で `u`・`U`・`e`・`r`・`w` を足した（§7.4。`e` の文字列は引数 `edits`、`r`・`w` の続きは `query-replace-continue`）。
- 状態が無いとき: 誤り `query-replace is not active`。

### 7.2 y-or-n-p

Emacs の `y-or-n-p-map`（`subr.el:4042-4065`）は `query-replace-map` の答えを remap して引く: `act` 系→`y-or-n-p-insert-y`、`skip`→`y-or-n-p-insert-n`、`backup`・`undo`・`edit`・`ignore`・`self-insert-command` など→`y-or-n-p-insert-other`（「Please answer y or n.」）、`quit`・`exit-prefix`・`[escape]`→`abort-recursive-edit`、`exit`→`y-or-n-p-insert-other`。nem のキーマップ **`y-or-n-p`**（答えの層を挟まず、キーを直接コマンドへ）:

| キー | コマンド | 備考 |
|---|---|---|
| `y`・`SPC` | `y-or-n-p-insert-y` | はい（Emacs と同名） |
| `n`・`DEL` | `y-or-n-p-insert-n` | いいえ（同名） |
| `C-g`・`C-]` | `keyboard-quit` | 質問を `Quit` で終える。Emacs の `y-or-n-p-map` は `quit`（`C-g`・`C-]`）を `abort-recursive-edit` にする。nem に再帰編集は無く、質問を終える見える動きが同じ（内部の構造の違い。`abort-recursive-edit` は足さない）。`C-]` は query-replace の `quit` と同じキー（段 2 の独立レビューで足した）。**`ESC` は割り当てない**: Emacs の `exit-prefix`・`[escape]`（GUI の `<escape>` キー）は、nem では `ESC` が Meta の前置き（keys §4.3。必須）なので別のキーにならない（`ESC` を割り当てると前置きの待ちになり質問は終わらない）。大原則（キーの意味は keys の仕様が決める）に従う |
| 未割り当て（既定） | `y-or-n-p-insert-other` | `Please answer y or n.` を出して質問を続ける（Emacs の `[remap self-insert-command]`・`ignore` と同じ見える動き） |

`y-or-n-p-insert-y`・`-n`・`-other` は Emacs と同名（追加ではない）。状態が無いとき誤り `y-or-n-p is not active`。`exit`（`RET`）は Emacs で `y-or-n-p-insert-other`: 既定の割り当てと同じ動き。

### 7.2.1 supersession-threat（外で書き換わったファイルの最初の編集の問い）

Emacs の `ask-user-about-supersession-threat`（`lisp/userlock.el`）は `read-char-choice` で `y`・`n`・`r`・`?`・`C-h` を読み、選択肢の外の字は捨てて待つ（files-state §3.3）。nem のキーマップ **`supersession-threat`**（キー状態。問いの途中だけ。`y-or-n-p` と同じ作り）:

| キー | コマンド | 備考 |
|---|---|---|
| `y` | `supersession-threat-yes` | そのまま編集する（問いの前のコマンドを実行し直す） |
| `n` | `supersession-threat-no` | 編集しない。誤り `File changed on disk: <パス>` |
| `r` | `supersession-threat-revert` | 読み直して編集しない。誤り `File reverted: <パス>` |
| `?`・`C-h` | `supersession-threat-help` | 説明を `*Help*` に出して問いを続ける |
| `C-g`・`C-]` | `keyboard-quit` | 問いをやめる（編集しない） |
| 未割り当て（既定） | `supersession-threat-other` | 何もせず問いを続ける（Emacs の `read-char-choice` は選択肢の外の字を捨てる） |

コマンドは nem 固有の名前（Emacs に同名は無い。Emacs は `read-char-choice` の答えを関数の中で比べる）。状態が無いとき誤り `supersession-threat is not active`。

### 7.3 前置引数・`e`・補完（§5.1 のとおり）

- 状態 `universal-argument`、`kmacro-repeat`、キーマップ `minibuffer-completion` を作る。`universal-argument`・`negative-argument`・`digit-argument` は `handleKey` を呼ばない。
- 未割り当てのキーの規則は §5.1 の表（`universal-argument`・`kmacro-repeat` は `exit-and-process`、`minibuffer-completion` は親の `minibuffer` へ）。`-` の条件（`when: prefix-not-integer`）・`digit-argument` の引数 `digit` も §5.1。
- 共通仕様の変更: `keys.md` §6（前置引数）・commands.md §2（`count`）・features §5（`call-last-kbd-macro` の `e`）に、状態のキーマップと名前を書く。

### 7.4 段 7 の決定（query-replace の残りの答え。実装済み）

- 名前は §7.1 のとおり答えの名前に `query-replace-` を付ける（Emacs に無い追加）: `-edit-replacement`・`-edit-replacement-exact-case`・`-edit`・`-delete-and-edit`・`-recenter`・`-undo`・`-undo-all`・`-diff`・`-scroll-up`・`-scroll-down`・`-scroll-other-window`・`-scroll-other-window-down`。`remote: write`・`rec: false`・`int: false`
- **`u`・`U`**: `u` は、いまの一致を `,` で置換して留まっていればそれを戻し、そうでなければ飛ばした一致を越えて最後に置換した所まで戻して（置換前の文字列を戻す）その一致をもう一度尋ねる。`U` はこれまでの置換を全部戻し（`Undid N replacement(s)`）、最初の一致を尋ねる。何も無ければ `Nothing to undo`＋鳴らす。戻せたときだけ `answers` に `u`・`U` を積む（**`answers` の語彙に `u`・`U` を足した**。構造化の再生も同じ）
- **`e`・`E`**: 質問を一時やめ、ミニバッファ（`Edit replacement string: `・初期値は今の `to`）で `to` を編集して、この一致をそれで置換して次へ。以降の一致もその文字列で置換する。`C-g` は質問ごとやめる（`Quit`）。nem に case-replace は無いので `E` は `e` と同じ。**`answers` には `e` として積み、編集した文字列は引数 `edits`（入れた順の配列）に積む**（再生は `e` のたびに `edits` の次の 1 つで `to` を替えてその一致を置換する。記録の `to` は編集する前の最初の文字列）
- **`C-r`・`C-w`**: 再帰編集に入る。nem に再帰編集は無かったので、キー状態 `recursive-edit`（キーマップ `recursive-edit`: `C-M-c` → `exit-recursive-edit`・`C-]` → `abort-recursive-edit`。割り当ての無いキーは終えずに普通に処理される）を足し、**Emacs と同名の 2 コマンド `exit-recursive-edit`・`abort-recursive-edit` を足した**（再帰編集の間だけ。無ければ誤り `No recursive edit is in progress`）。`exit` で質問に戻り（`C-r` は編集した位置にかかわらず、いまの一致の頭から探し直してもう一度尋ねる。`C-w` は一致を消した所に書いた物を「置換した」と数え、同じ質問のまま `y`・`SPC` で次へ）、`abort` は質問ごとやめる（`Quit`）。**記録（マクロ）**: 再帰編集に入る時点で、そこまでの分を 1 つの呼び出し `query-replace {from, to, answers: "…r"（`C-w` は `w`）}` として先に記録する。再帰編集の中のコマンドは、その後に順に記録される。`exit` の後の答えは `query-replace-continue {answers, edits?}` として記録する（`abort` は答え `q` を記録する）。再生は `answers` の `r`・`w` に着いたところで止まり（`w` は一致を消す）、再帰編集の中のコマンドが再生された後に、`query-replace-continue` が `exit` と同じに質問へ戻って続ける（止まっている置換が無ければ誤り `No query-replace is in progress`）。`query-replace-continue` は nem 固有の名前（`remote: write`・`rec: false`・`int: false`）
- **`C-l`**: `recenter-top-bottom` を呼ぶ。**`C-v`・`M-v`・`<next>`・`<prior>`**: `scroll-up-command`・`scroll-down-command`。**`C-M-v` ほか**: ほかの窓（無ければ誤り `No other window to scroll`）を同じコマンドでスクロールして元の窓へ戻る。いずれも質問を続け、`answers` に積まない
- **`d`**: これからの置換（いまの一致から範囲の終わりまで）を、行ごとの diff（`--- 名前`・`+++ 名前`・`@@ -行 +行 @@`・`-旧`・`+新`）にして `*Diff*` に出す（置換はしない。Emacs の `multi-file-replace-as-diff` の簡約版）。`answers` に積まない（結果を変えないので、再生でも同じ）。`C-l`・`C-v` などの再描画・スクロールも同じ
- **`delimited`・`backward`**: `query-replace`・`query-replace-regexp` の引数（Emacs の `delimited`・`backward`）。`delimited` は語の境目に挟まれた一致だけ（検索語を `\b…\b` の正規表現にして探す。置換の文字列は元の指定のまま）、`backward` は後ろ向きに（ポイント〔領域があれば領域の終わり〕から先頭〔領域の始め〕へ）一致を尋ねる。キーの前置引数（`C-u M-%`・`M-- M-%`）が呼ぶ（正の前置引数は `delimited`、負は `backward`）。尋ねる文は `Query replacing [backward ][word ][regexp ]… with …`。記録にも `delimited`・`backward` を残す
- **`ESC`（`exit-prefix`）**: Emacs でも `exit-prefix` は専用の処理を持たず「割り当ての無いキー」と同じ（`replace.el` 3674-3683）なので、nem も割り当てを足さない（質問を終えて `ESC` を普通に処理する）

## 8. 章 3: マウス・メニュー・窓・OS・JS（段 3〜6）

### 8.1 決定

- **マウスはキー事象にして keymaps に割り当てる**（キーバインドはコマンドへの割り当て。設計思想）。窓の層はマウスのメッセージを**位置つきのキー事象**に翻訳して中核へ流す（翻訳層。R5 の対象外にはしない）。
  - **位置つきの事象を通す方法**: キー名（`<down-mouse-1>`）は keymaps で引き、**事象の持ち物（窓の id・バッファ位置・押した位置 `start`・押した回数 `click-count`・修飾）は呼び出しの文脈（イベント）に載せ、コマンドの引数（`window`・`position`・`start`・`click-count`）に解決して**呼ぶ（AD-2: 解決済みの引数）。キー名だけを受ける入口 `handleKey(key)` は変えず、新しい入口 `handleEvent(event)`（キー名＋事象の持ち物）を足す。引き順・keymaps の引き・コマンドの呼び出しは `handleKey` と同じ内部を使う（キー名だけを渡す入口に位置を詰めない）。`handleEvent` の呼び元は窓の事象を中核へ渡す層だけ（R3 の許す呼び元に足す）。
  - **事象の名前と割り当て**（`global`。端末のバッファは `terminal` が先に引く）:

| 事象（キー名） | いつ | コマンド | 引数（事象から解決） |
|---|---|---|---|
| `<down-mouse-1>` | 押した | `mouse-drag-region` | `window`・`position`（窓を選び、ポイントを置き、マークを外し、引き始めの位置を覚える） |
| `<drag-motion-mouse-1>`（nem の事象名。Emacs は `mouse-drag-region` の中の読み取りのループで更新する） | 押したまま動いた（1 画面の更新に 1 回に束ねる） | `mouse-set-region` | `window`・`start`・`position`（引き始めから今の位置までを領域にする。離したときの `<drag-mouse-1>` と**同じコマンド**） |
| `<drag-mouse-1>` | 動いてから離した | `mouse-set-region` | 同上 |
| `<mouse-1>` | 動かずに離した | `mouse-set-point` | `window`・`position` |
| `<double-down-mouse-1>`・`<triple-down-mouse-1>` | 2・3 回目の押し | `mouse-drag-region` | `click-count` = 2・3（語・行の選択）。**語の規則は `forward-word` と同じ定義**（Emacs の `mouse-start-end` は語の構文で取る。`forward-word` と別の語の規則を持つ実装は寄せる。見える動きの食い違いは台本で確かめる） |
| `<wheel-up>`・`<wheel-down>`（縦） | ホイール | `mwheel-scroll` | `window`・`rows`（符号つき。表示行の単位。今は 3）。ポイントを窓の中へ寄せる（display.md §8） |
| `<wheel-left>`・`<wheel-right>`・`S-<wheel-up>`・`S-<wheel-down>`（横） | 横のホイール・Shift+ホイール | `mwheel-scroll` | `window`・`columns`（符号つき。今は 4。手の横スクロール。display.md §8・§3） |
| 端末のバッファ上の同じ事象 | | `terminal-mouse`（既存のコマンド） | `event`・`col`・`row`・`button`・`modifiers`（端末のアプリへ送る持ち物）と `window`・`position`・`start`。char モードのときだけ。キーの未割り当ての規則（§5.1。`terminal-char`）と同じに、`terminal-char` に割り当ての無い事象が呼ぶ。copy モードは上の global。端末の格子バッファの `mouse` の入口は消す（段 5 で実装済み。**決定**: 割り当てを 1 つずつ並べず、未割り当ての規則にした。修飾の組ごとに割り当てを並べずに済み、修飾は持ち物 `modifiers` で渡る） |
| ミニバッファ・モードラインのクリック | | `mouse-set-point`・`mouse-select-window` | `window` が窓の種類を決める（ミニバッファの窓ならポイントを置いてミニバッファを選ぶ。ミニバッファへの出入りは `mouse-select-window` の中） |

  - **更新の頻度**: ドラッグ中の `<drag-motion-mouse-1>` とホイールは、OS のメッセージごとでなく**1 画面の更新（フレーム）に最後の位置・合計の量 1 回**に束ねて `handleEvent` へ流す（一打ごとの処理で、コマンドの呼び出しが重くならない）。押さずに動くだけの事象は流さない（display.md §8 にホバーは無い）
  - **`rec`**: マウスのコマンドは `rec: false`（位置と窓の id は再生のたびに同じ場所を指さない。解決済みの引数で再現できる物だけを記録する AD-2 の趣旨）。外の口（MCP・AI）からは `window`・`position` を明示して呼べる（`remote: write`）。**決定（2026-12-03）: `rec: false`**。マウスを `rec: true` にして再生の失敗を誤りにする案は採らない（位置と窓の id は再生で安定せず、再生の失敗を誤りにしても利用者に直せる物が無い。マウスの結果は、押した先のコマンド〔ポイントの移動・領域・窓の選択〕が個別に残す記録で再現できる）
  - コマンドは `remote: write`・`int: false`。引数と戻り値（移った位置）と doc を持つ（A5）
- **メニュー項目は、コマンド名を呼ぶだけ**。メニューが独自処理を持つ実装は、同じにする（§4）。
- **窓のイベント**（閉じる・フォーカスの変更・D&D・OS 連携・コマンドライン・URL・OS のランチャーの項目）は、**対応するコマンドを名前で呼ぶ**: 閉じる→`delete-frame {frame}`／最後の 1 つなら `save-buffers-kill-terminal`（終了の問いを含む）、ファイルを開く→`find-file {path, line, column}`・`dired`、D&D→`find-file`（ファイル）／`insert`（文字）、共有→`share-region`、ドラッグ出し→`drag-region`。「開く要求」を直接処理する関数を呼ばない。
- **JS API**: 操作を行う `nem.*` は、**登録簿のコマンドを名前で呼ぶ**（AD-1）。JS から見える振る舞い（js-api.md §2.2 の誤りの出し方〔例外・エコーだけ・黙って〕・戻り値）は**今の仕様のまま**変えない（同梱の JS の見た目の同一条件）。

| API | 呼ぶコマンド | 呼び方 | 今の仕様との関係 |
|---|---|---|---|
| `nem.insert(text)` | `self-insert-command {text}` | **対話の経路**（打鍵と同じ `int` の呼び出し。electric・auto-fill が効く。前置きの途中ならキーとして解釈。読み取り専用はエコーだけ） | js-api.md §3.1・820 行の「`nem.insert` は `nem.call("insert")` と意味が違う」と**矛盾しない**: どちらも登録簿のコマンドを名前で呼ぶ（AD-1）。違いは呼び出しの種類（対話／非対話）と、呼ぶコマンド（`self-insert-command` と `insert`）。**「`nem.call` と同じ道」ではない** |
| `nem.gotoChar(n)` | `goto-char {position: n}` | 非対話 | commands.md の `goto-char`「範囲の外は丸める」・`nem.gotoChar`「黙って端に寄せる」と同じ。呼ぶ窓は「選ばれている窓のバッファ」（js-api §3.0）。台本で同じ結果を確かめる |
| `nem.findFile(path)` | `find-file {path}` | 非対話 | 誤りの出し方（エコーだけ）は今のまま |
| `nem.message(text)` | **`message {text}`**（新設） | 非対話 | 今のまま |
| `nem.setBufferText(text)` | **`set-buffer-text`**（新設。`remote: write`・`rec: false`） | 非対話 | 読み取り専用を外して全置換・取り消しの履歴を保つ、今の動きをコマンドにする |
| `nem.call`・`runCommand`・`keys`・`commands`・`bindKey` | （そのまま） | | 適合 |

  宣言系・読み取りの API は対象外（§2.1）。**`nem.insert` を経由する同梱の JS（`markdown.js`・`c-mode` など）の見た目は変わらない**（同じ経路・同じ electric）。

### 8.2 共通仕様の変更箇所

`keys.md`（マウス事象の名前〔上の表〕と §4.1 の割り当て・`handleEvent`）・`commands.md`（`mouse-drag-region`・`mouse-set-point`・`mouse-set-region`・`mouse-select-window`・`mwheel-scroll`・`message`・`set-buffer-text`・`share-region`・`drag-region`・`delete-frame {frame}`・`find-file {line, column}` を足す。いずれも Emacs に無い名前または引数の**追加**で、違いの一覧の追加の項に載せる）・`js-api.md`（`nem.insert` ほかが登録簿のコマンドを呼ぶこと〔上の表〕・`nem.bindKey` の第 3 引数・`nem.defineKeymap`。API の版を上げる）・`display.md` §8（マウス）・`platform.md`（メニュー・OS 連携）・`os-integration`。

## 9. 段階（優先順・試験・大きさ）

| 段 | 内容 | 試験 | 大きさ |
|---|---|---|---|
| **0** | 再発防止: 適合の機械検査（§3）・基線・検査自体の変異試験を回帰の先頭から走らせる | 検査が通る・新しい違反で失敗することを確かめる | 小 |
| **8a**（**段 1 より先**） | **宣言の土台**（§5.5）: `nem.defineKeymap`・`nem.bindKey` の第 3 引数・built-in `bindings.js` の読み込み順・今の全体・ミニバッファ・端末のキーの表の移し替え・起動の測定。段 1〜5 の新しいキーマップは最初から `bindings.js` に置く | 台本（起動直後の `M-x`・`C-g`・`C-x C-c`・`C-s`・付け替え・壊れた資源での起動の誤り）・registry の突き合わせ | **中〜大** |
| **1** | **共通の枠（キー状態・`keymaps.<名前>`・引き順の 0 番・`where-is`・`describe-key`・`when`）と isearch 7 コマンド**。割り当ては `bindings.js` に置く | isearch 一式・台本 07・20＋新しい台本（§10）・検査（キー名の直接比較・キーの入口の実装の基線の行を減らす）・registry の突き合わせ | **大**（共通の枠・引き順・`where-is` 系 4 つ・registry の `keymaps`・`when`・`nem.bindKey` の第 3 引数・見える変更 4 つ〔`C-M-s`・`C-j`/`TAB`・isearch 中の前置引数・query-replace の未割り当て〕に及ぶ） |
| **2**（先行実装済み。他の実装は未追従） | query-replace（コマンド 9 つ）・y-or-n-p・前置引数（`handleKey` の前半を消す）・`e` の繰り返し・補完のキーマップ。実装で決めた細部: `query-replace` に `C-m` を足す（`RET` と同じ）・`^` は置換を戻さない（今の動きのまま）・数字の後の `C-u` は数字の入力を終える・y-or-n-p を使う機能は nem にまだ無い | 台本 04（前置引数）・07・12・19＋回帰 | 中 |
| 3 | 1 打の読み取りの `C-g`・`SPC`・キー列の読み取りの判定を鍵の層の関数へ。1 打の読み取りの基底を「キーの意味を決めない読み取り」（`read-char`・`read-key-sequence`）に狭め、検査の R2 の対象外の名前にする | 回帰 | 小 |
| 4（決定: キーマップ `terminal-char`＝char モードのときだけ `terminal` の前に引く。エディタが取るキーは `null`（下位へ譲る印）、`C-y`・`S-<insert>` は `terminal-paste`、**割り当ても印も無いキーは端末へ送る**〔文字・SPC・IME の確定列は `terminal-send-string {text}`、それ以外は `terminal-send-key {key}`。呼んだキーが `key`〕。キー → バイト列の変換表は `TerminalKeys`＝キーの翻訳層〔R1 の恒久の免除。`C-g`・`ESC` も端末の入力として送る〕）| 端末のキーの振り分けを `terminal-char` のキーマップに・修飾の翻訳を鍵の層へ | 台本 14・19・端末の試験 | 小〜中 |
| 5 | マウス（キー事象化・`handleEvent`・§8.1）・メニュー・窓・OS 連携（共有・ドラッグ出し・OS からの open・プレビューを閉じる） | 撮影・合成のマウス・台本 22 | **大**（キー名の文法 keys §1 の拡張・端末のマウス・メニュー・共有・ドラッグ出し・OS からの open を含む） |
| 6 | JS API の直接操作をコマンド経由に・`message`・`set-buffer-text` を足す・使われていない言語モードの直書きを消す | 台本 18 | 小 |
| 7（先行実装済み。他の実装は未追従） | Emacs の isearch・query-replace の残りのキー（§6.1・§7.1 の「段 7」。決定は §6.7・§7.4）。**機能の追加で、AD-1 の是正ではない** | 台本 26b・27b | 中 |
| **8b**（段 5 の後。先行実装済み。他の実装は未追従） | `faces.js`（顔の既定。AD-5 の保留 E の解除）・機能のモードのキーを `bindings.js` の宣言へ・検査 R7 の基線を空にする | 台本・明暗の見た目 | 中 |

**各段の完了の条件**: 適合の検査が通り、基線の該当の行が減っている。**最後の状態**: 基線は**空**（恒久の例外という種類は無い。根拠が書ける例外は §2.1 の対象外の表に理由つきで置き、基線には置かない）。`read-char`・`read-key-sequence` の基底は、段 3 で名前を分けて R2 の対象外に置くので、基線に残さない（§2.1 の例外と基線が矛盾しない）。**いずれの実装も同じ段で直す**。段ごとの対象ファイル・基線の行は各実装の実装メモに置く。

**順序の注意（機械検査との関係）**: `spec-diff` 系の突き合わせ（registry の `keymaps`）は、新しいキーマップの名前が片方の実装にだけあるうちは「余分」（情報）として扱い、両方の実装が反映してから必須の食い違いにする。両方そろえてから共通の `registry.json` を作り直す（§10 の最後）。

## 10. 確かめ方（台本の案。`conformance/*.json`）

- **26-isearch-commands**（新規）: ① `C-s foo`・`C-s`・`DEL`・`RET` が今と同じ位置に着く（回帰）。② 検索中に `where-is {name:"isearch-repeat-forward"}` が `C-M-s`（commands.md §11.5 のキー名の文字の順で `C-M-s` が `C-s` より先）、検索外では `null`。③ 検索中に `call-command {name:"isearch-printing-char", args:{text:"x"}}` で語が足され、`isearch-exit` で抜ける。④ 検索外（終えた直後を含む）で `call-command {name:"isearch-delete-char"}` が誤り `isearch is not active`。⑤ **キー状態のキーマップへ割り当てを足す方法**（`nem.bindKey("C-n", "isearch-repeat-forward", {keymap: "isearch"})`）で、検索中の `C-n` が次の一致へ行く。⑥ 文字列の検索で `C-M-s` が次の一致へ行く。⑦ マクロ: `C-x ( C-s foo RET C-x )` の記録が `search-forward {string:"foo"}` 1 つ（台本 20 と同じ）。⑧ `C-u 3 C-s` が 3 つ先の一致へ行き、検索は終わらない（`isearch-allow-prefix`）。
- **27-query-replace-commands**: 各キーの割り当て・`where-is`・`call-command` での再現・状態が無いときの誤り・**割り当ての無いキーで状態を終えてそのキーが普通に処理される**。`y-or-n-p`: `y`・`n`・`C-g`・未割り当てで `Please answer y or n.`。
- **28-prefix-argument-commands**: `C-u 3 C-f` は `forward-char {count: 3}`・`C-u 3 -` は前置引数 3 のまま `-` が自己挿入される（`when: prefix-not-integer`）・`digit-argument {digit: 5}`・`M-5 M--` は −5・`C-u C-u` は 16。
- **29-mouse-events**: 合成のマウス事象（`handleEvent`）で、クリック・ドラッグ（途中の更新と離す）・ダブルクリックの語の選択（`forward-word` と同じ定義）・ホイールが、対応するコマンドの呼び出しとして記録される。
- **30-bindings-declaration**: 起動直後の割り当て・`nem.bindKey`/`nem.defineKeymap` での付け替え・`where-is`・壊れた built-in での起動の誤り。
- **registry の突き合わせ**: 共通の `registry.json` の `keymaps`（新しい名前・`when`）を比べる（必須の食い違い 0）。**順序**: 新しい `keymaps` の名前は、片方の実装が反映するまで「余分」（情報）。両方が反映してから、共通の `registry.json` を作り直し、必須の食い違いにする。
- **適合の検査**: 段ごとに基線が減る。最後は基線が空で通る。

## 11. 決定の細部・未決

| 点 | 決定 | 根拠 |
|---|---|---|
| キーマップの名前 | `isearch`・`query-replace`・`y-or-n-p`・`universal-argument`・`kmacro-repeat`・`minibuffer-completion` | 既存の `global`・`minibuffer`・`terminal` の命名（`-map` を付けない）に揃える |
| 割り当ての変更の口 | `nem.bindKey(sequence, command, {keymap?, when?})`（第 3 引数。省略で `global`）と `nem.defineKeymap(name, {parent?, keys})`。`global-set-key` は変えない。**API の版を上げ、`js-api` と §6.5・§8.2 に書く** | AD-1・AD-5（キーの割り当ては宣言）・A8 |
| 前置引数の `-` の条件 | キーマップの行の任意の `when: prefix-not-integer` | Emacs `simple.el:5516-5530`（`:filter`）。見える動きを Emacs と同じにし、`where-is` に条件を見せる（§5.1） |
| `digit-argument` の引数 | `digit`（省略でキーの数字）。`rec: false` | AD-2 の 5（前置引数は続くコマンドの引数に入る）・§5.1 |
| 状態のコマンドの `remote` | `write` | 既存の登録簿の分類 |
| 文字キーの暗黙の割り当て | keymaps に載せない。`describe-bindings`・`where-is` は範囲の 1 行で出す | 内部の作り（見える差は無い）。§5.1 |
| `C-M-s`・`C-M-r` | 検索の種類によらず繰り返す | `isearch.el` 605-606（見える変更 ⑴） |
| 検索外の呼び出し | 誤り `isearch is not active`。寿命は「最上位にその型の状態がある間」 | AD-1（呼び手へ誤りを返す）。Emacs はガード無し（§6.3） |
| 未割り当てのキーの規則 | §5.1 の表（isearch・query-replace・universal-argument・kmacro-repeat は `exit-and-process`。isearch は前置引数のキーを除く。y-or-n-p は `y-or-n-p-insert-other`） | Emacs `isearch.el:3195-3270`・`replace.el:3674-3682`・`subr.el:4042-4065`・`simple.el:5555`・`kmacro.el` |
| query-replace の答えをコマンドにする | **する**（`query-replace-act` ほか 9 個。Emacs に無い**追加**） | 設計思想（キーバインドはコマンドへの割り当て・AD-1・AD-2）。Emacs の「答え」は内部の作り。**見える面は増える**（`M-x`・`apropos-command`・`describe-bindings`・AI のツール）。動きは同じ |
| マウスをキー事象にして keymaps に | する。`handleEvent`・事象の持ち物はコマンドの引数に解決（§8.1） | AD-1・AD-2・A1・A8 |
| マウスの `rec` | `false`（**決定**） | 位置・窓の id が再生で安定しない。`true` にして再生の失敗を誤りにする案は採らない（§8.1） |
| `nem.insert` の写像 | `self-insert-command {text}` を対話の経路で。`nem.call("insert")` とは呼び出しの種類もコマンドも違う | js-api §3.1・820 行と矛盾しない（§8.1） |
| キーの割り当て・顔の既定の宣言を JS へ | **する**（段 8。`bindings.js`・`faces.js`）。宣言が読めなければ起動の誤り（コアに最小の表を残さない） | 割り当て: AD-5 と利用者の指示（2026-12-03）で保留 D を解除。顔の既定: AD-5 の本文（テーマは宣言）で保留 E を解除（利用者の指示には含まれない） |
| 宣言のキャッシュ | **決定（測定済み・写しは置かない）**: 起動から最初の打鍵が効くまでの中央値 0.71〜0.75 秒、最初の描画との差 0.1 秒未満。再測定の条件は §5.5 の 8 | §5.5 の 8 |
| マウスの事象の名前と窓の種類（段 5 の実装で決めた） | 事象名は keys.md §1.3 の表。本文でない領域は領域のキーを前に付けたキー列（モードライン `<mode-line> <down-mouse-1>`）、ミニバッファの入力は本文と同じ名前で `window` が 0。離した事象の位置は押した位置（動かずに離したとき）。2・3 回押しの離しと修飾つきのクリックは既定の割り当て無し（捨てる） | Emacs の `mouse.el`（`[mode-line down-mouse-1]`・`down-mouse-1` → `mouse-drag-region`・`drag-mouse-1` → `mouse-set-region`・`mouse-1` → `mouse-set-point`）。ミニバッファの窓は Emacs でも窓の 1 つ（`minibuffer-window`） |
| クリックと検索（キー状態） | 押す系の事象は、キー状態に割り当てが無ければ状態を終えて普通に処理する。ホイール・ドラッグ・離しは終えない（**見える変更**: 検索中にクリックすると検索が終わる。今までは検索が残ったままポイントだけ動いた） | §5.1 の `exit-and-process`。Emacs はクリックで検索を終える（`isearch-pre-command-hook`。ホイールは `isearch-scroll` の扱いで終えない） |
| マウスの 3 回押し | 押した行（改行を含む）を領域にする。3 回押しは 2 回押しの直後（2 回押しの時間の内・同じ窓・同じ位置）の 1 回押し | Emacs の `mouse-start-end`（mode 2 は行）。OS が 3 回目の押しを数えない場合も、3 回目は単独の押しとして届く（OS ごとの届き方は osdepend） |
| 本文でない所で押したドラッグ・離し | **事象にならない**（捨てる。誤りもビープも出さない）。押した所が窓の本文でなかった（モードライン・窓の外）ときは、押し始めの位置（`start`）が無いので、`<drag-motion-mouse-1>`・`<drag-mouse-1>`・`<mouse-1>` を作らない。押した事象（`<mode-line> <down-mouse-1>` など）は今までどおり窓を選ぶ。`mouse-set-region` の `start` を必須にした（§8.1）ままにして、呼び口で落とす（コマンドを直接呼んだときの検査は変えない） | 回帰（段 5・6 の独立レビュー）: モードラインを押したままマウスを動かすと、動くたびに「mouse-set-region: 引数 start が要ります」とビープが出た。Emacs でもモードラインの down-mouse-1 の後の動きで領域は作られない（`mouse-drag-mode-line` が扱い、`mouse-set-region` は呼ばれない。`mouse.el`） |
| Ctrl+ホイール・Alt+ホイール（見える変更） | 縦にスクロールしない（`C-<wheel-up>`・`M-<wheel-up>` などに既定の割り当てを置かず、捨てる）。段 5 より前は、修飾つきでも縦にスクロールしていた。Emacs の既定（`mwheel.el` の `mouse-wheel-scroll-amount`）は Ctrl＝`text-scale`（文字の大きさを変える）・Alt＝`nil`（何もしない）・Ctrl+Alt＝`global-text-scale`。nem に文字の大きさを変えるコマンドは無いので、Ctrl・Ctrl+Alt は割り当てなし（利用者が `nem.bindKey` で付ける）・Alt は Emacs と同じ（何もしない）。Shift は横スクロール（`mouse-wheel-scroll-amount` の `hscroll`）で変わらない | 大原則（操作はコマンド・キーは割り当て。割り当てのない事象は捨てる）・Emacs の `mwheel.el`（一次資料で確認: `mouse-wheel-scroll-amount` の既定 `(1 ((shift) . hscroll) ((meta) . nil) ((control meta) . global-text-scale) ((control) . text-scale))`） |
| メニュー・窓の閉じる・OS の open | `share-region`・`delete-frame {frame}`（最後の 1 つは `save-buffers-kill-terminal`）・`find-file {path, line?, column?}` を名前で呼ぶ。終了の前の対話の取りやめは `save-buffers-kill-terminal` が対話で呼ばれたときに行う | §8.1。呼び口に状態の判断を置かない（AD-1） |
| 段 2 の独立レビューで決めた見える変更 3 点 | ⑴ `C-u 5 6 C-u M-4` は 4 でなく **564**（`M-4` は `digit-argument`。数字の後の `C-u` は数字の入力を終えるだけで前置引数は 56 のまま、続く `digit-argument` は整数の引数に桁を足す。続くキーが普通の数字のキー `4` なら足さず、普通に処理する）⑵ `C-u -` の後の `-` は「Negative repetition argument」の誤りでなく、**符号を戻す**（`C-u-` の状態に戻る。Emacs の `negative-argument`: `(eq arg '-)` なら `prefix-arg` を `nil` にする）⑶ query-replace の undo の粒度は、**一致ごとに 1 つ**（`!` は残りの一致の数だけ戻す。Emacs の `replace.el:3375` は一致ごとに `undo-boundary`。以前は query-replace 全体が 1 つの undo） | ⑴⑵ `simple.el` の `digit-argument`・`negative-argument`（`universal-argument--mode`）。⑶ `replace.el:3375`。どれも Emacs に近づく変更 |
| **利用者の判断が要る点** | なし（上は全部、設計思想・AD-1・AD-2・AD-5・Emacs の一次資料から決まる）。**見える変更は 4 つ**: ⑴ 文字列の検索で `C-M-s`・`C-M-r` が「検索を終えて正規表現の検索を始める」でなく「繰り返す」 ⑵ 検索中の `C-j`・`TAB` が検索語に入る ⑶ 検索中の前置引数（`C-u`・`M-数字`）が検索を終えない ⑷ query-replace の割り当ての無いキーが「鳴らす」でなく「終えて普通に処理する」 | Emacs の一次資料 |
| 確認できなかった点 | 公式マニュアルのウェブ版は読んでいない（ソースで足りた）。`isearch-other-control-char` は現行にない（§6.1）。`describe-bindings` の範囲の出力は Emacs の実機で確かめていない | — |

## 12. 記録

- 追跡（逸脱の一覧・段の進み・基線・段ごとの対象ファイル・現状の違反の全数）は、**各実装の文書**に置き、この文書に書かない。この文書は、実装によらない規則・コマンド・キーマップ・段階の考え方だけを書く。
- 根拠にした一次資料: GNU Emacs `lisp/isearch.el`・`replace.el`・`subr.el`・`simple.el`・`kmacro.el`（master・2026-12-03 に取得して読んだ）、AD-1・AD-2・AD-5、`docs/spec/features.md` §9・§5、`keys.md` §4、`commands.md` §9・§11、`display.md` §8、`js-api.md` §3。

