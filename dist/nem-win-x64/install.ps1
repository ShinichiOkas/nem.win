# nem.win installer (prebuilt package; no build tools needed).
#   powershell -File install.ps1 [-InstallDir <dir>] [-NoShortcut] [-NoPath] [-StartMenuDir <dir>] [-Uninstall]
# Install dir: 1. -InstallDir  2. environment variable AGENT_INSTALL_DIR  3. %USERPROFILE%\.local\bin
# Places nem.exe, nem-mcp.exe, nem-agent.exe and nem-resources\ (built-in JavaScript), adds the dir to the user PATH,
# and makes a start menu shortcut. Re-running is safe (update in place). A running nem is never stopped:
# its exe is renamed aside (*.deleteme) and the new one is placed; the running copy keeps the old version until restarted.
# Explorer integration ("Open with", context menu, nemac:) is registered by nem itself at its first launch (HKCU); this script does not write it.
# -Uninstall removes what this script placed (exe files, built-in JS listed in the manifest, PATH entry, shortcut) and unregisters the Explorer integration.
# Test switches: -PathRegistryKey (HKCU subkey that holds PATH; default Environment), NEM_NO_SHELL_REGISTER=1 (no registry / real start menu writes by nem).
param(
    [string]$InstallDir = "",
    [switch]$Uninstall,
    [switch]$NoShortcut,
    [switch]$NoPath,
    [string]$StartMenuDir = "",
    [string]$PathRegistryKey = "Environment"
)
$ErrorActionPreference = "Stop"
$pkg = $PSScriptRoot
$script:total = 5
$script:n = 0
function Step([string]$msg) { $script:n++; Write-Host ("[install] [{0}/{1}] {2}" -f $script:n, $script:total, $msg) }
function Info([string]$msg) { Write-Host "[install] $msg" }
function Warn([string]$msg) { Write-Host "[install] WARN: $msg" }
function Fail([string]$msg) { Write-Host "[install] FAIL: $msg"; exit 1 }

