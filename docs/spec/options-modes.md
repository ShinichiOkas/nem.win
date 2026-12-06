# 設定項目・モード・色付け

AD-5 の界面 1（設定項目）・2（モードの仕組み）・3（色付け・字下げ）・9（顔）について、各実装が共通に守ることを定める。
仕組み（登録簿・値の引き方・キーの優先順位・フック・色付けの処理本体）はコア、各モードの中身（キー・既定値・字下げ・文法）は JS で宣言する。この分担そのものが**必須**である（各実装が同梱の `Resources/scripts/*.js` をそのまま読めること）。

一覧表は機械出力を正とし、ここには写さない:
- 設定項目の一覧（名前・型・既定値・範囲・群・説明）: `docs/spec/generated/options.md`
- メジャー／マイナーモードの一覧・既定の顔・フックの名前: `docs/spec/generated/modes.md`
- モードごとのキー割り当て: `docs/spec/generated/keys.md`（キーの書き方と引き順は `docs/spec/keys.md`）

規範の強さ: **必須**／**推奨**／**固有**（OS ごとに違ってよい。OS 差分は `docs/osdepend/options-modes.md`）。

**状態の置き場**: 利用者ごとの設定・状態を置くディレクトリ。具体の場所は実装が決める（OS 差分）。以下 `<状態の置き場>/custom.json` のように書く。

---

## 1. 設定項目（Option）


### 1.1 項目の形 — 必須

| 属性 | 意味 |
|---|---|
| `name` | 名前（`tab-width` のように小文字とハイフン） |
| `type` | 型。`integer`・`string`・`boolean`・`array`・`object`・`any` のどれか |
| `default` | 既定値。型に合わないと登録できない（誤り「`<name>: 既定値 <JSON> は <type> ではありません`」） |
| `doc` | 説明 |
| `scope` | 範囲。`global`（エディタ全体で 1 つ）か `buffer`（バッファごとに上書きできる） |
| `group` | 群（`display`・`editing`・`c` など）。customize の見出しになる |

- 値は JSON と同じ形（null・真偽・整数・文字列・配列・オブジェクト）。小数は持てない（JS から来た数は、整数に等しいときだけ整数になる）。
- 型の合い方: `any` は何でも、それ以外は同じ種類だけ（`integer` に `"4"` は合わない）。`null` は `any` にしか合わない。
- 同じ名前で登録し直すと**宣言だけ**を置き換え、既に設定された値（全体・バッファごと）は残す。
- どの項目がコアの宣言で、どれが同梱の JS の宣言かは §7 の振り分け表。

### 1.2 値の引き順 — 必須

`option(name, in: バッファ)`:

1. 項目が `scope: buffer` で、そのバッファにバッファごとの値があれば、それ。
2. 全体の値があれば、それ。
3. 既定値。

- 未登録の名前は `null`（コマンド・JS からは誤り。§1.4）。
- バッファを省くと「いま働いているバッファ」を使う。ミニバッファの窓を選んでいる間は、ミニバッファを開く前の窓のバッファ（`workingBuffer`）。
- `scope: global` の項目では、バッファごとの値があっても無視する（モードの `options` で値を入れても効かない。§2.3）。

### 1.3 値の設定 — 必須

`setOption(name, value, local)`:

- 未登録なら誤り「設定項目がありません: <name>」。
- 型に合わなければ誤り「`<name> は <type> です（<値の JSON>）`」。
- `local: true` は `scope: buffer` の項目だけ。いまのバッファにだけ値を入れる。`global` の項目なら誤り「`<name> はバッファごとに設定できません`」。
- `local: false` は全体の値を入れる。**バッファごとの値は消さない**（バッファごとの値があるバッファでは、そちらが勝ち続ける）。
- 設定したら「項目が変わった」通知を出す（表示側がフォントを当て直すなど）。

### 1.4 コマンド — 必須

引数・戻り値の宣言は機械出力 `docs/spec/generated/commands.md`。表に出ない振る舞い:

- `set-option {name, value, local}`: 対話では 2 回尋ねる。`Set option: `（設定項目の名前。補完あり・一致必須・英字入力〈`docs/spec/keys.md` §7.2〉・履歴名 `option`）→ `Set <name> to (<type>, now <いまの値>): `。**`C-u` を付けると `local: true`**。終わるとエコーに `<name> = <値>`。
- 対話の入力の読み方（型ごと）:
  - `integer`: 前後の空白を除いて整数として読む。読めなければ誤り「`<name> は整数です: <入力>`」。
  - `boolean`: 前後の空白を除き、大文字小文字を区別せず `t`・`true`・`yes`・`on`・`1` は真、`nil`・`false`・`no`・`off`・`0` は偽。他は誤り「`<name> は真偽値です（t / nil）: <入力>`」。
  - `string`: 入力を**そのまま**（空白も除かない）。
  - それ以外（`array`・`object`・`any`）: 空白を除いて JSON として読む（`4`・`"x"`・`[1,2]` など断片も可）。読めなければ誤り「`<name> は JSON で書きます: <入力>`」。
- `get-option {name}`: いまのバッファでの値（§1.2）。未登録は誤り。
- `list-options`: 全項目を名前の順に `[{name, type, value, default, doc, scope, group, local}]`。`value` はいまのバッファでの値、`local` はいまのバッファにバッファごとの値があるか。
- `describe-option {name}`: `*Help*` に「名前（型・範囲・群）／値（このバッファだけの値ならその旨）／既定値／説明／変え方」を出す。
- `save-options`: §1.6 の形で custom ファイルに書き、パスを返す。custom ファイルの場所が無ければ誤り「custom ファイルの場所が決まっていません」。

値の表示（エコー・`*Help*`・customize）は次の文字にする（必須）: 真 `t`、偽 `nil`、null `nil`、整数は十進、文字列はそのまま、配列・オブジェクトは JSON（鍵は並べ替え、`/` はエスケープしない）。

### 1.5 JS の口 — 必須

```js
// 宣言（type を省くと default の型から決める: 整数 → integer、真偽 → boolean、文字列 → string、配列 → array、
//        オブジェクト → object、null → any。group を省くと "user"、scope を省くと "global"）
nem.defineOption({name: "c-basic-offset", type: "integer", default: 4, scope: "buffer", group: "c",
                  doc: "C 系のモードの字下げの幅（桁数）"});

nem.setOption("tab-width", 4);            // 全体
nem.setOption("tab-width", 2, true);      // いまのバッファにだけ（scope: buffer の項目だけ）
nem.getOption("tab-width");               // → 2（いまのバッファでの値）
```

- `defineOption` の誤り（`name` が無い、`type` が 6 種のどれでもない〈誤り「defineOption: type は integer・string・boolean・array・object・any のどれか: …」〉、既定値が型に合わない）は JS の例外になる。
- `setOption`・`getOption` の誤り（未登録・型違い・global に local）も JS の例外。
- コア側で登録する項目の `group` を省いたときの既定は `editing`（JS は `user`）。

### 1.6 custom.json（`<状態の置き場>/custom.json`）— 必須

**書く（`save-options`・customize の保存）**:

