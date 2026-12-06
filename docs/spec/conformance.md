# 揃っていることの確かめ方（適合）

各実装が仕様を揃えているかは、目で比べず**機械で確かめる**。2 つの段がある。

| 段 | 確かめること | 道具 | 規範 |
|---|---|---|---|
| 1. 登録簿の突き合わせ | 名前と形: コマンド・引数・設定項目・モード・キー・顔・外から呼べる集合 | `registry.json` ＋ `scripts/spec-diff.py` | **必須** |
| 2. 振る舞いの台本 | 振る舞い: 位置の単位・kill と yank・取り消し・前置引数・引数の検査・検索と置換・部分編集・文字コードと改行・バッファ名・窓・設定とモード・マクロ・レジスタ・外部操作の口・JS の API・キー | `docs/spec/conformance/*.json` ＋ 各版の台本の実行器 | **必須** |

どちらも、すべての実装がいつも基準を通っている状態に保つ。

- 実装の道具で registry.json を作り直したときは、差分がないことを確かめる。
- 台本の実行器は「全件合格」になっていること。

各実装は CI でこの 2 つを回す。実装の道具の具体は各実装の文書（osdepend・実装メモ）。

## 1. 登録簿の突き合わせ

### registry.json の形（`format: "nem-registry/1"`）

```jsonc
{
  "format": "nem-registry/1",
  "specVersion": "0.1.1",
  "implementation": "<実装の名前>",
  "commands": [{
    "name": "buffer-lines",
    "doc": "…", "returns": "…",           // 文言は比べない
    "returnType": "integer",               // 戻り値の型（比べる。下）
    "params": [{"name": "start", "type": "integer", "doc": "…", "required": false, "default": 1}],
    "implemented": true,                   // false なら「未実装: 名前」と答える骨格
    "recordable": false,                   // キーボードマクロに記録するか
    "interactive": true,                   // 対話で引数を集めるか（参考。spec-diff は比べない）
    "remote": "read",                      // read: 既定で外から呼べる / write: remote-allow-write のとき / never
    "keys": ["C-x C-f", "q (special-mode)"] // 参考（キーの比較は keymaps で行う）
  }],
  "options":    [{"name", "type", "default", "doc", "scope": "global|buffer", "group"}],
  "majorModes": [{"name", "parent", "lighter", "doc", "readOnly", "indent", "syntax", "preview",
                  "electricChars", "optionDefaults", "filePatterns", "keymap": [{"key", "command"}]}],
  "minorModes": [{"name", "lighter", "doc", "global", "derived", "keymap"}],
  "keymaps":    {"global": [{"key", "command"}], "minibuffer": [...], "terminal": [...]},
  "faces":      [{"name", "style": {"fg": {"indexed": 2} | {"named": "link"} | "#rrggbb", "bg", "bold", "italic", "underline", "strike", "dim", "inverse"}}],
  "hooks":      ["after-change-major-mode-hook", "after-save-hook", "find-file-hook", "<mode>-hook", ...],
  "remote":     {"read": [...], "never": [...]}
}
```

- 型の名前は `integer`・`string`・`boolean`・`array`・`object`・`any`。JSON Schema の名前と同じにしてある。
- `returnType` は戻り値の型。上の型の名前と `null` を `|` でつなぐ（例 `"string|null"`・`"object|string"`）。実装は表で決め、表に無いコマンドは `returns` が空なら `null`、あれば `any`（commands.md §11.0）。
- `remote.never` は**登録されたコマンドのうち**外から呼ばせないものだけ（`ui-key-event` など登録されていない名前は出さない）。
- JSON の書き方（空白・鍵の順・非 ASCII）は commands.md §3.3 の正規形。
- **各実装は同じ形の registry.json を出す道具を持つ**（必須）。
  - 出し方（実行ファイルのオプション・テスト用の実行器など）は固有。
  - 中身は、実装を画面なしで組み立て、同梱の JS を読み込んだ後の登録簿にする。
  - 利用者の init.js は読み込まない。

### 比べ方

```sh
python3 scripts/spec-diff.py docs/spec/generated/registry.json <比べる実装が出した registry.json> --allow <allow のファイル>
```

**MUST**（食い違うと終了コード 1）になるもの（`scripts/spec-diff.py` の冒頭の説明が正。ここはその写し）:

