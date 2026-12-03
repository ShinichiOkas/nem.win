# 適合の台本 `24-js-engine`（JS エンジンの作りに依らない振る舞い）

規範の強さ（必須・推奨・参考・固有）は README.md。台本の形・記録の手順は conformance.md。

## 0. 目的 — 必須

JS（user package・init.js）は両実装で**見た目も含めて同じに動く**ことが合格の条件である。ところが次の 3 つは、実装が使う **JS エンジンの作りで自然に決まってしまい**、仕様の文だけでは取りこぼしやすい。台本 1 本（データだけ。コードの変更は要らない）で測り、**どのエンジンでも同じ期待値**で通ることを求める。

1. 入れ子（JS → `nem.call` → JS のコマンド）の中の `async` の即時の失敗の扱い（js-api.md §1.3 の「入れ子」）。
2. 入れ子の内側の同期の失敗が、外の JS の例外になること。
3. 型付きの引数の橋の端の値（`nem.gotoChar("x")`・`nem.gotoChar(1.7)`・`nem.message(undefined)`。js-api.md §3.0 の「引数の型」。型違いは TypeError）の扱いと、大域に Web の名前（`window`・`document`・`setTimeout` など）が無いこと（js-api.md §1.2）。

見た目の読み出し専用のコマンド（色付けの区間・画面の格子・プレビューの HTML を返す口）は**作らない**。色付けの区間は中核の規則で決まり、プレビューの HTML は同梱の JS が返す物そのものなので、それぞれ別に比べられる。タイマーの順（コールバック → マイクロタスク → 描き直し）と `load-file` がタイマーを止めることは js-api.md で定める。

## 1. 台本の中身 — 必須

台本 `conformance/24-js-engine.json`。段は `call` だけで書ける。誤りの文言は台本の `error: true` でしか比べられないので、JS の中で `String(e)` にして返す。JS のコマンドは `returns` が空で戻り値の型が `null` になるため、文字列を返す検査は戻り値の型が `any` の `call-command` を通して呼ぶ（`call-command` から呼んでも JS の入口は一番外のままである）。

```json
{"name": "24-js-engine", "doc": "…（台本の doc）",
 "steps": [
  {"args": {"code": "nem.defineCommand('t-async-boom', async function(){ throw new Error('async bad'); }); nem.defineCommand('t-boom', function(){ throw new Error('bad'); }); nem.defineCommand('t-outer-async', function(){ try { var r = nem.call('t-async-boom'); return 'returned ' + JSON.stringify(r); } catch (e) { return String(e); } }); nem.defineCommand('t-outer-sync', function(){ try { nem.call('t-boom'); return 'returned'; } catch (e) { return String(e); } }); nem.defineCommand('t-frac', function(){ return 1.5; }); nem.defineCommand('t-msg', function(){ try { nem.message(undefined); return 'returned'; } catch (e) { return e.name + ': ' + e.message; } }); 'ok'"}, "call": "eval-expression", "expect": "ok"},
  {"args": {"name": "t-outer-async"}, "call": "call-command", "expect": "returned null"},
  {"call": "current-message", "expect": "JS error（async）: Error: async bad"},
  {"args": {"name": "t-outer-sync"}, "call": "call-command", "expect": "Error: JS error: Error: bad"},
  {"args": {"name": "t-frac"}, "call": "call-command", "expect": null},
  {"args": {"name": "t-msg"}, "call": "call-command", "expect": "TypeError: nem.message: 引数 text は string です（undefined）"},
  {"args": {"code": "nem.insert('abcdef'); var r = []; ['x', 1.7, NaN, undefined, '3'].forEach(function(v){ try { nem.gotoChar(v); r.push('ok'); } catch (e) { r.push(e.name); } }); nem.gotoChar(1); r.push(nem.point()); r.join(',')"}, "call": "eval-expression", "expect": "TypeError,TypeError,TypeError,TypeError,TypeError,1"},
  {"args": {"code": "var r = []; [function(){ nem.message(1); }, function(){ nem.insert(null); }, function(){ nem.charCount(undefined); }, function(){ nem.setTimeout('x', 1); }, function(){ nem.clearTimeout('1'); }, function(){ nem.lineText(0.5); }].forEach(function(f){ try { f(); r.push('ok'); } catch (e) { r.push(e.name); } }); r.push(nem.bufferString()); r.join(',')"}, "call": "eval-expression", "expect": "TypeError,TypeError,TypeError,TypeError,TypeError,TypeError,abcdef"},
  {"args": {"code": "['window','document','location','name','top','self','setTimeout','clearTimeout','setInterval','queueMicrotask','require','process','fetch','XMLHttpRequest'].map(function(n){ return n + ':' + typeof globalThis[n]; }).join(' ')"}, "call": "eval-expression", "expect": "window:undefined document:undefined location:undefined name:undefined top:undefined self:undefined setTimeout:undefined clearTimeout:undefined setInterval:undefined queueMicrotask:undefined require:undefined process:undefined fetch:undefined XMLHttpRequest:undefined"},
  {"args": {"code": "[nem === ne, Object.keys(console).join('+'), typeof Promise, (async function(){})() instanceof Promise, /(?<=a)b/.test('ab')].join(' ')"}, "call": "eval-expression", "expect": "true log+error function true true"}]}
```