- 1 つの JSON オブジェクト（UTF-8・BOM なし）。親のディレクトリが無ければ作る。**書く中身**（下の 3 つ）は**必須**。並べ方（鍵を並べ替えた 1 行の詰めた JSON）は**参考**で、commands.md §3.3 の正規形に従う（読む側は空白・改行・鍵の順に依存してはならない＝必須。files-state.md §1.2）。
- 全体の値のうち**既定値と違うもの**を「項目名: 値」で書く。**まだ登録されていない項目の値**（読み込んだが未登録のもの）も残して書く。バッファごとの値は書かない。
- 顔は、いまの顔の表のうち**組み込みの既定の顔と見た目が違うもの**（`nem.setFace`・customize で変えたもの、新しく作った顔を含む。init.js の `setFace` で変えたものも、保存の時点で違えば書かれる）だけを `"@faces"` の下に書く。組み込みの顔と同じ見た目に戻した顔は書かない。
- `@` で始まる鍵は予約（いまは `@faces` だけ）。

```json
{"@faces":{"keyword":{"bold":true,"fg":"#c03030"},"link":{"fg":"@accent","underline":true}},"font-size":15,"indent-tabs-mode":true,"tab-width":4}
```

顔の値の形（`@faces` の各値）:

| 鍵 | 値 |
|---|---|
| `fg`・`bg` | 色（§3.6）: 整数 `0`〜`255`（16／256 色の番号）、`"#rrggbb"`、`"@名前"`（システムの色）。既定（色を付けない）なら鍵を書かない |
| `bold`・`italic`・`underline`・`strike` | `true` のときだけ書く |

（注: 機械出力 `generated/modes.md` の「既定の顔」は内部の表し方〈`{"fg":{"indexed":6}}`〉で出ている。ファイルの形は上の表のほうを正とする。）

**読む（起動時）**:

- `@` で始まらない鍵は全部、全体の値として入れる。登録済みの項目で**型が合わないものは飛ばし**、起動のまとめの文言に「custom.json: 型の合わない値を飛ばしました: <名前, …>」。未登録の項目の値は取っておき、後でその名前が宣言された時点で型を検める。合わなければ全体の値からも保存済みの記録からも捨て、まとめの文言に「型の合わない設定の値を捨てました: <名前>（<値の JSON> は <型> ではない）」。
- `@faces` の各顔を読み、読めないもの（色が範囲外・読めない文字列など）は `@faces.<名前>` として同じく飛ばす。色の文字列は `"4"` のような数字の文字列も番号として読む。
- ファイルが無いときは何もしない（誤りではない）。先頭の BOM は読み飛ばし、空白だけのファイルは空のオブジェクトとして読む。
- **読めないとき**（読み出せない・UTF-8 でない・JSON でない・オブジェクトでない）は中身を使わず、起動の知らせの「`読めなかったもの:`」に `custom.json` を並べる（files-state.md §1.3）。そして**上書きしない**: その起動の間の `save-options`・customize の保存は誤り「`custom.json に書けません: 起動のときに読めなかったので上書きしません（直して nem を起動し直す）`」。起動の後にファイルが読めなくなったときも、保存の時に読み直して誤り「`custom.json に書けません: いまのファイルが読めないので上書きしません`」。

**読み込みの順（必須）**: 既定値（登録時）→ `<状態の置き場>/custom.json` → built-in package（`Resources/scripts/*.js` を `bindings.js`・`faces.js`・残りの名前の順に）→ user package（`user-scripts-directory` の `*.js` を名前の順に）→ `<状態の置き場>/init.js`。後のものが上書きする（手書きの `init.js` が最後に勝つ）。custom.json の値は、項目が後から登録されても効く。`-q` の起動では custom.json を読まず、書かない（files-state.md §1.3）。

**パッケージの設定項目**（宣言はコア・群 `package`）: `user-scripts-directory`（string・既定は状態の置き場の `scripts`）と `package-load-list`（array・既定 `["all"]`。要素は `"all"`・`"<名前>"`・`"!<名前>"`。`"all"` があれば `!` の物だけ除き、無ければ名前を挙げた物だけ読む。`!` が当たれば読まない。user package にだけ効く。読まなかった物の理由は `package-load-list で除外されている`／`package-load-list に無い`）。どちらも user package より前に要るので、**効くのは custom.json の値だけ**（変えたら起動し直す）。

- 固有: 状態の置き場の具体の場所（実装が決める。ファイルの形は同じ）。

### 1.7 customize の画面 — 必須（振る舞い）／推奨（見た目）


- コマンド: `customize`（全部。割り当てるキーは固有）、`customize-group {group}`（群だけ。補完の候補は全項目の群＋`faces`、一致必須）、`customize-option {name}`（1 項目だけ。未登録なら誤り。対話の補完は `set-option`・`describe-option` と同じ〈英字入力に切り替える・`SPC` で補完・履歴 `option`〉）。
- バッファ名: `*Customize*`／`*Customize Group: <群>*`／`*Customize Option: <名前>*`。同名のバッファがあれば使い回す。モードは `customize-mode`（`special-mode` の子。読み取り専用）。
- 中身（行ごと）:
  1. `Customize  RET 変える（t/nil は切り替え）・C-c C-c 保存・r 既定に戻す・n/p 次・前・g 読み直し・q 閉じる`
  2. `保存先: <custom ファイルの場所（ホームの下は縮めて表示する。表し方は固有）>`（無ければ `（なし）`）
  3. 群を名前の順に、空行のあと `■ <群>`。群の中は項目名の順に、
     - `  <name>: <値>` ＋ 空白で 48 桁（全角 2 桁）までそろえ ＋ `[状態]`
     - `      <doc>（<型>[・バッファごとに上書きできる]）`
  4. （`customize-option` でなく、群の指定が無いか `faces` のとき）空行のあと `■ faces（顔: 色付けの色。例: fg=#c03030 bold・4 italic・default）`。顔の名前の順に `  <顔>: サンプル Sample 123  <顔の文字表記>` ＋ そろえ ＋ `[状態]`。サンプルはその顔で描く。
- 表示する値は**全体の値**（無ければ既定値）。文字列の項目は JSON の文字列（`"..."`）で、他は §1.4 の文字で出す。
- 状態（項目・顔とも）: いまの値が既定と同じなら、保存済みの値が無ければ `既定`、あれば `変更（未保存）`。既定と違えば、保存済みの値と同じなら `保存済み`、違えば `変更（未保存）`。
- キー（`customize-mode`）:

| キー | コマンド | 振る舞い |
|---|---|---|
| `RET` | `customize-set` | 項目の行（説明の行でもよい）で: 真偽値は**その場で反転**。他の型は `Set <name> (<type>): ` に、いまの全体の値（文字列はそのまま、他は §1.4 の文字）を初期値として尋ね、§1.4 の読み方で全体に設定。顔は `Face <名前> (例: fg=#c03030 bold・4 italic・default): ` に顔の文字表記を初期値として尋ねる |
| `C-c C-c`・`s` | `customize-save` | `save-options` を呼び、画面を描き直す |
| `r` | `customize-reset` | 項目を既定に戻す（全体の値を消す）。顔は既定の顔に戻す。エコー「既定に戻しました（C-c C-c で保存）」 |
| `n`・`TAB` | `customize-next` | 次の項目の行の 3 桁目へ（無ければ誤り「最後の項目です」） |
| `p`・`<backtab>` | `customize-previous` | 前の項目へ（無ければ誤り「最初の項目です」） |
| `g` | `revert-buffer` → 読み直し（`customize-refresh` と同じ） | 全部の customize のバッファを描き直す |
| `q` 他 | `special-mode` の共通キー（§2.6） | |

