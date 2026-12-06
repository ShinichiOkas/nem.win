# 作り直し（rewrite）の役への共通の指示（2026-12-01）

## 合言葉（絶対）

> **【Done is better than perfect】**
> 1. **まず動くものを渡せ。** 僕を待たせるな。
> 2. **大きいものから全部作れ。** 磨くのは後。
> 3. **気になる点は票にして先へ進め。** 止まるな。
> 4. **仕様どおり、Mac と同じに。**
>
> → **いま僕が起動できるものは何か。この10分でそれは良くなったか。**

## 利用者の指示（原文）

> 一個を完璧にするよりまず全仕様をさっさと作り終わってくれないか？一日無駄にしたんだぞ

> Done is better than perfect

## 進め方（全部の役が守る）

- **全仕様の正常系を、広く、先に作る。** 1 つを完璧にしない。準正常系・性能・細かい確認は後。
- **関門を作らない。作るのを止めない。** 通らないものは `docs/known-issues.md` に 1 行足して、先へ進む。調べ込まない。止めて報告するのは、作り全体が成り立たないと分かった場合だけ。
- 中身が間に合わないコマンドも登録し、「未実装: 名前」と答えさせる。落とさない・黙らない。registry.json の全コマンドが M-x に出る状態を早く作る。
- 確かめは最小: ビルドが通る・起動する・正常系を 1 回。試験の数を増やさない。今日の nem-selftest は物差しにしない。
- 出発点は仕様の章（`docs/spec/`。版は 083963f。README の「変更の記録」の「nem.win が追うこと」を含む）。見え方と振る舞いの補いは `docs/mac-behavior.md`（古い版 abb8b0b から読んだもの。食い違えば仕様が正）。
- 同梱の JS 6 本は 1 バイトも変えない。
- 作りは `docs/architecture-win.md` に従う。コアと JS の分担は nem.mac の AD-1〜AD-6。技術の選択は変えない（C++20・Win32・DirectWrite/D2D・CMake＋MSVC・WebView2 の V8・外部依存なし）。
- 残すと決めた部品は main の `src/` から載せ替える（書き直さない）: Command 登録簿・Keymap・Options・Modes・Hooks・Coding/FileIO/Persist・Dired/Compile/Grep・Terminal のキー・RemoteServer・nem-mcp・LLM/Secrets。確かめていない部品で疑わしければ書き直してよい。

## 区切り

