# 窓なしの自動の打鍵の確かめ: 隔離した環境で nem-next --drive を走らせ、出力を表示する。
#   powershell -File next\drive-check.ps1 -Script <台本.txt> [-Exe next\build\nem-next.exe] [-WorkDir <dir>]
param(
    [Parameter(Mandatory = $true)][string]$Script,
    [string]$Exe = "",
    [string]$WorkDir = ""
)
$ErrorActionPreference = "Stop"
if (-not $Exe) { $Exe = Join-Path $PSScriptRoot "build\nem-next.exe" }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-next-drive-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
if (-not $WorkDir) { $WorkDir = $tmp }
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
$out = Join-Path $tmp "out.txt"
. (Join-Path $PSScriptRoot "lock.ps1")
$lock = Enter-NemLock
try {
    $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList "--drive", ('"' + (Resolve-Path $Script).Path + '"'), ('"' + $out + '"') -WorkingDirectory $WorkDir -PassThru
    $null = $p.Handle
    if (-not $p.WaitForExit(90000)) { $p.Kill(); Write-Host "[drive] FAIL: timeout" ; exit 1 }
    Write-Host "[drive] exit=$($p.ExitCode)"
    $wrote = @(Get-ChildItem -LiteralPath (Join-Path $tmp "nemhome") -Recurse -File -ErrorAction SilentlyContinue)
    Write-Host ("[drive] NEM_HOME に残った物: " + $(if ($wrote.Count) { ($wrote | ForEach-Object { "$($_.Name)($($_.Length))" }) -join " " } else { "なし" }))
    if (Test-Path -LiteralPath $out) { Get-Content -Encoding UTF8 -LiteralPath $out }
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
