# 自己検査（selftest 相当。docs\spec\files-state.md 5.1「自己検査を通してからビルドし、置く。失敗なら致命」）。
#   powershell -File scripts\selftest.ps1 [-BuildDir build]
# 窓も WebView2 も外のプロセスも要らない単体の確かめ 4 種（nem-package-test・nem-term-test・nem-term-spec・nem-cli-test）を build.ps1 -Target で作って走らせる。
# どれか 1 つでも作れない・失敗（終了コードが 0 でない）なら、終了コード 1。install.ps1 が [2/6] で呼び、失敗なら何もビルドも配置もしない。
param([string]$BuildDir = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }
$BuildDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)
$ps = (Get-Process -Id $PID).Path
$targets = @("nem-package-test", "nem-term-test", "nem-term-spec", "nem-cli-test")
foreach ($t in $targets) {
    Write-Host "[selftest] build $t"
    & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "build.ps1") -Target $t -BuildDir $BuildDir
    if ($LASTEXITCODE -ne 0) { Write-Host "[selftest] FAIL: $t could not be built"; exit 1 }
    $exe = Join-Path $BuildDir ($t + ".exe")
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { Write-Host "[selftest] FAIL: $exe was not built"; exit 1 }
    Write-Host "[selftest] run $t"
    & $exe
    if ($LASTEXITCODE -ne 0) { Write-Host "[selftest] FAIL: $t exit $LASTEXITCODE"; exit 1 }
}
Write-Host "[selftest] OK: $($targets -join ', ')"
exit 0
