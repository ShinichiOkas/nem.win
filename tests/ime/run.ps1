# IME（TSF）の検証用の台座の実行: nem-ime-harness を組み（build.ps1 -Target nem-ime-harness）、画面の外の隠れた窓で偽の TIP の合成を通す。regress.ps1 から呼ばれる。
#   powershell -File tests\ime\run.ps1 [-Real] [-NoBuild]
# -Real: 本物の Microsoft IME をこのプロセスだけに有効にして "nihongo" を渡す（成否は判定しない。docs\spec-audit\input-verification.md の §2 参照）。
param([switch]$Real, [switch]$NoBuild)
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$exe = Join-Path $root "build\nem-ime-harness.exe"
# 子プロセスの標準出力・標準エラーは、2>&1 でパイプへ流さずファイルへ受ける（Windows PowerShell 5.1 は $ErrorActionPreference = Stop のとき、
# ネイティブコマンドの標準エラーの 1 行を例外にして止まる。pwsh 7 は止まらない。どちらでも同じに動くように、起こし方で差をなくす）
function Invoke-NemChild([string]$File, [string[]]$ArgList, [string]$Log) {
    $o = $Log + ".out"; $e = $Log + ".err"
    # -Wait は子孫のプロセスまで待つ。build.ps1 の cl.exe が起こす vctip.exe（VS のテレメトリ。10 分以上居残る）に捕まって regress が 10 分以上止まった（2026-12-03）。
    # 起こした本人だけを待つ（WaitForExit）。ハンドルを先に取り、終了コードが取れるようにする
    $p = Start-Process -FilePath $File -ArgumentList $ArgList -NoNewWindow -PassThru -RedirectStandardOutput $o -RedirectStandardError $e
    $null = $p.Handle
    $p.WaitForExit()
    $text = @()
    foreach ($x in @($o, $e)) { if (Test-Path -LiteralPath $x) { $text += @(Get-Content -LiteralPath $x -Encoding UTF8); Remove-Item -LiteralPath $x -ErrorAction SilentlyContinue } }
    return [pscustomobject]@{ ExitCode = $p.ExitCode; Text = $text }
}
if (-not $NoBuild) {
    $self = "powershell"   # build.ps1 は Windows PowerShell 5.1 で動かす作法（呼び出し元が pwsh でも同じ）
    $log = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ime-build-" + $PID)
    $b = Invoke-NemChild $self @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ('"' + (Join-Path $root "build.ps1") + '"'), "-Target", "nem-ime-harness") $log
    @($b.Text | Select-Object -Last 3) | ForEach-Object { Write-Host $_ }
    if ($b.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $exe)) { Write-Host "FAIL ime-harness: 組めない"; exit 1 }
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
    $lines = @(Get-Content -LiteralPath $out -Encoding UTF8)
    $lines | ForEach-Object { Write-Host $_ }
    Remove-Item -LiteralPath $out -ErrorAction SilentlyContinue
    if ($p.ExitCode -ne 0) { Write-Host "FAIL ime-harness（exit=$($p.ExitCode)）"; exit 1 }
    # 確かめを 1 件も走らせなかった（PASS の行が 0 件）なら、終了コード 0 でも合格とは認めない（-Real は成否を判定しないので除く）
    if (-not $Real -and @($lines | Where-Object { $_ -like "PASS *" }).Count -eq 0) { Write-Host "FAIL ime-harness: 実行した確かめが 0 件（該当する場面が無い）"; exit 1 }
} finally {
    if ($p -and -not $p.HasExited) { $p.Kill() }
    Exit-NemLock $lock
}
Write-Host "ime-harness: すべて通った"
exit 0