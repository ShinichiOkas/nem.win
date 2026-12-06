# グループ 8: 起動の口・外の口（§1.1・§1.3 の 7・8・§1.8・§4.1〜§4.3）。--drive でなく、窓を画面の外に出した普通の起動を隔離して起こし、init.js が書いた観測を読む。
#   隔離: NEM_HOME・USERPROFILE・LOCALAPPDATA を out の下、NEM_NO_SHELL_REGISTER・NEM_NO_CLIPBOARD・NEM_NO_CREDENTIALS・NEM_SHELL_OFFSCREEN。起こした自分のプロセスだけを止める。
function Invoke-FsLaunch([hashtable]$Ctx, [string]$Dir, [string[]]$LaunchArgs, [hashtable]$ExtraEnv, [string]$WaitFile, [string]$WorkDir, [int]$WaitSeconds = 60) {
    # 負荷で観測が書かれないことがある。json の観測は最大 3 回までやり直す
    $tries = $(if ($WaitFile -like "*.json") { 3 } else { 1 })
    for ($i = 1; $i -le $tries; $i++) {
        $r = Invoke-FsLaunch1 $Ctx $Dir $LaunchArgs $ExtraEnv $WaitFile $WorkDir $WaitSeconds
        if ($null -ne $r -or $i -eq $tries) { return $r }
        if (Test-Path -LiteralPath $WaitFile) { return $r }
    }
}
function Invoke-FsLaunch1([hashtable]$Ctx, [string]$Dir, [string[]]$LaunchArgs, [hashtable]$ExtraEnv, [string]$WaitFile, [string]$WorkDir, [int]$WaitSeconds = 60) {
    $envs = @{ NEM_HOME = (Join-Path $Dir "home"); USERPROFILE = $Dir; LOCALAPPDATA = (Join-Path $Dir "local"); NEM_NO_SHELL_REGISTER = "1"
        NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
    foreach ($k in $ExtraEnv.Keys) { $envs[$k] = $ExtraEnv[$k] }
    $saved = @{}
    . (Join-Path (Split-Path $PSScriptRoot -Parent) "lock.ps1")
    $lock = Enter-NemLock
    $p = $null
    try {
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $argStr = (@($LaunchArgs) | ForEach-Object { '"' + $_ + '"' }) -join " "
        if ($argStr) { $p = Start-Process -FilePath $Ctx.Exe -ArgumentList $argStr -WorkingDirectory $WorkDir -PassThru -WindowStyle Hidden } else { $p = Start-Process -FilePath $Ctx.Exe -WorkingDirectory $WorkDir -PassThru -WindowStyle Hidden }
        $null = $p.Handle
        $deadline = (Get-Date).AddSeconds($WaitSeconds)
        while ((Get-Date) -lt $deadline -and -not (Test-Path -LiteralPath $WaitFile)) { Start-Sleep -Milliseconds 300; if ($p.HasExited) { break } }
        Start-Sleep -Milliseconds 400
    } finally {
        if ($p -and -not $p.HasExited) { & taskkill.exe /T /F /PID $p.Id 2>&1 | Out-Null; $null = $p.WaitForExit(8000) }
        Exit-NemLock $lock
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    if ($WaitFile -like "*.json" -and (Test-Path -LiteralPath $WaitFile)) { ConvertFrom-Json (Read-Utf8 $WaitFile) } else { $null }   # 口（nem.sock）の出現を待つだけの起動は中身を読まない
}

function New-FsObsInit([string]$SockPath, [string]$ObsPath) {
    $s = $SockPath.Replace([string][char]92, "/"); $o = $ObsPath.Replace([string][char]92, "/")
    @"
globalThis.OBS = {initSock: nem.fileExists('$s'), ffh: []};
nem.addHook('find-file-hook', 'obs', function (b) { OBS.ffh.push({b: b, sock: nem.fileExists('$s')}); });
nem.setTimeout(function () {
  try {
    OBS.msg = nem.call('current-message');
    OBS.sockAfter = nem.fileExists('$s');
    var names = nem.call('buffer-list');
    OBS.list = names;
    OBS.bufs = [];
    (Array.isArray(names) ? names : []).forEach(function (n) {
      var name = (typeof n === 'string') ? n : (n.name || '');
      try { nem.call('switch-to-buffer', {name: name}); var i = nem.call('buffer-info'); OBS.bufs.push({name: name, file: i.file, line: i.line, column: i.column, lines: i.lines, size: i.size, mode: nem.call('mode-info').major}); } catch (e) { OBS.bufs.push({name: name, err: '' + e}); }
    });
    nem.call('switch-to-buffer', {name: '*scratch*'});
    OBS.pwd = nem.call('pwd');
  } catch (e) { OBS.err = '' + e; }
  nem.call('create-file', {path: '$o', text: JSON.stringify(OBS)});
}, 2500);
"@
}

function Test-FsG8Launch([hashtable]$Ctx) {
    $u8 = New-Object System.Text.UTF8Encoding($false)
    $script:G8 = @{}
    # --- A: コマンドラインの引数（+行・相対パス・ディレクトリ・無いファイル・読めないファイルの後も続く）・起動の順・*scratch* のカレントディレクトリ
    $d = Join-Path $Ctx.OutDir "fs-launch-a"
    if (Test-Path -LiteralPath $d) { $null = Remove-NemTree $d -Throw }
    New-Item -ItemType Directory -Force -Path (Join-Path $d "home"), (Join-Path $d "local"), (Join-Path $d "work\dir1") | Out-Null
    $w = Join-Path $d "work"
    Write-F (Join-Path $w "f1.txt") "l1`nl2`nl3`nl4`nl5`n"
    Write-F (Join-Path $w "f2.txt") "a`nb`n"
    Write-F (Join-Path $w "f0.txt") "x`ny`nz`n"
    Write-F (Join-Path $w "f999.txt") "p`nq`nr`ns`n"
    Write-B (Join-Path $w "bad.txt") ([byte[]](0xFF, 0xFF, 0xFF, 0x41))
    Write-F (Join-Path $w "after.txt") "after`n"
    Write-F (Join-Path $w "fc.txt") "abcde`nfghij`nklmno`n"
    Write-F (Join-Path $d "home\init.js") (New-FsObsInit (Join-Path $d "home\nem.sock") (Join-Path $d "obs.json"))
    $a = Invoke-FsLaunch $Ctx $d @("+3", "f1.txt", "f2.txt", "+0", "f0.txt", "+999", "f999.txt", "dir1", "nonexist.txt", "+2:3", "fc.txt", "bad.txt", "after.txt") @{} (Join-Path $d "obs.json") $w
    $script:G8.a = @{ o = $a; work = $w; dir = $d; scriptsDir = (Test-Path -LiteralPath (Join-Path $d "home\scripts")) }
    # --- URL（先頭の 1 つだけ読む）: 各 1 回
    $urls = [ordered]@{}
    $sp = Join-Path $w "日本語 hoge.txt"; Write-F $sp "abcde`nfghij`nklmno`n"
    $urls["open"] = @{ url = ("nemac://open?path=" + [System.Uri]::EscapeDataString($sp) + "&line=2&column=3"); files = @() }
    $urls["unc"] = @{ url = ("nemac://open?path=" + [System.Uri]::EscapeDataString("\\example.invalid\share\secret.txt")); files = @() }
    $urls["run"] = @{ url = "nemac://run?command=kill-buffer"; files = @() }
    $urls["relative"] = @{ url = "nemac://open?path=relative.txt"; files = @() }
    $f5 = Join-Path $w "f5.txt"; Write-F $f5 "five`n"
    $urls["file"] = @{ url = ("file:///" + ($f5.Replace("\", "/") -replace " ", "%20")); files = @() }
    $f6 = Join-Path $w "f6.txt"; Write-F $f6 "six`nsix2`n"
    $urls["badnum"] = @{ url = ("nemac://open?path=" + [System.Uri]::EscapeDataString($f6) + "&line=abc&column=x"); files = @() }
    $f7 = Join-Path $w "f7.txt"; Write-F $f7 "seven`n"
    $urls["upper"] = @{ url = ("NEMAC://OPEN?path=" + [System.Uri]::EscapeDataString($f7)); files = @() }
    foreach ($k in $urls.Keys) {
        $dd = Join-Path $Ctx.OutDir ("fs-launch-url-" + $k)
        if (Test-Path -LiteralPath $dd) { $null = Remove-NemTree $dd -Throw }
        New-Item -ItemType Directory -Force -Path (Join-Path $dd "home"), (Join-Path $dd "local") | Out-Null
        Write-F (Join-Path $dd "home\init.js") (New-FsObsInit (Join-Path $dd "home\nem.sock") (Join-Path $dd "obs.json"))
        $o = Invoke-FsLaunch $Ctx $dd @($urls[$k].url) @{} (Join-Path $dd "obs.json") $w
        $script:G8[$k] = @{ o = $o; url = $urls[$k].url }
    }
    # --- 外の口: remote-enabled nil・NEM_SOCKET・既定の場所・無い置き場の作成（自分だけの権限）
    $dd = Join-Path $Ctx.OutDir "fs-launch-noremote"
    if (Test-Path -LiteralPath $dd) { $null = Remove-NemTree $dd -Throw }
    New-Item -ItemType Directory -Force -Path (Join-Path $dd "home"), (Join-Path $dd "local") | Out-Null
    Write-F (Join-Path $dd "home\custom.json") '{"remote-enabled":false}'
    Write-F (Join-Path $dd "home\init.js") (New-FsObsInit (Join-Path $dd "home\nem.sock") (Join-Path $dd "obs.json"))
    $script:G8.noremote = Invoke-FsLaunch $Ctx $dd @() @{} (Join-Path $dd "obs.json") $w
    $dd = Join-Path $Ctx.OutDir "fs-launch-envsock"
    if (Test-Path -LiteralPath $dd) { $null = Remove-NemTree $dd -Throw }
    New-Item -ItemType Directory -Force -Path (Join-Path $dd "home"), (Join-Path $dd "local") | Out-Null
    $custom = Join-Path $dd "custom.sock"
    Write-F (Join-Path $dd "home\init.js") (New-FsObsInit $custom (Join-Path $dd "obs.json"))
    $script:G8.envsock = Invoke-FsLaunch $Ctx $dd @() @{ NEM_SOCKET = $custom } (Join-Path $dd "obs.json") $w
    $script:G8.envsockHomeSock = (Test-Path -LiteralPath (Join-Path $dd "home\nem.sock"))
    # 無い置き場: NEM_HOME が無いディレクトリ。外の口を開くとき作る（自分だけが読み書きできる権限）。init.js は置けないので、口の出現を待つ
    $dd = Join-Path $Ctx.OutDir "fs-launch-fresh"
    if (Test-Path -LiteralPath $dd) { $null = Remove-NemTree $dd -Throw }
    New-Item -ItemType Directory -Force -Path (Join-Path $dd "local") | Out-Null
    $fresh = Join-Path $dd "fresh-home"
    $null = Invoke-FsLaunch $Ctx $dd @() @{ NEM_HOME = $fresh } (Join-Path $fresh "nem.sock") $w 40
    $acl = $null
    if (Test-Path -LiteralPath $fresh) { $acl = @((Get-Acl -LiteralPath $fresh).Access | ForEach-Object { [string]$_.IdentityReference }) }
    $script:G8.fresh = @{ exists = (Test-Path -LiteralPath $fresh); sock = (Test-Path -LiteralPath (Join-Path $fresh "nem.sock")); scripts = (Test-Path -LiteralPath (Join-Path $fresh "scripts")); acl = $acl; user = ("$env:USERDOMAIN\$env:USERNAME") }
}
