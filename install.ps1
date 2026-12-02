# nem.win のインストール。ビルドして、nem.exe と built-in の JS を置き先へ置く。
#   powershell -File install.ps1 [-InstallDir <dir>] [-BuildDir <dir>] [-NoBuild] [-StartMenuDir <dir>] [-NoShortcut] [-Unregister]
# 置き先: 1. -InstallDir  2. 環境変数 AGENT_INSTALL_DIR  3. %USERPROFILE%\.local\bin
# 置くのは nem.exe・nem-mcp.exe・nem-agent.exe と nem-resources\ だけ。作り直し前の nem が同じ置き先にあれば置き換える。
# レジストリはこの台本では書かない。nem は起動の時に自分で HKCU に「プログラムから開く」・右クリックの項目・nemac:
#   （nem.exe でない exe が持っていれば取らない）を登録し、開いたファイルをジャンプリストの最近に足す（W-24）。
#   止めるのは環境変数 NEM_NO_SHELL_REGISTER。
param(
    [string]$InstallDir = "",
    [string]$BuildDir = "",
    [switch]$NoBuild,
    [string]$StartMenuDir = "",
    [switch]$NoShortcut,
    [switch]$Unregister
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$repo = $root
function Step([string]$msg) { Write-Host "[install] $msg" }
function Fail([string]$msg) { Write-Host "[install] FAIL: $msg"; exit 1 }

if (-not $InstallDir) {
    if ($env:AGENT_INSTALL_DIR) { $InstallDir = $env:AGENT_INSTALL_DIR }
    else { $InstallDir = Join-Path $env:USERPROFILE ".local\bin" }
}
$InstallDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($InstallDir)
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }
$BuildDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)

# -Unregister: ビルドも配置もしないで、登録を消す（exe と資源は残す。取り除く時に使う。次に nem を起こすとまた登録する）。スタートメニュー（この置き先を指す時だけ）・
#   レジストリとジャンプリスト（置いた nem.exe --unregister-shell）。NEM_NO_SHELL_REGISTER の時はレジストリと本物のスタートメニューに触れない
if ($Unregister) {
    if (-not $StartMenuDir -and -not $env:NEM_NO_SHELL_REGISTER) { $StartMenuDir = [Environment]::GetFolderPath("Programs") }
    if ($StartMenuDir) {
        $lnk = Join-Path $StartMenuDir "nem.lnk"
        if (Test-Path -LiteralPath $lnk) {
            $target = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk).TargetPath
            if ($target -ieq (Join-Path $InstallDir "nem.exe")) { Remove-Item -LiteralPath $lnk -Force; Step "OK: removed $lnk" }
            else { Step "kept $lnk (it points to $target)" }
        }
    } else { Step "NEM_NO_SHELL_REGISTER: the start menu is not touched" }
    $exe = Join-Path $InstallDir "nem.exe"
    if (-not (Test-Path -LiteralPath $exe)) { Fail "$exe not found; the registry was not touched" }
    $p = Start-Process -FilePath $exe -ArgumentList "--unregister-shell" -PassThru
    $null = $p.Handle
    if (-not $p.WaitForExit(60000)) { $p.Kill(); Fail "--unregister-shell did not finish" }
    if ($p.ExitCode -eq 2) { Step "NEM_NO_SHELL_REGISTER: the registry was not touched" }
    elseif ($p.ExitCode -ne 0) { Fail "--unregister-shell failed (exit $($p.ExitCode))" }
    else { Step "OK: Explorer integration is unregistered" }
    exit 0
}

Step "[1/4] build"
if (-not $NoBuild) {
    & (Get-Process -Id $PID).Path -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "build.ps1") -NoInstall -BuildDir $BuildDir
    if ($LASTEXITCODE -ne 0) { Fail "build failed" }
}

