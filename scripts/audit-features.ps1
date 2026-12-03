# 機能の章（external\nem.mac\docs\spec\features.md）の必須を、窓なしの自動の打鍵で確かめる（役 Y。結果は docs\spec-audit\features.md）。
#   powershell -File scripts\audit-features.ps1 [-Exe build\nem.exe] [-Only search*,help]
# compile・grep・shell-command は偽の子（nem\FakeProcess.h・台本の fake の行）で確かめる。本物のコマンドは 1 つも起こさない。
# 消す操作は確定させない（Dired の x は問いと誤りの文言まで）。ごみ箱には触れない。
# そういう台本には必ず fake の行があること（下で確かめる）。
param([string]$Exe = "", [string[]]$Only = @())
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "lib\only-filter.ps1")
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")   # drive の失敗（終了コード・[drive] FAIL・step-error）も失敗にする判定（#120・#122）
Initialize-NemOnly "audit-features" $Only $args   # "a,b"・"a","b"・-Only a b を全部読む。0 件・当たらない指定は終わりで失敗
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-audit-" + $PID)
New-Item -ItemType Directory -Force -Path $work, (Join-Path $work "dir\sub"), (Join-Path $work "proj\src"), (Join-Path $work "node") | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
$script:count = 0
$script:CaseNames = @{}
function Run-Case([string]$name, [string]$steps, [string[]]$expect, [string[]]$forbid = @(), [switch]$NoExpect) {
    if (-not (Test-NemWanted $name)) { return }
    Assert-DriveCaseDefinition -Name $name -Expect $expect -NoExpect:$NoExpect -Seen $script:CaseNames
    # 外のコマンドを起こしうる打鍵がある台本は、偽の子が入っていること（fake の行）
    if ($steps -match '(?m)(M-!|M-\||shell-command|compile|grep)' -and $steps -notmatch '(?m)^fake ') { throw "audit-features: $name に fake の行がありません" }
    $file = Join-Path $work "$name.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("{J}", $work.Replace("\", "/")).Replace("{W}", $work), $utf8)
    $global:LASTEXITCODE = 0
    $out = (& (Join-Path $PSScriptRoot "drive-check.ps1") -Script $file -Exe $Exe -WorkDir $work 6>&1 | Out-String -Width 4000)
    $script:count++
    $problems = @(Get-DriveCaseProblems -Out $out -Code $LASTEXITCODE -Expect $expect -Forbid $forbid -Work $work -NoExpect:$NoExpect)
    if ($problems.Count) {
        $script:failed++; Write-Host "FAIL $name"
        $problems | ForEach-Object { Write-Host "  $_" }
        Write-Host $out
    } else { Write-Host "PASS $name" }
}
try {
    [System.IO.File]::WriteAllText((Join-Path $work "dir\a.txt"), "a`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "dir\b10.txt"), "b`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "dir\b9.txt"), "b`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "proj\src\a.c"), "int a;`nint b;`nint c;`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "proj\Makefile"), "all:`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "proj\f.txt"), "TODO zero`nTODO one`nTODO two`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "node\package.json"), '{"scripts":{"test":"t"}}', $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "node\pnpm-lock.yaml"), "", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "node\x.js"), "", $utf8)

    # §1 Dired: 名前は 41 桁目・自然順・d の印・confirm の無い消しは誤り・問いの文言・.. の行は写せない・並べ替え
    Run-Case "dired" @"
sleep 1800
key C-x
key d
key C-a
key C-k
type {W}\dir
key RET
dump open
key d
dump flag
key x
dump ask
key C-g
key M-:
type try{nem.call("dired-do-flagged-delete")}catch(e){e.message}
key RET
dump noconfirm
key p
key u
key x
dump noflag
key s
dump by-date
key M-<
key n
key C
dump dotdot
"@ @("a.txt    <cursor 41>", "D -", "mb: Move to Trash a.txt? (yes or no) ", "echo: confirm: true で消す", "echo: (No deletions requested)", "(Dired by date)", "echo: 写すファイルの行で使います")

    # §2 compile（偽の子）: 見出し・色の列の除去・実在するファイルだけ・next-error・端の誤り・n と compilation の誤り・g・C-c C-k
    Run-Case "compile" @"
