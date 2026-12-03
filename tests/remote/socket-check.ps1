# 外の口と nem-mcp の、本物の口でしか確かめられない必須（remote-mcp.md §2・§3）を、窓なしの nem --drive で確かめる。
# 口は自分の一時フォルダの下（利用者の ~/.nem\nem.sock にはつながない）。外のコマンドは 1 つも走らせない。
#   pwsh -File tests\remote\socket-check.ps1 [-Exe build\nem.exe] [-Slow]
#   -Slow は nem-mcp の受信の待ち（60 秒）を、答えない偽の口で確かめる（1 分余り掛かる）
param([string]$Exe = "", [switch]$Slow)
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path $Exe).Path
$mcp = Join-Path (Split-Path $Exe -Parent) "nem-mcp.exe"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nemk" + $PID)   # AF_UNIX の道は短く
$home_ = Join-Path $tmp "h"
New-Item -ItemType Directory -Force -Path $home_ | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$sockPath = Join-Path $tmp "s.sock"
$script:failed = 0
$script:checked = 0
function Check([string]$name, [bool]$ok, [string]$info = "") {
    $script:checked++
    if ($ok) { Write-Host "PASS $name" } else { $script:failed++; Write-Host "FAIL $name"; if ($info) { Write-Host "  $info" } }
}
# 書き換えを許し、MCP の名前がぶつかる 2 つのコマンド（a.b と a/b はどちらも a_b）を足す
[System.IO.File]::WriteAllText((Join-Path $home_ "init.js"), @'
nem.call("set-option", {name: "remote-allow-write", value: true});
nem.defineCommand("chk.dup", function () { return "dot"; });
nem.defineCommand("chk/dup", function () { return "slash"; });
'@, $utf8)
[System.IO.File]::WriteAllText((Join-Path $home_ "macros.json"), '{"chk.dup":[{"name":"forward-char","args":{}}]}', $utf8)
# 同梱の JS が後で宣言する設定の値（custom.json は JS より先に読むので、宣言まで預かる）
[System.IO.File]::WriteAllText((Join-Path $home_ "custom.json"),
    '{"llm-instructions":"chk-instructions","llm-default-models":{"ollama":"chk-model"},"compilation-error-regexp":"^CHK ([^:]+):([0-9]+)","grep-result-regexp":"^GREP ([^:]+):([0-9]+)"}', $utf8)
$drive = Join-Path $tmp "drive.txt"
[System.IO.File]::WriteAllText($drive, "sleep 25000`n", $utf8)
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
    $s.ReceiveTimeout = 15000
    $s.Connect((New-Object System.Net.Sockets.UnixDomainSocketEndPoint($sockPath)))
    return $s
}
function Send-Line($s, [string]$line) {
    $bytes = $utf8.GetBytes($line + "`n")
    $sent = 0
    while ($sent -lt $bytes.Length) { $sent += $s.Send($bytes, $sent, $bytes.Length - $sent, [System.Net.Sockets.SocketFlags]::None) }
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
function Run-Mcp([string[]]$lines, [int]$waitMs = 20000) {
    $info = New-Object System.Diagnostics.ProcessStartInfo($mcp)
    $info.UseShellExecute = $false
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.StandardOutputEncoding = $utf8
    $p = [System.Diagnostics.Process]::Start($info)
    $bytes = $utf8.GetBytes(($lines -join "`n") + "`n")
    $p.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    $p.StandardInput.Close()
    $reading = $p.StandardOutput.ReadToEndAsync()
    if (-not $p.WaitForExit($waitMs)) { $p.Kill(); throw "nem-mcp が終わりません" }
    return @($reading.Result -split "`n" | Where-Object { $_ })
}
try {
    $app = Start-Process -FilePath $Exe -ArgumentList "--drive", ('"' + $drive + '"'), ('"' + (Join-Path $tmp "out.txt") + '"') -WorkingDirectory $tmp -PassThru
    $null = $app.Handle
    $up = $false
    for ($i = 0; $i -lt 100 -and -not $up; $i++) {
        try { $c = New-Conn; $c.Dispose(); $up = $true } catch { Start-Sleep -Milliseconds 100 }
    }
    Check "口が開く（NEM_SOCKET・AF_UNIX）" $up
    if (-not $up) { throw "口が開きません" }

    $r = Ask '{"id":0,"command":"current-message"}'
    Check "W-21 JS の定義が macros.json のマクロを置き換えたら起動の知らせに出る" ($r -like '*マクロ chk.dup を JS のコマンドが置き換えました*') $r

    $want = @{ "llm-instructions" = '"result":"chk-instructions"'; "llm-default-models" = '"result":{"ollama":"chk-model"}'
        "compilation-error-regexp" = '"result":"^CHK ([^:]+):([0-9]+)"'; "grep-result-regexp" = '"result":"^GREP ([^:]+):([0-9]+)"' }
    $got = @($want.Keys | ForEach-Object { $a = Ask ('{"id":1,"command":"get-option","args":{"name":"' + $_ + '"}}'); if (-not $a.Contains($want[$_])) { "$_ : $a" } })
    Check "JS が宣言する設定 4 つの custom.json の値が起動の後に効く" ($got.Count -eq 0) ($got -join " / ")
    $r = Ask '{"id":1,"command":"save-options"}'
    $custom = [System.IO.File]::ReadAllText((Join-Path $home_ "custom.json"))
    Check "save-options の後も 4 つの値が custom.json に残る" (($r -like '*"ok":true*') -and $custom.Contains("chk-instructions") -and $custom.Contains("chk-model") -and $custom.Contains("^CHK ") -and $custom.Contains("^GREP ")) "$r $custom"
    $r = Ask '{"id":"\u0001nonint:--","command":"point"}'
    $parsed = $false
    try { $null = $r | ConvertFrom-Json; $parsed = $true } catch { }
    Check "§2.3 目印に似た文字列の id でも応答は正しい JSON" $parsed $r

    $others = @(((Get-Acl -LiteralPath $sockPath).Access | ForEach-Object { $_.IdentityReference.Translate([System.Security.Principal.SecurityIdentifier]).Value }) |
        Where-Object { $_ -ne "S-1-5-18" -and $_ -ne [System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value })
    Check "§2.1 口のファイルの ACL は本人と SYSTEM だけ" ($others.Count -eq 0) ($others -join " ")

    # 2 つ目の起動は生きている口を奪わない。長すぎる道はその文言を出して起動を続ける
    function Run-Second([string]$socket, [string]$tag) {
        $steps = Join-Path $tmp "$tag.txt"
        $result = Join-Path $tmp "$tag.out"
        [System.IO.File]::WriteAllText($steps, "sleep 2500`ndump $tag`n", $utf8)
        [Environment]::SetEnvironmentVariable("NEM_SOCKET", $socket)
        try {
            $p = Start-Process -FilePath $Exe -ArgumentList "--drive", ('"' + $steps + '"'), ('"' + $result + '"') -WorkingDirectory $tmp -PassThru
            $null = $p.Handle
            if (-not $p.WaitForExit(15000)) { $p.Kill() }
        } finally { [Environment]::SetEnvironmentVariable("NEM_SOCKET", $sockPath) }
        if (Test-Path -LiteralPath $result) { return [System.IO.File]::ReadAllText($result) }
        return ""
    }
    $second = Run-Second $sockPath "second"
    Check "§2.1 生きている口は奪わず理由を出す" ($second.Contains("外からの口を開けません: ほかの nem が")) $second
    Check "§2.1 先の nem は受け続ける" ((Ask '{"id":9,"command":"point"}') -like '*"ok":true*')
    $long = Join-Path $tmp ("x" * 120)
    $third = Run-Second $long "long"
    Check "§2.1 長すぎる道の文言" ($third.Contains("ソケットのパスが長すぎます")) $third

    $r = Ask '{"id":1,"command":"set-option","args":{"name":"remote-enabled","value":false}}'
    $r2 = Ask '{"id":2,"command":"point"}'
    Check "§2.1 remote-enabled を後から nil にしても口は開いたまま" (($r -like '*"ok":true*') -and ($r2 -like '*"ok":true*')) "$r / $r2"

    foreach ($case in @(@('1.5', 1), @('"3"', 1), @('null', 1))) {
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $r = Ask ('{"id":3,"command":"sleep-for","args":{"seconds":' + $case[0] + '}}')
        $t = $sw.Elapsed.TotalSeconds
        Check ("§2.5 sleep-for の整数でない秒 {0} は 1 秒" -f $case[0]) (($r -like '*"ok":true*') -and $t -ge 0.9 -and $t -lt 1.9) ("{0:N2} 秒 {1}" -f $t, $r)
    }
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $r = Ask '{"id":4,"command":"sleep-for","args":{"seconds":0}}'
    Check "§2.5 sleep-for 0 はすぐ返る" ($sw.Elapsed.TotalSeconds -lt 0.8)

    $r = Ask '{"id":1.5,"command":"sleep-for","args":{"seconds":0}}'
    Check "§2.3 整数でない id をそのまま返す（sleep-for）" ($r -like '*"id":1.5,*' -or $r -like '*"id":1.5}*') $r
    $r = Ask '{"id":[1,"a",{"b":2.5}],"command":"point"}'
    Check "§2.3 配列の id をそのまま返す" ($r -like '*"id":`[1,"a",{"b":2.5}`]*') $r

    $r = Ask 'これは JSON でない'
    Check "§2.3 JSON でない行は id なしの誤り" (($r -like '*JSON が読めません*') -and ($r -notlike '*"id"*')) $r

    # 長い行の上限は無い（推奨: 設けるなら 16 MiB 以上）。17 MiB の 1 行
    $s = New-Conn
    try {
        Send-Line $s ('{"id":5,"command":"point","args":{"x":"' + ("a" * (17MB)) + '"}}')
        $r = Receive-Line $s
        Check "§2.2 17 MiB の 1 行を受けて 1 行で答える" (($r -like '*"id":5*') -and ($r -like '*"ok":false*')) ($r.Substring(0, [Math]::Min(200, $r.Length)))
        Send-Line $s '{"id":6,"command":"point"}'
        Check "§2.2 同じ接続で続けて使える" ((Receive-Line $s) -like '*"id":6,*')
    } finally { $s.Dispose() }

    # 半分の行を送って切る相手がいても、ほかの接続は使える
    $s = New-Conn
    $half = $utf8.GetBytes('{"id":7,"comm')
    $null = $s.Send($half)
    $s.Dispose()
    Check "§2.2 途中で切れた接続があっても、ほかは使える" ((Ask '{"id":8,"command":"point"}') -like '*"ok":true*')

    $out = Run-Mcp @(
        '{"jsonrpc":"2.0","id":1.5,"method":"ping"}',
        '{"jsonrpc":"2.0","id":"s","method":"tools/call","params":{"name":"point"}}',
        '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"chk_dup"}}',
        '{"jsonrpc":"2.0","id":4,"method":"tools/list"}',
        '{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"chk_dup","arguments":{}}}',
        '{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"goto-char","arguments":{"position":1.5}}}',
        '{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"call-command","arguments":{"name":"save-buffers-kill-terminal"}}}',
        '{"jsonrpc":"2.0","id":8,"method":"resources/list"}'
    )
    $by = @{}
    foreach ($l in $out) { $o = $l | ConvertFrom-Json -AsHashtable; $by["$($o.id)"] = @{ line = $l; o = $o } }
    Check "§3.1 整数でない id をそのまま返す（nem-mcp）" ($by.ContainsKey("1.5") -and $by["1.5"].line -like '*"id":1.5,*') ($out -join " | ")
    Check "§3.5 arguments を省くと {}" ($by["s"].o.result.isError -eq $false)
    Check "§3.4 対応表が無ければ受けた名前のまま（chk_dup は定義されていない）" ($by["3"].o.result.isError -eq $true -and $by["3"].o.result.content[0].text -eq "chk_dup は定義されていません") $by["3"].line
    Check "§3.4 変換後の名前がぶつかれば後から来た方" ($by["5"].o.result.content[0].text -eq "slash") $by["5"].line
    Check "§2.3 整数でない引数は nem-mcp 経由でも誤り（黙って捨てない）" ($by["6"].o.result.isError -eq $true -and $by["6"].o.result.content[0].text -eq "goto-char: args が読めません（オブジェクトで、数は整数だけ）") $by["6"].line
    Check "§2.4 nem-mcp 経由でも call-command で never は通らない" ($by["7"].o.result.isError -eq $true -and $by["7"].o.result.content[0].text -eq "save-buffers-kill-terminal は外からは呼べません") $by["7"].line
    Check "§3.1 ほかのメソッドは -32601" ($by["8"].o.error.code -eq -32601)

    # 登録簿の出力は利用者の init.js・macros.json を読まない（conformance.md §1）。同じ NEM_HOME に種を置いたまま出す
    if (-not $app.WaitForExit(40000)) { $app.Kill(); $app.WaitForExit(5000) | Out-Null }
    $appOut = Join-Path $tmp "out.txt"
    $dp = @(Get-DriveRawProblems -Out $(if (Test-Path -LiteralPath $appOut) { [System.IO.File]::ReadAllText($appOut) } else { "" }) -Code $(if ($app.HasExited) { $app.ExitCode } else { $null }))
    Check "§2 本体の台本（nem --drive）が正常に終わる（終了コード 0・step-error なし）" ($dp.Count -eq 0) ($dp -join "; ")
    Check "§2.1 終わると口のファイルが消える" (-not (Test-Path -LiteralPath $sockPath))
    [System.IO.File]::WriteAllText((Join-Path $home_ "macros.json"), '{"chk-macro":[{"name":"forward-char","args":{}}]}', $utf8)
    $reg = Join-Path $tmp "registry.json"
    $dump = Start-Process -FilePath $Exe -ArgumentList "--dump-registry", ('"' + $reg + '"') -WorkingDirectory $tmp -PassThru
    $null = $dump.Handle
    if (-not $dump.WaitForExit(60000)) { $dump.Kill() }
    $text = if (Test-Path -LiteralPath $reg) { [System.IO.File]::ReadAllText($reg) } else { "" }
    Check "conformance §1 登録簿の出力は利用者の init.js・macros.json を読まない" ($text.Contains('"buffer-lines"') -and -not $text.Contains("chk.dup") -and -not $text.Contains("chk-macro"))
    Check "conformance §1 登録簿の出力は口を開かない" (-not (Test-Path -LiteralPath $sockPath))

    # nem-agent は NEM_SOCKET があっても口を開かない（開けば、道の親のディレクトリが出来る）。
    # 知らない提供元で始める前に止まるので、LLM も資格情報も使わない
    $agentDir = Join-Path $tmp "ag"
    [Environment]::SetEnvironmentVariable("NEM_SOCKET", (Join-Path $agentDir "a.sock"))
    try {
        $info = New-Object System.Diagnostics.ProcessStartInfo((Join-Path (Split-Path $Exe -Parent) "nem-agent.exe"))
        $info.UseShellExecute = $false
        $info.RedirectStandardOutput = $true
        $info.StandardOutputEncoding = $utf8
        foreach ($a in $tmp, "x", "nosuch") { $info.ArgumentList.Add($a) }
        $p = [System.Diagnostics.Process]::Start($info)
        $reading = $p.StandardOutput.ReadToEndAsync()
        if (-not $p.WaitForExit(30000)) { $p.Kill() }
        Check "ai.md §7 nem-agent は口を開かない" (($reading.Result -like '*提供元が読めません: nosuch*') -and -not (Test-Path -LiteralPath $agentDir)) $reading.Result
    } finally { [Environment]::SetEnvironmentVariable("NEM_SOCKET", $sockPath) }

    if ($Slow) {
        # 受け付けて何も返さない偽の口。nem-mcp は 60 秒待って「nem から応答がありません」
        $mute = Join-Path $tmp "mute.sock"
        $server = New-Object System.Net.Sockets.Socket([System.Net.Sockets.AddressFamily]::Unix, [System.Net.Sockets.SocketType]::Stream, [System.Net.Sockets.ProtocolType]::Unspecified)
        try {
            $server.Bind((New-Object System.Net.Sockets.UnixDomainSocketEndPoint($mute)))
            $server.Listen(4)
            [Environment]::SetEnvironmentVariable("NEM_SOCKET", $mute)
            $sw = [System.Diagnostics.Stopwatch]::StartNew()
            $out = Run-Mcp @('{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"point"}}') 90000
            $t = $sw.Elapsed.TotalSeconds
            Check "§3.5 受信の待ちは 60 秒で「nem から応答がありません」" (($out -join "") -like '*nem から応答がありません*' -and $t -ge 58 -and $t -lt 75) ("{0:N1} 秒 {1}" -f $t, ($out -join " | "))
        } finally {
            $server.Dispose()
            [Environment]::SetEnvironmentVariable("NEM_SOCKET", $sockPath)
        }
    }
} finally {
    if ($app -and -not $app.HasExited) { if (-not $app.WaitForExit(40000)) { $app.Kill(); $app.WaitForExit(5000) | Out-Null } }
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    for ($i = 0; $i -lt 30 -and (Test-Path -LiteralPath $tmp); $i++) {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $tmp) { Start-Sleep -Milliseconds 500 }
    }
}
Write-Host ("--- socket: {0} / {1} 合格" -f ($script:checked - $script:failed), $script:checked)
if ($script:failed) { exit 1 }
