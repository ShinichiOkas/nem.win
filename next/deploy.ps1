# 起動版を利用者の起動する場所（本体の checkout の out\next\）へ置く。起動中の exe は殺さず、名前を変えて退ける。
#   powershell -File next\deploy.ps1 [-Dest S:\work\develop\nem.win\out\next] [-BuildDir next\build]
param(
    [string]$Dest = "",
    [string]$BuildDir = ""
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$repo = Split-Path $root -Parent
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }
if (-not $Dest) {
    # 作業ツリーからでも本体の checkout の out\next に置く
    $common = (& git -C $repo rev-parse --path-format=absolute --git-common-dir).Trim()
    $Dest = Join-Path (Split-Path $common -Parent) "out\next"
}
$exe = Join-Path $BuildDir "nem-next.exe"
if (-not (Test-Path -LiteralPath $exe)) { Write-Host "[deploy] FAIL: $exe がない"; exit 1 }

$modes = Join-Path $Dest "nem-resources\modes"
New-Item -ItemType Directory -Force -Path $modes | Out-Null
$stamp = (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + $PID
$target = Join-Path $Dest "nem-next.exe"
# 前に退けた物は消せる物だけ消す
Get-ChildItem -LiteralPath $Dest -File -Filter "nem-next.exe.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
if (Test-Path -LiteralPath $target) { [System.IO.File]::Move($target, "$target.$stamp.deleteme") }
Copy-Item -LiteralPath $exe -Destination $target
Copy-Item -Path (Join-Path $repo "external\nem.mac\Resources\modes\*.js") -Destination $modes -Force
# JS の橋の頁と包み（exe に埋め込まれていなければ隣に置く）
$js = Join-Path $root "js"
if (Test-Path -LiteralPath $js) {
    $d = Join-Path $Dest "nem-resources\js"
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    Copy-Item -Path (Join-Path $js "*") -Destination $d -Recurse -Force
}
Get-ChildItem -LiteralPath $Dest -File -Filter "nem-next.exe.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
Write-Host "[deploy] OK: $target"
