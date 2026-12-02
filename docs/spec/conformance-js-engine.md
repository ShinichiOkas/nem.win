# 適合の台本 `24-js-engine`（JS エンジンの作りに依る振る舞い）

規範の強さ（必須・推奨・参考・固有）は README.md。台本の形・記録の手順は conformance.md。

## 0. 目的 — 必須

拡張の JS は両実装で**見た目も含めて同じに動く**ことが合格の条件である。ところが次の 3 つは、仕様の文からもソースの読みからも決まらず、各実装が使う **JS エンジンの作りで決まる**。比べる相手を見立てで決めないために、台本 1 本（データだけ。コードの変更は要らない）で測り、各実装が自分のエンジンで期待値を記録する。

1. 入れ子（JS → `nem.call` → JS のコマンド）の中の `async` の即時の失敗が、呼び出しの誤りになるか（js-api.md §1.3 の記述との整合）。
2. 入れ子の内側の失敗を外の JS が `catch` したとき、エコーに `JS error: …` が残るか。
3. 型付きの引数の橋の端の値（`nem.gotoChar("x")`・`nem.gotoChar(1.7)`・`nem.message(undefined)`）の扱いと、大域に Web の名前（`window`・`document`・`setTimeout` など）が無いこと。

見た目の読み出し専用のコマンド（色付けの区間・画面の格子・プレビューの HTML を返す口）は**作らない**。色付けの区間は中核の規則で決まり、プレビューの HTML は同梱の JS が返す物そのものなので、それぞれ別に比べられる。タイマーの順（コールバック → マイクロタスク → 描き直し）と `load-file` がタイマーを止めることは js-api.md で定める。

## 1. 台本の中身 — 必須

台本 `conformance/24-js-engine.json`。段は `call` だけで書ける。誤りの文言は台本の `error: true` でしか比べられないので、JS の中で `String(e)` にして返す。JS のコマンドは `returns` が空で戻り値の型が `null` になるため、文字列を返す検査は戻り値の型が `any` の `call-command` を通して呼ぶ（`call-command` から呼んでも JS の入口は一番外のままである）。

```json
{"name": "24-js-engine", "doc": "JS エンジンの作りに依る振る舞い（入れ子のマイクロタスク・エコー・橋の端の値・大域の名前）",
 "steps": [
  {"call": "eval-expression", "args": {"code": "nem.defineCommand('t-async-boom', async function(){ throw new Error('async bad'); }); nem.defineCommand('t-boom', function(){ throw new Error('bad'); }); nem.defineCommand('t-outer-async', function(){ try { var r = nem.call('t-async-boom'); return 'returned ' + JSON.stringify(r); } catch (e) { return String(e); } }); nem.defineCommand('t-outer-sync', function(){ try { nem.call('t-boom'); return 'returned'; } catch (e) { return String(e); } }); nem.defineCommand('t-frac', function(){ return 1.5; }); nem.defineCommand('t-msg', function(){ nem.message(undefined); }); 'ok'"}, "expect": null},
  {"call": "call-command", "args": {"name": "t-outer-async"}, "expect": null},
  {"call": "current-message", "expect": null},
  {"call": "call-command", "args": {"name": "t-outer-sync"}, "expect": null},
  {"call": "current-message", "expect": null},
  {"call": "call-command", "args": {"name": "t-frac"}, "expect": null},
  {"call": "call-command", "args": {"name": "t-msg"}},
  {"call": "current-message", "expect": null},
  {"call": "eval-expression", "args": {"code": "nem.insert('abcdef'); nem.gotoChar('x'); var a = nem.point(); nem.gotoChar(1.7); [a, nem.point()].join(',')"}, "expect": null},
  {"call": "eval-expression", "args": {"code": "['window','document','location','name','top','self','setTimeout','queueMicrotask'].map(function(n){ return n + ':' + typeof globalThis[n]; }).join(' ')"}, "expect": null}]}
```

`expect: null` は記録の印である。

## 2. 記録と判定 — 必須

- 各実装は自分のエンジンで台本を記録し（conformance.md §2 の手順のまま）、目で確かめてコミットする。期待値は 1 つに定め、両実装で一致させる。
- **記録の結果が js-api.md §1.3・§2.2 と食い違えば、実装の振る舞いが正であり、仕様の側を直す**（食い違いがバグなら実装を直す）。一致しない実装は、直す側の実装の既知の問題として記録する。
- 台本を共通の台本として置くまでは、各実装は 1〜3 を「未確認」と扱い、見立てで作る。

## 3. 色付けの顔の名前を独立に確かめる — 参考

同じ台本に `eval-expression` で `nem.highlight(code, lang)` を呼ぶ段を足せば、色付けの顔の名前をコードの変更なしに独立に記録できる（クラス名 `f-<顔>` で顔が分かる。同じ見た目の顔は名前の順で最初の名前になる点だけ注意）。

## 4. 比べないもの — 必須

画素の値とシステムの色の実際の値は比べない（OS の描画で固有。platform.md）。顔・色の規則・色付けの区間・モードライン・ミニバッファ・補完・エコー・カーソル・領域・isearch・プレビューの扱いは、各実装の期待値（中核の規則で決まる文字の面）を台本の期待値にして比べる。

## 5. 実装ごとの差分

エンジンごとの見立て（どちらの結果になると見込むか）と、その根拠のソースは各実装の文書（`docs/osdepend/conformance-js-engine.md`・`docs/impl/conformance-js-engine.md`）。
