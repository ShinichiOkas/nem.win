# IME（TSF）の検証用の台座の実行: nem-ime-harness を組み（build.ps1 -Target nem-ime-harness）、画面の外の隠れた窓で偽の TIP の合成を通す。regress.ps1 から呼ばれる。
#   powershell -File tests\ime\run.ps1 [-Real] [-NoBuild]
# -Real: 本物の Microsoft IME をこのプロセスだけに有効にして "nihongo" を渡す（成否は判定しない。docs\spec-audit\input-verification.md の §2 参照）。
param([switch]$Real, [switch]$NoBuild)
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$exe = Join-Path $root "build\nem-ime-harness.exe"
if (-not $NoBuild) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "build.ps1") -Target nem-ime-harness 2>&1 | Select-Object -Last 3 | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $exe)) { Write-Host "FAIL ime-harness: 組めない"; exit 1 }
}
. (Join-Path $root "scripts\lock.ps1")
$lock = Enter-NemLock
$p = $null
try {
    $args2 = @(); if ($Real) { $args2 = @("--real") }
    $out = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ime-harness-" + $PID + ".txt")
    $psi = @{ FilePath = $exe; RedirectStandardOutput = $out; PassThru = $true; NoNewWindow = $true }
    if ($args2.Count) { $psi.ArgumentList = $args2 }
    $p = Start-Process @psi
    $null = $p.Handle
    if (-not $p.WaitForExit(90000)) { $p.Kill(); Write-Host "FAIL ime-harness: 時間切れ"; exit 1 }
    Get-Content -LiteralPath $out -Encoding UTF8 | ForEach-Object { Write-Host $_ }
    Remove-Item -LiteralPath $out -ErrorAction SilentlyContinue
    if ($p.ExitCode -ne 0) { Write-Host "FAIL ime-harness（exit=$($p.ExitCode)）"; exit 1 }
} finally {
    if ($p -and -not $p.HasExited) { $p.Kill() }
    Exit-NemLock $lock
}
Write-Host "ime-harness: すべて通った"
exit 0