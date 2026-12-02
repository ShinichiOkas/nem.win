# 窓なしの自動の打鍵の確かめ: 隔離した環境で nem --drive を走らせ、出力を表示する。
#   powershell -File scripts\drive-check.ps1 -Script <台本.txt> [-Exe build\nem.exe] [-WorkDir <dir>]
param(
    [Parameter(Mandatory = $true)][string]$Script,
    [string]$Exe = "",
    [string]$WorkDir = ""
)
$ErrorActionPreference = "Stop"
if (-not $Exe) { $Exe = Join-Path (Split-Path $PSScriptRoot -Parent) "build\nem.exe" }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-drive-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
if (-not $WorkDir) { $WorkDir = $tmp }
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
$out = Join-Path $tmp "out.txt"
. (Join-Path $PSScriptRoot "lock.ps1")
# 暖めた WebView2 の雛形があれば写す（空のプロファイルの初回の起動は混んでいると 90 秒を超える。#72・#80。雛形が無ければ空のまま）
. (Join-Path $PSScriptRoot "webview-profile.ps1")
$tplRoot = Join-Path (Split-Path $PSScriptRoot -Parent) ("out\webview2-template\" + (Get-NemWebViewRuntimeVersion))
if (Test-Path -LiteralPath (Join-Path $tplRoot "ready")) { Copy-NemWebViewProfile -Template $tplRoot -LocalDir (Join-Path $tmp "local") }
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
