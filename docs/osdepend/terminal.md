# 端末（terminal）の Windows の差分

この文書は `docs/spec/terminal.md`（nem.mac の `docs/spec/` が正）の Windows での具体を書く（Windows の差分だけ。OS ニュートラルな仕様は spec の章）。決定の本体は `docs/decisions.md`（W-10・W-11・W-15 など）にあり、ここは要約と参照に留める。

この文書は**対応案**を含み、ConPTY の振る舞いは実機で確かめる（**要実機確認**）。

## §1 疑似端末

- 端末エミュレータは自前のネイティブ実装。疑似端末（PTY）は ConPTY を使う（§12 の作り方）。

## §2.4 既定のシェルとコマンド — 固有（推奨の案）

- `command` なし: `pwsh.exe`（PowerShell 7）が PATH にあればそれ、無ければ `powershell.exe`、それも無ければ `%ComSpec%`（`cmd.exe`）。利用者が設定項目で変えられるようにするなら、その名前は nem.mac と合わせて決める（W-11）。
- `command` あり: そのシェルに渡す。`pwsh -NoLogo -Command <コマンド行>`、`cmd.exe /c <コマンド行>`。コマンド行は分けずにそのまま渡す。
- `-NoLogo` で起動のあいさつを出さない（推奨）。mac の「ログインシェル」に当たる PATH の整え直しは、Windows では親の環境を引き継げば足りる（要実機確認: エクスプローラーから起動したときに PATH が古い場合はレジストリから読み直す）。

## §2.5 環境変数・文字コード

- Windows では `TERM`・`LANG` を見ないプログラムが多いが、Node 製の CLI エージェントなどは `TERM`・`COLORTERM`・`TERM_PROGRAM` を見るので、同じ値を設定する（推奨）。
- `LANG` の代わりに、コンソールの入出力のコードページを UTF-8（65001）にする（`chcp 65001` 相当。pwsh なら `[Console]::OutputEncoding` も。要実機確認）。出力の管から来るバイトは UTF-8 として §3 の解析器に流す。
- 環境変数は §2.5 を足した環境ブロック（`CREATE_UNICODE_ENVIRONMENT`）で渡す。

## §2.6 作業ディレクトリの追跡

- `file:///C:/Users/a` は `C:\Users\a` に直す（W-10）。
- ConPTY が OSC 7 を子から nem へ通すかは分からない（通すなら必須、通さないなら未決）。通らなければ dirtrack は Windows では働かない。結果をここに追記する。

## §2.7 終了したとき

- 「終了コード」をそのまま出す（子は `GetExitCodeProcess` の値）。Windows にはシグナルが無いので `killed by signal` の行は出ない（`TerminateProcess` で止めたときの終了コードをそのまま出す）。

## §2.8 バッファを消したとき

- `ClosePseudoConsole`（子のコンソールが閉じられる）＋必要なら `TerminateProcess`。

## §3.6 色の問い合わせ

- OSC 10/11 の問いを nem に回すか（ConPTY 自身が答えるか）は分からない。通らなければ色の返事は働かない。結果をここに追記する。

## §6.2 エディタに残すキー（W-15）

- 「エディタに残すキー」を `C-x`・`M-x`・`C-c` ＋ OS の流儀のショートカット（Alt+F4・Alt+Space・メニューのアクセラレータなど）とする。F10 はメニュー。
- char モードの貼り付けは Shift+Insert と `C-y`（W-15）。`Ctrl+V` を `C-v` として端末へ送るかは決定表（W-15）に従う。

## §7.1 キーの表記

- Alt を Meta とする（推奨）。
- `S-RET`（ESC CR）は Alt+Enter と同じ。

## §7.6 書き込み

- ConPTY の入力の管へ別スレッドで書くなど、spec の性質（捨てない・順序を保つ・UI を止めない）を満たす。

## §10 大きさの通知

- `ResizePseudoConsole(hPC, {cols, rows})`。

## §12（旧 12.1〜12.6）ConPTY での対応

### 揃えるもの（必須）と固有のもの

- **必須**（nem.mac と同じ。ただし ConPTY 次第の機能〈OSC 7・OSC 10/11・マウス〈DECSET 1000/1002/1003/1006〉・bracketed paste〈DECSET 2004〉〉は「**ConPTY が通すなら必須、通さないなら未決**」。実機で確かめ、通らなければ W 番号を足す）: コマンド名・引数・戻り値／バッファ名／char モード・copy モードとキー割り当て／キー → バイト列の表（ConPTY に渡す入力として同じ列を送る）／bracketed paste の囲み方／マウスの符号化と `terminal-mouse` の戻り値／バッファへの写し方（8ms にまとめるのは参考）／`terminal-screen` の形（`col` はセルの桁）／終了の表示／OSC 7 の dirtrack／環境変数 `TERM`・`COLORTERM`・`TERM_PROGRAM`・`COLORFGBG`／大きさの追従／§3 の制御列の解釈。
- **固有**: 擬似端末の作り方（ConPTY）・既定のシェルとコマンドの起動の仕方・子の終わらせ方・エディタに残す OS のショートカット・Meta のキー（Alt）・文字コードの指定（コードページ）。