| 対象 | 比べる鍵 |
|---|---|
| コマンド | 欠け・引数の名前／`type`／`required`／`default`・比べる側にだけある**必須の**引数・`recordable`・`remote`・`returnType` |
| 設定項目 | 欠け・`type`・`default`・`scope`（範囲＝`global`／`buffer`） |
| メジャーモード | 欠け・`parent`・`readOnly`・`indent`／`syntax`／`preview` の有無・`optionDefaults`・`electricChars`・`filePatterns`（順は問わない） |
| マイナーモード | 欠け・`global`・`derived` |
| キー割り当て | 全体・ミニバッファ・端末・各モードの `キー → コマンド` |
| 顔 | 欠け・`style`（見た目） |
| フック | 欠け |
| 外から呼べる集合 | `remote.read`・`remote.never`（登録されたものだけ） |

比べないもの: `doc`・`returns`（説明の文言）・`lighter`・`interactive`・`keys`（コマンドの側の参考の列。キーは keymaps で比べる）・`group`。

**info**（報告するだけ）になるもの:

- 比べる側にだけあるもの（拡張は許す）
- 比べる側で未実装のもの

基準の側で未実装のものは比べない。

### 意図して違えるもの（allow）

OS 固有のものだけを、理由を添えて allow に書く。

```json
{
  "commands": [],
  "options":  ["grep-command"],
  "keys":     [],
  "modes":    [],
  "_why": {
    "grep-command": "既定値が OS で違う"
  }
}
```

allow は「未実装で困っている」逃げ道にしない。未実装のものは `implemented: false` で登録する。そうすれば info に出るので、そのまま進捗の一覧になる。

## 2. 振る舞いの台本

### 台本の形

`docs/spec/conformance/NN-名前.json`。1 本ごとに、新しいエディタで始める。

```json
{
  "name": "08-partial-edit",
  "doc": "部分編集: buffer-lines・search-lines・replace-text・apply-patch",
  "setup": {"files": {"a.txt": "text", "sjis.txt": "base64:k/qWew0K"}},
  "steps": [
    {"type": "日本語"},
    {"keys": "C-a C-k"},
    {"call": "buffer-lines", "args": {"start": 2, "count": 2}, "expect": "*scratch*: 2-3 行目 / 全 6 行\n2| two\n3| three\n"},
    {"call": "replace-text", "args": {"old": "o", "new": "0"}, "error": true},
    {"readFile": "a.txt", "expect": "<中身の base64>"}
  ]
}
```

### 実行器が守ること（必須）

1. **始まりの状態**
   - 台本ごとに、新しいエディタを組み立てる。
   - 同梱の JS を読み込み、AI のコマンドも登録する。
   - **隔離する**（2026-11-29）: 状態の置き場を与えない（利用者の状態の置き場を読みも書きもしない。macros.json・history.json・custom.json・compile-commands.json に触れない）。クリップボードは OS のものでなくメモリ上のもの（空から始まる）にする。OS の外へ文字を渡す口（`drag-region` のドラッグ出し・`share-region` の共有）も、同じメモリ上のクリップボードへ書く物にする（台本が `yank` で効果を比べる）。AI の鍵の環境変数 `ANTHROPIC_API_KEY`・`OPENAI_API_KEY`・`GEMINI_API_KEY`・`GOOGLE_API_KEY`・`XAI_API_KEY`・`OLLAMA_HOST` を消してから始める（利用者の環境で結果が変わらないように）。
   - 空の一時ディレクトリを作り、`setup.files` を置いてから `cd` でそこへ移る。一時ディレクトリの**最後の名前は台本の名前**（拡張子なし。例 `19-keys`）にする（Dired のバッファ名などが両版で同じになるように）。
   - いまのバッファは `*scratch*` で、中身を空、point を 0 にしておく。
   - 窓は本文 80 桁 × 20 行（display.md §4.2）。
