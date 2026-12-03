# インストーラの試験（files-state.md 5.1）: 稼働中の nem（nem.exe）があれば止めずに致命・置き先の補助プロセス（nem-mcp.exe・nem-agent.exe）は止めて続ける（別の場所のものは止めない）・自己検査が失敗なら配置しない・消してから置く・.deleteme の残骸の掃除。
#   powershell -File tests\install\run.ps1
# 隔離: 置き先・ビルドの場所・NEM_HOME・USERPROFILE・LOCALAPPDATA は out\install-test\<pid> の下。利用者の置き先・インストール済みの nem・~\.nem・稼働中の nem には触れない（止めない）。
# ビルドはしない（-NoBuild・偽のビルドの場所・偽の自己検査の台本）。レジストリ・スタートメニューは触らない（NEM_NO_SHELL_REGISTER・-NoShortcut）。
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $root "scripts\lib\remove-nem-tree.ps1")
$ps = (Get-Process -Id $PID).Path
$work = Join-Path $root ("out\install-test\" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$failed = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") {
    if ($ok) { Write-Host "ok   $name" } else { Write-Host "FAIL $name $detail"; $script:failed++ }
}
function Hash([string]$p) { [Convert]::ToBase64String([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($p))) }

# 偽のビルドの場所（中身は小さい OS の実行ファイルの写し。nem.exe の名前で走らせると sleep する ping になる）
$ping = Join-Path $env:SystemRoot "System32\PING.EXE"
$build = Join-Path $work "build"
New-Item -ItemType Directory -Force -Path $build | Out-Null
foreach ($n in "nem.exe", "nem-mcp.exe", "nem-agent.exe") { Copy-Item -LiteralPath $ping -Destination (Join-Path $build $n) }
$okTest = Join-Path $work "selftest-ok.ps1"
$ngTest = Join-Path $work "selftest-ng.ps1"
Set-Content -LiteralPath $okTest -Value 'param([string]$BuildDir) Write-Host "fake selftest ok"; exit 0' -Encoding UTF8
Set-Content -LiteralPath $ngTest -Value 'param([string]$BuildDir) Write-Host "fake selftest NG"; exit 1' -Encoding UTF8

