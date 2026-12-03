# グループ 1: 起動の順・読み込み・起動の知らせ（custom.json・macros.json・compile-commands.json・history.json・scripts・init.js）
function Test-FsG1Startup([hashtable]$Ctx) {
    $d = New-FsHome $Ctx "startup" {
        param($h)
        Write-F (Join-Path $h "custom.json") '{"tab-width":7,"fill-column":"bad","zzz-unknown":5,"zzz-bad":"x","@other":5,"@faces":{"keyword":{"bold":true,"fg":"#C03030"},"bogus":{"fg":999}}}'
        Write-F (Join-Path $h "macros.json") '{"insert-ab":[{"name":"self-insert-command","args":{"text":"ab"}}],"forward-char":[{"name":"forward-char"}],"bad":"x","skipname":[{"args":{}},{"name":"self-insert-command","args":{"text":"Z"}}],"noargs":[{"name":"forward-char"}]}'
        Write-F (Join-Path $h "history.json") '{"command":["h1","h2"]}'
        Write-F (Join-Path $h "compile-commands.json") '{"X:/a":"make","Y:/b":5}'
        Write-F (Join-Path $h "init.js") @'
globalThis.LOG = (globalThis.LOG || []);
LOG.push('init P=' + (globalThis.P_RAN ? 1 : 0) + ' A=' + (globalThis.A_RAN ? 1 : 0));
globalThis.INIT_TAB_SEEN = nem.getOption('tab-width');
nem.defineOption({name: 'zzz-unknown', type: 'integer', default: 1, scope: 'global', group: 'probe', description: 'probe'});
nem.defineOption({name: 'zzz-bad', type: 'integer', default: 2, scope: 'global', group: 'probe', description: 'probe'});
globalThis.INIT_UNKNOWN = nem.getOption('zzz-unknown');
globalThis.INIT_BAD = nem.getOption('zzz-bad');
globalThis.INIT_MACRO = nem.commands().some(function (c) { return c.name == 'insert-ab'; });
nem.setOption('fill-column', 77);
nem.setOption('tab-width', 9);
throw new Error('boom-init');
'@
        $s = Join-Path $h "scripts"
        Write-F (Join-Path $s "a.js") "globalThis.A_RAN = 1;`n"
        Write-F (Join-Path $s "Z.js") "globalThis.Z_RAN = 1;`n"
        Write-F (Join-Path $s "b.js") "globalThis.B_RAN = 1;`n"
        Write-F (Join-Path $s "p.js") "globalThis.P_RAN = 1; globalThis.LOG = (globalThis.LOG || []); LOG.push('p tab=' + nem.getOption('tab-width') + ' builtin=' + nem.packages().filter(function (x) { return x.origin == 'built-in'; }).length + ' '); nem.setOption('fill-column', 66); throw new Error('boom-p');`n"
        Write-F (Join-Path $s "q.js") "// Package-Requires: nem 99`nglobalThis.Q_RAN = 1;`n"
        Write-F (Join-Path $s "r.js") "// Package-Requires: nem 98`nglobalThis.R_RAN = 1;`n"
        Write-F (Join-Path $s ".hid.js") "globalThis.HID_RAN = 1;`n"
        Write-F (Join-Path $s "#x.js") "globalThis.HASH_RAN = 1;`n"
        Write-F (Join-Path $s "~t.js") "globalThis.TILDE_RAN = 1;`n"
        Write-F (Join-Path $s "sub\z.js") "globalThis.SUB_RAN = 1;`n"
        Write-F (Join-Path $s "c.txt") "globalThis.TXT_RAN = 1;`n"
        Write-F (Join-Path $s "tetris.js") "nem.defineCommand('tetris', function () { return 'USER-TETRIS'; });`n"
    }
    $expr = @'
(function () {
  var pk = nem.packages();
  var comp = (function () { try { nem.call('compile', {command: 'echo hi'}); return 'ok'; } catch (e) { return 'ERR ' + e; } })();
  var saved = (function () { try { nem.call('save-options'); return 'ok'; } catch (e) { return 'ERR ' + e; } })();
  var out = {
    log: globalThis.LOG,
    initTab: globalThis.INIT_TAB_SEEN, initUnknown: globalThis.INIT_UNKNOWN, initBad: globalThis.INIT_BAD, initMacro: globalThis.INIT_MACRO,
    fill: nem.getOption('fill-column'), tab: nem.getOption('tab-width'),
    pk: pk.map(function (x) { return x.name + ':' + x.origin + ':' + x.status; }),
    ran: {hid: !!globalThis.HID_RAN, hash: !!globalThis.HASH_RAN, tilde: !!globalThis.TILDE_RAN, sub: !!globalThis.SUB_RAN, txt: !!globalThis.TXT_RAN, q: !!globalThis.Q_RAN, r: !!globalThis.R_RAN, a: !!globalThis.A_RAN, b: !!globalThis.B_RAN, z: !!globalThis.Z_RAN},
    tetris: (function () { try { return nem.call('tetris'); } catch (e) { return 'ERR ' + e; } })(),
    hist: nem.call('minibuffer-history', {name: 'command'}),
    macroAb: (function () { try { nem.call('insert-ab', {count: 2}); return nem.bufferString(); } catch (e) { return 'ERR ' + e; } })(),
    font: nem.getOption('font-family'), grepCmd: nem.getOption('grep-command'),
    comp: comp, saved: saved
  };
  return JSON.stringify(out);
})()
'@
    $r = Invoke-FsRun $Ctx $d $expr @() @("fake 0 ok hi")
    $o = ConvertFrom-Json $r.result
    $names = @($o.pk | Where-Object { $_ -match ":built-in:" } | ForEach-Object { ($_ -split ":")[0] })
    $idx = 0
    foreach ($n in $names) { Put "builtin:$n" @{ index = [string]$idx }; $idx++ }
    $userNames = @($o.pk | Where-Object { $_ -match ":user:" } | ForEach-Object { ($_ -split ":")[0] })
    $logP = @($o.log | Where-Object { $_ -match "^p " })[0]; $logI = @($o.log | Where-Object { $_ -match "^init " })[0]
    $o4 = ($logP -match "builtin=$($names.Count) ")
    $o5 = ($logI -match "P=1 A=1")
    $src = Get-Content -Raw -LiteralPath (Join-Path $Ctx.Root "src\core\Startup.cpp") -Encoding UTF8
    $posLoad = $src.IndexOf("for (const auto& load : onStartupLoad)"); $posCustom = $src.IndexOf("loadCustomJsonFile()"); $posBuiltin = $src.IndexOf('loadJsPackages(others, declarationsLoaded, facesLoaded);')
    $osd = Read-Utf8 (Join-Path $Ctx.Root "docs\osdepend\files-state.md")
    Put "order:1-before-2" @{ holds = [string]($osd -match "(?m)^## 2\. ") }
    Put "order:2-before-3" @{ holds = [string]($posLoad -ge 0 -and $posLoad -lt $posCustom) }
    Put "order:3-before-4" @{ holds = [string]($posCustom -ge 0 -and $posCustom -lt $posBuiltin) }
    Put "order:4-before-5" @{ holds = [string]$o4 }
    Put "order:5-before-6" @{ holds = [string]$o5 }
    # §1.3 の知らせの雛形（5 つ）。部分は全角の ／ でつなぐ
    $md = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")
    $tpl = @{}
    $inMsg = $false
    foreach ($l in ($md -split "\r?\n")) {
        if ($l -match '2〜5 で起きた知らせ') { $inMsg = $true; continue }
        if ($inMsg -and $l -match '^\s*(\d)\.\s+`([^`]+)`') { $tpl[[int]$Matches[1]] = $Matches[2] }
        if ($inMsg -and $l -match '^- 3 で取っておいた') { break }
    }
    $parts = @($r.start -split "／")
    $pi = 0
    $msgOk = @{}
    foreach ($k in 1..5) {
        if (-not $tpl.ContainsKey($k)) { Put "startup-msg:$k" @{ template = "（雛形が取れない）"; matched = "false" }; continue }
        $rx = ConvertTo-TemplateRegex $tpl[$k]
        $hit = $false
        while ($pi -lt $parts.Count) { if ($parts[$pi] -match $rx) { $hit = $true; $pi++; break } else { $pi++ } }
        $msgOk[$k] = $hit
        Put "startup-msg:$k" @{ template = $tpl[$k]; matched = [string]$hit }
    }
    $allMsg = (@($msgOk.Values | Where-Object { -not $_ }).Count -eq 0) -and $parts.Count -eq 5
    # rule の検証
    $compText = Get-FsText $d "compile-commands.json"
    $compObj = if ($compText) { ConvertFrom-Json $compText } else { $null }
    $script:G1 = @{ macros = [bool]$o.initMacro; history = (($o.hist -contains "h1") -and ($o.hist -contains "h2")); compile = [bool]($compObj -and ($compObj.PSObject.Properties.Name -contains "X:/a")); custom = ($o.initTab -eq 7); init = [bool]$logI; userScript = [bool]$o.ran.a; macroCountDefault = 1 }
    Ver "§1.3#1" "fd81e391" ($osd -match "(?m)^## 2\. ") "osdepend に §2 が無い"
    $compText = Get-FsText $d "compile-commands.json"
    $compObj = if ($compText) { ConvertFrom-Json $compText } else { $null }
    Ver "§1.3#2" "74e4c286" ($o.initMacro -and ($o.hist -contains "h1") -and ($o.hist -contains "h2") -and $compObj -and ($compObj.PSObject.Properties.Name -contains "X:/a")) "macros=$($o.initMacro) history=$($o.hist -join ',') compile=$compText"
    Ver "§1.3#3" "22f7c799" ($o.initTab -eq 7 -and $o.initUnknown -eq 5) "tab=$($o.initTab) unknown=$($o.initUnknown)"
    $cust = Get-FsText $d "custom.json"; $custObj = if ($cust) { ConvertFrom-Json $cust } else { $null }
    Ver "§1.3#17" "0017af8f" ($o.initBad -eq 2 -and $msgOk[5] -and $custObj -and ($custObj.PSObject.Properties.Name -notcontains "zzz-bad")) "bad=$($o.initBad) msg5=$($msgOk[5]) custom=$cust"
    # 4: bindings.js・faces.js をこの順に最初に、続けてファイル名のバイトの順。custom.json の @faces は faces.js の直後（他の同梱の JS より前）に当たる
    #    （実際に当たったことは、保存した custom.json に @faces の keyword が残ること〔既定と違う顔だけ書く〕と、faces.js の直後に顔の既定の宣言の後処理を走らせる呼び出しで確かめる）
    $ordOk = ($names.Count -ge 2 -and $names[0] -eq "bindings" -and $names[1] -eq "faces"); $prev = ""
    foreach ($n in ($names | Select-Object -Skip 2)) { if ($prev -ne "" -and [string]::CompareOrdinal($prev + ".js", $n + ".js") -gt 0) { $ordOk = $false }; $prev = $n }
    $facesAfter = [regex]::IsMatch($src, 'path\.filename\(\) == L"faces\.js"\)\s*\{[^}]*?runFaceHooks\(\);')
    $facesApplied = [bool]($custObj -and $custObj."@faces" -and ($custObj."@faces".PSObject.Properties.Name -contains "keyword") -and $custObj."@faces".keyword.bold -eq $true)
    $script:G1.facesAtStep4 = ($facesAfter -and $facesApplied)
    Ver "§1.3#4" "13d540df" ($ordOk -and $facesAfter -and $facesApplied) "built-in の順: $($names -join ',') faces.js の直後に @faces を当てる呼び出し=$facesAfter 当たった=$facesApplied"

    $ran = $o.ran
    $userOk = (($userNames -join ",") -eq "Z,a,b,p,q,r,tetris") -and -not ($ran.hid -or $ran.hash -or $ran.tilde -or $ran.sub -or $ran.txt -or $ran.q -or $ran.r) -and $o.tetris -eq "USER-TETRIS" -and ($names -contains "tetris")
    Ver "§1.3#5" "223f2ed3" $userOk "user=$($userNames -join ',') ran=$($ran | ConvertTo-Json -Compress) tetris=$($o.tetris)"
    Ver "§1.3#6" "ba3a2e29" ($o.tab -eq 9 -and $o.fill -eq 77) "tab=$($o.tab) fill=$($o.fill)"
    Ver "§1.3#11" "970846c5" $allMsg "部分=$($parts.Count) $($r.start)"
    Ver "§1.3#12" "1e83227f" ($msgOk[1] -eq $true) $r.start
    Ver "§1.3#13" "051272fb" ($msgOk[2] -eq $true) $r.start
    Ver "§1.3#14" "7129079c" ($msgOk[3] -eq $true -and $r.start -match " / ") $r.start
    Ver "§1.3#15" "3932ef41" ($msgOk[4] -eq $true) $r.start
    Ver "§1.3#16" "598763b9" ($msgOk[5] -eq $true) $r.start
    $names2 = @(if ($custObj) { $custObj.PSObject.Properties.Name } else { @() })
    Ver "§1.4#8" "5f86a9bf" (($r.start -match "@faces\.bogus") -and ($r.start -match "fill-column") -and -not ($r.start -match "@other") -and ($custObj."@faces".PSObject.Properties.Name -contains "keyword")) "start=$($r.start) custom=$cust"
    Ver "§1.4#10" "ea449f2e" (($o.font -is [string])) "font-family=$($o.font)"
    Ver "§1.4#11" "431af68b" (($o.grepCmd -is [string]) -and ($names2 -notcontains "grep-command")) "grep-command=$($o.grepCmd) custom=$cust"
    Ver "§1.4#9" "aad53672" (($o.font -is [string]) -and ($o.grepCmd -is [string])) "font=$($o.font) grep=$($o.grepCmd)"
    Ver "§1.6#3" "ce6c512c" ($compObj -and ($compObj.PSObject.Properties.Name -notcontains "Y:/b") -and -not ($r.start -match "compile-commands")) "compile=$compText start=$($r.start)"
    Ver "§1.5#3" "ee9c103d" ($r.start -match "macros\.json: bad" -and $r.start -match "macros\.json: forward-char（既にあるコマンド）" -and $o.macroAb -match "abab") "msg=$($r.start) macro=$($o.macroAb)"
}