Step "[2/4] check"
$files = [ordered]@{ "nem.exe" = "nem.exe"; "nem-mcp.exe" = "nem-mcp.exe"; "nem-agent.exe" = "nem-agent.exe" }
if (-not (Test-Path -LiteralPath (Join-Path $BuildDir "nem.exe") -PathType Leaf)) { Fail "nem.exe was not built under $BuildDir; nothing installed" }
$macScriptsSource = Join-Path $repo "external\nem.mac\Resources\modes"   # nem.mac のリポジトリの側の今の置き場の名前（docs/spec-sync.md S-79 で scripts に改める）
$builtinFiles = @(Get-ChildItem -LiteralPath $macScriptsSource -File -Filter "*.js" -ErrorAction SilentlyContinue)
if ($builtinFiles.Count -eq 0) { Fail "no built-in JavaScript under $macScriptsSource (git submodule update --init); nothing installed" }
. (Join-Path $root "scripts\copy-builtin-scripts.ps1")
$builtinFiles += @(Get-NemWinBuiltinScripts)   # nem.win が足した built-in（resources\scripts\）
$clash = @($builtinFiles | Group-Object Name | Where-Object { $_.Count -gt 1 })
if ($clash.Count) { Fail "built-in JavaScript names collide: $($clash.Name -join ', '); nothing installed" }
$resourceDir = Join-Path $InstallDir "nem-resources"
$manifest = Join-Path $resourceDir "nem-install-manifest.txt"
# 目録の形は作り直し前の build.ps1 と同じ（見出しの 1 行と scripts\<名前>.js。前の版は modes\<名前>.js で、Remove-LegacyModesDir が移して消す）。前の nem の置き場をそのまま引き継ぐ
$manifestHeader = "# nem.win install manifest v1: files placed by build.ps1 (only these are removed on reinstall)"
if ((Test-Path -LiteralPath $resourceDir) -and -not (Test-Path -LiteralPath $manifest) -and
    @(Get-ChildItem -LiteralPath $resourceDir -Force).Count -gt 0) {
    Fail "$resourceDir has files but was not placed by this script; nothing installed"
}

