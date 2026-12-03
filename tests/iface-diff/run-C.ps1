# iface-diff の抽出器（files-state・packages・features・conformance-scripts）の変異試験: 仕様や宣言を壊して、検査が差・古い宣言・根拠なしを見逃さないことを確かめる。
#   実機は起こさない（-Static。features・packages・files-state は実機の写し out\iface\win-*.json を、試験用の実行ファイルの印つきで作って読ませる）。
#   使い方: powershell -NoProfile -File tests\iface-diff\run-C.ps1
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $repo "scripts\iface\_lib.ps1")
$script:fail = 0; $script:checks = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") { $script:checks++; if (-not $ok) { $script:fail++; Write-Host "FAIL $name $detail" } }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("iface-diff-C-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    # 試験用の根: docs\spec・docs\osdepend・scripts（抽出器）・src\app\Conformance.cpp・version.txt と、偽の実行ファイル out\nem\nem.exe
    function New-Root([string]$name) {
        $r = Join-Path $tmp $name
        New-Item -ItemType Directory -Force -Path $r | Out-Null
        foreach ($d in @("docs\spec", "docs\osdepend", "scripts\iface", "scripts")) { New-Item -ItemType Directory -Force -Path (Join-Path $r $d) | Out-Null }
        Copy-Item -Recurse -Force (Join-Path $repo "docs\spec\*") (Join-Path $r "docs\spec")
        Copy-Item -Recurse -Force (Join-Path $repo "docs\osdepend\*") (Join-Path $r "docs\osdepend")
        Copy-Item -Force (Join-Path $repo "scripts\iface-diff.ps1") (Join-Path $r "scripts")
        Copy-Item -Force (Join-Path $repo "scripts\iface\*.ps1") (Join-Path $r "scripts\iface")
        New-Item -ItemType Directory -Force -Path (Join-Path $r "scripts\lib") | Out-Null   # _lib.ps1 が読む部品（Remove-NemTree など。丸ごと写す）
        Copy-Item -Force (Join-Path $repo "scripts\lib\*.ps1") (Join-Path $r "scripts\lib")
        Copy-Item -Force (Join-Path $repo "scripts\lock.ps1") (Join-Path $r "scripts")   # 実機の写しの印に抽出器・lock.ps1 の中身の SHA-256 が入る（#118）。実物と同じ部品を置いて、写しを有効にする
        New-Item -ItemType Directory -Force -Path (Join-Path $r "src\app"), (Join-Path $r "src\core"), (Join-Path $r "out\nem"), (Join-Path $r "docs\spec-audit") | Out-Null
        Copy-Item -Force (Join-Path $repo "src\app\Conformance.cpp") (Join-Path $r "src\app")
        Copy-Item -Force (Join-Path $repo "version.txt") $r
        [System.IO.File]::WriteAllText((Join-Path $r "out\nem\nem.exe"), "dummy", (New-Object System.Text.UTF8Encoding($false)))
        $r
    }
    function Invoke-Diff([string]$root, [string[]]$fam) {
        $o = & powershell -NoProfile -File (Join-Path $root "scripts\iface-diff.ps1") -Root $root -Static -Json -Family ($fam -join ",") -Exe (Join-Path $root "out\nem\nem.exe") 2>&1
        try { ConvertFrom-Json (($o | Out-String)) } catch { $null }
    }
    # 実機の写し（features）: 仕様と同じ値で作る → 差 0 のはず
    . (Join-Path $repo "scripts\iface\_drive.ps1")
    function Write-FeatureCache([string]$root, [string]$commandVersion) {
        $ctx = @{ Root = $root; Exe = (Join-Path $root "out\nem\nem.exe") }
        $specRecs = & (Join-Path $root "scripts\iface\features.ps1") -Party spec -Ctx @{ Root = $root; Exe = $ctx.Exe; Static = $true; OutDir = $tmp }
        $recs = @($specRecs | ForEach-Object {
                $a = [ordered]@{}; foreach ($k in $_.attrs.Keys) { $a[$k] = $_.attrs[$k] }
                if ($_.id -eq "feature:command" -and $commandVersion) { $a["version"] = $commandVersion }
                [pscustomobject]@{ family = $_.family; id = $_.id; attrs = $a; planned = $_.planned }
            })
        Save-WinCache $ctx "features" $recs
    }

    # 1. features: 仕様と同じ写しなら差 0。機能の版が違えば attr の差・宣言があれば合格・古い宣言は違反・根拠なしは違反
    $r1 = New-Root "features"
    Write-FeatureCache $r1 ""
    $j = Invoke-Diff $r1 @("features")
    Check "features.clean" ($j -and $j.ok -and $j.winDiffs.Count -eq 0) "差が出る: $($j | ConvertTo-Json -Depth 4 -Compress)"
    Write-FeatureCache $r1 "9.9"
    $j = Invoke-Diff $r1 @("features")
    Check "features.attr-detected" ($j -and -not $j.ok -and @($j.winDiffs | Where-Object { $_.id -eq "win:features.attr.feature:command.version" -and $_.class -eq "undeclared" }).Count -eq 1) "版の違いを見逃す"
    $pk = Join-Path $r1 "docs\osdepend\packages.md"
    $t = Read-Utf8 $pk
    $decl = "<!-- iface-diff:begin -->`n| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |`n|---|---|---|---|---|`n| ``win:features.attr.feature:command.version`` | command | 1.1 | 試験用の根拠 | W-0 |`n<!-- iface-diff:end -->"
    if ($t -match "<!-- iface-diff:begin -->[\s\S]*<!-- iface-diff:end -->") { $t = $t -replace "<!-- iface-diff:begin -->[\s\S]*?<!-- iface-diff:end -->", $decl } else { $t += "`n`n" + $decl + "`n" }
    [System.IO.File]::WriteAllText($pk, $t, (New-Object System.Text.UTF8Encoding($false)))
    $j = Invoke-Diff $r1 @("features")
    Check "features.declared-passes" ($j -and $j.ok -and @($j.winDiffs | Where-Object { $_.class -eq "declared" }).Count -eq 1) "宣言があっても通らない: $($j | ConvertTo-Json -Depth 4 -Compress)"
    Write-FeatureCache $r1 ""
    $j = Invoke-Diff $r1 @("features")
    Check "features.stale-declaration-detected" ($j -and -not $j.ok -and @($j.violations | Where-Object { $_ -like "古い宣言*" }).Count -eq 1) "古い宣言を見逃す"
    [System.IO.File]::WriteAllText($pk, ($t -replace "試験用の根拠", "未記入"), (New-Object System.Text.UTF8Encoding($false)))
    Write-FeatureCache $r1 "9.9"
    $j = Invoke-Diff $r1 @("features")
    Check "features.empty-rationale-detected" ($j -and -not $j.ok -and @($j.violations | Where-Object { $_ -like "宣言の根拠が空*" }).Count -eq 1) "根拠なしを見逃す"

    # 2. features: 仕様の表が壊れたら未抽出としてエラー
    $r2 = New-Root "features-unextracted"
    Write-FeatureCache $r2 ""
    $sp = Join-Path $r2 "docs\spec\packages.md"
    $s = Read-Utf8 $sp
    [System.IO.File]::WriteAllText($sp, ($s -replace "\| ``buffer`` \|[^\r\n]*\|", "| ``buffer`` | x |"), (New-Object System.Text.UTF8Encoding($false)))
    $j = Invoke-Diff $r2 @("features")
    Check "features.unextracted-is-error" ($j -and -not $j.ok -and @($j.errors | Where-Object { $_ -like "未抽出（仕様・features）*" }).Count -ge 1) "取れない仕様の行を黙って通す"

    # 3. -Static で実機の写しが古い（実行ファイルの印が違う）→ エラー
    $r3 = New-Root "features-stale-cache"
    Write-FeatureCache $r3 ""
    [System.IO.File]::WriteAllText((Join-Path $r3 "out\nem\nem.exe"), "dummy2-longer", (New-Object System.Text.UTF8Encoding($false)))
    $j = Invoke-Diff $r3 @("features")
    Check "features.stale-cache-is-error" ($j -and -not $j.ok -and @($j.errors | Where-Object { $_ -like "抽出器の失敗: features の win*" }).Count -ge 1) "古い写しで合格させる"

    # 4. conformance-scripts: 実行器が受けない段の種類を仕様に足すと差（missing）が出る。台本が使う鍵が実行器に無いと executable の差
    $r4 = New-Root "conf"
    $j = Invoke-Diff $r4 @("conformance-scripts")
    $base = if ($j) { $j.winDiffs.Count } else { -1 }
    Check "conformance.runs" ($j -and $base -ge 0) "実行できない"
    $cm = Join-Path $r4 "docs\spec\conformance.md"
    $c = Read-Utf8 $cm
    $c2 = $c -replace '(\r?\n\s*-\s*`\{"readFile": path\}`:)', "`n   - ``{`"zzzStep`": 1}``: 試験用の段`$1"
    [System.IO.File]::WriteAllText($cm, $c2, (New-Object System.Text.UTF8Encoding($false)))
    $j = Invoke-Diff $r4 @("conformance-scripts")
    Check "conformance.missing-stepkind-detected" ($j -and @($j.winDiffs | Where-Object { $_.id -eq "win:conformance-scripts.missing.stepkind:zzzStep" }).Count -eq 1) "仕様の新しい段の種類を見逃す"
    $cpp = Join-Path $r4 "src\app\Conformance.cpp"
    $src = Read-Utf8 $cpp
    [System.IO.File]::WriteAllText($cpp, ($src -replace 'step\.get\(L"readFile"\)', 'step.get(L"readFileX")'), (New-Object System.Text.UTF8Encoding($false)))
    $j = Invoke-Diff $r4 @("conformance-scripts")
    Check "conformance.executor-loses-step-detected" ($j -and @($j.winDiffs | Where-Object { $_.id -eq "win:conformance-scripts.missing.stepkind:readFile" }).Count -eq 1 -and @($j.winDiffs | Where-Object { $_.id -like "win:conformance-scripts.attr.script:09-files-coding.executable" }).Count -eq 1) "実行器から段を消しても気づかない"
    # 5. 文言の固定の断片がソースに無ければ見つける（Find-MissingMessagePart）。穴 <…> の外の 3 字以上の断片が全部要る
    $blob = "パッケージを読み込まなかった: x（y）"
    Check "msg.present" ((Find-MissingMessagePart "パッケージを読み込まなかった: <名前>（<理由>）" $blob) -eq "") "あるのに無いと言う"
    Check "msg.absent-detected" ((Find-MissingMessagePart "存在しない文言です: <名前>" $blob) -ne "") "無い文言を見逃す"
    Check "msg.second-part-detected" ((Find-MissingMessagePart "パッケージを読み込まなかった: <名前>の後ろの断片" $blob) -ne "") "穴の後ろの断片を見逃す"
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "[iface-diff-C] 確かめ $script:checks 件・失敗 $script:fail 件"
exit $(if ($script:fail -gt 0) { 1 } else { 0 })