if (-not $InstallDir) {
    if ($env:AGENT_INSTALL_DIR) { $InstallDir = $env:AGENT_INSTALL_DIR }
    else { $InstallDir = Join-Path $env:USERPROFILE ".local\bin" }
}
$InstallDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($InstallDir).TrimEnd('\')
$resourceDir = Join-Path $InstallDir "nem-resources"
$scriptsDir = Join-Path $resourceDir "scripts"
$manifestPath = Join-Path $resourceDir "nem-install-manifest.txt"
# Same manifest as the developer install (install.ps1 in the repository): a header line and scripts\<name>.js lines.
$manifestHeader = "# nem.win install manifest v1: files placed by build.ps1 (only these are removed on reinstall)"
$exeNames = @("nem.exe", "nem-mcp.exe", "nem-agent.exe")

function Get-Sha256([string]$path) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try { return ([BitConverter]::ToString($sha.ComputeHash([System.IO.File]::ReadAllBytes($path)))).Replace("-", "").ToLowerInvariant() } finally { $sha.Dispose() }
}
function Same-Dir([string]$a, [string]$b) { return $a.TrimEnd('\') -ieq $b.TrimEnd('\') }

# Processes (nem / nem-mcp / nem-agent) whose exe lives in the install dir. Never stopped.
function Get-RunningFromInstallDir {
    $list = @()
    foreach ($proc in @(Get-Process -Name "nem", "nem-mcp", "nem-agent" -ErrorAction SilentlyContinue)) {
        $path = $null
        try { $path = $proc.Path } catch { }
        if ($path -and (Same-Dir (Split-Path -Parent $path) $InstallDir)) { $list += $proc }
    }
    return $list
}

# Remove a file; when it is in use (a running exe), rename it aside to *.deleteme (Windows allows renaming a running exe). Returns $true if it was renamed (still running).
function Remove-OrRename([string]$path) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { return $false }
    try { [System.IO.File]::Delete($path); return $false } catch { }
    $stamp = (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + $PID
    $aside = "$path.$stamp.deleteme"
    try { [System.IO.File]::Move($path, $aside) } catch { Fail "could not replace $path (in use and could not be renamed): $($_.Exception.Message)" }
    return $true
}
function Clean-Deleteme {
    if (-not (Test-Path -LiteralPath $InstallDir -PathType Container)) { return }
    Get-ChildItem -LiteralPath $InstallDir -File -Filter "nem*.deleteme" | Where-Object { $_.Name -match '^(nem|nem-mcp|nem-agent)\.exe\.\d{8}-\d{6}-\d+\.deleteme$' } |
        ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
}

# --- user PATH (HKCU\<PathRegistryKey>\Path). The raw value is edited as REG_EXPAND_SZ so %VARS% in other entries survive ---
function Normalize-PathEntry([string]$e) { return [Environment]::ExpandEnvironmentVariables($e.Trim()).TrimEnd('\') }
function Get-UserPathKey { return [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($PathRegistryKey) }
function Send-EnvironmentChange {
    if ($PathRegistryKey -ne "Environment") { return }
    Add-Type -Namespace NemPkg -Name Native -MemberDefinition '[DllImport("user32.dll", SetLastError=true, CharSet=CharSet.Auto)] public static extern IntPtr SendMessageTimeout(IntPtr hWnd, uint Msg, UIntPtr wParam, string lParam, uint fuFlags, uint uTimeout, out UIntPtr lpdwResult);' -ErrorAction SilentlyContinue
    $r = [UIntPtr]::Zero
    [void][NemPkg.Native]::SendMessageTimeout([IntPtr]0xffff, 0x1A, [UIntPtr]::Zero, "Environment", 2, 5000, [ref]$r)
}
function Add-ToUserPath([string]$dir) {
    $key = Get-UserPathKey
    try {
        $raw = [string]$key.GetValue("Path", "", [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
        $parts = @($raw -split ';' | Where-Object { $_.Trim() })
        foreach ($p in $parts) { if ((Normalize-PathEntry $p) -ieq $dir.TrimEnd('\')) { return $false } }
        $new = (@($parts) + @($dir)) -join ';'
        $key.SetValue("Path", $new, [Microsoft.Win32.RegistryValueKind]::ExpandString)
    } finally { $key.Close() }
    Send-EnvironmentChange
    return $true
}
function Remove-FromUserPath([string]$dir) {
    $key = Get-UserPathKey
    $removed = $false
    try {
        $raw = [string]$key.GetValue("Path", "", [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
        $parts = @($raw -split ';' | Where-Object { $_.Trim() })
        $keep = @($parts | Where-Object { (Normalize-PathEntry $_) -ine $dir.TrimEnd('\') })
        if ($keep.Count -ne $parts.Count) {
            $key.SetValue("Path", ($keep -join ';'), [Microsoft.Win32.RegistryValueKind]::ExpandString)
            $removed = $true
        }
    } finally { $key.Close() }
    if ($removed) { Send-EnvironmentChange }
    return $removed
}

function Get-ShortcutPath {
    if ($StartMenuDir) { return (Join-Path $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($StartMenuDir) "nem.lnk") }
    if ($env:NEM_NO_SHELL_REGISTER) { return $null }   # test guard: never touch the real start menu
    return (Join-Path ([Environment]::GetFolderPath("Programs")) "nem.lnk")
}

# =====================================================================================================================
if ($Uninstall) {
    $script:total = 4
    Step "running nem check (a running nem is not stopped; its exe is renamed aside)"
    $running = @(Get-RunningFromInstallDir)
    if ($running.Count) { Info "running now: $(($running | ForEach-Object { $_.ProcessName + '.exe (pid ' + $_.Id + ')' }) -join ', '). They keep running until you quit them." }
    else { Info "OK: nothing is running from $InstallDir" }

    Step "unregister Explorer integration and remove the start menu shortcut"
    $exe = Join-Path $InstallDir "nem.exe"
    if (Test-Path -LiteralPath $exe -PathType Leaf) {
        try {
            $p = Start-Process -FilePath $exe -ArgumentList "--unregister-shell" -PassThru
            $null = $p.Handle
            if (-not $p.WaitForExit(60000)) { $p.Kill(); Warn "--unregister-shell did not finish (killed that helper process only)" }
            elseif ($p.ExitCode -eq 2) { Info "NEM_NO_SHELL_REGISTER: the registry was not touched" }
            elseif ($p.ExitCode -ne 0) { Warn "--unregister-shell exited with $($p.ExitCode)" }
            else { Info "OK: Explorer integration is unregistered" }
        } catch { Warn "could not run --unregister-shell: $($_.Exception.Message)" }
    } else { Info "nem.exe not found in $InstallDir; registry not touched" }
    $lnk = Get-ShortcutPath
    if ($lnk -and (Test-Path -LiteralPath $lnk)) {
        $target = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk).TargetPath
        if ($target -ieq (Join-Path $InstallDir "nem.exe")) { Remove-Item -LiteralPath $lnk -Force; Info "OK: removed $lnk" }
        else { Info "kept $lnk (it points to $target)" }
    } else { Info "no start menu shortcut to remove" }

    Step "remove files placed by the installer"
    $renamed = 0
    foreach ($name in $exeNames) {
        $path = Join-Path $InstallDir $name
        if (Test-Path -LiteralPath $path -PathType Leaf) { if (Remove-OrRename $path) { $renamed++ }; Info "removed $path" }
    }
    if (Test-Path -LiteralPath $manifestPath) {
        foreach ($line in @([System.IO.File]::ReadAllLines($manifestPath))) {
            if ($line -match '^scripts\\([^\\/:*?"<>|]+\.js)$') {
                $f = Join-Path $scriptsDir $Matches[1]
                if (Test-Path -LiteralPath $f -PathType Leaf) { Remove-Item -LiteralPath $f -Force }
            }
        }
        Remove-Item -LiteralPath $manifestPath -Force
        foreach ($d in @($scriptsDir, $resourceDir)) {
            if ((Test-Path -LiteralPath $d -PathType Container) -and @(Get-ChildItem -LiteralPath $d -Force).Count -eq 0) { Remove-Item -LiteralPath $d -Force }
        }
        Info "removed the built-in JavaScript listed in the manifest"
    } else { Info "no install manifest in $resourceDir; nem-resources left as it is" }
    if (-not $renamed) { Clean-Deleteme }
    if ($renamed) { Info "$renamed running exe(s) were renamed to *.deleteme; delete them after quitting nem" }

    Step "remove the PATH entry (only when the folder is now empty)"
    $left = @()
    if (Test-Path -LiteralPath $InstallDir -PathType Container) { $left = @(Get-ChildItem -LiteralPath $InstallDir -Force | Where-Object { $_.Name -notlike "nem*.deleteme" }) }
    if ($left.Count -eq 0) {
        if (Remove-FromUserPath $InstallDir) { Info "OK: removed $InstallDir from the user PATH" } else { Info "$InstallDir was not on the user PATH" }
        if ((Test-Path -LiteralPath $InstallDir -PathType Container) -and @(Get-ChildItem -LiteralPath $InstallDir -Force).Count -eq 0) { Remove-Item -LiteralPath $InstallDir -Force }
    } else { Info "kept $InstallDir on PATH: it still holds other files ($($left.Count))" }
    Info "OK: nem is uninstalled from $InstallDir"
    exit 0
}

# =====================================================================================================================
Step "checking this PC (Windows x64, WebView2 runtime)"
$arch = $env:PROCESSOR_ARCHITEW6432
if (-not $arch) { $arch = $env:PROCESSOR_ARCHITECTURE }
if ($arch -ne "AMD64") { Fail "nem.win is x64 only (this PC: $arch)" }
$wv2Clients = "{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
$wv2 = $null
foreach ($k in @("HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\$wv2Clients", "HKLM:\SOFTWARE\Microsoft\EdgeUpdate\Clients\$wv2Clients", "HKCU:\Software\Microsoft\EdgeUpdate\Clients\$wv2Clients")) {
    try { $v = (Get-ItemProperty -LiteralPath $k -ErrorAction Stop).pv; if ($v -and $v -ne "0.0.0.0") { $wv2 = $v; break } } catch { }
}
if ($wv2) { Info "OK: WebView2 runtime $wv2" }
else {
    Warn "WebView2 runtime is not installed. nem runs its JavaScript in WebView2 and will not work without it."
    Warn "  Windows 11 includes it; if it was removed, install the Evergreen runtime: https://developer.microsoft.com/microsoft-edge/webview2/ (or: winget install Microsoft.EdgeWebView2Runtime)"
}

Step "verifying the package (SHA-256 of every file)"
$pkgManifest = Join-Path $pkg "nem-package.txt"
if (-not (Test-Path -LiteralPath $pkgManifest)) { Fail "nem-package.txt not found next to install.ps1; extract the whole zip first" }
$version = ""
$entries = @()
foreach ($line in @([System.IO.File]::ReadAllLines($pkgManifest))) {
    if ($line -match '^# version: (.+)$') { $version = $Matches[1] }
    elseif ($line -match '^([0-9a-f]{64})  (.+)$') { $entries += [pscustomobject]@{ Hash = $Matches[1]; Rel = $Matches[2] } }
}
if ($entries.Count -eq 0) { Fail "nem-package.txt lists no files" }
foreach ($e in $entries) {
    $src = Join-Path $pkg $e.Rel
    if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { Fail "missing in the package: $($e.Rel); extract the whole zip again" }
    if ((Get-Sha256 $src) -ne $e.Hash) { Fail "corrupted: $($e.Rel) does not match nem-package.txt; extract the zip again" }
}
foreach ($name in $exeNames) { if (-not ($entries | Where-Object { $_.Rel -eq $name })) { Fail "$name is not in nem-package.txt" } }
$jsEntries = @($entries | Where-Object { $_.Rel -like "nem-resources\scripts\*.js" })
if ($jsEntries.Count -eq 0) { Fail "no built-in JavaScript in the package" }
Info "OK: $($entries.Count) files verified (package version $version)"

Step "placing files -> $InstallDir"
if ((Test-Path -LiteralPath $resourceDir) -and -not (Test-Path -LiteralPath $manifestPath) -and @(Get-ChildItem -LiteralPath $resourceDir -Force).Count -gt 0) {
    Fail "$resourceDir has files but was not placed by an installer; nothing installed"
}
New-Item -ItemType Directory -Force -Path $InstallDir, $scriptsDir | Out-Null
Clean-Deleteme
$renamedExe = @()
foreach ($name in $exeNames) {
    $dest = Join-Path $InstallDir $name
    if (Remove-OrRename $dest) { $renamedExe += $name }
    Copy-Item -LiteralPath (Join-Path $pkg $name) -Destination $dest
    Info "OK: $dest"
}
# built-in JS: drop what an earlier install placed and this package no longer has, then place the new set
if (Test-Path -LiteralPath $manifestPath) {
    foreach ($line in @([System.IO.File]::ReadAllLines($manifestPath))) {
        if ($line -match '^scripts\\([^\\/:*?"<>|]+\.js)$') {
            $stale = Join-Path $scriptsDir $Matches[1]
            if (-not ($jsEntries | Where-Object { (Split-Path $_.Rel -Leaf) -eq $Matches[1] }) -and (Test-Path -LiteralPath $stale -PathType Leaf)) { Remove-Item -LiteralPath $stale -Force; Info "removed stale: $stale" }
        }
    }
}
[System.IO.File]::WriteAllLines($manifestPath, [string[]](@($manifestHeader) + @($jsEntries | ForEach-Object { "scripts\" + (Split-Path $_.Rel -Leaf) })))
foreach ($e in $jsEntries) { Copy-Item -LiteralPath (Join-Path $pkg $e.Rel) -Destination (Join-Path $scriptsDir (Split-Path $e.Rel -Leaf)) -Force }
Info "OK: $scriptsDir ($($jsEntries.Count) files)"
if ($renamedExe.Count) {
    $running = @(Get-RunningFromInstallDir)
    Info "NOTE: $($renamedExe -join ', ') was running, so the old copy was renamed aside (*.deleteme) and not stopped."
    Info "      Running nem windows keep the old version; quit and start nem again to use the new one. Close nem-mcp clients (e.g. Claude Code) to refresh nem-mcp."
}

Step "checking the placed files and registering (PATH, start menu)"
foreach ($e in $entries) {
    $leaf = Split-Path $e.Rel -Leaf
    $placed = if ($e.Rel -like "nem-resources\scripts\*") { Join-Path $scriptsDir $leaf } else { Join-Path $InstallDir $e.Rel }
    if ($e.Rel -notlike "nem-resources\scripts\*" -and ($exeNames -notcontains $e.Rel)) { continue }   # install.ps1 / bat / manifest etc. are not placed
    if ((Get-Sha256 $placed) -ne $e.Hash) { Fail "$placed differs from the package after copying" }
}
Info "OK: placed files match the package (SHA-256)"
if ($NoPath) { Info "skipped PATH (-NoPath)" }
elseif (Add-ToUserPath $InstallDir) { Info "OK: added $InstallDir to the user PATH (new terminals see it)" }
else { Info "$InstallDir is already on the user PATH" }
if ($NoShortcut) { Info "skipped the start menu shortcut (-NoShortcut)" }
else {
    $lnk = Get-ShortcutPath
    if (-not $lnk) { Info "NEM_NO_SHELL_REGISTER: start menu shortcut not written" }
    else {
        try {
            New-Item -ItemType Directory -Force -Path (Split-Path $lnk -Parent) | Out-Null
            $link = (New-Object -ComObject WScript.Shell).CreateShortcut($lnk)
            $link.TargetPath = Join-Path $InstallDir "nem.exe"
            $link.WorkingDirectory = $env:USERPROFILE
            $link.Description = "nem"
            $link.Save()
            Info "OK: $lnk"
        } catch { Warn "could not create the start menu shortcut: $($_.Exception.Message)" }
    }
}

Step "done"
$shown = [string](Get-Item -LiteralPath (Join-Path $InstallDir "nem.exe")).VersionInfo.ProductVersion
Info "OK: nem $shown installed to $InstallDir"
Info "Start: nem  (new terminal) or the start menu 'nem'. Explorer integration is registered by nem at its first launch."
Info "Claude Code: claude mcp add nem -- $(Join-Path $InstallDir 'nem-mcp.exe')"
Info "Uninstall: uninstall.bat (in this package folder)"
if (-not $wv2) { Warn "WebView2 runtime is missing (see above); install it before starting nem" }
exit 0
