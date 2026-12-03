# 外部コマンド・端末・JS・プレビューの決定済み項目（追跡表 S-11・S-16・S-58）を、窓なしの自動の打鍵で確かめる。
#   powershell -File scripts\external-test.ps1 [-Exe build\nem.exe]
# compile・grep・shell-command は偽の子（台本の fake の行）で確かめる。本物のコマンド・利用者のシェル・実 API は 1 つも起こさない
# （fake の行がある台本は全部の子が偽になる）。隔離した NEM_HOME・一時ディレクトリで走る（scripts\drive-check.ps1）。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("xt-" + $PID)
New-Item -ItemType Directory -Force -Path $work, (Join-Path $work "proj\src") | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
# {W} = 一時ディレクトリ、{WW} = バックスラッシュを 2 つにした写し（fake の出力は \ を \\ と書く）
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")   # drive の失敗（終了コード・[drive] FAIL・step-error）も失敗にする判定（#120）
$script:CaseNames = @{}
function Run-Case([string]$name, [string]$steps, [string[]]$expect, [string[]]$forbid = @(), [switch]$NoExpect) {
    Assert-DriveCaseDefinition -Name $name -Expect $expect -NoExpect:$NoExpect -Seen $script:CaseNames
    if ($steps -match '(?m)(M-!|M-\||shell-command|compile|grep)' -and $steps -notmatch '(?m)^fake ') { throw "external-test: $name に fake の行がありません" }
    $file = Join-Path $work "$name.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("{WW}", $work.Replace("\", "\\")).Replace("{W}", $work), $utf8)
    $global:LASTEXITCODE = 0
    $out = (& (Join-Path $PSScriptRoot "drive-check.ps1") -Script $file -Exe $Exe -WorkDir $work 6>&1 | Out-String -Width 4000)
    $problems = Get-DriveCaseProblems -Out $out -Code $LASTEXITCODE -Expect $expect -Forbid $forbid -Work $work -NoExpect:$NoExpect
    if ($problems.Count) {
        $script:failed++; Write-Host "FAIL $name"
        $problems | ForEach-Object { Write-Host "  $_" }
        Write-Host $out
    } else { Write-Host "PASS $name" }
}
try {
    [System.IO.File]::WriteAllText((Join-Path $work "proj\src\a.c"), "int a;`nint b;`nint c;`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "proj\Makefile"), "all:`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "proj\f.txt"), "TODO zero`nTODO one`nTODO two`n", $utf8)
    $note = "nosuchtool-xyz が見つかりません（PATH）。M-x customize-external-tools"

    # S-16（G-08）: 標準の文言は変えず、原因の案内は別の行（エコーは改行つき・バッファは終わりの行の続きの行）
    Run-Case "grep-notes" @"
fake 1 ok
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\f.txt
key RET
key M-x
type grep
key RET
key C-a
key C-k
type nosuchtool-xyz -n TODO .
key RET
sleep 800
dump missing
fake 2 ok bad regex\n
key M-x
type grep
key RET
key C-a
key C-k
type git grep -n ( .
key RET
sleep 800
dump failed
fake 0 ok f.txt:2:TODO one\n
key M-x
type grep
key RET
type TODO
key RET
sleep 800
dump hit
fake 1 ok
key M-:
type nem.setOption("grep-command","nosuchtool-xyz -n"); try{nem.call("grep",{pattern:"x"})}catch(e){e.message}
key RET
dump pmissing
fake 2 ok bad regex\n
key M-:
type try{nem.call("grep",{pattern:"("})}catch(e){e.message}
key RET
dump pfailed
"@ @("echo: Grep: 見つかりません`r`n$note", "Grep exited abnormally with code 1 at ", "echo: Grep: 見つかりません`r`n終了コード 2: bad regex。M-x customize-external-tools", "Grep exited abnormally with code 2 at ", "echo: Grep: 1 件（C-x `` で次へ）", "echo: grep が失敗しました（終了コード 1）: $note", "echo: grep が失敗しました（終了コード 2）: bad regex`r`nM-x customize-external-tools") @("echo: Grep: 失敗しました", "echo: grep が失敗しました: ")

    # S-29: pattern つきの grep は、JS（nem.call）・call-command から呼ぶと同期の戻り（主ループを回しながら待つ）。時間切れ・C-g での取り消し・待つ間の入れ子（再入）。
    # 外の口・M-x ai のツールの非同期の待ち（保留・同時 2 本・C-g）は tests\remote\grep-async-check.ps1（本物の口）で確かめる
    Run-Case "grep-pattern-timeout" @"
fake 0 hold f.txt:2:TODO one\n
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\f.txt
key RET
key M-:
type nem.setOption("shell-command-timeout",1); nem.call("grep",{pattern:"TODO"})
key RET
sleep 2500
dump timeout
"@ @("時間切れ: 1 秒で止めました。途中までの結果。shell-command-timeout で延ばせます", "f.txt:2:TODO one", "Grep interrupted (timed out after 1 s)") @()

    Run-Case "grep-pattern-quit" @"
fake 0 hold f.txt:2:TODO one\n
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\f.txt
key RET
key M-:
type try{nem.call("grep",{pattern:"TODO"})}catch(e){e.message}
key RET
keynow C-g
sleep 1500
dump quit
"@ @("echo: grep: 取り消されました", "Grep interrupted") @("時間切れ", "Grep interrupted (timed out")

    # 待つあいだに JS のタイマーが同じ grep をもう一度呼ぶ（入れ子）。外側・内側とも独立に終わる
    Run-Case "grep-pattern-reentrant" @"
fake 0 hold f.txt:2:TODO one\n
fake 0 hold f.txt:2:TODO one\n
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\f.txt
key RET
key M-:
type nem.setOption("shell-command-timeout",1); var r2 = "none"; nem.setTimeout(function () { r2 = nem.call("grep", {pattern: "INNER"}); }, 100); nem.call("call-command", {name: "grep", args: {pattern: "OUTER"}}).length + "|" + typeof r2
key RET
sleep 4000
dump reentrant
"@ @("|string") @("echo: JS error")

    Run-Case "compile-shell-notes" @"
fake 1 ok
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\Makefile
key RET
key M-x
type compile
key RET
key C-a
key C-k
type nosuchtool-xyz build
key RET
sleep 800
dump compile
fake 1 ok
key M-!
type nosuchtool-xyz
key RET
dump shell
fake 1 ok boom\n
key M-!
type nosuchtool-xyz
key RET
dump shellout
"@ @("echo: Compilation exited abnormally`r`n$note", "Compilation exited abnormally with code 1 at ", "echo: (Shell command failed with code 1) and no output`r`n$note", "echo: boom  (Shell command failed with code 1)`r`n$note") @("echo: Compilation exited abnormally: ")

    # S-11（W-12）: 場所の行の正規表現を、ボリューム名と MSVC の形にも広げた（群の番号は同じ）。n で 3 つの形を順に飛ぶ
    Run-Case "error-forms" @"
fake 1 ok {WW}\\proj\\src\\a.c:2:3: error: abs\r\nsrc\\a.c(3,1): error C2065: msvc\r\nsrc\\a.c(1): warning C4: nocol\r\nx = f(1) + 2\r\nnofile.c(9): nope\r\n
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\proj\Makefile
key RET
key M-x
type compile
key RET
sleep 800
key RET
sleep 800
dump compiled
key C-x
key ``
dump e1
key C-x
key o
key C-x
key ``
dump e2
key C-x
key o
key C-x
key ``
dump e3
"@ @("echo: Compilation exited abnormally（エラー・警告 3 件。C-x `` で次へ）", "echo: {W}\proj\src\a.c:2:3: error: abs", "echo: src\a.c(3,1): error C2065: msvc", "echo: src\a.c(1): warning C4: nocol") @()

    # S-14（W-18）: 提供元の名前 local-os は apple（端末内モデル）の別名。引数にも設定にも書ける（選ぶ前の既定の apple と同じ扱い）。偽の提供元・本物の API は使わない
    Run-Case "provider-alias" @"
sleep 2500
key M-:
type nem.call("llm-select-provider",{provider:"local-os"})
key RET
dump select
key M-:
type try{nem.call("ai",{task:"x",provider:"local-os"})}catch(e){e.message}
key RET
dump ai
key M-:
type try{nem.call("ai",{task:"x",provider:"nosuch-os"})}catch(e){e.message}
key RET
dump unknown
"@ @("echo: Siri", "echo: 未実装: apple のツールコール", "echo: 提供元が読めません: nosuch-os") @("提供元が読めません: local-os")
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
if ($script:failed) { Write-Host "--- 失敗 $($script:failed)"; exit 1 }
Write-Host "--- external-test: 全部合格"
