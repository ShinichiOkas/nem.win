# regress の Run-Case の判定（scripts\lib\drive-judge.ps1）と、nem --drive が知らない行を黙って無視しないこと（src\app\Drive.cpp の step-error）の試験（#120）。regress.ps1 から呼ばれる。
#   pwsh -File tests\run-case\run.ps1 [-Exe build\nem.exe]
# 1. 判定の部品を、作った出力で: 期待の文字列だけが出ていても、drive の失敗・終了コード・step-error・key-error があれば失敗。期待が空・同名の二重定義は定義の誤り
# 2. 本物の nem --drive で: 綴りの誤り・インデントのある行・引数の誤りが "##### step-error" になり、判定が失敗にする。正しい台本は通る
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
. (Join-Path $root "scripts\lib\drive-judge.ps1")
$fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Detail = "") { if ($Ok) { Write-Host "PASS $Name" } else { $script:fail++; Write-Host "FAIL $Name $Detail" } }
$goodOut = "[drive] exit=0`n[drive] NEM_HOME に残った物: なし`n##### dump a`nhello`nbeeps: 0`n"

# ---- 1. 判定の部品
$p = Get-DriveCaseProblems -Out $goodOut -Code 0 -Expect @("hello")
Check "（対照）期待が出ていて drive が正常なら合格" ($p.Count -eq 0) ($p -join " / ")
$pw = @(Get-DriveCaseProblems -Out $goodOut -Code 0 -NoExpect)
Check "（対照）@() で受けても、問題 0 件は Count 0（配列を包んで 1 件に見せない。Test-Sections の受け方）" ($pw.Count -eq 0) "Count=$($pw.Count)"
$p = Get-DriveCaseProblems -Out ("[drive] FAIL: timeout`nhello`n") -Code 1 -Expect @("hello")
Check "変異: [drive] FAIL: timeout と exit 1 は、期待の文字列が出ていても失敗" ($p.Count -ge 2) ($p -join " / ")
$p = Get-DriveCaseProblems -Out ("[drive] exit=3`n##### dump a`nhello`n") -Code 0 -Expect @("hello")
Check "変異: nem --drive の終了コードが 0 でなければ失敗" (@($p | Where-Object { $_ -match "終了コードが 3" }).Count -eq 1) ($p -join " / ")
$p = Get-DriveCaseProblems -Out ("##### dump a`nhello`n") -Code 0 -Expect @("hello")
Check "変異: [drive] exit= の行が無ければ失敗（結果を残さず終わった）" (@($p | Where-Object { $_ -match "exit= の行が無い" }).Count -eq 1) ($p -join " / ")
$p = Get-DriveCaseProblems -Out ($goodOut + "##### step-error`n知らない行: keyy C-x`n") -Code 0 -Expect @("hello")
Check "変異: ##### step-error（知らない行）があれば失敗" (@($p | Where-Object { $_ -match "step-error: 知らない行: keyy" }).Count -eq 1) ($p -join " / ")
$p = Get-DriveCaseProblems -Out ($goodOut + "##### key-error`n未知のキー名: C-xy`n") -Code 0 -Expect @("hello")
Check "変異: ##### key-error（読めないキー）があれば失敗" (@($p | Where-Object { $_ -match "key-error" }).Count -eq 1) ($p -join " / ")
$p = Get-DriveCaseProblems -Out $goodOut -Code 0 -Expect @("nothing")
Check "変異: 期待の文字列が無ければ失敗" (@($p | Where-Object { $_ -match "無い: nothing" }).Count -eq 1) ($p -join " / ")
$p = Get-DriveCaseProblems -Out $goodOut -Code 0 -Expect @("hello") -Forbid @("hello")
Check "変異: あってはならない文字列が出ていれば失敗" (@($p | Where-Object { $_ -match "あってはならない" }).Count -eq 1) ($p -join " / ")
$p = Get-DriveCaseProblems -Out $goodOut -Code 1 -Expect @("hello")
Check "変異: drive-check の終了コード 1 は失敗" (@($p | Where-Object { $_ -match "drive-check の終了コードが 1" }).Count -eq 1) ($p -join " / ")
$threw = $false; try { Assert-DriveCaseDefinition -Name "x" -Expect @() -Seen @{} } catch { $threw = $true }
Check "変異: 期待が空の場面は定義の誤り（例外）" $threw
$threw = $false; try { Assert-DriveCaseDefinition -Name "x" -Expect @("") -Seen @{} } catch { $threw = $true }
Check "変異: 期待が空文字だけの場面も定義の誤り（例外）" $threw
$threw = $false; try { Assert-DriveCaseDefinition -Name "x" -Expect @() -NoExpect -Seen @{} } catch { $threw = $true }
Check "-NoExpect で明示した空は許す" (-not $threw)
$seen = @{}; Assert-DriveCaseDefinition -Name "dup" -Expect @("a") -Seen $seen
$threw = $false; try { Assert-DriveCaseDefinition -Name "dup" -Expect @("a") -Seen $seen } catch { $threw = $true }
Check "変異: 同名の二重定義は定義の誤り（例外）" $threw

