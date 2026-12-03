# pattern を渡す grep の非同期（追跡表 S-29・remote-mcp.md §2.5・features.md §3）を、本物の口（AF_UNIX）と偽の子で確かめる。
# 外の口からの grep が応答を保留して、待つあいだに主スレッドが他の要求・打鍵に応じ（固まらない）、終わり（時間切れ）で返り、
# 同時 2 本が独立に走り（再入）、C-g で取り消せることを調べる。口は自分の一時フォルダの下。外のコマンドは 1 つも走らせない（子は偽）。
#   pwsh -File tests\remote\grep-async-check.ps1 [-Exe build\nem.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path $Exe).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nemg" + $PID)   # AF_UNIX の道は短く
$home_ = Join-Path $tmp "h"
$proj = Join-Path $tmp "proj"
New-Item -ItemType Directory -Force -Path $home_, $proj | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText((Join-Path $proj "f.txt"), "TODO zero`nTODO one`n", $utf8)
$sockPath = Join-Path $tmp "s.sock"
$script:failed = 0
$script:checked = 0
function Check([string]$name, [bool]$ok, [string]$info = "") {
    $script:checked++
    if ($ok) { Write-Host "PASS $name" } else { $script:failed++; Write-Host "FAIL $name"; if ($info) { Write-Host "  $info" } }
}
[System.IO.File]::WriteAllText((Join-Path $home_ "init.js"), 'nem.call("set-option", {name: "remote-allow-write", value: true});', $utf8)
# 偽の子: 3 本とも止めるまで終わらない（hold）。1・2 本目は時間切れで、3 本目は C-g で終わる。go ができたら C-g を打つ
$go = Join-Path $tmp "go"
$done = Join-Path $tmp "done"
$drive = Join-Path $tmp "drive.txt"
[System.IO.File]::WriteAllText($drive, @"
fake 0 hold f.txt:2:TODO one\n
fake 0 hold f.txt:2:TODO one\n
fake 0 hold f.txt:2:TODO one\n
waitfile $go
key C-g
sleep 800
waitfile $done
dump end
"@, $utf8)
$envs = @{ "NEM_HOME" = $home_; "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "l"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"
    "NEM_SHELL_OFFSCREEN" = "1"; "NEM_SOCKET" = $sockPath }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $repo "scripts\lock.ps1")
