# 抽出器: conformance-scripts（台本の形・段の種類・setup の鍵・台本の一覧。仕様の章 conformance.md §2・§12 と docs\spec\conformance\*.json）
#   仕様の側: docs\spec の中身だけ（conformance.md の段の種類の箇条・`setup.<鍵>` の記述・台本の表・各台本の steps と setup の鍵）
#   win の側: 実行器 src\app\Conformance.cpp が受ける段の鍵と setup の鍵（ソースの静的抽出。実行器は --conformance で動く）。
#   レコード: stepkind:<名>・setupkey:<名>・script:<台本名>（その台本の段と setup が全部実行器で受けられるか）・script-list（仕様の表と置いてある台本の一覧の整合）
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
$specDir = Join-Path $Ctx.Root "docs\spec"
$confMd = Read-Utf8 (Join-Path $specDir "conformance.md")
$modifiers = @("args", "expect", "error", "doc", "check")     # 段の鍵のうち「段の種類」でない物（呼び出しの添え物。check は段のすぐ後に効果を読む配列）

# ---- 仕様: 段の種類（conformance.md §2 の「段の種類」の箇条 `{"<鍵>": …}`）
$specKinds = New-Object System.Collections.ArrayList
$inKinds = $false
foreach ($line in ($confMd -split "\r?\n")) {
    if ($line -match "^\s*3\. \*\*段の種類\*\*") { $inKinds = $true; continue }
    if ($inKinds -and $line -match "^\s*4\. ") { break }
    if ($inKinds -and $line -match '^\s*-\s*`\{"([A-Za-z]+)"') { [void]$specKinds.Add($Matches[1]) }
}
# ---- 仕様: setup の鍵（docs\spec\*.md の `setup.<鍵>`）と、各台本が実際に使う鍵
$specSetup = @{}
foreach ($f in (Get-ChildItem -LiteralPath $specDir -Filter *.md)) {
    foreach ($m in [regex]::Matches((Read-Utf8 $f.FullName), '`setup\.([A-Za-z]+)`')) { $specSetup[$m.Groups[1].Value] = $true }
}
$scriptFiles = @(Get-ChildItem -LiteralPath (Join-Path $specDir "conformance") -Filter *.json | Sort-Object Name)
$scriptInfo = @{}    # 台本名 -> @{ kinds; setup }
foreach ($f in $scriptFiles) {
    $j = ConvertFrom-Json (Read-Utf8 $f.FullName)
    $kinds = @{}; $skeys = @{}
    if ($j.setup) { foreach ($p in $j.setup.PSObject.Properties) { $skeys[$p.Name] = $true; $specSetup[$p.Name] = $true } }
    foreach ($s in @($j.steps)) {
        foreach ($p in $s.PSObject.Properties) { if ($modifiers -notcontains $p.Name) { $kinds[$p.Name] = $true } }
    }
    $scriptInfo[$f.BaseName] = @{ kinds = @($kinds.get_Keys() | Sort-Object); setup = @($skeys.Keys | Sort-Object) }
}
foreach ($k in $scriptInfo.Values) { foreach ($x in $k.kinds) { if ($specKinds -notcontains $x) { [void]$specKinds.Add($x) } } }

# ---- 実行器: Conformance.cpp が受ける段の鍵・setup の鍵
$cpp = Read-Utf8 (Join-Path $Ctx.Root "src\app\Conformance.cpp")
$winKinds = @{}
foreach ($m in [regex]::Matches($cpp, 'step\.get\(L"([A-Za-z]+)"\)')) { if ($modifiers -notcontains $m.Groups[1].Value) { $winKinds[$m.Groups[1].Value] = $true } }
$winSetup = @{}
foreach ($m in [regex]::Matches($cpp, 'setup->get\(L"([A-Za-z]+)"\)')) { $winSetup[$m.Groups[1].Value] = $true }

