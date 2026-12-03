# グループ 5: ファイルの読み書き（§3.1〜§3.6: 文字コードの判定・改行・保存・開く・フック・coding のコマンド・describe-coding-system）
function Get-Cp932 { try { [void][System.Text.Encoding]::RegisterProvider([System.Text.CodePagesEncodingProvider]::Instance) } catch {}; [System.Text.Encoding]::GetEncoding(932) }
function Get-Hex([byte[]]$b) { if ($null -eq $b) { "(無い)" } else { (($b | ForEach-Object { $_.ToString("x2") }) -join " ") } }

# A. 読む（判定の順・BOM・改行・空・開く・名前）
function Test-FsG5Read([hashtable]$Ctx) {
    $cp = Get-Cp932
    $u8 = New-Object System.Text.UTF8Encoding($false)
    $d = New-FsHome $Ctx "coding" {
        param($h)
        $w = Join-Path (Split-Path $h -Parent) "work"
        if (Test-Path -LiteralPath $w) { Remove-Item -LiteralPath $w -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $w | Out-Null
        Write-B (Join-Path $w "bom.txt") ([byte[]](0xEF, 0xBB, 0xBF) + $u8.GetBytes("h" + [char]0xE9 + "llo`n"))
        Write-B (Join-Path $w "sjis.txt") ($cp.GetBytes(([string][char]0x65E5) + [char]0x672C + [char]0x2460 + [char]0xFF5E + "`r`nx`r`n"))
        Write-B (Join-Path $w "bad.txt") ([byte[]](0xFF, 0xFF, 0xFF, 0x41))
        Write-B (Join-Path $w "mixed.txt") ($u8.GetBytes("a`r`nb`nc`rd"))
        Write-B (Join-Path $w "late.txt") ($u8.GetBytes("a`r`nb`r`nc`r`nd`ne`n"))
        Write-B (Join-Path $w "cronly.txt") ($u8.GetBytes("x`ry`r`nz`r`nw`r`n"))
        Write-B (Join-Path $w "empty.txt") ([byte[]]@())
        Write-B (Join-Path $w "plain.txt") ($u8.GetBytes("caf" + [char]0xE9 + "`n"))
        Write-F (Join-Path $w "sub1\same.txt") "one`n"
        Write-F (Join-Path $w "sub2\same.txt") "two`n"
        Write-F (Join-Path $w "a\n.txt") "aa`n"
    }
    $w = (Join-Path $d "work").Replace([string][char]92, "/")
    $expr = @'
(function () {
  var W = 'WORKDIR';
  var r = {};
  function t(f) { try { return f(); } catch (e) { return 'ERR ' + (e && e.message ? e.message : e); } }
  function open(n) { return t(function () { return nem.call('find-file', {path: W + '/' + n}); }); }
  function desc() { return t(function () { return nem.call('describe-coding-system'); }); }
  function msg() { return t(function () { return nem.call('current-message'); }); }
  function codes() { return nem.bufferString().split('').map(function (c) { return c.charCodeAt(0).toString(16); }); }
  var bn;
  bn = open('bom.txt'); r.bom = {bn: bn, d: desc(), s: nem.bufferString(), hasBomChar: nem.bufferString().charCodeAt(0) === 0xFEFF};
  bn = open('sjis.txt'); r.sjis = {bn: bn, d: desc(), codes: codes()};
  bn = open('bad.txt'); r.bad = {bn: bn};
  bn = open('mixed.txt'); r.mixed = {bn: bn, d: desc(), codes: codes()};
  bn = open('late.txt'); r.late = {bn: bn, d: desc(), codes: codes()};
  bn = open('cronly.txt'); r.cronly = {bn: bn, d: desc(), codes: codes()};
  bn = open('empty.txt'); r.empty = {bn: bn, d: desc(), s: nem.bufferString()};
  bn = open('plain.txt'); r.plain = {bn: bn, d: desc()};
  r.again = open('plain.txt');
  r.norm = open('sub1/../plain.txt');
  r.same1 = open('sub1/same.txt'); r.same2 = open('sub2/same.txt');
  r.dir = open('sub1'); r.dirBn = nem.bufferName(); r.dirMode = t(function () { return nem.call('mode-info'); });
  r.newf = open('nonexist.txt'); r.newMsg = msg(); r.newBn = nem.bufferName(); r.newDesc = desc(); r.newInfo = t(function () { return nem.call('buffer-info'); });
  open('a/n.txt'); r.rel = t(function () { return nem.call('find-file', {path: 'n.txt'}); }); r.relBn = nem.bufferName();
  r.home = t(function () { nem.call('find-file', {path: '~/home-probe.txt'}); return nem.call('buffer-info').file; });
  nem.call('switch-to-buffer', {name: '*scratch*'});
  return JSON.stringify(r);
})()
'@
    $expr = $expr.Replace("WORKDIR", $w)
    $r = Invoke-FsRun $Ctx $d $expr
    $o = ConvertFrom-Json $r.result
    $script:G5a = @{ o = $o; work = $w; d = $d; nonexistExists = (Test-Path -LiteralPath (Join-Path $d "work\nonexist.txt")) }
}

# B. 書く・保存・フック・読み直し・coding のコマンドの意味
function Test-FsG5Write([hashtable]$Ctx) {
    $u8 = New-Object System.Text.UTF8Encoding($false)
    $cp = Get-Cp932
    $d = New-FsHome $Ctx "write" {
        param($h)
        $w = Join-Path (Split-Path $h -Parent) "work"
        if (Test-Path -LiteralPath $w) { Remove-Item -LiteralPath $w -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $w | Out-Null
        Write-F (Join-Path $w "a\n.txt") "aa`n"
        Write-F (Join-Path $w "b\keep.txt") "bb`n"
        Write-F (Join-Path $w "plain2.txt") "plain two`n"
        Write-F (Join-Path $w "plain3.txt") "plain three`n"
        Write-B (Join-Path $w "bom.txt") ([byte[]](0xEF, 0xBB, 0xBF) + $u8.GetBytes("h" + [char]0xE9 + "llo`n"))
        Write-B (Join-Path $w "e.txt") ($u8.GetBytes("caf" + [char]0xE9 + "`n"))
        Write-B (Join-Path $w "mixed.txt") ($u8.GetBytes("a`r`nb`nc`rd"))
        Write-B (Join-Path $w "late.txt") ($u8.GetBytes("a`r`nb`r`nc`r`nd`ne`n"))
        Write-B (Join-Path $w "sjis.txt") ($cp.GetBytes(([string][char]0x65E5) + [char]0x672C + "`r`nx`r`n"))
    }
    $w = (Join-Path $d "work").Replace([string][char]92, "/")
    $expr = @'
(function () {
  var W = 'WORKDIR';
  var r = {};
  function t(f) { try { return f(); } catch (e) { return 'ERR ' + (e && e.message ? e.message : e); } }
  function msg() { return t(function () { return nem.call('current-message'); }); }
  function info() { return t(function () { return nem.call('buffer-info'); }); }
  function desc() { return t(function () { return nem.call('describe-coding-system'); }); }
  globalThis.AH = []; globalThis.FFH = []; globalThis.BADN = 0;
  nem.addHook('after-save-hook', 'ah', function (b) { globalThis.AH.push(b); });
  nem.addHook('find-file-hook', 'ffh', function (b) { globalThis.FFH.push(b); });
  nem.addHook('find-file-hook', 'ffh-gone', function (b) { globalThis.GONE = (globalThis.GONE || 0) + 1; });
  nem.removeHook('find-file-hook', 'ffh-gone');
  nem.call('find-file', {path: W + '/new1.txt'}); r.new1Msg = msg(); r.ffhNew = globalThis.FFH.slice(); r.gone = globalThis.GONE || 0;
  nem.call('insert', {text: 'x\n' + String.fromCharCode(233)});
  r.setMsg = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'utf-8-with-signature', eol: 'crlf'}); return msg(); });
  r.setInfo = info();
  r.save1 = t(function () { return nem.call('save-buffer'); }); r.save1Msg = msg(); r.save1Info = info(); r.ah1 = globalThis.AH.slice();
  r.save2 = t(function () { return nem.call('save-buffer'); }); r.save2Msg = msg();
  nem.call('find-file', {path: W + '/new2.txt'}); nem.call('insert', {text: String.fromCodePoint(0x1F600)});
  nem.call('set-buffer-file-coding-system', {coding: 'cp932'});
  r.cp932save = t(function () { return nem.call('save-buffer'); }); r.cp932Info = info(); r.cp932Exists = nem.fileExists(W + '/new2.txt');
  nem.call('set-buffer-file-coding-system', {coding: 'utf-8'});
  r.u8save = t(function () { return nem.call('save-buffer'); });
  nem.call('switch-to-buffer', {name: 'nofile'}); nem.call('insert', {text: 'abc'});
  r.nofile = t(function () { return nem.call('save-buffer'); });
  r.nofilePath = t(function () { nem.call('save-buffer', {path: W + '/saved-nofile.txt'}); return nem.bufferName(); });
  r.nofileMode = t(function () { return nem.call('mode-info'); });
  nem.call('switch-to-buffer', {name: 'nofilejs'}); nem.call('insert', {text: 'var a;'});
  r.jsMode = t(function () { nem.call('save-buffer', {path: W + '/saved-nofile.js'}); return nem.call('mode-info'); });
  nem.call('find-file', {path: W + '/a/n.txt'});
  nem.call('switch-to-buffer', {name: 'nofile2'}); nem.call('insert', {text: 'zz'});
  r.dup = t(function () { nem.call('save-buffer', {path: W + '/b/n.txt'}); return nem.bufferName(); });
  nem.call('switch-to-buffer', {name: 'nofile3'}); nem.call('insert', {text: 'wf'});
  r.wf = t(function () { nem.call('write-file', {path: W + '/wf.txt'}); return nem.bufferName(); });
  nem.call('find-file', {path: W + '/mixed.txt'}); r.mixedD = desc(); nem.call('insert', {text: 'Q'});
  r.mixedSave = t(function () { return nem.call('save-buffer'); });
  nem.call('find-file', {path: W + '/late.txt'}); nem.call('insert', {text: 'Q'});
  r.lateSave = t(function () { return nem.call('save-buffer'); });
  nem.addHook('find-file-hook', 'bad', function () { globalThis.BADN++; throw new Error('hook-boom'); });
  nem.call('find-file', {path: W + '/plain2.txt'}); r.badMsg = msg(); r.badN1 = globalThis.BADN;
  globalThis.FFH.length = 0;
  nem.call('find-file', {path: W + '/plain3.txt'}); r.badN2 = globalThis.BADN; r.ffh3 = globalThis.FFH.slice();
  nem.call('find-file', {path: W + '/plain2.txt'}); nem.call('insert', {text: 'ZZZ'});
  r.revert = t(function () { nem.call('revert-buffer'); return msg(); }); r.revertText = nem.bufferString();
  nem.call('switch-to-buffer', {name: 'nofile4'});
  r.revertNofile = t(function () { nem.call('revert-buffer'); return 'noerr'; }); nem.call('insert', {text: 'q'});
  r.revertDired = t(function () { nem.call('find-file', {path: W + '/b'}); nem.call('revert-buffer'); return 'noerr'; });
  nem.call('find-file', {path: W + '/e.txt'});
  nem.call('set-buffer-file-coding-system', {coding: 'cp932'});
  r.explicitRevert = t(function () { nem.call('revert-buffer'); return desc(); }); r.explicitRevertText = nem.bufferString();
  r.rc1 = t(function () { nem.call('revert-buffer-with-coding-system', {coding: 'cp932'}); return desc(); }); r.rc1Text = nem.bufferString().split('').map(function (c) { return c.charCodeAt(0).toString(16); });
  r.rc1Forget = t(function () { nem.call('revert-buffer-with-coding-system', {coding: 'utf-8'}); return desc(); });
  nem.call('set-buffer-file-coding-system', {coding: 'cp932'});
  r.rc2 = t(function () { nem.call('revert-buffer-with-coding-system', {}); return desc(); }); r.rc2Text = nem.bufferString();
  nem.call('find-file', {path: W + '/bom.txt'});
  r.rcBom = t(function () { nem.call('revert-buffer-with-coding-system', {coding: 'cp932'}); return desc(); }); r.rcBomFirst = nem.bufferString().charCodeAt(0).toString(16);
  nem.call('revert-buffer-with-coding-system', {});
  r.eolOnly = t(function () { nem.call('set-buffer-file-coding-system', {eol: 'dos'}); return desc(); }); r.eolOnlyMsg = msg();
  r.cp = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'cp932'}); return desc(); });
  r.u8 = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'utf-8'}); return desc(); });
  r.sig = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'utf-8-with-signature-unix'}); return desc(); });
  r.round = ['utf-8-unix', 'utf-8-dos', 'utf-8-with-signature-unix', 'utf-8-with-signature-dos', 'cp932-unix', 'cp932-dos'].map(function (n) { return t(function () { nem.call('set-buffer-file-coding-system', {coding: n}); return desc().name === n; }); });
  nem.call('find-file', {path: W + '/sjis.txt'});
  return JSON.stringify(r);
})()
'@
    $expr = $expr.Replace("WORKDIR", $w)
    $r = Invoke-FsRun $Ctx $d $expr @() @() @("key C-x", "key b", "type nofile4", "key RET", "key C-x", "key C-s", "dump", "key C-g", "key C-x", "key C-f", ("type " + $w + "/sjis.txt"), "key RET")
    $o = ConvertFrom-Json $r.result
    $files = @{}
    foreach ($f in (Get-ChildItem -LiteralPath (Join-Path $d "work") -Recurse -File)) { $files[$f.FullName.Substring((Join-Path $d "work").Length + 1).Replace("\", "/")] = [System.IO.File]::ReadAllBytes($f.FullName) }
    $script:G5b = @{ o = $o; work = $w; d = $d; files = $files; text = $r.text }
}

# C. coding の引数の綴り（§3.6 の表）。仕様の表から取った綴りを 1 つずつ実機に与える
function Test-FsG5Table([hashtable]$Ctx) {
    $md = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")
    $items = New-Object System.Collections.ArrayList
    $inTable = $false
    foreach ($l in ($md -split "\r?\n")) {
        if ($l -match '^\| 引数 \| 受ける値') { $inTable = $true; continue }
        if ($inTable -and $l -notmatch '^\|') { break }
        if (-not $inTable -or $l -match '^\|\s*-') { continue }
        $cells = Split-MdRow $l
        $arg = ($cells[0] -replace '`', ''); $vals = $cells[1]
        $pre = if ($vals -match '別名') { $vals.Substring(0, $vals.IndexOf('別名')) } else { $vals }
        foreach ($m in [regex]::Matches(($pre -replace '末尾に.*', ''), '`([a-z0-9_-]+)`')) { [void]$items.Add(@("accept", $arg, $m.Groups[1].Value)) }
        if ($vals -match '別名\s+((?:`[^`]+`[・、]?)+)\s*は\s*`([a-z0-9-]+)`') { foreach ($m in [regex]::Matches($Matches[1], '`([^`]+)`')) { [void]$items.Add(@("alias", $arg, $m.Groups[1].Value)) } }
        foreach ($m in [regex]::Matches($vals, '`([a-z0-9_-]+)`＝(\w+)')) { [void]$items.Add(@("alias", $arg, $m.Groups[1].Value)) }
        if ($vals -match '末尾に\s*((?:`-[a-z]+`[・、]?)+)\s*を付けてよい') { foreach ($m in [regex]::Matches($Matches[1], '`(-[a-z]+)`')) { [void]$items.Add(@("suffix", $arg, $m.Groups[1].Value)) } }
    }
    $js = ($items | ForEach-Object { "['" + $_[0] + "','" + $_[1] + "','" + $_[2] + "']" }) -join ","
    $d = New-FsHome $Ctx "coding-table" { param($h) }
    $expr = @'
(function () {
  var items = [ITEMS];
  var out = [];
  function t(f) { try { return f(); } catch (e) { return 'ERR ' + (e && e.message ? e.message : e); } }
  items.forEach(function (it) {
    var kind = it[0], arg = it[1], tok = it[2];
    var a = {};
    if (kind === 'suffix') { a.coding = 'utf-8' + tok; } else { a[arg] = tok; }
    nem.call('set-buffer-file-coding-system', {coding: 'utf-8', eol: 'lf'});
    var res = t(function () { nem.call('set-buffer-file-coding-system', a); return nem.call('describe-coding-system'); });
    out.push({kind: kind, arg: arg, tok: tok, res: res});
  });
  var bad = {};
  bad.coding = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'euc-jp'}); return 'noerr'; });
  bad.eol = t(function () { nem.call('set-buffer-file-coding-system', {eol: 'cr'}); return 'noerr'; });
  bad.sig = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'cp932-with-signature'}); return 'noerr'; });
  bad.caseU = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'UTF-8'}); return nem.call('describe-coding-system').coding; });
  bad.name = t(function () { nem.call('set-buffer-file-coding-system', {coding: 'utf-8-with-signature-dos'}); return nem.call('describe-coding-system'); });
  return JSON.stringify({items: out, bad: bad});
})()
'@
    $expr = $expr.Replace("ITEMS", $js)
    $r = Invoke-FsRun $Ctx $d $expr
    $o = ConvertFrom-Json $r.result
    $script:G5c = @{ o = $o }
    foreach ($x in $o.items) {
        $res = $x.res
        $okres = ($res -isnot [string])
        if ($x.kind -eq "accept") {
            $want = $(if ($x.arg -eq "coding") { $x.tok -replace "-with-signature$", "" } else { $x.tok })
            $got = $(if ($okres) { $(if ($x.arg -eq "coding") { $res.coding } else { $res.eol }) } else { "" })
            Put "accept:$($x.arg):$($x.tok)" @{ ok = ([string]($okres -and $got -eq $want)).ToLower() }
        } elseif ($x.kind -eq "alias") {
            Put "alias:$($x.arg):$($x.tok)" @{ target = $(if ($okres) { $(if ($x.arg -eq "coding") { $res.coding } else { $res.eol }) } else { "（誤り: $res）" }) }
        } else {
            $dos = ($x.tok -eq "-dos")
            Put "suffix:$($x.arg):$($x.tok)" @{ ok = ([string]($okres -and $res.eol -eq $(if ($dos) { "crlf" } else { "lf" }))).ToLower() }
        }
    }
}