. (Join-Path $repo "scripts\lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
$lock = Enter-NemLock
$app = $null
function New-Conn {
    $s = New-Object System.Net.Sockets.Socket([System.Net.Sockets.AddressFamily]::Unix, [System.Net.Sockets.SocketType]::Stream, [System.Net.Sockets.ProtocolType]::Unspecified)
    $s.ReceiveTimeout = 20000
    $s.Connect((New-Object System.Net.Sockets.UnixDomainSocketEndPoint($sockPath)))
    return $s
}
function Send-Line($s, [string]$line) {
    $bytes = $utf8.GetBytes($line + "`n")
    $null = $s.Send($bytes)
}
function Receive-Line($s) {
    $all = New-Object System.IO.MemoryStream
    $one = New-Object byte[] 1
    while ($true) {
        if ($s.Receive($one) -le 0) { break }
        if ($one[0] -eq 10) { break }
        $all.WriteByte($one[0])
    }
    return $utf8.GetString($all.ToArray())
}
function Ask([string]$line) {
    $s = New-Conn
    try { Send-Line $s $line; return Receive-Line $s } finally { $s.Dispose() }
}
$grepArgs = (@{ pattern = "TODO"; directory = $proj } | ConvertTo-Json -Compress)
try {
    $app = Start-Process -FilePath $Exe -ArgumentList "--drive", ('"' + $drive + '"'), ('"' + (Join-Path $tmp "out.txt") + '"') -WorkingDirectory $tmp -PassThru
    $null = $app.Handle
    $up = $false
    for ($i = 0; $i -lt 100 -and -not $up; $i++) {
        try { $c = New-Conn; $c.Dispose(); $up = $true } catch { Start-Sleep -Milliseconds 100 }
    }
    Check "口が開く" $up
    if (-not $up) { throw "口が開きません" }
    $r = Ask '{"id":1,"command":"set-option","args":{"name":"shell-command-timeout","value":2}}'
    Check "shell-command-timeout を 2 にする" ($r -like '*"ok":true*') $r

    # 同時 2 本（再入）: 別の接続から続けて呼ぶ。どちらも保留され、待つあいだに別の要求へ答える（主スレッドが固まらない）
    $a = New-Conn
    $b = New-Conn
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    Send-Line $a ('{"id":"A","command":"grep","args":' + $grepArgs + '}')
    Send-Line $b ('{"id":"B","command":"grep","args":' + $grepArgs + '}')
    Start-Sleep -Milliseconds 400
    $lat = [System.Diagnostics.Stopwatch]::StartNew()
    $r = Ask '{"id":2,"command":"current-message"}'
    $lat.Stop()
    Check "S-29 待つあいだも主スレッドは別の要求に答える" (($r -like '*"ok":true*') -and $lat.Elapsed.TotalSeconds -lt 1.0 -and $sw.Elapsed.TotalSeconds -lt 1.9) ("{0:N2} 秒 {1}" -f $lat.Elapsed.TotalSeconds, $r)
    $ra = Receive-Line $a
    $rb = Receive-Line $b
    $t = $sw.Elapsed.TotalSeconds
    Check "S-29 grep は終わる（時間切れ）まで応答を保留する" ($t -ge 1.8) ("{0:N2} 秒" -f $t)
    foreach ($pair in @(@("A", $ra), @("B", $rb))) {
        $line = $pair[1]
        Check ("S-29 同時 2 本の {0} は独立に時間切れで返る" -f $pair[0]) (($line -like ('*"id":"' + $pair[0] + '"*')) -and ($line -like '*"ok":true*') -and ($line -like '*f.txt:2:TODO one*') -and ($line -like '*時間切れ: 2 秒で止めました*')) $line
    }
    $a.Dispose(); $b.Dispose()

    # C-g で取り消す: 保留された grep が誤り「grep: 取り消されました」で返る
    $r = Ask '{"id":3,"command":"set-option","args":{"name":"shell-command-timeout","value":30}}'
    $c = New-Conn
    Send-Line $c ('{"id":"C","command":"grep","args":' + $grepArgs + '}')
    Start-Sleep -Milliseconds 500
    $r = Ask '{"id":4,"command":"current-message"}'
    Check "S-29 取り消す前の待ちのあいだも別の要求に答える" ($r -like '*"ok":true*') $r
    [System.IO.File]::WriteAllText($go, "go")
    $rc = Receive-Line $c
    $c.Dispose()
    Check "S-29 C-g で保留中の grep が取り消される（誤り）" (($rc -like '*"id":"C"*') -and ($rc -like '*"ok":false*') -and ($rc -like '*grep: 取り消されました*')) $rc
    $r = Ask '{"id":5,"command":"buffer-lines","args":{"buffer":"*grep*"}}'
    Check "S-29 取り消した後の *grep* に Grep interrupted" ($r -like '*Grep interrupted*') $r
    [System.IO.File]::WriteAllText($done, "done")
    if (-not $app.WaitForExit(40000)) { $app.Kill(); $app.WaitForExit(5000) | Out-Null }
    $appOut = Join-Path $tmp "out.txt"
    $dp = @(Get-DriveRawProblems -Out $(if (Test-Path -LiteralPath $appOut) { [System.IO.File]::ReadAllText($appOut) } else { "" }) -Code $(if ($app.HasExited) { $app.ExitCode } else { $null }))
    Check "本体の台本（nem --drive）が正常に終わる（終了コード 0・step-error なし）" ($dp.Count -eq 0) ($dp -join "; ")
} finally {
    if ($app -and -not $app.HasExited) { if (-not $app.WaitForExit(40000)) { $app.Kill(); $app.WaitForExit(5000) | Out-Null } }
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    for ($i = 0; $i -lt 30 -and (Test-Path -LiteralPath $tmp); $i++) {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $tmp) { Start-Sleep -Milliseconds 500 }
    }
}
Write-Host ("--- grep-async: {0} / {1} 合格" -f ($script:checked - $script:failed), $script:checked)
if ($script:failed) { exit 1 }
