# nem.win のビルドと配置（PowerShell のみ。bash は使わない）
#   CMake configure + build（Release, x64, build/）→ nem.exe を PATH 上の置き先へコピー
# 置き先の決め方（CLAUDE.md の規則）:
#   1. -InstallDir <パス>
#   2. 環境変数 AGENT_INSTALL_DIR
#   3. 既定 $env:USERPROFILE\.local\bin
param(
    [string]$InstallDir = "",
    [string]$Config = "Release",
    [switch]$NoInstall
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

function Step([string]$msg) { Write-Host "[build] $msg" }

if ([string]::IsNullOrEmpty($InstallDir)) {
    if (-not [string]::IsNullOrEmpty($env:AGENT_INSTALL_DIR)) {
        $InstallDir = $env:AGENT_INSTALL_DIR
    } else {
        $InstallDir = Join-Path $env:USERPROFILE ".local\bin"
    }
}

$buildDir = Join-Path $PSScriptRoot "build"

Step "configure (CMake, $Config, x64) -> $buildDir"
# Visual Studio のジェネレータが見つかればそれ、無ければ既定（VsDevCmd 下なら NMake/Ninja）
$gen = @()
if (Get-Command ninja.exe -ErrorAction SilentlyContinue) {
    $gen = @("-G", "Ninja", "-DCMAKE_BUILD_TYPE=$Config")
} else {
    $gen = @("-G", "Visual Studio 17 2022", "-A", "x64")
}
& cmake -S $PSScriptRoot -B $buildDir @gen
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: cmake configure"; exit 1 }

Step "build ($Config)"
& cmake --build $buildDir --config $Config --parallel
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: cmake build"; exit 1 }

# 出力の場所はジェネレータで変わる（Ninja: build/、VS: build/Release/）
function Find-Exe([string]$name) {
    $cands = @((Join-Path $buildDir "$Config\$name"), (Join-Path $buildDir $name))
    foreach ($c in $cands) { if (Test-Path -LiteralPath $c) { return $c } }
    return $null
}

$nem = Find-Exe "nem.exe"
$selftest = Find-Exe "nem-selftest.exe"
if (-not $nem) { Write-Host "[build] FAIL: nem.exe not found under $buildDir"; exit 1 }
if (-not $selftest) { Write-Host "[build] FAIL: nem-selftest.exe not found under $buildDir"; exit 1 }

Step "selftest: $selftest"
& $selftest
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: nem-selftest exit=$LASTEXITCODE"; exit 1 }

if ($NoInstall) { Step "skip install (-NoInstall)"; exit 0 }

Step "install nem.exe -> $InstallDir"
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
$dest = Join-Path $InstallDir "nem.exe"
try {
    Copy-Item -LiteralPath $nem -Destination $dest -Force
} catch {
    # 稼働中の nem.exe が掴んでいるときは殺さない（師匠が作業中かもしれない）。失敗として報告する
    Write-Host "[build] FAIL: could not copy to $dest (is nem.exe running?) : $($_.Exception.Message)"
    exit 1
}
Step "OK: $dest"
exit 0
