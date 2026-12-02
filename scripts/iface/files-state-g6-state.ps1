# グループ 6: 履歴（§1.7）・読めないファイル（§1.3 の 18・§1.4 の 7）・-q（§1.3 の 9）・user-scripts-directory と package-load-list（§1.3 の 10）・書けないとき（§1.2）
function Test-FsG6History([hashtable]$Ctx) {
    # H1: 105 件の履歴 + 起動で増える 2 回の同じ入力と空の入力
    $names = 1..105 | ForEach-Object { "e{0:d3}" -f $_ }
    $d = New-FsHome $Ctx "hist1" {
        param($h)
        $o = [ordered]@{ command = @($names); file = @("f1") }
        Write-F (Join-Path $h "history.json") (($o | ConvertTo-Json -Compress))
    }
    $expr = "(function () { return JSON.stringify({cmd: nem.call('minibuffer-history', {name: 'command'}), file: nem.call('minibuffer-history', {name: 'file'})}); })()"
    $r = Invoke-FsRun $Ctx $d $expr @() @("key M-x", "type forward-char", "key RET", "key M-x", "type forward-char", "key RET", "key M-x", "key RET")
    $o = ConvertFrom-Json $r.result
    $h = ConvertFrom-Json (Get-FsText $d "history.json")
    $script:G6h1 = @{ mem = $o; file = $h }
    # H2: savehist-mode nil は書かない・読むのは常に
    $d2 = New-FsHome $Ctx "hist2" {
        param($h)
        Write-F (Join-Path $h "custom.json") '{"savehist-mode":false}'
        Write-F (Join-Path $h "history.json") '{"command":["h1"]}'
    }
    $r2 = Invoke-FsRun $Ctx $d2 "(function () { return JSON.stringify({cmd: nem.call('minibuffer-history', {name: 'command'})}); })()" @() @("key M-x", "type forward-char", "key RET")
    $script:G6h2 = @{ mem = (ConvertFrom-Json $r2.result); file = (Get-FsText $d2 "history.json") }
    # H3: clear-minibuffer-history（name つき・全部）。マクロを消す delete-kbd-macro もここで
    $d3 = New-FsHome $Ctx "hist3" {
        param($h)
        Write-F (Join-Path $h "history.json") '{"command":["a"],"file":["b"]}'
        Write-F (Join-Path $h "macros.json") '{"m1":[{"name":"forward-char","args":{}}],"m2":[{"name":"forward-char","args":{}}]}'
    }
    $home3 = (Join-Path $d3 "home").Replace([string][char]92, "/")
    $expr3 = @'
(function () {
  var H = 'HOMEDIR';
  var r = {};
  nem.call('clear-minibuffer-history', {name: 'command'});
  r.afterCmd = nem.readFile(H + '/history.json');
  r.hist = nem.call('minibuffer-history', {name: 'command'});
  nem.call('clear-minibuffer-history', {});
  r.afterAll = nem.fileExists(H + '/history.json');
  nem.call('delete-kbd-macro', {name: 'm1'});
  r.macros = nem.readFile(H + '/macros.json');
  return JSON.stringify(r);
})()
'@
    $r3 = Invoke-FsRun $Ctx $d3 ($expr3.Replace("HOMEDIR", $home3))
    $script:G6h3 = ConvertFrom-Json $r3.result
}

function Test-FsG6Unreadable([hashtable]$Ctx) {
    $d = New-FsHome $Ctx "unreadable" {
        param($h)
        Write-F (Join-Path $h "custom.json") '{bad'
        Write-F (Join-Path $h "macros.json") '[1]'
        Write-F (Join-Path $h "history.json") 'not json'
        Write-F (Join-Path $h "compile-commands.json") '"str"'
    }
    $expr = "(function () { var r = {}; function t(f) { try { return f(); } catch (e) { return 'ERR ' + (e && e.message ? e.message : e); } } r.save = t(function () { return nem.call('save-options'); }); r.set = t(function () { nem.call('set-option', {name: 'tab-width', value: 3}); return 'ok'; }); r.comp = t(function () { nem.call('compile', {command: 'echo hi'}); return 'ok'; }); return JSON.stringify(r); })()"
    $r = Invoke-FsRun $Ctx $d $expr @() @("fake 0 ok hi", "key M-x", "type forward-char", "key RET")
    $script:G6u = @{ o = (ConvertFrom-Json $r.result); start = $r.start; custom = (Get-FsText $d "custom.json"); macros = (Get-FsText $d "macros.json"); history = (Get-FsText $d "history.json"); compile = (Get-FsText $d "compile-commands.json") }
}

