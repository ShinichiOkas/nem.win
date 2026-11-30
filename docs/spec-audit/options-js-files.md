# 仕様の必須の監査: 設定とモード・JS の API・状態とファイル（役 Z）

対象: `external/nem.mac/docs/spec/` の options-modes.md・js-api.md・files-state.md（版 0bd73ac）。2026-12-01。

## 確かめ方

期待する値は Mac のソース（`external/nem.mac/Sources`）と `nem-selftest`・同梱の JS から取った。Mac の実機では走らせていない。
走らせた確かめは次の道具だけで、どれも隔離した一時の `NEM_HOME`・`USERPROFILE`・`LOCALAPPDATA` で走る。シェル・端末・compile・grep の本物のコマンドは走らせていない。

| 道具 | 中身 | 表での書き方 |
|---|---|---|
| `next\spec-test.ps1` | `next\spec-tests\*.js` を nem-next の中の JS として窓なしで走らせる | ファイル名（`jsapi` など） |
| `next\state-test.ps1` | 状態ファイルの種を置いて `--drive`（窓なし）で起こし、知らせ・画面の写し・書き出したファイルを比べる | `state` |
| `next\open-test.ps1` | 画面の外・非アクティブの窓を起こし、2 つ目の起動・`nemac://` を `nem.sock`（読むだけ）で見る | `open` |
| `next\conformance.ps1` | 共通の台本 22 本と registry の突き合わせ | `共通 NN`・`registry` |

状態: **合格**＝Mac のソースから取った期待と一致を走らせて見た／**直した**＝違いを直し、直した後を走らせて見た／**残り**＝違いが残っている／**未確認**＝走らせていない（合格にしない）。
1 つの節に両方ある時は、残りと未確認の中身を右の欄に書く。節の「合格・直した」は、右の欄に挙げた確かめが見た範囲の話で、節の全部の文を 1 つずつ網羅した証明ではない。

## options-modes.md

| 節 | 状態 | 確かめ | 直したこと・残り・未確認 |
|---|---|---|---|
| §1.1 項目の形 | 直した | options・registry | 型を変えて宣言し直すと合わない値（全体・バッファごと）を捨てて知らせる |
| §1.2 値の引き順 | 直した | options・jsapi2・bundled | ミニバッファの最中は呼んだ窓のバッファ（`workingBuffer`） |
| §1.3 値の設定 | 合格 | options・state（`font-size`・`font-family` が画面の写しに出る） | 実の画面での字の当て直しは未確認 |
| §1.4 コマンド | 直した | options（echo・表示の文字・対話の読み方・一致必須と SPC の補完・C-u で local・describe-option の本文） | 整数などの誤りの文言は前後の空白を除いた入力にした。補完の問いが英字入力に切り替わることは未確認（IME。役 X の keys §7.2） |
| §1.5 JS の口 | 直した | options | `type` が文字列でなければ既定値から推定・変換できない既定値は null |
| §1.6 custom.json | 直した | state・共通 11 | 型の合わない値・読めない顔は保存で消える（Mac と同じ）。**残り**: 起動の時に読めなかった custom.json は知らせて上書きしない（Mac は黙って読み飛ばし、保存で上書きする。K-CUST-3/4。中身を失わないための違い） |
| §1.7 customize | 合格 | customize・state（見本と状態の顔） | **残り**: Ctrl+, の口が無い（K-CUST-2） |
| §2.1 階層 | 合格 | registry・modes | |
| §2.2 親をたどる | 合格 | modes・customize・highlight | preview の親からの受け継ぎは未確認 |
| §2.3 モードを変える | 直した | modes・共通 11 | フックの中の「いまのバッファ」を勝手に変えない |
| §2.3.1 options の検査 | 直した | modes | 後で宣言する項目も定義で覚え、入る時に検める（前は定義で落としていた） |
| §2.4 ファイル名 | 直した | modes・jsapi2 | `std::regex` から ICU へ。読めない正規表現は定義の誤り |
| §2.5 フック | 直した | hooks・modes・files | 同じ id は消して末尾・走り始めの並びを呼ぶ・`(New file)` はフックの後・create-file は窓に出さずに書いてから出す。**残り**: compile のエラーへ飛ぶ道は先に窓に出す（Mac は後。compile は役 Y の持ち場。未確認） |
| §2.6 special-mode・revert | 合格 | customize・files・modes | Dired・compilation・Buffer List の読み直しは役 Y の章 |
| §2.7 マイナーモード | 直した | modes・共通 11 | toggled の誤りは入り切りを戻してコマンドの誤り・toggled の出した文言を残す・戻り値 null・説明と引数は Mac と同じ。**未確認**: 端末のバッファの `C-x C-q` の誤り（端末を起こしていない。コードの文言は一致） |
| §2.8 モードのコマンド | 直した | modes・customize | describe-mode の形を Mac に |
| §2.9 字下げ | 合格 | modes・bundled・jsapi | |
| §3.1〜§3.3 文法・第 1・第 2 段 | 合格 | highlight | |
| §3.4 行の状態 | 合格 | highlight・state（開きを消すと戻る） | |
| §3.5 コードブロック | 合格 | state（別名・背景の重ね）・highlight | 重ねた顔（`中+code-block`）は一覧と保存に出ないことを state で見た |
| §3.6 顔と色 | 直した | highlight・jsapi・state（custom.json の顔の書き方） | 見た目の無い顔は nem.highlight で包まない・setFace の 1 は真。**未確認**: 実際の色（システムの色の名前・16 色の明暗）の画面での見え方（画面の章の役の撮影の範囲） |
| §3.7 jit-lock（参考） | 未確認 | | 参考の節 |
| §3.8 例 | 合格 | highlight・bundled | |
| §3.9 正規表現の方言 | 直した | highlight・modes | ファイル名の規則も ICU |
| §4.1〜§4.3 defineMajorMode・例 | 直した | modes・bundled・highlight・state | filePatterns は extensions の前・文字列でない要素のある配列は無いのと同じ・関数でない preview は無視 |
| §4.4 読み込み | 直した | state（起動の知らせ）・jsapi（2 度の load-file） | |
| §7 振り分け | 合格 | registry（必須の食い違い 0） | |

