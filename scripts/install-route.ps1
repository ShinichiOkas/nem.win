# リポジトリ根の install.bat が呼ぶ「道」の判定。標準出力に 2 行（ROUTE=binary|dev と REASON=...）だけを出す（batch が読む）。
#   powershell -File scripts\install-route.ps1 [-Mode auto|binary|dev]
# 道の決め方は scripts\lib\install-route.ps1。試験は tests\install-route\run.ps1。
param([ValidateSet("auto", "binary", "dev")][string]$Mode = "auto")
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "lib\install-route.ps1")
$r = Get-NemInstallRoute -Mode $Mode -Root (Split-Path $PSScriptRoot -Parent)
Write-Output ("ROUTE=" + $r.Route)
Write-Output ("REASON=" + $r.Reason)
exit 0
