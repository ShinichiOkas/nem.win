# ad1-commands.md の Windows 差分

この文書は nem.win（Windows）だけの差分を書く。共通仕様は `docs/spec/ad1-commands.md`。節番号はそちらに合わせる。実装メモは [spec-ad1-commands-impl-win.md](../spec-ad1-commands-impl-win.md)。

## §8.1 マウスの 3 回押し

- Windows のマウスメッセージは 3 回目の押しを数えない（2 回押しの `WM_LBUTTONDBLCLK` までで、3 回目は単独の押しとして届く）。コアは仕様どおり「2 回押しの直後（2 回押しの時間の内・同じ窓・同じ位置）の 1 回押し」を 3 回押しとして扱う。

## §8.1・commands.md §11 `find-file` の行つきの口

- エクスプローラーの「プログラムから開く」・ジャンプリスト・コマンドラインの `+行` は、`find-file {path, line?, column?}` を呼ぶ（共通仕様の「外の口」の Windows での具体）。
