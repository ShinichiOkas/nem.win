# nem.win のビルドと配置。VsDevCmd（x64）を自分で読み、名前付きミューテックスを取ってから CMake＋Ninja で build\ に組み
# （nem.exe・nem-mcp.exe・nem-agent.exe と nem-resources\）、続けて install.ps1 で置き先へ置く。
#   powershell -File build.ps1 [-InstallDir <dir>] [-NoInstall] [-Target <名前>] [-Jobs <数>] [-BuildDir build]
# 置き先: 1. -InstallDir  2. 環境変数 AGENT_INSTALL_DIR  3. %USERPROFILE%\.local\bin
# -NoInstall か -Target を指定した時はビルドだけ（試験や起動版を作る時は -NoInstall）。スタートメニューは install.bat（install.ps1）が作る。
param(
    [string]$Target = "",
    [int]$Jobs = 0,   # 0 は残りに応じて（scripts\lock.ps1: 20 GB 以上なら 12、未満なら 4）
    [string]$BuildDir = "",
    [string]$InstallDir = "",
    [switch]$NoInstall
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }

# 共通仕様の写し docs\spec が nem.mac の pin と一致していること（docs\spec\SYNCED-FROM-NEM-MAC.txt）。違えば作らない
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "scripts\sync-spec.ps1") -Check
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: docs\spec が nem.mac の pin と違う（powershell -File scripts\sync-spec.ps1 で同期して git add docs/spec）"; exit 1 }

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { Write-Host "[build] FAIL: Visual Studio Build Tools not found"; exit 1 }
    $devcmd = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
    # VsDevCmd.bat は PATH 上の vswhere.exe を探し、無いと標準エラーに「認識されていません」を出す（Windows PowerShell 5.1 は $ErrorActionPreference=Stop で
    # これを例外にして、ビルド・配置が失敗する。worktree でのビルドで出た）。先に vswhere の場所を PATH へ足す
    $env:PATH = (Split-Path $vswhere -Parent) + ";" + $env:PATH
    $lines = cmd /c "`"$devcmd`" -arch=x64 -host_arch=x64 -no_logo && set"
    foreach ($l in $lines) {
        $i = $l.IndexOf('=')
        if ($i -gt 0) { Set-Item -Path ("env:" + $l.Substring(0, $i)) -Value $l.Substring($i + 1) }
    }
}

. (Join-Path $root "scripts\lock.ps1")

# ヘッダーの依存: cl の /showIncludes の前置き（日本語）はコンソールのコードページの文字で出る。CMake は configure した時の
# バイト列を rules.ninja の msvc_deps_prefix に焼くので、configure と build のコードページが違うと ninja が依存を 1 つも
# 取れず、古い .obj が残る（Bash から起こすと 932、別の殻では 65001）。VSLANG は英語の言語パックが無いと効かない。
# ここでは configure も build も ANSI（GetACP）に固定し、前置きが今の cl の出力と合わない木は作り直す。
function Test-NemDepsPrefix([string]$Dir) {
    $rules = Join-Path $Dir "CMakeFiles\rules.ninja"
    if (-not (Test-Path -LiteralPath $rules)) { return $false }
    $latin = [System.Text.Encoding]::GetEncoding(28591)   # バイト列のまま比べる
    $m = [regex]::Match($latin.GetString([System.IO.File]::ReadAllBytes($rules)), '(?m)^\s*msvc_deps_prefix = ([^\r\n]+)')
    if (-not $m.Success) { return $false }
    $probe = Join-Path $Dir "deps-probe"
    New-Item -ItemType Directory -Force -Path $probe | Out-Null
    Set-Content -LiteralPath (Join-Path $probe "probe.h") -Value "// probe" -Encoding Ascii
    Set-Content -LiteralPath (Join-Path $probe "probe.cpp") -Value '#include "probe.h"' -Encoding Ascii
    Push-Location -LiteralPath $probe
    try { cmd /c "cl /nologo /showIncludes /Zs probe.cpp > out.txt 2>&1" } finally { Pop-Location }
    $out = $latin.GetString([System.IO.File]::ReadAllBytes((Join-Path $probe "out.txt")))
    return $out.Contains("`n" + $m.Groups[1].Value)
}
# 前置きが合わないまま作った .obj は「依存 0 件」で記録され、前置きを直しても作り直されない。消して作り直させる
function Remove-NemObjectsWithoutDeps([string]$Dir) {
    $make = Select-String -LiteralPath (Join-Path $Dir "CMakeCache.txt") -Pattern '^CMAKE_MAKE_PROGRAM:[^=]*=(.+)$' | Select-Object -First 1
    $ninja = "ninja"
    if ($make) { $ninja = $make.Matches[0].Groups[1].Value }
    $count = 0
    foreach ($l in @(& $ninja -C $Dir -t deps)) {
        if ($l -match '^(.+\.cpp\.obj): #deps 0,') {
            $obj = Join-Path $Dir $Matches[1]
            if (Test-Path -LiteralPath $obj) { Remove-Item -LiteralPath $obj -Force; $count++ }
        }
    }
    if ($count) { Write-Host "[build] removed $count object(s) built without header dependencies" }
}

