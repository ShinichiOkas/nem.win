# nem.win のビルドと配置（PowerShell のみ。bash は使わない）
#   CMake configure + build（Release, x64, build/）→ nem.exe を PATH 上の置き先へコピー
# 置き先の決め方（CLAUDE.md の規則）:
#   1. -InstallDir <パス>
#   2. 環境変数 AGENT_INSTALL_DIR
#   3. 既定 $env:USERPROFILE\.local\bin
# 並列度の決め方: 1. -Jobs <数>  2. 環境変数 CMAKE_BUILD_PARALLEL_LEVEL  3. ビルドの道具の既定
#   値なしの --parallel は環境変数を読まない（2026-11-30 実測: 48 論理プロセッサで環境変数 2 でも全部同時に走る）ので、数を渡す。
param(
    [string]$InstallDir = "",
    [string]$Config = "Release",
    [switch]$NoInstall,
    [int]$Jobs = 0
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

# WebView2 SDK（W-2）。install.bat の [3/5] が external/webview2-sdk に取る（ここでは取らない: 取るのは install.bat の責務）。
# 無ければ WARN して続ける: CMake 側（NEM_HAVE_WEBVIEW2）が NemScript と nem を作らず、NemCore・nem-spec・nem-selftest・nem-mcp だけ作る。
$wv2 = Join-Path $PSScriptRoot "external\webview2-sdk"
$haveWv2 = $true
if (-not (Test-Path -LiteralPath (Join-Path $wv2 "build\native\include\WebView2.h")) -or
    -not (Test-Path -LiteralPath (Join-Path $wv2 "build\native\x64\WebView2LoaderStatic.lib"))) {
    Write-Host "[build] WARN: WebView2 SDK not found under $wv2 (run install.bat [3/5]). NemScript and nem.exe will not be built; selftest runs without ScriptTests"
    $haveWv2 = $false
}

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

if ($Jobs -le 0 -and -not [string]::IsNullOrWhiteSpace($env:CMAKE_BUILD_PARALLEL_LEVEL)) {
    $parsed = 0
    if ([int]::TryParse($env:CMAKE_BUILD_PARALLEL_LEVEL.Trim(), [ref]$parsed) -and $parsed -gt 0) {
        $Jobs = $parsed
    } else {
        Write-Host "[build] WARN: CMAKE_BUILD_PARALLEL_LEVEL='$($env:CMAKE_BUILD_PARALLEL_LEVEL)' is not a positive number; using the build tool default"
    }
}
$parallel = @("--parallel")
if ($Jobs -gt 0) { $parallel += "$Jobs" }

Step "build ($Config, jobs=$(if ($Jobs -gt 0) { $Jobs } else { 'default' }))"
& cmake --build $buildDir --config $Config @parallel
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: cmake build"; exit 1 }

# 出力の場所はジェネレータで変わる（Ninja: build/、VS: build/Release/）
function Find-Exe([string]$name) {
    $cands = @((Join-Path $buildDir "$Config\$name"), (Join-Path $buildDir $name))
    foreach ($c in $cands) { if (Test-Path -LiteralPath $c) { return $c } }
    return $null
}

$nem = Find-Exe "nem.exe"
$selftest = Find-Exe "nem-selftest.exe"
if ($haveWv2 -and -not $nem) { Write-Host "[build] FAIL: nem.exe not found under $buildDir"; exit 1 }
if (-not $selftest) { Write-Host "[build] FAIL: nem-selftest.exe not found under $buildDir"; exit 1 }

Step "selftest: $selftest"
& $selftest
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: nem-selftest exit=$LASTEXITCODE"; exit 1 }

if ($NoInstall) { Step "skip install (-NoInstall)"; exit 0 }

Step "install nem.exe -> $InstallDir"
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
$dest = Join-Path $InstallDir "nem.exe"
if ($nem) {
try {
    Copy-Item -LiteralPath $nem -Destination $dest -Force
} catch {
    # 稼働中の nem.exe が掴んでいるときは殺さない（師匠が作業中かもしれない）。失敗として報告する
    Write-Host "[build] FAIL: could not copy to $dest (is nem.exe running?) : $($_.Exception.Message)"
    exit 1
}
Step "OK: $dest"
} else {
    # WebView2 SDK が無いビルドでは nem.exe は作られない（CMake の NEM_HAVE_WEBVIEW2）。コピーしない
    Write-Host "[build] WARN: nem.exe not built (WebView2 SDK missing); skipped install of $dest"
}
$mcp = Find-Exe "nem-mcp.exe"; if ($mcp) { Copy-Item -LiteralPath $mcp -Destination (Join-Path $InstallDir "nem-mcp.exe") -Force; Step "OK: $(Join-Path $InstallDir 'nem-mcp.exe')" } else { Write-Host "[build] WARN: nem-mcp.exe not found under $buildDir (not installed)" }
$agent = Find-Exe "nem-agent.exe"; if ($agent) { Copy-Item -LiteralPath $agent -Destination (Join-Path $InstallDir "nem-agent.exe") -Force; Step "OK: $(Join-Path $InstallDir 'nem-agent.exe')" } else { Write-Host "[build] WARN: nem-agent.exe not found under $buildDir (not installed)" }
exit 0