- **第 1 の区切り 01:30: 利用者が起動して使える骨格。** 窓・文字の入力（日本語を含む）・移動と削除・ミニバッファ・C-x C-f・C-x C-s・C-x C-c・M-x（全コマンドが出る）・同梱の JS 6 本の読み込み・モードと色付けの最小。置き先は `out\next\`（`nem-next.exe` と資源）。
- **第 2 の区切り 04:30: 全章の正常系を広げる。** 時刻になったら、終わっていなくても止まって報告する。
- 締め切りを過ぎそうな物は削って、動くものを期限に出す。

## 持ち場と境目

- 境目は `next/include/nem/`。勝手に意味を変えない。足りなくて足すのはよい（足したら、すぐ push して報告に書く）。壊す変更は先に知らせる。
- 持ち場の外のファイルは直さない。例外は、ビルドを通すための小さな直し（報告に書く）。
- `next/CMakeLists.txt` は、自分の部品の行だけ足す。

## git

- 作業ツリーで `git fetch origin` → `git switch -c next-<役> origin/rewrite` → `git submodule update --init --recursive`。
- **20〜30 分ごとに、ビルドが通る状態で** commit し、`git pull --rebase origin rewrite` → `git push origin HEAD:rewrite`。main には push しない。壊れた状態を push しない。
- コミット文の末尾に `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`。

## 作業ツリーを分ける（作る・共有物を渡す・片付ける。2026-12-07）

- 役が作業ツリーを分けるときは **`scripts\worktree.ps1` だけ**を使う: `-New <名前>`（`<本体の親>\_wt\<名前>` に枝つきで作り、submodule を本体の物の参照で取り、`external\webview2-sdk` を junction で本体から渡す）／`-Remove <名前>`（junction を先に外してから木を消し、`git worktree prune` で登録も消す。`-DeleteBranch` で統合済みの枝も消す）／`-List`。
- **素の `git worktree remove --force`・`Remove-Item -Recurse`（Windows PowerShell 5.1）・`rd /s` を、junction を含む木に撃たない。** Git for Windows 2.52 の `git worktree remove --force` は junction をたどってリンク先の中身まで消す（実測。作業ツリーの junction で渡した本体の `external\webview2-sdk` が空になり、次のビルドが JS の動かない stub になった事故の原因）。木を消す他の場面は `scripts\lib\remove-nem-tree.ps1` の `Remove-NemTree`。
- 試験: `tests\worktree\run.ps1`（隔離した一時フォルダで、作る→junction→片付けても本体の共有物・リンク先の実体が残る。5.1 と 7 の両方。regress が走らせる）。
## ビルド

- 作業の PC の空きメモリは約 11 GB。ビルドは名前付きミューテックス `Global\nem-win-build` を取ってから走らせ、終わったら放す。並列数は 12 まで。
- スクリプトは PowerShell。

## 利用者の PC を守る（破らない）

- 利用者の入れた nem（`%USERPROFILE%\.local\bin\nem.exe`）と起動中のプロセスに触れない。置き換えない。
- nem-next・nem.exe・selftest・撮影などを動かすときは、`NEM_HOME`・`USERPROFILE`・`LOCALAPPDATA` を自分の一時フォルダに向け、`NEM_NO_SHELL_REGISTER=1`・`NEM_NO_CLIPBOARD=1` を立てる。`NEM_SELFTEST_LIVE_LLM` は立てない。クラウドや有料の LLM を呼ばない。
- `SendInput`・`SendKeys`・`keybd_event`・`SetCursorPos`・`mouse_event` を使わない。試験の窓は前面もキー入力も奪わない。IME の設定を変えない。
- 壊れた exe や偽の exe を実行しない。利用者のファイル・資格情報・クリップボード・レジストリに書かない。

## AD-1・AD-2 の適合の確認（絶対・2026-12-03 利用者「全部の実装を基本思想（AD-1）に従ったものに直せ。またか？また基本ルールを無視して作って丸ごとやり直すのか？」）

操作を追加・変更する役は、**作る前に** `external\nem.mac\docs\architecture.md` の AD-1・AD-2・AD-5 と、`external\nem.mac\docs\design-principles.md`（大原則と判定の質問）と、`docs\spec\ad1-commands.md`（共通仕様。§2 の基準・§5 の共通の枠・§5.5 のキー割り当ての宣言）と、`docs\spec-ad1-commands-impl-win.md`（実装メモ。現状の全数・段ごとの対象ファイル）を読む。基本は「**操作はすべて登録簿の名前付きコマンド。キーは keymaps の割り当てにすぎない。キー・メニュー・マウス・JS・MCP・AI のツール・OS の事象はコマンドを名前で呼ぶだけ**」。**キーの割り当て（キー名とコマンド名の表）はコアのソースに書かず、built-in の JS の宣言（`resources\scripts\bindings.js`）に書く**。

- キー名のリテラルを比べて操作を行わない（`k == L"C-x"`）。キーを直接受ける入口（`KeyReader` の派生・`onKey`）を新しく作らない。コマンドから `handleKey` を呼ばない。窓・OS の層からバッファを直に変えない。コアのソースにキー名とコマンド名の表（`{L"C-x C-s", L"save-buffer"}`）を書かない
- 読み取りの状態が要るときは、**専用のキーマップを持つ状態**（共通仕様 §5.1）にし、キーは Emacs と同名のコマンドへ割り当てる（Emacs の対応する map・コマンド名を一次資料で確かめて依頼文・報告に書く）。見える動きは Emacs の慣習に合わせ、内部の構造（コマンドとキーマップ）は大原則に従う
- 追加・変更した操作ごとに、コマンド名・`remote`・`rec`・`int`・引数・戻り値・doc・キーマップの割り当て（`bindings.js`）を揃える

**報告に必ず次を書く**（無い報告は差し戻す）: ① 追加・変更した操作のコマンド名と、割り当てたキーマップ・キー ② キー名の直接比較・キーの入口・`handleKey`・キーの表の新規が 0 であること ③ `pwsh scripts\ad1-check.ps1 -Exe <exe>` が通ること（基線に無い違反が 0。是正で基線を減らしたなら `-Update` で基線を更新した commit を含める。新しい違反を基線へ入れるときは `-Reason` に誰がどう直すか・どの段か）。検査の規則を足したときは `tests\ad1-check\run.ps1` に変異試験も足す。通らないなら直してから報告する。

## 終わるとき

- 自分が起こしたシェル・コマンド・プロセスを全部終わらせてから報告する。標準入力を待つコマンドを撃たない。
- 報告は短く: 起動して何ができるか・できないか、push した commit、足した境目、残り。