## js-api.md

| 節 | 状態 | 確かめ | 直したこと・残り・未確認 |
|---|---|---|---|
| §1.1 エンジンと言語 | 直した | jsapi・jsapi2 | `eval-expression` のトップレベルの `const`・`let`・`class` が次の評価から見える（K-JS-1 解消。**作りは推定の分け方**: 最後の式の手前までを classic script で読む。1 行に宣言と式を並べた変わった形は未確認） |
| §1.2 大域 | 合格 | hooks（余分な名前が 0）・jsapi | 比べた元は ECMAScript の組み込みの一覧（Mac の JSContext の実物とは比べていない） |
| §1.3 呼び出しとマイクロタスク | 合格 | hooks・hanoi・jsapi | **残り**: 30 秒を超えて答えない JS は realm が使えなくなる（Mac は上限なし。K-JS-2） |
| §1.4 console | 合格 | jsapi | |
| §2.1 nem からの誤り | 合格 | jsapi・hooks | |
| §2.2 JS の誤りの扱い | 直した | jsapi・hooks・modes・state・open | AI の組の system の誤りは `JS error: …`（前は組の名前を前置き）。章の中の食い違いは Mac のソースに合わせた: toggled（K-SPEC-5）・preview（K-SPEC-6） |
| §3.0・§3.0.1 約束と値の変換 | 直した | jsapi・共通 01・18 | point・bufferString はいまのバッファ、行の関数とパスは作業のバッファ |
| §3.1 バッファとポイント | 直した | jsapi・bundled・共通 18 | `nem.insert` は打った文字の経路（複数文字も auto-fill を通り、読み取り専用はエコーだけ） |
| §3.2 コマンド | 直した | jsapi・jsapi2 | `runCommand` は打ちかけの前置引数を消費する |
| §3.3 設定項目 | 直した | options・state | |
| §3.4 モード・highlight | 直した | modes・highlight | |
| §3.5 フック | 直した | hooks・modes | |
| §3.6 見た目・setModeSyntax・setSurvivalCard | 直した | jsapi・jsapi2・bundled | items の無い区分は空。**未確認**: title・preferredKeys に null を渡した形 |
| §3.7 プロジェクト・ファイル | 直した | jsapi・jsapi2・bundled | markers は全部文字列・compile の既定は問いの文字で見た（走らせていない）。`readFile` の BOM を落とすのは **Mac の実物で未確認**（Foundation の UTF-8 の読みの振る舞いの見込みで合わせた） |
| §3.8 タイマー | 合格 | jsapi・jsapi2（sleep-for の間）・hanoi | |
| §3.9 AI の組 | 直した | jsapi・state（ctx と誤り。LLM には送っていない） | 無い組の一覧は名前の順 |
| §3.10 platform | 合格 | jsapi | |
| §4 一覧 | 合格 | jsapi（37 個と platform の他に名前が無い） | |
| §5 読み込みの順 | 直した | state・open | 撮影の起動は利用者の init.js を読まない。**違い**: `NEM_HOME` で置き場を分けた撮影は init.js を読む（撮影の道具が場面を作るため。固有の節） |
| §6 load-file・eval-expression | 直した | jsapi・jsapi2 | eval-expression は呼び方に依らず結果をエコーに出す・無いファイルの文言は解いたパス |
| §7.1 ai-presets.js | 合格 | jsapi2（ツール 24 個がある）・bundled（設定 2 つ・siri） | **未確認**: 組の system の本文（M-x ai を LLM まで走らせていない）・siri の実行 |
| §7.2 c-family.js | 合格 | bundled・modes | |
| §7.3 grep.js | 合格 | bundled・state（既定値が保存されない） | grep は走らせていない |
| §7.4 markdown.js | 合格 | bundled・state（プレビューの本文の色付け） | **未確認**: プレビューの頁の win の字の指定（`<head>` は確かめの出力に出ない）・実の窓の見え方 |
| §7.5 project-types.js | 合格 | bundled（問いの既定の文字。RET は押していない） | |
| §7.6 survival-card.js | 合格 | bundled | |
| §7.7 条件 | 合格 | 上の全部・registry | |
| §8 例 | 合格 | hanoi（例のファイルをそのまま）・bundled（conf-mode）・jsapi | |