function Test-FsG5ZVerify([hashtable]$Ctx) {
    if (-not $script:G5a -or -not $script:G5b -or -not $script:G5c) { return }
    $a = $script:G5a.o; $b = $script:G5b.o; $f = $script:G5b.files; $c = $script:G5c.o
    $blob = Get-SourceBlob $Ctx
    function IsD($x, [string]$coding, [string]$eol, [bool]$bom) { ($x -isnot [string]) -and $x.coding -eq $coding -and $x.eol -eq $eol -and $x.bom -eq $bom }
    $codesA = @($a.mixed.codes)
    Put "shape:describe-coding-system" @{ keys = ((@($a.plain.d.PSObject.Properties | ForEach-Object { $_.Name + ":" + (Get-Shape $_.Value $false) }) | Sort-Object) -join ",") }
    # §3.1
    Ver "§3.1#1" "57c98328" (-not $a.bom.hasBomChar -and ($codesA -join ",") -eq "61,d,a,62,a,63,d,64" -and (@($a.sjis.codes) -join ",") -eq "65e5,672c,2460,ff5e,a,78,a") "bom=$($a.bom.hasBomChar) mixed=$($codesA -join ',') sjis=$(@($a.sjis.codes) -join ',')"
    Ver "§3.1#2" "145368e7" ((IsD $a.newDesc "utf-8" "lf" $false) -and (IsD $a.bom.d "utf-8" "lf" $true) -and (IsD $a.sjis.d "cp932" "crlf" $false)) "new=$($a.newDesc | ConvertTo-Json -Compress) bom=$($a.bom.d | ConvertTo-Json -Compress)"
    Ver "§3.1#3" "f3ad6cad" (([string]$a.bad.bn) -match "^ERR Cannot read" -and ([string]$c.bad.coding) -match "^ERR 文字コードは utf-8・utf-8-with-signature・cp932 のどれか") "bad=$($a.bad.bn) coding=$($c.bad.coding)"
    # §3.2
    Ver "§3.2#1" "4cbb8f57" ((IsD $a.bom.d "utf-8" "lf" $true) -and -not $a.bom.hasBomChar -and ((([string]$b.rcBom) -match "Cannot read") -or ($b.rcBom.bom -eq $false -and $b.rcBomFirst -ne "feff"))) "bom=$($a.bom.d | ConvertTo-Json -Compress) rcBom=$($b.rcBom | ConvertTo-Json -Compress) first=$($b.rcBomFirst)"
    Ver "§3.2#2" "503fb784" ((IsD $a.sjis.d "cp932" "crlf" $false) -and ([string]$a.bad.bn) -eq ("ERR Cannot read " + $script:G5a.work.Replace('/', '\') + "\bad.txt: 文字コードが読めません（utf-8・cp932 のどれでもない）") -and (@($b.rc1Text) -join ",") -eq "63,61,66,ff83,ff69,a") "bad=$($a.bad.bn) rc1=$(@($b.rc1Text) -join ',')"
    # 3: 最初の 3 つの改行（LF か CR LF。単独の CR は数えない）。混ざれば lf（CR はそのまま文字）・そろって CR LF なら crlf（すべての CR LF を LF に。後ろの LF はそのまま）
    $lateCodes = @($a.late.codes) -join ","; $crCodes = @($a.cronly.codes) -join ","
    Ver "§3.2#3" "b0dd62b1" ((IsD $a.mixed.d "utf-8" "lf" $false) -and ($codesA -join ",") -eq "61,d,a,62,a,63,d,64" -and (IsD $a.plain.d "utf-8" "lf" $false) -and (IsD $a.late.d "utf-8" "crlf" $false) -and $lateCodes -eq "61,a,62,a,63,a,64,a,65,a" -and (IsD $a.cronly.d "utf-8" "crlf" $false) -and $crCodes -eq "78,d,79,a,7a,a,77,a") "mixed=$($a.mixed.d | ConvertTo-Json -Compress) codes=$($codesA -join ',') late=$($a.late.d | ConvertTo-Json -Compress) $lateCodes cronly=$($a.cronly.d | ConvertTo-Json -Compress) $crCodes"
    Ver "§3.2#4" "8f965513" ((Get-Hex $f["mixed.txt"]) -eq "51 61 0d 0a 62 0a 63 0d 64" -and (Get-Hex $f["late.txt"]) -eq "51 61 0d 0a 62 0d 0a 63 0d 0a 64 0d 0a 65 0d 0a") "mixed bytes=$(Get-Hex $f['mixed.txt']) late bytes=$(Get-Hex $f['late.txt'])"
    Ver "§3.2#5" "145c6ccb" ((IsD $a.sjis.d "cp932" "crlf" $false) -and $b.cp.bom -eq $false) "sjis=$($a.sjis.d | ConvertTo-Json -Compress)"
    Ver "§3.2#6" "7ab4abfb" ((IsD $a.empty.d "utf-8" "lf" $false) -and $a.empty.s -eq "") "empty=$($a.empty.d | ConvertTo-Json -Compress)"
    # §3.3
    $atomic = $blob -match "MoveFileExW|ReplaceFileW"
    Ver "§3.3#1" "a36a77bc" ((Get-Hex $f["new1.txt"]) -eq "ef bb bf 78 0d 0a c3 a9" -and $b.cp932save -eq "ERR cp932 で表せない文字があります（😀）。M-x set-buffer-file-coding-system で utf-8 にしてください" -and $b.cp932Info.modified -eq $true -and $b.cp932Exists -eq $false) "new1=$(Get-Hex $f['new1.txt']) err=$($b.cp932save) modified=$($b.cp932Info.modified) exists=$($b.cp932Exists)"
    Ver "§3.3#2" "6fbdaadd" ((Get-Hex $f["new1.txt"]).StartsWith("ef bb bf")) "new1=$(Get-Hex $f['new1.txt'])"
    $wrote = "Wrote " + $script:G5b.work.Replace('/', '\') + "\new1.txt"
    Ver "§3.3#3" "521ebc17" ($atomic -and $b.save1Msg -eq $wrote -and $b.save1Info.modified -eq $false -and (@($b.ah1) -join ",") -eq "new1.txt") "atomic=$atomic msg=$($b.save1Msg) want=$wrote modified=$($b.save1Info.modified) hook=$(@($b.ah1) -join ',')"
    $promptOk = $script:G5b.text -match "File to save in: "
    Ver "§3.3#17" "8f0e7d1a" ($b.save2Msg -eq "(No changes need to be saved)" -and $b.nofile -eq "ERR Buffer has no file（path を与える）" -and $b.nofilePath -eq "saved-nofile.txt" -and $b.dup -eq "n.txt<2>" -and $promptOk -and ([string]($b.jsMode | ConvertTo-Json -Compress) -match "js") -and ([string]($b.nofileMode | ConvertTo-Json -Compress) -notmatch "js")) "save2=$($b.save2Msg) nofile=$($b.nofile) path=$($b.nofilePath) dup=$($b.dup) prompt=$promptOk jsMode=$($b.jsMode | ConvertTo-Json -Compress) nofileMode=$($b.nofileMode | ConvertTo-Json -Compress)"
    Ver "§3.3#18" "42f88942" ($b.wf -eq "wf.txt" -and (Get-Hex $f["wf.txt"]) -eq "77 66") "wf=$($b.wf) bytes=$(Get-Hex $f['wf.txt'])"
    $noBackup = @($f.Keys | Where-Object { $_ -match "~$|(^|/)#.*#$" }).Count -eq 0
    Ver "§3.3#19" "aea258f2" $noBackup "files=$(@($f.Keys) -join ',')"
    Ver "§3.3#20" "e5fb786a" (-not ($blob -match "before-save-hook")) "ソースに before-save-hook がある"
    # §3.4
    Ver "§3.4#1" "a7376e8f" ($a.again -eq "plain.txt" -and $a.norm -eq "plain.txt" -and $a.relBn -eq "n.txt" -and $a.rel -eq "n.txt" -and ([string]$a.home) -match "home-probe\.txt$") "again=$($a.again) norm=$($a.norm) rel=$($a.rel) home=$($a.home)"
    Ver "§3.4#2" "1acdb885" ($a.dir -eq "sub1/" -and ([string]($a.dirMode | ConvertTo-Json -Compress) -match "dired")) "dir=$($a.dir) mode=$($a.dirMode | ConvertTo-Json -Compress)"
    Ver "§3.4#3" "cac1406a" ($a.newMsg -eq "(New file)" -and (-not $script:G5a.nonexistExists) -and (IsD $a.newDesc "utf-8" "lf" $false) -and $a.newInfo.size -eq 0 -and ([string]$a.newInfo.file) -match "nonexist\.txt$") "msg=$($a.newMsg) exists=$($script:G5a.nonexistExists) info=$($a.newInfo | ConvertTo-Json -Compress)"
    Ver "§3.4#4" "2b01df2b" ((@($b.ffhNew) -join ",") -eq "new1.txt" -and ([string]($b.jsMode | ConvertTo-Json -Compress) -match "js")) "ffh=$(@($b.ffhNew) -join ',')"
    Ver "§3.4#5" "a3f27696" ($a.same1 -eq "same.txt" -and $a.same2 -eq "same.txt<2>" -and $a.newBn -eq "nonexist.txt") "same=$($a.same1),$($a.same2)"
    # §3.5
    Ver "§3.5#1" "e67e0909" ($b.gone -eq 0 -and (@($b.ffhNew) -join ",") -eq "new1.txt") "gone=$($b.gone) ffh=$(@($b.ffhNew) -join ',')"
    Ver "§3.5#2" "4f97eeed" ($b.badMsg -eq "find-file-hook のフック bad を外しました: JS error: Error: hook-boom" -and $b.badN1 -eq 1 -and $b.badN2 -eq 1 -and (@($b.ffh3) -join ",") -eq "plain3.txt") "msg=$($b.badMsg) badN1=$($b.badN1) badN2=$($b.badN2) ffh3=$(@($b.ffh3) -join ',')"
    Ver "§3.5:row:find-file-hook" "05a0738d" ((@($b.ffhNew) -join ",") -eq "new1.txt") "ffh=$(@($b.ffhNew) -join ',')"
    Ver "§3.5:row:after-save-hook" "35f3e4fa" ((@($b.ah1) -join ",") -eq "new1.txt") "ah=$(@($b.ah1) -join ',')"
    # §3.6
    $parseOk = $true; $why = ""
    foreach ($x in $c.items) { if ($x.res -is [string]) { $parseOk = $false; $why += "$($x.tok)=$($x.res); " } }
    $okAll = $parseOk -and ($c.bad.caseU -eq "utf-8")
    Ver "§3.6#1" "94e74103" ($c.items.Count -gt 0) "表が取れない"
    Ver "§3.6#2" "a4237346" ($okAll -and (IsD $c.bad.name "utf-8" "crlf" $true)) "$why caseU=$($c.bad.caseU)"
    Ver "§3.6#3" "bddd1942" (([string]$c.bad.coding) -eq "ERR 文字コードは utf-8・utf-8-with-signature・cp932 のどれか（末尾に -unix・-dos を付けてよい）: euc-jp" -and ([string]$c.bad.eol) -eq "ERR 改行は lf・crlf のどれか: cr" -and ([string]$c.bad.sig) -eq "ERR -with-signature（BOM）は utf-8 だけ: cp932-with-signature") "coding=$($c.bad.coding) eol=$($c.bad.eol) sig=$($c.bad.sig)"
    Ver "§3.6#4" "975b8170" ((IsD $b.eolOnly "utf-8" "crlf" $true) -and $b.eolOnlyMsg -eq "Coding system: utf-8-with-signature-dos" -and $b.cp.bom -eq $false -and $b.u8.bom -eq $false -and $b.sig.bom -eq $true -and $b.setInfo.modified -eq $true -and $b.setMsg -eq "Coding system: utf-8-with-signature-dos") "eolOnly=$($b.eolOnly | ConvertTo-Json -Compress) msg=$($b.eolOnlyMsg)"
    $cs = @("utf-8", "utf-8-with-signature", "cp932", "utf-8-unix", "utf-8-dos", "utf-8-with-signature-unix", "utf-8-with-signature-dos", "cp932-unix", "cp932-dos")
    $candOk = $true; foreach ($x in $cs) { if (-not $blob.Contains($x)) { $candOk = $false } }
    Ver "§3.6#5" "5a9824d9" ($candOk) "補完の候補の綴りがソースに無い"
    Ver "§3.6#6" "32f1eff0" ((IsD $b.rc1 "cp932" "lf" $false) -and (IsD $b.rc1Forget "utf-8" "lf" $false) -and (IsD $b.rc2 "cp932" "lf" $false) -and $b.rc2Text -eq "café`n") "rc1=$($b.rc1 | ConvertTo-Json -Compress) forget=$($b.rc1Forget | ConvertTo-Json -Compress) rc2=$($b.rc2 | ConvertTo-Json -Compress) text=$($b.rc2Text)"
    Ver "§3.6#7" "5fd42d5d" ($b.revert -eq "Reverted plain2.txt (utf-8-unix)" -and $b.revertText -eq "plain two`n" -and $b.revertNofile -eq "ERR このバッファは読み直せません" -and $b.revertDired -eq "noerr" -and (IsD $b.explicitRevert "cp932" "lf" $false) -and $b.explicitRevertText -eq "café`n") "revert=$($b.revert) nofile=$($b.revertNofile) dired=$($b.revertDired) explicit=$($b.explicitRevert | ConvertTo-Json -Compress) text=$($b.explicitRevertText)"
    Ver "§3.6#8" "5fc60464" (@($a.plain.d.PSObject.Properties.Name).Count -eq 4) "keys=$($a.plain.d.PSObject.Properties.Name -join ',')"
    Ver "§3.6#9" "70298dd4" ((@($b.round) | Where-Object { $_ -ne $true }).Count -eq 0 -and $a.bom.d.name -eq "utf-8-with-signature-unix") "round=$(@($b.round) -join ',') name=$($a.bom.d.name)"
    $sjisLine = (@($script:G5b.text -split "\r?\n" | Where-Object { $_ -match "^=\s" }) | Select-Object -Last 1)
    Ver "§3.6#10" "daee812f" (($script:G5b.text -match "S\\") -and ($script:G5b.text -match "U:")) "modeline=$sjisLine"
    Ver "§3.6:row:coding" "bf1dc4eb" ($okAll) "$why"
    Ver "§3.6:row:eol" "1eaac8a0" ((@($c.items | Where-Object { $_.arg -eq "eol" -and ($_.res -is [string]) }).Count -eq 0) -and ([string]$c.bad.eol) -match "^ERR 改行は lf・crlf のどれか") "eol items"
}
