# nem.win のビルドと配置（PowerShell のみ。bash は使わない）
#   CMake configure + build（Release, x64, build/）→ selftest → exe 3 つと同梱の JS を PATH 上の置き先へ配置 → 置き先の nem で自己検査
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

if (-not $NoInstall) {
    $InstallDir = [System.IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($InstallDir))
}
$exeNames = @("nem.exe", "nem-mcp.exe", "nem-agent.exe")

function Fail([string]$msg) { Write-Host "[build] FAIL: $msg"; exit 1 }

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

# ---- 配置 ----
# 置くもの: nem.exe・nem-mcp.exe・nem-agent.exe と、同梱の JS（submodule の external\nem.mac\Resources\modes → 置き先の nem-resources\modes。
#   W-9: 手で写さず、リポジトリに複製を持たず、ビルドのたびにここで置く）。
# 置き先は他の道具と共有する bin フォルダ（既定 ~/.local/bin）なので:
#   - 資産のフォルダの名前は nem-resources（汎用の Resources は他の道具とぶつかる。nem.exe もこの名前だけを exe の隣に探す）
#   - 置いたファイルは nem-resources\nem-install-manifest.txt に記録する。掃除（上流で消えた・名前の変わった JS。nem は *.js を全部読む）は
#     そこに載ったファイルだけを消す。載っていないファイルは消さずに知らせる
#   - nem-resources が印なしで中身を持つ・リンク（junction など）・ファイルのときは、何も書かずに失敗する
#   - 稼働中の nem（nem.exe・nem-mcp.exe・nem-agent.exe）は止めない。使用中でも置けるように、前の版は
#     <名前>.<日時>-<PID>.deleteme に改名してから新しい物を置く（Windows は実行中の exe の名前を変えられる）。
#     配置か自己検査が失敗したら前の版に戻す。消せずに残った *.deleteme は次の配置で消せる物だけ消す（この形の自分の名前だけ）
#   - 置いた後に、置き先の nem.exe 自身に「どこの JS を読み、全部読めるか」を報告させて確かめる（下の自己検査）
function Test-Link([string]$path) {
    return [bool]((Get-Item -LiteralPath $path -Force).Attributes -band [System.IO.FileAttributes]::ReparsePoint)
}

$resourceDir = Join-Path $InstallDir "nem-resources"
$modesDir = Join-Path $resourceDir "modes"
$manifestPath = Join-Path $resourceDir "nem-install-manifest.txt"
$manifestHeader = "# nem.win install manifest v1: files placed by build.ps1 (only these are removed on reinstall)"

Step "install -> $InstallDir"

# 1. 置くものがそろっているか
$exeSources = @{}
foreach ($name in $exeNames) {
    $found = Find-Exe $name
    # nem.exe は WebView2 SDK が無いと作られない（CMake の NEM_HAVE_WEBVIEW2）。そろわない配置はしない
    if (-not $found) { Fail "$name was not built under $buildDir (nem.exe needs the WebView2 SDK: run install.bat); nothing installed" }
    $exeSources[$name] = $found
}
$modesSource = Join-Path $PSScriptRoot "external\nem.mac\Resources\modes"
$modeFiles = @()
if (Test-Path -LiteralPath $modesSource -PathType Container) {
    $modeFiles = @(Get-ChildItem -LiteralPath $modesSource -File | Where-Object { $_.Extension -eq ".js" })
}
if ($modeFiles.Count -eq 0) { Fail "no bundled JavaScript under $modesSource (run: git submodule update --init --recursive); nothing installed" }

# 2. 資産のフォルダが自分の物か
$oldEntries = @()
if (Test-Path -LiteralPath $resourceDir) {
    if (-not (Test-Path -LiteralPath $resourceDir -PathType Container)) { Fail "$resourceDir exists and is not a folder (not placed by nem); nothing installed" }
    if (Test-Link $resourceDir) { Fail "$resourceDir is a link (not placed by nem); nothing installed" }
    if (Test-Path -LiteralPath $manifestPath -PathType Leaf) {
        $lines = @([System.IO.File]::ReadAllLines($manifestPath))
        if ($lines.Count -eq 0 -or $lines[0] -ne $manifestHeader) { Fail "$manifestPath is not a nem manifest; nothing installed" }
        # 消してよいのは modes の直下の .js の名前だけ（記録が壊れていても外は消さない）
        $oldEntries = @($lines | Select-Object -Skip 1 | Where-Object { $_ -match '^modes\\[^\\/:*?"<>|]+\.js$' })
    } elseif (@(Get-ChildItem -LiteralPath $resourceDir -Force).Count -gt 0) {
        Fail "$resourceDir has files but no nem manifest (not placed by nem). Move it away and retry; nothing installed"
    }
    if (Test-Path -LiteralPath $modesDir) {
        if (-not (Test-Path -LiteralPath $modesDir -PathType Container)) { Fail "$modesDir is not a folder; nothing installed" }
        if (Test-Link $modesDir) { Fail "$modesDir is a link; nothing installed" }
    }
}