比べる物は**仕様が定める振る舞いだけ**で、エンジンのメッセージの文字列（`TypeError: …` の後ろなど）は期待値に入れない。上の期待値に現れる文言はすべて nem が定める文言（js-api.md §2.2）か、台本の JS が自分で作った文字列（`new Error('bad')` の `bad`）である。

## 2. 決定（2026-12-03。エンジンの違いが出る点を仕様の側で決めた） — 必須

1. **入れ子では、マイクロタスクを流すのは一番外の入口が戻るときだけ**（js-api.md §1.3）。内側の `async` のコマンドがすぐ失敗しても、内側の `nem.call` は null を返し、失敗は一番外が戻るときにエコーへ `JS error（async）: <理由>` と出る。台本の段 2・3 がこれを確かめる。
2. **入れ子の内側の同期の失敗**は、外の JS には例外（`Error`。文言は `JS error: <例外の文字列>`、js-api.md §2.2）として見える。台本の段 4 がこれを確かめる（`String(e)` は `Error: JS error: Error: bad`）。
3. **委任（比べない）**: 入れ子の内側の失敗を外の JS が `catch` した後に、エコーに内側の `JS error: …` が**残るか**は、仕様が定めない。実装は何も出さなくても、内側の誤りを出してもよい。JS はエコーの残りに頼らない。台本は、この後の `current-message` を比べない。
4. **引数の型違いは必須で TypeError**: 文字列を受ける引数への `undefined`・数、整数を受ける引数への小数・`NaN`・文字列は、`TypeError`（`nem.<関数>: 引数 <名前> は <型> です（<値の JSON>）`。js-api.md §3.0。変換しない・何も変えない）。戻り値が小数・`NaN` などの変換できない値の JS のコマンドは、null を返す（js-api.md §3.4）。台本の段 5〜7 がこれを確かめる。
5. **大域に無い名前**: `window`・`document`・`location`・`name`・`top`・`self` と、`setTimeout`・`clearTimeout`・`setInterval`・`queueMicrotask`・`require`・`process`・`fetch`・`XMLHttpRequest`（js-api.md §1.2）。`nem === ne`・`console` は `log`・`error` だけ・`Promise` と `async` と後読みの正規表現がある、ことも、段 9・10 が確かめる。

## 3. 記録と判定 — 必須

- 各実装は、この台本を**そのまま**（期待値を書き換えずに）通す。通らなければ、仕様（js-api.md の該当の節）と実装のどちらが誤りかを見て、**仕様どおりでなければ実装を直す**（仕様の文が実装の事実と食い違うと分かれば、仕様を直す決定を共通仕様の側で行い、他方の実装も追従する）。
- 期待値は手で書いた（実行器の記録の道具〈`--record`〉を持たない実装があるため）。記録の道具で作り直した結果と食い違えば、記録が示した実装の事実を上の決定と照らして確かめる。
- 一致しない実装は、直す側の実装の既知の問題として記録する。

## 4. 色付けの顔の名前を独立に確かめる — 参考

同じ台本に `eval-expression` で `nem.highlight(code, lang)` を呼ぶ段を足せば、色付けの顔の名前をコードの変更なしに独立に記録できる（クラス名 `f-<顔>` で顔が分かる。同じ見た目の顔は名前の順で最初の名前になる点だけ注意）。

## 5. 比べないもの — 必須

画素の値とシステムの色の実際の値は比べない（OS の描画で固有。platform.md）。顔・色の規則・色付けの区間・モードライン・ミニバッファ・補完・エコー・カーソル・領域・isearch・プレビューの扱いは、各実装の期待値（中核の規則で決まる文字の面）を台本の期待値にして比べる。

## 6. 実装ごとの差分

エンジンごとの経過（どの実装がどの段で最初に外れたか・直した内容）は各実装の文書（`docs/osdepend/conformance-js-engine.md`・`docs/impl/conformance-js-engine.md`）。
