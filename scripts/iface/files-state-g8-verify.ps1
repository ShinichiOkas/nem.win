# グループ 8 の検証（files-state-g8-launch.ps1 の観測から §1.1・§1.3 の 7・8・§1.8・§4.1〜§4.3 の行を確かめる）
function Test-FsG8ZVerify([hashtable]$Ctx) {
    if (-not $script:G8 -or -not $script:G8.a -or -not $script:G8.a.o) { return }
    $blob = Get-SourceBlob $Ctx
    $osd = Read-Utf8 (Join-Path $Ctx.Root "docs\osdepend\files-state.md")
    function Osd([string]$h) { $osd -match ("(?m)^##+ " + [regex]::Escape($h) + "[ ・.]") }
    $A = $script:G8.a.o
    function Buf($o, [string]$name) { if ($o -and $o.bufs) { @($o.bufs | Where-Object { $_.name -eq $name })[0] } else { $null } }
    function Names($o) { if ($o -and $o.bufs) { @($o.bufs | ForEach-Object { $_.name }) } else { @() } }
    $f1 = Buf $A "f1.txt"; $f2 = Buf $A "f2.txt"; $f0 = Buf $A "f0.txt"; $f999 = Buf $A "f999.txt"; $d1 = Buf $A "dir1/"; $ne = Buf $A "nonexist.txt"; $af = Buf $A "after.txt"; $bad = Buf $A "bad.txt"
    $opened = ($f1 -and $f2 -and $f0 -and $f999 -and $d1 -and $ne -and $af)
    $ffhA = @($A.ffh)
    $sockAtHooks = ($ffhA.Count -gt 0) -and (@($ffhA | Where-Object { $_.sock -ne $true }).Count -eq 0)
    $order67 = ($A.initSock -eq $false -and $A.sockAfter -eq $true)
    Put "order:6-before-7" @{ holds = [string]$order67 }
    Put "order:7-before-8" @{ holds = [string]($order67 -and $sockAtHooks) }
    # §1.3 の 7・8
    $nrb = $script:G8.noremote; $es = $script:G8.envsock; $fr = $script:G8.fresh
    Ver "§1.3#7" "42553173" ($A.sockAfter -eq $true -and $nrb -and $nrb.sockAfter -eq $false) "sockAfter=$($A.sockAfter) remote-enabled nil の起動の口=$($nrb.sockAfter)"
    Ver "§1.3#8" "9d6d58ec" ($opened -and ($ffhA.Count -ge 5)) "opened=$opened names=$((Names $A) -join ',') ffh=$($ffhA.Count)"
    # §1.1
    $homeDotNem = Test-Path -LiteralPath (Join-Path $script:G8.a.dir ".nem")
    Ver "§1.1#2" "f6c1c5eb" ($fr.exists -and $fr.sock -and $fr.acl -and (@($fr.acl | Where-Object { $_ -notmatch "SYSTEM" -and $_ -ne $fr.user -and $_ -notmatch ([regex]::Escape($env:USERNAME) + "$") }).Count -eq 0)) "fresh=$($fr | ConvertTo-Json -Compress)"
    Ver "§1.1#4" "25190c90" ($A.sockAfter -eq $true -and -not $homeDotNem -and $es.sockAfter -eq $true -and $script:G8.envsockHomeSock -eq $false) "sockAfter=$($A.sockAfter) USERPROFILE\.nem=$homeDotNem envsock=$($es.sockAfter) homeSockWhenEnv=$($script:G8.envsockHomeSock)"
    Ver "§1.1#5" "271e69d1" ($script:G8.a.scriptsDir -eq $false -and $fr.scripts -eq $false) "scripts を作った: $($script:G8.a.scriptsDir) / $($fr.scripts)"
    # §1.8
    Ver "§1.8#1" "4c043247" ($A.sockAfter -eq $true -and $es.sockAfter -eq $true -and $nrb.sockAfter -eq $false -and $fr.acl) "default=$($A.sockAfter) NEM_SOCKET=$($es.sockAfter) remote-enabled nil=$($nrb.sockAfter) acl=$($fr.acl -join ',')"
    Ver "§1.8#2" "092d8ffe" ((Osd "2") -and -not ($blob -match "\*\.sock")) "旧い名前からの引き継ぎ（`*.sock` を写す処理）の有無"
    Ver "§1.8#3" "8e484a24" (Osd "1.2") "osdepend に §1.2・1.8 が無い"
    Ver "§1.2:row:nem.sock" "c47f8363" ($A.sockAfter -eq $true) "nem.sock が起動のあとに無い"
    # §4.1
    $line = { param($b) if ($b) { $b.line } else { $null } }
    Ver "§4.1#1" "5c9f4003" (@($script:Recs | Where-Object { $_.id -eq "shape:OpenRequest" }).Count -eq 1 -and $opened) "OpenRequest の形・引数での起動が揃わない"
    Ver "§4.1#3" "fd4fbc8e" ($d1 -and ([string]$d1.mode) -match "dired") "dir1/ mode=$($d1.mode)"
    Ver "§4.1#4" "4ef7838f" ($f1 -and ([string]$f1.file) -match "f1\.txt$" -and $ne -and $ne.size -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $script:G8.a.work "nonexist.txt"))) "f1=$($f1 | ConvertTo-Json -Compress) ne=$($ne | ConvertTo-Json -Compress)"
    $ob = Buf $script:G8.open.o "日本語 hoge.txt"; $bn = Buf $script:G8.badnum.o "f6.txt"
    Ver "§4.1#5" "d0ee96cb" ($f1.line -eq 3 -and $f0.line -eq 1 -and $f999 -and $f999.line -eq $f999.lines -and $ob -and $ob.line -eq 2 -and $ob.column -eq 2) "f1=$($f1.line) f0=$($f0.line) f999=$($f999.line)/$($f999.lines) url=line $($ob.line) col $($ob.column)"
    Ver "§4.1#6" "d2212b90" ($null -eq $bad -and $af) "bad.txt のあとの after.txt が開かない（bad=$($null -ne $bad) after=$($null -ne $af)）"
    Ver "§4.1#7" "310eab21" ($opened -and $A.initSock -eq $false -and $ffhA[0].b -eq "f1.txt") "ffh=$(($ffhA | ForEach-Object { $_.b }) -join ',')"
    Ver "§4.1#2" "0b7bfc2e" ($opened -and $null -eq $bad) "処理の手順の総合"
    # §4.2
    $scratchOnlyNone = (@(Names $nrb) -join ",") -eq "*scratch*"
    $nl = $false
    $pwdOk = ([string]$A.pwd).TrimEnd("\", "/").Replace("\", "/") -ieq $script:G8.a.work.TrimEnd("\", "/").Replace("\", "/")
    # §4.2 の 1 項目目は「引数の構文は cli.md が定める」の指し先の文。実機の `nem.exe --help` が cli.md §4 の使い方（先頭行・終了コード 0）を出すことで確かめる（全文の照合は cli の種類）
    $helpOut = ""; $helpExit = -1
    try {
        $hi = New-Object System.Diagnostics.ProcessStartInfo($Ctx.Exe, "--help")
        $hi.UseShellExecute = $false; $hi.RedirectStandardOutput = $true; $hi.RedirectStandardError = $true; $hi.CreateNoWindow = $true
        $hi.StandardOutputEncoding = New-Object System.Text.UTF8Encoding($false)
        $hp = [System.Diagnostics.Process]::Start($hi)
        $helpOut = $hp.StandardOutput.ReadToEnd()
        if ($hp.WaitForExit(15000)) { $helpExit = $hp.ExitCode } else { $hp.Kill() }
    } catch { $helpOut = "" }
    $fc = Buf $A "fc.txt"
    Ver "§4.2#1" "99876a6a" ($helpExit -eq 0 -and $helpOut.StartsWith("使い方: nem [オプション] [+行[:桁]] [ファイル]...")) "nem --help: exit=$helpExit out=$(($helpOut -split "`n")[0])"
    Ver "§4.2#2" "9fa3018b" ($f1.line -eq 3 -and $f2.line -eq 1 -and $fc -and $fc.line -eq 2 -and $fc.column -eq 2) "f1=$($f1.line) f2=$($f2.line) fc=$($fc | ConvertTo-Json -Compress)"
    Ver "§4.2#3" "9e964215" ($f1 -and ([string]$f1.file) -match "^[A-Za-z]:") "f1.file=$($f1.file)"
    Ver "§4.2#4" "22c132f6" (($blob -match "WM_COPYDATA" -or $blob -match "forwardToInstance") -and ($blob -match "CreateMutexW")) "単一インスタンス（ミューテックス・取り次ぎ）がソースに無い（静的。起動中の nem へ渡す実機の確かめは、利用者の nem に触れないため撃たない）"
    Ver "§4.2#5" "d2ca11b7" ($scratchOnlyNone) "引数なしの起動で *scratch* 以外が開く: $((Names $nrb) -join ',')"
    Ver "§4.2#6" "3119624e" $pwdOk "pwd=$($A.pwd) work=$($script:G8.a.work)"
    Ver "§4.2#7" "bdbd2bdb" ($ne -and $ne.size -eq 0) "nonexist=$($ne | ConvertTo-Json -Compress)"
    Ver "§4.2#8" "be5ef3ba" (Osd "4.2") "osdepend に §4.2 が無い"
    # §4.3
    $run = $script:G8.run.o; $rel = $script:G8.relative.o; $fi = $script:G8.file.o; $up = $script:G8.upper.o; $unc = $script:G8.unc.o
    $onlyScratch = { param($o) (@(Names $o) -join ",") -eq "*scratch*" }
    Ver "§4.3#1" "2904ad71" ((& $onlyScratch $run) -and (& $onlyScratch $rel)) "run=$((Names $run) -join ',') rel=$((Names $rel) -join ',')"
    Ver "§4.3#2" "5de05a2b" (($null -ne $unc) -and (@($unc.bufs | Where-Object { $_.file }).Count -eq 0) -and ([string]$unc.msg -match "ネットワーク|開きません")) "unc=$((Names $unc) -join ',') msg=$($unc.msg)"
    Ver "§4.3#3" "7ea091ec" ($null -ne $ob) "日本語・空白のパスの URL が開かない: $((Names $script:G8.open.o) -join ',')"
    Ver "§4.3#4" "4f26624b" ($null -ne (Buf $fi "f5.txt")) "file:// が開かない: $((Names $fi) -join ',')"
    Ver "§4.3#5" "7cbe0c9a" (($blob -match "Software.{1,2}Classes" -and $blob.Contains('L"nemac", L"URL Protocol"')) -and ($null -ne $up)) "nemac の登録がソースに無い"
    Ver "§4.3:row:スキーム" "f0093ed8" ($null -ne (Buf $up "f7.txt")) "大文字のスキームが開かない: $((Names $up) -join ',')"
    Ver "§4.3:row:ホスト" "f3e24049" ((& $onlyScratch $run) -and $null -ne (Buf $up "f7.txt")) "run=$((Names $run) -join ',')"
    Ver "§4.3:row:path" "d8c9b570" ((& $onlyScratch $rel)) "相対パスの URL が開いた: $((Names $rel) -join ',')"
    Ver "§4.3:row:line" "28999fbc" ($bn -and $bn.line -eq 1 -and $ob.line -eq 2) "badnum=$($bn | ConvertTo-Json -Compress)"
    Ver "§4.3:row:column" "6c4e9125" ($bn -and $bn.column -eq 0 -and $ob.column -eq 2) "badnum=$($bn | ConvertTo-Json -Compress) open=$($ob | ConvertTo-Json -Compress)"
    # load-step 7
    $ls = @($script:Recs | Where-Object { $_.id -eq "load-step:7" })
    if ($ls.Count -gt 0) { $ls[0].attrs.files = $(if ($A.sockAfter -eq $true) { "nem.sock" } else { "" }) }
}
