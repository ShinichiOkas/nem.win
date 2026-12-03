# display・minibuffer・macros-registers・help-output の抽出器と判定の変異試験（nem は起こさない＝-Static。実機の記録は tests\iface-diff\fixtures-D\ の写し）。
#   確かめること: 差の見逃し・宣言の欠落・古い宣言・根拠なし・実機の記録の変異・仕様の変異・抽出器の失敗が、どれも失敗になる。
#   powershell -File tests\iface-diff\run-D.ps1
param([string[]]$Only = @())
$ErrorActionPreference = "Continue"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $repo "scripts\lib\only-filter.ps1")
Initialize-NemOnly "run-D" $Only $args   # "a,b"・"a","b"・-Only a b を全部読む。0 件・当たらない指定は終わりで失敗
$script = Join-Path $repo "scripts\iface-diff.ps1"
$fix = Join-Path $PSScriptRoot "fixtures-D"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ifacediffD-" + $PID)
$script:fail = 0; $script:n = 0
$u8 = New-Object System.Text.UTF8Encoding($false)
function Ok([bool]$cond, [string]$name) { $script:n++; if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name" } }
function Run([string]$root, [string[]]$a) {
    $o = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Root $root -Static -Today 2026-12-03 @a 2>&1 | Out-String
    $script:out = $o; return $LASTEXITCODE
}
$families = @(
    @{ name = "display";          chapter = "display";  drive = "display" }
    @{ name = "minibuffer";       chapter = "concepts"; drive = "minibuffer" }
    @{ name = "macros-registers"; chapter = "commands"; drive = "macros-registers" }
    @{ name = "help-output";      chapter = "features"; drive = "help-output" }
)
function Fresh([string]$name) {
    $r = Join-Path $tmp $name
    New-Item -ItemType Directory -Force -Path (Join-Path $r "docs\spec\generated"), (Join-Path $r "docs\osdepend"), (Join-Path $r "docs\spec-audit"), (Join-Path $r "out\nem"), (Join-Path $r "build\iface-diff") | Out-Null
    foreach ($f in "display.md", "concepts.md", "features.md", "commands.md", "generated\registry.json") { Copy-Item -LiteralPath (Join-Path $repo "docs\spec\$f") -Destination (Join-Path $r "docs\spec\$f") }
    Copy-Item -LiteralPath (Join-Path $fix "registry.json") -Destination (Join-Path $r "out\nem\registry.json")
    # Get-WinRegistry（-Static）は「registry.json が同じ場所の nem.exe より新しい」ときだけ写しを使う（a46af79）。実機は起こさないので、中身の無い印の nem.exe を古い時刻で置く
    $dummy = Join-Path $r "out\nem\nem.exe"; [System.IO.File]::WriteAllBytes($dummy, [byte[]]@()); (Get-Item -LiteralPath $dummy).LastWriteTime = (Get-Date).AddMinutes(-10)
    (Get-Item -LiteralPath (Join-Path $r "out\nem\registry.json")).LastWriteTime = Get-Date
    foreach ($d in Get-ChildItem -LiteralPath $fix -Filter "drive-*") { Copy-Item -LiteralPath $d.FullName -Destination (Join-Path $r "build\iface-diff\$($d.Name)"); (Get-Item -LiteralPath (Join-Path $r "build\iface-diff\$($d.Name)")).LastWriteTime = Get-Date }   # 実機の記録は「今取った」物として扱う（古い記録の検査を通す）
    Copy-Item -LiteralPath (Join-Path $repo "src") -Destination (Join-Path $r "src") -Recurse
    Copy-Item -LiteralPath (Join-Path $repo "version.txt") -Destination (Join-Path $r "version.txt") -ErrorAction SilentlyContinue
    return $r
}
function Decls([string]$r, [string]$chapter, [string[]]$rows) {
    $t = "# $chapter`n<!-- iface-diff:begin -->`n| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |`n|---|---|---|---|---|`n" + ($rows -join "`n") + "`n<!-- iface-diff:end -->`n"
    [System.IO.File]::WriteAllText((Join-Path $r "docs\osdepend\$chapter.md"), $t, $u8)
}
function Row([string]$id, [string]$why = "ネイティブの高速な経路を使うため（測定 3 倍）", [string]$src = "W-1") { "| ``$id`` | x | 差 | $why | $src |" }
function Edit([string]$path, [string]$old, [string]$new) {
    $t = [System.IO.File]::ReadAllText($path, $u8)
    if (-not $t.Contains($old)) { throw "変異の対象が無い: $old ($path)" }
    [System.IO.File]::WriteAllText($path, $t.Replace($old, $new), $u8)
}
function DiffIds([string]$root, [string]$fam) {
    $j = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Root $root -Static -Today 2026-12-03 -Family $fam -Json 2>&1 | Out-String
    $o = $j | ConvertFrom-Json
    return @($o.winDiffs | ForEach-Object { $_.id })
}
# 変異: 実機の記録の 1 か所を壊すと、その種類に新しい差（宣言なし）が出る
$driveMutations = @{
    "display"          = @("echo: Truncate long lines enabled", "echo: Truncate lines on")
    "minibuffer"       = @("[No match]", "[No hit]")
    "macros-registers" = @("echo: Not defining kbd macro", "echo: not recording")
    "help-output"      = @(" runs the command ", " does ")
}
# 変異: 仕様の 1 か所を変えると、その種類に差か未抽出が出る
$specMutations = @{
    "display"          = @("display.md", '`C-x x t`', '`C-x x u`')
    "minibuffer"       = @("concepts.md", "上限は 100", "上限は 99")
    "macros-registers" = @("features.md", '`C-x e`', '`C-x z`')
    "help-output"      = @("features.md", '`<f1> w` | `where-is`', '`<f1> j` | `where-is`')
}
try {
    foreach ($f in $families) {
        if (-not (Test-NemWanted $f.name)) { continue }
        $fam = $f.name; $ch = $f.chapter
        $r = Fresh $fam
        # 0. 実物と同じ状態の差を全部数える
        $ids = @(DiffIds $r $fam)
        Ok ($script:out -notmatch "抽出器の不在" -and $ids.Count -ge 0) "${fam}: 実機の記録から差を取れる（$($ids.Count) 件）"
        $rc = Run $r @("-Family", $fam)
        Ok (($ids.Count -gt 0 -and $rc -eq 1) -or ($ids.Count -eq 0 -and $rc -eq 0)) "${fam}: 宣言なしの差があれば失敗・無ければ合格（exit $rc）"
        # 1. 全部を根拠つきで宣言すれば合格
        Decls $r $ch @($ids | ForEach-Object { Row $_ })
        Ok ((Run $r @("-Family", $fam)) -eq 0) "${fam}: 根拠つきの宣言があれば合格"
        if ($ids.Count -gt 0) {
            # 2. 宣言を 1 つ欠かすと失敗
            Decls $r $ch @($ids | Select-Object -Skip 1 | ForEach-Object { Row $_ })
            Ok ((Run $r @("-Family", $fam)) -eq 1 -and $out -match "宣言なし＝バグ）") "${fam}: 宣言の欠落を検出する"
            # 3. 根拠が空・未記入・出典なし
            foreach ($bad in @("", "未記入")) {
                Decls $r $ch (@(Row $ids[0] $bad) + @($ids | Select-Object -Skip 1 | ForEach-Object { Row $_ }))
                Ok ((Run $r @("-Family", $fam)) -eq 1 -and $out -match "根拠が空・未記入") "${fam}: 根拠「$bad」を検出する"
            }
            Decls $r $ch (@(Row $ids[0] "根拠あり" "") + @($ids | Select-Object -Skip 1 | ForEach-Object { Row $_ }))
            Ok ((Run $r @("-Family", $fam)) -eq 1 -and $out -match "出典がない") "${fam}: 出典なしを検出する"
        }
        # 4. 古い宣言（差が実在しない）
        Decls $r $ch (@($ids | ForEach-Object { Row $_ }) + (Row "win:$fam.missing.zz-no-such-id"))
        Ok ((Run $r @("-Family", $fam)) -eq 1 -and $out -match "古い宣言") "${fam}: 古い宣言（差が無い）を検出する"
        # 5. 実機の記録の変異: 新しい差（宣言なし）
        Decls $r $ch @($ids | ForEach-Object { Row $_ })
        $m = $driveMutations[$fam]
        Edit (Join-Path $r "build\iface-diff\drive-$($f.drive).out") $m[0] $m[1]
        Ok ((Run $r @("-Family", $fam)) -eq 1 -and $out -match "宣言なし＝バグ）: win:$fam\.") "${fam}: 実機の振る舞いが変わると新しい差として失敗する"
        # 6. 仕様の変異
        $r2 = Fresh ($fam + "-spec")
        Decls $r2 $ch @($ids | ForEach-Object { Row $_ })
        $sm = $specMutations[$fam]
        Edit (Join-Path $r2 "docs\spec\$($sm[0])") $sm[1] $sm[2]
        Ok ((Run $r2 @("-Family", $fam)) -eq 1) "${fam}: 仕様が変わる（実機と合わない）と失敗する"
        # 7. 実機の記録が無ければ失敗（黙って合格にしない）
        $r3 = Fresh ($fam + "-nodrive")
        Decls $r3 $ch @($ids | ForEach-Object { Row $_ })
        Remove-Item -LiteralPath (Join-Path $r3 "build\iface-diff\drive-$($f.drive).out")
        Ok ((Run $r3 @("-Family", $fam)) -eq 1 -and $out -match "抽出器の失敗") "${fam}: 実機の記録が無ければ抽出器の失敗として失敗する"
        if ($fam -eq "display") {
            # 8. item の集合は両方向（#113）: 実機の登録簿の display 群の設定項目が、仕様の登録簿の display 群と一致しなければ差になる
            #    a. 実装だけにある項目（extra）  b. 実装の群が違う（仕様の項目が display 群から消える＝missing）  c. 仕様だけにある項目（missing）
            $winReg = { param($root, [scriptblock]$edit)
                $p = Join-Path $root "out\nem\registry.json"
                $j = ConvertFrom-Json ([System.IO.File]::ReadAllText($p, $u8))
                & $edit $j
                [System.IO.File]::WriteAllText($p, ($j | ConvertTo-Json -Depth 30 -Compress), $u8)
                (Get-Item -LiteralPath $p).LastWriteTime = Get-Date }
            $ra = Fresh "display-item-extra"
            & $winReg $ra { param($j) $j.options = @($j.options) + [pscustomobject]@{ name = "zz-display-extra"; type = "boolean"; default = $false; scope = "global"; group = "display"; doc = "" } }
            Ok ((DiffIds $ra "display") -ccontains "win:display.extra.item:zz-display-extra") "display: 実装だけにある display 群の設定項目を検出する（extra）"
            $rb = Fresh "display-item-group"
            & $winReg $rb { param($j) foreach ($o in $j.options) { if ($o.name -eq "font-size") { $o.group = "editing" } } }
            Ok ((DiffIds $rb "display") -ccontains "win:display.missing.item:font-size") "display: 実装の群が違い display 群から消えた項目を検出する（missing）"
            $rc2 = Fresh "display-item-spec"
            $sp = Join-Path $rc2 "docs\spec\generated\registry.json"
            $sj = ConvertFrom-Json ([System.IO.File]::ReadAllText($sp, $u8))
            $sj.options = @($sj.options) + [pscustomobject]@{ name = "zz-spec-display"; type = "boolean"; default = $false; scope = "global"; group = "display"; doc = "" }
            [System.IO.File]::WriteAllText($sp, ($sj | ConvertTo-Json -Depth 30 -Compress), $u8)
            Ok ((DiffIds $rc2 "display") -ccontains "win:display.missing.item:zz-spec-display") "display: 仕様の登録簿だけにある display 群の設定項目を検出する（missing）"
        }
    }
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- $($script:n - $script:fail) / $($script:n) 合格"
if (-not (Complete-NemOnly "種類")) { exit 1 }   # 実行した種類が 0 件・当たらない指定は偽の合格にしない
exit ([int]($script:fail -gt 0))
