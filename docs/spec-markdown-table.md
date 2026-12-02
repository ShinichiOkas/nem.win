# 編集画面の Markdown の表 — Mac の仕様に置き換わった

> **共通仕様へ移した（2026-12-03）。** この文書の規範は、OS ニュートラルに書き直して共通仕様 `external/nem.mac/docs/spec/display.md §6` に入れた。以後の正は共通仕様で、ここは nem.win の決定の経緯・実装の足がかりの記録（規範ではない）。節番号は共通仕様の章と同じではない。OS の差分は `docs/osdepend/` にある。

**この件は Mac の仕様 `external/nem.mac/docs/spec/display.md`（nem.mac 0bd73ac）に置き換わった。正はそちら。** 表は §6（桁は §1.1、折り返し・横送りとの関係は §6.4、マウスは §8）、文法の宣言の鍵 `alignTables` は options-modes.md §3.1。以前の案（独自の表の条件・独自の設定項目 `markdown-table-display`・ポイントの行を元の文字で見せる形）は捨てた。

## 利用者の決定（原文。2026-12-01）

> Mac側と、Markdownモードの仕様を決めた。
> ・フォントサイズや行幅を変えることはしない
> ・TeX Mermaidなどのグラフィック対応はしない
> ・ウィンドウ横幅を超える行は横スクロール/折り返しを実装する
> ・左端に行番号を表示する機能を設ける（デフォルトOFF）。fundamental-modeに入れ全バッファ共通
> ・票の列の位置合わせは行う。ただしターミナルで表現できるレベルにとどめる
> ・##などの見出し記号も表示したままとする
> ・あくまでもテキストエディタの範疇を超えない。Wyswigを目指さない

（「票」は「表」の打ち間違い。）

## nem.win の作りの場所

- 表の見つけ方・行の割り方・幅と空ける位置（§6.1〜§6.3）: `src/core/Tables.{h,cpp}`（`tableLine`。nem.mac の Tables.swift と同じ手順）
- `alignTables` の読み取り: `src/text/Highlight.cpp`（同梱の markdown.js が宣言する。コアにモードの名前や独自の表の条件は書かない）
- 詰め物を入れた桁の計算・描画・カーソル・マウス・上下の移動（§1・§4・§6.4）: `src/core/Cells.{h,cpp}` の `layoutLine` とその呼び手（役 W）
