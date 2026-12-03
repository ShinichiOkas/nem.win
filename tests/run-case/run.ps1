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

# ---- 2. 本物の nem --drive
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-run-case-" + $PID)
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