# 3. 前の配置が残した *.deleteme を、消せる物だけ消す（まだ使用中の物は残す。失敗にしない）
function Remove-OldBackups([string]$dir, [string]$namePattern) {
    if (-not (Test-Path -LiteralPath $dir -PathType Container)) { return }
    $pattern = "^($namePattern)\.\d{8}-\d{6}-\d+\.deleteme$"
    foreach ($old in @(Get-ChildItem -LiteralPath $dir -File -Force | Where-Object { $_.Name -match $pattern })) {
        try { [System.IO.File]::Delete($old.FullName) } catch { }
    }
}
Remove-OldBackups $InstallDir 'nem\.exe|nem-mcp\.exe|nem-agent\.exe'
Remove-OldBackups $resourceDir 'nem-install-manifest\.txt'
Remove-OldBackups $modesDir '[^\\]+\.js'

$stamp = (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + $PID
$journal = New-Object System.Collections.ArrayList   # 触ったファイル（dest）と、前の版を改名した先（backup。無かったら $null）
$newDirs = @(@($modesDir, $resourceDir) | Where-Object { -not (Test-Path -LiteralPath $_) })   # 戻すときに消す（深い順）

function Move-Aside([string]$dest) {
    if (Test-Path -LiteralPath $dest -PathType Container) { throw "$dest is a folder" }
    $backup = $null
    if (Test-Path -LiteralPath $dest -PathType Leaf) {
        $backup = "$dest.$stamp.deleteme"
        [System.IO.File]::Move($dest, $backup)
    }
    [void]$journal.Add(@{ dest = $dest; backup = $backup })
}

function Install-File([string]$source, [string]$dest) {
    Move-Aside $dest
    Copy-Item -LiteralPath $source -Destination $dest
}

# 途中で失敗したら前の版に戻して exit 1
function Fail-Restore([string]$msg) {
    for ($i = $journal.Count - 1; $i -ge 0; $i--) {
        $entry = $journal[$i]
        try {
            if (Test-Path -LiteralPath $entry.dest -PathType Leaf) {
                try { [System.IO.File]::Delete($entry.dest) }
                catch { [System.IO.File]::Move($entry.dest, "$($entry.dest).${stamp}0.deleteme") }   # 新しい版がもう起こされていた
            }
            if ($entry.backup) { [System.IO.File]::Move($entry.backup, $entry.dest) }
        } catch {
            Write-Host "[build] WARN: could not restore $($entry.dest) (previous file: $($entry.backup)) : $($_.Exception.Message)"
        }
    }
    foreach ($dir in $newDirs) {
        if ((Test-Path -LiteralPath $dir -PathType Container) -and @(Get-ChildItem -LiteralPath $dir -Force).Count -eq 0) {
            Remove-Item -LiteralPath $dir -Force -ErrorAction SilentlyContinue
        }
    }
    Fail "$msg (previous version restored)"
}

# 4. exe
try {
    New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
    foreach ($name in $exeNames) {
        $dest = Join-Path $InstallDir $name
        Install-File $exeSources[$name] $dest
        Step "OK: $dest"
    }
} catch {
    Fail-Restore "could not copy to $InstallDir : $($_.Exception.Message)"
}

# 5. 同梱の JS。記録は先に「古い＋新しい」で書く（途中で止まっても次の回に自分の物と分かる）
try {
    New-Item -ItemType Directory -Force -Path $modesDir | Out-Null
    $newEntries = @($modeFiles | ForEach-Object { "modes\" + $_.Name })
    $both = @(@($oldEntries) + @($newEntries) | Sort-Object -Unique)
    $utf8 = New-Object System.Text.UTF8Encoding($false)
    Move-Aside $manifestPath
    [System.IO.File]::WriteAllLines($manifestPath, [string[]](@($manifestHeader) + $both), $utf8)
    foreach ($entry in $oldEntries) {
        if ($newEntries -contains $entry) { continue }
        $stale = Join-Path $resourceDir $entry
        if (Test-Path -LiteralPath $stale -PathType Leaf) {
            Move-Aside $stale
            Step "removed stale: $stale"
        }
    }
    foreach ($file in $modeFiles) { Install-File $file.FullName (Join-Path $modesDir $file.Name) }
    [System.IO.File]::WriteAllLines($manifestPath, [string[]](@($manifestHeader) + $newEntries), $utf8)
    Step "OK: $modesDir ($($modeFiles.Count) files)"
} catch {
    Fail-Restore "could not install the bundled JavaScript into $modesDir : $($_.Exception.Message)"
}
$names = @($modeFiles | ForEach-Object { $_.Name })
foreach ($other in @(Get-ChildItem -LiteralPath $modesDir -File | Where-Object { $_.Extension -eq ".js" -and $names -notcontains $_.Name })) {
    Write-Host "[build] WARN: $($other.FullName) was not placed by nem (kept). nem loads every *.js in this folder; put your own JavaScript in %USERPROFILE%\.nem\init.js"
}

# 6. 自己検査: 置き先の nem.exe を NEM_INSTALL_CHECK で起こす（窓は出ない。起動中の nem には渡らない。~/.nem は読まない）。
#   報告された読み込み元が置き先の nem-resources\modes でなければ不合格（ソースの checkout や NEM_RESOURCES を読んで通ってしまわない）。
$checkRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-check-" + $PID + "-" + [System.Guid]::NewGuid().ToString("N").Substring(0, 8))
$report = Join-Path $checkRoot "report.txt"
$checkEnv = @{ "NEM_INSTALL_CHECK" = $report; "NEM_HOME" = $checkRoot; "NEM_RESOURCES" = $null; "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1" }
$savedEnv = @{}
$checkExit = $null
$reportLines = @()
try {
    New-Item -ItemType Directory -Force -Path $checkRoot | Out-Null
    foreach ($key in $checkEnv.Keys) {
        $savedEnv[$key] = [System.Environment]::GetEnvironmentVariable($key)
        [System.Environment]::SetEnvironmentVariable($key, $checkEnv[$key])
    }
    $process = Start-Process -FilePath (Join-Path $InstallDir "nem.exe") -WorkingDirectory $checkRoot -PassThru
    $null = $process.Handle   # これを読まないと PowerShell 5.1 は終了コードを返さない
    if ($process.WaitForExit(90000)) {
        $checkExit = $process.ExitCode
    } else {
        $process.Kill()   # 自分が起こした検査のプロセスだけを終わらせる
        $process.WaitForExit(5000) | Out-Null
    }
    if (Test-Path -LiteralPath $report) { $reportLines = @([System.IO.File]::ReadAllLines($report, [System.Text.Encoding]::UTF8)) }
} catch {
    Write-Host "[build] WARN: could not run the installed nem.exe : $($_.Exception.Message)"
} finally {
    foreach ($key in $savedEnv.Keys) { [System.Environment]::SetEnvironmentVariable($key, $savedEnv[$key]) }
    Remove-Item -LiteralPath $checkRoot -Recurse -Force -ErrorAction SilentlyContinue
}

$problems = @()
if ($null -eq $checkExit) { $problems += "the installed nem.exe did not finish the check" }
elseif ($checkExit -ne 0) { $problems += "the installed nem.exe returned exit=$checkExit" }
$reportedDir = ""
$loaded = @()
$scriptOk = $false
$resultOk = $false
foreach ($line in $reportLines) {
    $cell = $line.Split("`t")
    if ($cell[0] -eq "modes-dir") { $reportedDir = $cell[1] }
    elseif ($cell[0] -eq "script") { $scriptOk = ($cell[1] -eq "ok") }
    elseif ($cell[0] -eq "result") { $resultOk = ($cell[1] -eq "ok") }
    elseif ($cell[0] -eq "file") {
        if ($cell[2] -eq "ok") { $loaded += $cell[1] } else { $problems += "$($cell[1]): $($cell[2]) $($cell[3])" }
    }
}
if ([string]::IsNullOrEmpty($reportedDir)) {
    $problems += "the installed nem.exe found no bundled JavaScript"
} elseif ([System.IO.Path]::GetFullPath($reportedDir) -ne [System.IO.Path]::GetFullPath($modesDir)) {
    $problems += "the installed nem.exe reads $reportedDir instead of $modesDir"
}
if (-not $scriptOk) { $problems += "JavaScript did not start (WebView2 Runtime)" }
if (-not $resultOk) { $problems += "the check did not report success" }
foreach ($file in $modeFiles) {
    if ($loaded -notcontains $file.Name) { $problems += "$($file.Name) was not loaded" }
    $placed = Join-Path $modesDir $file.Name
    if (-not (Test-Path -LiteralPath $placed -PathType Leaf)) { $problems += "$placed is missing" }
    elseif ([System.Convert]::ToBase64String([System.IO.File]::ReadAllBytes($placed)) -ne
        [System.Convert]::ToBase64String([System.IO.File]::ReadAllBytes($file.FullName))) { $problems += "$placed differs from the submodule" }
}
if ($problems.Count -gt 0) {
    foreach ($problem in $problems) { Write-Host "[build] check: $problem" }
    Fail-Restore "install check failed for $InstallDir"
}
Step "OK: install check ($($modeFiles.Count) bundled JavaScript files loaded from $reportedDir)"

# 7. 前の版を消す。実行中の exe は消せないので残る（次の配置で消す）
$inUse = $false
foreach ($entry in $journal) {
    if (-not $entry.backup) { continue }
    try { [System.IO.File]::Delete($entry.backup) } catch { $inUse = $true }
}
if ($inUse) { Step "起動中の nem は古い版のまま。再起動で新しくなる" }
exit 0