# ---- 1b. 直に nem --drive を起こす入口の判定（Get-DriveRawProblems。終了コード・step-error・key-error。#122）
$raw = @(Get-DriveRawProblems -Out "##### dump a`nhello`n" -Code 0)
Check "（対照）raw: 正常な出力・終了コード 0 は問題 0 件（@() で受けて Count 0）" ($raw.Count -eq 0) ($raw -join " / ")
$raw = @(Get-DriveRawProblems -Out "##### dump a`nhello`n" -Code 3)
Check "変異: raw: 終了コードが 0 でなければ失敗" (@($raw | Where-Object { $_ -match "終了コードが 3" }).Count -eq 1) ($raw -join " / ")
$raw = @(Get-DriveRawProblems -Out "##### dump a`nhello`n" -Code $null)
Check "変異: raw: 終了コードが取れない（終わっていない）は失敗" (@($raw | Where-Object { $_ -match "取れない" }).Count -eq 1) ($raw -join " / ")
$raw = @(Get-DriveRawProblems -Out "hello`n##### step-error`n知らない行: keyy`n" -Code 0)
Check "変異: raw: ##### step-error は期待の文字列が出ていても失敗" (@($raw | Where-Object { $_ -match "step-error: 知らない行: keyy" }).Count -eq 1) ($raw -join " / ")
$raw = @(Get-DriveRawProblems -Out "hello`n##### key-error`nC-xy`n" -Code 0)
Check "変異: raw: ##### key-error は失敗" (@($raw | Where-Object { $_ -match "key-error" }).Count -eq 1) ($raw -join " / ")
$raw = @(Get-DriveRawProblems -Out "hello`n##### key-error`nC-xy`n" -Code 0 -NoKeyError)
Check "-NoKeyError は意図して確かめる key-error だけを許す" ($raw.Count -eq 0) ($raw -join " / ")
$raw = @(Get-DriveRawProblems -Out "hello`n##### step-error`nx`n" -Code 0 -NoKeyError)
Check "変異: -NoKeyError でも step-error は失敗" ($raw.Count -eq 1) ($raw -join " / ")