- 項目の行でないところでの `RET`・`r` は誤り「項目の行で使います」。customize のバッファでないところでは誤り「*Customize* のバッファではありません」。
- 値を変えたら、開いている全部の customize のバッファを描き直す（行の位置は保つ）。変えただけでは保存しない（エコーに「（C-c C-c で保存）」）。
- 顔の文字表記（入力と表示の共通の書き方）: 空白で区切った語の並び。`default`（それまでを捨てて既定に）、`bold`・`italic`・`underline`・`strike`、`fg=<色>`・`bg=<色>`、`fg=` を省いた `<色>` は前景色。`<色>` は `0`〜`255`・`#rrggbb`・`@名前`。読めない色は誤り「色が読めません: <語>（0〜255・#rrggbb・@link などのシステムの色）」。表示は `fg=<色> bg=<色> bold italic underline strike` の順で、何も無ければ `default`。例: `fg=#c03030 bold`、`4 italic`、`fg=@pink bg=@code-bg`。
- customize のバッファは色付けの処理（§3）を受けない（画面が自分で色を持つ）。

---

## 2. モード


### 2.1 メジャーモードの階層 — 必須

```
fundamental-mode（根）
├── special-mode（読み取り専用の一覧・表示）
│   ├── help-mode・completion-list-mode・customize-mode・dired-mode・buffer-menu-mode
│   └── compilation-mode ── grep-mode
├── text-mode（文章）── markdown-mode
└── prog-mode（プログラム）── c-mode ── c++-mode・java-mode・js-mode・swift-mode
```

- 名前・親・表示名（lighter）の一覧は機械出力 `generated/modes.md`。名前と親子は**必須**。
- 親を書かなければ `fundamental-mode` の子になる。親は定義の時点で登録済みでなければならない（誤り「`<name>: 親のモードがありません: <parent>`」）。
- 各メジャーモードは**同じ名前のコマンド**（`c-mode` など）を持つ。doc は「`<lighter> モードにする。<doc>`」。
- 同じ名前で定義し直すと置き換え（キーマップも作り直し）、そのモードのバッファ全部に新しい定義を当て直す（§2.3 の手順をもう一度）。

### 2.2 親をたどるもの — 必須

モードの列（chain）は「根 → … → 自分」。何を親から受け継ぐかと、どちら向きに探すか:

| もの | 受け継ぎ方 |
|---|---|
| キーマップ | 子 → 親 → … → 根の順に引き、最初に当たったもの（`docs/spec/keys.md` §4.2） |
| `options`（バッファごとの既定値） | 根 → 子の順に入れ、子が親を上書き |
| 字下げの関数（`indent`） | 子 → 親で最初にあるもの |
| electric の文字 | 列のどれかに含まれていれば効く（和集合） |
| `electricWhen` | 列のどれかで、打った文字の正規表現に行が合えば効く |
| 色付けの規則（`syntax`） | 子 → 親で最初にあるもの（**合成はしない**。子が持てば親のものは使わない） |
| プレビュー（`preview`） | 子 → 親で最初にあるもの |
| 読み取り専用 | 列のどれかが読み取り専用（`special-mode`）なら、モードに入ったときにバッファを読み取り専用にする |
| フック `<mode>-hook` | 列の全部を根 → 子の順に走らせる（§2.5） |

### 2.3 モードを変える手順 — 必須

`setMajorMode(バッファ, name)`:

1. 未登録なら誤り「モードがありません: <name>」。
2. モードの列の `options` を検める（§2.3.1）。合わなければ誤りで、バッファは何も変わらない。
3. **バッファごとの設定値を全部消す**（`set-option` の `local` で入れた値も消える）。
4. モードの列の `options` を根 → 子の順に、**登録済みの項目だけ**バッファごとの値として入れる。
5. バッファのメジャーモードを変える。
6. 端末のバッファでなければ、読み取り専用を決める:
   - 列に読み取り専用のモードがあれば、バッファを読み取り専用にする。
   - 列に無く、**前のモードの列に読み取り専用のモードがあった**なら、読み取り専用を外す。ただし利用者が `read-only-mode`（`C-x C-q`）で付けたものは外さない。
   - 前のモードも読み取り専用でなければ変えない（モードの外で付けた読み取り専用〈*AI* など〉は、モードを当て直しても残る）。
7. 色付けを最初からやり直す印を付ける（§3.7）。
8. フックを走らせる: 列の各モードの `<mode>-hook` を根 → 子の順に、最後に `after-change-major-mode-hook`。

#### 2.3.1 モードの `options` の検査 — 必須


- モードを定義するとき（`defineMajorMode`）と、モードに入るとき（§2.3 の 2。設定項目はモードより後に宣言されることがあるため）に検める。
- 登録済みの項目について: 値が項目の型に合わなければ誤り「`<mode>: 設定 <項目> の値 <JSON> は <型> ではありません`」。`scope: global` の項目なら誤り「`<mode>: 設定 <項目> は全体の項目なので、モードの既定にできません`」。
- まだ登録されていない項目は検めない（入るときに未登録ならバッファごとの値に入れない。従来どおり）。
- 定義のときの誤りは定義そのものを拒む（モードは登録されない）。ファイル名からモードを選ぶとき（§2.4）に入れなければ、モードは変わらない。

### 2.4 ファイル名からの選択 — 必須

- 各モードは「ファイル名の正規表現」の並びを持てる（JS の `extensions: ["c", "h"]` は `\.c$`・`\.h$` と同じ。拡張子の頭の `.` は有っても無くてもよく、記号はエスケープする）。
- 正規表現は ICU の方言（§3.9）で、**大文字小文字を区別しない**。当てる相手は**パスの最後の要素（ファイル名だけ）**、当て方は「どこかに一致すれば」（先頭に固定しない）。
- 規則の表は登録の順に並べ、**後から登録したものから**試し、最初に当たったモード。どれにも当たらなければ `fundamental-mode`。
- モードを定義し直すと、そのモードの古い規則を表から除き、新しい規則を**末尾**（＝最も優先）に足す。
- 例: `Main.JAVA` → `java-mode`、`a.c` → `c-mode`、`x.txt` → `text-mode`、`x.zzz` → `fundamental-mode`、`README.md` → `markdown-mode`。
- 適用するとき（`find-file`・`write-file`・`save-buffer` でファイルを初めて結び付けたとき）: 端末のバッファでなく、ファイルがあり、選んだモードがいまと違うか、いまが `fundamental-mode` なら、§2.3 の手順でモードを変える（同じモードなら何もしない＝バッファごとの値もフックもそのまま）。
- ファイル名の表を外から見る口は `autoModeRules`（内部）。機械出力 `generated/modes.md` の「ファイル名」列が表の中身。

### 2.5 フック — 必須

フックは名前ごとの関数の並び。各関数は id を持ち、同じ名前・同じ id で足すと置き換える（読み直しても重ならない）。

| フック | いつ | 渡すバッファ |
|---|---|---|
| `<mode>-hook` | そのモード（またはその子孫）に入ったとき。根 → 子の順 | モードを変えたバッファ |
| `after-change-major-mode-hook` | メジャーモードを変えるたび、`<mode>-hook` の後 | 同上 |
| `<minor>-hook` | マイナーモードを入れた・切ったとき（`toggled` の後。入れたときも切ったときも） | いまのバッファ |
| `find-file-hook` | `find-file` で**新しく**バッファを作ったとき。窓に出し、モードを決めた（モードのフックを走らせた）**後** | 開いたバッファ |
| `after-save-hook` | 保存して「Wrote …」を出した後 | 保存したバッファ |

