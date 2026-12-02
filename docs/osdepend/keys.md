# keys.md の Windows 差分

この文書は nem.win（Windows）だけの差分を書く。共通仕様は nem.mac の `docs/spec/keys.md`（`external/nem.mac/docs/spec/keys.md`）。節番号はそちらに合わせる。決定の本体は [decisions.md](../decisions.md)（W-*）。

## §1.2 キー名

- Ctrl＋Shift＋文字（Windows では `Ctrl+Shift+A` が区別して届く）は、Shift を文字に畳み、`C-a` として扱う（W-22。仮。nem.mac と同じ）。char モードの端末だけ `C-S-…` を残す。
- `s-` は使わない（Windows キーは OS が使うので受けない。§3）。

## §2.1 一打の流れ

- 使う API は Win32 のメッセージ（`WM_KEYDOWN`・`WM_SYSKEYDOWN`・`WM_CHAR`・`WM_IME_COMPOSITION`）。
- 変換中は同じ（`WM_IME_COMPOSITION` 中は全キーを IME へ）。

## §2.2 修飾キー（案）

| nem の修飾 | Windows |
|---|---|
| `C-` | Ctrl |
| `M-` | Alt（左右とも）。`WM_SYSKEYDOWN` を受け、Alt 単独押しでメニューバーへ移る既定の動作を止める |
| `C-M-` | Ctrl＋Alt。**AltGr（多くの欧州配列で Ctrl＋Alt として届く）で文字が出る場合は文字入力として扱う**ことを推奨（判別の規則は未決。W-20） |
| — | Windows キーは OS が使うので受けない。標準の修飾キーに当たる修飾は無い（§3） |

## §2.3 基のキーの決め方

物理キーの表（Windows 仮想キーコードで同じ名前を作る。案）:

| 名前 | Windows |
|---|---|
| `RET` | `VK_RETURN`（テンキーの Enter も） |
| `TAB` | `VK_TAB` |
| `DEL` | `VK_BACK` |
| `<deletechar>` | `VK_DELETE` |
| `ESC` | `VK_ESCAPE` |
| `<left>` `<right>` `<down>` `<up>` | `VK_LEFT` `VK_RIGHT` `VK_DOWN` `VK_UP` |
| `<home>` `<end>` | `VK_HOME` `VK_END` |
| `<prior>` `<next>` | `VK_PRIOR` `VK_NEXT` |
| `<help>` | `VK_HELP`。`VK_INSERT` は char モードの端末では `<insert>`。普通のバッファでの扱いは未決（W-20。nem.mac の PC 配列では Insert が `<help>` になる） |
| `<f1>`〜`<f12>` | `VK_F1`〜`VK_F12` |

- 名前キーでない文字キーの「修飾を無視した文字」は、`ToUnicodeEx` に Shift だけを立てた状態を渡して同じ文字を得る（案）。

## §3 メニュー

- Ctrl と Alt はすべて Emacs のキー（`C-`・`M-`）に使うので、⌘ に当たる修飾は**置かない**。メニューは nem.mac と同じコマンドを名前で呼ぶ項目として作り、アクセラレータ（Ctrl+S など）は付けない（付けると `C-s` などとぶつかる）。メニューへは F10・マウスで入る。項目の横には Emacs のキー（`where-is` の答え）を表示するのを推奨。Ctrl+C／Ctrl+V などの CUA の割り当ては持たない（必要なら利用者が JS で割り当てる）。

## §7 IME の制御

- §7.1 前置きの後の迂回（案）: IME が有効だと `WM_KEYDOWN` は `VK_PROCESSKEY` で届くので、前置きの途中なら `ImmGetVirtualKey` で元の仮想キーを得て、IME に渡さずに（`TranslateMessage` を呼ばずに）処理する。文字への変換は英字配列（現在の配列が ASCII を打てなければ US 配列 `00000409` の HKL）で `ToUnicodeEx`。
- §7.2 英字の入力にする（案）: 切り替えは「IME を閉じる」で行う。IMM32 なら `ImmGetOpenStatus` を覚えて `ImmSetOpenStatus(himc, FALSE)`、戻すときに元の状態を戻す。TSF なら `GUID_COMPARTMENT_KEYBOARD_OPENCLOSE` の区画を 0 にして戻す。配列（HKL）そのものは替えない。

## §9 対応の要約

| 項目 | nem.win（案） |
|---|---|
| Meta | Alt（左右）。Alt 単独でメニューに入る既定動作は止める。AltGr で文字が出る配列では文字入力を優先（判別は未決。W-20） |
| ⌘ | 相当なし。メニューはアクセラレータ無しで同じコマンドを名前で呼ぶ |
| 名前キー | 仮想キーコード（`VK_*`）で同じ名前を作る。`VK_INSERT` は未決（W-20） |
| 文字キー＋修飾 | `ToUnicodeEx`（Shift だけ立てた状態）で基の文字を得る |
| 前置きの後の IME 迂回 | `VK_PROCESSKEY` → `ImmGetVirtualKey`、英字配列の HKL で `ToUnicodeEx` |
| M-x 中の英字入力 | IME を閉じる（IMM `ImmSetOpenStatus`／TSF の OPENCLOSE 区画）・戻す |
| 変換中 | 同じ（`WM_IME_COMPOSITION` 中は全キーを IME へ） |
| 確定文字列 | `WM_IME_COMPOSITION`（`GCS_RESULTSTR`）／`WM_CHAR` → §2.4。サロゲートペアは 1 文字にまとめてから渡す |
