# 分かっている不具合（作り直し）

見つけたら 1 行足して先へ進む。調べ込まない。

| 番号 | 内容 | 根拠 |
|---|---|---|
| K-1 | B7（IME の保留）は未解決。利用者の指示で、保留を作らずに進む（2026-12-01）。中核が前置きのキーに返事をする前に次の字を打つと、IME に入りうる。本物の中核は速いので起きにくい見込みだが、確かめていない | `docs/proto-logs/b7-real-ime-1.log`〜`3.log` |
| K-JS-1 | markdown の見出し探しのように 1 行ごとに lineText・lineCount を呼ぶ JS は遅い（1 回 約 0.22 ms。1 万行で数秒）。設計の「読み取りの写し」（StateStamp・LineBlock）は未実装で、全部中核へ聞く | next/src/core/JsPort.cpp |
| K-JS-2 | eval-expression は間接 eval なので、トップレベルの let・const が次の eval や後のファイルから見えない（mac は見える。var・function・globalThis への代入は見える） | next/js/worker.js evalSource |
| K-JS-3 | JS が 30 秒答えない（暴走）と realm を使えない扱いにし、以後の JS は全部誤りになる（作り直し JsPort::resetRealm は中核が呼ぶ。呼ぶ所はまだ無い）。WebView2 のプロセスが落ちた時も同じ | next/src/core/JsPort.cpp |