fake 1 ok building\r\nsrc/a.c:2:3: error: boom\r\n\e[31msrc/a.c:1: warning: red\e[0m\r\nnofile.c:3: error\r\ndone\r\n
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\src\a.c
key RET
key M-x
type recompile
key RET
dump none
key C-x
key ``
dump nobuf
key M-x
type compile
key RET
dump ask
key RET
sleep 800
dump compiled
key C-x
key ``
dump ne1
key M-g
key n
key M-g
key n
dump past
key C-x
key o
key M-<
key n
key n
key n
dump no-more
fake 0 ok all good\n
key g
sleep 800
dump again
fake 0 hold partial\n
key g
sleep 500
key C-c
key C-k
sleep 500
dump killed
"@ @("echo: まだ M-x compile を走らせていません", "echo: No compilation or grep buffer", "mb: Compile command: make", "Compilation exited abnormally with code 1 at ", "echo: Compilation exited abnormally（エラー・警告 2 件。C-x `` で次へ）", "echo: src/a.c:2:3: error: boom", "echo: Moved past last error", "echo: No more errors", "Compilation finished at ", "echo: Compilation finished", "Compilation interrupt at ", "echo: Compilation interrupted") @("[31m")

    # §3 grep（偽の子）: pattern の戻り値・件数は実在の行だけ・limit・0 件・失敗・時間切れ・対話は末尾に . を足す
    Run-Case "grep" @"
fake 0 ok f.txt:2:TODO one\r\nnoise line\r\nf.txt:3:TODO two\r\n
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\f.txt
key RET
key M-:
type nem.call("grep",{pattern:"TODO",limit:1}).split("\n").join("/")
key RET
dump limit
fake 1 ok
key M-:
type nem.call("grep",{pattern:"zzz"})
key RET
dump none
fake 2 ok bad regex\n
key M-:
type try{nem.call("grep",{pattern:"("})}catch(e){e.message}
key RET
dump fail
fake 1 timeout f.txt:2:TODO one\n
key M-:
type nem.call("grep",{pattern:"TODO"}).split("\n").join("/")
key RET
dump timeout
fake 0 ok f.txt:2:TODO one\n
key M-x
type grep
key RET
type TODO
key RET
sleep 800
dump run
"@ @("echo: f.txt:2:TODO one/…ほか 1 件/（2 件）", "echo: （見つかりません）", "Grep exited abnormally with code 2", "echo: grep が失敗しました（終了コード 2）: bad regex", "（時間切れ: 30 秒で止めました。途中までの結果。shell-command-timeout で延ばせます）", "Grep interrupted (timed out after 30 s)", "Grep started at ", "Grep finished with 1 match found at ", "echo: Grep: 1 件（C-x `` で次へ）", " TODO .]")

    # §4 shell-command（偽の子）: CP932 の読み・無出力・複数行のバッファ・時間切れ・insert・region の標準入力と replace・空・マーク無し
    Run-Case "shell" @"
fake 0 ok \x93\xfa\x96\x7b\x8c\xea\r\n
sleep 2000
key M-!
type c1
key RET
dump cp932
fake 0 ok
key M-!
type c2
key RET
dump silent
fake 0 timeout p1\np2\n
key M-!
type c3
key RET
dump timeout
key C-x
key 1
fake 0 ok INS\n
key C-u
key M-!
type c4
key RET
dump insert
key C-SPC
key C-n
fake 0 ok REPL\n
key C-u
key M-|
type c5
key RET
dump replace
key M-:
type try{nem.call("shell-command",{command:"  "})}catch(e){e.message}
key RET
dump empty
key C-x
key C-f
key C-a
key C-k
type {W}\new.txt
key RET
key M-:
type try{nem.call("shell-command-on-region",{command:"c6"})}catch(e){e.message}
key RET
dump nomark
"@ @("echo: 日本語", "echo: (Shell command succeeded with no output)", "*Shell Command Output*", "| p2", "echo: Shell command timed out（30 秒で止めました）", "| INS    <cursor 0>", "| REPL", "stdin=[INS", "echo: コマンドが空です", "echo: The mark is not set now, so there is no region")

    # §2 プロジェクトの種類（同梱の JS の関数）と、読めない・組の足りない利用者の正規表現で落ちないこと
    Run-Case "project" @"
fake 0 ok error here\n
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\node\x.js
key RET
key M-:
type JSON.stringify(nem.call("project-info"))
key RET
dump node
key M-:
type nem.call("set-option",{name:"compilation-error-regexp",value:"error"}); nem.call("compile",{command:"c1",directory:"{J}"}); 1
key RET
sleep 800
key C-x
key ``
dump no-groups
"@ @('"type":"node","command":"pnpm test"', "echo: Moved past last error")

    # §5 キーボードマクロ・§6 レジスタ・§7 dabbrev
    Run-Case "macro-register" @"
sleep 2000
key C-x
key e
dump none
key C-x
key (
key C-x
key (
dump already
key C-x
key (
type ab
key C-u
type 3
type c
key RET
key C-x
key )
key C-x
key e
type e
dump twice
key M-:
type JSON.stringify(nem.call("kbd-macro-contents"))
key RET
dump contents
key C-x
key r
key i
type q
dump noreg
type alpha alphabet
key RET
type al
key M-/
dump dab1
key M-/
dump dab2
key M-/
dump spent
"@ @("echo: No kbd macro has been defined", "echo: Already defining keyboard macro", "echo: (Type e to repeat macro)", '{"name":"self-insert-command","args":{"text":"ab"}},{"name":"self-insert-command","args":{"text":"c","count":3}},{"name":"newline","args":{}}', "echo: Register does not contain text", "| alphabet    <cursor 8>", "| alpha    <cursor 5>", "echo: No further dynamic expansion for ‘al’ found")

    # §8 query-replace・§9 isearch・§11 大小・§12 正規表現
    Run-Case "search" @"
sleep 2000
type aaaa foo fooo bar foo Foo
key M-<
key C-s
type a
type a
key C-s
dump overlap
key C-g
key C-s
type fo
type q
key C-g
dump trim
key C-g
key M->
key C-M-r
type o+
key C-M-r
key C-M-r
dump rxback
key C-g
key M-:
type try{nem.call("search-forward",{string:""})}catch(e){e.message}
key RET
dump empty
key M-:
type nem.setBufferText("*scratch*","abc abc abc abc\n"); nem.call("goto-char",{position:12}); nem.call("set-mark",{position:12}); nem.call("goto-char",{position:2}); nem.call("search-forward",{string:"abc",count:2}); JSON.stringify([nem.point(), nem.call("buffer-info").mark])
key RET
dump nomark
key M-:
type nem.setBufferText("*scratch*","x x x x\n"); nem.call("goto-char",{position:0}); [nem.call("query-replace",{from:"x",to:"y",answers:"yn"}), nem.point()].join("|")
key RET
dump qr-short
key M-<
key M-%
type x
key RET
type z
key RET
key y
key !
dump qr-all
key C-/
dump qr-undo
key C-x
key C-q
key M-%
dump qr-ro
"@ @("<cursor 4>    <isearch 2-4>", "echo: I-search: fo", "<cursor 20>    <isearch 20-21>", "echo: 検索する文字列が空です", "echo: [11,12]", "echo: 1|5", "| y z z z", "echo: Replaced 3 occurrences", "| y x x x", "echo: Buffer is read-only: *scratch*")

    # §13 fill・§14 コメント
    Run-Case "fill-comment" @"
sleep 2500
key M-:
type nem.setBufferText("*scratch*","1. aaa bbb ccc ddd\n   eee fff ggg hhh iii\n"); nem.call("set-option",{name:"fill-column",value:20,local:true}); nem.call("goto-char",{position:0})
key RET
key M-q
dump fill
key M-:
type nem.defineMajorMode({name:"blk-mode",syntax:{blockComment:["<!--","-->"]}}); nem.call("blk-mode"); nem.setBufferText("*scratch*","  one\n    two\n"); nem.call("goto-char",{position:0}); nem.call("comment-line",{count:2})
key RET
dump comment
key M-:
type nem.call("fundamental-mode"); try{nem.call("comment-dwim")}catch(e){e.message}
key RET
dump nocomment
"@ @("|    eee fff ggg hhh", "|    iii", "|   <!-- one -->", "|   <!--   two -->", "echo: このモードにはコメントの書き方がありません")

    # §15 ヘルプ・§16 Survival Card
    Run-Case "help" @"
sleep 2500
key <f1>
key c
key ESC
key x
dump brief-esc
key <f1>
key c
key C-x
key C-g
dump brief-quit
key <f1>
key k
key C-x
key C-f
dump key
key C-x
key 1
key M-:
type try{nem.call("where-is",{name:"nosuch"})}catch(e){e.message}
key RET
dump nosuch
key <f1>
key w
type find-file
key RET
dump whereis
key <f1>
key b
dump bindings
key C-x
key 1
key M-x
type describe-mode
key RET
dump mode
key C-x
key 1
key <f1>
key t
dump card
"@ @("echo: M-x runs the command execute-extended-command", "echo: Quit", "echo: C-x C-f runs the command find-file", "echo: nosuch は定義されていません", "echo: find-file is on C-x C-f", "| 全体:", "メジャーモード: ", "nem Survival Card", "C-x C-c                終了する") @("echo: メジャーモード: ")

    # §17 customize
    Run-Case "customize" @"
sleep 2500
key M-x
type customize-option
key RET
type fill-column
key RET
dump one
key RET
key C-a
key C-k
type 66
key RET
dump changed
key C-c
key C-c
dump saved
key r
dump reset
key n
dump last
key M-<
key RET
dump notitem
"@ @("*Customize Option: fill-column*", "fill-column: 66                               [変更（未保存）]", "[保存済み]", "fill-column: 70", "echo: 最後の項目です", "echo: 項目の行で使います")

    # §18 プレビュー（表示側があることにして写しを見る。窓は出ない）
    Run-Case "preview" @"
preview-windows
sleep 2500
key M-:
type try{nem.call("preview-buffer")}catch(e){e.message}
key RET
dump nomode
key C-x
key C-f
key C-a
key C-k
type {W}\p.md
key RET
type # Title
key C-c
key C-c
key p
sleep 400
dump open
key RET
type **bold**
sleep 700
dump follow
key C-x
key k
key RET
sleep 500
dump closed
"@ @("echo: このモードにはプレビューがありません: fundamental-mode", "preview: Preview: p.md serial=1", "<strong>bold</strong>") @()
    Run-Case "preview-nodisplay" @"
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\p2.md
key RET
key C-c
key C-c
key p
dump none
"@ @("echo: 未実装: preview-buffer（表示側が無い）")

    # §19 フレーム・§20 list-buffers
    Run-Case "frames-buffers" @"
sleep 2000
key C-x
key 5
key 0
dump sole
key C-x
key C-b
dump list
key C-x
key o
key RET
dump header
key g
dump relist
key q
key C-x
key 1
key C-x
key 5
key 2
key M-:
type JSON.stringify(nem.call("frame-list"))
key RET
dump framelist
key M-x
focus 1
dump focus
close
dump closed-one
key C-x
key C-f
key C-a
key C-k
type {W}\dirty.txt
key RET
type unsaved
close
dump ask
type no
key RET
key C-x
key C-c
type yes
key RET
"@ @("echo: Attempt to delete the sole visible or iconified frame", " MR Buffer                Size  File", " -- ------                ----  ----", " .  *scratch*                 0  ", "echo: この行にバッファはありません", '{"id":2,"buffer":"*scratch*","windows":1,"selected":true}', "echo: Quit", "mb: Modified buffers exist (dirty.txt); exit anyway? (yes or no) ", "##### [exit]") @("読み直せません")

    # 打ちかけのキーのエコー（C-x-・C-x 5-・C-u 3-）は echo には出るが *Messages* に残さない（Emacs の echo_keystrokes は nolog。#81）。
    # q で一覧を閉じた窓は、その窓に出ていたバッファ（*scratch*）へ戻り、表示していない最も古い *Messages* にはならない
    Run-Case "echo-not-logged" @"
sleep 2000
key C-x
key 5
dump prefix-echo
key C-g
key C-u
type 3
dump arg-echo
key C-g
key C-x
key C-b
key C-x
key o
key q
dump quit-list
key M-:
type JSON.stringify(nem.call("buffer-lines",{buffer:"*Messages*",start:0,count:50}))
key RET
dump log
"@ @("echo: C-x 5-", "echo: C-u 3-", "Quit") @('"C-x-"', '"C-x 5-"', '"C-u-"', '"C-u 3-"')

    # §21 部分編集
    Run-Case "partial" @"
sleep 2000
key M-:
type nem.call("create-file",{path:"cf.txt",text:"a\nb\n"})
key RET
dump create
key M-:
type nem.call("apply-patch",{patch:"@@ -1,2 +1,2 @@\n a\n-b\n+c\n"})
key RET
dump patch
key C-/
dump undo
key M-:
type try{nem.call("buffer-lines",{buffer:"nope"})}catch(e){e.message}
key RET
dump nobuf
"@ @("echo: ok: 3 行を {W}\cf.txt に保存", "echo: ok: 1 行目: -2 +2（全 3 行）", "| b", "echo: No such buffer: nope")
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- $script:count 本 / 失敗 $script:failed"
if (-not (Complete-NemOnly "場面")) { exit 1 }   # 実行した場面が 0 件・当たらない指定は偽の合格にしない
exit ([int]($script:failed -gt 0))