$lock = $null
$self = $null
$oldCp = $null
try {
    $lock = Enter-NemLock
    if ($Jobs -le 0) { $Jobs = $lock.Jobs }
    Write-Host ("[build] jobs={0} (commit headroom {1:N0} GB)" -f $Jobs, $lock.FreeGB)
    # ビルドの道具（ninja・cl・link）は子が引き継ぐので、このプロセスを BelowNormal にして利用者の作業を先にする
    $self = [System.Diagnostics.Process]::GetCurrentProcess()
    $oldPriority = $self.PriorityClass
    $self.PriorityClass = [System.Diagnostics.ProcessPriorityClass]::BelowNormal
    # cl の前置きはコンソールの出力のコードページの文字になり、cmake は入力の側のコードページでも読む。片方だけ変えると
    # configure が失敗する（rules.ninja が出来ない）ので、両方を ANSI（GetACP。コンソールの無い起こし方の子と同じ値）に固定し、終わったら戻す
    Add-Type -Namespace NemBuild -Name Console -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint GetConsoleCP(); [DllImport("kernel32.dll")] public static extern bool SetConsoleCP(uint cp); [DllImport("kernel32.dll")] public static extern uint GetConsoleOutputCP(); [DllImport("kernel32.dll")] public static extern bool SetConsoleOutputCP(uint cp); [DllImport("kernel32.dll")] public static extern uint GetACP();'
    $oldCp = @([NemBuild.Console]::GetConsoleCP(), [NemBuild.Console]::GetConsoleOutputCP())
    $null = [NemBuild.Console]::SetConsoleCP([NemBuild.Console]::GetACP())
    $null = [NemBuild.Console]::SetConsoleOutputCP([NemBuild.Console]::GetACP())
    $configure = @("-S", $root, "-B", $BuildDir, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release")
    # 作り直し前のコードの時の構成（同じ build\・同じソースの場所で CMakeCache が残る）は引き継がない。構成だけを消して組み直す
    $mark = Join-Path $BuildDir "nem-build-tree.txt"
    if ((Test-Path -LiteralPath (Join-Path $BuildDir "CMakeCache.txt")) -and -not (Test-Path -LiteralPath $mark)) {
        Write-Host "[build] removing a CMake cache that this script did not make (older source tree): $BuildDir"
        foreach ($f in @("CMakeCache.txt", "build.ninja", "CMakeFiles", ".ninja_deps", ".ninja_log")) {
            $path = Join-Path $BuildDir $f
            if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
        }
    }
    New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
    Set-Content -LiteralPath $mark -Value "nem.win build tree (made by build.ps1)" -Encoding Ascii
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir "build.ninja"))) {
        & cmake @configure
        if ($LASTEXITCODE -ne 0) { exit 1 }
    }
    if (-not (Test-NemDepsPrefix $BuildDir)) {
        Write-Host "[build] msvc_deps_prefix does not match cl (code page differs): reconfiguring, rebuilding all"
        $sdk = Select-String -LiteralPath (Join-Path $BuildDir "CMakeCache.txt") -Pattern '^NEM_WEBVIEW2_SDK:[^=]*=(.+)$' | Select-Object -First 1
        if ($sdk -and (Test-Path -LiteralPath $sdk.Matches[0].Groups[1].Value)) { $configure += "-DNEM_WEBVIEW2_SDK=" + $sdk.Matches[0].Groups[1].Value }
        # CMakeFiles（.obj もこの下）ごと消して、全部作り直す。cmake --fresh は残った build.ninja で失敗するので手で消す
        foreach ($f in @("CMakeCache.txt", "build.ninja", "CMakeFiles", ".ninja_deps", ".ninja_log")) {
            $path = Join-Path $BuildDir $f
            if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
        }
        & cmake @configure
        if ($LASTEXITCODE -ne 0) { exit 1 }
        if (-not (Test-NemDepsPrefix $BuildDir)) { Write-Host "[build] FAIL: msvc_deps_prefix still does not match cl /showIncludes"; exit 1 }
    }
    Remove-NemObjectsWithoutDeps $BuildDir
    $extra = @()
    if ($Target) { $extra = @("--target", $Target) }
    & cmake --build $BuildDir --parallel $Jobs @extra
    if ($LASTEXITCODE -ne 0) { exit 1 }
    # built-in の JS（nem.mac の blob と同じバイト）を exe の隣へ
    $scripts = Join-Path $BuildDir "nem-resources\scripts"
    New-Item -ItemType Directory -Force -Path $scripts | Out-Null
    . (Join-Path $root "scripts\copy-builtin-scripts.ps1")
    # 出どころは nem.mac の pin（docs\spec・exe のソースと同じ）。作業ツリーが pin とずれていても pin の物を写す
    $sub = Join-Path $root "external\nem.mac"
    $drift = Get-NemSubmoduleDriftNote $sub
    if ($drift) { Write-Host "[build] WARN: $drift" }
    # 上流で無くなった・名前が変わった古い .js は消す（exe は scripts の *.js を全部読む）
    foreach ($old in @(Remove-NemStaleBuiltinScripts $sub $scripts)) { Write-Host "[build] removed stale built-in: $old" }
    Copy-NemBuiltinScripts $sub $scripts | Out-Null
    # 置いた物が pin の blob と 1 バイトも違わないこと（違えば古い JS を載せた壊れた組になる）
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\builtin-bytes\check.ps1") -Placed $scripts
    if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: build\nem-resources\scripts の built-in の JS が nem.mac の pin と違う"; exit 1 }
} finally {
    if ($oldCp -and $oldCp[1]) {
        $null = [NemBuild.Console]::SetConsoleCP($oldCp[0])
        $null = [NemBuild.Console]::SetConsoleOutputCP($oldCp[1])
    }
    if ($self) { $self.PriorityClass = $oldPriority }
    Exit-NemLock $lock
}
if (-not $NoInstall -and -not $Target) {
    $installArgs = @("-NoBuild", "-NoShortcut", "-BuildDir", $BuildDir)
    if ($InstallDir) { $installArgs += @("-InstallDir", $InstallDir) }   # 空の引数は 5.1 が子へ渡さないので、指定がある時だけ
    & (Get-Process -Id $PID).Path -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "install.ps1") @installArgs
    if ($LASTEXITCODE -ne 0) { exit 1 }
}
exit 0