# ---- 1c. drive を使う入口は、全部が判定の部品を使うこと（#122。自前の Check だけで drive の失敗を取りこぼさない）
# 使う = drive-judge.ps1 を dot-source している。drive を使う = drive-check.ps1 を呼ぶ・"--drive" を渡す。次の物は判定の対象でない: run-case・regress-exe・regress-orphans・run-mcp-cli-open は
# "--drive" の文字を試験の材料として持つだけ。scripts/iface/_live.ps1 は nem-mcp・nem の標準入出力のハーネス（出力の読みは呼び側）、scripts/webview-profile.ps1 は WebView2 のプロファイルの温め
# （成功の定義は自分で持ち、3 回まで回す）。docs\ の古い監査の道具は regress の EXCLUDE の表で扱う
$driveUsers = @(& git -C $root ls-files scripts tests 2>$null | Where-Object { $_ -match '\.ps1$' } | Where-Object { $_ -notin @("scripts/drive-check.ps1", "scripts/lib/drive-judge.ps1", "tests/run-case/run.ps1", "tests/regress-exe/run.ps1", "tests/regress-orphans/run.ps1", "tests/iface-diff/run-mcp-cli-open.ps1", "scripts/iface/_live.ps1", "scripts/webview-profile.ps1") })
$missingJudge = @()
foreach ($f in $driveUsers) {
    $txt = [System.IO.File]::ReadAllText((Join-Path $root $f))
    $usesDrive = ($txt -match 'drive-check\.ps1"') -or ($txt -match '"--drive"')
    if ($usesDrive -and $txt -notmatch 'drive-judge\.ps1') { $missingJudge += $f }
}
Check "drive を使う入口は全部 drive-judge.ps1 を使う（未使用: $($missingJudge -join ', ')）" ($missingJudge.Count -eq 0) ($missingJudge -join " / ")
# Run-Case を持つ入口は、Run-Case の中で Get-DriveCaseProblems と Assert-DriveCaseDefinition を呼ぶ
$runCaseFiles = @(& git -C $root ls-files scripts tests 2>$null | Where-Object { $_ -match '\.ps1$' } | Where-Object { [System.IO.File]::ReadAllText((Join-Path $root $_)) -match '(?m)^function Run-Case\b' })
$badRunCase = @()
foreach ($f in $runCaseFiles) {
    $tk = $null; $er = $null
    $ast = [System.Management.Automation.Language.Parser]::ParseFile((Join-Path $root $f), [ref]$tk, [ref]$er)
    $fn = $ast.Find({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq "Run-Case" }, $true)
    $body = $fn.Body.Extent.Text
    if ($body -notmatch 'Get-DriveCaseProblems' -or $body -notmatch 'Assert-DriveCaseDefinition') { $badRunCase += $f }
}
Check "Run-Case を持つ入口（$($runCaseFiles.Count) 本）は全部 Get-DriveCaseProblems と Assert-DriveCaseDefinition を使う（未使用: $($badRunCase -join ', ')）" ($runCaseFiles.Count -ge 3 -and $badRunCase.Count -eq 0) ($badRunCase -join " / ")

# ---- 1d. audit-features.ps1: drive-check を [drive] FAIL・step-error・exit 1 を出す偽物に替えても PASS にならない（#122 の再現。出力にはスクリプト自身の全文＝期待の文字列を全部含める）
$ftmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-run-case-fake-" + $PID)
try {
    $fs = Join-Path $ftmp "scripts"
    New-Item -ItemType Directory -Force -Path (Join-Path $fs "lib") | Out-Null
    Copy-Item -LiteralPath (Join-Path $root "scripts\audit-features.ps1") -Destination $fs
    Copy-Item -Path (Join-Path $root "scripts\lib\*") -Destination (Join-Path $fs "lib") -Recurse
    $src = (Join-Path $fs "audit-features.ps1")
    foreach ($mode in "ok", "fail") {
        $fake = '# 偽の drive-check（試験用）
param([string]$Script, [string]$Exe, [string]$WorkDir)
Get-Content -Raw -LiteralPath "' + $src + '"
' + $(if ($mode -eq "fail") { 'Write-Host "[drive] FAIL: timeout"
Write-Host "##### step-error"
Write-Host "知らない行: x"
exit 1' } else { 'Write-Host "[drive] exit=0"
exit 0' })
        [System.IO.File]::WriteAllText((Join-Path $fs "drive-check.ps1"), $fake, (New-Object System.Text.UTF8Encoding($true)))
        $o = (& pwsh -NoProfile -File $src -Exe $Exe -Only dired 2>&1 | Out-String)
        if ($mode -eq "ok") { Check "（対照）偽の drive-check が期待の文字列を全部出して正常なら audit-features は PASS（再現の前提）" (($LASTEXITCODE -eq 0) -and $o -match "PASS dired") $o }
        else { Check "変異: 偽の drive-check が [drive] FAIL・step-error・exit 1 でも期待の文字列を出す→ audit-features は失敗（PASS dired にしない）" (($LASTEXITCODE -ne 0) -and $o -notmatch "PASS dired" -and $o -match "FAIL dired") $o }
    }
} finally {
    Remove-Item -LiteralPath $ftmp -Recurse -Force -ErrorAction SilentlyContinue
}