- `find-file` で既に開いているバッファを返すときは、どのフックも走らない。
- `find-file` の順: 読み込み → バッファを作る → ファイルを結び付ける → **窓に出す** → モード（`<mode>-hook` … → `after-change-major-mode-hook`）→ `find-file-hook`。**フックが走る時点で、開いたバッファは「いまのバッファ」**なので、フックの中の `nem.lineText`・`nem.setOption(…, true)` は開いたバッファに効く。
  - 窓に出すのは `find-file`・`find-file-other-frame`・Dired の `RET`・外から開く（`nem` コマンド・URL）・JS の `nem.findFile`。窓に出さずに開く経路（`create-file`・`apply-patch`・compile のエラーへ飛ぶ〈出す窓を後で選ぶ〉）は、従来どおりモードとフックを先に走らせる（このときフックの中の「いまのバッファ」は開いたバッファではない）。
- 誤りを出した関数はその場でフックから外し、エコーに「`<フック> のフック <id> を外しました: <誤り>`」。エディタは止めず、残りの関数を続ける。
- JS:

```js
nem.addHook("c-mode-hook", "my-c", function (bufferName) {
  nem.message("c-mode: " + bufferName);           // 引数はバッファの名前
});
// find-file（C-x C-f）から走るときは、開いたバッファが「いまのバッファ」（窓に出してから走らせる）。
// ただし create-file など窓に出さない経路では違う。モードごとの値は defineMajorMode の options で入れるのが確実。
nem.addHook("after-save-hook", "log", function (bufferName) { nem.message("saved " + bufferName); });
nem.removeHook("after-save-hook", "log");
```

関数の引数は**バッファの名前（文字列）**だけ。

### 2.6 special-mode の共通キーと revert — 必須

`special-mode` とその子は読み取り専用で、次のキーを持つ（子が同じキーを上書きできる。例: `dired-mode` の `SPC`）。

| キー | コマンド |
|---|---|
| `q` | `quit-window`: 窓に直前のバッファ（その窓にこれまで出ていた最近の生きている物。無ければ表示していないものを優先。concepts §2.4）を出し、外したバッファを一覧の最も古い側へ回す（`C-x b` の既定にならない）。バッファは消さない |
| `g` | `revert-buffer` |
| `SPC`・`DEL` | `scroll-up-command`・`scroll-down-command` |
| `<`・`>` | `beginning-of-buffer`・`end-of-buffer` |
| `h` | `describe-mode` |

`revert-buffer`:

- バッファが自分の読み直し方を持っていれば（Dired・`*compilation*`・`*grep*`・customize・`*Buffer List*`）、それを呼ぶ。
- 無ければ、ファイルのあるバッファはファイルから読み直す（**確かめずに編集を捨てる**。文字コードは、`revert-buffer-with-coding-system` で**指定して読んだものだけを覚えて**その文字コードで読み、それ以外は判定し直す〈Emacs と同じ。files-state.md §3.6〉。ポイントはできるだけ同じ位置〈バッファの長さで切る〉。変更の印を外す）。モードは変えずフックも走らせない。
- どちらも無ければ誤り「このバッファは読み直せません」（`*Help*` など）。

### 2.7 マイナーモード — 必須

3 種類ある。

| 種類 | 入っているかの判断 | 例 |
|---|---|---|
| バッファごと | バッファの「入っているマイナーモード」の並びにあるか | `auto-fill-mode` |
| 全体（`global: true`） | 全体の並びにあるか（全バッファに効く） | （同梱には無い） |
| 導出（自分で答える） | 関数が答える。並びには入れない | `read-only-mode`（バッファの読み取り専用そのもの） |

- コマンド `<name> {arg}`: `arg` が**正の整数なら入れる**、**0 以下なら切る**、**省くと反転**。終わると、`toggled` が自分でエコーに何も出さなかったときだけ `<name> enabled`／`<name> disabled` を出す（Emacs の define-minor-mode と同じ。`read-only-mode` は `Buffer is read-only`／`Buffer is writable` が残る）。
- 切り替えの手順: 既に望む状態なら何もしない（フックも走らない）。導出でなければ並びに足す・除く。`toggled(on)` を呼ぶ。`toggled` が誤りを出したら、並びを元に戻し、フックは走らせず、コマンドの誤りにする（エコーは誤りの文言。端末で `C-x C-q` は「端末のバッファは C-c C-j / C-c C-k で切り替える」）。`<name>-hook` を走らせる。
- キーマップの優先順は `docs/spec/keys.md` §4.2.1。
- モードラインの表示名: メジャーの lighter（＋モードが足す接尾辞。Dired の ` by name` など）＋ 入っているマイナーの lighter（空でないもの）を空白で区切って。マクロの記録中は ` Def`。
- 同梱: `read-only-mode`（`C-x C-q`。端末のバッファでは誤り「端末のバッファは C-c C-j / C-c C-k で切り替える」）、`auto-fill-mode`（lighter `Fill`。打った後、行が `fill-column` を超えていれば最後に折れる所〈空白、または U+1100 以上の文字の前〉で折る。全角は 2 桁で数える）。
- JS:

```js
nem.defineMinorMode({name: "my-mode", lighter: "My", doc: "例", global: false,
  keys: {"C-c m": "my-command"},
  toggled: function (on) { nem.message(on ? "on" : "off"); }});
```

JS からは導出のマイナーモード（`isEnabled`）は作れない。

### 2.8 モードのコマンド — 必須

- `<mode>`（例 `c-mode`）: いまのバッファのメジャーモードを変える（§2.3）。
- `describe-mode`: `*Help*` に「メジャーモード: <名前>（<モードラインの名前>）」、続けて列を子 → 根の順に、モードの名前と doc・キーの一覧・`options`、バッファごとのマイナーモード。
- `mode-info`: `{major, lighter, minor: [名前]}`。`lighter` はモードラインの名前、`minor` は**入っているマイナーモードの全部**: バッファごと（入れた順）→ 全体（入れた順）→ 導出（`read-only-mode` など。名前の順）。キーマップの優先順（keys.md §4.2.1）と同じ並び。
- `preview-buffer`: 列にプレビューのあるモードなら、表示側のプレビューの窓に出す（無ければ誤り「このモードにはプレビューがありません: <mode>」）。
- `comment-line`（`C-x C-;`）・`comment-dwim`（`M-;`）: 色付けの規則（§3）の `lineComment` の最初（無ければ `blockComment` の開き）でコメントを付け外す。`lineComment` が無く `blockComment` を使うときは行末に ` <閉じ>` も付ける。規則が無ければ誤り「このモードにはコメントの書き方がありません」。領域があれば領域の行、無ければいまの行から count 行。空の行は飛ばす。全部の行がコメントなら外し、そうでなければ「いちばん浅い字下げの桁」に `<開き> ` を入れる。領域でなければ最後の行の次の行頭へ動く。

### 2.9 字下げ — 必須

- `TAB`（`indent-for-tab-command`）: 列に字下げの関数があれば、その行の桁を尋ねて字下げし直す。関数が無い、または数を返さなければ**タブ文字を挿入**する。
- `RET`（`newline`）: 改行を入れた後、列に字下げの関数があれば新しい行を字下げする。
- electric の文字（`}` など）を 1 文字打ったら、その行を字下げし直す。`electricWhen` の文字は、打った後の**行がその正規表現に合うときだけ**字下げし直す（C 系の `{`・`:`・`*`。2026-12-02）。どちらもふつうの 1 文字の入力（`self-insert-command`）のままなので、前置引数・取り消し・キーボードマクロは変わらない。
- 関数の誤りはエコー「`indent: <誤り>`」にして、コマンドは続ける。
- 行の頭の空白を書き換える規則: `indent-tabs-mode` が真なら `桁 ÷ tab-width` 個のタブ＋余りの空白、偽なら空白だけ。同じなら書き換えない。ポイントが字下げの中（空白の上）にあれば字下げの直後へ、字下げより後ろにあれば同じ文字の上に保つ。
- 桁と行番号: JS の `indent(line)` の `line` は **0 始まりの行番号**。返すのは桁（整数。負なら 0）。

