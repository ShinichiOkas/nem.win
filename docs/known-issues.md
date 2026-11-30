# 分かっている不具合（作り直し）

見つけたら 1 行足して先へ進む。調べ込まない。

| 番号 | 内容 | 根拠 |
|---|---|---|
| K-1 | B7（IME の保留）は未解決。利用者の指示で、保留を作らずに進む（2026-12-01）。中核が前置きのキーに返事をする前に次の字を打つと、IME に入りうる。本物の中核は速いので起きにくい見込みだが、確かめていない | `docs/proto-logs/b7-real-ime-1.log`〜`3.log` |
| K-JS-1 | eval-expression は間接 eval なので、トップレベルの let・const が次の eval や後のファイルから見えない（mac は見える。var・function・globalThis への代入は見える） | next/js/worker.js evalSource |
| K-JS-2 | JS が 30 秒答えない（暴走）と realm を使えない扱いにし、以後の JS は全部誤りになる（作り直し JsPort::resetRealm は中核が呼ぶ。呼ぶ所はまだ無い）。WebView2 のプロセスが落ちた時も同じ | next/src/core/JsPort.cpp |
| K-TEXT-1 | 後ろ向きの正規表現の検索は行の頭から区切って走査する。前の行から始まり改行をまたぐ一致は、先頭からの走査と違うことがある。見つからないときは大きいバッファで走査を何度か繰り返す | next/src/text/Search.cpp search |
| K-TEXT-2 | 描画の写しの顔（view::FaceStyle）に打ち消し（strike・options-modes §3.6）の欄が無い | next/include/nem/Snapshot.h |
| K-TEXT-3 | コードブロックの背景は「中の顔+code-block」という名前の顔を setFace で足して表す。顔の一覧・customize・custom.json の @faces は名前に + を含む顔を除く必要がある | next/src/text/CoreHighlighter.cpp layered |