# ---- 2. 本物の nem --drive
$tmp =Join-Path ([System.IO.Path]::GetTempPath()) ("nem-run-case-" + $PID)
$utf8 = New-Object System.Text.UTF8Encoding($false)
function Drive([string]$Name, [string]$Steps) {
    $f = Join-Path $tmp "$Name.txt"
    [System.IO.File]::WriteAllText($f, $Steps, $utf8)
    $global:LASTEXITCODE = 0
    $out = (& (Join-Path $root "scripts\drive-check.ps1") -Script $f -Exe $Exe 6>&1 | Out-String)
    [pscustomobject]@{ Out = $out; Code = $LASTEXITCODE }
}
try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $r = Drive "good" "sleep 800`ntype abc`ndump a`n"
    $p = Get-DriveCaseProblems -Out $r.Out -Code $r.Code -Expect @("abc")
    Check "（対照）正しい台本は合格し、step-error が出ない" ($p.Count -eq 0 -and $r.Out -notmatch "step-error") ($p -join " / ")
    $r = Drive "typo" "sleep 800`ntype abc`nkeyy C-x`ndump a`n"
    $p = Get-DriveCaseProblems -Out $r.Out -Code $r.Code -Expect @("abc")
    Check "変異: 綴りの誤りの行（keyy）は step-error になり、判定が失敗にする（期待の abc は出ていても）" ($r.Out -match "##### step-error" -and $r.Out -match "keyy" -and @($p | Where-Object { $_ -match "step-error" }).Count -eq 1) ($p -join " / ")
    $r = Drive "indent" "sleep 800`n  type abc`ndump a`n"
    $p = Get-DriveCaseProblems -Out $r.Out -Code $r.Code -Expect @("dump a")
    Check "変異: インデントのある行は step-error になる" (@($p | Where-Object { $_ -match "step-error" }).Count -eq 1) ($p -join " / ")
    $r = Drive "resize" "sleep 800`nresize x y`ndump a`n"
    $p = Get-DriveCaseProblems -Out $r.Out -Code $r.Code -Expect @("dump a")
    Check "変異: resize の引数の誤りは step-error になる" (@($p | Where-Object { $_ -match "step-error: resize の引数が読めません" }).Count -eq 1) ($p -join " / ")
    $r = Drive "mouse" "sleep 800`nmouse down`ndump a`n"
    $p = Get-DriveCaseProblems -Out $r.Out -Code $r.Code -Expect @("dump a")
    Check "変異: mouse の引数の誤りは step-error になる" (@($p | Where-Object { $_ -match "step-error: mouse の引数が読めません" }).Count -eq 1) ($p -join " / ")
    $r = Drive "blank" "sleep 800`n`ntype abc`n`ndump a`n"
    $p = Get-DriveCaseProblems -Out $r.Out -Code $r.Code -Expect @("abc")
    Check "空行は誤りにしない" ($p.Count -eq 0) ($p -join " / ")
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($fail) { Write-Host "FAIL run-case: $fail 件"; exit 1 }
Write-Host "run-case: すべて通った"
exit 0
