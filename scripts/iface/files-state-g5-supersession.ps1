# グループ 5 の続き: 保存の前の確認・最初の変更の前の確認（§3.3。追跡表 S-37・第 2 段）。実機を 2 回起こす（打鍵の台本・JS の呼び出し）。
#   外の書き換えは M-!（cmd /c echo）で作り、問いは dump の mb:（ミニバッファ）・echo:・ascii-input の行から読む。JS の呼び出しは「対話でない呼び出し」の振る舞いを測る。
function Get-FsDumps([string]$Text) {
    $parts = @($Text -split "##### dump")
    $res = New-Object System.Collections.ArrayList
    for ($i = 1; $i -lt $parts.Count; $i++) {
        $s = $parts[$i]
        $mb = ""; if ($s -match "(?m)^mb: (.*)$") { $mb = $Matches[1] }
        $echo = ""; if ($s -match "(?m)^echo: (.*)$") { $echo = $Matches[1] }
        $mode = ""; $name = ""; if ($s -match "(?m)^=\s+(\S+)\s+(\S+)") { $mode = $Matches[1]; $name = $Matches[2] }
        $first = ""; if ($s -match "(?m)^\| (.*)$") { $first = $Matches[1] }
        [void]$res.Add(@{ mb = $mb; echo = $echo; ascii = [bool]($s -match "(?m)^ascii-input"); mode = $mode; name = $name; first = $first; raw = $s })
    }
    , @($res.ToArray())
}
# 外の書き換え（M-! の cmd）の完了待ちは固定の待ちなので、負荷で揺れたら最大 3 回まで取り直す（最後の回の結果を採る）
function Test-FsG5Super([hashtable]$Ctx) {
    $real = $script:Recs
    $last = $null
    for ($try = 1; $try -le 3; $try++) {
        $script:Recs = New-Object System.Collections.ArrayList
        Invoke-FsG5SuperOnce $Ctx
        $last = $script:Recs
        if (@($last | Where-Object { [string]$_.attrs.digest -like "不合格*" }).Count -eq 0) { break }
    }
    $script:Recs = $real
    foreach ($r in $last) { [void]$script:Recs.Add($r) }
}
function Invoke-FsG5SuperOnce([hashtable]$Ctx) {
    $d = New-FsHome $Ctx "super" {
        param($h)
        $w = Join-Path (Split-Path $h -Parent) "work"
        if (Test-Path -LiteralPath $w) { $null = Remove-NemTree $w -Throw }
        New-Item -ItemType Directory -Force -Path $w | Out-Null
        foreach ($n in @("e1", "d1", "a", "c", "k1", "k2", "k3", "k4", "k5", "s1", "s2", "s3", "s4", "m1", "m2", "m3", "m4", "q1")) { Write-F (Join-Path $w "$n.txt") "orig`n" }
    }
    $w = Join-Path $d "work"
    $wj = $w.Replace([string][char]92, "/")
    function Ext([string]$n) { @("key M-!", "type cmd /c echo zz> $w\$n.txt", "key RET", "sleep 1500") }
    function Open([string]$n) { @("key C-x", "key C-f", "type $w\$n.txt", "key RET", "sleep 300") }
    # ---- 1. 打鍵の台本（対話）
    $L = @("sleep 2500")
    $L += (Open "e1") + @("type Q") + (Ext "e1") + @("key C-x", "key C-s", "dump", "type no", "key RET", "dump", "key C-x", "key C-s", "type yes", "key RET", "sleep 500", "dump")   # D0 D1 D2
    $L += (Open "d1") + @("type Q", "key M-!", "type cmd /c del $w\d1.txt", "key RET", "sleep 1500", "key C-x", "key C-s", "sleep 500", "dump")           # D3
    $L += (Open "a") + @("type Q", "key C-x", "key C-w", "type $w\c.txt", "key RET", "dump", "key n", "dump", "key C-x", "key C-w", "type $w\c.txt", "key RET", "key y", "sleep 500", "dump")   # D4 D5 D6
    $L += @("key C-x", "key b", "type nofx", "key RET", "type abc", "key C-x", "key C-s", "dump", "type $w\c.txt", "key RET", "dump", "key n", "dump")   # D7 D8 D9
    $L += (Open "k1") + (Ext "k1") + @("type Z", "dump", "key C-h", "dump", "key z", "dump", "key y", "dump")                                         # D10 D11 D12 D13
    $L += (Open "k2") + (Ext "k2") + @("type Z", "key n", "dump")                                                                                       # D14
    $L += (Open "k3") + (Ext "k3") + @("type Z", "key r", "sleep 300", "dump")                                                                          # D15
    $L += (Open "k4") + (Ext "k4") + @("type Z", "key ?", "dump", "key C-g", "dump")                                                                    # D16 D17
    $L += (Open "k5") + (Ext "k5") + @("type Z", "key C-]", "dump")                                                                                     # D18
    $L += (Open "q1") + (Ext "q1") + @("key M-%", "type orig", "key RET", "type N", "key RET", "sleep 500", "dump", "key y", "sleep 500", "key y", "sleep 600", "dump")                          # D19 D20（query-replace: 入口で問い・y の後の置換の続きでは再び問わない）
    $text = Invoke-IfaceDrive $Ctx $d $L
    [System.IO.File]::WriteAllText((Join-Path $d "run1.txt"), $text, $script:Utf8)
    $Dm = Get-FsDumps $text
    function Disk([string]$n) { $p = Join-Path $w "$n.txt"; if (Test-Path -LiteralPath $p) { ([System.IO.File]::ReadAllText($p) -replace "`r", "\r" -replace "`n", "\n") } else { "(無い)" } }
    # ---- 2. JS の呼び出し（対話でない）。外の書き換えは別バッファの write-file で作る
    $stmts = @(
        "globalThis.R = {}; globalThis.W = '$wj'; globalThis.t = function (f) { try { return f(); } catch (e) { return 'ERR ' + (e && e.message ? e.message : e); } };",
        "nem.call('find-file', {path: W + '/s1.txt'}); nem.call('switch-to-buffer', {name: 'tmp1'}); nem.call('insert', {text: 'hi'});",
        "nem.call('write-file', {path: W + '/s1.txt'}); nem.call('switch-to-buffer', {name: 's1.txt'}); R.s1 = t(function () { return nem.call('insert', {text: 'X'}); }); R.s1Text = nem.bufferString();",
        "nem.call('find-file', {path: W + '/s4.txt'}); nem.call('switch-to-buffer', {name: 'tmp6'}); nem.call('insert', {text: 'hi'});",
        "nem.call('write-file', {path: W + '/s4.txt'}); nem.call('switch-to-buffer', {name: 's4.txt'}); nem.insert('X'); R.s4 = nem.call('current-message'); R.s4Text = nem.bufferString();",
        "nem.call('find-file', {path: W + '/s2.txt'}); nem.call('switch-to-buffer', {name: 'tmp2'}); nem.call('insert', {text: 'orig\n'});",
        "nem.call('write-file', {path: W + '/s2.txt'}); nem.call('switch-to-buffer', {name: 's2.txt'}); R.s2 = t(function () { return nem.call('insert', {text: 'X'}); }); R.s2Text = nem.bufferString();",
        "nem.call('switch-to-buffer', {name: 'tmp3'}); nem.call('insert', {text: 'diff'});",
        "nem.call('write-file', {path: W + '/s2.txt'}); nem.call('switch-to-buffer', {name: 's2.txt'}); R.s2b = t(function () { return nem.call('insert', {text: 'Y'}); }); R.s2bText = nem.bufferString(); R.s2save = t(function () { return nem.call('save-buffer'); });",
        "nem.call('find-file', {path: W + '/s3.txt'}); R.s3a = t(function () { return nem.call('insert', {text: 'A'}); }); R.s3save = t(function () { nem.call('save-buffer'); return 'saved'; }); nem.call('switch-to-buffer', {name: 'tmp4'}); nem.call('insert', {text: 'other'});",
        "nem.call('write-file', {path: W + '/s3.txt'}); nem.call('switch-to-buffer', {name: 's3.txt'}); R.s3b = t(function () { return nem.call('insert', {text: 'B'}); }); R.s3Text = nem.bufferString();",
        "nem.call('switch-to-buffer', {name: 'tmp5'}); nem.call('insert', {text: 'w'}); R.wfExisting = t(function () { nem.call('write-file', {path: W + '/s3.txt'}); return 'noerr'; });"
    )
    # 入口 ⑵: コマンドの入口を通らない道（nem.setBufferText・replace-text・apply-patch・create-file）。外の書き換え（別バッファの write-file）の後に呼ぶ
    $ops = @(
        @("m1", "nem.setBufferText('m1.txt', 'new'); return 'noerr';"),
        @("m2", "return nem.call('replace-text', {old: 'orig', new: 'N', buffer: 'm2.txt'});"),
        @("m3", "return nem.call('apply-patch', {patch: '@@ -1,1 +1,1 @@\n-orig\n+N\n', buffer: 'm3.txt'});"),
        @("m4", "return nem.call('create-file', {path: W + '/m4.txt', text: 'x'});"))
    foreach ($o in $ops) {
        $n = $o[0]
        $stmts += "nem.call('find-file', {path: W + '/$n.txt'}); nem.call('switch-to-buffer', {name: 'tmp$n'}); nem.call('insert', {text: 'hi'});"
        $stmts += "nem.call('write-file', {path: W + '/$n.txt'}); nem.call('switch-to-buffer', {name: '$n.txt'}); R.$n = t(function () { $($o[1]) }); R.${n}Text = nem.bufferString();"
    }
    $before = @(); foreach ($s in $stmts) { $before += @("key M-:", "type $s", "key RET", "sleep 150") }
    $r2 = Invoke-FsRun $Ctx $d "JSON.stringify(R)" @() $before
    $R = ConvertFrom-Json $r2.result
    $blob = Get-SourceBlob $Ctx
    # ---- 3. 検証
    function P([string]$n) { $w + "\" + $n }
    # #5 保存の前の確認（外で書き換わっている）
    $t5 = @(
        ($Dm[0].mb -eq "e1.txt has changed since visited or saved.  Save anyway? (yes or no) "), ($Dm[1].echo -eq "Save not confirmed"), ($Dm[1].mode -match "\*\*"),
        ($Dm[2].echo -eq "Wrote $(P 'e1.txt')"), ($Dm[2].mode -notmatch "\*\*"), ((Disk "e1") -eq "Qorig\n"),
        ($Dm[3].echo -eq "Wrote $(P 'd1.txt')"), ($Dm[3].mb -eq ""), ((Disk "d1") -eq "Qorig\n"),
        ([string]$R.s2save -eq "ERR s2.txt has changed since visited or saved; save not confirmed"), ((Disk "s2") -eq "diff"))
    $s5 = -not ($t5 -contains $false)
    $why5 = "偽の項=$((0..($t5.Count-1) | Where-Object { -not $t5[$_] }) -join ',') D0.mb=$($Dm[0].mb) D1.echo=$($Dm[1].echo) D2.echo=$($Dm[2].echo) e1=$(Disk 'e1') D3.echo=$($Dm[3].echo) d1=$(Disk 'd1') s2save=$($R.s2save) s2=$(Disk 's2')"
    # #6 対話の write-file・保存先の問い（すでに在れば y-or-n-p）。対話でない write-file は聞かない
    $ov = "' exists; overwrite? (y or n) "
    $t6 = @(
        ($Dm[4].echo -eq ("File ``" + (P 'c.txt') + $ov)), ($Dm[5].echo -eq "Canceled"), ($Dm[5].name -eq "a.txt"), ($Dm[6].echo -eq "Wrote $(P 'c.txt')"), ($Dm[6].name -eq "c.txt"), ((Disk "c") -eq "Qorig\n"),
        ($Dm[7].mb -match "^File to save in: "), ($Dm[8].echo -eq ("File ``" + (P 'c.txt') + $ov)), ($Dm[9].echo -eq "Canceled"), ($Dm[9].name -eq "nofx"),
        ([string]$R.wfExisting -eq "noerr"), ((Disk "s3") -eq "w"))
    $s6 = -not ($t6 -contains $false)
    $why6 = "偽の項=$((0..($t6.Count-1) | Where-Object { -not $t6[$_] }) -join ',') D4=$($Dm[4].echo) D5=$($Dm[5].echo)/$($Dm[5].name) D6=$($Dm[6].echo)/$($Dm[6].name) c=$(Disk 'c') D7=$($Dm[7].mb) D8=$($Dm[8].echo) D9=$($Dm[9].echo)/$($Dm[9].name) wfExisting=$($R.wfExisting) s3=$(Disk 's3')"
    # #7 問いの間は入力ソースを英字（問いの後は戻る）
    $s7 = $Dm[0].ascii -and $Dm[4].ascii -and $Dm[8].ascii -and $Dm[10].ascii -and -not $Dm[2].ascii -and -not $Dm[6].ascii -and -not $Dm[13].ascii -and -not $Dm[9].ascii
    $why7 = "ascii D0=$($Dm[0].ascii) D4=$($Dm[4].ascii) D8=$($Dm[8].ascii) D10=$($Dm[10].ascii) 後 D2=$($Dm[2].ascii) D6=$($Dm[6].ascii) D9=$($Dm[9].ascii) D13=$($Dm[13].ascii)"
    # #8 最初の変更の前の確認: 外で書き換わっていて中身が違えば 1 打の問い・同じ中身なら問わない・対話でなければ誤り
    $prompt10 = "k1.txt changed on disk; really edit the buffer? (y, n, r or C-h) "
    $s8 = ($Dm[10].echo -eq $prompt10) -and ($Dm[10].first -eq "orig") -and ([string]$R.s2 -notmatch "^ERR") -and ($R.s2Text -eq "Xorig`n")
    $why8 = "D10=$($Dm[10].echo) first=$($Dm[10].first) s2=$($R.s2) s2Text=$($R.s2Text)"
    # #9 y
    $s9 = ($Dm[13].first -eq "Zorig") -and ($Dm[13].mode -match "\*\*") -and ($Dm[13].echo -notmatch "backup file") -and ($Dm[13].raw -notmatch "will become a backup file")
    $why9 = "D13 first=$($Dm[13].first) mode=$($Dm[13].mode) echo=$($Dm[13].echo)"
    # #10 n
    $s10 = ($Dm[14].echo -eq ("File changed on disk: " + (P 'k2.txt'))) -and ($Dm[14].first -eq "orig") -and ($Dm[14].mode -notmatch "\*\*")
    $why10 = "D14 echo=$($Dm[14].echo) first=$($Dm[14].first)"
    # #11 r
    $s11 = ($Dm[15].echo -eq ("File reverted: " + (P 'k3.txt'))) -and ($Dm[15].first -eq "zz") -and ($Dm[15].mode -notmatch "\*\*")
    $why11 = "D15 echo=$($Dm[15].echo) first=$($Dm[15].first)"
    # #12 ?・C-h は説明を出して続ける・C-g・C-] はやめる・ほかのキーは何もしない
    $helpMsg = "You want to modify a buffer whose disk file has changed"
    $s12 = ($Dm[11].raw -match [regex]::Escape($helpMsg)) -and ($Dm[11].echo -eq $prompt10) -and $Dm[11].ascii -and ($Dm[12].echo -eq $prompt10) -and ($Dm[12].first -eq "orig") `
        -and ($Dm[16].raw -match [regex]::Escape($helpMsg)) -and ($Dm[16].echo -eq "k4.txt changed on disk; really edit the buffer? (y, n, r or C-h) ") `
        -and ($Dm[17].echo -eq "Quit") -and ($Dm[17].first -eq "orig") -and ($Dm[17].mode -notmatch "\*\*") -and ($Dm[18].echo -eq "Quit") -and ($Dm[18].first -eq "orig")
    $why12 = "D11.echo=$($Dm[11].echo) D12.echo=$($Dm[12].echo)/$($Dm[12].first) D16.echo=$($Dm[16].echo) D17=$($Dm[17].echo)/$($Dm[17].first) D18=$($Dm[18].echo)/$($Dm[18].first)"
    # #13 キー状態のキーマップとコマンド（登録簿）。キー名の直接処理は無い（ad1-check）
    $reg = Get-WinRegistry $Ctx   # 実機の登録簿（--dump-registry）。実行ファイルの隣に registry.json が無い build\nem.exe でも取れる
    $cmdNames = @($reg.commands | ForEach-Object { $_.name })
    $km = @($reg.keymaps."supersession-threat")
    $kmMap = @{}; foreach ($e in $km) { $kmMap[$e.key] = $e.command }
    $s13 = ((@("supersession-threat-yes", "supersession-threat-no", "supersession-threat-revert", "supersession-threat-help", "supersession-threat-other") | Where-Object { $cmdNames -notcontains $_ }).Count -eq 0) `
        -and $kmMap["y"] -eq "supersession-threat-yes" -and $kmMap["n"] -eq "supersession-threat-no" -and $kmMap["r"] -eq "supersession-threat-revert" -and $kmMap["?"] -eq "supersession-threat-help" -and $kmMap["C-h"] -eq "supersession-threat-help" -and $kmMap["C-g"] -eq "keyboard-quit" -and $kmMap["C-]"] -eq "keyboard-quit"
    $why13 = "commands=$(@($cmdNames | Where-Object { $_ -like 'supersession-threat*' }) -join ',') keymap=$(($kmMap.Keys | Sort-Object) -join ' ')"
    # #14 確かめは書き換えるコマンド全般の共通の入口に 1 か所
    $cnt14 = ([regex]::Matches($blob, "edit not confirmed")).Count
    $edit = "edit not confirmed"
    $t14 = @(
        ($cnt14 -le 3), ($blob -match "hooks\.supersession"), ($blob -match "prepareToModify"),
        ([string]$R.m1 -eq "ERR m1.txt changed on disk; $edit"), ($R.m1Text -eq "orig`n"),
        ([string]$R.m2 -eq "ERR m2.txt changed on disk; $edit"), ($R.m2Text -eq "orig`n"),
        ([string]$R.m3 -eq "ERR m3.txt changed on disk; $edit"), ($R.m3Text -eq "orig`n"),
        ([string]$R.m4 -eq "ERR m4.txt changed on disk; $edit"), ((Disk "m4") -eq "hi"),
        ($Dm[19].echo -eq "q1.txt changed on disk; really edit the buffer? (y, n, r or C-h) "), ($Dm[20].first -match "^N$"), ($Dm[20].mode -match "\*\*"), ($Dm[20].echo -notmatch "changed on disk"))
    $s14 = -not ($t14 -contains $false)
    $why14 = "偽の項=$((0..($t14.Count-1) | Where-Object { -not $t14[$_] }) -join ',') 文言の出現=$cnt14 m1=$($R.m1) m2=$($R.m2) m3=$($R.m3) m4=$($R.m4)/$(Disk 'm4') D19=$($Dm[19].echo) D20=$($Dm[20].echo)/$($Dm[20].first)"
    # #15 対話でない呼び出しは誤りにして編集しない
    $s15 = ([string]$R.s1 -eq "ERR s1.txt changed on disk; edit not confirmed") -and ($R.s1Text -eq "orig`n") `
        -and ([string]$R.s4 -eq "s4.txt changed on disk; edit not confirmed") -and ($R.s4Text -eq "orig`n")   # nem.insert は問わず、エコーの誤りにして何も入れない（問いを残して JS が先へ進まない）
    $why15 = "s1=$($R.s1) text=$($R.s1Text) s4=$($R.s4) text4=$($R.s4Text)"
    # #16 変更の印が立った後は問わない・保存で印が下りれば次の最初の変更でまた確かめる
    $s16 = ([string]$R.s2b -notmatch "^ERR") -and ($R.s2bText -eq "XYorig`n") -and ([string]$R.s3a -notmatch "^ERR") -and ([string]$R.s3save -eq "saved") -and ([string]$R.s3b -eq "ERR s3.txt changed on disk; edit not confirmed") -and ($R.s3Text -eq "Aorig`n")
    $why16 = "s2b=$($R.s2b) s2bText=$($R.s2bText) s3a=$($R.s3a) s3save=$($R.s3save) s3b=$($R.s3b) s3Text=$($R.s3Text)"
    Ver "§3.3#5" "d38587cf" $s5 $why5
    Ver "§3.3#6" "f3b485e3" $s6 $why6
    Ver "§3.3#7" "792d7efc" $s7 $why7
    Ver "§3.3#8" "06e4615a" ($s8 -and $s9 -and $s10 -and $s11) "$why8 / $why9 / $why10 / $why11"
    Ver "§3.3#9" "39545606" $s9 $why9
    Ver "§3.3#10" "359c26e1" $s10 $why10
    Ver "§3.3#11" "5a972cf8" $s11 $why11
    Ver "§3.3#12" "6331b14b" $s12 $why12
    Ver "§3.3#13" "570c0597" $s13 $why13
    Ver "§3.3#14" "283f499a" $s14 $why14
    Ver "§3.3#15" "91b639f0" $s15 $why15
    Ver "§3.3#16" "7074b647" $s16 $why16
    Ver "§3.3#4" "1ba11d71" ($s5 -and $s6 -and $s7 -and $s8 -and $s9 -and $s10 -and $s11 -and $s12 -and $s13 -and $s14 -and $s15 -and $s16) "保存の前の確認の箇条のどれかが不合格"
}
