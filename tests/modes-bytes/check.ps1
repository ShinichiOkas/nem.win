# 同梱の JS が nem.mac の submodule の HEAD の blob と 1 バイトも違わないことの回帰。窓も exe も起こさない。
#   powershell -File next\tests\modes-bytes\check.ps1 [-Placed <置いた先の nem-resources\modes>]
#   -Placed が無ければ、一時フォルダに写して確かめる
param([string]$Placed = "")
$ErrorActionPreference = "Stop"
$next = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$submodule = Join-Path (Split-Path $next -Parent) "external\nem.mac"
. (Join-Path $next "copy-modes.ps1")
$tmp = $null
if (-not $Placed) {
    $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-modes-" + $PID)
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $Placed = $tmp
    foreach ($n in @(Copy-NemModes $submodule $tmp)) { Write-Host "[modes] WARN: $n は HEAD と違う" }
}
$failed = 0
try {
    $blobs = Get-NemModeBlobs $submodule
    if ($blobs.Count -eq 0) { Write-Host "[modes] FAIL: HEAD の blob が読めない"; exit 1 }
    foreach ($name in $blobs.Keys) {
        $path = Join-Path $Placed $name
        if (-not (Test-Path -LiteralPath $path)) { Write-Host "[modes] FAIL: $name が無い"; $failed++ }
        elseif ((Get-NemBlobId ([System.IO.File]::ReadAllBytes($path))) -ne $blobs[$name]) { Write-Host "[modes] FAIL: $name のバイトが blob と違う"; $failed++ }
    }
    Write-Host "[modes] $($blobs.Count) 本・違い $failed"
} finally {
    if ($tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
}
if ($failed) { exit 1 }
exit 0
