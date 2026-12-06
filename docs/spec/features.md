# 機能ごとの振る舞い

この章は、個々の機能が外から見てどう振る舞うかを決める。実装は、他の実装のソースを読まずに、この章と機械出力の表（`docs/spec/generated/{commands,options,modes,keys}.md`・`registry.json`）だけで同じ振る舞いを作れることを目標にする。
規範の強さ: **必須**（揃えないと互換が壊れる）／**推奨**（揃えるのが望ましい）／**固有**（OS ごとに違ってよい。意味は書き、具体は実装が決める。OS 差分は `docs/osdepend/features.md`）。

各機能は同じ 6 つの見出しで書く（無いものは「なし」と書く）:
**入口**（コマンドとキー）・**バッファ名**・**書式**・**モードのキー**・**保存する状態**・**既知の保留**。

## 0. 共通の約束

- **コマンド名・引数名・型・既定値・戻り値の形・キー割り当て・応答の文字（query-replace の y/n/! など）は必須**。引数の一覧と型は `generated/commands.md` を正とする。
- **文言の扱い（必須／比べない）**: 台本に入る文言——コマンドの戻り値の文字列（`ok: …` など）・`buffer-lines`／`search-lines` の書式・`describe-command` の文・`*grep*`／`*compilation*`／`*AI*` の見出しと終わりの行・エコーの文言（誤りの文言を含む）——は**必須**（一字一句そろえる）。AI や外のエージェントが読む面だからである。それ以外の doc・説明・プロンプトの言い回しは比べない（揃えるのが望ましいが、互換の条件にしない）。この規則は commands.md §0・conformance.md §2 と同じ。
- バッファの中の一覧の桁・並び（Dired・`*Buffer List*`・`*Completions*` など）は、この章で必須と書いたものは必須、そのほかの見た目（空白の量・強調）は推奨。
**状態の置き場**: 利用者ごとの設定・状態を置くディレクトリ。具体の場所は実装が決める（OS 差分）。以下 `<状態の置き場>/custom.json` のように書く。

- **位置の単位は文字**（必須）。バッファは「文字」＝拡張書記素クラスタの列で、ポイント・領域・`goto-char` の位置、行の中の桁（`column`）はすべてこの文字の番号（0 始まり。行・桁は人向けの引数では 1 始まり）。UTF-16 の位置ではない。正規表現の照合は内部で UTF-16 に写して行い、結果を文字の番号に戻す（参考）。
- 正規表現は **ICU の書き方**（§12）。
- 「special-mode」の子のバッファ（一覧・表示）は読み取り専用で、`q` 閉じる（`quit-window`）・`g` 読み直す（`revert-buffer`）・`SPC`／`DEL` 頁を送る・戻す・`<`／`>` 先頭・末尾・`h` モードの説明（**必須**。モードで上書きしてよい）。

---

## 1. Dired

**入口**（必須）
| コマンド | キー | 要点 |
|---|---|---|
| `dired` | `C-x d` | 引数 `directory`（ホームの省略記号可・相対はいまのディレクトリから）。戻り値はバッファ名。ディレクトリでなければ誤り「`ディレクトリではありません: <パス>`」 |
| `find-file` | `C-x C-f` | パスがディレクトリなら Dired |
| `dired-other-frame` | `C-x 5 d` | 新しいフレームで（§19） |

同じディレクトリの Dired バッファが既にあれば、それに切り替える（作り直さない。一覧も読み直さない）。

**バッファ名**: ディレクトリの最後の名前＋`/`（例 `src/`）。ルートは `/`。重なれば `src/<2>`。

**書式**（名前の桁・項目の並び・見出しは必須、権限・大きさ・時刻の見た目は推奨）
```
  {home}/work/proj:
  drwxr-xr-x      384  2026-11-29 10:12  ../
  -rw-r--r--     2.0K  2026-11-29 09:58  CLAUDE.md
D -rw-r--r--      812  2026-11-28 21:40  old.txt
  drwxr-xr-x      256  2026-11-29 10:00  src/
  lrwxr-xr-x       22  2026-11-20 08:00  link-to-dir/
```
- 1 行目（見出し）: 空白 2 つ＋ディレクトリ（ホームは省略記号に縮める。上の例は `{home}`）＋`:`。
- 項目の行: `<印 1 字> <種類 1 字><権限 9 字>  <大きさ 右寄せ 7 字>  <yyyy-MM-dd HH:mm>  ` を **41 桁** に詰め（足りなければ空白で埋める）、その後に名前。ディレクトリ（ディレクトリを指すシンボリックリンクを含む）は名前の後に `/`。**名前は 41 桁目（0 始まり）から始まる**（必須。ポイントを置く位置）。
- 印: 空白（無し）か `D`（消す印）。
- 種類: `d`（ディレクトリ）・`l`（シンボリックリンク）・`-`（そのほか）。権限は POSIX の `rwxrwxrwx`（無いビットは `-`）。
- 大きさ: 1024 未満はバイト数そのまま。以上は 1024 で割って `K`・`M`・`G`・`T`。値が 10 未満なら小数 1 桁（`2.0K`）、以上は整数（`12K`）。
- 時刻はファイルの変更時刻（地方時）。
- 項目: 先頭に必ず `..`。続いて `.` 以外のすべての項目（ドットで始まる隠しファイルも出す）。並びは既定で **名前順**（OS のファイラと同じ自然順: 数字を数として比べ、大小を区別しない比較）、`s` で **日付順（新しい順）**。`..` は常に先頭（並びは**必須**。`dired-list` の `entries` の順と、AI が行で指す位置が各実装で同じになるように）。
- ポイントは作った直後は 2 行目の項目（`..` の次）の名前の頭。読み直し・並べ替えではポイントの行の名前を保つ。
- **固有**: 権限の 9 字の出し方と自然順の比べ方は実装が決める（OS 差分）。どちらにしても「41 桁目から名前」は守る。

**モードのキー**（`dired-mode`。親 `special-mode`。必須）
| キー | コマンド | 振る舞い |
|---|---|---|
| `d` | `dired-flag-file-deletion` | 消す印を付けて次の行へ（`..` には付けない）。前置引数 `count` 回 |
| `u` | `dired-unmark` | 印を外して次の行へ |
| `x` | `dired-do-flagged-delete` | 印のあるものを消す（下） |
| `C` | `dired-do-copy` | ポイントの行のファイルを写す（下） |
| `RET`・`f` | `dired-find-file` | 開く。ディレクトリなら Dired |
| `^` | `dired-up-directory` | 上のディレクトリの Dired へ。いたディレクトリの行にポイントを置く |
| `s` | `dired-sort-toggle-or-edit` | 名前順と日付順を切り替える。モードラインの名前に ` by date`／` by name` を足す |
| `n`・`SPC`・`C-n`・`<down>` | `dired-next-line` | 次の項目の名前の頭へ |
| `p`・`C-p`・`<up>` | `dired-previous-line` | 前の項目の名前の頭へ |
| `g` | `revert-buffer` | 一覧を読み直す（印は残る。無くなった名前の印は捨てる） |
| `q` | `quit-window` | 前のバッファを出し、Dired はバッファの一覧の最も古い側へ回す（`C-x b` の既定にならないように） |

- **`dired-do-flagged-delete`**（引数 `confirm`: boolean、既定 false）: 構造化の呼び出しでは `confirm: true` が無いと誤り「`confirm: true で消す`」。対話では「`Move to Trash <名前|N files>? (yes or no) `」（`delete-by-moving-to-trash` が nil なら `Delete …`）と尋ね、`y` で始まる答えで消す。印が無ければ「`(No deletions requested)`」。
  - 既定（設定項目 `delete-by-moving-to-trash` が t）は**ゴミ箱へ移す**。nil ならすぐ消す。ディレクトリは中身ごと（追加の確かめなし）。
  - 消せなかったものは印を残す。戻り値は消した数（integer）。エコー: 全部成功なら「`Moved to Trash N files`」／「`Deleted N files`」（1 件なら `file`）、失敗があれば「`N 件を消し、M 件は消せませんでした: a, b`」。
  - **固有**: ごみ箱相当への移し方は実装が決める（取り消し可能な削除。OS 差分）。
- **`dired-do-copy`**（引数 `to`: string）: **ポイントの行の 1 つだけ** を写す（印は見ない）。`to` が既にあるディレクトリならその中へ同じ名前で。行き先が既にあれば誤り「`既にあります: <パス>`」。ディレクトリは中身ごと。`..` の行では誤り「`写すファイルの行で使います`」。エコー「`Copied <名前> → <行き先>`」。
- **`dired-list`**（引数なし・記録しない）: 戻り値
```json
{"directory": "{home}/work", "entries": [
  {"name": "..", "dir": true, "size": 384, "modified": "2026-11-29T01:12:00Z", "flagged": false},
  {"name": "old.txt", "dir": false, "size": 812, "modified": "2026-11-28T12:40:00Z", "flagged": true}]}
```
  `modified` は ISO 8601（UTC、`Z`）。`size` はバイト数。並びは画面と同じ。

**保存する状態**: なし（印・並び順はバッファの中だけ）。

**既知の保留**: バックアップに印を付ける操作は保留（バックアップを作らないため）。`m`（汎用の印）・`R`（名前を変える）・`+`（ディレクトリを作る）・印を付けた複数の写しは無い。


---

## 2. M-x compile と next-error

**入口**（必須）
| コマンド | キー | 要点 |
|---|---|---|
| `compile` | なし（M-x） | 引数 `command`（省略でプロジェクトの既定）・`directory`（省略でプロジェクトの根）。戻り値 `{command, directory}` |
| `recompile` | `*compilation*` で `g` | 最後のコンパイルを同じディレクトリで。まだなら誤り「`まだ M-x compile を走らせていません`」 |
| `kill-compilation` | `C-c C-k`（compilation-mode） | いまのバッファ（無ければ `*compilation*`）の処理を止める。走っていなければ誤り「`No compilation is running`」 |
| `next-error` | `C-x \``・`M-g n`・`M-g M-n` | 次のエラーの場所へ。`count` 回（負なら前へ） |
| `previous-error` | `M-g p`・`M-g M-p` | 前のエラーの場所へ |
| `compile-goto-error` | `RET`・`C-c C-c`（compilation-mode） | ポイントの行のエラーへ |
| `compilation-next-error`／`compilation-previous-error` | `n`／`p`（compilation-mode） | バッファの中で次・前のエラーの行へ移るだけ（ソースは開かない） |
| `project-info` | なし | 戻り値 `{root, type, command}` か `null`（記録しない） |

**既定のコマンドの決め方**（必須）
1. 走らせる場所の候補 = いまのバッファのディレクトリ（`default-directory`）。
2. そこから上へたどり、各ディレクトリで、**登録順に** プロジェクトの種類の目印（markers）を見る。目印のどれかがそのディレクトリの直下の名前に一致し、かつ種類の `command` が `null` 以外を返す最初のもの → **根と種類**。`/` まで見つからなければ「プロジェクト無し」。
   - 目印の `*` は 1 か所だけの、名前の前方一致＋後方一致（`*.proj` は「`.proj` で終わる名前」）。ほかの記号は字のまま。
3. コマンド = 根で覚えているコマンド（`compile-commands.json`）＞ 種類の `command(根)` ＞ `make`。プロジェクト無しなら、バッファのディレクトリで覚えているコマンド ＞ `make`、場所はバッファのディレクトリ。
4. 対話（M-x compile）では「`Compile command: `」に既定を入れて尋ねる（履歴 `compile`）。場所は手順 2・3 の場所。

**プロジェクトの種類**（同梱の `Resources/scripts/project-types.js`。**必須**: 各実装とも同梱のこのファイルをそのまま読むので、種類の名前・目印・コマンド・登録の順は同じになる。OS で違うものはファイルの中で `nem.platform` で分けてある）。登録の順（優先順位）はこのファイルが正である。OS に依らない種類の例:
```js
nem.defineProjectType({name: "cargo",  markers: ["Cargo.toml"], command: "cargo build"});
nem.defineProjectType({name: "go",     markers: ["go.mod"], command: "go build ./..."});
nem.defineProjectType({name: "node",   markers: ["package.json"], command: function (root) {
  // package.json の scripts.build があれば <runner> build、無く scripts.test があれば <runner> test、どちらも無ければ npm install。
  // runner: pnpm-lock.yaml があれば "pnpm"、yarn.lock があれば "yarn"、ほかは "npm run"。package.json が読めなければ "npm run build"
}});
nem.defineProjectType({name: "cmake",  markers: ["CMakeLists.txt"], command: "cmake -S . -B build && cmake --build build"});
nem.defineProjectType({name: "make",   markers: ["Makefile", "makefile", "GNUmakefile"], command: "make"});
```
- `nem.defineProjectType({name, markers, command})`: `command` は文字列か関数（根を受けて文字列か `null`）。**同じ name を登録し直すと、同じ位置で置き換える**（順番＝優先順位は変わらない）。新しい name は末尾に足す。利用者は 状態の置き場の `init.js` で足す（js-api.md §3.7）。
- OS ごとに目印・コマンドが違う種類（その OS のビルド道具を使うもの）は、同梱のファイルの中で `nem.platform` で分けて登録する。具体は `docs/osdepend/features.md`。同梱のファイルは各実装で同じものを保つ。

