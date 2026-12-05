# options-modes.md の Windows の差分

共通仕様（nem.mac `docs/spec/options-modes.md`）のうち、Windows（nem.win）で具体が決まる箇所。章・節の番号は共通仕様に合わせる。決定の本体は `docs/decisions.md` の W-*（ここは要約）。

## 状態の置き場（§1.6・§4.4）

- 状態の置き場は `%USERPROFILE%\.nem\`（W-23。環境変数 `NEM_HOME` で既定と違う所にできる）。`custom.json`・`init.js` はここに置く。ファイルの形は共通仕様と同じ。
- `user-scripts-directory` の既定は `%USERPROFILE%\.nem\scripts`（W-36）。
- customize の画面の「保存先:」の縮め方（ホームの下の表記）は W-10 の表記の決めに従う（`~` は `~/`＋残りを OS の区切りで扱う）。

## 同梱のモードの置き場所（§4.4）

- 同梱の JS は nem.mac の `Resources/modes/*.js` を git submodule で取り込み、実行ファイルの隣の `nem-resources\scripts` へ置く（W-9・W-37）。同じファイルを同じ順で読む。

## JS の実行系（§1.5・§7）

- Windows 標準の WebView2 ランタイム（Edge の V8）。同じ `nem` の API・例外の扱いを満たす（W-2）。コアの宣言は C++20 のネイティブコードで書く（W-1）。

## システムの色（§3.6）

| 名前 | Windows の値（案） |
|---|---|
| `link` | `COLOR_HOTLIGHT`／UWP の Accent |
| `secondary` | 前景の 60% 程度の不透明度 |
| `tertiary` | 前景の 30% 程度 |
| `accent` | 利用者のアクセント色（`UISettings.GetColorValue(Accent)`） |
| `code-bg` | 前景色の 7% の不透明度（共通仕様の式） |
| `quote-bg` | アクセント色の 8% の不透明度（共通仕様の式） |
| `blue` `purple` `teal` `green` `orange` `red` `pink` `indigo` `brown` `gray` | 明暗それぞれで同じ色相の色を選ぶ |

16 色の 0・7・15 は、アプリのテーマ（明・暗）で同じように変える。

## アプリの明暗テーマ（Windows 固有・2026-12-05 決定）

- Emacs の `reverse-video` に相当する明暗の切り替えを、Windows のシステム設定（個人用設定 → 色 → モードを選ぶ）の選択肢に合わせた設定項目 `window-theme`（`group: display`・`scope: global`・`type: string`・既定 `"system"`）として持つ。
- 選択肢:
  - `"system"`（既定）: Windows の設定（`HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize` の `AppsUseLightTheme`）に追従し、`WM_SETTINGCHANGE` で動的に切り替える。
  - `"light"`: OS の設定に関わらずライトテーマ固定。
  - `"dark"`: OS の設定に関わらずダークテーマ固定。
- 切り替えると本文・タイトルバー（`DWMWA_USE_IMMERSIVE_DARK_MODE`）・メニューバー・プレビュー窓・端末の既定色に即座に反映される。`M-x customize` / `M-x customize-option` で補完選択・`custom.json` への保存ができる。

## 正規表現（§3.9・§3.3）

- OS の ICU（`icu.dll` の `uregex_*`）を使い、同じ方言・オプションにする（W-13。ICU の版は揃えない）。`std::regex`（ECMAScript）は後読みが無いので使わない。
- `uregex_*` の位置は UTF-16。色を付けるときに文字（書記素クラスタ）の位置へ直す。

## customize のキー（§1.7）

- `customize` に割り当てるキーは `docs/decisions.md` とキー表（`generated/keys.md`）に従う。

## 同梱の JS の振り分け（§7）

- AI の組の派生コマンド `siri`（ai-presets.js）の提供元は、Windows では `local-os`（仮・W-18）。
- プロジェクトの種類 `xcode` は mac だけで有効。`gradle` などの目印の違いは `docs/decisions.md` 参照。

## 差の宣言（機械検査。形式は docs/spec-audit/iface-families.md §3）

Windows 固有のテーマ追従設定 `window-theme` を宣言する。`grep-command` の既定は仕様の既定（`grep -rnHI --exclude-dir=.git -e`）で、Windows に標準の grep が無いことは nem 自身の grep（`src/features/compile/NativeGrep.cpp`。外部の道具に頼らない）が解く（features.md §3。仕様の既定のまま、PATH に grep が無いときだけ内蔵が走らせる）。

<!-- iface-diff:begin -->
| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |
|---|---|---|---|---|
| `win:options.extra.window-theme` | `options/window-theme` | Windows 固有の設定項目 `window-theme`（`"system"` / `"light"` / `"dark"`、既定 `"system"`） | Windows の DWM ダークタイトルバー（`DWMWA_USE_IMMERSIVE_DARK_MODE`）・ダークメニュー・`AppsUseLightTheme` の `WM_SETTINGCHANGE` 追従を OS の選択肢に合わせて制御するネイティブ OS 連携 | 2026-12-05 利用者の決定・`docs/osdepend/options-modes.md` |
<!-- iface-diff:end -->
