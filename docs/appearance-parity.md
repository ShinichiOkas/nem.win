# 見た目の突き合わせ（nem.mac と作り直しの版）

基準は nem.mac 083963f の `Sources/nem/FrameView.swift`・`AppDelegate.swift`・`NemCore/Highlight.swift` と `docs/mac-behavior.md` §4。
比べた方法は、画面の外・非アクティブの窓の撮影（`NEM_SHELL_OFFSCREEN=1`・`NEM_SNAPSHOT`。明暗は `NEM_SHELL_THEME=light|dark`）。
Mac の画面の撮影は手元に無いので、期待する値はソースから読んだ物。

状態: **同じ** / **直した** / **違う**（残り） / **OS の物**（Mac も OS の設定や色に従う所。Windows の相当の物を使う） / **未確認**

| 項目 | Mac | 作り直しの版 | 状態 |
|---|---|---|---|
| 顔の既定の色・太字・斜体・下線・打ち消し線 | `Faces.builtin` | 登録簿（nem.mac が書き出した物）の値をそのまま使う | 同じ |
| indexed 0〜255 の色・0/7/15 の明暗・太字の +8 | FrameView `termColor` | 同じ表（`ShellRules.cpp`） | 同じ |
| 名前の色 blue・purple・teal・green・orange・red・pink・indigo・brown | systemBlue ほか | Windows 風の別の色だった → Apple の Human Interface Guidelines「Color」の表の値（明・暗）。Mac の OS の版で値が変わる所は実機で未確認 | 直した |
| 名前の色 gray | systemGray | 0x8E8E93（上の表の取得した範囲に無く、値は未確認） | 直した（値は未確認） |
| secondary・tertiary・link・separator の濃さ | secondaryLabelColor ほか（OS が決める） | 黒/白の 55%・30%・15%、link は 0x0067C0／0x4CC2FF。Mac の実際の値は出典が無く未確認 | 違う（未確認） |
| code-bg・quote-bg・モードラインの背景 | 文字色 7%・アクセント 8%・文字色 20%／7% | 同じ割合 | 同じ |
| 背景・文字色 | textBackgroundColor・textColor | 明: 白と黒。暗: 0x1E1E1E と 0xE6E6E6 | OS の物 |
| カーソルの色・領域の色 | アクセント色・選択色（利用者の OS の設定） | Windows のアクセント色（DWM）・選択色は固定の青 | OS の物 |
| カーソルの形（選んでいる窓は塗り、他は枠、幅は字 1 つ） | FrameView `drawLine` | 同じ | 同じ |
| 塗りのカーソルの下の字 | 字の色だけ白（太字・斜体はそのまま） | 太字・斜体を外した字を白で重ねていた → 色だけ白 | 直した |
| 領域の塗り | 行末まで（改行の分は塗らない） | 行末の先を 1 字分塗っていた → 行末まで | 直した |
| 背景の重ね順（色付け → 領域 → isearch） | 同左 | 同じ | 同じ |
| isearch の強調（今の一致だけ・黄 55%） | systemYellow | 同じ（暗の値を上の表の黄に） | 直した |
| モードラインの文字の並び（文字コード・改行・印・名前・位置・L・C・モード名） | FrameView:160-188 | 同じ | 同じ |
| モードラインの字（選んでいる窓は semibold と文字色、他は副の色） | 同左 | 同じ（`font-family` を変えた時、Mac はモードラインだけ既定の字のまま。Windows は変えた字） | 同じ（細部は違う） |
| 行の高さ・余白（行 = ceil(a+d+l)+2、モードライン +4、ミニバッファ +6、左 4） | 同左 | 同じ | 同じ |
| フォントと大きさの単位 | SF Mono 13pt（論理画素） | Cascadia Mono 13 DIP（論理画素）。日本語は BIZ UDGothic | OS の物 |
| タブの幅（バッファごとの tab-width） | 同左 | 同じ | 同じ |
| 区切り線（左右の窓の間・ミニバッファの上 1） | separatorColor | 同じ位置 | 同じ（濃さは上の行） |
| ミニバッファのプロンプトは青・エコーは下の行 | systemBlue | 同じ（青は上の表の値） | 直した |
| `*Completions*`（見出し・列・窓の分け方・モード名） | Completion.swift | 撮影で同じ形 | 同じ |
| `*Customize*` の顔の付き方（見出し keyword・項目名 function-name・状態と説明 comment） | Customize.swift | 撮影で同じ | 同じ |
| Dired の色（見出しとディレクトリ） | Dired.swift | 撮影で色が付く（dired の色付けは役 E の直し） | 同じ |
| 同梱の JS の c・markdown の色付け（コードブロックの中と背景を含む） | 同梱の JS と Highlight.swift | 同じ JS を使う。撮影で各顔が付く。Mac の画面との 1 字ごとの比べは未確認 | 同じ（Mac の画面とは未確認） |
| `*Help*` | Help.swift（顔なし） | 撮影で文字だけ | 同じ |
| 明暗の切り替え | OS の外観に従う | Windows のアプリの明暗に従う（題の帯も）。暗の撮影で確かめた | 同じ |
| 長い行 | 切る（横送りなし） | カーソルのある行だけ横に送り `$` | 違う（利用者の報告 R02 で入れた物。そのまま） |
| 窓の題 | バッファ名。保存していないと閉じるボタンに点 | バッファ名。保存していないと名前の前に `● ` | 同じ（点の出し方は OS の物） |
| アプリのアイコン | `Resources/AppIcon.png` | ビルドがその png から .ico を作る（`scripts/make-ico.ps1`） | 同じ |
| 最初の窓（中身 900×700・中央・位置を覚える） | AppDelegate | 中身が 100 桁×36 行だった → 900×700（論理画素）。位置を覚える・無ければ中央は役 K | 直した |
| 端末の罫線（U+2500〜）を線で引く・全角の字はマスの中央 | FrameView `drawBox`・`drawGrid` | フォントの字形を左寄せで置いていた → 同じ形の線で引く・中央に置く。撮影は格子の描画を仮に普通のバッファへ当てて確かめた（端末を走らせる確かめはしていない） | 直した |
| IME の未確定の下線（選んでいる節は太線） | 同左 | 下線だけ（太線は無し） | 違う |
| プレビューの窓 | Preview.swift | この回では比べていない | 未確認 |