同梱の 6 本と `external/nem.mac` は変えていない。

## files-state.md

| 節 | 状態 | 確かめ | 直したこと・残り・未確認 |
|---|---|---|---|
| §1.1 場所 | 直した | state（NEM_HOME・`%USERPROFILE%\.nem`・置き場の作成・撮影の起動） | §5 の行の「違い」を参照。0700 相当の ACL は未確認 |
| §1.2 中身と書き方 | 合格 | state（BOM なし・`/` を逃がさない・書けない時の文言は macros.json で） | 一時ファイルとの置き換えはコードだけ（K-DATA-4） |
| §1.3 起動の順と知らせ | 直した | state・open（引数のファイルは init.js の後） | 4 つの順で 1 回ずつ。読めない macros.json・compile-commands.json も出る。違い: 読めない custom.json も出す（上の §1.6） |
| §1.4 custom.json | 直した | state | options-modes §1.6 と同じ |
| §1.5 macros.json | 合格 | state・共通 12 | |
| §1.6 compile-commands.json | 未確認 | state（読めない時の知らせだけ） | compile を走らせて覚える・書くところは役 Z では走らせていない（偽の子の確かめは役 Y の features の監査を参照） |
| §1.7 history.json | 直した | state（100 件・順・savehist-mode nil・clear・名前の綴り） | 名前に無い `kbd-macro` などを `minibuffer` に（役 X と同じ直し）。伏せ字の入力が残らないことは未確認（鍵の入力は資格情報に触れるので走らせない） |
| §1.8 nem.sock | 合格 | open（開く・既定は読むだけ・remote-enabled nil） | `NEM_SOCKET` は未確認 |
| §1.9 外の状態 | 未確認 | | LLM の選択・鍵は AI の章。**気づき**: 提供元の既定が Mac と同じ `apple` で、Windows の最初の `M-x ai` は「未実装: apple のツールコール」になる（K-AI-5） |
| §2 旧い名前 | 対象外 | | nem.win は不要 |
| §3.1・§3.2 表現と判定 | 合格 | files・state（どちらでも読めない）・共通 09 | |
| §3.3 保存 | 直した | files | save-buffer {path}・write-file は保存の前にモードを決め直す・ファイルの無いバッファは変更が無くても保存先が要る |
| §3.4 開く | 直した | files・hooks・共通 10 | |
| §3.5 フック | 合格 | files・hooks・modes | |
| §3.6 文字コードのコマンド | 直した | files・共通 16 | describe／set のエコー・対話は `-dos`／`-unix` を割る・問いの文 |
| §4.1 開く要求 | 直した | open | 窓の中央に寄せることは未確認 |
| §4.2 起動のコマンド | 合格 | open（受け渡し・+行・旗・無いファイル・引数なし） | 画面の外の窓で。実の画面で前に出ることは未確認 |
| §4.3 nemac:// | 直した | open | 負の行は 1 行目。レジストリの登録は触れていない（K-OS-1） |
| §4.4 外部操作の口 | 合格 | open・共通 17 | |
| §5 インストール | 未確認 | | 取り込みと配置の役 T の持ち場 |

## 直した所の外で触ったファイル

- `next/build.ps1`: ヘッダーの依存が 0 件で古い .obj が残る不具合を見つけて直した（1 回目の直しはまっさらな configure を壊し、役 T が戻した。いまは別の役の 24def04 の形）
- `next/conformance.ps1`・`next/drive-check.ps1`・`next/src/app/main.cpp`: 台本 0 本・引数不足の確かめが普通の起動に落ちないようにした
- 機能の部品の小さな直し: `features/os/OpenRequest.cpp`・`features/compile/Compile.cpp`（読めない compile-commands.json の知らせ）・`features/customize/Customize.cpp`・`features/ai/AiCommands.cpp`・`features/edit/Macros.cpp`・`features/edit/Goto.cpp`