**走らせ方**（必須の部分と固有の部分）
- 裏で走らせ、出力を少しずつバッファの末尾に足す（行がそろった分ずつ）。走っている間も編集できる（**必須**）。同じバッファで走っているものがあれば止めてから始める。
- **固有**: 走らせるシェル・引用・出力の文字コードは実装が決める（OS 差分）。環境に `TERM=dumb`・`NO_COLOR=1`・`CLICOLOR=0` を足す。標準入力は空、標準出力と標準エラーは混ぜる。
- 出力は `shell-command` と同じ読み方（§4。UTF-8 → CP932 の判定、どちらでもなければ UTF-8 として読めないバイトを置換文字に、`CR LF` → `LF`）で、行のそろった分ずつ読む（**必須**）。ESC の色の列（`ESC [ 数字;… 文字`）は取り除く。
- 窓に出ていなければ別の窓に出す。末尾にポイントがある窓は出力を追う。

**バッファ名**: `*compilation*`（必須）。

**書式**（見出しの行・終わりの行・エコーは**必須**〈§0 の文言の扱い〉。人と AI が読む）
```
-*- compilation; directory: {home}/work/proj -*-
Compilation started at 2026-11-29 10:20:01

make
src/dired.c:41:9: error: 'x' undeclared

Compilation exited abnormally with code 1 at 2026-11-29 10:20:07, duration 5.8 s
```
- 終わりの行: `Compilation finished at …`／`Compilation exited abnormally with code N at …`／`Compilation interrupt at …`（止めたとき）、続けて `, duration <秒 小数 1 桁> s`。
- エコー: 始め「`Compiling: <command>`」、終わり「`Compilation finished`」などに、エラーの行があれば「`（エラー・警告 N 件。C-x \` で次へ）`」。

**エラーの行の解析**（必須）
- この正規表現はコアに書かない（AD-5: 出力の読み方は JS。2026-11-30）。同梱の `project-types.js` が設定項目 `compilation-error-regexp`（string・組 `compile`）で宣言し、コアはその値を ICU（`^` は行頭）で読む。利用者は差し替えられる。この設定は compile 用で、grep には効かない（grep は `grep-result-regexp`・下の grep の節）。どちらで読むかはバッファのモードで決める（**必須**）: `grep-mode` とその子は grep 用、ほかは compile 用。利用者の正規表現で組 1・2 が無い・当たらない行は場所の行にしない。組 3 は無くてよい（**必須**: 組が足りなくても落ちない）。値が無い・空・正規表現として読めないときは、エラーの行は無いものとする（誤りは出さない）。宣言の既定値:
```
^(?:\s*-->\s*)?((?:[A-Za-z]:)?[^\s:][^:\n]*?)[:(](\d+)(?:[:,](\d+))?\)?(?::|\s|$)
```
- 行ごとに当てる（ICU、`^` は行頭）。群 1 = ファイル、群 2 = 行、群 3 = 桁（無ければ 1）。`-->` は rustc の形。
- **ファイルが実在し、ディレクトリでないときだけ** エラーの行とみなす。相対パスはバッファの `directory`（走らせた場所）から解く。
- 行・桁は 1 始まり。桁は文字の数で、行末を超えれば行末。
- **形（必須。2026-12-03 に広げた。実装どうしで同じ文字列）**: ファイルの前の `C:` のようなボリューム名（`C:/src/a.c:12:5: error`）と、MSVC の `a.c(12,5): error`・`a.c(12): error`（行と桁を `(` `,` `)` で囲む形）も一致する。群の番号は変わらない（群 1 = ファイル〈ボリューム名を含む〉・2 = 行・3 = 桁）。ファイルの名前が `(` を含んでも、直後が数字でなければ名前の一部として読む。群 1 が実在するファイルを指さない行（`x = f(1) + 2` のような出力）はエラーの行にしない。

**next-error の規則**（必須）
- 対象のバッファは、最後に compile か grep を走らせた（または `compile-goto-error` を使った）バッファ。無ければ誤り「`No compilation or grep buffer`」。
- 「いまのエラーの行」を覚えていて、次へ（前へ）エラーの行を探す。新しく走らせると最初から（先頭の前）。尽きたら誤り「`Moved past last error`」／「`Moved back before first error`」。
- 見つけたら: `*compilation*` の窓をその行へ動かし、**ソースは別の窓**に開く（いまの窓が `*compilation*` なら、ほかの窓を使い、無ければ上下に分ける）。ポイントを行・桁へ。エコーにエラーの行の本文。
- `compile-goto-error` は compilation-mode（とその子 grep-mode）の中でだけ使える（誤り「`*compilation*・*grep* の中で使います`」）。エラーの行でなければ「`No error here`」。

**モードのキー**（`compilation-mode`。親 `special-mode`）: `RET`・`C-c C-c` → `compile-goto-error`、`C-c C-k` → `kill-compilation`、`n`／`p` → `compilation-next-error`／`compilation-previous-error`、`g` → 再実行（`recompile`）。

**色付け**（推奨。2026-11-30 から同梱の `project-types.js` が `nem.setModeSyntax("compilation-mode", …)` で宣言する。コアはモードを `numbers: false` の空の規則で作る）: 上の解析の正規表現（`compilation-error-regexp` の**既定値と同じ文字列**。設定を差し替えても色は変わらない）の群 1 → `error-location`、`(?i)\b(error|fatal error)\b` → `error`、`(?i)\bwarning\b` → `warning`、`^Compilation (finished|started).*` → `comment`、`^Compilation exited abnormally.*` → `error`。

**保存する状態**: ディレクトリごとのコマンド（`<状態の置き場>/compile-commands.json`。files-state.md §1.6）と、履歴 `compile`（history.json）。

**既知の保留**: なし（Survival Card の `make -k` 既定は、プロジェクトの種類からの既定に置き換えた・利用者の決定）。


---

## 3. M-x grep

**OS によっては標準の grep が無い（実装は必ず読むこと）**: 実装が走らせる道具は同じとは限らない。出力の形は道具が決めるので、次のとおりにする。
- **必須**: 走らせる道具は設定項目 `grep-command`、出力の読み方は設定項目 `grep-result-regexp`。どちらも利用者が変えられる設定にし、コアに固定しない。名前・型・組（group）・意味は各実装で同じ。
- **必須**: この 2 つは 1 組で扱う。道具を替えたら、読み方もその出力に合わせる。読み方には compile の `compilation-error-regexp` を使わない（別の設定）。
- **必須**（2026-12-03 に定めた）: コアの宣言の既定 `grep-command` は**全実装で同じ** `grep -rnHI --exclude-dir=.git -e`。OS ごとの道具の選択は、同梱の `grep.js` が `nem.platform` で分け、**既定値だけ**宣言し直して行う（下の「設定項目」）。読み方の既定値（`grep-result-regexp`）も同梱の `grep.js` が宣言する。標準の grep が無い OS の実装は、PATH に grep が無いとき、grep の選択肢と語と場所だけの命令を**実装自身の検索**で走らせ、この既定のまま同じ集合（`.gitignore` に従わない・バイナリは飛ばす）を探す（外部の道具に頼らない。結果の集合が変わる別の道具を既定にしない）。

**入口**（必須）: `grep`（キーなし）。引数 `pattern`（string、省略可）・`directory`（省略でいまのディレクトリ）・`command`（コマンドの全体、省略可）・`limit`（integer、既定 200）。`pattern` も `command` も無ければ誤り「`pattern か command が要ります`」。

- **対話**（M-x grep）: 「`Run grep (like this): `」に `<grep-command> ` を入れて尋ねる（履歴 `grep`）。入力が ` .` で終わらず ` -- ` も含まなければ末尾に ` .` を足し、`command` として渡す。
- **`command` だけ**（対話を含む）: compile と同じ仕組みで裏で走らせ、`*grep*` に流す。戻り値 `null`。
- **`pattern` を渡す**（AI・MCP 向け）: コマンドは `<grep-command> '<pattern をシェル用に引用>' .` を **`directory`（省略でいまのバッファのディレクトリ）で**走らせる。**終わるまで待ち**（`shell-command-timeout` 秒まで。過ぎたら止める）、結果を返し、同じ結果を `*grep*` にも出す。
  - **待ち方（必須。追跡表 S-29。Emacs の `compilation-start` と同じ「子を非同期で走らせ、走っているあいだも編集できる」）**: 待つあいだも打鍵・タイマー・描画・ほかの要求を止めない。子は非同期で走らせ、値の届け方は呼び出しの種類で決まる:
    - **外の口**（remote-mcp.md §2.5）・**`M-x ai` のツール**: 結果は**終わりに届く**（応答を保留し、完了で返す。ツールの結果の文字列・MCP の結果として）。それまで中核は通常どおり打鍵・ほかの要求・タイマー・描画に応じる。
    - **JS の `nem.call`・`call-command`**（戻り値が要る同期の呼び出し）: 呼び手へ値を戻すまで主ループを回しながら待つ（`sleep-for` と同じ作り。タイマー・描画は進む。キーは `C-g` だけ見て、ほかは待つあいだに処理しない）。
    - **再入**（待つあいだに同じ呼び出しがもう一度来る。別の接続・次のツール・JS のタイマーから）: 互いに独立。呼び出しごとに自分の子・出力・時間切れを持ち、終わった順に返る。`*grep*` は終わった順に最後の結果で置き換わる（`*grep*` で走っている `command` だけの grep があれば、compile と同じく止めて置き換える）。
    - **取り消し**: `C-g`（`keyboard-quit`）は待っている `pattern` つきの grep をすべて止める。子を止め、出ていた行までを `*grep*` に出し（終わりの行は時刻なしの `Grep interrupted`）、呼び出しは誤り「`grep: 取り消されました`」で返る（エコーは `keyboard-quit` の `Quit`）。時間切れ（`shell-command-timeout`）は取り消しと別で、従来どおり誤りにしない（上の「時間切れ」）。
  - 結果の行 = 出力のうち、対話の grep と同じ解析（下の「結果の行の解析」。ファイルが `directory` から見て実在するもの）に合う行。件数もこれで数える（対話の grep と同じ数）。
  - 戻り値（string）: 結果の行を `limit` 行まで改行でつなぎ、超えたら `…ほか N 件`、最後に `（N 件）`。0 件なら `（見つかりません）`。
  - 時間切れ: 止めるまでに出た結果で上と同じ戻り値を作り、末尾に `\n（時間切れ: N 秒で止めました。途中までの結果。shell-command-timeout で延ばせます）` を足す（誤りにはしない）。エコー「`Grep timed out（N 秒で止めました）`」。
  - 時間切れでなく終了コードが 2 以上なら誤り「`grep が失敗しました（終了コード N）: <出力の先頭 300 字>`」。
  - シェルの引用は `'…'`、中の `'` は `'\''`（**固有**。シェルの引用は実装が決める。OS 差分）。

**設定項目**: `grep-command`（コアの宣言の既定 `grep -rnHI --exclude-dir=.git -e`）。後ろに探す語と場所が付く前提の文字列。同梱の `grep.js` は、ripgrep が OS ごとの既知の場所のどれかにあれば（場所は `nem.platform` で分ける。OS 差分）、`grep-command` を**同じ宣言で既定値だけ** `<rgのパス> -n --no-heading --color=never -e` に変えて宣言し直す。全体の値ではないので、`save-options`・customize で custom.json に書かれず、利用者の値（custom.json・`set-option`・init.js）がいつも勝つ。registry.json はコアの宣言の既定のまま出す。

**バッファ名**: `*grep*`。

**書式**（見出しの行・終わりの行・戻り値・エコーは**必須**〈§0〉）
```
-*- grep; directory: {home}/work/proj -*-
Grep started at 2026-11-29 10:30:00

grep -rnHI --exclude-dir=.git -e TODO .
./src/dired.c:12:// TODO: x

Grep finished with 1 match found at 2026-11-29 10:30:00
```
- 終わりの行: `Grep finished with N matches found`（1 件なら `match`）／`Grep finished with no matches found`（終了コード 0 か 1 で 0 件）／`Grep exited abnormally with code N`／`Grep interrupted`、続けて ` at <時刻>`。件数は結果の行の解析（下）で数える（実在するファイルを指す行の数）。
- `pattern` を渡した呼び出しでは見出しの 2 行目（`Grep started …`）が無く、終わりの行は時刻なしで `Grep finished with N match(es) found`（N は結果の行の数）／`Grep finished with no matches found`／`Grep exited abnormally with code N`／`Grep interrupted (timed out after N s)`。
- エコー: 「`Grep: N 件（C-x \` で次へ）`」か「`Grep: 見つかりません`」。

**モードのキー**（`grep-mode`。親 `compilation-mode`）: 親と同じ（`RET`・`C-c C-c` で場所へ、`n`／`p`、`g` でもう一度、`C-x \`` で次の結果）。

