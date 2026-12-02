# 共通仕様（決定）: 外部ツールの状態の画面と、依存が足りないときの失敗の表示

> **共通仕様へ移した（2026-12-03）。** この文書の規範は、OS ニュートラルに書き直して共通仕様 `external/nem.mac/docs/spec/external-tools.md` に入れた。以後の正は共通仕様で、ここは nem.win の決定の経緯・実装の足がかりの記録（規範ではない）。節番号は共通仕様の章と同じではない。OS の差分は `docs/osdepend/` にある。

状態: **画面（§2）は決定済み**（`docs/decisions.md` の W-28〈仮〉。nem.win に先に実装した。nem.mac は未反映で、Mac も同じにする）。**失敗の表示（§3）も決定済み**（追跡表 S-16。2026-12-03。標準の文言は変えず、案内は別の行に足す。§3 の表の「nem.win の今」は標準の文言を変えているので、この決定に合わせて直す対象で、決定の内容ではない）。`external/nem.mac` は書き換えていない

利用者の依頼（2026-11-30）:
「M-x grepなど外部ツールに依存するコマンドがいくつかあるよね、それらについては、custmomizeなどでステータス確認ができたほうがいい。これはmac版にはまだ入れていない内容。」

## 1. 依存の棚卸し（nem.win。2026-11-30 にコードから）

### 画面に出すもの（9 行。この順）

| 行（id） | 使うコマンド・機能 | 依存するもの | 見るもの | 効く設定 |
|---|---|---|---|---|
| grep（`grep`） | `grep`・`*grep*` の `g`・AI と MCP の `grep` | `git`・`findstr`・`grep-command` のプログラム（同梱の `grep.js` は ripgrep があれば既定を替える） | この場所で使うコマンドと選んだ理由、場所と版 | `grep-command`・`shell-command-timeout` |
| シェルのコマンド（`shell`） | `shell-command`（M-!）・`shell-command-on-region`（M-\|） | `cmd.exe` | 場所と版、起こし方 | `shell-command-timeout` |
| 端末（`terminal`） | `terminal`・`shell`・`shell-command` の末尾 `&`・`terminal-*` | ConPTY（OS）・`pwsh.exe` → `powershell.exe` → `%ComSpec%` | 選んだシェルの場所と版 | なし |
| ビルド（`compile`） | `compile`・`recompile`・`next-error` | `cmd.exe`・プロジェクトの種類ごとの道具（`cmake`・`make`・`cargo`・`go`・`npm`・`pnpm`・`yarn`・`swift`・`gradlew.bat`） | この場所の既定のコマンドと理由（種類・覚えたコマンド・make）、先頭の道具の有無、道具の一覧 | なし（`nem.defineProjectType`・compile-commands.json） |
| WebView2（`webview2`） | `init.js`・同梱の JS（色付け・字下げ・プロジェクトの種類・AI の組・`grep.js`）・`eval-expression`・`load-file`・`preview-buffer` | WebView2 ランタイム・同梱の `Resources/modes/*.js` | ランタイムの版、JS が動いているか、同梱の JS の置き場と本数、読み込みの誤り | なし |
| AI の提供元（`llm`） | `llm`・`ai`・`llm-select-provider`・`llm-set-model`・`llm-list-models` | `~/.nem/llm.json` の提供元とモデル | 提供元・モデル・ツール呼び出しの可否・鍵の有無・（ollama なら）接続 | `ai-preset`・`ai-max-steps` |
| ollama（`ollama`） | 提供元を ollama にした `llm`・`ai` | ローカルの ollama | 接続先（利用者名と合言葉は伏せる）、`ollama` コマンドの有無、接続と選んでいるモデルの有無 | `llm.ollama.host`・`OLLAMA_HOST`（設定項目ではない） |
| クラウドの鍵（`llm-keys`） | `llm-set-api-key`、anthropic・openai・gemini・grok の `llm`・`ai` | 資格情報マネージャー・環境変数 | 提供元ごとの有無と置き場の名前だけ | なし |
| 外からの口（`remote`） | `nem-mcp`（MCP）・`nem-agent` | `nem-mcp.exe`・`nem-agent.exe`・nem の口（`nem.sock`） | exe の場所、この nem の口が開いているか | `remote-enabled`・`remote-allow-write` |