---

## 3. 色付け


色付けは「規則は JS が宣言（データ）で渡し、行に当てる処理本体はコアが持つ」。描画のたびに JS を呼ばない（**必須**）。

### 3.1 文法の宣言の形 — 必須

`nem.defineMajorMode({syntax: {...}})` に渡すオブジェクト。全部省略できる。

| 鍵 | 型 | 既定 | 意味 |
|---|---|---|---|
| `lineComment` | 文字列か文字列の配列 | なし | 行コメントの始まり（`"//"`・`["#", "//"]`） |
| `blockComment` | `[開き, 閉じ]` | なし | 複数行にまたがれるコメント（`["/*", "*/"]`・`["<!--", "-->"]`）。2 つでなければ誤り |
| `strings` | 文字列 | なし | 文字列の区切りに使う文字の集まり（`"\"'"`・`` "\"'`" ``）。**1 行の中だけ** |
| `escape` | 文字列 | `"\\"` | 文字列の中で次の 1 文字を飛ばす文字（最初の 1 文字）。`""` で無し |
| `numbers` | 真偽 | `true` | 数を `number` の顔で塗る |
| `wordChars` | 文字列 | （`_` は常に） | 語に使える記号を足す（JS の `"$"`） |
| `keywords` | `{顔: [語, …]}` | なし | 語 → 顔。語の一致は**完全一致・大文字小文字を区別** |
| `patterns` | 配列 | なし | 正規表現の規則（§3.3） |
| `exclusive` | 真偽 | `false` | 正規表現の規則で、先に当たったものを優先する（§3.3） |
| `codeBlock` | オブジェクト | なし | 他の言語を埋め込む（§3.5） |
| `alignTables` | 真偽 | `false` | `|` で区切る表の桁を揃えて見せる（画面の上だけ。display.md §6） |

誤り（定義の時点で JS の例外。描画中には出さない）: 正規表現が読めない（「正規表現が読めません: …」）、`patterns` の項目に `match` が無い、`face` も `faces` も無い、`faces` の鍵が整数でない、`blockComment` が 2 つでない、`codeBlock` に `begin`・`end` が無い・読めない。誤りのときモードは登録されない（「`<name>: <誤り>`」）。

### 3.2 一行の処理（第 1 段）— 必須

行の頭の状態（§3.4）から始め、左から 1 文字ずつ次の優先で読む。ここで塗った文字には第 2 段（正規表現）を当てない。

1. ブロックコメントの中なら、閉じを探す。あれば閉じまでを `comment` で塗って普通の状態へ。無ければ行末まで `comment`（次の行もコメントの中）。
2. 行コメントの始まり（どれか）なら、行末まで `comment`。
3. ブロックコメントの開きなら、開きを `comment` で塗ってコメントの中へ。
4. 文字列の区切りなら、**同じ文字**が来るまで（`escape` の次の 1 文字は飛ばす）を `string`。行末までに閉じなければ行末まで（次の行には持ち越さない）。
5. `numbers` が真で、文字が数字（Unicode の数字）で、直前が語の文字でなければ、語の文字と `.` が続く限りを `number`。
6. 語の文字（Unicode の文字・数字・`_`・`wordChars`）なら、語の切れ目までを 1 語とし、`keywords` にあればその顔で塗る（無ければ塗らない）。
7. それ以外は 1 文字進む。

### 3.3 正規表現の規則（第 2 段）— 必須

```js
patterns: [
  {match: "^\\s*#\\s*[a-z]+", face: "preprocessor"},                       // 一致全体
  {match: "\\b([A-Za-z_][A-Za-z0-9_]*)\\s*\\(", group: 1, face: "function-name"}, // 組 1 だけ
  {match: "(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)(\\1)", faces: {1: "markup", 2: "bold", 3: "markup"}}, // 組ごと
]
```

- 各規則は**1 行のテキスト（改行を含まない）**に当てる。`^`・`$` は行頭・行末（複数行モード）。行をまたぐ一致は無い。
- `group` の既定は 0（一致全体）。`faces` は組の番号（文字列の鍵。0 以上の整数）→ 顔。`faces` は組の番号の**数の順**（`"2"` は `"10"` より先）に、それぞれ別の規則として並ぶ。
- 規則を並びの順に当て、各規則の**全部の一致**について、その組の範囲の文字を塗る。組が一致に無い・空なら何もしない。
- 第 1 段で塗った文字（コメント・文字列・キーワード・数）は塗らない。
- `exclusive: false`（既定）: 後の規則が前の規則の色を**上書き**する。`exclusive: true`: 規則で塗った文字も「塗り済み」になり、**先に当たった規則が勝つ**（Markdown で行内コードの中の `*` を強調にしないため）。
- 位置の単位: 色は**文字（書記素クラスタ）単位**で付ける。正規表現エンジンの位置の単位が文字と違う場合（UTF-16 の位置など）は、文字の位置に直して当てる（絵文字の後ろでもずれない）。

### 3.4 行の状態とブロックコメント — 必須（振る舞い）／参考（符号）

- 各行の頭に「状態」を持つ: 普通・ブロックコメントの中・コードブロックの中（言語ごと、さらにその中のブロックコメント）。ある行の終わりの状態が次の行の頭の状態。
- 例: 2 行目で `/*` を開くと、閉じるまでの後ろの行も `comment` になり、開きを消せば戻る。
- 参考（符号の例。外からは見えない。実装が決める）: 0 = 普通、1 = ブロックコメントの中、2 以上 = コードブロックの中（`2 + 言語の番号 × 2 + 中のブロックコメントか`）。言語の番号は出てきた順に振り、126 を超えたら言語なし扱い。

### 3.5 コードブロック（他言語の埋め込み）— 必須

