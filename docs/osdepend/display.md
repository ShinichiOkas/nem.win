# display.md の Windows 差分

この文書は nem.win（Windows）だけの差分を書く。共通仕様は nem.mac の `docs/spec/display.md`（`external/nem.mac/docs/spec/display.md`）。節番号はそちらに合わせる。

## §10 実装ごとの注意

- 日本語のフォントの素の幅が半角の 2 倍とは限らない。§1 のとおり字を自分の桁に置くこと。
- 文字の桁数（§1.1）はフォントや OS の API に聞かず、共通仕様の規則で決める。両版で同じ位置になる。
