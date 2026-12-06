# 抽出器: features（機能ごとの版・共通仕様の版・版の表記）。仕様の側: packages.md §4.4 の表・docs\spec\VERSION（共通仕様の版）・features.md §22 の版の表記・
#   packages.md §4.5 の値の規則。win の側: 実機の nem.features()・nem.specVersion・version（隔離した nem --drive の M-:）。-Static のときは実機の写し（out\iface\win-features.json）
#   レコード: feature:<機能名>（version）・spec-version（値・version.txt との整合・書き換えられないこと）・version-format（版の表記の形・大.小が共通仕様の版と同じ）・features-fresh（呼ぶたびに新しい物）
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_drive.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
$specDir = Join-Path $Ctx.Root "docs\spec"

if ($Party -eq "spec") {
    $pk = Read-Utf8 (Join-Path $specDir "packages.md")
    $inTable = $false
    $n = 0
    foreach ($line in ($pk -split "\r?\n")) {
        if ($line -match "^### 4\.4 ") { $inTable = $true; continue }
        if ($inTable -and $line -match "^### ") { break }
        if (-not $inTable -or $line -notmatch '^\|\s*`([a-z][a-z0-9-]*)`\s*\|') { continue }
        $name = $Matches[1]
        $cells = @($line.Trim().Trim("|") -split "\|" | ForEach-Object { $_.Trim() })
        if ($cells.Count -lt 4) { Add (New-IfaceRec -Family "_unextracted:features" -Id $line); continue }
        if ($cells[3] -notmatch '(\d+\.\d+)') { Add (New-IfaceRec -Family "_unextracted:features" -Id $line); continue }
        Add (New-IfaceRec -Family features -Id "feature:$name" -Attrs @{ version = $Matches[1] }); $n++
    }
    if ($n -eq 0) { Add (New-IfaceRec -Family "_unextracted:features" -Id "packages.md §4.4 の表が取れない") }
    # 共通仕様の版（大.小.改訂）の正は docs\spec\VERSION（sync-spec.md 0.1.1）
    $verPath = Join-Path $specDir "VERSION"
    $sv = if (Test-Path -LiteralPath $verPath) { (Read-Utf8 $verPath).Trim() } else { "" }
    if ($sv -notmatch '^\d+\.\d+\.\d+$') { Add (New-IfaceRec -Family "_unextracted:features" -Id "docs/spec/VERSION の共通仕様の版"); $sv = "" }
    $svMM = if ($sv -match '^(\d+\.\d+)') { $Matches[1] } else { "" }
    # 値の規則（packages.md §4.5）: 書き換えられない・呼ぶたびに新しいオブジェクト。版の表記（features.md §22）の形
    $readonly = if ($pk -match "値のプロパティで書き換えられない") { "true" } else { "" }
    $fresh = if ($pk -match "呼ぶたびに新しいオブジェクト") { "true" } else { "" }
    if (-not $readonly -or -not $fresh) { Add (New-IfaceRec -Family "_unextracted:features" -Id "packages.md §4.5 の specVersion・features の規則") }
    Add (New-IfaceRec -Family features -Id "spec-version" -Attrs @{ value = $sv; readonly = $readonly; versionTxtMajorMinor = $svMM })
    Add (New-IfaceRec -Family features -Id "features-fresh" -Attrs @{ freshObject = $fresh })
    $fe = Read-Utf8 (Join-Path $specDir "features.md")
    if ($fe -match '\*\*版の表記\*\*（必須）: `(nem <大版>\.<小版>\.<修正番号> \(spec <仕様の版>, <commit>, <ビルドの日時（分まで）>\))`') {
        Add (New-IfaceRec -Family features -Id "version-format" -Attrs @{ shape = ($Matches[1] -replace "<大版>", "<大>" -replace "<小版>", "<小>" -replace "<修正番号>", "<修>" -replace "<仕様の版>", "<仕様>" -replace "<ビルドの日時（分まで）>", "<日時>"); majorMinorEqSpecVersion = "true" })
    } else { Add (New-IfaceRec -Family "_unextracted:features" -Id "features.md §22 の版の表記") }
    return $out.ToArray()
}

# ---- win
if ($Ctx.Static) { $c = @(Read-WinCache $Ctx "features" | Where-Object { $null -ne $_ }); if ($c.Count -gt 0) { return $c } }   # 写しが無い・古いときは、実機を起こして作り直す
$d = New-IfaceHome $Ctx "features"
$vt = (Read-Utf8 (Join-Path $Ctx.Root "version.txt")).Trim()
$expr = "JSON.stringify({s: nem.specVersion, f: nem.features(), ro: (function () { var a = nem.specVersion; try { nem.specVersion = 'x'; } catch (e) { return 'throws'; } return nem.specVersion === a ? 'true' : 'false'; })(), fresh: nem.features() !== nem.features(), v: nem.call('version')})"
$r = ConvertFrom-Json (Invoke-IfaceEval $Ctx $d $expr)
foreach ($p in $r.f.PSObject.Properties) { Add (New-IfaceRec -Family features -Id ("feature:" + $p.Name) -Attrs @{ version = [string]$p.Value }) }
$vtMM = if ($vt -match '^(\d+\.\d+)') { $Matches[1] } else { $vt }
Add (New-IfaceRec -Family features -Id "spec-version" -Attrs @{ value = [string]$r.s; readonly = [string]$r.ro; versionTxtMajorMinor = $vtMM })
Add (New-IfaceRec -Family features -Id "features-fresh" -Attrs @{ freshObject = $(if ($r.fresh) { "true" } else { "false" }) })
$shape = "<解釈できない: " + $r.v + ">"; $eq = "false"
if ($r.v -match '^nem (\d+)\.(\d+)\.(\d+) \(spec ([^,]+), ([^,]+), ([^)]+)\)') {
    $shape = "nem <大>.<小>.<修> (spec <仕様>, <commit>, <日時>)"
    # 大.小は仕様の版の大.小と同じ・括弧内の仕様の版は nem.specVersion と同じ
    if ((("$($Matches[1]).$($Matches[2])") -eq (([string]$r.s -split "\.")[0..1] -join ".")) -and ($Matches[4] -eq [string]$r.s)) { $eq = "true" }
}
Add (New-IfaceRec -Family features -Id "version-format" -Attrs @{ shape = $shape; majorMinorEqSpecVersion = $eq })
Save-WinCache $Ctx "features" $out
$out.ToArray()
