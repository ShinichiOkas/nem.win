# concepts の Windows の差分

この文書は Windows 版（nem.win）の差分だけを書く。共通の仕様は nem.mac の `docs/spec/concepts.md`（`external/nem.mac/docs/spec/concepts.md`）。決定の本体は [../decisions.md](../decisions.md)（W-n）。

## 状態の置き場（章の頭）

- 状態の置き場は `%USERPROFILE%\.nem`。§9.3 の履歴は `%USERPROFILE%\.nem\history.json`。

## §2.3 起動時のバッファ

- `*scratch*` の初期の本文の 1 行目の `<OS 名>` は「Windows」（`// nem — Windows ネイティブの Emacs 系エディタ`）。

## §2.8 カレントディレクトリ・パスの表記（W-10。仮）

- パスは中も外も Windows の表記（区切りは `\`、ドライブ文字は大文字）。台本の実行器だけが比べる前に `/` へ揃える。
- ホームの記号は `~`。`~/`＋残りを Windows の区切りで解く。`cd`・`pwd` のエコー領域・ミニバッファの初期値は、ホームを `~` で縮め、末尾に `\` を付ける。
- 初期値: プロセスのカレントディレクトリが `C:\Windows\System32` などシステムの場所、またはドライブや共有のルートのときはホーム（`%USERPROFILE%`）にする。起動用のコマンドで起こせば（Windows では `nem.exe` そのものが起動用のコマンドで、起こした親がコンソールを持つ起動をコマンドからとみなす）、ルートやシステムの場所でも打った場所のままにする。
- ファイル名の問いの初期値はいまのディレクトリで、その後ろに打ち足したドライブ指定・`~`・UNC はそこから採る（Windows のパスの途中にドライブ指定は現れないため）。

## §3.1 書記素（W-13。仮）

- Windows の文字列は UTF-16。書記素の境界は OS の ICU（`icu.dll`。`ubrk`）で数える。ICU の版は OS に従い揃えない。台本に版で変わる文字を入れない。

## §5.3 クリップボード（W-20・deviations.md D-04）

- API は `CF_UNICODETEXT`。nem の中の改行は LF で、Windows のクリップボードへは CRLF で書き、読むときは LF に直す。

## §8 フレーム（OS の終了。W-29）

- 未保存のファイルがあれば `WM_QUERYENDSESSION` で `ShutdownBlockReasonCreate` に件数と名前（255 字以内）を登録して FALSE を返し、窓を前に出して問う。

## §9.2 補完

- ファイル名の大文字・小文字を区別しないのは、Windows の既定のファイルシステム（NTFS）が区別しないため。
- 補完の候補のディレクトリの区切りは `\`。ホームの記号は `~`。

## §10 エコー領域

- 例の `Wrote <パス>` のパスはドライブ文字から始まる `\` 区切り。