**結果の行の解析**（**必須**。2026-11-30 に compile 用の設定から分けた）: 同梱の `grep.js` が設定項目 `grep-result-regexp`（string・組 `grep`）で宣言し、コアは件数・戻り値・場所へ飛ぶ（`RET`・`C-c C-c`・`C-x \``・`n`／`p`）をこの値で読む。組と読み方の決まりは compile の「エラーの行の解析」と同じ（組 1 ファイル・2 行・3 桁は任意、ICU）。grep の出力とコンパイラの出力は形が別々に決まるので、受ける側も分ける。利用者は `grep-command` を出力の形の違う道具に替えたとき、これを合わせて変える。宣言の既定値:

```
^(?:\s*-->\s*)?((?:[A-Za-z]:)?[^\s:][^:\n]*?)[:(](\d+)(?:[:,](\d+))?\)?(?::|\s|$)
```

既定の読み方は compile の既定と同じ文字列（上の広げた形。別の設定である。2026-12-03 に広げた）。grep の出力には MSVC の形は現れないが、同じ文字列にして片方だけ古くならないようにした。

**色付け**（推奨。同梱の `grep.js` が `nem.setModeSyntax("grep-mode", …)` で宣言する）: `^([^\s:][^:\n]*?):(\d+):` の群 1 → `error-location`・群 2 → `number`、`^Grep (started|finished).*` → `comment`（設定を差し替えても色は変わらない）。

**保存する状態**: 履歴 `grep`（history.json）。

**既知の保留**: なし。


---

## 4. M-! と M-|（シェルのコマンド）

**入口**（必須）
| コマンド | キー | 引数 | 戻り値 |
|---|---|---|---|
| `shell-command` | `M-!`（`C-u M-!` で `insert: true`） | `command`・`insert`（既定 false） | `{status, output, timedOut}`。末尾 `&` のときは端末のバッファ名（string） |
| `shell-command-on-region` | `M-|`（`C-u M-|` で `replace: true`） | `command`・`replace`（既定 false） | `{status, output, timedOut}` |

- `command` は前後の空白を除く。空なら誤り「`コマンドが空です`」。対話の問い「`Shell command: `」「`Shell command on region: `」（履歴 `shell-command`）。
- **末尾が `&`**（`shell-command` だけ）: `&` を除いたコマンドを**端末のバッファ** `*Async Shell Command*` で裏で走らせる（AD-4 の端末）。
- それ以外は**終わるまで待つ**。待つ上限は設定項目 `shell-command-timeout`（秒、既定 30、1 未満は 1）。過ぎたら止め、エコー「`Shell command timed out（N 秒で止めました）`」。止めたかどうかは戻り値の `timedOut`（boolean）に入る。
- 走らせ方（**固有**）: シェルは実装が決める（OS 差分）。いまのバッファのディレクトリで走らせ、環境に `TERM=dumb` を足し、標準出力と標準エラーは混ぜる。`shell-command-on-region` は領域の文字列を UTF-8 で標準入力に渡す（それ以外は標準入力は空）。末尾 `&` と端末・compile の走らせ方も実装が決める。
- 出力の読み方（必須）: ファイルと同じ判定（UTF-8 → CP932、`CR LF` → `LF`。files-state.md §3.2）。どちらでも読めなければ UTF-8 として読み、読めないバイトは置換文字。compile・grep の出力も同じ読み方。`output` はその文字列（末尾の改行を含む）。`status` は終了コード。

**出力の行き先**（必須）
- `insert: true`: 出力をポイントに入れる。マークを入れた末尾に置き、ポイントは入れた頭に残る。失敗（終了コード ≠ 0）ならエコー「`(Shell command failed with code N)`」。
- `replace: true`: 領域を消して出力を入れる。マークは頭、ポイントは末尾、領域の強調は外す。読み取り専用のバッファでは誤り「`Buffer is read-only: <名前>`」。
- どちらでもない（表示）: 末尾の改行を 1 つ除いて、
  - 空 → エコー「`(Shell command succeeded with no output)`」か「`(Shell command failed with code N) and no output`」
  - 1 行で 200 字未満 → エコーにその行（失敗なら後ろに `  (Shell command failed with code N)`）
  - それ以外 → バッファ `*Shell Command Output*`（special-mode）に入れて別の窓に出す。失敗ならエコーに失敗の文言。
- `shell-command-on-region` はマークが無ければ誤り「`The mark is not set now, so there is no region`」（マークがあれば強調されていなくても領域とみなす）。

**バッファ名**: `*Shell Command Output*`・`*Async Shell Command*`。

**書式**: 出力そのまま。

**モードのキー**: `*Shell Command Output*` は special-mode。

**保存する状態**: 履歴 `shell-command`。

**既知の保留**: なし（M-x shell は M-x terminal と同じ。行単位の shell-mode は保留）。


---

## 5. キーボードマクロ

**入口**（必須）
| コマンド | キー | 振る舞い |
|---|---|---|
| `start-kbd-macro` | `C-x (`（`C-u C-x (` で `append: true`） | 記録を始める。記録中なら誤り「`Already defining keyboard macro`」。`append` なら最後のマクロの後ろに足す。エコー「`Defining kbd macro...`」／「`Appending to kbd macro...`」 |
| `end-kbd-macro` | `C-x )` | 記録を終え、最後のマクロにする。戻り値は記録したコマンドの数。記録中でなければ誤り「`Not defining kbd macro`」 |
| `call-last-kbd-macro` | `C-x e` | 最後のマクロを `count` 回流す。続けて **繰り返しのキーだけ**（呼んだキー列の最後のキー。`C-x e` なら `e`）を打つともう一度（前置キーの途中でないとき）。エコー「`(Type e to repeat macro)`」（すでに別の文言が出ていれば出さない）。待ちとエコーは、キー列（2 打以上）で、引数なしか正の `count` で、対話で呼んだときだけ（`C-u 0 C-x e`・負の数では立てない。`M-x`・1 打の割り当て・外の口・JS・call からは立てない） |
| `kmacro-start-or-end` | `<f3>` | 記録していなければ始め、記録中なら終える |
| `kmacro-end-or-call-macro` | `<f4>` | 記録中なら終え、そうでなければ最後のマクロを `count` 回流す |
| `name-last-kbd-macro` | なし | 最後のマクロに名前 `name` を付けてコマンドにし、すぐ保存する |
| `kbd-macro-contents` | なし | 最後のマクロ（または `name` のマクロ）を `[{name, args}]` で返す |
| `describe-kbd-macro` | なし | 最後のマクロを `*Help*` に番号付きで出す |
| `list-kbd-macros` | なし | 名前を付けたマクロを `{名前: [{name, args}]}` で返し、`*Help*` にも出す |
| `delete-kbd-macro` | なし | 名前のマクロを消す（保存からも） |

**記録の規則**（必須。AD-2）
- 記録するのは「対話で実行された、記録してよい（recordable）コマンドの、いちばん外側の呼び出し」を `{name, args}` で。`args` は**解決済みの値**で、既定値と同じ引数は入れない。ミニバッファで集めた値は引数として記録する（ミニバッファの中の打鍵は記録しない）。前置引数は `count` などの引数になる。
- 続けて打った 1 文字ずつの `self-insert-command`（どちらも `count` が 1）は 1 つにまとめる: `{name: "self-insert-command", args: {text: "abc"}}`。
- isearch は結果を `search-forward {string, count}`／`search-backward`（正規表現なら `re-search-forward {regexp, count}`／`re-search-backward`）として記録する。記録は始めた位置から再生して抜けた時点のポイントに着く形: 最後の向きで n 回で着けば `count: n`（1 なら省く）の 1 つ、向きを替えて始めた位置の反対側にいる（一周した）なら「逆の向きで一致の向こうの端まで k 回」と「最後の向きで 1 回」の 2 つ（commands.md §9.3）。失敗したまま抜けた検索は記録しない。
- query-replace は応答の列ごと `query-replace {from, to, answers}`（正規表現は `query-replace-regexp`）として記録する（§8）。
- マクロの記録・再生のコマンド自身、状態を読むだけのコマンド、M-x・C-g・前置引数・isearch の入口は記録しない（recordable: false の一覧は `generated/commands.md` の `rec` 列）。
- 再生中に流れたコマンドは記録しない（マクロの中でマクロを流しても二重に記録しない）。

**再生の規則**（必須）
- `count` 回（既定 1）、列を順に構造化の呼び出し（対話なし）で流す。誤りが出たら止めて、その誤りを返す。
- `count` が 0 以下: 誤りが出るまで繰り返す（最大 100000 回）。その誤りは表に出さない。
- 空のマクロ・まだ無いときは誤り「`No kbd macro has been defined`」。記録中に `call-last-kbd-macro` は誤り「`Can't execute anonymous macro while defining one`」。

**名前付け**（必須）
- 名前は空白を含まない、空でない文字列（誤り「`名前に空白は使えません: <名前>`」）。既にある実装済みのコマンド（名前付きマクロ以外）と同じ名前は誤り「`<名前> は既にあるコマンドです`」。名前付きマクロ同士なら置き換える。
- 名前を付けたマクロは普通のコマンドとして登録簿に載る（M-x で呼べ、MCP・AI のツールにもなる）。説明は「`キーボードマクロ（N 個のコマンド）: a → b → c`」、引数は `count`。
- エコー「`Macro named <名前>（保存しました）`」。

**バッファ名**: `*Help*`（describe・list）。

**書式**（推奨）: `describe-kbd-macro` は
```
最後のキーボードマクロ（3 個のコマンド。AI のツールコールと同じ形・AD-2）

1. self-insert-command {"text":"// "}
2. move-beginning-of-line
3. next-line

M-x name-last-kbd-macro で名前を付けるとコマンドになる。
```
（1 行は `<名前>` か `<名前> <args の JSON>`）

**モードのキー**: なし。

**保存する状態**: 名前を付けたマクロ（`<状態の置き場>/macros.json`。files-state.md §1.5）。最後の無名のマクロは保存しない。

**既知の保留**: マクロの中のカウンタ（Emacs の `C-x C-k C-i` など）は無い。`<f3>` は Emacs と違い「カウンタを入れる」ではなく「記録の開始と終了の切り替え」。


---

## 6. レジスタ

**入口**（必須）
| コマンド | キー | 振る舞い |
|---|---|---|
| `copy-to-register` | `C-x r s`・`C-x r x` | 領域の文字列をレジスタに写す。領域の強調を外す。マークが無ければ誤り「`The mark is not set now, so there is no region`」 |
| `insert-register` | `C-x r i`・`C-x r g` | レジスタの文字列をポイントに入れる。マークを入れた末尾に、ポイントは頭に。文字列でなければ誤り「`Register does not contain text`」 |
| `point-to-register` | `C-x r SPC` | ポイントの位置（バッファ名＋目印）を覚える |
| `jump-to-register` | `C-x r j` | 覚えた位置へ（そのバッファへ切り替える）。位置でなければ「`Register doesn't contain a buffer position`」、バッファが無くなっていれば「`That register's buffer no longer exists`」 |

- 引数は `register`（string）。対話では**次に打った 1 文字**を名前にする（`SPC` は空白、`C-g` でやめる。修飾付きのキーなど 1 文字でないものは「`レジスタには 1 文字を使います: <キー>`」で鳴らす）。構造化の呼び出しでは文字列をそのまま名前に使う（1 文字に限らない＝事実）。
- 位置は目印（Marker）なので、その後の編集で動く。
- 1 つのレジスタは文字列か位置のどちらか（上書き）。

**バッファ名**: なし。 **書式**: なし。 **モードのキー**: なし。

**保存する状態**: なし（再起動で消える）。

**既知の保留**: 矩形のレジスタ・数のレジスタ・`C-x r w`（窓の構成）は無い。Rectangles は保留（docs/survival.md）。


---

## 7. M-/（dabbrev-expand）

**入口**（必須）: `dabbrev-expand`（`M-/`）。引数なし。

**振る舞い**（必須）
- 語の文字: 文字（Unicode の letter）・数字・`_`、それにモードの規則の「語の記号」（`extraWordChars`）。
- ポイントの前の語の頭（prefix）を取り、**大小を区別して** prefix で始まる語を、近い順に候補にする:
  1. いまのバッファの、prefix より前にある語（近い＝後ろのものから）
  2. いまのバッファの、prefix より後ろにある語（近いものから）
  3. ほかのバッファ（最近使った順）の語（バッファの頭から）。端末のバッファと、名前が空白で始まるバッファは見ない
- 重複と prefix 自身は除く。最初の候補で prefix を置き換える。
- **直前のコマンドも `dabbrev-expand` で、入れた語がそのまま残っていれば**、次の候補に入れ替える。尽きたら打ってあった prefix に戻し、誤り「`No further dynamic expansion for ‘<prefix>’ found`」。
- prefix が空なら誤り「`No dynamic expansion for “” found`」、候補が無ければ「`No dynamic expansion for ‘<prefix>’ found`」。

**バッファ名**: なし。 **書式**: なし。 **モードのキー**: なし。 **保存する状態**: なし。