function Test-FsG6Quiet([hashtable]$Ctx) {
    $script:G6q = @{}
    foreach ($flag in @("-q", "--no-init-file")) {
        $d = New-FsHome $Ctx ("quiet" + ($flag -replace "-", "")) {
            param($h)
            Write-F (Join-Path $h "custom.json") '{"tab-width":7}'
            Write-F (Join-Path $h "macros.json") '{"insert-ab":[{"name":"self-insert-command","args":{"text":"ab"}}]}'
            Write-F (Join-Path $h "history.json") '{"command":["h1"]}'
            Write-F (Join-Path $h "init.js") "globalThis.INIT_RAN = 1;`n"
            Write-F (Join-Path $h "scripts\p.js") "globalThis.P_RAN = 1;`n"
        }
        $expr = "(function () { var r = {}; function t(f) { try { return f(); } catch (e) { return 'ERR ' + (e && e.message ? e.message : e); } } r.tab = nem.getOption('tab-width'); r.init = !!globalThis.INIT_RAN; r.p = !!globalThis.P_RAN; r.pk = nem.packages().map(function (x) { return x.name + ':' + x.origin + ':' + x.status + ':' + (x.reason || ''); }); r.macro = nem.commands().some(function (c) { return c.name == 'insert-ab'; }); r.hist = nem.call('minibuffer-history', {name: 'command'}); r.save = t(function () { return nem.call('save-options'); }); return JSON.stringify(r); })()"
        $r = Invoke-FsRun $Ctx $d $expr @($flag)
        $script:G6q[$flag] = @{ o = (ConvertFrom-Json $r.result); custom = (Get-FsText $d "custom.json"); start = $r.start }
    }
}

function Test-FsG6Dirs([hashtable]$Ctx) {
    $script:G6d = @{}
    # user-scripts-directory の書き方 3 種（相対・状態の置き場の記法・ホームの記法）と package-load-list
    foreach ($case in @(@("rel", "other"), @("state", "~/.nem/other"), @("home", "~/homeother"))) {
        $name = $case[0]; $val = $case[1]
        $d = New-FsHome $Ctx ("dirs-" + $name) {
            param($h)
            Write-F (Join-Path $h "custom.json") ('{"user-scripts-directory":"' + $val + '","package-load-list":["only"]}')
            Write-F (Join-Path $h "init.js") "nem.setOption('user-scripts-directory', 'zzz'); nem.setOption('package-load-list', ['all']);`n"
        }
        $base = Split-Path (Join-Path $d "home") -Parent   # USERPROFILE（隔離）
        if ($name -eq "home") { $target = Join-Path $base "homeother" } else { $target = Join-Path (Join-Path $d "home") "other" }
        Write-F (Join-Path $target "only.js") "globalThis.ONLY_RAN = 1;`n"
        Write-F (Join-Path $target "skip.js") "globalThis.SKIP_RAN = 1;`n"
        $expr = "(function () { return JSON.stringify({only: !!globalThis.ONLY_RAN, skip: !!globalThis.SKIP_RAN, pk: nem.packages().filter(function (x) { return x.origin == 'user'; }).map(function (x) { return x.name + ':' + x.status + ':' + (x.reason || ''); }), dir: nem.getOption('user-scripts-directory')}); })()"
        $r = Invoke-FsRun $Ctx $d $expr
        $script:G6d[$name] = @{ o = (ConvertFrom-Json $r.result); start = $r.start }
    }
}

