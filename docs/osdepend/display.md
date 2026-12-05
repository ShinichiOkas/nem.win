# display.md の Windows 差分

この文書は nem.win（Windows）だけの差分を書く。共通仕様は `docs/spec/display.md`。節番号はそちらに合わせる。

## §10 実装ごとの注意

- 日本語のフォントの素の幅が半角の 2 倍とは限らない。§1 のとおり字を自分の桁に置くこと。
- 文字の桁数（§1.1）はフォントや OS の API に聞かず、共通仕様の規則で決める。両版で同じ位置になる。

## 差の宣言（機械検査。形式は docs/spec-audit/iface-families.md §3）

<!-- iface-diff:begin -->
| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |
|---|---|---|---|---|
| `win:display.extra.item:window-theme` | `display/item:window-theme` | Windows 固有の設定項目 `window-theme`（`"system"` / `"light"` / `"dark"`、既定 `"system"`） | Windows の DWM ダークタイトルバー（`DWMWA_USE_IMMERSIVE_DARK_MODE`）・ダークメニュー・`AppsUseLightTheme` の `WM_SETTINGCHANGE` 追従を OS の選択肢に合わせて制御するネイティブ OS 連携 | 2026-12-05 利用者の決定・`docs/osdepend/options-modes.md` |
<!-- iface-diff:end -->
