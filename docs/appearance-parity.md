# 見た目の突き合わせ（nem.mac と作り直しの版）

## Mac の見た目をどうやって知ったか

**Mac の実機も、nem.mac の画面の撮影も手元に無い。** 分かるのは nem.mac 083963f のソース
（`Sources/nem/FrameView.swift`・`AppDelegate.swift`・`NemCore/Highlight.swift` ほか）に書いてある値と式だけ（読み取りの要約は `docs/mac-behavior.md` §4）。

- **A. コードに値がある物** は、同じ値・同じ式にできる。
- **B. macOS が値を決める物** は、コードには名前しか無い。実際の色とフォントの寸法は分からないので、**いまは代用値**。Mac と同じだとは言えない。

作り直しの版の側は、画面の外・非アクティブの窓の撮影で確かめた（`NEM_SHELL_OFFSCREEN=1`・`NEM_SNAPSHOT`。明暗は `NEM_SHELL_THEME=light|dark`）。
A の「同じ」は「ソースと作り直しの版を比べて同じ」の意味で、Mac の画面と並べて比べた物ではない。

## B の正しい値を取る手順（利用者が Mac で 1 回）

nem.win の `rewrite` を取り出した所で次の 1 行（**この台本は Mac で未実行**。コンパイルも確かめていない）:

```sh
swift docs/mac-appearance-dump.swift ~/Desktop/mac-appearance
```

明暗の両方の、下の B の表の色の sRGB の値と、等幅のシステムフォントの寸法が `mac-appearance.json` に、見本が `mac-appearance-light.png`・`mac-appearance-dark.png` に出る。
nem.mac は読みも書きもしない。アクセント色と選択色は、実行した Mac の外観の設定で変わる。
結果が来たら、`next/src/shell/ShellRender.cpp` の `themeColor` と行の寸法を合わせる。
（nem.mac の画面そのものの見本は、nem.mac のリポジトリの `scripts/snapshot.sh <台本.js> <出力.png>` で撮れる。これも未実行。）

## A. コードに値がある物

状態: **同じ** / **直した** / **違う**（残り） / **未確認**