**既知の保留**: 大小を合わせる（Emacs の case の置き換え）はしない。


---

## 8. query-replace

**入口**（必須）
| コマンド | キー | 引数 | 戻り値 |
|---|---|---|---|
| `query-replace` | `M-%` | `from`・`to`・`answers`（省略で `!`） | 置き換えた数（integer） |
| `query-replace-regexp` | `C-M-%` | 同上（`from` は ICU の正規表現、`to` は `$0`・`$1` が使える） | 同上 |

**範囲**（必須）: 領域が**強調されている（active）ときだけ**その中、ほかはポイントから末尾まで。始めると強調は外す。範囲の終わりは目印で持ち、置き換えで伸び縮みする。

**照合**（必須）
- 文字列: isearch と同じ。`from` に大文字が 1 つも無ければ大小を区別しない（§11）。
- 正規表現: §12 の規則（`^`・`$` は行ごと、大小の扱いも同じ）。**空の一致は置き換えない**（次の文字から探し直す）。
- 置き換える文字列: 文字列の置換では `to` をそのまま入れる（大小を合わせない）。正規表現では ICU の置換の書き方（`$0`・`$1`…、`\$` で `$` そのもの）。

**応答**（対話中のキー。必須。`answers` の文字も同じ）
| キー（文字） | 意味 | 記録される文字 |
|---|---|---|
| `SPC`・`y`・`Y` | 置き換えて次へ（`query-replace-act`） | `y` |
| `,` | 置き換えて留まる（次の `y`・`SPC` で、置き換えずに次へ。`query-replace-act-and-show`） | `,` |
| `DEL`・`n`・`N` | 飛ばして次へ（`query-replace-skip`） | `n` |
| `!` | 残りをすべて置き換えて終わる（`query-replace-automatic`） | `!` |
| `.` | 置き換えて終わる（`query-replace-act-and-exit`） | `.` |
| `^` | 一つ前に通った一致の頭へ戻り、そこから探し直す（置き換えは元に戻さない。置き換えた所はふつう飛び越えて次の一致になる）。戻れなければ鳴らし、`answers` に積まない（`query-replace-backup`） | `^` |
| `RET`・`C-m`・`q` | 終わる（`query-replace-exit`） | `q` |
| `C-g`・`C-]` | やめる（記録しない・「`Quit`」。`query-replace-quit`） | — |
| `?`・`C-h`・`<f1>` | 応答の一覧をエコーに出す（`query-replace-help`） | — |

- **応答のキーはコマンドへの割り当て**（AD-1）: 質問の途中はキー状態 `query-replace`（keymaps.query-replace。`bindings.js` の宣言）で、各キーは `query-replace-act`・`-skip`・`-act-and-show`・`-act-and-exit`・`-automatic`・`-backup`・`-exit`・`-quit`・`-help` の 9 つのコマンドへ引く（ad1-commands §7.1。Emacs の `query-replace-map` の答えに当たる。Emacs に無い名前の追加）。質問の途中だけ効き、質問が無ければ誤り `query-replace is not active`。
- **割り当ての無いキー（1 文字も含む）は、置換を終えてから、そのキーを普通に処理する**（Emacs の `replace.el` の `mode-exited`。以前の「1 文字は鳴らして無視」は Emacs と違うので直した。2026-12-03）。
- エコー: 「`Query replacing [regexp ]<from> with <to>: (? for help)`」、終わりに「`Replaced N occurrence(s)`」（1 なら単数）。最初の一致が無ければ「`Replaced 0 occurrences`」。
- 終えた後のポイント（必須）: `!`・`.`・`,` で終えたら最後に置き換えた所の後ろ。`q`・`RET` で終えたらいまの一致の後ろ（始めた位置には戻らない）。応答が尽きて終えたときは、その時点の一致の後ろ。最後の一致を `y` で置き換えて一致が尽きたときも、置き換えた文字列の後ろ（Emacs と同じ）。
- 対話で終えたら、`{name: "query-replace"|"query-replace-regexp", args: {from, to, answers: "<記録した文字の列>"}}` として記録の口へ流す（マクロ・AD-2）。
- 読み取り専用のバッファでは尋ねる前に誤り `Buffer is read-only: <名前>`。対話の始まりはコマンドの共通の手順を通り（取り消しの区切り）、対話の全体が 1 回の `undo` で戻る（commands.md §6.1）。
- 構造化の呼び出し: `answers` の文字を順に流す。尽きて置換が続いていれば、そこで終える（残りは置き換えない）。
  ```json
  {"name": "query-replace", "args": {"from": "foo", "to": "bar", "answers": "yny!"}}
  ```

**バッファ名**: なし。 **書式**: なし。 **モードのキー**: 上の応答（置換の最中だけ）。

**保存する状態**: 履歴 `replace`・`replace-regexp`。

**応答の残り**（段 7。ad1-commands §7.4）: `e`・`E`（置換する文字列の編集）・`C-r`（再帰編集。`C-M-c` で戻り `C-]` でやめる）・`C-w`（消して再帰編集）・`C-l`（再描画）・`u`・`U`（置換の取り消し）・`d`（diff）・`C-v`・`M-v`・`<next>`・`<prior>`・`C-M-v` ほか（スクロール）。`answers` の語彙は `y n , . ! ^ q` に `u`・`U`・`e`（置換する文字列の編集。引数 `edits` が文字列を持つ）・`r`・`w`（再帰編集。止まった続きは `query-replace-continue {answers, edits?}`）を足す（再描画・スクロール・`d` は結果を変えないので積まない）。引数 `delimited`・`backward`（`C-u M-%`・`M-- M-%`）。ad1-commands §7.4。

**既知の保留**: 大小の置き換え（Emacs の case-replace）は無い。


---

## 9. isearch（インクリメンタル検索）

**入口**（必須）: `isearch-forward`（`C-s`）・`isearch-backward`（`C-r`）・`isearch-forward-regexp`（`C-M-s`）・`isearch-backward-regexp`（`C-M-r`）。対話だけのコマンド（記録しない）。構造化の代わりは `search-forward`／`search-backward`（引数 `string`・`count`）と `re-search-forward`／`re-search-backward`（引数 `regexp`・`count`）。戻り値は移った位置。

**検索中のキー**（必須。キーはキー状態 `isearch` のキーマップ〈registry の `keymaps.isearch`〉→ コマンドの割り当てで、キーの比較で処理しない。ad1-commands §5・§6）
| キー | コマンド | 振る舞い |
|---|---|---|
| 文字（IME の確定・空白を含む文字入力）・`SPC`・`S-SPC`・`C-j`（改行）・`TAB`（タブ） | `isearch-printing-char`（文字キーは暗黙の割り当て） | 検索語の末尾に足し、**いまの一致の頭から**探し直す |
| `C-s`・`C-M-s`（検索の種類によらず） | `isearch-repeat-forward` | 次の一致へ。向きを変えたときは同じ一致から逆向きに。検索語が空なら前回の検索語を使う（文字列と正規表現で別々に覚える）。**失敗した後にもう一度押すと先頭から回り込む**。前置引数で `count` 回 |
| `C-r`・`C-M-r`（検索の種類によらず） | `isearch-repeat-backward` | 前の一致へ（同上） |
| `DEL` | `isearch-delete-char` | 検索語の最後の 1 文字（`C-w` で足した分は 1 まとまり）を消し、**始めた位置から**探し直す |
| `RET`・`C-m` | `isearch-exit` | 終える（ポイントはそのまま） |
| `C-g` | `isearch-abort` | 失敗している部分があれば、成功するところまで検索語を削る。成功していれば始めた位置に戻ってやめる（「`Quit`」） |
| `C-w` | `isearch-yank-word-or-char` | ポイント（後ろへの検索ではいまの一致の末尾）の文字か、その次の文字が語の文字（Emacs の語の構文 `w`。**`_` は含めない**。`isearch--yank-char-or-syntax` の `'(?w)`。2026-12-03 に決定。#61）なら `forward-word` と同じ範囲（間の非語を飛ばして語の終わりまで）、そうでなければ 1 文字を検索語へ足す（Emacs の `isearch-yank-word-or-char`。ポイントの**直前**の文字は見ない）。検索語に大文字がまだ無ければ小文字にして足す。正規表現の検索では記号を逃がして足す |
| 前置引数（`C-u`・`M-数字`・`M--` と、その途中の数字・`-`） | （前置引数のコマンド） | 検索を終えず、前置引数だけ積む（次の `isearch-*` が `count` に使う。Emacs の `isearch-allow-prefix`） |
| `ESC ESC ESC` | `isearch-cancel` | 検索をやめて始めた位置に戻る（`Quit`） |
| `C-q` | `isearch-quote-char` | 次の 1 打を字として検索語へ（8 進の字コードも） |
| `C-y`・`M-y` | `isearch-yank-kill`・`isearch-yank-pop-only` | キルリングを検索語へ・ひとつ前の kill に替える |
| `M-n`・`M-p` | `isearch-ring-advance`・`isearch-ring-retreat` | 検索の履歴の語をミニバッファで編集 |
| `M-e`・`M-s e` | `isearch-edit-string` | 検索語をミニバッファで編集 |
| `C-M-w`・`C-M-y`・`C-M-z`・`M-s C-e`・`C-M-d` | `isearch-yank-symbol-or-char`・`-yank-char`・`-yank-until-char`・`-yank-line`・`isearch-del-char` | 検索語へ足す・最後の文字を消す |
| `M-c`・`M-s c`／`M-r`・`M-s r`／`M-s w`・`M-s _`・`M-s '`・`M-s SPC`・`M-s i` | `isearch-toggle-case-fold`・`-regexp`・`-word`・`-symbol`・`-char-fold`・`-lax-whitespace`・`-invisible` | 検索の方式を切り替える |
| `M-s M-<`・`M-s M->` | `isearch-beginning-of-buffer`・`isearch-end-of-buffer` | 先頭（末尾）から数えて一致へ |
| `M-%`・`C-M-%` | `isearch-query-replace`・`isearch-query-replace-regexp` | 検索から置換へ |
| `M-s o`・`M-s h r`・`M-s h l` | `isearch-occur`・`isearch-highlight-regexp`・`isearch-highlight-lines-matching-regexp` | 検索を終えて occur・強調 |
| `C-h`・`<f1>`・`<help>` の後 `C-h`・`?`・`b`・`k`・`m` | `isearch-help-for-help`・`isearch-describe-bindings`・`-describe-key`・`-describe-mode` | ヘルプ（検索は続く） |
| そのほかのキー（検索用のキーマップに無いキー） | （なし） | 検索を終えてから、そのキーを普通に処理する（`exit-and-process`） |

- 検索用のコマンド 7 つ（`isearch-repeat-forward`・`isearch-repeat-backward`・`isearch-delete-char`・`isearch-exit`・`isearch-abort`・`isearch-yank-word-or-char`・`isearch-printing-char`）は、**検索中だけ**効く。検索中でなければ（終えた直後を含む）誤り「`isearch is not active`」（`call-command`・外の口・AI のツール・`M-x` のどこから呼んでも。状態は変えない）。`remote` は write・マクロには個別に記録しない（結果は下のとおり 1 つの `search-forward` などで記録する）・戻り値は null。`isearch-printing-char` の `text` を省くと呼んだキーの文字（`C-j` は改行・`TAB` はタブ）。
- 検索用のキーマップへの割り当ての追加・付け替えは `nem.bindKey(キー列, コマンド, {keymap: "isearch"})`（js-api §3.2。`global-set-key` は全体用）。`where-is`・`describe-key`・`describe-bindings`・`apropos-command` は、検索中だけ検索用のキーマップも引く（文字キーは範囲の 1 行 `SPC .. ~` に出す。commands.md §11.5）。