### 画面に出さないもの

| もの | 出さない理由 |
|---|---|
| OS の ICU（正規表現・端末の文字幅）、DirectWrite とフォント、TSF（IME）、クリップボード、ごみ箱（`IFileOperation`。Dired の `x`）、WinHTTP、資格情報マネージャーそのもの、AF_UNIX、ファイルの関連付け・ジャンプリスト・D&D | Windows に組み込みで、利用者が入れたり直したりする対象ではない |
| ispell 系 | コマンドが無い（サバイバルの保留） |
| git を使う他の機能 | 無い（git を使うのは grep だけ） |

## 2. 画面（決定。nem.mac にも同じものを）

### コマンドと入口

- コマンド `customize-external-tools`（引数なし・戻り値 null・マクロに記録しない・remote は write）。**新しいコマンドはこの 1 つだけ。** 新しい設定項目・モード・キー割り当ては足さない。
- バッファ `*Customize External Tools*`（`customize-mode`）。
- `*Customize*`（群・項目を指定しない画面）の **3 行目**（見出し・保存先の次）に「`外部ツールの状態（grep・compile・端末・AI など）: この行で RET か M-x customize-external-tools`」を足す。この行は項目ではない（`n`／`p` は止まらず、最初のポイントは今までどおり最初の項目）。この行の `RET` が状態の画面を開く。features.md §17 の書式への追加になる。

### キー（`customize-mode` のまま）

| キー | 状態の画面での振る舞い |
|---|---|
| `n`・`TAB`／`p`・`<backtab>` | 次・前の見出しか設定の行へ |
| `RET` | 設定の行（折り返した続きの行も）で `customize-option` の画面を開く（値を変えるのはそこで `RET`、戻すのは `r`）。ほかの行は誤り「`設定の行で使います`」 |
| `g` | 版と接続を含めて全部を調べ直す |
| `r` | 誤り「`設定の行で RET を押すと項目の画面が開きます（既定に戻すのはそこで r）`」 |
| `q` | 閉じる |

### 書式

```
Customize  外部ツールの状態  g 調べ直す・n/p 次・前・RET 設定の行の項目を開く・q 閉じる
調べた場所: ~/work/x（grep と compile の既定は場所で変わる）

■ <行の題>  [使える]
    使うコマンド: …
    設定 <項目名>: <値>（利用者の値・既定）…
    <見たもの>: <場所>（版 …）
    直し方: …
```

- 状態は `[未確認]`・`[確認中]`・`[使える]`・`[一部使えない]`・`[使えない]`。
- 調べる場所は、状態の画面（か `*Customize*`）を開いた時のバッファのディレクトリ。
- 値は、コマンド自身が使う解決の関数から取る（画面と実際がずれない）。
- nem は長い行を折り返さないので、本文は 92 桁（全角は 2）で折り、続きは字下げする。

### 調べ方の約束（必須にしたい）

- **画面を止めない。** ファイルの有無はその場で、版の取得と接続は裏で調べる。届いたら画面を作り直し、ポイントは同じ項目に残す。
- 版の取得は 5 秒、接続は 3 秒で打ち切る。
- **外へ送らない。** クラウドの API は呼ばず鍵の有無だけを見る。接続するのはループバックの ollama だけで、送るのは鍵も本文も無い `GET /api/tags`。ローカルでない接続先には何も送らない。
- **鍵の値は画面・エコー・ログに出さない。** URL の利用者名・合言葉と `?` の後ろは伏せる。
- **知らないプログラムは起こさない。** 版を尋ねるのは、外へ出ないと分かっている道具だけ（`.cmd`・`.bat` は起こさない。go は `GOTOOLCHAIN=local`、rustup は `RUSTUP_AUTO_INSTALL=0` で、システムのディレクトリで）。
- **起こせないファイルを起こさない**（Windows 固有）: 版を尋ねる前にファイルの頭を読み、起こせない物は「壊れている／この PC で動かない」と書く。シェルを経由せずに直接起こし、OS のダイアログを出さない。mac では、実行できない形式・隔離属性の付いたファイルで OS の確認が出ないかを同じ観点で見る。

### mac での行の対応（案）