| 項目 | コードの値（Mac） | 作り直しの版 | 状態 |
|---|---|---|---|
| 顔の既定の色の指定・太字・斜体・下線・打ち消し線 | `Faces.builtin` | 登録簿（nem.mac が書き出した物）の値をそのまま使う。名前の色の実際の値は B | 同じ |
| indexed 0〜255 の色・0/7/15 の明暗・太字の +8 | FrameView `termColor` | 同じ表（`ShellRules.cpp`） | 同じ |
| 重ねる不透明度（モードライン 20%／7%、code-bg 7%、quote-bg 8%、isearch 55%、dim 60%） | FrameView | 同じ割合。地の色は B | 同じ（割合だけ） |
| カーソルの形（選んでいる窓は塗り、他は枠、幅は字 1 つ） | `drawLine` | 同じ | 同じ |
| 塗りのカーソルの下の字 | 字の色だけ白（太字・斜体はそのまま） | 太字・斜体を外した字を白で重ねていた → 色だけ白 | 直した |
| 領域の塗り（選んでいる窓だけ・行末まで） | `drawWindow` | 行末の先を 1 字分塗っていた → 行末まで | 直した |
| 背景の重ね順（色付け → 領域 → isearch）・isearch は今の一致だけ | 同左 | 同じ | 同じ |
| モードラインの文字の並び（文字コード・改行・印・名前・位置・L・C・モード名） | FrameView:160-188 | 同じ | 同じ |
| モードラインの字の太さ（選んでいる窓は semibold） | 同左 | 同じ。`font-family` を変えた時、Mac は選んでいる窓のモードラインだけ既定の字。Windows は変えた字 | 違う（細部） |
| 行の高さ・余白の式（行 = ceil(a+d+l)+2、モードライン +4、ミニバッファ +6、左 4） | 同左 | 同じ式。式に入る寸法はフォントの物（B） | 同じ（式だけ） |
| 字の大きさの単位（既定 13・論理画素） | `fontSize: 13` | 13 DIP | 同じ |
| タブの幅（バッファごとの tab-width） | 同左 | 同じ | 同じ |
| 区切り線の位置（左右の窓の間・ミニバッファの上、太さ 1） | `draw` | 同じ位置と太さ。色は B | 同じ |
| ミニバッファの並びとエコーの出し方 | `drawMinibuffer` | 同じ | 同じ |
| `*Completions*`（見出し・列・窓の分け方・モード名） | Completion.swift | 撮影で同じ形 | 同じ |
| `*Customize*` の顔の付き方と顔の見本 | Customize.swift | 撮影で同じ | 同じ |
| Dired の色の付き方（見出しとディレクトリ） | Dired.swift | 撮影で色が付く（色付けは役 E の直し） | 同じ |
| 同梱の JS の c・markdown の色付け（コードブロックの中と背景を含む） | 同梱の JS と Highlight.swift | 同じ JS を使う。撮影で各顔が付くのを見た。Mac の画面との 1 字ごとの比べはしていない | 未確認（Mac の画面とは） |
| `*Help*`（顔なし） | Help.swift | 撮影で文字だけ | 同じ |
| 長い行 | 折り返す（`\`）／ truncate-lines で横に送る（`$`） | 同じ（display.md。役 W） | 同じ（利用者の報告 R02 は再発しないことを撮影で確認） |
| 窓の題（バッファ名・保存していない印） | `updateTitle` | バッファ名。印は閉じるボタンの点の代わりに名前の前の `● ` | 違う（印の出し方） |
| アプリのアイコン | `Resources/AppIcon.png` | ビルドがその png から .ico を作る（`scripts/make-ico.ps1`）。exe から取り出して同じ絵を確かめた | 同じ |
| 最初の窓（中身 900×700・中央・位置を覚える） | AppDelegate | 中身が 100 桁×36 行だった → 900×700（論理画素）。位置を覚える・無ければ中央は役 K | 直した |
| 端末の罫線（U+2500〜）を線で引く・全角の字はマスの中央 | `drawBox`・`drawGrid` | フォントの字形を左寄せで置いていた → 同じ形の線で引く・中央に置く。撮影は格子の描画を仮に普通のバッファへ当てて確かめた（端末を走らせる確かめはしていない） | 直した |
| IME の未確定の下線（選んでいる節は太線） | `drawLine` | 下線だけ（太線は無し） | 違う |
| プレビューの窓（題 `Preview: <名前>`・本体の窓と同じ大きさで右 8） | Preview.swift | ソースの比べでは同じ。画面が狭い時は幅を縮める。この回は撮影していない | 未確認 |

## B. macOS が値を決める物（コードに無い。いまは代用値）

値は「明 / 暗」。**どれも Mac の実際の値と同じだと確かめていない。**

出どころの印:
- **[HIG]**: Apple の Human Interface Guidelines「Color」の表（2026-12-01 に `developer.apple.com/tutorials/data/design/human-interface-guidelines/color.json` を取得の道具の要約で読んだ値）。同じページは「設計の参考の値で、版により変わる」と断っている。アプリが受け取る `NSColor` の値と同じとは限らない
- **[記録なし]**: 作り直しの窓の層を最初に書いた時（8fe98cb）からコードにある数値。根拠の記録が無い

| 使う所 | Mac の指定 | いまの代用値 | 代用値の出どころ |
|---|---|---|---|
| 文字色 | `textColor` | #000000 / #E6E6E6 | [記録なし] |
| 背景 | `textBackgroundColor` | #FFFFFF / #1E1E1E | [記録なし] |
| カーソル | `controlAccentColor` | Windows の利用者の色（`DwmGetColorizationColor`。この PC では橙 #D77800）。取れない時 #0067C0 / #4CC2FF | Mac と同じく利用者の OS の設定に従う、という対応。取れない時の値は [記録なし] |
| 領域 | `selectedTextBackgroundColor` | #B3D7FF / #3F638B（固定。Windows の設定には従わない） | [記録なし] |
| isearch の地の色 | `systemYellow` | #FFCC00 / #FFD600 | [HIG] Yellow |
| モードライン・code-bg の地の色 | `labelColor` | 黒 / 白（この上に A の割合） | [記録なし]（文字色は黒か白と置いた値） |
| 選んでいない窓のモードラインの字・`secondary` | `secondaryLabelColor` | 黒 55% / 白 55% | [記録なし] |
| `tertiary` | `tertiaryLabelColor` | 黒 30% / 白 30% | [記録なし] |
| 区切り線 | `separatorColor` | 黒 15% / 白 15% | [記録なし] |
| `link` | `linkColor` | #0067C0 / #4CC2FF | [記録なし] |
| `accent`・quote-bg の地の色 | `controlAccentColor` | カーソルと同じ | カーソルと同じ |
| `blue`・ミニバッファのプロンプト | `systemBlue` | #0088FF / #0091FF | [HIG] Blue |
| `purple` | `systemPurple` | #CB30E0 / #DB34F2 | [HIG] Purple |
| `teal` | `systemTeal` | #00C3D0 / #00D2E0 | [HIG] Teal |
| `green` | `systemGreen` | #34C759 / #30D158 | [HIG] Green |
| `orange` | `systemOrange` | #FF8D28 / #FF9230 | [HIG] Orange |
| `red` | `systemRed` | #FF383C / #FF4245 | [HIG] Red |
| `pink` | `systemPink` | #FF2D55 / #FF375F | [HIG] Pink |
| `indigo` | `systemIndigo` | #6155F5 / #6D7CFF | [HIG] Indigo |
| `brown` | `systemBrown` | #AC7F5E / #B78A66 | [HIG] Brown |
| `gray` | `systemGray` | #8E8E93 / #8E8E93 | AI の記憶にある値。出典を確かめていない（HIG の読めた範囲に無かった） |
| 等幅の字 | 等幅のシステムフォント（SF Mono） | Cascadia Mono（無ければ Consolas） | Windows 同梱の字を代わりに置いた |
| 日本語の字 | OS の代わりの字 | BIZ UDGothic | Windows 同梱の字を代わりに置いた |
| 行の高さ・字の幅の実際の数値 | SF Mono 13 の寸法 | Cascadia Mono 13 の寸法から A の式で出す | 上の代わりの字の寸法 |
| 明暗の切り替え | OS の外観 | Windows のアプリの明暗（題の帯も）。暗の撮影で切り替わるのを確かめた | Windows の設定に従う |
