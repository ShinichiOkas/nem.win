# 提案: 見た目まで機械で比べる適合の口（nem.mac に足す物）

目的: 合格の中心の条件「Mac で作った JS が、1 バイトも変えずに、見た目も含めて同じに動く」（architecture-win.md）を、目でなく機械で確かめる。今の適合（conformance.md）は戻り値とバッファしか比べず、§2「これから足す台本」に「色付け: 顔の割り当てを読むコマンドが要る（未実装）」とある。ここに書く物を nem.mac に足し、期待値は nem.mac で `swift run nem-spec --conformance --record` により記録する（conformance.md §2 の手順のまま）。比べるのは**顔の名前と格子の文字**で、色の実際の値・フォント・画素は比べない（platform §1 で固有）。

## 1. 読み出しのコマンド（3 つ。どれも returnType を registry に載せ、remote は read、recordable は false）

### 1.1 `buffer-faces {buffer?: string, start?: integer, end?: integer}` → array
- 色付けの結果（options-modes §3.2〜§3.5）を区間で返す。`buffer` の省略はいまのバッファ、`start` の既定 0、`end` の既定はバッファの長さ。位置は書記素（0 始まり）。
- 答える前に、`end` までの行の色付けを済ませる（jit-lock の「見えている最後の行まで」に頼らない）。
- 形: `[{"start": 0, "end": 3, "faces": ["type"]}, …]`。`end` は含まない。位置の順。色の無い所は出さない。隣り合って `faces` が同じ区間はまとめる。`faces` は重ねた順（下から上）: コードブロックの中は `["code-block", "keyword"]`、囲いの行は `["code-block", "markup"]`（§3.5 の重ね方の順）。
- 誤り: 無いバッファは `"バッファがありません: <名前>"`。
- 例: c-mode で `int x = 42;` → `[{"start":0,"end":3,"faces":["type"]},{"start":8,"end":10,"faces":["number"]}]`

### 1.2 `frame-screen {}` → object
いまのフレームの画面を**格子（行と桁）**で返す。描画の元のデータ（FrameView が描く前の配置）から作り、画素からは作らない。
```json
{"rows": 12, "columns": 40,
 "windows": [{"index": 0, "selected": true, "buffer": "m.c", "top": 0, "left": 0, "rows": 10, "columns": 40,
              "lines": [{"text": "int main()", "faces": [{"start": 0, "end": 3, "faces": ["type"]}]}],
              "cursor": {"row": 1, "column": 4, "visible": true},
              "modeLine": {"text": "-:**-  m.c   All L2  (C)", "faces": []}}],
 "echo": {"text": "", "faces": []},
 "minibuffer": null}
```
- `lines` は窓の見える行だけ（上から）。`text` はタブを空白に開き、折り返しの後の 1 画面行。`faces` の `start`・`end` は**桁**（全角は 2 桁・幅の表は中核の 1 つ）。行の右の空きは `text` に含めない。
- 顔には色付けのほかに、画面だけの顔も名前で入れる: `region`（transient-mark の領域）・`isearch`（検索の一致）・`mode-line`・`mode-line-inactive`・`minibuffer-prompt`・`completions`。名前の一覧は registry の faces に載せる（これらは今の組み込みの顔の一覧〈js-api §3.6〉に無い新しい名前。nem.mac の描画の作りは読んでいないので、名前は nem.mac の側で実際の描き方に合わせて決めてよい。上の `modeLine` の文字は形の例で、実際の文字ではない）。
- `minibuffer` は使っていなければ `null`、使っていれば `{"prompt": "Switch to buffer: ", "text": "fo", "cursor": 2, "completions": ["foo", "foo2"]}`（補完の窓が出ていなければ `completions` は `[]`）。
- 端末のバッファの窓は `terminal-screen`（terminal §9）と同じ文字を `lines` に入れる。

### 1.3 `preview-html {buffer?: string}` → string
- `preview-buffer` と同じ `preview(text, directory)` を呼び、**窓に出さずに**返った HTML を返す。誤りは `preview-buffer` と同じ（`"このモードにはプレビューがありません: <mode>"`、関数の誤りは `JS error: …`）。

## 2. 台本の段と setup（conformance.md §2 の「段の種類」に足す）

| 書き方 | 意味 |
|---|---|
| `"setup": {"screen": {"rows": 12, "columns": 40}}` | 格子の大きさを固定する。実行器は窓なしのフレームをこの大きさ（ミニバッファ・エコーの 1 行を含む）で作り、`frame-screen` はこの大きさで答える。フォント・DPI・窓の画素の大きさは格子に効かない。省くと 24×80 |
| `"setup": {"platformText": {"{font-text}": {"mac": "-apple-system, \"Hiragino Sans\"", "win": "\"Segoe UI\", \"Yu Gothic UI\", Meiryo"}}}` | 比べる前に、期待値と実際の値の両方の文字列の中の、各版の文字列を印に置き換える（`nem.platform` の枝だけに使う。markdown.js:238-240・ai-presets.js:18-39 の値をそのまま写す） |
| `{"loadJs": "hanoi.js"}` | `docs/spec/conformance/js/<名前>` を一時ディレクトリに写し、`load-file {path}` を呼ぶ（タイマーを止める・`JS error（N 行目）` も load-file と同じ）。誤りなら FAIL（`"error": true` があれば合格）。JS を JSON の文字列に写さないのは、両版が**同じファイルのバイト**を読むため |
| `{"timers": 500}` | 仮の時計を 500 ms 進める。期限の来たタイマーを期限の順（同じ時刻は番号の順）に走らせ、1 本ごとにマイクロタスクを流し切ってから描き直す。進める途中で足されたタイマーも、期限が範囲内なら走らせる。実際には待たない（実行器では `nem.setTimeout` を仮の時計で動かす） |

