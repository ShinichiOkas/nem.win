# 配布 zip の確かめ（ビルド環境の無い PC での使い方を一時フォルダで通す）。本物の %USERPROFILE%\.local\bin・利用者の PATH・スタートメニュー・
# レジストリ・稼働中の nem には触れない。
#   powershell -File scripts\package-test.ps1 -Zip dist\nem-win-x64-<版>.zip
# 順: 空の一時フォルダへ zip を展開 → install.bat（-InstallDir 一時・-StartMenuDir 一時・PATH は HKCU の試験用の枝）→ 置いた物の確認
#     → 版（exe の版の情報）→ 置いた nem.exe を起動して撮影（scripts\launch-check.ps1。前面・キー入力を奪わない）と nem-mcp の initialize の往復
#     → nem を起動したまま再 install（走っている exe は止めず、名前を変えて退ける）→ uninstall.bat → 何も残らない。終了コード 0=合格・1=失敗
param([Parameter(Mandatory = $true)][string]$Zip, [string]$Png = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$Zip = (Resolve-Path -LiteralPath $Zip).Path
$ps = (Get-Process -Id $PID).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-pkgtest-" + $PID)
$extract = Join-Path $tmp "extract"
$inst = Join-Path $tmp "inst"
$sm = Join-Path $tmp "startmenu"
$regKey = "Software\nem-win-pkgtest-$PID\Environment"
$failures = New-Object System.Collections.Generic.List[string]
function Check([string]$name, [bool]$ok, [string]$detail = "") {
    if ($ok) { Write-Host "PASS $name" } else { $failures.Add($name); Write-Host "FAIL $name"; if ($detail) { Write-Host "  $detail" } }
}
function Get-TestPath {
    $k = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($regKey)
    if (-not $k) { return "" }
    try { return [string]$k.GetValue("Path", "", [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames) } finally { $k.Close() }
}
# install.bat / uninstall.bat を cmd 経由で走らせる（利用者が打つのと同じ）。NEM_NO_SHELL_REGISTER=1 でレジストリ・本物のスタートメニューを守る
function Invoke-Pkg([string]$bat, [string[]]$more) {
    $args2 = @("-InstallDir", "`"$inst`"", "-StartMenuDir", "`"$sm`"", "-PathRegistryKey", "`"$regKey`"") + $more
    $out = & cmd /c ("`"" + (Join-Path $extract $bat) + "`" " + ($args2 -join " ") + " 2>&1")
    $script:lastCode = $LASTEXITCODE
    return ($out -join "`n")
}
$savedNoReg = $env:NEM_NO_SHELL_REGISTER
$env:NEM_NO_SHELL_REGISTER = "1"
$busy = $null
try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    Write-Host "[test] extracting $Zip -> $extract"
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::ExtractToDirectory($Zip, $extract)
    foreach ($f in @("install.bat", "install.ps1", "uninstall.bat", "nem.exe", "nem-mcp.exe", "nem-agent.exe", "nem-package.txt", "nem-resources\scripts")) {
        Check "zip has $f" (Test-Path -LiteralPath (Join-Path $extract $f))
    }
    $batBytes = [System.IO.File]::ReadAllBytes((Join-Path $extract "install.bat"))
    Check "install.bat is ASCII + CRLF" (-not ($batBytes | Where-Object { $_ -gt 127 }) -and ([System.Text.Encoding]::ASCII.GetString($batBytes) -match "`r`n") -and ([System.Text.Encoding]::ASCII.GetString($batBytes) -notmatch "(?<!`r)`n"))
    $psBytes = [System.IO.File]::ReadAllBytes((Join-Path $extract "install.ps1"))
    Check "install.ps1 has a UTF-8 BOM" ($psBytes[0] -eq 0xEF -and $psBytes[1] -eq 0xBB -and $psBytes[2] -eq 0xBF)

    # 1. 新規 install
    $out = Invoke-Pkg "install.bat" @()
    Write-Host $out
    Check "install exit 0" ($script:lastCode -eq 0)
    Check "[n/N] steps are shown" ($out -match '\[1/5\]' -and $out -match '\[5/5\]')
    foreach ($n in @("nem.exe", "nem-mcp.exe", "nem-agent.exe")) { Check "placed $n" (Test-Path -LiteralPath (Join-Path $inst $n)) }
    $jsExtracted = @(Get-ChildItem -LiteralPath (Join-Path $extract "nem-resources\scripts") -Filter *.js).Count
    $jsPlaced = @(Get-ChildItem -LiteralPath (Join-Path $inst "nem-resources\scripts") -Filter *.js).Count
    Check "built-in JavaScript placed ($jsPlaced / $jsExtracted)" ($jsExtracted -gt 0 -and $jsPlaced -eq $jsExtracted)
    Check "manifest placed" (Test-Path -LiteralPath (Join-Path $inst "nem-resources\nem-install-manifest.txt"))
    $pathVal = Get-TestPath
    Check "PATH entry added (user PATH, test registry branch)" ($pathVal -split ';' -contains $inst)
    Check "start menu shortcut" (Test-Path -LiteralPath (Join-Path $sm "nem.lnk"))
    $expected = (Get-Content -LiteralPath (Join-Path $root "version.txt") -TotalCount 1).Trim()
    $shown = [string](Get-Item -LiteralPath (Join-Path $inst "nem.exe")).VersionInfo.ProductVersion
    Write-Host "[test] installed nem.exe version: $shown"
    Check "installed nem.exe version = version.txt ($expected)" ($shown -like "$expected *")
    # 2. 置いた物を起動して撮影・nem-mcp の往復
    if (-not $Png) { $Png = Join-Path $tmp "launch.png" }
    & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "launch-check.ps1") -Exe (Join-Path $inst "nem.exe") -Png $Png
    Check "installed nem.exe starts, shows a window, quits (launch-check)" ($LASTEXITCODE -eq 0)
    # nem-mcp: initialize の往復（launch-check -McpCheck は #133 で落ちるので使わない。標準入力は BOM 無しで渡す）
    $req = Join-Path $tmp "mcp-initialize.json"
    [System.IO.File]::WriteAllText($req, '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"pkgtest","version":"1"}}}' + "`n", (New-Object System.Text.UTF8Encoding $false))
    $mcpOut = (& cmd /c ('"' + (Join-Path $inst "nem-mcp.exe") + '" < "' + $req + '"')) -join "`n"
    $read = [pscustomobject]@{ Result = $mcpOut }
    Write-Host "[test] nem-mcp initialize reply: $($read.Result)"
    Check "installed nem-mcp.exe answers initialize (serverInfo.version = $expected)" ($read.Result -match ('"serverInfo":\{"name":"nem","version":"' + [regex]::Escape($expected) + '\+spec'))
    # 3. 再実行（更新）が安全 — 同じ内容で成功し、PATH は 1 回だけ
    $out = Invoke-Pkg "install.bat" @()
    Check "re-install exit 0" ($script:lastCode -eq 0)
    Check "PATH has the dir once" (@($pathVal -split ';' | Where-Object { $_ -eq $inst }).Count -eq 1 -and @((Get-TestPath) -split ';' | Where-Object { $_ -eq $inst }).Count -eq 1)
    # 4. nem が起動中でも止めず・失敗にせず、名前を変えて退けて置く
    $envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_CLIPBOARD" = "1"; "NEM_NO_ACTIVATE" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
    $saved = @{}
    foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
    try { $busy = Start-Process -FilePath (Join-Path $inst "nem.exe") -WorkingDirectory $tmp -PassThru; $null = $busy.Handle }
    finally { foreach ($k in $envs.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) } }
    Start-Sleep -Milliseconds 2500
    Check "nem is running before the update" (-not $busy.HasExited)
    $out = Invoke-Pkg "install.bat" @()
    Write-Host $out
    Check "update while nem runs: exit 0 (not stopped, not failed)" ($script:lastCode -eq 0)
    Check "running nem was not stopped" (-not $busy.HasExited)
    Check "old exe renamed aside (*.deleteme) and a new nem.exe is in place" (@(Get-ChildItem -LiteralPath $inst -Filter "nem.exe.*.deleteme").Count -ge 1 -and (Test-Path -LiteralPath (Join-Path $inst "nem.exe")))
    Check "the user is told that the running copy keeps the old version" ($out -match 'was running')
    $busy.CloseMainWindow() | Out-Null
    if (-not $busy.WaitForExit(8000)) { Write-Host "[test] the nem this test started did not quit; killing that process only"; $busy.Kill(); $busy.WaitForExit(3000) | Out-Null }
    # 5. 壊れた展開を止める（SHA-256）
    $badRoot = Join-Path $tmp "bad"
    Copy-Item -LiteralPath $extract -Destination $badRoot -Recurse
    $fs = [System.IO.File]::Open((Join-Path $badRoot "nem-mcp.exe"), [System.IO.FileMode]::Append); $fs.WriteByte(0x78); $fs.Close()
    $bad = & cmd /c ("`"" + (Join-Path $badRoot "install.bat") + "`" -InstallDir `"" + (Join-Path $tmp "inst-bad") + "`" -NoShortcut -NoPath 2>&1")
    Check "a corrupted package is refused (exit 1, nothing placed)" ($LASTEXITCODE -eq 1 -and -not (Test-Path -LiteralPath (Join-Path $tmp "inst-bad\nem.exe")))
    # 6. uninstall
    $out = Invoke-Pkg "uninstall.bat" @()
    Write-Host $out
    Check "uninstall exit 0" ($script:lastCode -eq 0)
    Check "uninstall: exe files and nem-resources removed" (-not (Test-Path -LiteralPath (Join-Path $inst "nem.exe")) -and -not (Test-Path -LiteralPath (Join-Path $inst "nem-resources")))
    Check "uninstall: PATH entry removed" (-not ((Get-TestPath) -split ';' -contains $inst))
    Check "uninstall: shortcut removed" (-not (Test-Path -LiteralPath (Join-Path $sm "nem.lnk")))
    Check "uninstall: install dir removed when empty" (-not (Test-Path -LiteralPath $inst) -or @(Get-ChildItem -LiteralPath $inst -Force).Count -eq 0)
} catch {
    $failures.Add("exception: $($_.Exception.Message)"); Write-Host "FAIL exception: $($_.Exception.Message)"
} finally {
    if ($busy -and -not $busy.HasExited) { try { $busy.Kill() } catch { } }
    $env:NEM_NO_SHELL_REGISTER = $savedNoReg
    try { [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKeyTree("Software\nem-win-pkgtest-$PID", $false) } catch { }
    for ($i = 0; $i -lt 5 -and (Test-Path -LiteralPath $tmp); $i++) { try { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction Stop } catch { Start-Sleep -Milliseconds 500 } }
}
if ($failures.Count) { Write-Host "[test] FAIL ($($failures.Count)): $($failures -join ' | ')"; exit 1 }
Write-Host "[test] OK: package install / update / uninstall all passed"
exit 0