if ($Party -eq "spec") {
    foreach ($k in ($specKinds | Sort-Object -Unique)) { Add (New-IfaceRec -Family conformance-scripts -Id "stepkind:$k" -Attrs @{ accepted = "true" }) }
    foreach ($k in ($specSetup.Keys | Sort-Object)) { Add (New-IfaceRec -Family conformance-scripts -Id "setupkey:$k" -Attrs @{ accepted = "true" }) }
    foreach ($n in ($scriptInfo.Keys | Sort-Object)) { Add (New-IfaceRec -Family conformance-scripts -Id "script:$n" -Attrs @{ executable = "true" }) }
    # 台本の表（conformance.md「いまの台本」）の名前と置いてある台本の整合（表に無い台本・表だけの台本は仕様の側の食い違い）
    $listed = @{}
    $inTable = $false
    foreach ($line in ($confMd -split "\r?\n")) {
        if ($line -match "^### いまの台本") { $inTable = $true; continue }
        if ($inTable -and $line -match "^###? ") { break }
        if ($inTable -and $line -match '^\|\s*`?([0-9]{2}[0-9a-z]*-[a-z0-9-]+)`?\s*\|') { $listed[$Matches[1]] = $true }
    }
    Add (New-IfaceRec -Family conformance-scripts -Id "script-list" -Attrs @{ listedNotPresent = ((@($listed.Keys | Where-Object { -not $scriptInfo.ContainsKey($_) } | Sort-Object)) -join ","); presentNotListed = ((@($scriptInfo.Keys | Where-Object { -not $listed.ContainsKey($_) } | Sort-Object)) -join ",") })
} else {
    foreach ($k in ($specKinds | Sort-Object -Unique)) { if ($winKinds.ContainsKey($k)) { Add (New-IfaceRec -Family conformance-scripts -Id "stepkind:$k" -Attrs @{ accepted = "true" }) } }
    foreach ($k in $winKinds.get_Keys()) { if ($specKinds -notcontains $k) { Add (New-IfaceRec -Family conformance-scripts -Id "stepkind:$k" -Attrs @{ accepted = "true" }) } }
    foreach ($k in ($winSetup.Keys | Sort-Object)) { Add (New-IfaceRec -Family conformance-scripts -Id "setupkey:$k" -Attrs @{ accepted = "true" }) }
    foreach ($n in ($scriptInfo.Keys | Sort-Object)) {
        $i = $scriptInfo[$n]
        $bad = @($i.kinds | Where-Object { -not $winKinds.ContainsKey($_) }) + @($i.setup | Where-Object { -not $winSetup.ContainsKey($_) })
        Add (New-IfaceRec -Family conformance-scripts -Id "script:$n" -Attrs @{ executable = $(if ($bad.Count -eq 0) { "true" } else { "false（実行器が受けない: " + ($bad -join ",") + "）" }) })
    }
    # 実機の側の「台本の一覧」: 置いてある台本は docs\spec\conformance（仕様の写し）のファイルがそのまま走る。表との整合は仕様の側の事実なので同じ値を返す
    $listed = @{}
    $inTable = $false
    foreach ($line in ((Read-Utf8 (Join-Path $specDir "conformance.md")) -split "\r?\n")) {
        if ($line -match "^### いまの台本") { $inTable = $true; continue }
        if ($inTable -and $line -match "^###? ") { break }
        if ($inTable -and $line -match '^\|\s*`?([0-9]{2}[0-9a-z]*-[a-z0-9-]+)`?\s*\|') { $listed[$Matches[1]] = $true }
    }
    Add (New-IfaceRec -Family conformance-scripts -Id "script-list" -Attrs @{ listedNotPresent = ((@($listed.Keys | Where-Object { -not $scriptInfo.ContainsKey($_) } | Sort-Object)) -join ","); presentNotListed = ((@($scriptInfo.Keys | Where-Object { -not $listed.ContainsKey($_) } | Sort-Object)) -join ",") })
}
$out.ToArray()