`buffer-faces`・`frame-screen`・`preview-html` は普通の `{"call": …}` の段で呼ぶ（新しい段の種類は要らない）。

## 3. 台本の例（2 本。`expect: null` は記録の印）

`22-js-c-mode.json`（無改変の c-family.js の入れ子と色）:
```json
{"name": "22-js-c-mode", "doc": "c-insert-block の入れ子（JS → newline → cIndent）の結果と、色・画面",
 "setup": {"files": {"m.c": "int main()\n"}, "screen": {"rows": 12, "columns": 40}},
 "steps": [
  {"call": "find-file", "args": {"path": "m.c"}, "expect": "m.c"},
  {"keys": "C-e"},
  {"keys": "C-c C-b"},
  {"call": "buffer-string", "expect": null},
  {"call": "point", "expect": null},
  {"type": "return 0;"},
  {"call": "buffer-faces", "expect": null},
  {"call": "frame-screen", "expect": null}]}
```

`23-js-hanoi.json`（タイマー・await の連鎖・setBufferText）:
```json
{"name": "23-js-hanoi", "doc": "hanoi のコマごとの画面と終わりの知らせ",
 "setup": {"screen": {"rows": 12, "columns": 40}},
 "steps": [
  {"loadJs": "hanoi.js"},
  {"call": "hanoi", "args": {"args": {"disks": 2}}},
  {"call": "buffer-lines", "args": {"buffer": "*Hanoi*"}, "expect": null},
  {"timers": 500},
  {"call": "buffer-lines", "args": {"buffer": "*Hanoi*"}, "expect": null},
  {"timers": 1000},
  {"call": "current-message", "expect": null},
  {"call": "frame-screen", "expect": null}]}
```
3 本目以降の候補: `24-js-markdown`（markdown-enter・C-c C-x・`buffer-faces` のコードブロック・`preview-html` を `platformText` つきで）、`25-js-reload`（c-mode のバッファを開いたまま c-family.js を 2 度 `load-file`）。

## 4. 例の JS の束（`docs/spec/conformance/js/`。nem.mac に置き、nem.win は submodule で同じバイトを読む）

| ファイル | 中身 | 確かめる性質 |
|---|---|---|
| `hanoi.js` | `docs/examples/hanoi-by-gemma4.js` をそのまま | Promise を待たずに戻る・タイマーの中の await の続き・setBufferText がいまのバッファを変えない（js-api §8.1） |
| `hello.js` | js-api §8.2 | defineCommand・bindKey・insert |
| `conf-mode.js` | js-api §8.3 | 自分のメジャーモード・ICU の patterns・フック |
| `reload.js` | js-api §8.4 | 即時関数・addHook の id での置き換え・2 度読み |
| `async.js` | js-api §2.2 の `js-boom`・`js-async-boom` ＋ それを `nem.call` で呼ぶ JS のコマンド | 誤りの文言・入れ子の中の async の失敗（architecture-win.md B4） |
| `nested.js` | JS のコマンドから `nem.findFile` し、`c-mode-hook`・`find-file-hook` の JS が走る | フックの順・入れ子（B3） |
| `globals.js` | トップレベルの `var name = 1; var status = 2;` と `typeof` をエコーに出すコマンド | 大域の名前の衝突（B8。nem.win で FAIL なら構造の報告になる） |
| 同梱の 5 本 | 台本の始まりで読み込み済み（conformance.md §2 の 1）。束には写さない | — |

## 5. これが入るまでに比べられる範囲

**nem.win だけで比べられる（nem.mac に手を入れずに）:**
- 台本 21 本の全部（戻り値・バッファ・位置・誤り）と spec-diff（コマンド・設定項目・モードの `syntax`／`indent`／`preview` の有無・キー・**顔の見た目**）。
- 台本 18 の JS の段、11 の c-mode・markdown-mode の選び方と `c-basic-offset`。
- 仕様の本文に書いてある例との突き合わせ（手で書いた期待値。記録ではない）: `nem.highlight("int x;", "c")` → `<span class="f-type">int</span> x;`（js-api §3.4）、options-modes §3.8 の c-mode の色の例、js-api §3.2 の `nem.call` の例。`eval-expression` で取れる。

**nem.mac に台本を足すだけで比べられる（nem.mac のコードの変更なし・今の実行器で記録できる）:**
- 既存の段（`call`・`keys`・`type`）と既存のコマンドだけで書ける物: C-c C-b の後の buffer-string と point、markdown-enter・C-c C-x の結果、`eval-expression` の `nem.highlight(…)` と `mdToHtml(…)`（markdown.js:383 で大域）の文字列。

**比べられない（この提案が入るまで）:**
- 実際のファイルの色付けの区間（顔の割り当て）、画面の格子（モードラインの文字・カーソルの桁・折り返し・ミニバッファと補完の出方・領域の強調）、`preview` の HTML の全体（`mdPage` は大域に出ていない）、タイマーとアニメーションの各コマ、例の JS の束（`loadJs`）、入れ子の呼ばれた順。これらは nem.win の側で作っても、比べる相手の期待値が無いので「未確認」と書く。
