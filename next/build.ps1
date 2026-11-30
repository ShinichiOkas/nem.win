# nem-next（作り直し）のビルド。VsDevCmd（x64）を自分で読み、名前付きミューテックスを取ってから CMake＋Ninja で組む。
#   powershell -File next\build.ps1 [-Target nem-next] [-Jobs <数>] [-BuildDir next\build]
param(
    [string]$Target = "",
    [int]$Jobs = 0,   # 0 は残りに応じて（lock.ps1: 20 GB 以上なら 12、未満なら 4）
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

. (Join-Path $root "lock.ps1")
$lock = $null
$self = $null
try {
    $lock = Enter-NemLock
    if ($Jobs -le 0) { $Jobs = $lock.Jobs }
    Write-Host ("[next] jobs={0} (commit headroom {1:N0} GB)" -f $Jobs, $lock.FreeGB)
    # ビルドの道具（ninja・cl・link）は子が引き継ぐので、このプロセスを BelowNormal にして利用者の作業を先にする
    $self = [System.Diagnostics.Process]::GetCurrentProcess()
    $oldPriority = $self.PriorityClass
    $self.PriorityClass = [System.Diagnostics.ProcessPriorityClass]::BelowNormal
    # ninja はヘッダーの依存を cl の「インクルード ファイル」の行で追う。前置きは configure の時のコンソールの文字コードで決まり、
    # 違う文字コードの端末（PowerShell の窓は 65001・Git Bash からは 932 など）で組むと一致せず、依存が 0 件になって
    # ヘッダーを直しても作り直さない（古い型の大きさのまま link した壊れた exe になる）。違う時は configure からやり直す。
    # 文字コードは変えない（configure の前に変えると try_compile が rules.ninja を読めず失敗した）
    $codePage = [string][Console]::OutputEncoding.CodePage
    $stamp = Join-Path $BuildDir "nem-configure-codepage.txt"
    if (Test-Path -LiteralPath (Join-Path $BuildDir "build.ninja")) {
        $was = if (Test-Path -LiteralPath $stamp) { (Get-Content -Raw -LiteralPath $stamp).Trim() } else { "" }
        if ($was -ne $codePage) {
            Write-Host "[next] console code page changed ($was -> $codePage); configuring and building from scratch"
            foreach ($n in "CMakeCache.txt", "build.ninja", "CMakeFiles", ".ninja_deps", ".ninja_log") {
                $gone = Join-Path $BuildDir $n
                if (Test-Path -LiteralPath $gone) { Remove-Item -LiteralPath $gone -Recurse -Force }
            }
        }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir "build.ninja"))) {
        & cmake -S $root -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release
        if ($LASTEXITCODE -ne 0) { exit 1 }
        Set-Content -LiteralPath $stamp -Value $codePage -Encoding ascii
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
    Exit-NemLock $lock
}
exit 0