Step "[3/4] copy -> $InstallDir"
$scriptsDir = Join-Path $resourceDir "scripts"
New-Item -ItemType Directory -Force -Path $scriptsDir | Out-Null
$stamp = (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + $PID
# 前に退けた物は、消せる物だけ消す（自分の名前の物だけ）
# 置き先はほかの道具と共有する。名前がこの形の物だけ
Get-ChildItem -LiteralPath $InstallDir -File -Filter "nem*.deleteme" | Where-Object { $_.Name -match '^(nem|nem-mcp|nem-agent)\.exe\.\d{8}-\d{6}-\d+\.deleteme$' } |
    ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
foreach ($name in $files.Keys) {
    $source = Join-Path $BuildDir $files[$name]
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) { Write-Host "[install] WARN: $($files[$name]) is not built; $name is not installed"; continue }
    $dest = Join-Path $InstallDir $name
    $backup = $null
    try {
        # 起動中の exe は止めない。名前を変えて退けてから置く
        if (Test-Path -LiteralPath $dest -PathType Leaf) { $backup = "$dest.$stamp.deleteme"; [System.IO.File]::Move($dest, $backup) }
        Copy-Item -LiteralPath $source -Destination $dest
    } catch {
        if ($backup -and -not (Test-Path -LiteralPath $dest)) { [System.IO.File]::Move($backup, $dest) }
        Fail "could not copy $name : $($_.Exception.Message)"
    }
    if ($backup) { try { [System.IO.File]::Delete($backup) } catch { } }
    Step "OK: $dest"
}
# built-in の JS。前にこの台本が置いて、上流で無くなった物は消す（nem は *.js を全部読む）
$legacyNames = @()
if (Test-Path -LiteralPath $manifest) {
    foreach ($line in @([System.IO.File]::ReadAllLines($manifest))) {
        # 消してよいのは scripts の直下の .js の名前だけ（目録が壊れていても外は消さない）。前の版の modes\ の行は覚えておく
        if ($line -match '^modes\\([^\\/:*?"<>|]+\.js)$') { $legacyNames += $Matches[1] }
        if ($line -match '^scripts\\([^\\/:*?"<>|]+\.js)$' -and -not ($builtinFiles.Name -contains $Matches[1])) {
            $stale = Join-Path $scriptsDir $Matches[1]
            if (Test-Path -LiteralPath $stale -PathType Leaf) { Remove-Item -LiteralPath $stale -Force; Step "removed stale: $stale" }
        }
    }
}
[System.IO.File]::WriteAllLines($manifest, [string[]](@($manifestHeader) + @($builtinFiles | ForEach-Object { "scripts\" + $_.Name })))
$modifiedBuiltin = @(Copy-NemBuiltinScripts (Join-Path $repo "external\nem.mac") $scriptsDir)
foreach ($n in $modifiedBuiltin) { Write-Host "[install] WARN: $n differs from external\nem.mac HEAD; copied as it is" }
Step "OK: $scriptsDir ($($builtinFiles.Count) files)"
# 前の版が置いた modes\（scripts に一本化した）。移した後に消す。見知らぬ物は消さず知らせる
$leftover = @(Remove-LegacyModesDir $resourceDir (@($legacyNames) + @($builtinFiles | ForEach-Object { $_.Name })))
if ($leftover.Count) { Write-Host "[install] WARN: $resourceDir\modes has files this script did not place (kept; nem does not read that folder): $($leftover -join ', ')" }
elseif ($legacyNames.Count) { Step "migrated: old nem-resources\modes -> scripts (old folder removed)" }
# 自己検査: 置いた物がビルドの物・submodule の物と同じか（SHA-256）。違えば失敗にする
# Get-FileHash は使わない（pwsh から起こした Windows PowerShell 5.1 では見つからないことがある）
function Hash([string]$p) { [Convert]::ToBase64String([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($p))) }
function Same([string]$a, [string]$b) { (Hash $a) -eq (Hash $b) }
foreach ($name in $files.Keys) {
    $source = Join-Path $BuildDir $files[$name]
    if ((Test-Path -LiteralPath $source -PathType Leaf) -and -not (Same $source (Join-Path $InstallDir $name))) { Fail "$name differs from the build" }
}
$builtinBlobs = Get-NemBuiltinBlobs (Join-Path $repo "external\nem.mac")
foreach ($f in $builtinFiles) {
    $placed = Join-Path $scriptsDir $f.Name
    $asBlob = $builtinBlobs.ContainsKey($f.Name) -and (Get-NemBlobId ([IO.File]::ReadAllBytes($placed))) -eq $builtinBlobs[$f.Name]
    if (-not $asBlob -and -not (Same $f.FullName $placed)) { Fail "$($f.Name) differs from its source $($f.FullName)" }
}
Step "OK: installed files match the build (SHA-256)"

Step "[4/4] start menu"
if ($NoShortcut) {
    Step "skipped (-NoShortcut)"
} elseif ($env:NEM_NO_SHELL_REGISTER -and -not $StartMenuDir) {
    # 本物のスタートメニューは USERPROFILE を差し替えても利用者の物になる。守りの印がある時は書く中身を出すだけ
    Step "NEM_NO_SHELL_REGISTER: not written: $(Join-Path ([Environment]::GetFolderPath('Programs')) 'nem.lnk') -> $(Join-Path $InstallDir 'nem.exe')"
} else {
    if (-not $StartMenuDir) { $StartMenuDir = [Environment]::GetFolderPath("Programs") }
    $StartMenuDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($StartMenuDir)
    try {
        New-Item -ItemType Directory -Force -Path $StartMenuDir | Out-Null
        $link = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $StartMenuDir "nem.lnk"))
        $link.TargetPath = Join-Path $InstallDir "nem.exe"
        $link.WorkingDirectory = $env:USERPROFILE
        $link.Description = "nem"
        $link.Save()
        Step "OK: $(Join-Path $StartMenuDir 'nem.lnk')"
    } catch {
        Write-Host "[install] WARN: could not create the start menu shortcut: $($_.Exception.Message)"
    }
}

if (-not (($env:PATH -split ';') | Where-Object { $_.TrimEnd('\') -ieq $InstallDir.TrimEnd('\') })) {
    Write-Host "[install] WARN: $InstallDir is not on PATH"
}
Step "OK: nem installed to $InstallDir"
Step "Claude Code: claude mcp add nem -- $(Join-Path $InstallDir 'nem-mcp.exe')"   # files-state.md §5.1: OK の行と登録の例
exit 0