- 前へ探すときポイントは一致の末尾、後ろへは一致の頭。
- 重なる一致（必須。issue #82。2026-12-03 に直した。以前は重なる一致を 1 文字ずつ進んだ）: **重なる一致は 1 つの一致として、次の一致へ進む**（Emacs の `isearch-repeat`。`isearch.el` 1953: 続けての検索はポイントから始める。前向きの一致のポイントは一致の末尾、後ろ向きは頭）。`aaaa` で `C-s aa` は [0,2) に、続く `C-s` は [2,4) に着く（[1,3) には着かない）。`aaa` で `C-s aa C-s` は次が無く失敗する。後ろ向きも同じ（`aaaa` の末尾で `C-r aa` は [2,4)、続く `C-r` は [0,2)）。向きを替えたときも、ポイントから探すので同じ一致に当たる（`C-s aa` の直後の `C-r` は同じ [0,2) の頭へ）。**一致が空のとき**（正規表現の `^`・`x*` など。ポイントが一致の頭と終わりに等しい）だけ、続けての検索は向きへ 1 文字進めて（後ろ向きは 1 文字戻って）から探す（端で進めなければ失敗）。検索を始めた直後の最初の検索は進めない（始めた位置の空の一致をそのまま採る。`isearch-just-started`。`C-M-s ^` を行頭で打つとポイントは動かない）。後ろへの検索は、文字列も正規表現も、**一致の終わりがポイント以下**のものだけを探し、頭が最も後ろのものを採る（Emacs の `re-search-backward`。`search.c` の `search_buffer_re`: `re_search_2` の stop にポイントを渡し、頭をポイントから 1 字ずつ戻して試す。ポイントをまたぐ・越える一致は採らない。重なる一致も見つける）。必須の例: `aaa` の末尾の `C-M-r aa` は [1,3)、`aaaa` の末尾の `C-M-r a+` は [3,4)、行頭の `C-M-r ^` はポイントのまま（空の一致は頭がポイントでもよい）。先読み・``・`$` は一致の外（ポイントの先）の字も見る（Emacs が一致の外の字を `$`・`` で見るのと同じ）。後ろ向きの `C-M-r` を続けると、いまの一致の**頭**から探す（その一致の終わりがポイントなので、前の一致へ移る。同じ一致には当たらない。空の一致のときは 1 文字戻ってから探す）。失敗した後の `C-s`／`C-r` は、前の一致が残っていても先頭（末尾）から回り込む。
- 見つからないとき（失敗）は鳴らし、ポイントは動かさない。
- 終えたとき、ポイントが始めた位置から動いていれば、始めた位置にマークを置く（「`Mark saved where search started`」）。
- エコー（Emacs の `isearch-message-prefix`。`isearch.el` 3538。独立レビュー N6 で決定）: 「`<接頭辞>I-search[ backward]: <語>[ [incomplete input]]`」。接頭辞は小文字の語を次の順に並べ、**全体の先頭の 1 字だけを大文字にする**: `failing `（失敗している）・`wrapped `（失敗の後の `C-s`／`C-r` で端から探し直した。`over` を前に付けて `overwrapped `〔回り込んだ後にポイントが始めた位置を、検索の向きに越えた〕）・`case-sensitive `（失敗していて、大小を区別している）・`regexp `（正規表現）か `word `・`symbol `・`char-fold `。例: `I-search: foo`・`Failing I-search: foo`・`Wrapped I-search: foo`・`Overwrapped I-search: foo`・`Failing regexp I-search: zzz`・`Failing case-sensitive I-search: F`・`Failing I-search backward: zzz`。回り込みの印は、検索語を `DEL` で削って探し直すと消える。正規表現が書きかけで読めないときは `[incomplete input]` を付け、ポイントは動かさない。
- 一致の強調表示（推奨）。

**大小の区別**（必須）: 検索語に**大文字が 1 つも無ければ**大小を区別しない（Unicode の小文字化で比べる）。1 つでもあれば区別する。照合の単位は文字（書記素）。

**search-forward 系の振る舞い**（必須）: `count` 個目の一致へ。前へは一致の末尾、後ろへは一致の頭へ移る。`search-*`・`re-search-*` は、対話で呼んだとき（キー・M-x・マクロの再生）だけ移る前の位置にマークを置く。構造化の呼び出し（外の口・JS）では置かない。`count` が負なら逆向きに探し、0 なら動かない。見つからなければ誤り「`Search failed: "<語>"`」、空の語は「`検索する文字列が空です`」。空の一致（`x*`・`^` など）: **採る**（Emacs の `search_buffer_re` は一致の終わりへ進めるだけで、探し始めの位置の空の一致を飛ばさない）。`re-search-forward` は探し始めの位置の空の一致を採って、ポイントは動かない（`count` 回とも同じ位置のことがある）。`re-search-backward` も同じ（空の一致の頭はポイントでよい）。戻り値は移った後のポイント。

**バッファ名**: なし。 **書式**: なし。 **モードのキー**: キー状態 `isearch` のキーマップ（上の表。検索の最中だけ）。

**保存する状態**: 前回の検索語（起動の間だけ）。

**段 7 の追加**（ad1-commands §6.7）: 上の表の `ESC ESC ESC` 以降の行。決定の細部（切り替えの照合・履歴・結果の記録・occur と強調の新設）は ad1-commands §6.7。

