# 折り返し・横スクロール・行番号（nem.win からの覚え。指摘 4 点は Emacs の一次資料で決定済み〔追跡表 S-63〕）

> **共通仕様へ移した（2026-12-03）。** この文書の規範は、OS ニュートラルに書き直して共通仕様 `external/nem.mac/docs/spec/display.md §3` に入れた。以後の正は共通仕様で、ここは nem.win の決定の経緯・実装の足がかりの記録（規範ではない）。節番号は共通仕様の章と同じではない。OS の差分は `docs/osdepend/` にある。

**正は nem.mac の仕様 `external/nem.mac/docs/spec/display.md`（nem.mac 0bd73ac）。** 仕様が出る前に nem.win が GNU Emacs の流儀で決めて作った形（既定は折り返さない・独自の欄の桁）は捨て、仕様に合わせた。nem.win だけの決めは `docs/decisions.md` の W-32。

## 仕様の文とコードで読みが分かれた所（決定。2026-12-03。Emacs の一次資料を読んで決めた。根拠は追跡表 [S-63](spec-sync.md#s-63)）

1. §3 の右の `$`: 最後の字の右端が `H + C − 1` を超えるときだけ（ちょうど C 桁の行にも出る）。Emacs の `display_line`（フリンジの無い表示は `last_visible_x` から切り詰めグリフ 1 桁分を引く）と同じ。両版のコードは既にこのとおりで、仕様に式を書く。
2. §8 の本文の最後の行より下の押下: 末尾（`point-max`）へ。Emacs の `buffer_posn_from_coords`→`move_it_to` が文書の終わりで止まる。nem.mac の `hit` と nem.win は最後の表示行のその桁にしているので、両方を直す。
3. §1 の桁の幅より広い字形: 縮めず桁の頭から描き、右へはみ出して隣の桁に重なってよい（共通仕様 §1・W-32 ①。nem.mac の `drawGrid` も nem.win の `ShellText.cpp` も既にこのとおりで、直すコードは無い。仕様に書き足す）。
4. 22-display の台本: `window-list` の各窓に `hscroll`（Emacs の `window-hscroll`）を足し、`scroll-left` の結果の横のずれと §3 の自動の寄せの式を台本で比べる。