```js
codeBlock: {
  begin: "^\\s*(```|~~~)\\s*([\\w+#.-]*)", end: "^\\s*(```|~~~)\\s*$", languageGroup: 2,
  face: "code-block", fenceFace: "markup",
  aliases: {javascript: "js-mode", typescript: "js-mode", "c++": "c++-mode", cpp: "c++-mode", h: "c-mode"},
}
```

| 鍵 | 既定 | 意味 |
|---|---|---|
| `begin`・`end` | （必須） | 始まり・終わりの行の正規表現（ICU。行のどこかに一致すれば） |
| `languageGroup` | 0 | `begin` の何番目の組が言語の名前か（0 なら言語なし） |
| `face` | `code-block` | 中の行に重ねる顔（背景） |
| `fenceFace` | `markup` | 始まり・終わりの行全体の顔（これにも `face` の背景を重ねる） |
| `aliases` | `{}` | 言語の名前（小文字）→ モード名 |

- コードブロックの外の行: `begin` に一致すれば、その行全体を `fenceFace`＋背景で塗り、言語の名前（組を**小文字**にしたもの）を覚えて中に入る。一致しなければ普通の規則で塗る（`begin` の判定はブロックコメントの状態より先。§6）。
- 中の行: `end` に一致すれば、行全体を `fenceFace`＋背景で塗って外へ。一致しなければ、言語のモードの規則で塗り（中のブロックコメントの状態も持ち越す）、各文字に `face` を重ねる。
- 言語 → 規則の選び方: ① `aliases[言語]` ② ファイル名 `x.<言語>` で §2.4 の表を引き、`fundamental-mode` 以外ならそのモード ③ `<言語>-mode` が登録済みならそれ。見つかったモードの規則（§2.2 のたどり方）を使い、その中の `codeBlock` は無視する（入れ子にしない）。見つからない・言語が空なら、文字は塗らずに背景だけを重ねる。
- 重ね方: 中の文字の見た目に、`face` に背景があれば背景を置き換え、中の文字の前景が既定なら `face` の前景を使う。

`nem.highlight(code, lang)`（JS）: 同じ規則で `code` を色付けし、HTML の文字列を返す。言語の選び方は上の ② ③（`aliases` は無し）、言語は小文字にする。各区間を `<span class="f-<顔の名前>">…</span>` で囲み、`&`・`<`・`>` をエスケープする。規則が無ければエスケープしただけの文字列。同じ見た目の顔が複数あると、名前の順で最初の顔の名前が付く（例 `number` は `constant` と同じ見た目なので `f-constant`。§6）。

### 3.6 顔と色 — 必須（名前と表し方）／固有（実際の色）

- 顔（face）は「名前付きの見た目」: 前景色・背景色・太字・斜体・下線・打ち消し。**既定の顔の名前と既定の見た目は機械出力 `generated/modes.md`「既定の顔」を正とする**（`comment`・`string`・`keyword`・`type`・`constant`・`number`・`function-name`・`preprocessor`・`builtin`・`variable`・`error`・`warning`・`error-location`、文章用の `bold`・`italic`・`bold-italic`・`strike`・`markup`・`code`・`code-block`・`link`・`url`・`heading-1`〜`heading-4`・`quote`・`list-marker`・`checkbox`・`checkbox-done`・`table`・`hr`）。
- 登録されていない顔の名前で塗った文字は、塗っていないのと同じ（既定の見た目）。
- 顔を変えると（`nem.setFace`・customize）、全バッファの色付けを最初からやり直す。

色の表し方（3 種）:

| 種類 | JSON・JS | 意味 |
|---|---|---|
| 番号 | `0`〜`255` | xterm の 256 色。0〜15 は 16 色で、**明暗の外観に合わせて表示側が決める** |
| RGB | `"#rrggbb"` | そのままの色（外観で変えない） |
| システムの色 | `"@名前"` | 外観に合わせて変わる名前付きの色（下表） |

システムの色の名前（必須: 名前の一覧。固有: 実際の色）:

| 名前 | 意味（実際の色は OS 差分: `docs/osdepend/options-modes.md`） |
|---|---|
| `link` | OS の標準のリンクの色 |
| `secondary` | 前景より弱い文字色（OS の標準の第 2 の文字色） |
| `tertiary` | `secondary` よりさらに弱い文字色 |
| `accent` | 利用者が OS で選んだアクセント色 |
| `code-bg` | 前景色の 7% の不透明度 |
| `quote-bg` | アクセント色の 8% の不透明度 |
| `blue` `purple` `teal` `green` `orange` `red` `pink` `indigo` `brown` `gray` | OS 標準の各色。明暗それぞれで同じ色相の色を選ぶ |

知らない名前は既定の前景色で描く。

16 色の番号（参考の値。外観に合わせて 0・7・15 は明暗で変える）: 0 黒、1 赤、2 緑、3 黄、4 青、5 紫、6 青緑、7 白（灰）、8〜15 はその明るい色。16〜231 は 6×6×6 の色立方体、232〜255 は灰の階調（xterm と同じ）。

JS:

```js
nem.setFace("keyword", {fg: "#ff0000", bold: true});           // 全部を置き換え（足し合わせない）
nem.setFace("comment", {fg: 8, italic: true});
nem.setFace("my-face", {fg: "@accent", bg: "@code-bg", underline: true});   // 新しい顔も作れる
```

- `fg`・`bg` は同じ検査: 0〜255 の整数・`"#rrggbb"`・`"@名前"` のどれか（省略・null は「なし」）。どちらかが読めなければ例外「`setFace: <fg|bg> は 0〜255 の整数・"#rrggbb"・"@名前" のどれか（<JSON>）`」で、顔は変えない。`bold`・`italic`・`underline`・`strike` は真偽（省けば false）。全部を置き換える（足し合わせない）。数字の文字列（`"4"`）は受けない（custom.json と customize の文字表記は受ける）。2026-11-29 に直した（以前は `bg` の誤りを黙って無視し、`strike` を受けなかった）。js-api.md §3.6。

### 3.7 jit-lock（いつ・どこまで色を付けるか）— 参考

- （この節の範囲・作りは**参考**。色付けの結果〈どの文字がどの顔か〉が §3.2〜§3.5 どおりなら、いつ・どこまで付けるかは各版で決めてよい）
- 表示側は描画の前に、窓の**見えている最後の行**までの色付けを頼む。色付けは「まだ正しくない最初の行」から見えている最後の行まで、行を 1 つずつ順に付ける（それより後ろの行は、見えるようになるまで付けない）。
- バッファを書き換えると、書き換えた位置の行から後ろを「正しくない」にする（複数の書き換えは最も前の位置）。後ろの行の状態が変わらなくても、見えている最後の行までは付け直す（途中で打ち切らない）。
- 最初からやり直すとき: メジャーモードが変わった、顔が変わった、テキストを丸ごと置き換えた。
- 色付けしないバッファ: 端末のバッファ、自分で色を持つバッファ（customize）。規則の無いモードのバッファは色を消す。
- 速さ（推奨）: 1 打で見えている 60 行を付け直すのが 1 コマ（16ms）に収まること。

### 3.8 例: 同梱のモードの規則

`c-mode`（Resources/scripts/c-family.js）:

```js
const cSyntax = {
  lineComment: "//", blockComment: ["/*", "*/"], strings: "\"'", escape: "\\",
  keywords: {keyword: ["if", "else", "for", "while", "return", "struct", /* … */],
             type: ["void", "char", "int", /* … */], constant: ["NULL", "true", "false", "EOF"]},
  patterns: [
    {match: "^\\s*#\\s*[a-z]+", face: "preprocessor"},
    {match: "\\b([A-Za-z_][A-Za-z0-9_]*)\\s*\\(", group: 1, face: "function-name"},
  ],
};
```

`#include <stdio.h>` の `#include` は `preprocessor`、`/* a` から ` b */` までは `comment`、`int x = 42;` は `int` が `type`・`42` が `number`、`"q\"if"` は全部 `string`、`f(1)` の `f` は `function-name`（`return` は第 1 段で `keyword` になり、第 2 段の `function-name` に上書きされない）。

`markdown-mode`（Resources/scripts/markdown.js）は `numbers: false`・`exclusive: true`・`alignTables: true`（display.md §6）・`blockComment: ["<!--", "-->"]`・`codeBlock`（§3.5）と、行内コード → リンク → 見出し → 水平線 → 引用 → チェックボックス・リスト → 強調（`***` の太字の斜体〈顔 `bold-italic`〉を `**` より先に）→ 表・タグ の順の `patterns`。

### 3.9 正規表現の方言 — 必須

- `patterns`・`codeBlock` の `begin`/`end`・ファイル名の規則は、すべて **ICU の正規表現**（Unicode の文字クラス、先読み・後読み `(?=…)`・`(?<=…)`・`(?<!…)`、後方参照 `\1`、`\b`、遅延量指定 `+?` を使う。同梱の JS が実際に使っている）。
- オプション: `patterns` は複数行モード（`^`・`$` が行頭・行末）、ファイル名は大文字小文字を区別しない、`codeBlock` はオプション無し。
- 固有: 正規表現エンジンの具体（実装が決める）。同じ方言・同じオプションを満たすこと。後読みの無いエンジン（ECMAScript 方言など）は使えない。

---

## 4. モードを JS で定義する


### 4.1 `nem.defineMajorMode(spec)` — 必須

| 鍵 | 型 | 既定 | 意味 |
|---|---|---|---|
| `name` | 文字列 | （必須） | モード名（`-mode` で終わる慣わし）。無ければ例外「defineMajorMode: name が要ります」 |
| `lighter` | 文字列 | `name` | モードラインの名前 |
| `doc` | 文字列 | `""` | 説明 |
| `parent` | 文字列 | `fundamental-mode` | 親（登録済みであること） |
| `extensions` | 文字列の配列 | `[]` | 拡張子（`"c"` または `".c"`）→ `\.c$` |
| `filePatterns` | 文字列の配列 | `[]` | ファイル名の正規表現（§2.4）。`extensions` の前に並ぶ |
| `options` | オブジェクト | `{}` | 設定項目 → このモードのバッファごとの既定値（§2.3） |
| `keys` | オブジェクト | `{}` | キー列 → コマンド名（`docs/spec/keys.md` §1） |
| `electric` | 文字列 | `""` | 打つと字下げし直す文字の集まり（`"}"`） |
| `electricWhen` | オブジェクト | `{}` | 1 文字 → 正規表現（ICU。JSON の文字列）。打った後の行が合うときだけ字下げし直す。鍵が 1 文字でない・正規表現が読めないときは例外「`<name>: electricWhen は {1 文字: 正規表現}（<鍵>）`」 |
| `indent` | 関数 `(line) → 整数 \| null` | なし | 0 始まりの行番号を受け、字下げの桁を返す。数でなければ「字下げしない」（`TAB` はタブ文字を挿入） |
| `syntax` | オブジェクト | なし | 色付けの規則（§3.1） |
| `preview` | 関数 `(text, directory) → 文字列` | なし | バッファの全文とバッファのディレクトリを受け、プレビューの HTML を返す。文字列でなければ誤り「`<name>: preview は文字列（HTML）を返す`」 |

- JS からは「読み取り専用のモード」を直接は宣言できない（`parent: "special-mode"` の子にする）。
- 誤り（親が無い・正規表現が読めない・規則の誤り）は JS の例外になり、モードは登録されない。
- `indent` の中の JS の例外は、`TAB`・`RET`・electric の文字ではエコー「`indent: JS error: …`」になり、コマンドは止まらない（§2.9。`TAB` はタブ文字を挿入する）。`preview` の中の例外は `preview-buffer` の誤り（「JS error: …」）になる。

### 4.2 例: C 系（Resources/scripts/c-family.js）

```js
nem.defineOption({name: "c-basic-offset", type: "integer", default: 4, scope: "buffer", group: "c",
                  doc: "C 系のモードの字下げの幅（桁数）"});

function cIndent(line, lang = cLang) {    // 文の形から桁を決める（下の「C 系の字下げの規則」）
  const off = nem.getOption("c-basic-offset");
  let p = line - 1;
  while (p >= 0 && nem.lineText(p).trim() === "") p--;
  if (p < 0) return 0;
  /* … */
}

nem.defineMajorMode({
  name: "c-mode", lighter: "C", parent: "prog-mode", doc: "C 言語の編集。TAB・RET で字下げ、} で字下げし直す。",
  extensions: ["c", "h"],
  options: {"tab-width": 4, "indent-tabs-mode": false},
  keys: {"C-c C-b": "c-insert-block"},
  electric: "}",
  electricWhen: {"*": "^\\s*\\*$", "{": "^\\s*\\{$", ":": "^\\s*(case\\b.*|default\\s*|(public|private|protected)(\\s+slots)?\\s*|signals\\s*):$"},
  indent: cIndent,
  syntax: cSyntax,
});

// 子は親の字下げ・キー・options を受け継ぎ、syntax だけ差し替える（syntax は合成されない）
nem.defineMajorMode({name: "js-mode", lighter: "JavaScript", parent: "c-mode",
  extensions: ["js", "mjs", "cjs", "ts", "tsx", "jsx"], options: {"c-basic-offset": 2},
  syntax: {lineComment: "//", blockComment: ["/*", "*/"], strings: "\"'`", escape: "\\", wordChars: "$", /* … */}});
```

`js-mode` のバッファでの `c-basic-offset` は 2（親 `c-mode` には無く、子が入れる）、`tab-width` は 4（親の `options`）。子は `indent: line => cIndent(line, <言語>)` で自分の言語の違いを渡す（C: プリプロセッサと goto のラベル／C++: さらに `public:` などと生文字列／Java: `"""`／JavaScript: テンプレート文字列と正規表現／`swift-mode` の言語: `"""`・`#"…"#`・`\( )`）。

**C 系の字下げの規則**（**必須**: 同梱の `c-family.js` がそのまま持つので、各実装は §4.1 の API を同じに持てば同じ結果になる。台本 `conformance/23-indent.json`）。`off` は `c-basic-offset`:
- 前の行の桁をまねず、文の形から決める。バッファの先頭から読み、コメントと文字列の中の括弧は数えない。
- ブロックの中の文は、同じブロックの直前の文の行にそろえる。最初の文は「`{` の見出しの行 + off」。見出しが複数行（引数の並び・条件）なら、始まりの行が基準。閉じる `}` は見出しの行にそろえる。一番外は 0 桁。
- `(` `[` の中: 開きの後ろに字があれば、その字の桁にそろえる（全角は 2 桁）。行末で開いていれば、最初の行は開いた行 + off、以後は直前の要素の行にそろえる（手で付けた入れ子〈JSX など〉の桁を保つ）。閉じていない引用符（文の中の `'`）は文字列にしない。
- 波括弧の無い `if`・`for`・`while`・`else`・`do` の次の行は + off。その次は元のブロックの桁。行頭の `else` は対の `if` にそろえる。
- 続きの行: 前の行末が演算子か `=`、または行頭が `.`・`&&`・`||`・`?`・`:`・`+ ` などなら + off（同じ式の 2 行目からはそろえる）。**`;` が無いことは続きの合図にしない**。
- `switch` の中の `case`・`default` は `switch` の桁、中の文はそれ + off。`enum` の `case`・オブジェクトの `default:` という鍵は、ふつうの行。
- C++ の `public:`・`private:`・`protected:` はクラスの見出しの桁。`:` で始まる並びの 2 つ目からは 1 つ目の桁。`extern "C" {` の中は字下げしない。
- ブロックコメントの中: `*` で始まる行は開きの `*` の下（`*` を打った時点でそろう）。ほかの字のある行は動かさない。行をまたぐ文字列の中と `#define` の続きの行も動かさない。`#` で始まる行（C・C++）は 0 桁。
- 読んだ状態を 200 行ごとに覚え、変わった行の手前から読み直す（結果は先頭から読んだときと同じ）。

### 4.3 例: Markdown（Resources/scripts/markdown.js）

```js
nem.defineCommand("markdown-insert-bold", function () { mdWrap("**", "**"); });
nem.defineMajorMode({
  name: "markdown-mode", lighter: "Markdown", parent: "text-mode",
  extensions: ["md", "markdown", "mdown", "mkd", "mdx"],
  keys: {"RET": "markdown-enter", "C-c C-c p": "preview-buffer", "C-c C-s b": "markdown-insert-bold" /* … */},
  syntax: mdSyntax,                                  // exclusive・codeBlock を使う（§3.5）
  preview: function (text) { return mdPage(text); }, // HTML の頁を返す（中のコードは nem.highlight で色付け）
});
```

### 4.4 読み込み — 必須

- built-in package（同梱の JS）は、配布物の `scripts` ディレクトリの `*.js` を **`bindings.js`・`faces.js` の順に最初に、続けてファイル名の順**に読む（`bindings.js` → `faces.js` → `ai-presets.js` → `c-family.js` → `doctor.js` → `grep.js` → `markdown.js` → `occur.js` → `packages.js` → `project-types.js` → `survival-card.js` → `tetris.js`）。各実装は同じファイルを同じ順で読む（同梱の JS は仕様の一部。README「仕様の範囲」）。
- 1 つのファイルの例外は記録して次のファイルへ進む（起動は止めない）。init.js まで読んだ後、起動のまとめの文言に「`JS の読み込みで誤り: <ファイル名>: <誤り> / <ファイル名>: <誤り>`」（init.js の誤りも入る。ほかの知らせとは `／` でつなぐ。files-state.md §1.3・js-api.md）。
- 利用者のモードは user package（`user-scripts-directory`）・`<状態の置き場>/init.js`（同梱の後）や `load-file` で、同梱と同じ API で書ける。
- 固有: built-in package の置き場所（実装が決める。ディレクトリ名は `scripts`）。

---

## 5. OS ごとの対応の要約（固有）

（OS 差分は `docs/osdepend/options-modes.md`）

---

## 6. 気になる点（実装の観察。仕様としては実装どおりを正とし、直すなら両方で同時に）

- **窓に出さない経路のフック**: `create-file`・`apply-patch`・compile のエラーへ飛ぶときは、まだモードとフックを窓に出す前に走らせる（§2.5）。
- **コードブロックの `begin` はブロックコメントより先**: Markdown で `<!--` の中に ```` ``` ```` の行があると、コードブロックの始まりとして扱う。また `end` は開いたときのフェンス（```` ``` ```` か `~~~`）を問わない。
- **`nem.highlight` の顔の名前**: 同じ見た目の顔は名前の順で最初のものの名前になる（`number` → `f-constant`）。


---

## 7. コアの宣言と同梱の JS の宣言の振り分け — 必須

各実装はコアの宣言を自分のネイティブのコードで作り、同梱の JS の宣言は**同じファイル**（`Resources/scripts/*.js`）を読んで作る（README「仕様の範囲」）。どちらで宣言するかを違えると、登録の順（ファイル名の規則の優先・プロジェクトの種類の順）や、registry.json の出し方が食い違う。次の表は registry.json（同梱の JS を読んだ後の登録簿）と `Resources/scripts/*.js` の宣言を突き合わせて分けたもの（2026-11-29 時点）。表に無いものはすべてコアの宣言。

| 種類 | 同梱の JS が宣言するもの（ファイル） | コアが宣言するもの |
|---|---|---|
| 設定項目 | `c-basic-offset`（c-family.js）・`llm-instructions`・`llm-default-models`（ai-presets.js）・`compilation-error-regexp`（project-types.js）・`grep-result-regexp`（grep.js）・`doctor-system`・`doctor-max-history`（doctor.js）。`grep-command` は**コアが宣言**し、grep.js が rg を見つけたときだけ同じ宣言で既定値を変えて宣言し直す（registry.json はコアの宣言の既定のまま出す） | `ai-max-steps`・`ai-preset`・`delete-by-moving-to-trash`・`fill-column`・`font-family`・`font-size`・`grep-command`・`indent-tabs-mode`・`js-generate`・`package-load-list`・`remote-allow-write`・`remote-enabled`・`savehist-mode`・`shell-command-timeout`・`tab-width`・`user-scripts-directory` |
| メジャーモード | `c-mode`・`c++-mode`・`java-mode`・`js-mode`・`swift-mode`（c-family.js）・`markdown-mode`（markdown.js）・`doctor-mode`（doctor.js）・`package-menu-mode`（packages.js）・`tetris-mode`（tetris.js） | `fundamental-mode`・`special-mode`・`text-mode`・`prog-mode`・`help-mode`・`completion-list-mode`・`customize-mode`・`dired-mode`・`buffer-menu-mode`・`compilation-mode`・`grep-mode` |
| マイナーモード | なし | `auto-fill-mode`・`read-only-mode` |
| コマンド | モードと同じ名前のコマンド（上の JS のメジャーモード 6 つ）・`c-insert-block`（c-family.js）・`markdown-enter`・`markdown-toggle-checkbox`・`markdown-insert-bold`・`markdown-insert-italic`・`markdown-insert-code`・`markdown-insert-strike`・`markdown-insert-link`・`markdown-next-heading`・`markdown-previous-heading`（markdown.js）・AI の組の派生コマンド（ai-presets.js。名前は OS 差分）・`doctor`・`doctor-*`（doctor.js）・`list-packages`・`package-describe`・`package-menu-*`（packages.js）・`tetris`・`tetris-*`（tetris.js） | ほかの全部（registry.json の残り。`describe-package` はコア） |
| キー割り当て | `c-mode` の `C-c C-b`、`markdown-mode` の `RET`・`C-c C-c p`・`C-c C-x`・`C-c C-s b/i/c/s`・`C-c C-l`・`C-c C-n`・`C-c C-p`（JS のモードの `keys`。子は親を受け継ぐ） | 全体・ミニバッファ・端末のキーマップと、コアのモードのキーマップ |
| モードの既定値（`optionDefaults`） | `c-mode` の `tab-width: 4`・`indent-tabs-mode: false`、`js-mode` の `c-basic-offset: 2` など（各モードの `options`） | コアのモードは持たない |
| 色付けの規則・字下げ・プレビュー | JS のモードの `syntax`・`indent`・`electric`・`preview`。コアのモード `compilation-mode`（project-types.js）・`grep-mode`（grep.js）の色付けの規則（`nem.setModeSyntax`） | 処理の本体（§3.2〜§3.5）と顔の表。`dired-mode` の色付けの規則 |
| 顔 | `doctor-*`・`package-*`・`tetris-*`（doctor.js・packages.js・tetris.js。コマンドを使ったときに `setFace` で作るので registry.json には出ない） | 組み込みの顔の全部 |
| フック | なし | フックの名前の全部 |
| プロジェクトの種類 | 全部（project-types.js。`cargo`・`go`・`node`・`gradle`・`cmake`・`make` ほか。OS ごとに有効な種類・目印が違うものは OS 差分） | なし（種類の探し方の本体だけ） |
| AI の組（preset） | `default`（ai-presets.js） | なし（組の仕組みだけ） |
| 操作一覧（`<f1> t`）の中身 | 全部（survival-card.js・`nem.setSurvivalCard`） | なし（本文の組み立てとキーの引き方だけ） |

- 機械的な分け方: registry.json の項目のうち、名前が `Resources/scripts/*.js` の `nem.defineOption`・`defineMajorMode`・`defineMinorMode`・`defineCommand`・`defineProjectType`・`defineAIPreset`・`setModeSyntax`・`setSurvivalCard` に出てくるものが JS の宣言（モードと同じ名前のコマンドはモードに付く）。
- 同梱の JS を書き換えたら、この表と registry.json を同じコミットで直す。
