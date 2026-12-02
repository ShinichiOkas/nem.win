# 抽出器: packages（packages.md: nem.packages() の行の鍵と型・状態と由来の値・ヘッダの鍵・要求を満たさない理由の文言・無効化の理由・読み込みの順と対象のファイル・文言）
#   仕様の側: docs\spec\packages.md（§2.2・§3.1・§3.2・§4.6・§5 の表と文）だけ。win の側: 隔離した nem --drive に見本のパッケージを置いて nem.packages() を JSON に書き出す（4 回起動: 既定・-q・package-load-list の 2 種）。
#   -Static のときは実機の写し（out\iface\win-packages.json。実行ファイルの印が合うときだけ）。文言は仕様の文言の固定の断片が実機のソースにあるかを見る。
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_drive.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
$pkMd = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\packages.md")
$lines = $pkMd -split "\r?\n"
$jp = "[぀-ヿ一-鿿]"

# 理由の文言の形（名前と版を穴にする）
function Get-ReasonShape([string]$s) {
    $s = [regex]::Replace($s, '^\S+ [\d.]+ が要る', '<名> <版> が要る')
    [regex]::Replace($s, 'この nem は [\d.]+', 'この nem は <版>')
}

if ($Party -eq "spec") {
    # §3.2 の表: 行の鍵（この順）・型・origin/status の値
    $keys = New-Object System.Collections.ArrayList; $types = @{}; $originVals = ""; $statusVals = ""
    $inRow = $false
    foreach ($l in $lines) {
        if ($l -match "^### 3\.2 ") { $inRow = $true; continue }
        if ($inRow -and $l -match "^## ") { break }
        if (-not $inRow -or $l -notmatch '^\|\s*`') { continue }
        $cells = @(($l.Trim().Trim("|") -replace '\\\|', [string][char]1) -split "\|" | ForEach-Object { ($_.Trim() -replace [string][char]1, "|") })
        if ($cells.Count -lt 3) { continue }
        $names = @([regex]::Matches($cells[0], '`([a-z]+)`') | ForEach-Object { $_.Groups[1].Value })
        $t = ($cells[1] -replace "\s", "")
        $tn = switch -Regex ($t) { '^string\|null$' { "string|null" } '^string$' { "string" } '^string\[\]$' { "array" } '^object\[\]$' { "array" } '^array$' { "array" } '^`?"built-in"' { "string" } default { "?" + $t } }
        $tn = (@($tn -split '\|' | Sort-Object) -join '|')
        foreach ($n in $names) { [void]$keys.Add($n); $types[$n] = $tn }
        if ($names -contains "origin") { $originVals = (@([regex]::Matches($cells[1], '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value }) | Sort-Object) -join "," }
        if ($names -contains "status") { $statusVals = (@([regex]::Matches($cells[2], '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value }) | Sort-Object) -join "," }
    }
    if ($keys.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:packages" -Id "packages.md §3.2 の行の鍵の表") }
    $a = @{ columns = ($keys -join ",") }
    foreach ($k in $keys) { $a["type.$k"] = $types[$k] }
    $a["origin.values"] = $originVals; $a["status.values"] = $statusVals
    Add (New-IfaceRec -Family packages -Id "row" -Attrs $a)
    # §3.1 のヘッダの鍵
    $inHdr = $false; $hk = 0
    foreach ($l in $lines) {
        if ($l -match "^### 3\.1 ") { $inHdr = $true; continue }
        if ($inHdr -and $l -match "^### ") { break }
        if (-not $inHdr -or $l -notmatch '^\|\s*`([A-Za-z-]+)`(?:・`([A-Za-z-]+)`)?\s*\|') { continue }
        foreach ($g in 1, 2) { if ($Matches[$g]) { Add (New-IfaceRec -Family packages -Id ("header-key:" + $Matches[$g]) -Attrs @{ parsed = "true" }); $hk++ } }
    }
    if ($hk -eq 0) { Add (New-IfaceRec -Family "_unextracted:packages" -Id "packages.md §3.1 のヘッダの鍵の表") }
    # §4.6 の理由の文言
    $inR = $false; $rn = 0
    foreach ($l in $lines) {
        if ($l -match "^### 4\.6 ") { $inR = $true; continue }
        if ($inR -and $l -match "^## ") { break }
        if (-not $inR -or $l -match "^\|\s*場面" -or $l -notmatch '^\|\s*(.+?)\s*\|\s*`([^`]+)`\s*\|\s*$') { continue }
        Add (New-IfaceRec -Family packages -Id ("reason:" + $Matches[1]) -Attrs @{ shape = (Get-ReasonShape $Matches[2]) }); $rn++
    }
    if ($rn -eq 0) { Add (New-IfaceRec -Family "_unextracted:packages" -Id "packages.md §4.6 の理由の表") }
    # 無効化の理由（status: "disabled" の行にある "…" の文言）
    $dr = 0
    foreach ($l in $lines) {
        if ($l -notmatch 'status: "disabled"') { continue }
        foreach ($m in [regex]::Matches($l, '"([^"]*)"')) { if ($m.Groups[1].Value -notmatch $jp) { continue }; Add (New-IfaceRec -Family packages -Id ("disabled-reason:" + $m.Groups[1].Value) -Attrs @{ emitted = "true" }); $dr++ }
    }
    if ($dr -eq 0) { Add (New-IfaceRec -Family "_unextracted:packages" -Id "packages.md の disabled の理由") }
    # 読み込みの順（§2.2 の built-in・user・init）と対象のファイル（§2.1・§12.2 の 8）
    $ord = @{}
    $inO = $false
    foreach ($l in $lines) {
        if ($l -match "^### 2\.2 ") { $inO = $true; continue }
        if ($inO -and $l -match "^### ") { break }
        if ($inO -and $l -match '^\d+\. \*\*built-in package\*\*') { $ord["built-in"] = $ord.Count }
        if ($inO -and $l -match '^\d+\. \*\*user package\*\*') { $ord["user"] = $ord.Count }
        if ($inO -and $l -match '^\d+\. `init\.js`') { $ord["init"] = $ord.Count }
    }
    if ($ord.Count -ne 3) { Add (New-IfaceRec -Family "_unextracted:packages" -Id "packages.md §2.2 の読み込みの順") }
    Add (New-IfaceRec -Family packages -Id "load-order" -Attrs @{ order = (@($ord.Keys | Sort-Object { $ord[$_] }) -join "<"); userByName = "true"; sameNameBothRows = $(if ($pkMd -match "両方が別の行") { "true" } else { "" }); ignoredFiles = $(if ($pkMd -match "下位のフォルダ") { "true" } else { "" }) })
    # 文言（誤り・知らせ）: 固定の断片が実機のソースにあるか
    foreach ($m in (Get-SpecMessages $pkMd)) { Add (New-IfaceRec -Family packages -Id ("msg:" + $m) -Attrs @{ inSource = "true" }) }
    return $out.ToArray()
}

# ---- win
function Get-SourceRecs {
    # 文言: 固定の断片が実機のソース（C++・同梱の JS）にあるか（実機を起こさず、いつでも取る）
    $blob = Get-SourceBlob $Ctx
    foreach ($m in (Get-SpecMessages $pkMd)) {
        $miss = Find-MissingMessagePart $m $blob
        New-IfaceRec -Family packages -Id ("msg:" + $m) -Attrs @{ inSource = $(if ($miss -eq "") { "true" } else { "false（断片「$miss」がソースに無い）" }) }
    }
}
if ($Ctx.Static) { $c = @(Read-WinCache $Ctx "packages" | Where-Object { $null -ne $_ }); if ($c.Count -gt 0) { return @($c + @(Get-SourceRecs)) } }   # 写しが無い・古いときは、実機を起こして作り直す
function Write-File([string]$p, [string]$t) { New-Item -ItemType Directory -Force -Path (Split-Path $p -Parent) | Out-Null; [System.IO.File]::WriteAllText($p, $t, $script:Utf8) }
function New-PkgHome([string]$h) {
    $s = Join-Path $h "scripts"
    $nl = "`n"
    Write-File (Join-Path $s "a.js") ("// a --- 正しいヘッダ" + $nl + "// Version: 1.2" + $nl + "// Package-Requires: nem 0.1, generate 1" + $nl + "// Keywords: sample, test" + $nl + "// URL: https://example.invalid/a" + $nl + "// Author: tester" + $nl + "globalThis.ORDER = (globalThis.ORDER || []).concat(['a']);" + $nl)
    Write-File (Join-Path $s "b.js") ("globalThis.ORDER = (globalThis.ORDER || []).concat(['b']);" + $nl)
    Write-File (Join-Path $s "c1.js") ("// c1 --- 機能が無い" + $nl + "// Package-Requires: nosuch 1" + $nl + "globalThis.C_RAN = true;" + $nl)
    Write-File (Join-Path $s "c2.js") ("// c2 --- 小版が足りない" + $nl + "// Package-Requires: generate 1.9" + $nl + "globalThis.C_RAN = true;" + $nl)
    Write-File (Join-Path $s "c3.js") ("// c3 --- 大版が違う" + $nl + "// Package-Requires: generate 2" + $nl + "globalThis.C_RAN = true;" + $nl)
    Write-File (Join-Path $s "c4.js") ("// c4 --- nem の版が足りない" + $nl + "// Package-Requires: nem 99" + $nl + "globalThis.C_RAN = true;" + $nl)
    Write-File (Join-Path $s "d.js") ("// d --- 壊れた Package-Requires" + $nl + '// Package-Requires: (emacs "27")' + $nl + "globalThis.D_RAN = true;" + $nl)
    Write-File (Join-Path $s "e.js") ("this is a syntax error (" + $nl)
    Write-File (Join-Path $s "f.js") ("// f --- 壊れた Version" + $nl + "// Version: 1.x" + $nl + "globalThis.ORDER = (globalThis.ORDER || []).concat(['f']);" + $nl)
    Write-File (Join-Path $s "g.js") ("// zzz --- 名前がファイル名と違う" + $nl + "// Maintainer: maint" + $nl + "globalThis.ORDER = (globalThis.ORDER || []).concat(['g']);" + $nl)
    Write-File (Join-Path $s "doctor.js") ("globalThis.ORDER = (globalThis.ORDER || []).concat(['doctor-user']);" + $nl)
    foreach ($n in @(".#x.js", "#y.js", "z.js~", "w.txt", "sub\s.js")) { Write-File (Join-Path $s $n) ("globalThis.TEMP_RAN = true;" + $nl) }
    Write-File (Join-Path $h "init.js") ("globalThis.ORDER = (globalThis.ORDER || []).concat(['init']);" + $nl)
}
$summary = "JSON.stringify({order: globalThis.ORDER || [], ran: [globalThis.C_RAN, globalThis.D_RAN, globalThis.TEMP_RAN].join(','), keys: Object.keys(nem.packages()[0]), types: Object.keys(nem.packages()[0]).map(function (k) { var t = {}; nem.packages().forEach(function (p) { var v = p[k]; t[v === null ? 'null' : Array.isArray(v) ? 'array' : typeof v] = 1; }); return k + '=' + Object.keys(t).sort().join('|'); }), rows: nem.packages().map(function (p) { return {n: p.name, o: p.origin, s: p.status, v: p.version, d: p.description, r: p.requires.map(function (q) { return q.name + ' ' + q.version; }).join(','), kw: p.keywords.join(','), u: p.url, a: p.author, why: p.reason, notes: p.notes}; })})"
function Get-Run([string]$name, [string]$custom, [string[]]$extra) {
    $d = New-IfaceHome $Ctx ("pkg-" + $name) { param($h) New-PkgHome $h; if ($custom) { Write-File (Join-Path $h "custom.json") $custom } }
    ConvertFrom-Json (Invoke-IfaceEval $Ctx $d $summary $extra)
}
$def = Get-Run "default" "" @()
$qq = Get-Run "q" '{"font-size": 21}' @("-q")
$ll1 = Get-Run "ll1" '{"package-load-list": ["all", "!b"]}' @()
$ll2 = Get-Run "ll2" '{"package-load-list": ["a"]}' @()

# 行の鍵・型
$a = @{ columns = ($def.keys -join ",") }
foreach ($t in $def.types) { $k, $v = $t -split "=", 2; $a["type.$k"] = $v }
$a["origin.values"] = ((@($def.rows | ForEach-Object { $_.o } | Sort-Object -Unique)) -join ",")
$allStatus = @($def.rows + $qq.rows + $ll1.rows + $ll2.rows | ForEach-Object { $_.s } | Sort-Object -Unique)
$a["status.values"] = ($allStatus -join ",")
Add (New-IfaceRec -Family packages -Id "row" -Attrs $a)
# ヘッダの鍵（見本 a・g の行から）
$ra = @($def.rows | Where-Object { $_.n -eq "a" -and $_.o -eq "user" })[0]
$rg = @($def.rows | Where-Object { $_.n -eq "g" -and $_.o -eq "user" })[0]
$parsed = @{ "Version" = ($ra.v -eq "1.2"); "Package-Requires" = ($ra.r -eq "nem 0.1,generate 1"); "Keywords" = ($ra.kw -eq "sample,test"); "URL" = ($ra.u -eq "https://example.invalid/a"); "Author" = ($ra.a -eq "tester"); "Maintainer" = ($rg.a -eq "maint") }
foreach ($k in ($parsed.Keys | Sort-Object)) { Add (New-IfaceRec -Family packages -Id "header-key:$k" -Attrs @{ parsed = $(if ($parsed[$k]) { "true" } else { "false" }) }) }
# 理由の文言（場面ごとに見本を置く）
$sceneProbe = [ordered]@{ "機能が無い" = "c1"; "小版が足りない" = "c2"; "大版が違う" = "c3"; '`nem` の版が足りない' = "c4" }
foreach ($sc in $sceneProbe.Keys) {
    $row = @($def.rows | Where-Object { $_.n -eq $sceneProbe[$sc] })[0]
    Add (New-IfaceRec -Family packages -Id "reason:$sc" -Attrs @{ shape = (Get-ReasonShape ([string]$row.why)) })
}
$unk = @($def.rows | Where-Object { $_.n -eq "c1" })[0]
Add (New-IfaceRec -Family packages -Id "reason:知らない名前（他のパッケージを含む）" -Attrs @{ shape = (Get-ReasonShape ([string]$unk.why)) })
# 無効化の理由
foreach ($r in @($qq.rows + $ll1.rows + $ll2.rows | Where-Object { $_.s -eq "disabled" } | ForEach-Object { [string]$_.why } | Sort-Object -Unique)) { Add (New-IfaceRec -Family packages -Id "disabled-reason:$r" -Attrs @{ emitted = "true" }) }
# 読み込みの順・同名・無視するファイル
$names = @($def.rows | Where-Object { $_.o -eq "user" } | ForEach-Object { $_.n })
$sorted = @($names | Sort-Object { $_ } -CaseSensitive)
$sortedOk = ($names -join ",") -ceq ($sorted -join ",")
$builtinFirst = $true; $seenUser = $false
foreach ($r in $def.rows) { if ($r.o -eq "user") { $seenUser = $true } elseif ($seenUser) { $builtinFirst = $false } }
$initLast = ($def.order.Count -gt 0 -and $def.order[-1] -eq "init")
$orderTxt = if ($builtinFirst -and $initLast) { "built-in<user<init" } else { "?" }
$same = @($def.rows | Where-Object { $_.n -eq "doctor" }).Count -eq 2
$ign = ($def.ran -notmatch "true") -and (@($def.rows | Where-Object { $_.n -in @(".#x", "#y", "z.js~", "w", "s") }).Count -eq 0)
Add (New-IfaceRec -Family packages -Id "load-order" -Attrs @{ order = $orderTxt; userByName = $(if ($sortedOk) { "true" } else { "false" }); sameNameBothRows = $(if ($same) { "true" } else { "false" }); ignoredFiles = $(if ($ign) { "true" } else { "false" }) })
Save-WinCache $Ctx "packages" $out
$out.ToArray() + @(Get-SourceRecs)