**対象外**: 文字名・補完・貼り付けのキー（`C-x \`・`C-x 8 RET`・`M-TAB`・マウス 2）。`C-\`・`C-^`（入力法）・`C-u M-y`（キルリングの選択）・`C-u M-%`（語の境目・後ろ向きの置換）は ad1-commands §6.7 で実装を決めた。


---

## 10. 検索・置換に共通の位置の扱い

- 検索・置換・`search-lines` などの戻り値の位置は文字の番号（§0）。
- 正規表現の結果の UTF-16 の位置は、文字の途中に当たったら次の文字に丸める（参考。書記素の途中で一致しうる正規表現の結果の扱い）。


---

## 11. 大小の区別の規則（共通・必須）

isearch・`search-forward` 系・`query-replace`・正規表現（`re-search-*`・`isearch-*-regexp`・`query-replace-regexp`・`apropos-command`・`search-lines`）はすべて同じ規則: **パターンの文字列に大文字（Unicode の uppercase）が 1 つも無ければ大小を区別しない**。

正規表現では、**エスケープの文字は数えない**（Emacs の `search-upper-case` と同じ考え）:
- `\` の直後の 1 文字（`\S`・`\W`・`\D`・`\B`・`\A`・`\Z`・`\\` など）は数えない。
- `\p{…}`・`\P{…}`・`\N{…}`・`\x{…}` は `}` まで、`\pL` のような 1 文字の名前はその 1 文字、`\xhh`（2 桁）・`\uhhhh`（4 桁）・`\Uhhhhhhhh`（8 桁）の 16 進数字、`\cX` の `X` は数えない。
- `\Q…\E` の中は字面なので数える。`\\S` の `S` は字面（`\\` が 1 つのエスケープ）なので数える。
- 文字列の検索（正規表現でないもの）では `\` は普通の文字で、すべての文字を数える。


---

## 12. 正規表現

**書き方**（必須）: **ICU の正規表現**（`( )`・`|`・`\b`・`\d`・`\w`・`(?<name>…)`・先読み・後読み）。Emacs 流（`\( \)`・`\|`・`\<`・`\>`）は**保留**（変換しない。利用者 2026-11-29）。

- 照合は複数行モード（`^`・`$` は各行の頭・末尾）。`.` は改行に一致しない（ICU の既定）。
- 大小は §11。
- 置換の書き方は ICU（`$0`・`$1`、`\` でエスケープ）。
- 後ろ向きの検索は「一致の終わりがポイント以下のうち、頭が最も後ろのもの」（§9。Emacs の `re-search-backward`）。探す頭は文字（書記素）の境目だけ: サロゲートペアの後半・結合文字・異体字セレクタ・ZWJ の続き・国旗の 2 つ目の字など、文字の途中から始まる一致は採らない（採ると頭が次の文字の頭へ丸められ、ポイントの位置の空の一致になる）。ポイントの直前の絵文字を `.` や絵文字そのもので探すと、その絵文字の頭に着く。
- 読めないパターンは誤り「`正規表現が読めません: <パターン>`」（isearch では `[incomplete input]`）。
- **固有**: ICU 以外の正規表現エンジンを使う実装は、ICU と違う書き方（`\Q…\E`・Unicode のクラス名など）の差を吸収するか、ICU を使うこと（OS 差分）。

**既知の保留**: Emacs 流の書き方・`\_<`・構文表に依る `\s-` など。


---

## 13. M-q（fill-paragraph）と auto-fill

**入口**（必須）: `fill-paragraph`（`M-q`）・`mark-paragraph`（`M-h`）・`auto-fill-mode`（マイナーモードの切り替え。モードラインの印 `Fill`）。設定項目 `fill-column`（integer、既定 70、**バッファごと**。10 未満は 10 とみなす）。

**段落**（必須）: 空白だけの行（空の行を含む）で区切った、続いた行の塊。ポイントが空の行にあれば次の段落。段落が無ければ何もしない（`mark-paragraph` は誤り「`段落がありません`」）。

**接頭辞**（必須）: 行の頭の、次の正規表現に一致する部分（字下げ＋コメントや引用の印）。
```
^[ \t]*(?:(?://+|#+|;+|>+|\*|--)[ \t]?)?
```
各行は自分の接頭辞を除き、前後の空白を除いてからつなぐ。詰めた結果の行に付ける接頭辞は Emacs の adaptive-fill に近い規則で決める:
- 1 行目: 段落の 1 行目の接頭辞 P1。
- 2 行目から: 段落が 1 行だけなら P1。2 行以上なら 2 行目の接頭辞 P2 を使う。ただし P2 の印（空白とタブを除いた文字列）が P1 の印の頭と一致しないときは、P1 と P2 の文字ごとの共通の頭を使う。
- 例（`fill-column` 20、ぶら下げの字下げ）: `1. aaa bbb ccc ddd` ／ `   eee fff ggg hhh iii` → `1. aaa bbb ccc ddd` ／ `   eee fff ggg hhh` ／ `   iii`。

**詰め方**（必須）
- 「全角の文字」＝最初の Unicode スカラー値が U+1100 以上の文字（幅 2 として数える。ほかは幅 1）。
- 行をつなぐとき、前の行の末尾と次の行の頭が**どちらも全角なら空白を入れない**。ほかは空白 1 つ。
- 空白で語に割り、全角の文字は 1 字ずつを語にする（どこでも折れる）。
- 1 行目から順に、接頭辞＋語を足していき、幅（接頭辞を含む）が `fill-column` を超える語の前で改行し、次の行を 2 行目からの接頭辞で始める。1 行に 1 語は必ず置く。
- 結果が元と同じなら書き換えない。ポイントは段落の末尾へ。
- 例（`fill-column` 20）:
```
// これは長いコメントの行です。日本語でも折れます。
```
→
```
// これは長いコメン
// トの行です。日本
// 語でも折れます。
```

**auto-fill**（必須）: `auto-fill-mode` が有効なバッファで文字を打った後、行の頭からポイントまでの幅が `fill-column` を超えたら、`fill-column` 以内で最後の「空白」か「全角の文字の前」で折り、改行＋接頭辞（その行の接頭辞）を入れる。空白で折るときは空白を消す。接頭辞の中では折らない。

**バッファ名**: なし。 **書式**: なし。 **モードのキー**: なし。

**保存する状態**: `fill-column` を変えて保存すれば custom.json。

**既知の保留**: 箇条書きの `- `・番号付きは接頭辞として扱わない（`--` は扱う）。禁則（句読点を行頭に置かない）は無い。全角の判定は U+1100 以上という粗い規則（事実）。


---

## 14. コメント（comment-line・comment-dwim）

**入口**（必須）: `comment-line`（`C-x C-;`。引数 `count`）・`comment-dwim`（`M-;`。引数なし）。**`comment-dwim` は `comment-line` を count 1 で呼ぶのと同じ**（Emacs の行末コメントの挿入は無い＝事実）。

**振る舞い**（必須）
- コメントの書き方はメジャーモードの色付けの規則から取る: 行コメント（`lineComment` の最初のもの）があればそれ。無ければブロックコメント（開き・閉じ）。どちらも無ければ誤り「`このモードにはコメントの書き方がありません`」。
- 対象の行: 領域が強調されていれば、領域の頭の行から、末尾の 1 文字前がある行まで。そうでなければポイントの行から `count` 行（既定 1）。**空白だけの行は除く**。
- 対象の行が**すべて**（字下げを除いた頭が）開きの印で始まっていれば外す。ほかは付ける。
  - 付ける: 対象の行のいちばん浅い字下げ（空白とタブを 1 文字ずつ数える）の桁に `<開き> ` を入れる。ブロックコメントなら行末に ` <閉じ>` も。
  - 外す: 字下げの後の開きと、続く空白 1 つを消す。行末が ` <閉じ>` ならそれも消す。
- 後: 領域の強調を外す。領域でなかったときは最後の対象の行の次の行の頭へ移る（続けて押せる）。
- 例（`//` のモードで 2 行を領域にして `C-x C-;`）。前:
```
    a();
      b();
```
後（いちばん浅い字下げ 4 桁に `// ` を入れる）:
```
    // a();
    //   b();
```

**バッファ名・書式・モードのキー・保存する状態**: なし。

**既知の保留**: 行末コメント（`M-;` の本来の働き）、`comment-region`・`uncomment-region` は無い。


---

## 15. ヘルプ（<f1>）

**キー**（必須）: ヘルプの前置きは **`<f1>`**。`C-h` は後ろの 1 文字を消す（`delete-backward-char`）のまま（利用者 2026-11-29）。
| キー | コマンド |
|---|---|
| `<f1> k` | `describe-key` |
| `<f1> c` | `describe-key-briefly` |
| `<f1> w` | `where-is` |
| `<f1> x`・`<f1> f` | `describe-command` |
| `<f1> o`・`<f1> v` | `describe-option` |
| `<f1> a` | `apropos-command` |
| `<f1> m` | `describe-mode` |
| `<f1> b` | `describe-bindings` |
| `<f1> t` | `help-with-tutorial` |
| `<f1> <f1>`・`<f1> ?`・`<help>` | `help-for-help` |

**振る舞い**（必須）
- `describe-key`／`describe-key-briefly`: 次に打つキー列を読む（前置キーなら続きを待ち、エコーに `… C-x-` と出す。`C-g` ならやめる）。打鍵の引き方は `handleKey` と同じ（ESC を Meta に畳む・ミニバッファ → 端末 → マイナー → メジャー〈子→親〉→ 全体。keys.md §8.2）。割り当てが無い 1 文字の普通の文字は `self-insert-command`。結果: エコー「`<キー> runs the command <名前>`」か「`<キー> is undefined`」。`describe-key` は加えて `describe-command` の内容を `*Help*` に出す。
- `where-is`（引数 `name`）: 戻り値はキー列（例 `"C-x C-f"`）か `null`。いまのバッファで実際に効くキーだけ: キーを引く順（ミニバッファ → 端末 → マイナーモード → メジャーモードの子→親 → 全体）に候補を並べ、引き直して同じコマンドになる最初の 1 つ（キーマップの中はキー名の文字の順。ほかのキーマップが先に取る隠された割り当ては返さない）。エコー「`<名前> is on <キー>`」か「`<名前> is not on any key`」。無いコマンドは誤り「`<名前> は定義されていません`」。
- `describe-command`（引数 `name`）: 説明の文（string）を返す。対話で呼んだとき（`<f1> x`・M-x・マクロの再生）だけ同じ文を `*Help*` にも出し、外の口・JS からは窓を変えない。文の書式（文法）は commands.md §11.4（必須）。
- `describe-option`（引数 `name`）: `*Help*` に `<名前>  (<型>・<全体|バッファごと>・<群>)`・`値:`・`既定値:`・説明・変え方。
- `apropos-command`（引数 `pattern`。ICU の正規表現、§11 の大小の規則）: **実装済みの**コマンドのうち、名前か説明に一致するものを名前順に `*Apropos*` に並べ（各 `名前  (キー)` と説明の 1 行目）、名前の配列を返す。
- `describe-bindings`: `*Help*` に（有効なキー状態〈検索中の `isearch` など〉の節 → 端末 →）マイナーモード → メジャーモードの連なり（子→親）→ 全体の順で、キーとコマンドの一覧。状態の節は、状態のキーマップの割り当てを引き順で引き直した物（文字キーは範囲の 1 行 `SPC .. ~`。ad1-commands §5.1）。戻り値は null。
- `describe-mode`: `*Help*` にメジャーモード、連なりの各モードの説明とキー、モードの既定の設定、マイナーモード。
- `help-for-help`: `*Help*` に上の表の説明。

**バッファ名**: `*Help*`・`*Apropos*`（`help-mode`。親 `special-mode`。別の窓に出す）。

**書式**: 推奨（上の項目の並び）。ただし `describe-command` の文（`*Help*` に出すものと戻り値）は必須（commands.md §11.4）。

**モードのキー**: `help-mode` は special-mode のキーだけ。

**保存する状態**: なし。

**既知の保留**: `C-h i`（Info）は保留。`describe-function`・`describe-variable` の Emacs の名前は無い（`<f1> f`・`<f1> v` は `describe-command`・`describe-option` へ）。`<f1> t` は簡易な一覧で、本格的なチュートリアルは後で。


---

## 16. Survival Card と `<f1> t`

**基本の操作の範囲**（必須）: nem の「基本の Emacs 操作」は GNU Emacs Survival Card（v31）に載っている操作とキー。カードと違える点・保留・外したものは利用者の決定として docs/survival.md にある（要点: `C-h` は DEL のまま・ヘルプは `<f1>`／Mail は基本から外す／正規表現は ICU に統一し Emacs 流は保留／文字コードは UTF-8・CP932、改行は LF・CRLF／Tags・Rectangles・Info・C-z・ispell・入力方式・query-replace の `C-r`・Dired のバックアップの印は保留／M-x shell は M-x terminal と同じ）。各実装も同じ範囲・同じ判断に従う。

**`<f1> t`（`help-with-tutorial`）**（推奨。中身の並びは揃えるのが望ましい）
- バッファ `*nem Survival Card*`（`help-mode`、読み取り専用）を**いまの窓**に出し、ポイントを先頭へ。
- **一覧の中身はコアに書かない**（**必須**。AD-5。2026-11-30）: 見出し・2 行目・区分・項目・好みのキーは、同梱の `survival-card.js` が `nem.setSurvivalCard`（js-api.md）で宣言する。各実装は同じファイルを読むので、下の一覧は書き写さない（下は中身の説明）。コアが作るのは本文の組み立てとキーの引き方だけ。宣言が無いときの本文は、見出し `nem Survival Card` と、空行をはさんで `（一覧が宣言されていません: 同梱の survival-card.js を読んでいない）`。
- 本文:
```
nem Survival Card — 基本の操作（GNU Emacs Survival Card と同じ粒度。nem 独自の操作も）
C-x は Ctrl を押しながら x、M-x は Meta を押しながら x（Meta に割り当てたキー。実装が決める。OS 差分）か、ESC の後に x。本格的なチュートリアルは後で。

■ 起動と終了・ファイル
  C-x C-c                終了する
  C-x C-f                ファイルを開く（ディレクトリなら Dired）
  ...
```
- 各行は `  <キー を 22 桁に左詰め> <説明>`。**キーは実際の割り当てから引く**（割り当てを変えても一覧がずれない）: ①宣言の `preferredKeys` のキー（`set-mark-command`→`C-SPC`、`undo`→`C-x u`・`C-/`、`goto-line`→`M-g M-g`、`minibuffer-complete`→`TAB`、`previous-history-element`→`M-p`・`<up>`、`next-error`→``C-x ` ``）のうち実際に割り当てがあるものを ` / ` でつなぐ。②無ければいまのバッファのモードの連なり → 全体 → ミニバッファのキーマップで最初に見つかるキー。③無ければ `M-x <名前>`（コマンドがあれば）か `（なし）`。
- 2 行目の Meta の言い方は、`survival-card.js` が `nem.platform` で OS ごとに変えてよい（具体は `docs/osdepend/features.md`）。
- 区分とコマンドと説明（この順・この文言。`■ ` の行が区分の見出し）:

**■ 起動と終了・ファイル**
- `save-buffers-kill-terminal` — 終了する
- `find-file` — ファイルを開く（ディレクトリなら Dired）
- `save-buffer` — 保存する
- `write-file` — 名前を付けて保存する
- `kill-buffer` — バッファを閉じる
- `keyboard-quit` — やめる（ミニバッファ・検索・前置き・マクロの記録）
- `undo` — 取り消す
- `revert-buffer` — ファイルから読み直す
- `cd` — カレントディレクトリを変える

**■ 移動**
- `recenter-top-bottom` — 今の行を窓の中央へ
- `switch-to-buffer` — バッファを切り替える
- `beginning-of-buffer` — バッファの先頭へ
- `end-of-buffer` — バッファの末尾へ
- `goto-line` — 行番号へ飛ぶ

**■ 窓**
- `delete-window` — 今の窓を閉じる
- `delete-other-windows` — 今の窓だけにする
- `split-window-below` — 上下に分ける
- `split-window-right` — 左右に分ける
- `other-window` — 次の窓へ

**■ 領域・切り取りと貼り付け**
- `set-mark-command` — マークを置く（領域の始まり）
- `mark-paragraph` — 段落を選ぶ
- `mark-whole-buffer` — 全体を選ぶ
- `kill-region` — 領域を切り取る
- `kill-ring-save` — 領域を写す
- `kill-line` — 行末まで切り取る
- `backward-kill-word` — 前の語を切り取る
- `yank` — 貼る（他のアプリのコピーも）
- `yank-pop` — 貼ったものを一つ前の切り取りに替える

**■ 検索・置換（正規表現は ICU の書き方、置換は $1）**
- `isearch-forward` — 前へ探す（もう一度押すと次へ）
- `isearch-backward` — 後ろへ探す
- `isearch-forward-regexp` — 正規表現で前へ探す
- `isearch-backward-regexp` — 正規表現で後ろへ探す
- `query-replace` — 確かめながら置き換える（SPC 置換・DEL 飛ばす・! 全部・^ 戻る・RET 終わる）
- `query-replace-regexp` — 正規表現で確かめながら置き換える

**■ 補完と履歴（ミニバッファ）**
- `minibuffer-complete` — コマンド名・ファイル名・バッファ名を補完（M-x では SPC で語ごと、? で一覧）
- `previous-history-element` — 前に入力したもの（M-n で戻る）
- `dabbrev-expand` — 前に出てきた語で補う（続けて押すと次）

**■ 編集**
- `indent-for-tab-command` — モードの規則で字下げ（RET・} でも）
- `fill-paragraph` — 段落を詰め直す（fill-column）
- `copy-to-register` — 領域をレジスタへ
- `insert-register` — レジスタから入れる
- `point-to-register` — 位置をレジスタへ
- `jump-to-register` — レジスタの位置へ飛ぶ

**■ キーボードマクロ（コマンドと引数の列で記録・AI のツールと同じ形）**
- `start-kbd-macro` — 記録を始める（C-u で足す）
- `end-kbd-macro` — 記録を終える
- `call-last-kbd-macro` — 流す（続けて e で繰り返し、C-u 0 で誤りまで）
- `describe-kbd-macro` — 中身を見る
- `name-last-kbd-macro` — 名前を付けてコマンドにする

**■ シェルと端末（nem 独自: 端末の中で Coding agent が動く）**
- `shell-command` — シェルのコマンド（C-u で挿入、末尾 & で裏で）
- `shell-command-on-region` — 領域をコマンドに通す（C-u で置き換え）
- `terminal` — バッファの中に端末（claude なども動く）
- `terminal-copy-mode` — 端末でエディタ操作に（移動・検索・コピー）
- `terminal-char-mode` — 端末へ戻る
- `terminal-interrupt` — 端末へ C-c を送る

**■ ビルド（今風: プロジェクトの種類から既定のコマンド）**
- `compile` — ビルドする（cargo build・npm run build など）
- `next-error` — 次のエラーの場所へ
- `previous-error` — 前のエラーの場所へ
- `recompile` — *compilation* で g: もう一度

**■ Dired（d 印・u 外す・x 消す〈ゴミ箱へ〉・C 写す・RET 開く・^ 上へ・s 並べ替え・g 読み直し）**
- `dired` — ディレクトリの一覧を開く

**■ 文字コード（UTF-8・CP932、改行 LF・CRLF。モードラインの U: S\）**
- `set-buffer-file-coding-system` — 保存の文字コード・改行を変える（例: cp932-dos）
- `revert-buffer-with-coding-system` — 文字コードを指定して読み直す

**■ 設定とモード**
- `customize` — 設定画面（OS 標準の設定のキーも）。RET 変える・C-c C-c 保存
- `set-option` — 設定項目を一つ変える（C-u でこのバッファだけ）
- `describe-mode` — 今のモードの説明
- `eval-expression` — JavaScript を評価する（user package は状態の置き場の init.js）

**■ AI（nem 独自）**
- `llm` — 領域を LLM に渡して応答で置き換える
- `llm-select-provider` — LLM を選ぶ（Ollama・Anthropic・OpenAI・Gemini・Grok）
- `siri` — 領域を端末内のモデルに渡す（同梱の JS の派生。中身は `llm {provider: "apple"}`）

**■ ヘルプ（C-h は DEL のまま。<f1> がヘルプの前置き）**
- `help-for-help` — ヘルプの一覧
- `describe-key` — キーの説明
- `describe-command` — コマンドの説明
- `apropos-command` — 名前・説明でコマンドを探す
- `describe-bindings` — 今効くキーの一覧
- `help-with-tutorial` — この一覧

- `siri` は同梱の JS（ai-presets.js）が定義するので、各実装に同じ名前で在る。渡す先の提供元 `apple`（端末内のモデル）は**固有**で、OS に相当物が無い実装は誤りを返す（OS 差分）。

**保存する状態**: なし。

**既知の保留**: 本格的なチュートリアル（Emacs の `TUTORIAL`）は機能が落ち着いてから（利用者 2026-11-29）。


---

## 17. customize

**入口**（必須）
| コマンド | キー | 振る舞い |
|---|---|---|
| `customize` | M-x・OS 標準の設定のキー（実装が決める。OS 差分） | 全部の設定項目と顔を `*Customize*` に |
| `customize-group` | なし | 群（`display`・`editing`・`c`・`dired`・`grep`・`shell`・`remote`・`ai` など、と `faces`）だけ |
| `customize-option` | なし | 1 項目だけ。無い名前は誤り「`設定項目がありません: <名前>`」 |
| `save-options` | なし | 全体の値のうち既定と違うものを custom.json に書く。戻り値は書いたパス |
| `set-option`・`get-option`・`list-options`・`describe-option` | なし | 設定項目の口（別の章） |

**バッファ名**（必須）: `*Customize*`・`*Customize Group: <群>*`・`*Customize Option: <名前>*`。

**書式**（推奨。「項目の行」の判定に使うので行の構造は揃える）
```
Customize  RET 変える（t/nil は切り替え）・C-c C-c 保存・r 既定に戻す・n/p 次・前・g 読み直し・q 閉じる
保存先: <状態の置き場>/custom.json

■ dired
  delete-by-moving-to-trash: t                  [既定]
      Dired の x で消すとき、ゴミ箱へ移す（nil ならすぐ消す）（boolean）

■ editing
  fill-column: 80                               [保存済み]
      M-q で詰め直す幅（桁数）（integer・バッファごとに上書きできる）

■ faces（顔: 色付けの色。例: fg=#c03030 bold・4 italic・default）
  keyword: サンプル Sample 123  fg=#c03030 bold   [変更（未保存）]
```
- 群は名前順、項目は群の中で名前順。顔の群は最後（`customize-option` では出さない）。
- 項目の行: `  <名前>: <値>`、値は文字列なら JSON の引用付き、ほかは `t`／`nil`／数／JSON。状態の列は 48 桁あたりにそろえる（全角は幅 2）。
- 状態: `[既定]`（値が既定で保存も無い）・`[保存済み]`（保存した値と同じ）・`[変更（未保存）]`（それ以外）。
- 項目の下の行（説明の行）も、その項目の行として扱う。
- 顔の行: `  <顔名>: サンプル Sample 123  <顔の文字表記>` で、「サンプル Sample 123」をその顔の色で塗る。
- 顔の文字表記: `fg=<色> bg=<色> bold italic underline strike` のうち該当するもの（何も無ければ `default`）。色は `0`〜`255`・`#rrggbb`・`@名前`。入力は空白区切りで、`fg=` を省いた色も前景色として受ける（例 `#c03030 italic`・`4`）。読めない色は誤り「`色が読めません: <語>（0〜255・#rrggbb・@link などのシステムの色）`」。

**モードのキー**（`customize-mode`。親 `special-mode`。必須）
| キー | コマンド | 振る舞い |
|---|---|---|
| `RET` | `customize-set` | 真偽値は切り替え。ほかはミニバッファで値を尋ねる（いまの値を入れておく。型に合わせて読む: integer は整数、boolean は `t`/`true`/`yes`/`on`/`1` か `nil`/`false`/`no`/`off`/`0`、string はそのまま、ほかは JSON）。顔は文字表記で尋ねる |
| `C-c C-c`・`s` | `customize-save` | `save-options` を呼んで表示を作り直す |
| `r` | `customize-reset` | その項目を既定に戻す（全体の値を消す）。顔は組み込みの既定に |
| `n`・`TAB` | `customize-next` | 次の項目へ（最後なら誤り「`最後の項目です`」） |
| `p`・`<backtab>` | `customize-previous` | 前の項目へ |
| `g` | `revert-buffer` | 作り直す（`customize-refresh` と同じ） |
| `q` | `quit-window` | 閉じる |

- 変えた値はすぐ効く（保存は別）。開いている `*Customize*` のバッファはすべて作り直す。
- 項目の行でないところで使うと誤り「`項目の行で使います`」。

**保存する状態**: `<状態の置き場>/custom.json`（files-state.md §1.4）。

**既知の保留**: バッファごとの値（local）は customize では扱わない（`set-option` の `local`）。


---

## 18. Markdown モードのプレビュー

**入口**（必須）: `preview-buffer`（markdown-mode では `C-c C-c p`）。戻り値 `true`。モードにプレビューが無ければ誤り「`このモードにはプレビューがありません: <モード>`」。表示側が無い（テスト用の中核だけ）なら「`未実装: preview-buffer（表示側が無い）`」。

**モードとの約束**（必須）
- メジャーモードの宣言に `preview: function (text) { return "<html…>"; }` を持てる（JS。`nem.defineMajorMode`）。バッファの全文を受け、**完全な HTML 文書の文字列** を返す。モードの連なり（子→親）で最初に preview を持つものを使う。
- 誤りを投げたら、その文言を `<pre>…</pre>` にして出す。preview が無いバッファの窓には `<p>このモードにはプレビューがありません</p>`。

**プレビューの窓**（必須の部分）
- バッファごとに 1 つの別の窓（OS の窓）。既にあれば前に出して作り直すだけ。題は `Preview: <バッファ名>`。nem の窓の右隣（8 px あけて）に同じ大きさで出す（推奨）。
- **打つと追従する**: バッファが変わったら **0.25 秒** 待ってから作り直す（打ち続けている間はまとめる）。作り直してもスクロールの位置を保つ。
- HTML の基準の場所（baseURL）はバッファのディレクトリ。相対のパスの画像・リンクはそこから解く（`../` も）。
- **相対の参照で返すのは画像と CSS だけ**（必須）: 拡張子が `png`・`jpg`・`jpeg`・`gif`・`svg`・`webp`・`bmp`・`ico`・`avif`（実装が足してよい: OS 差分）と `css` のファイルだけを読んで返し、ほかは返さない。
  - **実装の追加（共通の必須ではない・提案中）**: 頁の中の JS は走らせない（同梱の markdown.js の HTML に script は無い。`javascript:` のリンクが頁を書き換えるのを確かめたので止めた）。モードの `preview` が `<script>` を含む HTML を返しても動かない。揃えるかは未決。
- 同じ文書の中へのリンク（`#…`。脚注の番号と戻る矢印・見出し）は**プレビューの中で移る**。ほかのリンクは、プレビューの中で移らず **OS の既定のブラウザ・アプリ** で開く。判定: `#` より前が HTML の基準の場所と同じ。
- **開くのは `http`・`https`・`mailto` と、実行されない種類のローカルのファイルだけ**（必須）。ローカルのファイルは、在って・ディレクトリでなく・拡張子があり・実行されうる種類でないものだけ。ほかのリンク（`ftp:`・`javascript:`・`data:`・アプリ・スクリプト・拡張子の無いファイル・無いファイル）は何もしない。
  - **固有**: 実行されうる種類の判定は実装が決める（OS の種別の判定と拡張子の表。OS 差分）。
  - **固有**: 基準の場所の形は実装が決める（画像と CSS だけを返す資源の処理。OS 差分）。
- バッファを閉じたらプレビューの窓も閉じる。
- **固有**: プレビューを描くウェブ表示の部品は実装が決める（OS 差分）。

**HTML を作る規則**（Markdown。同梱の `Resources/scripts/markdown.js` の `mdToHtml`・`mdPage`）
- **推奨: markdown.js を共有の資産としてそのまま使う**（規則を二重に持たない）。ここでは要点だけ書く。JS のエンジンは ES2018 の後読み（`(?<=…)`・`(?<!…)`）とテンプレート文字列が要る。
- ブロック: 先頭の YAML（`---` で囲む）は `<table class="front">` に／フェンスのコード（```` ``` ````・チルダ 3 つ、言語名つき）／ATX 見出し `#`〜`######`（`id` はスラッグ）と Setext 見出し（`===`・`---` の下線）／水平線／引用（入れ子は中を再帰）／表（2 行目が区切りの行。`:` で寄せ）／リスト（字下げで入れ子、番号付きは `start`、`- [ ]`・`- [x]` は無効のチェックボックス。下の「リスト」）／脚注の定義（下の「脚注」）／GitHub の注記（下の「注記」）／4 字下げのコード／HTML のコメントは出さない／ほかは段落。
- 行内: コード（`` ` ``）・画像・リンク（題つき）・`<https://…>` と裸の URL・`**太字**`／`__太字__`・`*斜体*`／`_斜体_`・チルダ 2 つで囲む打ち消し・脚注の参照 `[^x]`（下の「脚注」）・参照の形のリンクと画像（`[文][id]`・`[文][]`・`[id]`。定義 `[id]: URL "題"` は出さない。名前は大小と空白の数を区別しない。定義が無ければ元の文字）・`\` のエスケープ（ASCII の記号。コードの中ではそのまま）・表のセルの中の `\|`（display.md §6 と同じ）・行末の空白 2 つか `\` で `<br>`。本文は HTML としてエスケープする（生の HTML のタグは通さない）。
- **リスト**: 項目の間か、項目の中の段落の間に空行があれば**ゆったりしたリスト**（項目の段落を `<p>` で包む）。無ければ**詰めたリスト**（包まない。入れ子があっても同じ）。空行を挟んで同じ字下げ・同じ種類の項目が続けば 1 つのリスト（番号は続く）。項目の続きの行は、いちばん浅い字下げの分だけを削る（入れ子の深さの違いを保つ）。
- **脚注**: 行頭（空白 3 つまで）の `[^id]: 本文` が定義。2 桁以上の字下げで続きの行、空行の後は 4 桁の字下げで次の段落。コードの中は定義にしない。定義はその場に出さず、末尾の `<section class="footnotes"><ol>` にまとめる。番号は参照の現れる順。同じ脚注の 2 回目以降の参照も同じ番号。参照の無い定義は後ろに並べる。定義の無い参照は元の文字のまま。定義の末尾に、参照へ戻る `↩`。
- **注記**: 引用の 1 行目が `[!NOTE]`・`[!TIP]`・`[!IMPORTANT]`・`[!WARNING]`・`[!CAUTION]`（大小を区別しない）だけなら、引用でなく `<div class="alert alert-<種類>">` にし、見出し（`Note` など）を付ける。色は種類ごと（青・緑・紫・黄・赤。明暗で変える）。ほかの語や、同じ行に本文があるものは普通の引用。
- フェンスのコードの中は **nem の色付け** で塗る: `nem.highlight(code, lang)`。`lang` は別名（`javascript`・`jsx`・`json`→`js`、`typescript`・`tsx`→`ts`、`c++`→`cpp`、`objc`・`h`→`c`）を当て、末尾の `-mode` を除いたもの。戻り値は HTML 文字列（`&`・`<`・`>` をエスケープし、色の付いた部分を `<span class="f-<顔名>">…</span>` で囲む。顔名は `keyword`・`string`・`comment`・`type`・`constant`・`number`・`function-name`・`preprocessor`・`builtin`・`variable` など）。知らない言語はエスケープだけ。
- 文書: `<!doctype html><html><head><meta charset="utf-8"><style>…</style></head><body>…</body></html>`。スタイルは GitHub 風で、`prefers-color-scheme: dark` で暗い色に切り替わる（推奨）。

**バッファ名**: なし（別の窓）。

**モードのキー**（`markdown-mode`。親 `text-mode`。拡張子 `md`・`markdown`・`mdown`・`mkd`・`mdx`）: `RET` → `markdown-enter`（リスト・引用の続き。空の項目で押すと終える）・`C-c C-c p` → `preview-buffer`・`C-c C-x` → `markdown-toggle-checkbox`・`C-c C-s b`／`i`／`c`／`s` → 太字・斜体・コード・打ち消し（領域を囲む）・`C-c C-l` → `markdown-insert-link`・`C-c C-n`／`C-c C-p` → 次・前の見出し。

**保存する状態**: なし。

**既知の保留**: 数式・図（mermaid）・生の HTML の描画は無い。


---

## 19. C-x 5（フレーム）

フレーム = OS の窓 1 つ。窓の並び（分割）と選んでいる窓をフレームごとに持つ。バッファはすべてのフレームで共有。

**入口**（必須）
| コマンド | キー | 振る舞い・戻り値 |
|---|---|---|
| `make-frame` | `C-x 5 2` | 新しいフレームにいまのバッファを出して選ぶ。戻り値はフレームの数 |
| `delete-frame` | `C-x 5 0` | フレームを閉じる（引数 `frame` は `frame-list` の id。省略でいまのフレーム）。最後の 1 つなら誤り「`Attempt to delete the sole visible or iconified frame`」 |
| `delete-other-frames` | `C-x 5 1` | いまのフレームだけ残す |
| `other-frame` | `C-x 5 o` | `count` 個先のフレームへ（回る）。1 つなら何もしない |
| `find-file-other-frame` | `C-x 5 f`・`C-x 5 C-f` | ファイルを新しいフレームで開く（ディレクトリなら Dired）。戻り値はバッファ名 |
| `switch-to-buffer-other-frame` | `C-x 5 b` | バッファを新しいフレームで（無ければ作る）。既定は直前のバッファ |
| `dired-other-frame` | `C-x 5 d` | Dired を新しいフレームで |
| `frame-list` | なし | `[{id, buffer, windows, selected}]`（記録しない）。`id` は作った順の通し番号（1 から）、`buffer` は選んでいる窓のバッファ名、`windows` は窓の数 |

**振る舞い**（必須）
- ミニバッファを使っている最中に新しいフレームを作る・別のフレームを選ぶと、そのミニバッファはやめる（abort）。別のフレームを選ぶと isearch も終える。
- OS の窓の焦点が移ったら、そのフレームを選ぶ（OS の窓の切り替えのキーでも巡れる）。
- OS の窓の閉じるボタン: フレームが複数ならそのフレームだけ閉じる。最後の 1 つなら `save-buffers-kill-terminal`（未保存があれば「`Modified buffers exist (<名前>…); exit anyway? (yes or no) `」と尋ねる）。
- 最初のフレームの OS の窓だけ位置と大きさを覚える。2 つ目からは前の窓から少しずらして重ねる（推奨）。

**バッファ名・書式・モードのキー**: なし。 **保存する状態**: 最初の窓の位置（files-state.md §1.9）。

**既知の保留**: フレームの題・大きさを変えるコマンド、`C-x 5 5`（other-frame-prefix）は無い。


---

## 20. list-buffers

**入口**（必須）: `list-buffers`（`C-x C-b`）。引数なし。戻り値 `null`。構造化の代わりは `buffer-list`（別の章）。

**バッファ名**: `*Buffer List*`（`buffer-menu-mode`。親 `special-mode`。別の窓に出す）。

**書式**（推奨）
```
 MR Buffer                Size  File
 -- ------                ----  ----
 .* main.txt               812  {home}/work/x/main.txt
    *scratch*                 0  
    *Messages*              120  
```
- 各行: 空白＋印 2 字（1 字目 `.` = いまのバッファ、2 字目 `*` = 変更あり）＋空白＋名前（**切らない**。列の幅 W = 最も長い名前の文字数、ただし 20 より小さくしない。W 字まで空白で詰める）＋空白＋大きさ（**文字の数**、右寄せ 6 字）＋空白 2 つ＋ファイルの絶対パス（無ければ空）。見出しの 2 行も `Buffer`・`------` を W 字に詰める。
- 並びはバッファの一覧の順: **使った順で古いものが上**（切り替えたバッファは一覧の末尾へ動く。`quit-window` で外したものは先頭へ）。

**モードのキー**（`buffer-menu-mode`）: `RET`・`f` → `buffer-menu-this-window`（ポイントの行のバッファをこの窓に出す。戻り値はバッファ名。見出しの行などバッファの無い行では誤り「`この行にバッファはありません`」）。ほかは special-mode のキー（`g` で作り直す・`q` で閉じる）。

**保存する状態**: なし。

**既知の保留**: Emacs の Buffer Menu のほかの操作（`d`・`x`・`s`・`%` 読み取り専用の列・`o` 別の窓に）は無い。


---

## 21. 部分編集（buffer-lines・search-lines・apply-patch・replace-text・create-file）

大きなファイルを AI のツールでも人でも部分ごとに扱う口。状態を持たず（Emacs の narrowing を使わず）、毎回「どこを読む／どこをどう変える」を引数で渡す。どれもキーは無い。引数 `buffer` を省くといまのバッファ。無い名前は誤り「`No such buffer: <名前>`」。

**`buffer-lines`**（必須）: 引数 `start`（1 始まり、既定 1）・`count`（既定 200、1〜2000 に丸める）。戻り値（string）:
```
main.txt: 9-11 行目 / 全 340 行
 9| 
10| line a {
11|     b()
```
行番号は最後の行番号の桁数に右寄せし、`| ` で本文。`start` が行数を超えれば `（<名前> は全 N 行。M 行目はありません）`。

**`search-lines`**（必須）: 引数 `regexp`（ICU、§11）・`limit`（既定 100）。行ごとに照合し、合う行を `<行番号>| <本文>` で `limit` 件まで、超えたら `…ほか N 件`、最後に `（N 件 / 全 M 行）`。0 件は `（合う行はありません。全 M 行）`。

**`apply-patch`**（必須）: 引数 `patch`（unified diff）。戻り値 `ok: <塊の説明>, …（全 N 行）`。塊の説明は `<行> 行目: -<n> +<m>` で、`<行>` は当たった位置の**元の（当てる前の）バッファでの** 1 始まりの行、`<n>` は塊の**元の行の数（文脈＋消す行）**、`<m>` は**新しい行の数（文脈＋足す行）**、N は当てた後の行数（concepts.md §13.2。台本 08・15）。例: 文脈 2 行・消す 1 行・足す 1 行の塊は `-3 +3`。エコー「`パッチを当てました: …`」（塊の説明を `、` でつなぐ）。
- **読み方**:
  - `@@ -<旧の頭>[,<数>] +<新の頭>[,<数>] @@` で塊が始まる。旧の頭の行番号は**目安**。数（省略は 1）は塊の終わりの見分けにだけ使う（下）。
  - **ファイルの見出しは塊の外でだけ飛ばす**: 最初の `@@` より前の行（`diff`・`---`・`+++`・`index` など）は飛ばす。
  - 塊の中: 行頭の 1 文字で決める。` `＝文脈、`-`＝消す、`+`＝足す、`\`（`\ No newline at end of file`）は飛ばす、**空の行は文脈の空行**（先頭の空白が落ちたもの）。**`---`・`+++` で始まる行も中身**（`--- x` は「`-- x`」という行を消す、`+++ x` は「`++ x`」を足す）。
  - 塊の終わり（次のファイルの見出し）: 行頭が `diff `・`index `・`new file`・`deleted file`・`similarity `・`rename `・`old mode`・`new mode`・`Binary files`・`Only in ` の行は塊を閉じて飛ばす（行頭が空白・`+`・`-` でないので中身にはなりえない）。`--- ` の行は、次の行が `+++ `、その次の行が `@@` で始まり、かつ @@ に書かれた旧・新の行数をもう読み終えている（数の書かれていない @@ なら常に）ときだけ見出しとみなして飛ばす。ほかは中身。
  - ほかの行頭は誤り「`パッチの行が読めません（行頭は空白・+・- のどれか）: <行>`」。
  - 各行末の `CR` は除く。塊の末尾の空の文脈行（パッチの最後の改行で生じたもの）は捨てる。
  - 塊が 1 つも無ければ誤り「`パッチに @@ の塊がありません（unified diff で書く）`」。
- **照合の規則**（当てる場所の探し方）:
  1. 塊の「旧の行」（文脈＋消す行）の並びを、バッファの行の並びと比べる。
  2. 探し始め（目安）= `旧の頭 − 1 + ずれ`（0 始まり）。ずれ = 前の塊を当てた場所（元のバッファの行、0 始まり）−（前の塊の旧の頭 − 1）。最初の塊は 0。照合は元の行に対して行うので、新旧の行数の差は足さない。
  3. 目安から**近い順**（同じ距離なら前の方を先）に、まず**完全一致**で探す。無ければ**行末の空白とタブを無視**して同じ順で探す。
  4. 旧の行が無い塊（足すだけ）は目安の行（行数で丸める）に当てる。
  5. どこにも当たらなければ誤り「`塊 <i>（@@ -<旧の頭>）が当たりません。文脈の行がバッファと一致しません。似た行: <行番号>: <本文> / …（buffer-lines で今の中身を読み直す）`」（似た行 = 旧の行の最初の空でない行を含む行、5 つまで）。
  6. 前の塊と重なれば誤り「`塊 <i> が前の塊と重なります（@@ の順に、重ならないように）`」。
- **当て方**:
  - **全部の塊が当たったときだけ** 書き換える（1 つでも外れたら何も変えない）。下の塊から当てる。全体で **1 回の取り消し** で戻せる。
  - **文脈の行はバッファの元の行を残す**（行末の空白を無視して当てたときも、バッファ側の行末の空白のまま）。消す行は消し、足す行はパッチの通りに入れる。
  - 置き換える範囲の後ろに行が続くなら改行で終える。ファイルの末尾に足すとき、末尾が改行で終わっていなければ改行を補う。
  - 読み取り専用のバッファは誤り「`Buffer is read-only: <名前>`」。
- 例:
```diff
@@ -11,3 +11,3 @@
 line a {
-    b()
+    c()
 }
```

**`replace-text`**（必須）: 引数 `old`（複数行可）・`new`・`all`（既定 false）。`old` と**文字単位で完全に一致**する所を頭から重ならないように数える。0 か所は誤り「`old に合う所がありません（空白・字下げまで同じに。buffer-lines で今の中身を確かめる）`」。2 か所以上で `all` が偽なら書き換えず誤り「`old に合う所が N か所あります（3 行目・9 行目…）。前後の行を含めて 1 か所に絞るか、all: true`」（行は 10 個まで）。置き換えたら `ok: N か所（3 行目・…）`（行は置き換えた後のバッファでの各置き換えの頭の行）。1 回の取り消しで戻せる。空の `old` は誤り「`old が空です`」。当てた後のポイントは目印の規則（concepts.md §13.2）。

**`create-file`**（必須）: 引数 `path`・`text`。`find-file` と同じ規則で開き（無ければ新しいバッファ）、中身を `text` で置き換えて保存し、そのバッファに切り替える。文字コードは既存のファイルならその coding、新しいファイルは UTF-8・LF。戻り値 `ok: N 行を <パス> に保存`。

**`sleep-for`**: 引数 `seconds`（既定 1、0〜10 に丸める）。その間も画面の処理は回す。

**バッファ名・書式・モードのキー・保存する状態**: なし。

**既知の保留**: 文字の位置で範囲を指定して置き換えるツールは別（`delete-region`・`insert` など）。


---

## 22. 版の表記と `version`

**版の表記**（必須）: `nem <大版>.<小版>.<修正番号> (spec <仕様の版>, <commit>, <ビルドの日時（分まで）>)`。例 `nem 0.1.3 (spec 0.1.1, 9e8d507, 2026-12-06 13:30)`。

| 部分 | 意味 | 上げる条件 |
|---|---|---|
| 大版.小版 | 対応している**共通仕様の版の大.小**（実装が違っても同じなら同じ仕様系統に対応） | その仕様系統の項目に全部対応したら上げる。対応し終えていない実装があるうちは前のまま。OS に固有の項目は仕様の版に含めない |
| 修正番号 | 同じ大.小の中の**実行ファイル**の修正版 | 実行ファイルを作り直して配るとき（コアを変えたとき）だけ上げる。**JS（同梱の JS・利用者の JS）の追加・更新だけでは上げない**。実装ごとに別々に数え、大.小が上がったら 0 に戻す |
| spec <仕様の版> | この実装が準拠している **`docs/spec/` 全体の仕様書バージョン**（`大.小.改訂`、`docs/spec/VERSION` と `nem.specVersion` の値） | 実装が新しい仕様の版（`docs/spec/VERSION`）の要件・台本に追従したときに揃える |
| commit・日時 | ビルドの識別 | ビルドのたびに自動で入る。未コミットの変更があるビルドは `<commit>（未コミットの変更あり）`、git が使えないビルドは `commit 不明` |

- いまの仕様の版は `0.1.1`（正は `docs/spec/VERSION`）。`1.0.0` にする時期は利用者が決める。
- 実行ファイルが持つ版の番号と対応仕様の版を揃え、nem-mcp の `serverInfo.version` は `<大版>.<小版>.<修正番号>+spec.<仕様の版>`（例 `"0.1.3+spec.0.1.1"`）にする（必須）。
- **固有**: 番号の置き場・実行ファイルの版の情報・仕様の版と commit・ビルドの日時の組み込み方は実装が決める（OS 差分）。いずれも実行ファイルが持つ版の情報と同じ値に保つ。

**入口**（必須）: `version`。引数なし。戻り値 `string`（エコーに出す文と同じ）。対話で呼ぶとエコーに出す（構造化の呼び出しでは出さない）。外の口は既定の `write`（読むだけの集合に入れない）。キーなし。

**文言**（必須。場所の部分だけ固有）: 動いている版と、起動した場所に**いま置かれている**版を比べる。置かれている版より後に作られた版は分からないので、「最新」とは言わない。
1. 同じ: `nem <版> 置かれた版と同じ <場所>`
2. 置かれた版のビルドの日時が起動中より後: `この起動より新しい版が置かれています（<置かれた版>）。閉じて起動し直してください 起動中: <版> <場所>`
3. 置かれた版が違い、ビルドが起動中より前（か同じ）: `この起動と違う版（起動中より前のビルド）が置かれています（<置かれた版>）。閉じて起動し直してください 起動中: <版> <場所>`
4. 置かれた版が読めない: `nem <版>・置かれている版は読めません（<理由>） <場所>`

ここで `<版>` は版の表記から先頭の `nem ` を除いた形（`0.1.3 (spec 0.1.1, 9e8d507, 2026-12-06 13:30)`）。同じかどうかは番号・仕様の版・commit・日時（秒まで）で比べる。エコーは 1 行で右が切れるので、版と状態を前に、場所を後ろに置く。

- **固有**: `<場所>` は起動した実行物の場所（実装が決める。OS 差分）。実装は、起動の始めに自分の版の情報を覚え、呼ばれたときにディスクの `<場所>` の版の情報を読む（実行はしない）。理由の文（`置かれている版は読めません（<理由>）` の `<理由>`）は実装が決める。実行物の外（開発用の実行・試験の実行）で動いているときは、仕様の版は実装の定数、commit は不明、日時は起動した時の実行ファイルの更新日時で、4 の形になる。
- 台本 `conformance/24-version.json` は戻り値が文字列で誤りにならないことと、`spec <nem.specVersion>` を含むことを確かめる（commit・日時・場所はビルドごとに違うので比べない）。

**バッファ名・書式・モードのキー・保存する状態**: なし。

**既知の保留**: なし。