function Test-FsG6ZVerify([hashtable]$Ctx) {
    if (-not $script:G6h1 -or -not $script:G6u -or -not $script:G6q -or -not $script:G6d) { return }
    $blob = Get-SourceBlob $Ctx
    $h1 = $script:G6h1; $h2 = $script:G6h2; $h3 = $script:G6h3; $u = $script:G6u
    $cmd = @($h1.file.command)
    # §1.7
    $nameOk = (@($script:Recs | Where-Object { $_.id -like "history-name:*" -and $_.attrs.known -ne "true" }).Count -eq 0)
    Ver "§1.7#2" "35bac960" ($nameOk -and $cmd.Count -gt 0 -and @($h1.file.file).Count -eq 1) "history-name のどれかがソースに無い"
    Ver "§1.7#3" "960b45b0" ($cmd.Count -eq 100 -and $cmd[99] -eq "forward-char" -and @($cmd | Where-Object { $_ -eq "forward-char" }).Count -eq 1) "count=$($cmd.Count) last=$($cmd[$cmd.Count - 1]) forward-char=$(@($cmd | Where-Object { $_ -eq 'forward-char' }).Count)（同じ入力は末尾へ 1 つだけ・空の入力は足さない・100 件）"
    $histSrc = Read-Utf8 (Join-Path $Ctx.Root "src\core\Run.cpp")
    Ver "§1.7#4" "83b10dae" ($histSrc -match '!input\.empty\(\) && !r\.secret' -and $histSrc -match 'mb->history\.empty\(\) \|\| impl_->mb->secret') "Run.cpp の履歴に足す条件に secret の除外が無い（静的な確かめ。秘密の入力を実際に打つ確かめは、資格情報の操作が自動の許可を受けられず撃てない）"
    Ver "§1.7#5" "30d829ca" ($h2.file -eq '{"command":["h1"]}' -and (@($h2.mem.cmd) -contains "h1") -and (@($h2.mem.cmd) -contains "forward-char")) "file=$($h2.file) mem=$(@($h2.mem.cmd) -join ',')"
    $e006 = ($cmd[0] -eq "e007")
    Ver "§1.7#6" "ec38b39d" ($cmd.Count -eq 100 -and $cmd[0] -eq "e007" -and $cmd[98] -eq "e105") "first=$($cmd[0]) [98]=$($cmd[98])（保存した 105 件の古い側 5 件が落ち、新しい側が末尾）"
    $afterCmd = ConvertFrom-Json $h3.afterCmd
    Ver "§1.7#7" "81fd43af" (($afterCmd.PSObject.Properties.Name -notcontains "command") -and ($afterCmd.PSObject.Properties.Name -contains "file") -and $h3.afterAll -eq $false -and @($h3.hist).Count -eq 0) "afterCmd=$($h3.afterCmd) afterAllExists=$($h3.afterAll)"
    # §1.3 の 18・§1.4 の 7（読めないファイル）
    $s = [string]$u.start
    $startOk = ($s -match "^読めなかったもの: " -and $s -match "custom\.json" -and $s -match "history\.json" -and $s -match "compile-commands\.json" -and $s -match "macros\.json")
    Ver "§1.3#18" "36b89cfc" ($startOk -and $u.custom -eq "{bad" -and $u.history -eq "not json" -and $u.macros -eq "[1]" -and $u.o.set -eq "ok") "start=$s custom=$($u.custom) history=$($u.history) compile=$($u.compile)"
    Ver "§1.4#7" "58a11784" (([string]$u.o.save) -eq "ERR custom.json に書けません: 起動のときに読めなかったので上書きしません（直して nem を起動し直す）" -and $u.custom -eq "{bad") "save=$($u.o.save) custom=$($u.custom)"
    # §1.3 の 9（-q）
    $q = $script:G6q["-q"]; $q2 = $script:G6q["--no-init-file"]
    function QOk($x) { $x.o.tab -ne 7 -and $x.o.init -eq $false -and $x.o.p -eq $false -and $x.o.macro -eq $true -and (@($x.o.hist) -contains "h1") -and ((@($x.o.pk) -join "|") -match "p:user:disabled:-q で起動しているので読まない") -and ((@($x.o.pk) -join "|") -match "grep:built-in:loaded") -and ([string]$x.o.save) -eq "ERR -q で起動しているので custom.json に保存しません" -and $x.custom -eq '{"tab-width":7}' -and -not ([string]$x.start -match "パッケージを読み込まなかった") }
    Ver "§1.3#9" "029674d6" ((QOk $q) -and (QOk $q2)) "q=$($q.o | ConvertTo-Json -Compress -Depth 4) start=$($q.start)"
    # §1.3 の 10（user-scripts-directory・package-load-list は custom.json の値だけ・書き方 3 種）
    $dOk = $true; $why = ""
    foreach ($k in @("rel", "state", "home")) {
        $x = $script:G6d[$k]
        if (-not ($x.o.only -eq $true -and $x.o.skip -eq $false -and ($x.o.dir -eq "zzz") -and -not ([string]$x.start -match "パッケージを読み込まなかった"))) { $dOk = $false; $why += "$k=$($x.o | ConvertTo-Json -Compress -Depth 4) " }
    }
    Ver "§1.3#10" "740df5e4" $dOk $why
}
