# nem.win のインストール。ビルドして、nem.exe と built-in の JS を置き先へ置く。
#   powershell -File install.ps1 [-InstallDir <dir>] [-BuildDir <dir>] [-NoBuild] [-SelfTest <script>] [-StartMenuDir <dir>] [-NoShortcut] [-Unregister]
# 置き先: 1. -InstallDir  2. 環境変数 AGENT_INSTALL_DIR  3. %USERPROFILE%\.local\bin
# 置くのは nem.exe・nem-mcp.exe・nem-agent.exe と nem-resources\ だけ。作り直し前の nem が同じ置き先にあれば、消してから置く（上書きしない）。
# 順: [1] 稼働中の nem があれば止めずに致命（置き先の補助プロセス nem-mcp・nem-agent は止めて続ける）→[2] 自己検査（scripts\selftest.ps1）→ [3] ビルド → [4] 確かめ → [5] 置く → [6] スタートメニュー（仕様 files-state.md 5.1）
# レジストリはこの台本では書かない。nem は起動の時に自分で HKCU に「プログラムから開く」・右クリックの項目・nemac:
#   （nem.exe でない exe が持っていれば取らない）を登録し、開いたファイルをジャンプリストの最近に足す（W-24）。
#   止めるのは環境変数 NEM_NO_SHELL_REGISTER。
param(
    [string]$InstallDir = "",
    [string]$BuildDir = "",
    [switch]$NoBuild,
    [string]$SelfTest = "",   # 自己検査の台本（既定 scripts\selftest.ps1。試験が偽の台本に差し替えるための口）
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

Step "[1/6] running nem check (files-state.md 5.1: a running nem is never stopped and is fatal; the helpers nem-mcp.exe and nem-agent.exe under the install dir are stopped)"
# 稼働中の nem（置き先の nem.exe を実行中のプロセス）があれば、止めずに致命で終える（利用者が作業中かもしれない）。何も作らず・何も置かず・何も消さない。
# 補助プロセス（置き先の nem-mcp.exe・nem-agent.exe。Claude Code などのクライアントや本体が起こす。使用中の実行ファイルは消せない）は、止めて先へ進む。
# 見るのは置き先の実行ファイルのパスと一致するものだけ（別の場所の nem・nem-mcp は関係なく、止めない）
$running = @()
$helpers = @()
foreach ($proc in @(Get-Process -Name "nem", "nem-mcp", "nem-agent" -ErrorAction SilentlyContinue)) {
    $path = $null
    try { $path = $proc.Path } catch { }
    if (-not ($path -and ((Split-Path -Parent $path).TrimEnd('\') -ieq $InstallDir.TrimEnd('\')))) { continue }
    if ($proc.ProcessName -eq "nem") { $running += "$($proc.ProcessName).exe (pid $($proc.Id))" } else { $helpers += $proc }
}
if ($running.Count) {
    Fail "nem is running from $InstallDir : $($running -join ', '). It is not stopped. Quit it and run the install again; nothing was built or installed"
}
foreach ($helper in $helpers) {
    Step "stopping helper $($helper.ProcessName).exe (pid $($helper.Id)) under $InstallDir"
    try { Stop-Process -Id $helper.Id -Force -ErrorAction Stop } catch { }
    if (-not $helper.WaitForExit(15000)) { Fail "could not stop $($helper.ProcessName).exe (pid $($helper.Id)); nothing was built or installed" }
}
Step "OK: no running nem under $InstallDir$(if ($helpers.Count) { " ($($helpers.Count) helper process(es) stopped)" })"

Step "[2/6] selftest (the install is stopped when it fails; nothing is placed)"
# 自己検査（selftest 相当。scripts\selftest.ps1: 窓も要らない単体の確かめ 3 種を作って走らせる）を通してからビルドし、置く。失敗なら配置しない・致命
if (-not $SelfTest) { $SelfTest = Join-Path $root "scripts\selftest.ps1" }
if (-not (Test-Path -LiteralPath $SelfTest -PathType Leaf)) { Fail "selftest script not found: $SelfTest; nothing installed" }
& (Get-Process -Id $PID).Path -NoProfile -ExecutionPolicy Bypass -File $SelfTest -BuildDir $BuildDir
if ($LASTEXITCODE -ne 0) { Fail "selftest failed (exit $LASTEXITCODE); nothing built or installed" }
Step "OK: selftest passed"

Step "[3/6] build"
if (-not $NoBuild) {
    & (Get-Process -Id $PID).Path -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "build.ps1") -NoInstall -BuildDir $BuildDir
    if ($LASTEXITCODE -ne 0) { Fail "build failed" }
}

Step "[4/6] check"
$files = [ordered]@{ "nem.exe" = "nem.exe"; "nem-mcp.exe" = "nem-mcp.exe"; "nem-agent.exe" = "nem-agent.exe" }
if (-not (Test-Path -LiteralPath (Join-Path $BuildDir "nem.exe") -PathType Leaf)) { Fail "nem.exe was not built under $BuildDir; nothing installed" }
$macScriptsSource = Join-Path $repo "external\nem.mac\Resources\scripts"   # nem.mac のリポジトリの側の置き場の名前（pin 935f011 から scripts。以前は modes。docs/spec-sync.md S-79）
. (Join-Path $root "scripts\copy-builtin-scripts.ps1")
# 名前は nem.mac の pin の物（作業ツリーでなく。Copy-NemBuiltinScripts が pin の blob から写す）
try { $pinBlobs = Get-NemBuiltinBlobs (Join-Path $repo "external\nem.mac") } catch { Fail "$($_.Exception.Message); nothing installed" }
$builtinFiles = @($pinBlobs.Keys | Where-Object { $_ -like "*.js" } | Sort-Object | ForEach-Object { [pscustomobject]@{ Name = $_; FullName = (Join-Path $macScriptsSource $_) } })
if ($builtinFiles.Count -eq 0) { Fail "no built-in JavaScript in the pinned nem.mac commit (git submodule update --init); nothing installed" }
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

Step "[5/6] copy -> $InstallDir"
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
    try {
        # 上書きでなく、消してから置く（files-state.md 5.1）。稼働中の物は [1/6] で致命にしてあるので、ここで消せないのは想定外（失敗にする）
        if (Test-Path -LiteralPath $dest -PathType Leaf) { [System.IO.File]::Delete($dest) }
        Copy-Item -LiteralPath $source -Destination $dest
    } catch {
        Fail "could not replace $name (is it in use?): $($_.Exception.Message)"
    }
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

Step "[6/6] start menu"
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
