# 起動の口の確かめ（files-state §1.8・§4）: 画面の外・非アクティブの nem を隔離して起こし、2 つ目の起動の受け渡し・
# +行・nemac:// を、外の口（NEM_HOME\nem.sock の読むだけのコマンド）で見る。利用者の ~/.nem・レジストリ・クリップボードに触れない。
#   powershell -File scripts\open-test.ps1 [-Exe build\nem.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path $Exe).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nemo-" + $PID)   # AF_UNIX の道は短く
$home_ = Join-Path $tmp "h"
$work = Join-Path $tmp "w"
New-Item -ItemType Directory -Force -Path $home_, $work, (Join-Path $work "sub dir") | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$lines = (1..30 | ForEach-Object { "line $_ abcdef" }) -join "`n"
foreach ($n in "a.txt", "b.txt", "sub dir\日本語 c.txt") { [System.IO.File]::WriteAllText((Join-Path $work $n), $lines + "`n", $utf8) }
$script:failed = 0
$script:checked = 0
function Check([string]$name, [bool]$ok, [string]$info = "") {
    $script:checked++
    if (-not $ok) { $script:failed++; Write-Host "FAIL $name"; if ($info) { Write-Host "  $info" } }
}
$envs = @{ "NEM_HOME" = $home_; "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "l"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"
    "NEM_SHELL_OFFSCREEN" = "1"; "NEM_NO_ACTIVATE" = "1"; "NEM_TEST_HANDOFF" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
foreach ($k in "NEM_SNAPSHOT", "NEM_SOCKET") { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $null) }
. (Join-Path $PSScriptRoot "lock.ps1")
$lock = Enter-NemLock
$first = $null
function Ask([string]$command, [hashtable]$arguments = @{}) {
    $sock = New-Object System.Net.Sockets.Socket([System.Net.Sockets.AddressFamily]::Unix, [System.Net.Sockets.SocketType]::Stream, [System.Net.Sockets.ProtocolType]::Unspecified)
    try {
        $sock.ReceiveTimeout = 10000
        $sock.Connect((New-Object System.Net.Sockets.UnixDomainSocketEndPoint((Join-Path $home_ "nem.sock"))))
        $req = (@{ id = 1; command = $command; args = $arguments } | ConvertTo-Json -Compress -Depth 5) + "`n"
        $null = $sock.Send($utf8.GetBytes($req))
        $buf = New-Object byte[] 65536
        $all = New-Object System.IO.MemoryStream
        do {
            $n = $sock.Receive($buf)
            if ($n -le 0) { break }
            $all.Write($buf, 0, $n)
        } while ($buf[$n - 1] -ne 10)
        return ($utf8.GetString($all.ToArray()) | ConvertFrom-Json -AsHashtable)
    } finally { $sock.Dispose() }
}
function Where-Now {
    $w = (Ask "window-list").result | Where-Object { $_.selected } | Select-Object -First 1
    $line = (Ask "buffer-info").result
    return @{ buffer = $w.buffer; point = [int]$w.point; info = $line }
}
# 行 L（1 始まり）桁 C（1 始まり）の位置
function Pos-Of([int]$line, [int]$column) {
    $p = 0
    for ($i = 1; $i -lt $line; $i++) { $p += ("line $i abcdef").Length + 1 }
    return $p + $column - 1
}
function Start-Second([string[]]$argList) {
    $quoted = @($argList | ForEach-Object { '"' + $_ + '"' })
    $p = if ($quoted.Count) { Start-Process -FilePath $Exe -ArgumentList $quoted -WorkingDirectory $work -PassThru } else { Start-Process -FilePath $Exe -WorkingDirectory $work -PassThru }
    $null = $p.Handle
    if (-not $p.WaitForExit(15000)) { $p.Kill(); return -1 }
    Start-Sleep -Milliseconds 700
    return $p.ExitCode
}
try {
    # init.js の find-file-hook は、起動の引数で開くファイルにも効く（引数のファイルは init.js の後に開く・§1.3 の 7）
    [System.IO.File]::WriteAllText((Join-Path $home_ "init.js"), 'nem.addHook("find-file-hook", "m", function () { nem.setOption("fill-column", 12, true); });', $utf8)
    # 1) 最初の起動: nem +3 a.txt（起動の最後に開く）
    $first = Start-Process -FilePath $Exe -ArgumentList '"+3"', '"a.txt"' -WorkingDirectory $work -PassThru
    $null = $first.Handle
    $up = $false
    for ($i = 0; $i -lt 100; $i++) {
        Start-Sleep -Milliseconds 200
        if (Test-Path -LiteralPath (Join-Path $home_ "nem.sock")) {
            try { if ((Where-Now).buffer -eq "a.txt") { $up = $true; break } } catch { }
        }
    }
    Check "first instance opens +3 a.txt and nem.sock" $up
    if ($up) {
        $n = Where-Now
        Check "+3 puts point at line 3" ($n.point -eq (Pos-Of 3 1)) ("point " + $n.point)
        $fc = (Ask "get-option" @{ name = "fill-column" }).result
        Check "command line files open after init.js (its find-file-hook applies)" ($fc -eq 12) "fill-column $fc"
        # 2) 2 つ目の起動は渡して終わる。+N は直後の 1 つだけ。相対はコマンドの場所から
        $code = Start-Second @("+2", "b.txt", "--", "new-file.txt")
        Check "second instance exits 0" ($code -eq 0) "exit $code"
        $bad = Start-Second @("-flag", "unknown-option-file.txt")
        Check "unknown option: exit 2 and nothing opened (cli.md 6.2)" ($bad -eq 2) "exit $bad"
        $n = Where-Now
        Check "missing file becomes a buffer, last one shown" ($n.buffer -eq "new-file.txt" -and $n.point -eq 0) ($n.buffer + " " + $n.point)
        $names = @((Ask "buffer-list").result | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.name } })
        Check "b.txt opened, -flag not (cli.md: an unknown option is an error, nothing opened)" (($names -contains "b.txt") -and -not ($names -contains "-flag") -and -not ($names -contains "unknown-option-file.txt")) ($names -join ",")
        Check "missing file not created" (-not (Test-Path -LiteralPath (Join-Path $work "new-file.txt")))
        # 2b) -l・-f・--eval・--chdir の取り次ぎ（cli.md §2・§7・#135）。起動中の nem が、並べた順に実行する（登録簿のコマンドを呼ぶだけ）
        $wslash = $work.Replace([string][char]92, '/')
        [System.IO.File]::WriteAllText((Join-Path $work "load-me.js"), "nem.call('find-file', {path: '$wslash/loaded-by-l.txt'});", $utf8)
        $code = Start-Second @("-l", "load-me.js")
        Check "-l: exit 0" ($code -eq 0) "exit $code"
        $names = @((Ask "buffer-list").result | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.name } })
        Check "-l: load-file ran the JS (relative path from the typed directory)" ($names -contains "loaded-by-l.txt") ($names -join ",")
        $code = Start-Second @("a.txt", "--eval", "nem.call('find-file', {path: '$wslash/ord-eval.txt'})", "b.txt")
        $n = Where-Now
        $names = @((Ask "buffer-list").result | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.name } })
        Check "--eval: ran (file, eval, file in the order given; the last file is shown)" (($names -contains "ord-eval.txt") -and $n.buffer -eq "b.txt") ($names -join "," + " / " + $n.buffer)
        $code = Start-Second @("--execute=nem.call('find-file', {path: '$wslash/ord-execute.txt'})")
        $names = @((Ask "buffer-list").result | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.name } })
        Check "--execute is the same as --eval" ($names -contains "ord-execute.txt") ($names -join ",")
        $null = Start-Second @("+5", "b.txt")
        $code = Start-Second @("-f", "beginning-of-buffer")
        $n = Where-Now
        Check "-f: the named command ran without arguments (beginning-of-buffer)" ($code -eq 0 -and $n.buffer -eq "b.txt" -and $n.point -eq 0) ("exit $code $($n.buffer) $($n.point)")
        $code = Start-Second @("-f", "no-such-command-xyz", "--chdir", (Join-Path $work "sub dir"), "rel-after-chdir.txt")
        Check "-f unknown command: exit 0 (the error is in the echo area) and the rest continues" ($code -eq 0) "exit $code"
        $bl = (Ask "buffer-list").result
        $rel = @($bl | Where-Object { (-not ($_ -is [string])) -and $_.name -eq "rel-after-chdir.txt" })
        $relFile = if ($rel.Count) { [string]$rel[0].file } else { "" }
        Check "--chdir: relative file is based on the given directory, not the typed one" ($relFile -ieq (Join-Path (Join-Path $work "sub dir") "rel-after-chdir.txt")) $relFile
        $msgs = (Ask "buffer-lines" @{ buffer = "*Messages*"; start = 1; count = 200 }).result
        Check "-f unknown command: reported in the running nem (*Messages*)" ($msgs -match "no-such-command-xyz") ""
        # 2c) 起動中の nem が無いとき（新しく起動する nem）: 同じ列を起動の最後に実行し、--chdir が *scratch* のディレクトリと相対パスの基準になる（cli.md §2・§7）
        $sub = Join-Path $work "sub dir"
        [System.IO.File]::WriteAllText((Join-Path $sub "load-me2.js"), "nem.call('find-file', {path: '$wslash/loaded2.txt'});", $utf8)
        $home2 = Join-Path $tmp "h2"
        New-Item -ItemType Directory -Force -Path $home2 | Out-Null
        $savedHome = $home_
        $fresh = $null
        try {
            [Environment]::SetEnvironmentVariable("NEM_HOME", $home2)
            $home_ = $home2
            $fresh = Start-Process -FilePath $Exe -ArgumentList @("--chdir", ('"' + $sub + '"'), "-l", "load-me2.js", "--eval", ("`"nem.call('find-file', {path: '$wslash/ev2.txt'})`""), "rel2.txt") -WorkingDirectory $tmp -PassThru
            $null = $fresh.Handle
            $up2 = $false
            for ($i = 0; $i -lt 100; $i++) {
                Start-Sleep -Milliseconds 200
                if (Test-Path -LiteralPath (Join-Path $home2 "nem.sock")) {
                    try { if ((Where-Now).buffer -eq "rel2.txt") { $up2 = $true; break } } catch { }
                }
            }
            Check "fresh nem: runs -l and --eval and opens the file (in order), --chdir applied" $up2
            if ($up2) {
                $names2 = @((Ask "buffer-list").result | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.name } })
                Check "fresh nem: -l and --eval ran" (($names2 -contains "loaded2.txt") -and ($names2 -contains "ev2.txt")) ($names2 -join ",")
                $f2 = @((Ask "buffer-list").result | Where-Object { (-not ($_ -is [string])) -and $_.name -eq "rel2.txt" })
                Check "fresh nem: relative file is based on --chdir" ($f2.Count -eq 1 -and ([string]$f2[0].file) -ieq (Join-Path $sub "rel2.txt")) ($f2 | ForEach-Object { $_.file })
                $null = Ask "switch-to-buffer" @{ name = "*scratch*" }
                $pwd2 = [string](Ask "pwd").result
                Check "fresh nem: *scratch* directory is the --chdir directory" ($pwd2.TrimEnd("\") -ieq $sub) $pwd2
            }
        } finally {
            if ($fresh -and -not $fresh.HasExited) { $fresh.Kill(); $fresh.WaitForExit(5000) | Out-Null }
            [Environment]::SetEnvironmentVariable("NEM_HOME", $savedHome)
            $home_ = $savedHome
        }
        $null = Start-Second @("+999", "b.txt")
        $n = Where-Now
        Check "+N past the end goes to the last line" ($n.buffer -eq "b.txt" -and $n.point -eq (Pos-Of 31 1)) ($n.buffer + " " + $n.point)
        # 3) nemac:// と file://
        $enc = [uri]::EscapeDataString((Join-Path $work "sub dir\日本語 c.txt"))
        $null = Start-Second @("nemac://open?path=$enc&line=4&column=3")
        $n = Where-Now
        Check "nemac url with line and column" ($n.buffer -eq "日本語 c.txt" -and $n.point -eq (Pos-Of 4 3)) ($n.buffer + " " + $n.point)
        $null = Start-Second @("NEMAC://OPEN?path=$([uri]::EscapeDataString((Join-Path $work 'a.txt')))&line=-5&column=999")
        $n = Where-Now
        Check "line <= 0 is first line, column clamps to line end" ($n.buffer -eq "a.txt" -and $n.point -eq (("line 1 abcdef").Length)) ($n.buffer + " " + $n.point)
        $null = Start-Second @("nemac://run?command=kill-buffer&path=$enc")
        $null = Start-Second @("nemac://open?path=relative.txt")
        $n = Where-Now
        Check "other hosts and relative paths are ignored" ($n.buffer -eq "a.txt") $n.buffer
        # nemac: のネットワーク上の場所は開かず、理由をエコーに出す（#6）。名前は解決されない .invalid（万一開こうとしても何も送られない）
        foreach ($unc in "\\nem-test.invalid\share\x.txt", "//nem-test.invalid/share/x.txt", "\\?\UNC\nem-test.invalid\share\x.txt") {
            $code = Start-Second @("nemac://open?path=$([uri]::EscapeDataString($unc))&line=2")
            $m = [string](Ask "current-message").result
            Check "nemac url to a network location is refused: $unc" ($code -eq 0 -and (Where-Now).buffer -eq "a.txt" -and $m.StartsWith("nemac: のリンクからは、ネットワーク上の場所（\\ で始まるパス）を開きません: ")) ((Where-Now).buffer + " / " + $m)
        }
        # リンクの中の " で足された引数は読まない（コマンドラインの扱いにしない）
        $null = Start-Second @("nemac://open?path=$enc", "injected-by-link.txt")
        $names = @((Ask "buffer-list").result | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.name } })
        Check "arguments after a nemac url are ignored" ((Where-Now).buffer -eq "日本語 c.txt" -and -not ($names -contains "injected-by-link.txt")) ($names -join ",")
        $null = Start-Second @((Join-Path $work "a.txt"))
        $furl = ([uri](Join-Path $work "b.txt")).AbsoluteUri
        $null = Start-Second @($furl)
        Check "file url" ((Where-Now).buffer -eq "b.txt") (Where-Now).buffer
        $null = Start-Second @($work)
        $n = Where-Now
        $mode = (Ask "mode-info").result.major
        Check "directory opens dired" ($mode -eq "dired-mode") ($n.buffer + " " + $mode)
        [System.IO.File]::WriteAllBytes((Join-Path $work "bad.bin"), [byte[]](0x81, 0x20, 0xFF, 0x0A))
        $null = Start-Second @("bad.bin", "a.txt")
        Check "an unreadable file does not stop the rest" ((Where-Now).buffer -eq "a.txt" -and (Ask "current-message").result -like "Cannot read *bad.bin: *") ((Where-Now).buffer + " / " + (Ask "current-message").result)
        $null = Start-Second @($work)
        $code = Start-Second @()
        Check "no arguments: hands off and exits" ($code -eq 0 -and (Ask "mode-info").result.major -eq "dired-mode") "exit $code"
        # 4) 外の口は既定で読むだけ
        $r = Ask "insert" @{ text = "x" }
        Check "remote write is refused by default" ($r.ok -eq $false) ($r | ConvertTo-Json -Compress)
    }
    # 5) remote-enabled が nil なら口を開かない（§1.8）。起動の受け渡しは口が無くても働く
    $null = $first.CloseMainWindow()
    if (-not $first.WaitForExit(8000)) { $first.Kill(); $first.WaitForExit(5000) | Out-Null }
    Check "first instance closed" $first.HasExited
    Remove-Item -LiteralPath (Join-Path $home_ "nem.sock") -ErrorAction SilentlyContinue
    [System.IO.File]::WriteAllText((Join-Path $home_ "custom.json"), '{"remote-enabled": false}', $utf8)
    $first = Start-Process -FilePath $Exe -ArgumentList '"a.txt"' -WorkingDirectory $work -PassThru
    $null = $first.Handle
    Start-Sleep -Seconds 5
    Check "remote-enabled nil opens no socket" ((-not $first.HasExited) -and -not (Test-Path -LiteralPath (Join-Path $home_ "nem.sock")))
    $code = Start-Second @("b.txt")
    Check "hand-off works without the socket" ($code -eq 0) "exit $code"
    # 6) NEM_SOCKET で口の場所を変える（remote-enabled が nil でも、与えれば開く・remote-mcp.md §6）
    $null = $first.CloseMainWindow()
    if (-not $first.WaitForExit(8000)) { $first.Kill(); $first.WaitForExit(5000) | Out-Null }
    [System.IO.File]::WriteAllText((Join-Path $home_ "custom.json"), '{}', $utf8)
    $other = Join-Path $tmp "o.sock"
    [Environment]::SetEnvironmentVariable("NEM_SOCKET", $other)
    try {
        $first = Start-Process -FilePath $Exe -ArgumentList '"a.txt"' -WorkingDirectory $work -PassThru
        $null = $first.Handle
        for ($i = 0; $i -lt 60 -and -not (Test-Path -LiteralPath $other); $i++) { Start-Sleep -Milliseconds 200 }
    } finally { [Environment]::SetEnvironmentVariable("NEM_SOCKET", $null) }
    Check "NEM_SOCKET moves the socket" ((Test-Path -LiteralPath $other) -and -not (Test-Path -LiteralPath (Join-Path $home_ "nem.sock")))
} finally {
    if ($first -and -not $first.HasExited) {
        $null = $first.CloseMainWindow()
        if (-not $first.WaitForExit(8000)) { $first.Kill(); $first.WaitForExit(5000) | Out-Null; Write-Host "[open] first instance was force stopped" }
    }
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host ("--- open: {0} / {1} 合格" -f ($script:checked - $script:failed), $script:checked)
if ($script:failed) { exit 1 }
exit 0
