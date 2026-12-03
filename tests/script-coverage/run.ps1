# script-coverage の試験: 一覧が欠けていれば失敗し、未カバーのコマンド名を出す（検査が 0 件でなくても通る偽の合格を作らない）。
#   powershell -File tests\script-coverage\run.ps1 [-Exe build\nem.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-scov-test-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$failed = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") { if ($ok) { Write-Host "ok   $name" } else { Write-Host "FAIL $name $detail"; $script:failed++ } }
try {
    # 1. ほとんど空の一覧（forward-char だけ）: 失敗・未カバーの行が出る・走らせたと数えた 1 件は未カバーに出ない
    $f1 = Join-Path $work "few.txt"
    [IO.File]::WriteAllText($f1, "forward-char`n")
    $o = & $ps -NoProfile -File (Join-Path $root "scripts\script-coverage.ps1") -Exe $Exe -Files $f1 2>&1 | Out-String
    Check "1 few names: exit non-zero" ($LASTEXITCODE -ne 0) $o
    Check "1 few names: uncovered lines are listed" ($o -match "未カバー: kill-line" -and $o -match "未カバー: help-quit")
    Check "1 few names: the covered one is not listed" ($o -notmatch "未カバー: forward-char\b")
    # 2. 一覧のファイルが無ければ失敗
    $o = & $ps -NoProfile -File (Join-Path $root "scripts\script-coverage.ps1") -Exe $Exe -Files (Join-Path $work "none.txt") 2>&1 | Out-String
    Check "2 missing list file: exit non-zero" ($LASTEXITCODE -ne 0) $o
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) { Write-Host "FAIL script-coverage test: $failed"; exit 1 }
Write-Host "OK script-coverage test"
exit 0