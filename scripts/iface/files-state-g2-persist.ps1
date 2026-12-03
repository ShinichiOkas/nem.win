# グループ 2: 状態のファイルの書き出し（custom.json・macros.json・compile-commands.json・history.json の形・規則）
# 正規形（commands.md §3.3: 鍵を並べ替えた 1 行の詰めた JSON・/ をエスケープしない）に書き直す（鍵は序数の順）
function ConvertTo-CanonOrdinal($v) {
    if ($null -eq $v) { return "null" }
    if ($v -is [string]) { $bs = [string][char]92; $s = $v.Replace($bs, $bs + $bs).Replace([string][char]34, $bs + [string][char]34).Replace("`n", $bs + "n").Replace("`r", $bs + "r").Replace("`t", $bs + "t"); return ([string][char]34 + $s + [string][char]34) }
    if ($v -is [bool]) { return $(if ($v) { "true" } else { "false" }) }
    if ($v -is [System.ValueType]) { return ([string]$v) }
    if ($v -is [System.Collections.IEnumerable] -and $v -isnot [pscustomobject]) { return "[" + ((@($v) | ForEach-Object { ConvertTo-CanonOrdinal $_ }) -join ",") + "]" }
    $names = @($v.PSObject.Properties | ForEach-Object { $_.Name }); [System.Array]::Sort($names, [System.StringComparer]::Ordinal)
    return "{" + (($names | ForEach-Object { (ConvertTo-CanonOrdinal $_) + ":" + (ConvertTo-CanonOrdinal $v.$_) }) -join ",") + "}"
}
function Test-FsG2Persist([hashtable]$Ctx) {
    $d = New-FsHome $Ctx "persist" {
        param($h)
        # 読む側が空白・改行・鍵の順に依存しないこと（§1.2）: 整形した JSON を置く
        Write-F (Join-Path $h "custom.json") '{"never-declared":{"a":[1]},"@faces":{"string":{"fg":"#00FF00"}}}'
        Write-F (Join-Path $h "macros.json") "{`n  `"pre-macro`": [ { `"name`": `"forward-char`", `"args`": {} } ]`n}`n"
    }
    $expr = @'
(function () {
  var r = {};
  function t(f) { try { return f(); } catch (e) { return 'ERR ' + e; } }
  r.setTab = t(function () { nem.call('set-option', {name: 'tab-width', value: 4}); return 'ok'; });
  r.setLocal = t(function () { nem.call('set-option', {name: 'fill-column', value: 100, local: true}); return 'ok'; });
  r.setRaw = t(function () { nem.call('set-option', {name: 'remote-allow-write', value: true}); return 'ok'; });
  r.face = t(function () { nem.setFace('keyword', {fg: '#C03030', bold: true, italic: true}); nem.setFace('comment', {fg: 8, italic: true}); nem.setFace('type', {bg: 17, underline: false, strike: true}); nem.setFace('number', {fg: '@link'}); nem.setFace('function', {fg: '@nosuchcolorname'}); return 'ok'; });
  r.save = t(function () { return nem.call('save-options'); });
  r.name = t(function () { nem.call('name-last-kbd-macro', {name: 'insert-ab'}); return 'ok'; });
  r.cnt0 = t(function () { nem.call('insert', {text: 'abc'}); nem.gotoChar(1); try { nem.call('pre-macro', {count: 0}); } catch (e) { return 'point=' + nem.point() + ' end=' + nem.bufferString().length + ' err=' + e; } return 'point=' + nem.point() + ' end=' + nem.bufferString().length + ' noerr'; });
  r.cnt1 = t(function () { nem.gotoChar(1); nem.call('pre-macro', {}); return 'point=' + nem.point(); });
  r.comp = t(function () { nem.call('compile', {command: 'echo hi'}); return 'ok'; });
  r.buf = nem.bufferString(); r.bn = nem.bufferName();
  r.cmds = nem.commands().map(function (c) { return c.name; });
  r.hist = nem.call('minibuffer-history', {name: 'command'});
  return JSON.stringify(r);
})()
'@
    $before = @("fake 0 ok hi", "key M-x", "type forward-char", "key RET", "key C-x", "key (", "type ab", "key C-x", "key )", "key C-x", "key e")
    $r = Invoke-FsRun $Ctx $d $expr @() $before
    $o = ConvertFrom-Json $r.result
    $files = @{}
    foreach ($f in @("custom.json", "macros.json", "compile-commands.json", "history.json")) {
        $b = Get-FsFile $d $f
        if ($null -eq $b) { Put "file:$f" @{ kind = "書かれない" }; continue }
        $bom = ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF)
        $txt = [System.Text.Encoding]::UTF8.GetString($b)
        $kind = "json"; $j = $null
        try { $j = ConvertFrom-Json $txt } catch { $kind = "壊れた JSON" }
        # 書き出しの正規形（鍵を並べ替えた 1 行の詰めた JSON・/ をエスケープしない）
        $files[$f] = @{ txt = $txt; j = $j; bom = $bom; kind = $kind; bytes = $b }
        $writers = @()
        $md = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")
        foreach ($l in ($md -split "\r?\n")) { if ($l -match ('^\|\s*`' + [regex]::Escape($f) + '`\s*\|([^|]*)\|')) { $writers = @([regex]::Matches(($Matches[1] -replace '（[^）]*）', ""), '`([a-z][a-z0-9-]+)`') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique) } }
        $present = @($writers | Where-Object { $o.cmds -contains $_ })
        $a = @{ kind = $kind; bom = ([string]$bom).ToLower() }
        if ($present.Count -gt 0) { $a.writers = ($present -join ",") }
        Put "file:$f" $a
        if ($f -eq "custom.json" -and $kind -eq "json") { $cs = Get-CustomShape $j; Put "shape:custom.json" @{ valid = $cs.valid } }
        elseif ($kind -eq "json") { Put "shape:$f" @{ shape = (Get-Shape $j $true) } }
    }
    $script:G2 = @{ o = $o; files = $files; dir = $d; echo = $r.start; text = $r.text }
    # --- rule の検証
    $FS = $script:G2.files; $o = $script:G2.o
    $canonOk = $true; $why = ""
    foreach ($fk in $FS.Keys) {
        $f = $fk; $x = $FS[$fk]
        $canon = ConvertTo-CanonOrdinal $x.j
        if ($x.bom) { $canonOk = $false; $why += "$f に BOM。" }
        if ($x.txt.Trim() -cne $canon) { $canonOk = $false; $why += "$f が正規形（鍵の順・1 行・詰めた JSON）でない。" }
    }
    Ver "§1.2#1" "1bd1e692" ($canonOk -and ($o.cmds -contains "pre-macro")) "$why pre-macro(整形した macros.json)=$($o.cmds -contains 'pre-macro')"
    $c = $FS["custom.json"].j
    $fc = $c."@faces"
    $faceKeysOk = $true
    foreach ($fp in $fc.PSObject.Properties) { foreach ($k in $fp.Value.PSObject.Properties) { if ($k.Name -notin @("fg", "bg", "bold", "italic", "underline", "strike")) { $faceKeysOk = $false }; if ($k.Name -in @("bold", "italic", "underline", "strike") -and $k.Value -ne $true) { $faceKeysOk = $false } } }
    $names = @($c.PSObject.Properties.Name)
    Ver "§1.4#1" "2be01208" ($names -contains "@faces" -and ($c."tab-width" -is [int] -or $c."tab-width" -is [long])) "custom=$($FS['custom.json'].txt)"
    Ver "§1.4#2" "4d554166" (($names -contains "tab-width") -and ($names -contains "never-declared") -and ($names -notcontains "fill-column")) "names=$($names -join ',')（tab-width は全体・never-declared は未宣言の書き戻し・fill-column は local で書かない）"
    Ver "§1.4#3" "95482df9" ($faceKeysOk -and ($fc.type.PSObject.Properties.Name -notcontains "underline") -and $fc.type.strike -eq $true) "faces=$($fc | ConvertTo-Json -Compress)"
    Ver "§1.4#4" "20c0c1d6" (($fc.type.bg -is [int] -or $fc.type.bg -is [long]) -and $fc.type.bg -eq 17) "type.bg=$($fc.type.bg)"
    Ver "§1.4#5" "996f9219" ($fc.keyword.fg -ceq "#c03030" -and $fc.string.fg -ceq "#00ff00") "keyword=$($fc.keyword.fg) string=$($fc.string.fg)（大文字で与えた色を小文字で書く）"
    Ver "§1.4#6" "ea741ff8" ($fc.number.fg -ceq "@link" -and $fc.function.fg -ceq "@nosuchcolorname") "number=$($fc.number.fg) function=$($fc.function.fg)"
    $m = $FS["macros.json"].j
    Ver "§1.5#1" "d4e92b93" ($m."insert-ab"[0].name -eq "self-insert-command" -and $m."pre-macro"[0].name -eq "forward-char") "macros=$($FS['macros.json'].txt)"
    Ver "§1.5#2" "918062f6" ($m."pre-macro"[0].PSObject.Properties.Name -contains "args" -and $m."insert-ab"[0].args.text -eq "ab") "macros=$($FS['macros.json'].txt)"
    Ver "§1.5#5" "18a85ba3" (@($m.PSObject.Properties.Name | Sort-Object) -join "," -eq "insert-ab,pre-macro") "macros=$($FS['macros.json'].txt)（最後に記録した無名のマクロは書かない）"
    $cc = $FS["compile-commands.json"].j
    $ccp = @($cc.PSObject.Properties)
    Ver "§1.6#1" "d27a1489" (($ccp.Count -eq 1) -and ($ccp[0].Value -is [string]) -and ($ccp[0].Name -match "^[A-Za-z]:[\\/]")) "compile=$($FS['compile-commands.json'].txt)"
    Ver "§1.6#2" "cdbef31b" (@($cc.PSObject.Properties)[0].Value -eq "echo hi") "compile=$($FS['compile-commands.json'].txt)"
    $h = $FS["history.json"].j
    Ver "§1.7#1" "12c5df35" ($h.command[0] -eq "forward-char" -and ($h.command -is [array] -or $h.command -is [string])) "history=$($FS['history.json'].txt)"
    $osd = Read-Utf8 (Join-Path $Ctx.Root "docs\osdepend\files-state.md")
    $cm = [regex]::Match([string]$o.cnt0, "point=(\d+) end=(\d+)")
    Ver "§1.5#4" "70214876" ($cm.Success -and $cm.Groups[1].Value -eq $cm.Groups[2].Value -and $o.cnt1 -eq "point=2") "cnt0=$($o.cnt0) cnt1=$($o.cnt1)（count 0 は誤りが出るまで流す・count 省略は 1 回）"
    Ver "§1.6#4" "68eb4cea" ($osd -match "(?m)^## 1\.6 ") "osdepend に §1.6 が無い"
}
