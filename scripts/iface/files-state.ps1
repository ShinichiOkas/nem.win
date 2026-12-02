# 抽出器: files-state（files-state.md: 状態の置き場のファイルの一覧・形式・書き出しの規則・環境変数・文言）
#   仕様の側: docs\spec\files-state.md（§1.2 の表・§1.4〜§1.7 の JSON の例・環境変数の名前・文言）だけ。
#   win の側: 隔離した NEM_HOME で nem --drive を起動し、設定の保存・マクロの記録と命名・ミニバッファの確定・compile を行って書き出させたファイルの形式（BOM なし・JSON の型）を読む。
#   -Static のときは実機の写し（out\iface\win-files-state.json。実行ファイルの印が合うときだけ）。
#   レコード: file:<名前>（kind・bom・shape）・env:<名前>（実機のソースにあるか）・msg:<文言>（固定の断片が実機のソースにあるか）
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_drive.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
$fsMd = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")
$lines = $fsMd -split "\r?\n"

# JSON の値の形（鍵が任意の写像は map<…>・配列の中のオブジェクトは record{鍵…}）
function Get-Shape($v, [bool]$top) {
    if ($null -eq $v) { return "null" }
    if ($v -is [string]) { return "string" }
    if ($v -is [bool]) { return "boolean" }
    if ($v -is [int] -or $v -is [long] -or $v -is [double] -or $v -is [decimal]) { return "number" }
    if ($v -is [System.Array]) { $e = @($v | ForEach-Object { Get-Shape $_ $false } | Sort-Object -Unique); return "array<" + ($e -join "|") + ">" }
    $props = @($v.PSObject.Properties)
    if ($top) { $e = @($props | ForEach-Object { Get-Shape $_.Value $false } | Sort-Object -Unique); return "map<" + ($e -join "|") + ">" }
    return "record{" + ((@($props | ForEach-Object { $_.Name } | Sort-Object)) -join ",") + "}"
}

if ($Party -eq "spec") {
    # §1.2 の表
    $inT = $false; $n = 0
    foreach ($l in $lines) {
        if ($l -match "^### 1\.2 ") { $inT = $true; continue }
        if ($inT -and $l -match "^### ") { break }
        if (-not $inT -or $l -notmatch '^\|\s*`([^`]+)`') { continue }
        $name = $Matches[1]
        $cells = @($l.Trim().Trim("|") -split "\|" | ForEach-Object { $_.Trim() })
        if ($cells.Count -lt 5) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id $l); continue }
        $kind = if ($cells[3] -match "JSON") { "json" } elseif ($cells[3] -match "JavaScript") { "js" } elseif ($cells[3] -match "通信路") { "socket" } else { "?" + $cells[3] }
        $a = @{ kind = $kind }
        if ($kind -eq "json") { $a.bom = $(if ($fsMd -match "JSON のファイルはすべて \*\*UTF-8・BOM なし\*\*") { "false" } else { "?" }) }
        Add (New-IfaceRec -Family files-state -Id "file:$name" -Attrs $a); $n++
    }
    if ($n -eq 0) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "files-state.md §1.2 の表") }
    # 例の JSON の形（macros・compile-commands・history）
    $sec = @{ "macros.json" = "### 1.5 "; "compile-commands.json" = "### 1.6 "; "history.json" = "### 1.7 " }
    foreach ($f in $sec.Keys) {
        $inS = $false; $inB = $false; $buf = ""
        foreach ($l in $lines) {
            if ($l.StartsWith($sec[$f])) { $inS = $true; continue }
            if ($inS -and -not $inB -and $l -match "^### ") { break }
            if ($inS -and -not $inB -and $l -match '^```json') { $inB = $true; continue }
            if ($inB -and $l -match '^```') { break }
            if ($inB) { $buf += $l + "`n" }
        }
        if (-not $buf) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "$f の例の JSON"); continue }
        # 例の中の {tmp} などの記号は文字列のまま
        $shape = Get-Shape (ConvertFrom-Json $buf) $true
        Add (New-IfaceRec -Family files-state -Id "shape:$f" -Attrs @{ shape = $shape })
    }
    # 環境変数の名前
    $envs = @{}
    foreach ($m in [regex]::Matches($fsMd, '`([A-Z][A-Z0-9]*_[A-Z0-9_]+)`')) { $envs[$m.Groups[1].Value] = $true }
    foreach ($e in ($envs.Keys | Sort-Object)) { Add (New-IfaceRec -Family files-state -Id "env:$e" -Attrs @{ inSource = "true" }) }
    # 文言
    foreach ($m in (Get-SpecMessages $fsMd)) { Add (New-IfaceRec -Family files-state -Id ("msg:" + $m) -Attrs @{ inSource = "true" }) }
    return $out.ToArray()
}

