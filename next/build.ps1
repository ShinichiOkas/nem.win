# nem-next（作り直し）のビルド。VsDevCmd（x64）を自分で読み、名前付きミューテックスを取ってから CMake＋Ninja で組む。
#   powershell -File next\build.ps1 [-Target nem-next] [-Jobs 12] [-BuildDir next\build]
param(
    [string]$Target = "",
    [int]$Jobs = 4,   # この PC はメモリの残りが少ないので 4 まで（2026-12-01 まとめ役）
    [string]$BuildDir = ""
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { Write-Host "[next] FAIL: Visual Studio Build Tools not found"; exit 1 }
    $devcmd = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
    $lines = cmd /c "`"$devcmd`" -arch=x64 -host_arch=x64 -no_logo && set"
    foreach ($l in $lines) {
        $i = $l.IndexOf('=')
        if ($i -gt 0) { Set-Item -Path ("env:" + $l.Substring(0, $i)) -Value $l.Substring($i + 1) }
    }
}

$mutex = New-Object System.Threading.Mutex($false, "Global\nem-win-build")
$held = $false
try {
    try { $held = $mutex.WaitOne([TimeSpan]::FromMinutes(20)) } catch [System.Threading.AbandonedMutexException] { $held = $true }
    if (-not $held) { Write-Host "[next] FAIL: build mutex timeout"; exit 1 }
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir "build.ninja"))) {
        & cmake -S $root -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release
        if ($LASTEXITCODE -ne 0) { exit 1 }
    }
    $extra = @()
    if ($Target) { $extra = @("--target", $Target) }
    & cmake --build $BuildDir --parallel $Jobs @extra
    if ($LASTEXITCODE -ne 0) { exit 1 }
    # 同梱の JS（submodule のファイルをそのまま）を exe の隣へ
    $modes = Join-Path $BuildDir "nem-resources\modes"
    New-Item -ItemType Directory -Force -Path $modes | Out-Null
    Copy-Item -Path (Join-Path (Split-Path $root -Parent) "external\nem.mac\Resources\modes\*.js") -Destination $modes -Force
} finally {
    if ($held) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
exit 0