2. **`setup.files`**: 値が `base64:` で始まれば、残りをバイト列として書く。ほかは UTF-8 の文字列として書く。サブディレクトリも作る。
   - **`setup.llm`**（2026-12-02）: 偽の提供元の返事 `{"/<ホスト><パス>": [返事, …]}`（例 `/localhost/api/chat`・`/api.anthropic.com/v1/messages`）。返事は `{"body": {…提供元の形…}, "status": 200, "delay": 秒, "hold": true}`（`hold` は返さない）。パスごとに順に使い、尽きたら HTTP 500。`/api/tags`（GET）は返事が無ければ `fake-model` 1 つ。実行器は `nem.generate` の送り口をこれに差し替え、**本物の通信をしない**（`setup.llm` が無い台本でも差し替えて、返事は 500 にする）。全実装が同じ規則で差し替える。
   - **`setup.llmKeys`**（同）: `{"anthropic": "test-key", …}`。実行器は資格情報の保管庫・環境変数を見ず、ここにある鍵だけを「設定済み」とみなす（無い台本では鍵は 1 つも無い）。LLM の設定（`llm.provider`・`llm.model.*`・`llm.ollama.host`）も利用者のものを読まず、空から始める（提供元の既定は端末内の提供元・ollama の接続先は `http://localhost:11434`）。
3. **段の種類**
   - `{"type": s}`: IME などで確定した文字列の入力。前置キーの途中なら、1 文字はキーとして扱う。
   - `{"keys": "C-x C-f"}`: キー列を 1 つずつ流す。キーの書き方は keys.md。語はキー名として読めればその 1 打、読めない修飾なしの語は 1 字ずつ（`C-u -1 C-f` ＝ `C-u - 1 C-f`。keys.md §1.1 の入力の読み方）。修飾つきで 1 キーに読めない語（`C-xy`）は誤りで、`"error": true` の段でだけ期待できる（何も打たない）。
   - `{"call": name, "args": {...}}`: 構造化して呼ぶ（対話しない）。
   - `{"sleep": ミリ秒}`: 主ループを回して待つ（タイマー・`nem.generate` の完了が届く。2026-12-02）。
   - `{"readFile": path}`: 一時ディレクトリからの相対パスのファイルを読み、中身を base64 にして `expect` と比べる。
   - `{"event": "<down-mouse-1>", "context": {…}}`: 位置つきの事象（マウス。keys.md §1.3）を `handleEvent` へ渡す。キー列の先頭が `<領域>`（例 `"<mode-line> <down-mouse-1>"`）ならその領域の事象。`context` は事象の持ち物（`window`・`position`・`start`・`click-count`・`rows`・`columns`。`window` を省くと選んでいる窓）で、コマンドの引数の名前に合う物が解決済みの引数として渡る。押す系の事象（`down-mouse` を含む名前）はキー状態を終える。結果は続く段（`call`・`keys`）で比べる。
   - `{"remote": {…}}`: 外部操作の口の 1 行（remote-mcp.md の要求のオブジェクト。例 `{"id": 1, "command": "point"}`）を、通信路を通さずに口の処理へ直接渡す。`expect` は**応答のオブジェクトを丸ごと**（`id`・`ok`・`result`・`error` など）比べる。許可（`remote-allow-write`）は台本の中で `set-option` で変える。
   - **`check`（どの段にも付けられる。2026-12-03）**: 段のすぐ後に、その効果を読む呼び出しの配列 `[{"call": 読むコマンド, "args": {...}, "expect": 値}, …]`（`readFile`・`remote` の項目も書ける）。段（`keys`・`type`・`event`・`sleep`・戻り値のないコマンドの `call`）の効果は、戻り値でなく状態に出る。それを**同じ段の中**で比べる（次の段に置かない）。項目は `expect` か `error` を必ず持つ（比べない項目は書かない）。項目は段と同じ規則で判定し、1 つでも外れればその段が FAIL（`FAIL <台本> #<段>: check[<k>]: …`）。読む手はコマンド（`point`・`buffer-string`・`current-message`・`window-list`・`frame-list`・`buffer-info`・`mode-info`・`get-option`・`buffer-lines`・`region` など。下の「全コマンドが台本から確かめられる」）。
4. **判定**
   - `"error": true` のとき: 誤りになれば合格。誤りの文言は比べない（文言そのものは必須。§2 の「文言の扱い」。比べ方は今後足す）。
   - `"expect"` の鍵があるとき: 戻り値を JSON の値として比べる。オブジェクトのキーの順は問わない。数は整数として比べる。**`"expect": null` は「null を返すこと」**の意味（記録していない段は `expect` の鍵そのものが無い）。
   - どちらも無いとき: 誤りにならなければ合格。
   - `keys`・`type`・`event`・`sleep` の段に `expect` は書かない（実行器は FAIL にする。効果は `check` で比べる）。`type`・`event`・`sleep` の段に `error` も書かない。`keys` の `"error": true` は、キー列が読めないこと（keys.md §1.1）を期待する段（合格したとき、その段は確かめを持つ）。
   - どの `call` の段でも、戻り値が registry.json のそのコマンドの `returnType` に合わなければ FAIL（`expect` の有無によらない）。
