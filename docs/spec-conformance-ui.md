# 決定: nem.mac に足す適合の台本 `24-js-engine`（見た目の読み出しの口は不要になった）

> **共通仕様へ移した（2026-12-03）。** この文書の規範は、OS ニュートラルに書き直して共通仕様 `external/nem.mac/docs/spec/conformance-js-engine.md` に入れた。以後の正は共通仕様で、ここは nem.win の決定の経緯・実装の足がかりの記録（規範ではない）。節番号は共通仕様の章と同じではない。OS の差分は `docs/osdepend/` にある。

状態: **決定**（追跡表 S-20。2026-12-03。台本はデータだけで、nem.mac は自分のエンジンで期待値を作り、nem.win は実行器で通す。nem.mac は未反映で、Mac も同じにする）。以下は、足す台本の中身。

**2026-11-30 のソースの分析（docs/mac-behavior.md）で、前の版の案（読み出しのコマンド `buffer-faces`・`frame-screen`・`preview-html`、台本の段 `loadJs`・`timers`・`setup.screen`・`platformText`）は不要になった。nem.mac のコードの変更は要らない。** 残るのは、ソースに書かれていない **JavaScriptCore の作りに依る振る舞い**を測る台本 1 本（データだけ）を nem.mac に足し、今の実行器で記録することだけ。

## 1. 外した物と理由

| 前の案 | 外した理由（根拠は mac-behavior.md） |
|---|---|
| `buffer-faces`（色付けの区間） | 区間は中核の規則（Highlight.swift:288-355 の 1 回目の走査 → patterns の順、:276-286 のコードブロックの重ね）だけで決まる。顔の既定（:99-122）も表として読める。期待値は規則から決める |
| `frame-screen`（画面の格子） | mac の普通のバッファは**格子でない**（CoreText の字形の幅で置く。折り返し無し・横のスクロール無し）。桁の格子は mac に存在しないので比べる相手にならない。文字の側（モードラインの正確な形・ミニバッファ・知らせ・`*Completions*`・エコー・カーソルと領域と isearch の範囲）はソースで決まっていて、文字は今の口（`buffer-lines`・`current-message`・`point`・`region`）で記録できる |
| `preview-html` | プレビューの HTML は markdown.js の `preview(text, dir)` が返す物そのまま（nem は CSS も何も足さない・Preview.swift:46-56）。同じ JS のバイトなので、違いは `nem.highlight` と `nem.platform` からしか来ない。それぞれ別に比べられる |
| `loadJs`・`timers`・`setup.screen`・`platformText` | 上の 3 つが要らなくなり、使い道が無い。タイマーの順（主スレッド・コールバック → マイクロタスク → 描き直し）と load-file がタイマーを止めることはソースで決まる（Scripting.swift:63・:384-399） |

## 2. 残る物: 台本 1 本（`docs/spec/conformance/24-js-engine.json`）

**理由:** 次の 3 つはソースに無く、JavaScriptCore の作りで決まる。mac-behavior.md では「見立て・未測定」と書いた。nem.win（V8）が合わせる相手を見立てで決めないため、1 度だけ記録する。

1. 入れ子（JS → `nem.call` → JS のコマンド）の中の async の即時の失敗が、誤りになるか（見立て: ならず、null が返って後でエコーに出る。js-api §1.3 と食い違う）。
2. 入れ子の内側の失敗を外の JS が catch したとき、エコーに `JS error: …` が残るか（見立て: 残る）。
3. 型付きの引数の橋の端の値（`nem.gotoChar("x")`・`nem.gotoChar(1.7)`・`nem.message(undefined)`）と、大域に Web の名前が無いこと。

**中身（今の実行器の `call` 段だけで書ける見込み。誤りの文言は `error: true` でしか比べられないので、JS の中で `String(e)` にして返す。JS のコマンドは returns が空で returnType が `null` になり、文字列を返すと実行器の戻り値の検査〈Conformance.swift:97〉に落ちるので、returnType が `any` の `call-command` を通して呼ぶ〈CommandSystem.swift:309・:329〉。`call-command` から呼んでも JS の入口は一番外のまま〈selftest :1785 と同じ〉）:**

```json
{"name": "24-js-engine", "doc": "JavaScriptCore に依る振る舞い（入れ子のマイクロタスク・エコー・橋の端の値・大域の名前）",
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

`expect: null` は記録の印。nem.mac で `swift run nem-spec --conformance --record` で記録し、目で確かめてコミットする（conformance.md §2 の手順のまま）。記録の結果が js-api §1.3・§2.2 と食い違えば、README:30 によりソースが正なので仕様の側を直す。

## 3. これが入るまで

- nem.win は mac-behavior.md の見立てで作り、上の 3 つは「未確認」と書く（architecture-win.md の B4）。
- 色付けの顔の名前は、手で規則から決めた期待値のほかに、同じ台本に `eval-expression` で `nem.highlight(code, lang)` の段を足せば mac で独立に記録できる（コードの変更なし。クラス名 `f-<顔>` で顔が分かる。同じ見た目の顔は名前の順で最初の名前になる点だけ注意）。
- それ以外の見た目（顔・色の規則・色付けの区間・モードライン・ミニバッファ・補完・エコー・カーソル・領域・isearch・プレビューの扱い）は、mac-behavior.md の事実を期待値にして nem.win だけで比べられる。画素とシステムの色の実際の値は比べない（OS の描画・platform §1 で固有）。
