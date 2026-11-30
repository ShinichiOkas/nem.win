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
    # 利用者が同じ PC で作業する: コミットの残り（CommitLimit − CommittedBytes）が 2 GB 未満の間は始めずに待つ
    $waited = 0
    while ($true) {
        $mem = Get-CimInstance -ClassName Win32_PerfRawData_PerfOS_Memory
        $freeGB = ($mem.CommitLimit - $mem.CommittedBytes) / 1GB
        if ($freeGB -ge 2) { break }
        if ($waited -ge 600) { Write-Host ("[next] FAIL: commit headroom {0:N1} GB < 2 GB for 10 minutes" -f $freeGB); exit 1 }
        if ($waited % 60 -eq 0) { Write-Host ("[next] waiting: commit headroom {0:N1} GB < 2 GB" -f $freeGB) }
        Start-Sleep -Seconds 10
        $waited += 10
    }
    # ビルドの道具（ninja・cl・link）は子が引き継ぐので、このプロセスを BelowNormal にして利用者の作業を先にする
    $self = [System.Diagnostics.Process]::GetCurrentProcess()
    $oldPriority = $self.PriorityClass
    $self.PriorityClass = [System.Diagnostics.ProcessPriorityClass]::BelowNormal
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
    if ($self) { $self.PriorityClass = $oldPriority }
    if ($held) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
exit 0