# ---- win
function Get-SourceRecs {
    # nem.sock・環境変数・文言: 実機のソース（C++・同梱の JS）にあるか（実機を起こさず、いつでも取る）
    $blob = Get-SourceBlob $Ctx
    New-IfaceRec -Family files-state -Id "file:nem.sock" -Attrs @{ kind = $(if ($blob.Contains("nem.sock")) { "socket" } else { "無い" }) }
    foreach ($m in [regex]::Matches($fsMd, '`([A-Z][A-Z0-9]*_[A-Z0-9_]+)`') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique) {
        New-IfaceRec -Family files-state -Id "env:$m" -Attrs @{ inSource = $(if ($blob.Contains($m)) { "true" } else { "false（ソースに無い）" }) }
    }
    foreach ($m in (Get-SpecMessages $fsMd)) {
        $miss = Find-MissingMessagePart $m $blob
        New-IfaceRec -Family files-state -Id ("msg:" + $m) -Attrs @{ inSource = $(if ($miss -eq "") { "true" } else { "false（断片「$miss」がソースに無い）" }) }
    }
}
if ($Ctx.Static) { $c = @(Read-WinCache $Ctx "files-state" | Where-Object { $null -ne $_ }); if ($c.Count -gt 0) { return @($c + @(Get-SourceRecs)) } }   # 写しが無い・古いときは、実機を起こして作り直す
function Write-File([string]$p, [string]$t) { New-Item -ItemType Directory -Force -Path (Split-Path $p -Parent) | Out-Null; [System.IO.File]::WriteAllText($p, $t, $script:Utf8) }
$d = New-IfaceHome $Ctx "files-state" {
    param($h)
    Write-File (Join-Path $h "init.js") "globalThis.INIT_RAN = 1;`n"
    Write-File (Join-Path $h "scripts\p.js") "globalThis.P_RAN = 1;`n"
}
$expr = "(function () { try { nem.call('set-option', {name: 'tab-width', value: 4}); nem.call('save-options'); nem.call('name-last-kbd-macro', {name: 'insert-ab'}); nem.call('compile', {command: 'echo hi'}); } catch (e) { return 'ERR ' + e; } return JSON.stringify({init: globalThis.INIT_RAN === 1, pkg: globalThis.P_RAN === 1}); })()"
$before = @("fake 0 ok hi", "key M-x", "type forward-char", "key RET", "key C-x", "key (", "type ab", "key C-x", "key )")
$res = Invoke-IfaceEval $Ctx $d $expr @() $before
if ($res -match "^ERR") { throw "状態のファイルを書き出させる操作が誤りになった: $res" }
$ran = ConvertFrom-Json $res
$home1 = Join-Path $d "home"
foreach ($f in @("custom.json", "macros.json", "compile-commands.json", "history.json")) {
    $p = Join-Path $home1 $f
    if (-not (Test-Path -LiteralPath $p)) { Add (New-IfaceRec -Family files-state -Id "file:$f" -Attrs @{ kind = "書かれない" }); continue }
    $bytes = [System.IO.File]::ReadAllBytes($p)
    $bom = $(if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) { "true" } else { "false" })
    $kind = "json"
    try { $j = ConvertFrom-Json ([System.Text.Encoding]::UTF8.GetString($bytes)) } catch { $kind = "壊れた JSON" }
    Add (New-IfaceRec -Family files-state -Id "file:$f" -Attrs @{ kind = $kind; bom = $bom })
    if ($f -ne "custom.json" -and $kind -eq "json") { Add (New-IfaceRec -Family files-state -Id "shape:$f" -Attrs @{ shape = (Get-Shape $j $true) }) }
}
Add (New-IfaceRec -Family files-state -Id "file:init.js" -Attrs @{ kind = $(if ($ran.init) { "js" } else { "読まれない" }) })
Add (New-IfaceRec -Family files-state -Id "file:scripts/*.js" -Attrs @{ kind = $(if ($ran.pkg) { "js" } else { "読まれない" }) })
Save-WinCache $Ctx "files-state" $out
$out.ToArray() + @(Get-SourceRecs)