ConPTY は子の出力をそのまま通すのではなく、自分の画面を**描き直した結果**を VT 列で出す（要実機確認）。そのため「どのバイト列が来るか」は揃えられない。揃えるのは**結果**: 同じ画面になれば、spec §4 の写しと §9 の `terminal-screen` は同じになる。

### 擬似端末の作り方

- `CreatePipe` で入出力の管を作り、`CreatePseudoConsole(size, hInput, hOutput, 0, &hPC)` で擬似コンソールを作る（Windows 10 1809 以降）。
- `STARTUPINFOEX` の属性 `PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE` に `hPC` を入れて `CreateProcess` する。作業ディレクトリは spec §2.3 の `default-directory`。環境変数は上の環境ブロック。
- 出力の管は別スレッドで読み、UI スレッドへ渡す。
- 大きさの変更は `ResizePseudoConsole`。終わらせるのは `ClosePseudoConsole`（必要なら `TerminateProcess`）。終了コードは `GetExitCodeProcess`。

### ConPTY の癖 — 要実機確認

- 起動直後に画面の消去・カーソルの移動・カーソルの表示切り替え（`CSI ? 25 l/h`）などを出すことがある。spec §3 の範囲で解ければ足りる。
- 新しい版の ConPTY は、`CSI ? 9001 h`（win32-input-mode）・`CSI ? 1004 h`（フォーカスの報告）を要求することがある。どちらも spec §3.4 の未対応の列として**無視する**。win32-input-mode を on として扱わない限り、入力は VT 列のままでよい。
- 題名は OSC 0/2 で来る。
- ConPTY は自分の画面の大きさで行を折り返して出すので、「reflow しない」（spec §3.9）と合わせて、大きさを変えた直後に画面全体を描き直してくることがある。

### マウスと bracketed paste — 要実機確認

- 中のアプリ（VT を話すもの: Node 製の CLI エージェント・WSL の中のプログラムなど）が DECSET 1000/1002/1003/1006・2004 を出したとき、ConPTY がそれを nem に通すか、通した後の入力（マウスの列・`ESC [ 200 ~`）を子へ通すかは、Windows の版と子の種類（VT 入力を有効にしたアプリか、従来のコンソール API のアプリか）で違いうる。
- 方針: **エミュレータが見た DECSET の状態に従って**送る。ConPTY が通さない場合は、送らない（`terminal-mouse` は `false`）か、通ったものとして送る。結果をここに追記する。
- 従来のコンソールのアプリ（cmd.exe の組み込みコマンドなど）は bracketed paste を有効にしないので、`terminal-paste` は囲まずに送る（spec §7.5 どおり）。

## §11 性能の台本

- spec の台本（1 から N までの数・画面の描き直し・色つきの日本語）を PowerShell などで出して測る。実測はここに追記する。

## iface-diff の宣言（仕様が条件つきで委任した領域）

`[Process killed by signal <番号>]`（と core つきの形）は、仕様 `terminal.md` §2.7 が「その仕組みがある OS だけ」と条件を付け、「シグナルの仕組みが無い OS では、この行は出ない」と定めた行。Windows には番号つきのシグナルが無いので出さず、子の終了状態は終了コードだけを `[Process exited <終了コード>]` で出す。これは OS の性能の話ではなく仕様の委任なので、**仕様の委任の根拠**の表で宣言する（根拠の原文が `docs/spec` に実在し、ID の範囲を言っていることを `scripts/iface-diff.ps1` が `scripts/iface/_delegation-rules.ps1` の規則で機械で確かめる）。

<!-- iface-diff-spec-delegated:begin -->
| ID | IF 名 | 仕様の委任の根拠（章・節・「原文」） |
|---|---|---|
| `win:terminal.attr.msg:[Process killed by signal <番号>].inImpl` | 終了の表示 `[Process killed by signal <番号>]` | terminal.md §2.7「シグナルの仕組みが無い OS では、この行は出ない」 |
| `win:terminal.attr.msg:[Process killed by signal <番号> (core dumped)].inImpl` | 終了の表示 `[Process killed by signal <番号> (core dumped)]`（core の有無つきの形） | terminal.md §2.7「シグナルの仕組みが無い OS では、この行は出ない」 |
<!-- iface-diff-spec-delegated:end -->