grep（`grep`・ripgrep）／シェル（`$SHELL`）／端末（PTY とシェル）／ビルド（`swift`・`xcodebuild` ほか）／JavaScript（JavaScriptCore は OS 組み込み。同梱の JS と `init.js` の読み込みの誤りを出す）／AI の提供元（`apple` は端末内モデルが使えるかを OS に聞く）／ollama／鍵（キーチェーン。有無だけ）／外からの口。

## 3. 失敗の表示（決定: 標準の文言は変えず、案内は別の行。追跡表 S-16）

決定（S-16。Emacs の `grep-exit-message`・`compilation-handle-exit` が根拠）: 次の表の「nem.mac の仕様」の列の標準の文言は**変えない**。原因の案内（先頭の語が見つからない・`M-x customize-external-tools`）は、**標準の文言の後ろに別の行**で足す。「nem.win の今」の列は、標準の文言を変えている行があり、この決定に合わせて直す（[deviations.md](deviations.md) G-08）。ai の提供元の誤り・WebView2 が無いときの答えの行は、OS にその機能が無い状況の表示（固有）で、標準の文言を変えない。

| 場所 | nem.mac の仕様 | nem.win の今 |
|---|---|---|
| features.md §3 の grep のエコー | 「`Grep: N 件（C-x \` で次へ）`」か「`Grep: 見つかりません`」 | 失敗（終了コード 2 以上、または 0 でなく先頭のコマンドが無い）で 0 件のとき「`Grep: 失敗しました（終了コード N）: <原因>。M-x customize-external-tools`」（原因は「`<語> が見つかりません`」「`git の管理外です`」か出力の最初の行）。件数があって失敗なら件数の文の後ろに「`。終了コード N`」。**今の仕様は終了コード 128 でも「見つかりません」と言う** |
| §3 の終わりの行 | 終了コード 0 か 1 で 0 件なら `no matches found` | 先頭のコマンドが無いときは終了コード 1 でも `Grep exited abnormally with code 1` |
| §3 の `pattern` を渡す grep | 終了コード 2 以上なら誤り | 先頭のコマンドが無ければ終了コード 1 でも誤り。そのとき出力の前に原因の 1 行を足す |
| §4 の M-!・M-\| | 「`(Shell command failed with code N)`」 | 先頭のコマンドが無ければ後ろに「` <語> が見つかりません（PATH）`」を足す |
| §2 の compile のエコー | 「`Compilation exited abnormally with code N`」 | 先頭のコマンドが無ければ後ろに「`: <語> が見つかりません。M-x customize-external-tools`」を足す |
| ai.md の提供元の誤り | 通信の誤りは「`通信できません: <理由>`」 | ollama は後ろに「`。ollama（<接続先>）が動いているか確かめてください`」を足す。`apple` は Windows では「`Windows では使えません。M-x llm-select-provider で提供元を選んでください`」に言い替える（固有） |
| JavaScript を起こせないとき | （mac は起こらない） | `eval-expression`・`load-file` は「WebView2 ランタイムが使えないので JavaScript を実行できません」と答える（固有） |

原因は終了コードや OS の文言を決め打ちせず、失敗の後に先頭の語を起こし方と同じ順（走らせるディレクトリ → PATH）で引いて決める。内部コマンドと変数を含む語は「無い」と言わない。`&&` の後ろは見ない。

## 4. Windows 固有（この文書の外。参考）

- grep の既定（W-5）: `grep-command` がコアの宣言のままなら、走らせる場所で選ぶ。git の管理下は `git grep -n`、管理外は `git grep --no-index -n`、git が無い（起こせない）ときは `findstr /s /n`。利用者の値と `grep.js` が替えた既定は変えない。
- findstr の制約（2026-11-30 実測）: UTF-8 のファイルの日本語を見つけられない。空白を含む語は語ごとの OR になる。findstr が残る場合は状態の画面が `[一部使えない]` と直し方を出す。

## 5. 登録簿の突き合わせ（spec-diff）

`external/nem.mac/scripts/spec-diff.py` の出力の変化は **`info: command extra: customize-external-tools` の 1 行だけ**（決定済みの追加）。必須の食い違いは 61 件のまま。設定項目・モード・キー割り当て・顔の追加は無い。共通台本は 21/21。
nem.mac が採るときは、コマンドの宣言と features.md §17 に足し、§2〜§4 と ai.md の文言を上の表で直す。