5. **`{tmp}` の置き換え**
   - 戻り値の文字列の中の一時ディレクトリのパスは `{tmp}` に置き換えてから比べる。
   - `args` の中の `{tmp}` は、一時ディレクトリのパスに置き換えてから渡す。
   - OS のパスの区切りが `/` でない実装は、比べる前に `/` にそろえてから置き換える（パスの表記は実装が決める。platform.md §2）。
6. **報告**: 落ちた段を `FAIL <台本> #<段の番号>: …` の形で出す。1 本でも落ちれば終了コード 1。

実行器の起動の仕方は各実装の文書による。

**起動の引数の台本**（`docs/spec/conformance/cli/*.json`。引数の列を渡して標準出力・標準エラー・終了コードを比べる別の形）は cli.md §12.1。この節の実行器（`docs/spec/conformance/*.json` だけを読む）は読まない。

### 台本の足し方

- 台本の `expect` は手で書かない。次の手順で作る。
  1. 段だけを書き、`expect` を `null` にしておく（記録の印。記録の後は実際の戻り値に置き換わる。戻り値が null の段は `null` のまま残り、「null を返すこと」を意味する）。
  2. 実装の実行器の記録の道具（`--record`）で基準の実装の結果を書き込む。書き込むのは `expect` の鍵がある段だけ（比べたくない段には鍵を書かない）。
  3. 書き込まれた結果を**目で確かめてから**コミットする。
- 結果がおかしければ、それは実装のバグである。台本を合わせずに実装を直す。
  - 例: 修飾の無い `SPC` で空白が入らなかった不具合は、この方法で見つかった（2026-11-29）。
- 未実装のコマンドは `"error": true` で書き、台本の `doc` にそう添える。実装したら記録し直す。
- **文言の扱い（必須／比べない）**: 台本に入る文言——コマンドの戻り値の文字列（`ok: …` など）・`buffer-lines`／`search-lines` の書式・`describe-command` の文・`*grep*`／`*compilation*`／`*AI*` の見出しと終わりの行・エコーの文言（誤りの文言を含む）——は**必須**（一字一句そろえる）。AI や外のエージェントが読む面だからである。それ以外の doc・説明・プロンプトの言い回しは比べない（揃えるのが望ましいが、互換の条件にしない）。この規則は commands.md §0・features.md §0 と同じ。
  - 理由: AI のツールの戻り値は、エージェントにとっての画面であり、両版で同じに見えるべきだから。

### 全コマンドが台本から確かめられる（必須。2026-12-03）

- AD-1: 全コマンドは対話なしで呼べ、台本・AI・外部操作から確かめられる。**エコー・窓・バッファの中身も、読む手はコマンド**（`current-message`・`window-list`・`frame-list`・`buffer-info`・`buffer-lines {buffer}`・`buffer-string`・`mode-info`。複合の確かめは `eval-expression`）で、台本の `call` で読んで `expect` と比べる。**実行器に「エコーを読む段」「窓を読む段」は要らない**（読めないことを台本に足せない理由にしない。読む手が足りなければ、足すのはコマンドで、実行器の段ではない）。観測できない効果は、実装の欠陥（観測の口の不足）として直す。「確かめられないから数えない」とは書かない。
- **「走った」と「確かめた」は別**。「走った」は本体に入ったこと（誤りになる呼び出しも、引数の検査を通って本体に入れば入ったと数える）。「確かめた」は次の全部を満たすこと。
  1. **`setup` の外の段**で本体に入った（始まりの状態・`setup.home` の読み込みの間に入ったものは数えない）。
  2. その段が**自分で確かめを持つ**: `call` の `expect`・`error`、`readFile`・`remote` の `expect`、または `check`。`keys`（読めないキー列の `error` を除く）・`type`・`event`・`sleep` だけの段は確かめを持たない（効果は `check` で同じ段の中で比べる。次の段の `expect` は数えない）。`check` の項目が本体に入れたコマンドも、その項目が `expect`・`error` を持つので確かめたもの。
  3. その段が合格した（外れた段・外れた台本のコマンドは確かめていない）。
