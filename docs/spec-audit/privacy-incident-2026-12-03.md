# 個人・PC の情報が公開リポジトリの履歴に入った件（2026-12-03）

この文書に実値（名前・メールアドレス・道）は書かない。種類と場所（commit・ファイル）だけを書く。

## 何が起きたか

公開リポジトリに、役が `bc83a59` を push した。`tests/iface-diff/fixtures-D/drive-help-output-versions.json` に、この PC の Windows のユーザー名と、`AppData\Local\Temp` を含む利用者フォルダの道が入っていた。`69d7e3a` で現在のファイルからは除いた（`Hide-DLocal`。記録を保存する前に道を汎用の名前に直す処理）。履歴には残っている。

再発防止（commit `890329d`・`534d7b6`）:

- `scripts/privacy-check.ps1`: 追跡中の全テキストファイル（`external/` を除く）と staged の差分を走査する。実行時に取ったユーザー名・コンピューター名・ホームの名前、`C:\Users\<名前>\`・`/Users/<名前>/`（TEMP の道を含む）、個人のメールの形を検出して失敗にする。出力は種類と場所だけで、値は出さない。許可は `scripts/privacy-allow.txt`（理由つき。実行時の値は許可できない）
- `scripts/hooks/pre-commit`: staged に候補があるときだけ `-Staged` で走らせる（候補が無い commit では PowerShell を起こさない）
- `scripts/regress.ps1`: 先頭の近くで全体の検査とその試験（`tests/privacy-check/run.ps1`）を走らせる
- `scripts/iface/_dfam.ps1` の `Hide-DLocal`: 斜線の形・JSON の 2 重の逆斜線・`C:\Users\<名前>\` の網・この PC のユーザー名と PC 名も汎用の名前にする。実機の記録を保存する経路のうち、公開リポジトリのフィクスチャになるもの（D 種類）はすべてこれを通る。そのほかの実機の記録（`out\`・`build\`。`.gitignore` 済み）は公開されない

## 履歴に残る範囲（種類だけ）

`origin/main` の 1063 commit を走査した。

| commit | 場所 | 種類 |
|---|---|---|
| `bc83a59` | `tests/iface-diff/fixtures-D/drive-help-output-versions.json` | この PC の Windows のユーザー名（4 行）と、そのユーザー名を含む `C:\Users\<名前>\` の形の道（4 行） |
| `bc83a59` | `tests/iface-diff/fixtures-D/drive-help-output.out`・`docs/spec-audit/iface-diff-D-2026-12-03.md`・`docs/spec-audit/iface-diff-2026-12-03.md` | プロジェクトの作業場所の絶対パスだけ（個人名を含まない） |
| `0e5f301` | `.pair-agent/current/a05ef836-S001.json`（今回 `<repo>` に直した） | 別の作業場所の利用者フォルダの道（数字だけの名前）1 行 |
| `d34f7e3`・`0b42df7`・`dc12e8d`（最初期の 3 commit） | commit のメタデータ（author・committer） | GitHub のアカウント名ではない名前と、勤務先の企業ドメインのメールアドレス |

ほかに検出した `6c70f2c`（試験の偽のメール `t@example.invalid`）と `d5ecbfe`（OSC 7 の試験の偽の利用者名 `u`）は架空の値で、問題ではない。API キー・パスワード・トークンの類いは検出していない（この走査の対象外のため、別に確かめる価値はある）。

## 影響

- ユーザー名・PC の利用者フォルダの道は、資格情報ではない。攻撃に直結しないが、公開された個人情報（実名・勤務先の特定・PC の特定）の材料になる
- 勤務先のメールアドレスと名前が最初期の 3 commit のメタデータに残っているのは、ファイルの検査では見つからない種類。`git log` と GitHub の commit 画面に出る
- 既に誰かが clone・fork していれば、履歴を書き換えても完全には消えない

## 推奨（判断は利用者のもの）

履歴の書き換え（force push）は、役は行わない。他の多数の役が main の上に push しており、壊れるため。

1. **GitHub のサポートへ、キャッシュされた画面の削除と到達不能な commit の削除を依頼する**（書き換えたあとに必要。書き換えなしでも、問題の commit を指す URL のキャッシュは依頼できる）。依頼には commit のハッシュ（上の表）を使う
2. **履歴の書き換えをするなら**（利用者が決めたとき）: `git filter-repo` で ① 上の 3 ファイル（`drive-help-output-versions.json` など）の該当行を汎用の名前に置換（`--replace-text`）② 最初期の 3 commit の author・committer を `--mailmap` で公開用の名前とアドレスに直す ③ 全員（役・作業ツリー）の作業を止めて main を force push ④ 全ての作業ツリー・clone を取り直す。その前に、書き換えの影響を受ける open の issue・参照している commit のハッシュ（docs・issue・commit メッセージ中の `bc83a59` などの引用）を洗い出す
3. **勤務先のメールアドレスについては**、書き換えない場合でも、今後の commit には公開用のアドレス（GitHub の noreply）を使っていることを確かめる（`git config user.email`）
4. 再発防止は上のとおり機械で入っている。許可の一覧に個人情報を足さない

GitHub issue は立てない（公開されるため）。