$saved = @{}
$envs = @{ "NEM_HOME" = (Join-Path $work "nemhome"); "USERPROFILE" = (Join-Path $work "home"); "LOCALAPPDATA" = (Join-Path $work "local"); "NEM_NO_SHELL_REGISTER" = "1" }
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
function Run-Install([string]$dir, [string]$selftest) {
    $o = & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "install.ps1") -InstallDir $dir -BuildDir $build -NoBuild -NoShortcut -SelfTest $selftest 2>&1 | Out-String
    return @{ code = $LASTEXITCODE; out = $o }
}
$dummy = $null; $helpers = @(); $mainP = $null; $agentP = $null; $other = $null
try {
    # 1. 正常: 自己検査が通り、稼働中の nem が無ければ置く（置いた物は build と同じ）。残骸の .deleteme は掃除する
    $d1 = Join-Path $work "bin1"
    New-Item -ItemType Directory -Force -Path $d1 | Out-Null
    $left = Join-Path $d1 "nem.exe.20260101-000000-1.deleteme"
    Set-Content -LiteralPath $left -Value "x"
    $r = Run-Install $d1 $okTest
    Check "1 normal: exit 0" ($r.code -eq 0) $r.out
    Check "1 normal: nem.exe placed" ((Test-Path -LiteralPath (Join-Path $d1 "nem.exe")) -and ((Hash (Join-Path $d1 "nem.exe")) -eq (Hash (Join-Path $build "nem.exe"))))
    Check "1 normal: steps [n/6] and selftest line" (($r.out -match "\[1/6\]") -and ($r.out -match "\[2/6\]") -and ($r.out -match "fake selftest ok") -and ($r.out -match "\[6/6\]"))
    Check "1 normal: .deleteme leftover swept" (-not (Test-Path -LiteralPath $left))
    Check "1 normal: no .deleteme made by the install" (@(Get-ChildItem -LiteralPath $d1 -Filter "*.deleteme").Count -eq 0)

    # 2. 稼働中: 置き先の nem.exe が走っていれば、止めずに致命（exit 非 0・分かる文言）・何も置かない・消さない・走っているものを殺さない
    $d2 = Join-Path $work "bin2"
    New-Item -ItemType Directory -Force -Path $d2 | Out-Null
    $runExe = Join-Path $d2 "nem.exe"
    Copy-Item -LiteralPath $ping -Destination $runExe
    $before = Hash $runExe
    $dummy = Start-Process -FilePath $runExe -ArgumentList "-n", "300", "127.0.0.1" -PassThru -WindowStyle Hidden
    $null = $dummy.Handle
    Start-Sleep -Milliseconds 800
    $r = Run-Install $d2 $okTest
    Check "2 running: exit non-zero" ($r.code -ne 0) $r.out
    Check "2 running: message says it is running and not stopped" (($r.out -match "nem is running") -and ($r.out -match "not stopped"))
    Check "2 running: the running process is still alive" (-not $dummy.HasExited)
    Check "2 running: nem.exe untouched" ((Test-Path -LiteralPath $runExe) -and ((Hash $runExe) -eq $before))
    Check "2 running: nothing else placed (no nem-mcp.exe, no nem-resources, no .deleteme)" ((-not (Test-Path -LiteralPath (Join-Path $d2 "nem-mcp.exe"))) -and (-not (Test-Path -LiteralPath (Join-Path $d2 "nem-resources"))) -and (@(Get-ChildItem -LiteralPath $d2 -Filter "*.deleteme").Count -eq 0))
    Check "2 running: the selftest was not reached" ($r.out -notmatch "fake selftest")
    # 別の場所で走っている nem.exe は、この置き先には関係しない（ここでは d1 へ入れ直せる）
    $r = Run-Install $d1 $okTest
    Check "2b a nem running elsewhere does not block another install dir" ($r.code -eq 0) $r.out
    # 走らせた物が終われば（止めたあと）通る: 自分で起こした偽の物だけを止める
    $dummy.Kill(); $dummy.WaitForExit(10000) | Out-Null
    $r = Run-Install $d2 $okTest
    Check "2c after it quit: install succeeds and replaces by delete-then-place" (($r.code -eq 0) -and ((Hash $runExe) -eq (Hash (Join-Path $build "nem.exe")))) $r.out

    # 4. 補助プロセス（nem-mcp.exe・nem-agent.exe）: 置き先で走っていれば止めて置く。別の置き先で走っているものは止めない。nem.exe も走っていれば致命で、補助も止めない
    $d4 = Join-Path $work "bin4"
    $d5 = Join-Path $work "bin5"
    New-Item -ItemType Directory -Force -Path $d4, $d5 | Out-Null
    $helpers = @()
    foreach ($n in "nem-mcp.exe", "nem-agent.exe") {
        Copy-Item -LiteralPath $ping -Destination (Join-Path $d4 $n)
        $h = Start-Process -FilePath (Join-Path $d4 $n) -ArgumentList "-n", "300", "127.0.0.1" -PassThru -WindowStyle Hidden
        $null = $h.Handle
        $helpers += $h
    }
    Copy-Item -LiteralPath $ping -Destination (Join-Path $d5 "nem-mcp.exe")
    $other = Start-Process -FilePath (Join-Path $d5 "nem-mcp.exe") -ArgumentList "-n", "300", "127.0.0.1" -PassThru -WindowStyle Hidden
    $null = $other.Handle
    Start-Sleep -Milliseconds 800
    $r = Run-Install $d4 $okTest
    Check "4 helpers running: install succeeds" ($r.code -eq 0) $r.out
    Check "4 helpers running: nem-mcp.exe and nem-agent.exe under the install dir were stopped" (($helpers | Where-Object { -not $_.WaitForExit(10000) }).Count -eq 0)
    Check "4 helpers running: the message says they were stopped" ($r.out -match "stopping helper nem-mcp\.exe" -and $r.out -match "stopping helper nem-agent\.exe")
    Check "4 helpers running: the files are replaced by the build" ((Hash (Join-Path $d4 "nem-mcp.exe")) -eq (Hash (Join-Path $build "nem-mcp.exe")))
    Check "4 helpers running: a nem-mcp.exe running in another dir is untouched" (-not $other.HasExited)
    # 本体も走っていれば致命（補助も止めない・何も置かない）
    $d6 = Join-Path $work "bin6"
    New-Item -ItemType Directory -Force -Path $d6 | Out-Null
    Copy-Item -LiteralPath $ping -Destination (Join-Path $d6 "nem.exe")
    Copy-Item -LiteralPath $ping -Destination (Join-Path $d6 "nem-agent.exe")
    $mainP = Start-Process -FilePath (Join-Path $d6 "nem.exe") -ArgumentList "-n", "300", "127.0.0.1" -PassThru -WindowStyle Hidden
    $null = $mainP.Handle
    $agentP = Start-Process -FilePath (Join-Path $d6 "nem-agent.exe") -ArgumentList "-n", "300", "127.0.0.1" -PassThru -WindowStyle Hidden
    $null = $agentP.Handle
    Start-Sleep -Milliseconds 800
    $r = Run-Install $d6 $okTest
    Check "4b nem.exe and a helper running: fatal, nothing stopped" (($r.code -ne 0) -and ($r.out -match "nem is running") -and (-not $mainP.HasExited) -and (-not $agentP.HasExited)) $r.out
    foreach ($x in @($mainP, $agentP, $other)) { if ($x -and -not $x.HasExited) { $x.Kill(); $x.WaitForExit(10000) | Out-Null } }
    # 3. 自己検査が失敗: 致命（exit 非 0）・配置しない（新しい置き先に何も置かれない）・ビルドへ進まない
    $d3 = Join-Path $work "bin3"
    $r = Run-Install $d3 $ngTest
    Check "3 selftest fails: exit non-zero" ($r.code -ne 0) $r.out
    Check "3 selftest fails: message" ($r.out -match "selftest failed")
    Check "3 selftest fails: nothing placed" ((-not (Test-Path -LiteralPath (Join-Path $d3 "nem.exe"))) -and (-not (Test-Path -LiteralPath (Join-Path $d3 "nem-resources"))))
    # 既にある置き先も、自己検査が失敗なら変わらない
    $old = Hash (Join-Path $d1 "nem.exe")
    Set-Content -LiteralPath (Join-Path $d1 "marker.txt") -Value "m"
    Copy-Item -LiteralPath (Join-Path $env:SystemRoot "System32\whoami.exe") -Destination (Join-Path $build "nem.exe") -Force
    $r = Run-Install $d1 $ngTest
    Check "3b selftest fails: an existing install is not replaced" (($r.code -ne 0) -and ((Hash (Join-Path $d1 "nem.exe")) -eq $old))
    # 自己検査の台本が無ければ致命
    $r = Run-Install $d3 (Join-Path $work "no-such-selftest.ps1")
    Check "3c missing selftest script: fatal" (($r.code -ne 0) -and ($r.out -match "selftest script not found"))
} finally {
    if ($dummy -and -not $dummy.HasExited) { $dummy.Kill(); $dummy.WaitForExit(10000) | Out-Null }
    foreach ($x in @($helpers) + @($mainP, $agentP, $other)) { if ($x -and -not $x.HasExited) { $x.Kill(); $x.WaitForExit(10000) | Out-Null } }
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    $null = Remove-NemTree $work
}
if ($failed) { Write-Host "FAIL install test: $failed"; exit 1 }
Write-Host "OK install test"
exit 0
