# nem（作り直し）のインストール。ビルドして、nem.exe と同梱の JS を置き先へ置く。
#   powershell -File next\install.ps1 [-InstallDir <dir>] [-BuildDir <dir>] [-NoBuild] [-Register] [-StartMenuDir <dir>] [-NoShortcut] [-Unregister]
# 置き先: 1. -InstallDir  2. 環境変数 AGENT_INSTALL_DIR  3. %USERPROFILE%\.local\bin
# 置くのは nem.exe・nem-mcp.exe・nem-agent.exe と nem-resources\ だけ。作り直し前の nem が同じ置き先にあれば置き換える。
# レジストリはこの台本では書かない。-Register は印のファイル nem.register を置く: 次の起動から nem が自分で
#   HKCU に「プログラムから開く」・右クリックの項目・nemac:（ほかの nem が持っていれば取らない）を登録し、
#   開いたファイルをジャンプリストの最近に足す（W-24）。印を消せば働かない（書いた登録は残る）。
param(
    [string]$InstallDir = "",
    [string]$BuildDir = "",
    [switch]$NoBuild,
    [switch]$Register,
    [string]$StartMenuDir = "",
    [switch]$NoShortcut,
    [switch]$Unregister
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$repo = Split-Path $root -Parent
function Step([string]$msg) { Write-Host "[install] $msg" }
function Fail([string]$msg) { Write-Host "[install] FAIL: $msg"; exit 1 }

if (-not $InstallDir) {
    if ($env:AGENT_INSTALL_DIR) { $InstallDir = $env:AGENT_INSTALL_DIR }
    else { $InstallDir = Join-Path $env:USERPROFILE ".local\bin" }
}
$InstallDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($InstallDir)
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }
$BuildDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)

# -Unregister: ビルドも配置もしないで、登録を消す（exe と資源は残す）。印・スタートメニュー（この置き先を指す時だけ）・
#   レジストリとジャンプリスト（置いた nem.exe --unregister-shell）。NEM_NO_SHELL_REGISTER の時はレジストリと本物のスタートメニューに触れない
if ($Unregister) {
    $marker = Join-Path $InstallDir "nem.register"
    if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker -Force; Step "OK: removed $marker" }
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
    & (Get-Process -Id $PID).Path -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "build.ps1") -BuildDir $BuildDir
    if ($LASTEXITCODE -ne 0) { Fail "build failed" }
}

Step "[2/4] check"
$files = [ordered]@{ "nem.exe" = "nem.exe"; "nem-mcp.exe" = "nem-mcp.exe"; "nem-agent.exe" = "nem-agent.exe" }
if (-not (Test-Path -LiteralPath (Join-Path $BuildDir "nem.exe") -PathType Leaf)) { Fail "nem.exe was not built under $BuildDir; nothing installed" }
$modesSource = Join-Path $repo "external\nem.mac\Resources\modes"
$modeFiles = @(Get-ChildItem -LiteralPath $modesSource -File -Filter "*.js" -ErrorAction SilentlyContinue)
if ($modeFiles.Count -eq 0) { Fail "no bundled JavaScript under $modesSource (git submodule update --init); nothing installed" }
$resourceDir = Join-Path $InstallDir "nem-resources"
$manifest = Join-Path $resourceDir "nem-install-manifest.txt"
# 目録の形は作り直し前の build.ps1 と同じ（見出しの 1 行と modes\<名前>.js）。前の nem の置き場をそのまま引き継ぐ
$manifestHeader = "# nem.win install manifest v1: files placed by build.ps1 (only these are removed on reinstall)"
if ((Test-Path -LiteralPath $resourceDir) -and -not (Test-Path -LiteralPath $manifest) -and
    @(Get-ChildItem -LiteralPath $resourceDir -Force).Count -gt 0) {
    Fail "$resourceDir has files but was not placed by this script; nothing installed"
}

Step "[3/4] copy -> $InstallDir"
$modesDir = Join-Path $resourceDir "modes"
New-Item -ItemType Directory -Force -Path $modesDir | Out-Null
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
# 同梱の JS。前にこの台本が置いて、上流で無くなった物は消す（nem は *.js を全部読む）
if (Test-Path -LiteralPath $manifest) {
    foreach ($line in @([System.IO.File]::ReadAllLines($manifest))) {
        # 消してよいのは modes の直下の .js の名前だけ（目録が壊れていても外は消さない）
        if ($line -match '^modes\\([^\\/:*?"<>|]+\.js)$' -and -not ($modeFiles.Name -contains $Matches[1])) {
            $stale = Join-Path $modesDir $Matches[1]
            if (Test-Path -LiteralPath $stale -PathType Leaf) { Remove-Item -LiteralPath $stale -Force; Step "removed stale: $stale" }
        }
    }
}
[System.IO.File]::WriteAllLines($manifest, [string[]](@($manifestHeader) + @($modeFiles | ForEach-Object { "modes\" + $_.Name })))
. (Join-Path $root "copy-modes.ps1")
$modifiedModes = @(Copy-NemModes (Join-Path $repo "external\nem.mac") $modesDir)
foreach ($n in $modifiedModes) { Write-Host "[install] WARN: $n differs from external\nem.mac HEAD; copied as it is" }
Step "OK: $modesDir ($($modeFiles.Count) files)"
# 自己検査: 置いた物がビルドの物・submodule の物と同じか（SHA-256）。違えば失敗にする
# Get-FileHash は使わない（pwsh から起こした Windows PowerShell 5.1 では見つからないことがある）
function Hash([string]$p) { [Convert]::ToBase64String([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($p))) }
function Same([string]$a, [string]$b) { (Hash $a) -eq (Hash $b) }
foreach ($name in $files.Keys) {
    $source = Join-Path $BuildDir $files[$name]
    if ((Test-Path -LiteralPath $source -PathType Leaf) -and -not (Same $source (Join-Path $InstallDir $name))) { Fail "$name differs from the build" }
}
$modeBlobs = Get-NemModeBlobs (Join-Path $repo "external\nem.mac")
foreach ($f in $modeFiles) {
    $placed = Join-Path $modesDir $f.Name
    $asBlob = $modeBlobs.ContainsKey($f.Name) -and (Get-NemBlobId ([IO.File]::ReadAllBytes($placed))) -eq $modeBlobs[$f.Name]
    if (-not $asBlob -and -not (Same $f.FullName $placed)) { Fail "$($f.Name) differs from external\nem.mac" }
}
Step "OK: installed files match the build (SHA-256)"
$marker = Join-Path $InstallDir "nem.register"
if ($Register) {
    [System.IO.File]::WriteAllText($marker, "nem registers itself in Explorer at startup while this file exists.`r`n")
    Step "OK: $marker (Explorer integration is registered at the next start)"
}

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
exit 0