- 各実装の実行器は、台本の実行中に**段が本体に入れたコマンドの名前**（キー・`call`・JS・外部操作・マクロの再生のどの経路でも）と、それを**確かめた**かを集めて書き出せる（必須。道具の具体は固有）。
- 登録簿の**実装済みのコマンドは、どれも少なくとも 1 つの台本で確かめられる**（登録簿の全コマンドの名前から、確かめた名前を引いて 0 件であること。各実装の CI が機械で確かめる）。落ちた台本があっても数える（その台本のコマンドは「確かめていない」）。OS の外へ出るもの（外のコマンド・端末・子プロセス）は、台本の中で閉じる形（`echo`・`sort`・偽の提供元〔`setup.llm`〕）で呼ぶ。実行器ごと終わるコマンド（`save-buffers-kill-terminal`）は、未保存のファイルを作って尋ねさせ、`no` と答えて続ける。
- 新しいコマンドを足したら、同じ変更で、**効果を比べる台本の段**に足す（呼ぶだけの段は「走る」にしかならない）。

### いまの台本（53 本）

| 台本 | 確かめること |
|---|---|
| 01-position-units | 位置は 0 始まりの書記素（grapheme）単位、行は 1 始まり、範囲外の goto-char は端に寄せる |
| 02-motion-and-kill | C-p C-e・C-a C-k（行の中身 → 改行）・C-y・kill の結合 |
| 03-undo | 連続する文字入力は 1 つの取り消し単位、insert は別の単位、SPC は空白 |
| 04-prefix-arg | C-u 3・C-u（4）・C-u C-u（16）、端を越える移動は誤り |
| 05-mark-region | C-SPC・M-w で領域が解ける・set-mark・C-w |
| 06-args-validation | 型違い・必須の欠け・知らない引数・知らないコマンドは誤り、null は省略と同じ、call-command は入れ子にできない |
| 07-search-replace | search-forward の count・re-search-backward・見つからなければ誤りで point は動かない・query-replace の answers・ICU の後方参照 `$1` |
| 08-partial-edit | buffer-lines・search-lines の書式、replace-text は 1 か所に限る（all で全部）、apply-patch の照合 |
| 09-files-coding | CRLF・CP932・BOM 付き UTF-8 の判定と保存、無いファイルを開く、set-buffer-file-coding-system |
| 10-buffers-windows | 同じ名前のファイルは `<2>`、相対パスはいまのバッファのディレクトリから、窓の分割と選択、kill-buffer |
| 11-options-modes | 設定項目の型の検査・ファイル名からのモード・モードの既定値・マイナーモードの arg・読み取り専用 |
| 12-macros | マクロは `{name, args}` の列、既定値の引数は省く、count で繰り返す、名前付け |
| 13-registers-misc | レジスタ（位置・文字列）・forward-word・未実装のコマンドは誤り |
| 14-remote-surface | where-is・apropos-command・completing-read-candidates の形 |
| 15-patch-dashes | apply-patch: 塊の中の `--- x`・`+++ x` は中身・塊の間のファイルの見出しは飛ばす・ずれは元の行で数える（2026-11-29） |
| 16-coding-names | describe-coding-system の name を set-buffer-file-coding-system が受ける・BOM 付き・revert-buffer は指定した文字コードを覚え、ほかは判定し直す（2026-11-29） |
| 17-remote-protocol | 外部操作の口: 1 行 1 JSON の応答の形・既定は読むだけ・`call-command` で包んでも never を通さない・整数でない数は誤り（数の検査は許可の後） |
| 18-js-api | JS の API: `nem` と `ne` は同じ・`platform`・`call`・`defineCommand`・例外の伝わり方 |
| 19-keys | キーの処理: ESC は Meta の前置き・前置きの途中の C-g・`M-C-` の正規化・モードの 1 文字キー（IME の経路） |
| 20-macros-isearch | マクロ: isearch の結果は `search-forward {string, count}` で記録する・isearch の中の C-g は検索を取り消すだけで何も記録しない・向きを替えた検索は再生して同じ位置に着く 2 つの呼び出しで記録する（2026-11-30） |
| 21-search-case | 大文字小文字: 小文字だけなら区別しない・大文字があれば区別する・エスケープの文字（`\S`・`\W`）は数えない |
| `22-display` | 画面（display.md）: 折り返しの上下の移動・保つ桁は表示の桁・`truncate-lines`・`line-move-visual`・行番号の切り替え。表の桁揃えと印は画面だけなので台本に入らない（§3 で確かめる） |
| `23-indent` | C 系の字下げ（options-modes.md §4.2）: C・C++・Java・「;」の無い JavaScript・ほかの言語の字下げを消して 1 行ずつ TAB、打つ流れの `electricWhen`（`:`・`{`）と `C-u 3 :` |
| `24-js-engine` | JS エンジンの作りに依らない振る舞い（conformance-js-engine.md・2026-12-03）: 入れ子の中の `async` の即時の失敗は null で、一番外が戻るときにエコー・入れ子の同期の失敗は外の JS の例外・型付きの引数の橋の端の値（`gotoChar("x")`・`gotoChar(1.7)`・`message(undefined)` は TypeError）・戻り値が小数のコマンドは null・大域に Web の名前（`window`・`setTimeout` など）が無い・`nem === ne`・`console` は `log`・`error` だけ。エンジンのメッセージは比べない |
| `24-version` | `version`（features.md §22）: 引数なしで呼べて戻り値が `string`、`spec <nem.specVersion>` を含む（commit・日時・場所はビルドごとに違うので全文は比べない） |
| `25-js-generate` | `nem.generate`（js-api.md §3.11・2026-12-02）: 送る前の検査の順と文言・`js-generate`・偽の提供元（`setup.llm`）との往復（ollama・anthropic・openai・grok・gemini）・送信のエコー・`sleep-for` の間の完了・同時 4 件・tag と `C-g` と `load-file` の取り消し・鍵が漏れない。（24 は `24-js-engine`・`24-version`） |
| `25b-js-generate-nokey` | `nem.generate`: 鍵が無いときの棄却の文言（`setup.llmKeys` なし） |
| `26b-isearch-extra-keys` | isearch の残りのキー（ad1-commands §6.7）: `M-s SPC`（ゆるい空白）・`C-q`・`C-y`・`M-c`・`M-s r`・`M-s w`・`ESC ESC ESC`・`C-M-y`・`C-M-d`・`M-s C-e`・`M-s M->`・`M-s M-<`・`M-s o`（occur の一覧）・`M-%`（検索から置換へ）・`highlight-regexp`・`unhighlight-regexp` |
| `26c-isearch-extra-more` | isearch の残りのキー（続き。ad1-commands §6.7）: `M-p`（履歴をミニバッファで編集して続ける）・`M-s _`（記号）・`M-s '`（文字の折り畳み）・`M-s w`（語）・`C-M-z`・`C-h b`・`C-h C-h` の画面（割り当ての無いキーは鳴らして続け、`q` で閉じる）・検索外の呼び出しは誤り・`help-quit` |
| `27b-query-replace-extra-keys` | query-replace の残りのキー（ad1-commands §7.4）: `u`・`U`・`e`・`C-r` と `C-M-c`・`C-]`・`C-w`・`d`（diff）・`C-l`・`C-v`・状態が無いときの誤り |
| `26-packages` | パッケージ（js-api.md §3.12）: `nem.features()`・`nem.specVersion`・同梱の JS の記録と行の鍵の順・`list-packages`・`describe-package`。読み込みの順・`-q`・`package-load-list` は実行器の `setup.home`・`setup.args`（未）が要るので、実装の検査で確かめる |
| `31-js-api-commands` | JS の API が登録簿のコマンドを呼ぶこと（ad1-commands §8.1）: `nem.insert` はキーの割り当てを引かず `self-insert-command`・`nem.gotoChar` は `goto-char`（範囲外は丸める）・`nem.message` は `message`・`nem.setBufferText` は `set-buffer-text`（いまのバッファを変えない・読み取り専用でも書く）。読み取り専用で `nem.insert` はエコーだけ（例外にならない） |
| `35-decided-c` | 2026-12-03 に決定した手: 改行の判定（最初の 3 つの改行。files-state §3.2）・ファイルのバッファの `set-buffer-text` は変更あり・`set-buffer-modified-p`・mark ring（`C-u C-SPC`。concepts §4.2）・`*Messages*`（同じ文言は `[N times]`） |
| `36-search-regex-backward` | 後ろ向きの正規表現（`re-search-backward`・`C-M-r`。features §9）: 一致の終わりがポイント以下のうち頭が最も後ろのもの（重なる一致・ポイントの先へ伸びる一致を採らない・`^`・空の一致・``・先読み・複数行・count）・`re-search-forward` の空の一致・isearch の記録（始めた位置の空の一致・空の一致を重ねた検索は `forward-char`・`backward-char` を挟んで再生で同じ位置に着く。commands §9.3） |
| `29-mouse-events` | マウスの事象（ad1-commands §8.1・keys.md §1.3）: 事象名（`<down-mouse-1>` ほか）が `mouse-*`・`mwheel-scroll` に引かれる（`describe-key-briefly`）・押す・ドラッグ・離す・2 回押しの語・3 回押しの行・離しで領域が消えない・修飾つきのクリックは捨てる・押す系の事象は isearch を終える・窓の指定の誤り・ホイールの縦 |
| `36-isearch-final` | isearch・query-replace の残りの決定（ad1-commands §6.7・§7.4）: `C-q` の 8 進（桁数に上限なし・`RET` は捨て、ほかの打はその打として処理する）・`C-u M-y`（キルリングから選ぶ）・`C-u M-%`（語の境目に挟まれた一致だけ）・`M-- M-%`（後ろ向きの置換）・`query-replace` の `delimited`・`backward`・文字の折り畳み（Emacs の `char-fold` の表。合字 `ﬁ` と `fi`・最後の字の部分一致・字の続きの折り畳み〔`naive` が `naïve`・`ffi` が `ﬃ`〕）・`C-u 4 M-y` は選ばない・`M-s i` の 1 回目は `[match only visible text]` |
| `37-query-replace-macro` | `query-replace` をキーボードマクロに記録して再生すると元の操作と同じ結果になる（ad1-commands §7.4）: 置換する文字列の編集 `e`（`answers` の `e` と `edits`）・再帰編集 `C-r`・`C-w`（`answers` の `r`・`w` と `query-replace-continue`） |
| `38-query-replace-independent` | `query-replace` の応答と再生（独立。どの段も本文を入れ直して始める）: `answers` の `y`・`e`・`r`・`w` と `query-replace-continue`・`d`（置換せず `*Diff*`・記録しない）・キーボードマクロの記録（`kbd-macro-contents`）と再生（`C-x e`）の結果が元の操作と一致する |
| `30-doctor` | 同梱の `doctor.js`（js-api.md §7.8）: 画面の文言・送信・待ち・改行・失敗・取り消し。偽の提供元（`setup.llm`） |
| `50-cov-isearch-query-replace` | isearch・query-replace の残り（ad1-commands §6.7・§7.4）: `isearch-describe-key`（`C-h k` の次の 1 打を引いて `*Help*`・検索は続く）・`isearch-describe-mode`・`query-replace-edit-replacement-exact-case`（`E`）・`query-replace-scroll-other-window`／`-down`（`C-M-v`・`C-M-S-v`。窓が 1 つなら `No other window to scroll`）。検索の外の `isearch-describe-key` は次の 1 打を待つ（`C-g` で止める） |
| `51-cov-editing` | 編集: `kill-word`・`backward-kill-word`・`delete-char`・`open-line`・`delete-region`・`exchange-point-and-mark`・`mark-paragraph`・`fill-paragraph`・`dabbrev-expand`・`comment-line`／`comment-dwim`（コメントの書き方が無ければ誤り）・`keyboard-escape-quit`・`yank-pop`（直前が `yank` でなければ誤り） |
| `52-cov-windows-frames-buffers` | 窓・フレーム・バッファの一覧: `split-window-right`・`delete-window`・`make-frame`・`other-frame`・`find-file-other-frame`・`switch-to-buffer-other-frame`・`dired-other-frame`・`frame-list`・`delete-frame`・`delete-other-frames`・`pwd`・`create-file`・`project-info`・`list-buffers`・`buffer-menu-mode`・`buffer-menu-this-window` |
| `53-cov-help-customize` | ヘルプと customize: `describe-mode`・`describe-option`・`describe-key-briefly`・`help-for-help`・`help-with-tutorial`・`list-options`・`customize` 系（`-next`・`-previous`・`-refresh`・`-set`・`-reset`・`-group`・`-option`・`-mode`・`-external-tools`） |
| `54-cov-macros-minibuffer` | キーボードマクロ・キー割り当て・ミニバッファ: `kmacro-start-or-end`（F3・F4。何も記録せずに終えるとマクロは無くなる）・`kmacro-end-or-call-macro`・`describe-kbd-macro`・`global-set-key`・`local-set-key`・`minibuffer-complete`・`-complete-word`・`-completion-help`・`minibuffer-history`・`previous-history-element`・`next-history-element`・`clear-minibuffer-history` |
| `55-cov-modes-markdown` | モードのコマンドと markdown: `c-mode`・`c++-mode`・`java-mode`・`js-mode`・`swift-mode`・`text-mode`・`prog-mode`・`special-mode`・`c-insert-block`・`markdown-insert-*`・`markdown-next-heading`／`-previous-heading`・`markdown-toggle-checkbox`・`isearch-backward-regexp`・`yank-pop`・`drag-region`・`siri`・`share-region`・`preview-buffer`（表示側が無ければ誤り） |
| `56-cov-dired` | Dired: `dired-mode`・`dired-next-line`・`dired-previous-line`・`dired-flag-file-deletion`・`dired-unmark`・`dired-do-flagged-delete`（`confirm: true` が要る）・`dired-sort-toggle-or-edit`・`dired-find-file`・`dired-up-directory`・`dired-do-copy` |
| `57-cov-compile-grep` | compile・grep: `compile`（`echo`）・`recompile`・`kill-compilation`（走っていなければ誤り）・`grep`・`grep-mode`・`compilation-mode`・`completion-list-mode`・`compile-goto-error`・`compilation-next-error`／`-previous-error`・`next-error`・`previous-error`。見出しの長さが一時ディレクトリで変わるので point でなく `buffer-info` の行・桁で比べる |
| `58-cov-ai-llm` | AI・LLM: `llm-list-models`・`llm-set-model`・`ai`・`ai-status`・`ai-stop`・`llm-set-api-key`・`doctor-new`・`customize-save`（保存先が無ければ誤り）。偽の提供元（`setup.llm`） |
| `59-cov-shell-terminal-misc` | 外のコマンド・端末ほか: `shell-command`・`shell-command-on-region`・`shell`・`terminal`・`terminal-send-string`・`-send-key`・`-paste`・`-copy-mode`・`-char-mode`・`-interrupt`・`-mouse`・`-screen`・`tetris` 系・`package-menu-describe-package`・`occur-mode`・`occur-mode-goto-occurrence`・`y-or-n-p-insert-other`・`save-buffers-kill-terminal`（未保存があれば尋ね、`no` で続く） |
| `60-cov-effects` | 効果を比べる段（全コマンドが台本から確かめられる）: `cd`・`pwd`・`describe-bindings`・`describe-key`・`describe-key-briefly`・`help-for-help`・`list-options`・`customize-refresh`・`customize-mode`・`global-set-key`／`local-set-key`（`where-is` で比べる）・`keyboard-escape-quit`（領域の解除）・`drag-region`（実行器はドラッグ出し・共有をメモリ上のクリップボードへ書く。`yank` で読む）・`scroll-left`／`scroll-right`（窓の `hscroll`）・`dired-mode`・`grep-mode`・`occur-mode`・`buffer-menu-mode`・isearch の向きと正規表現（`C-r`・`C-M-s`・`C-M-r`・`M-r`・`C-M-z`・`C-h C-h`）・`kill-buffer`・`sleep-for`・`llm-select-provider`・`version`（文字列）・`terminal-send-string`（端末でないバッファでは誤り）・Tetris（駒は `Math.random` で決まるので、台本の `eval-expression` の中で固定して比べる） |

### これから足す台本（未着手）

- 端末: terminal-screen の形、制御列の解釈。疑似端末（PTY）を使わずに、エミュレータに列を食わせる段 `{"terminal-feed": "..."}` を足す。
- 色付け: 顔の割り当てを読むコマンドが要る（未実装）。
- JS: 18-js-api の続き。`load-file` で user package を読み込み、モード・フック・`setFace` など残りの `nem.*` の振る舞いを確かめる。
- 50〜59 は「全コマンドが台本から確かめられる」ための台本で（呼ぶだけでなく、効果を `check` で比べる）、各コマンドの細かい振る舞い（Dired の並び・compile の画面・端末の制御列・Tetris の動き）の台本は、これから足す。

## 3. 画面の確かめ（参考）

画面は OS で描き方が違うので、台本では比べない。各実装で撮影の台本を持ち、AI が自分で撮って確かめる。

- 撮影の道具は、台本の JS を流して画面を画像に書き出す（具体は各実装の文書）。
- 撮影の台本の JS は `nem.*` の API で書く。そのため、同じものをどの実装でも流せることを目標にする。
