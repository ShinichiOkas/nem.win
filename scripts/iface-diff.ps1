# 共通仕様 docs\spec が定める全インタフェースの機械比較（入口）。比べるのは nem.win の実機 と 仕様（docs\spec）の二者だけ。nem.mac とは比べない。
#   powershell -File scripts\iface-diff.ps1 [-Family js-api,commands] [-Static] [-Json] [-Out <md>] [-List] [-AcceptDebt]
# 方針（利用者 2026-12-03・docs\spec-audit\iface-families.md 冒頭）:
#   nem.win の合否（終了コード）は「nem.win と仕様の差」だけで決める。差は全部エラー。許されるのは docs\osdepend\<章>.md の
#   「根拠つき宣言」（OS の性能を最大限生かすための差）に載っている差だけ。宣言の無い差・古い宣言・根拠の空／未記入・
#   抽出器の不在や失敗・抽出できなかった仕様の行は全部エラー（exit 1）。
#   基線 docs\spec-audit\iface-diff-baseline.txt は nem.win 自身の「負債の一覧」（issue 番号と期限が要る・減る方向だけ）。
#   既定ではエラーとして表示して exit 1。-AcceptDebt は人が手元で見るときだけ（regress・build・install・CI からは決して渡さない）。
#   仕様の抽出器は docs\spec の中身だけに依存する（nem.mac が自分の実装に向けて同じ抽出規則を使えるように）。Mac の適合は nem.mac 自身が検査する。
#   仕様が nem.win の決定に古い物は docs\spec-audit\iface-spec-stale.txt（ID<TAB>#nem.mac の issue<TAB>理由）に載せる＝仕様（nem.mac の docs/spec）を直す項目で、nem.win を失敗にしない。
param(
    [string[]]$Family = @(),
    [switch]$Static,      # 実機を起こさない（out\nem の登録簿とソースだけ）。実機の列挙が要る種類は「実機を取れない」でエラーのまま
    [switch]$Fresh,       # 全種類を実機つきで、実機の写し（out\iface\win-*.json・build\iface-diff\live-*.json）を使わずに観測し直す（regress の既定。#118）。-Static とは両立しない
    [switch]$Json,
    [string]$Out = "",
    [switch]$List,
    [switch]$AcceptDebt,
    [string]$Root = "",
    [string]$Exe = "",
    [string]$Today = ""
)
$ErrorActionPreference = "Stop"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = if ($Root) { (Resolve-Path $Root).Path } else { Split-Path $PSScriptRoot -Parent }
. (Join-Path $PSScriptRoot "iface\_lib.ps1")
. (Join-Path $PSScriptRoot "lib\only-filter.ps1")
if (-not $Exe) { $Exe = Join-Path $repo "out\nem\nem.exe" }
if (-not $Today) { $Today = (Get-Date).ToString("yyyy-MM-dd") }

# 種類の表（docs\spec-audit\iface-families.md §1 と同じ）。extractor は scripts\iface\<名前>.ps1（無ければ「抽出器なし」でエラー）。chapter は宣言を書く osdepend の章
$families = @(
    @{ name = "commands";    extractor = "registry";  chapter = "commands"; min = 178 }
    @{ name = "options";     extractor = "registry";  chapter = "options-modes"; min = 14 }
    @{ name = "modes";       extractor = "registry";  chapter = "options-modes"; min = 12 }
    @{ name = "keymaps";     extractor = "registry";  chapter = "keys"; min = 194 }
    @{ name = "faces";       extractor = "registry";  chapter = "options-modes"; min = 18 }
    @{ name = "hooks";       extractor = "registry";  chapter = "options-modes"; min = 13 }
    @{ name = "remote";      extractor = "registry";  chapter = "remote-mcp"; min = 14 }
    @{ name = "js-api";      extractor = "js-api";    chapter = "js-api"; min = 48 }
    @{ name = "features";    extractor = "features";  chapter = "packages"; min = 7 }
    @{ name = "packages";    extractor = "packages";  chapter = "packages"; min = 14 }
    @{ name = "mcp";         extractor = "mcp";       chapter = "remote-mcp"; min = 43 }
    @{ name = "external-open"; extractor = "external-open"; chapter = "external-tools"; min = 24 }
    @{ name = "ai";          extractor = "ai";        chapter = "ai"; min = 73 }
    @{ name = "terminal";    extractor = "terminal";  chapter = "terminal"; min = 159 }
    @{ name = "files-state"; extractor = "files-state"; chapter = "files-state"; min = 133 }
    @{ name = "display";     extractor = "display";   chapter = "display"; min = 188 }
    @{ name = "minibuffer";  extractor = "minibuffer"; chapter = "concepts"; min = 27 }
    @{ name = "macros-registers"; extractor = "macros-registers"; chapter = "commands"; min = 21 }
    @{ name = "conformance-scripts"; extractor = "conformance-scripts"; chapter = "conformance"; min = 34 }
    @{ name = "cli";         extractor = "cli";       chapter = "platform"; min = 5 }
    @{ name = "help-output"; extractor = "help-output"; chapter = "features"; min = 12 }
)
if ($List) {
    foreach ($f in $families) {
        $have = if (Test-Path (Join-Path $PSScriptRoot ("iface\" + $f.extractor + ".ps1"))) { "(有)" } else { "(無)" }
        "{0,-20} 抽出器 scripts\iface\{1}.ps1 {2}  宣言の章 docs\osdepend\{3}.md" -f $f.name, $f.extractor, $have, $f.chapter
    }
    exit 0
}
Initialize-NemOnly "iface-diff" $Family $args   # "a,b"・"a","b"・-Family a b を全部読む。当たらない種類・0 件は失敗
$want = @($families | Where-Object { Test-NemWanted $_.name })
if (-not (Complete-NemOnly "種類") -or $want.Count -eq 0) { Write-Host "[iface-diff] FAIL: 知らない種類: $($script:NemOnlyPatterns -join ',')"; exit 1 }
$wantNames = @($want | ForEach-Object { $_.name })

$outDir = Join-Path $repo "build\iface-diff"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
if ($Fresh -and $Static) { Write-Host "[iface-diff] FAIL: -Fresh（実機つき・写しなし）と -Static（実機を起こさない）は両立しない"; exit 1 }
$ctx = @{ Root = $repo; Exe = $Exe; Static = [bool]$Static; Fresh = [bool]$Fresh; OutDir = $outDir; WinRegistry = $null }

# ---- 1. 抽出（抽出器ごと・当事者ごと）
$errors = New-Object System.Collections.ArrayList      # nem.win の検査の不成立（抽出器の不在・失敗・未抽出）。全部エラー
$cache = @{}
foreach ($f in $want) {
    $file = Join-Path $PSScriptRoot ("iface\" + $f.extractor + ".ps1")
    if (-not (Test-Path -LiteralPath $file)) { [void]$errors.Add("抽出器なし: 種類 $($f.name)（scripts\iface\$($f.extractor).ps1）"); continue }
    foreach ($party in "spec", "win") {
        $key = $f.extractor + "/" + $party
        if ($cache.ContainsKey($key)) { continue }
        try {
            $r = @(& $file -Party $party -Ctx $ctx)
            if ($r.Count -eq 1 -and $null -eq $r[0]) { $r = $null }
            $cache[$key] = $r
        } catch {
            $cache[$key] = $null
            [void]$errors.Add("抽出器の失敗: $($f.extractor) の ${party}: $($_.Exception.Message)")
        }
    }
}
function Get-Recs([string]$ex, [string]$party, [string]$fam) {
    $r = $cache[$ex + "/" + $party]
    if ($null -eq $r) { return $null }
    , @($r | Where-Object { $_.family -eq $fam })
}

# ---- 2. 比較（種類の全レコードを突き合わせる）
$diffs = New-Object System.Collections.ArrayList
function Compare-Party([string]$fam, [string]$party, $spec, $impl) {
    $si = New-Object System.Collections.Hashtable ([System.StringComparer]::Ordinal); foreach ($r in $spec) { $si[$r.id] = $r }
    $ii = New-Object System.Collections.Hashtable ([System.StringComparer]::Ordinal); foreach ($r in $impl) { $ii[$r.id] = $r }
    foreach ($id in ($si.psbase.Keys | Sort-Object)) {
        if (-not $ii.ContainsKey($id)) {
            if (-not $si[$id].planned) { [void]$diffs.Add(@{ id = "${party}:${fam}.missing.$id"; party = $party; family = $fam; kind = "missing"; detail = "仕様にあって $party に無い: $id" }) }
            continue
        }
        $sa = $si[$id].attrs; $ia = $ii[$id].attrs
        $ciKeys = @($si[$id].ci) + @($ii[$id].ci)
        foreach ($k in (@($sa.psbase.Keys) + @($ia.psbase.Keys) | Sort-Object -Unique -CaseSensitive)) {
            $sv = if ($sa.Contains($k)) { $sa[$k] } else { "<無>" }
            $iv = if ($ia.Contains($k)) { $ia[$k] } else { "<無>" }
            if (-not (Test-AttrSame $k $sv $iv $ciKeys)) { [void]$diffs.Add(@{ id = "${party}:${fam}.attr.$id.$k"; party = $party; family = $fam; kind = "attr"; detail = "$id の ${k}: 仕様=$sv / $party=$iv" }) }
        }
    }
    foreach ($id in ($ii.psbase.Keys | Sort-Object)) {
        if (-not $si.ContainsKey($id)) { [void]$diffs.Add(@{ id = "${party}:${fam}.extra.$id"; party = $party; family = $fam; kind = "extra"; detail = "$party にあって仕様に無い: $id" }) }
    }
}
$counts = @{}
foreach ($f in $want) {
    $file = Join-Path $PSScriptRoot ("iface\" + $f.extractor + ".ps1")
    if (-not (Test-Path -LiteralPath $file)) { continue }
    $spec = Get-Recs $f.extractor "spec" $f.name
    if ($null -eq $spec) { [void]$errors.Add("仕様の側を抽出できない: 種類 $($f.name)"); continue }
    $c = @{ spec = $spec.Count; win = "-" }
    # 抽出の空振りを合格にしない（#117）: 仕様側・実装側の件数が種類ごとの下限（表の min。今の件数の約半分）を下回れば失敗。0 件は常に失敗
    $floor = if ($Static) { 1 } else { [Math]::Max(1, [int]$f.min) }   # -Static は実機の列挙を取らず件数が減る種類がある（ai・terminal の実機の項）ので、0 件でないことだけ見る。実機つき（regress）は表の下限
    if ($spec.Count -lt $floor) { [void]$errors.Add("仕様の側の件数が下限未満（抽出の空振り）: 種類 $($f.name) $($spec.Count) 件（下限 $floor）") }
    $impl = Get-Recs $f.extractor "win" $f.name
    if ($null -eq $impl) { [void]$errors.Add("win の側を抽出できない: 種類 $($f.name)") }
    else {
        $c.win = $impl.Count
        if ($impl.Count -lt $floor) { [void]$errors.Add("win の側の件数が下限未満（抽出の空振り）: 種類 $($f.name) $($impl.Count) 件（下限 $floor）") }
        Compare-Party $f.name "win" $spec $impl
    }
    $counts[$f.name] = $c
    # 抽出器が拾えなかった仕様の行（family = "_unextracted:<種類>"。仕様の側の取りこぼしは nem.win の検査の不成立）
    $r = $cache[$f.extractor + "/spec"]
    if ($r) { foreach ($u in @($r | Where-Object { $_.family -eq ("_unextracted:" + $f.name) })) { [void]$errors.Add("未抽出（仕様・$($f.name)）: $($u.id)") } }
}

# ---- 3. nem.win の宣言（osdepend）・基線・仕様が古い物
$osdir = Join-Path $repo "docs\osdepend"
$decls = New-Object System.Collections.ArrayList
foreach ($file in @(Get-ChildItem -LiteralPath $osdir -Filter *.md -ErrorAction SilentlyContinue)) {
    $mode = ""    # "" | perf（OS の性能を生かす根拠つき宣言）| delegated（仕様が実装固有と定めた領域）
    foreach ($line in ((Read-Utf8 $file.FullName) -split "\r?\n")) {
        if ($line -match "<!--\s*iface-diff:begin\s*-->") { $mode = "perf"; continue }
        if ($line -match "<!--\s*iface-diff-spec-delegated:begin\s*-->") { $mode = "delegated"; continue }
        if ($line -match "<!--\s*iface-diff(-spec-delegated)?:end\s*-->") { $mode = ""; continue }
        if ($mode -eq "" -or $line -notmatch "^\s*\|") { continue }
        $cells = @($line.Trim().Trim("|") -split "\|" | ForEach-Object { $_.Trim() })
        if ($cells[0] -eq "ID" -or $cells[0] -match "^:?-+:?$") { continue }
        $id = $cells[0].Trim([char]96)
        if ($mode -eq "perf") {
            if ($cells.Count -lt 5) { continue }
            [void]$decls.Add(@{ kind = "perf"; id = $id; iface = $cells[1]; content = $cells[2]; rationale = $cells[3]; source = $cells[4]; file = $file.Name })
        } else {
            if ($cells.Count -lt 3) { continue }
            [void]$decls.Add(@{ kind = "delegated"; id = $id; iface = $cells[1]; basis = $cells[2]; file = $file.Name })
        }
    }
}
# 仕様が委任していることを機械で確かめる。根拠の書き方は 2 通り（scripts\iface\_delegation-rules.ps1 の規則が、ID ごとにどちらかを決める）:
#   表の行:   <章>.md §<節>「<部品>」「<第 2 列の原文の一部>」   部品は節の表の第 1 列そのもの。見出し行は引けない。第 2 列に規則の語が入っていること
#   文:       <章>.md §<節>「<仕様の原文>」                   原文が節にそのままあり、規則の語を含むこと
# どちらも、(1) 規則の表に ID が在る (2) 章・節が規則と同じで実在する (3) 引いた行・原文が実在する (4) その行・原文が ID の範囲（規則の語）を言っている、を全部満たすこと。
# 前方一致（ID の `*`）は書けない。返り値は誤りの文（無ければ $null）
$script:specCache = @{}
$script:delegationRules = $null
function Test-Delegation([string]$id, [string]$basis) {
    if ($id.Contains("*")) { return "前方一致（ID の *）は委任の宣言に書けない。今ある名前を 1 件ずつ宣言する: $id" }
    if ($null -eq $script:delegationRules) {
        $rf = Join-Path $repo "scripts\iface\_delegation-rules.ps1"
        if (-not (Test-Path -LiteralPath $rf)) { return "委任の対応表が無い: scripts\iface\_delegation-rules.ps1" }
        . $rf
        $script:delegationRules = @($script:DelegationRules)
    }
    $rule = $null
    foreach ($r in $script:delegationRules) { if ($id -cmatch $r.id) { $rule = $r; break } }
    if (-not $rule) { return "対応表に無い委任の宣言（scripts\iface\_delegation-rules.ps1 に規則を足す。足せない物は委任ではない）: $id" }
    $m = [regex]::Match($basis, "^\s*([A-Za-z0-9_-]+)\.md\s*§\s*([0-9]+(?:\.[0-9]+)*)((?:\s*「[^」]+」)+)\s*$")
    if (-not $m.Success) { return "根拠の形が違う（<章>.md §<節>「<部品>」「<原文の一部>」か <章>.md §<節>「<仕様の原文>」）: $basis" }
    $chap = $m.Groups[1].Value; $sec = $m.Groups[2].Value
    $quotes = @([regex]::Matches($m.Groups[3].Value, "「([^」]+)」") | ForEach-Object { ($_.Groups[1].Value -replace "\s+", " ").Trim() })
    if ($chap -ne $rule.chapter -or $sec -ne $rule.section) { return "この ID の委任は $($rule.chapter).md §$($rule.section) の範囲（宣言は $chap.md §$sec を引いている）: $id" }
    $path = Join-Path $repo ("docs\spec\" + $chap + ".md")
    if (-not (Test-Path -LiteralPath $path)) { return "仕様の章が無い: docs\spec\$chap.md" }
    if (-not $script:specCache.ContainsKey($chap)) { $script:specCache[$chap] = @((Read-Utf8 $path) -split "?
") }
    $lines = $script:specCache[$chap]
    $start = -1; $level = 0
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match ("^(#{1,6})\s+" + [regex]::Escape($sec) + "(\.|\s|$)")) { $start = $i; $level = $Matches[1].Length; break }
    }
    if ($start -lt 0) { return "仕様の節が無い: $chap.md §$sec" }
    $end = $lines.Count
    for ($i = $start + 1; $i -lt $lines.Count; $i++) { if ($lines[$i] -match "^(#{1,6})\s" -and $Matches[1].Length -le $level) { $end = $i; break } }
    if ($rule.part) {
        if ($quotes.Count -ne 2) { return "根拠は 「部品」「第 2 列の原文の一部」 の 2 つの引用で書く（引用が $($quotes.Count) 個）: $basis" }
        if ($quotes[0] -cne $rule.part) { return "この ID の範囲は表の行「$($rule.part)」（宣言は「$($quotes[0])」を引いている）: $id" }
        for ($i = $start + 1; $i -lt $end; $i++) {
            if ($lines[$i] -notmatch "^\s*\|") { continue }
            $cells = @($lines[$i].Trim().Trim("|") -split "\|" | ForEach-Object { ($_ -replace "\s+", " ").Trim() })
            if ($cells.Count -lt 2 -or $cells[0] -cne $quotes[0]) { continue }
            if (($i + 1) -lt $end -and $lines[$i + 1] -match "^\s*\|\s*:?-{2,}") { return "表の見出し行は引けない（部品の行を引く）: $chap.md §$sec「$($quotes[0])」" }
            if (-not $cells[1].Contains($quotes[1])) { return "引いた原文が表の行「$($quotes[0])」の第 2 列に無い: $chap.md §$sec「$($quotes[1])」" }
            if (-not $cells[1].Contains($rule.snippet)) { return "表の行「$($quotes[0])」は「$($rule.snippet)」と言っていない（この ID の範囲に入らない）: $id" }
            return $null
        }
        return "節に表の行「$($quotes[0])」が無い: $chap.md §$sec"
    }
    if ($quotes.Count -ne 1) { return "根拠は 1 つの引用（仕様の原文）で書く（引用が $($quotes.Count) 個）: $basis" }
    if (-not $quotes[0].Contains($rule.snippet)) { return "引いた原文が「$($rule.snippet)」を含まない（この ID の範囲に入らない）: $id" }
    for ($i = $start + 1; $i -lt $end; $i++) { if (($lines[$i] -replace "\s+", " ").Contains($quotes[0])) { return $null } }
    return "原文が仕様の節に無い: $chap.md §$sec「$($quotes[0])」"
}
$violations = New-Object System.Collections.ArrayList
$winDiffs = @($diffs)
function Test-Decl($d, [string]$id) { $d.id -ceq $id }   # 完全一致だけ（前方一致は許さない。将来増える名前を黙って受けない）
$usedDecl = New-Object System.Collections.Hashtable ([System.StringComparer]::Ordinal)   # 大文字小文字を区別する（@{} は区別しない）
foreach ($d in $decls) {
    if ($d.id -notmatch "^win:([a-z0-9-]+)\.") { [void]$violations.Add("宣言の ID の形が違う（win:<種類>.… の形）: $($d.id)（$($d.file)）"); continue }
    if ($wantNames -notcontains $Matches[1]) { continue }   # 走らせていない種類の宣言は、その種類の回で確かめる
    if ($d.id.Contains("*")) { [void]$violations.Add("宣言の ID に前方一致（*）は書けない。今ある名前を 1 件ずつ宣言する: $($d.id)（$($d.file)）"); continue }
    if ($d.kind -eq "perf") {
        if ($d.rationale -eq "" -or $d.rationale -match "^(未記入|TODO|todo|tbd|TBD|-|なし|不明)$") { [void]$violations.Add("宣言の根拠が空・未記入: $($d.id)（$($d.file)）→ 根拠を書くか、宣言を消して差を直す"); continue }
        if ($d.source -eq "" -or $d.source -match "^(未記入|-)$") { [void]$violations.Add("宣言の出典がない: $($d.id)（$($d.file)）"); continue }
    } else {
        $why = Test-Delegation $d.id $d.basis
        if ($why) { [void]$violations.Add("仕様の委任の根拠が検証できない: $($d.id)（$($d.file)）→ $why"); continue }
    }
    $hit = @($winDiffs | Where-Object { Test-Decl $d $_.id })
    if ($hit.Count -eq 0) { [void]$violations.Add("古い宣言（差が実在しない）: $($d.id)（$($d.file)）→ 宣言を消す"); continue }
    foreach ($h in $hit) { $usedDecl[$h.id] = $d }
}
function Read-IdTable([string]$path, [int]$minCols, [string]$what) {
    $res = New-Object System.Collections.Hashtable ([System.StringComparer]::Ordinal)
    if (-not (Test-Path -LiteralPath $path)) { return $res }
    foreach ($line in (Read-Utf8 $path) -split "\r?\n") {
        if ($line.Trim() -eq "" -or $line.TrimStart().StartsWith("#")) { continue }
        $p = $line -split "`t"
        if ($p.Count -lt $minCols -or $p[1] -notmatch "^#\d+$" -or $p[$minCols - 1].Trim() -eq "" -or ($minCols -eq 4 -and $p[2] -notmatch "^\d{4}-\d{2}-\d{2}$")) {
            [void]$violations.Add("$what の行の形が違う: $line"); continue
        }
        $fam = if ($p[0] -match "^win:([a-z0-9-]+)\.") { $Matches[1] } else { "" }
        if ($wantNames -notcontains $fam) { continue }
        $res[$p[0]] = $p
    }
    $res
}
$debt = Read-IdTable (Join-Path $repo "docs\spec-audit\iface-diff-baseline.txt") 4 "基線（ID<TAB>#issue<TAB>期限 yyyy-mm-dd<TAB>理由）"
foreach ($k in @($debt.psbase.Keys)) { if ($debt[$k][2] -lt $Today) { [void]$violations.Add("基線の期限切れ: $k ($($debt[$k][2]))") } }
$specStale = Read-IdTable (Join-Path $repo "docs\spec-audit\iface-spec-stale.txt") 3 "仕様が古い物の一覧（ID<TAB>#nem.mac の issue<TAB>理由）"
foreach ($k in @($debt.psbase.Keys)) { if (-not ($winDiffs | Where-Object { $_.id -ceq $k })) { [void]$violations.Add("古い基線（差が実在しない。基線は減らす方向だけ）: $k") } }
foreach ($k in @($specStale.psbase.Keys)) {
    if ($Static -and $k -match '^win:ai\.attr\.msg:') { continue }   # ai の文言は実機の出力で見る（実機つきの回だけ差が出る。-Static は断片の静的な存在だけなので、この種の項の古さは完全な回で確かめる）
    if (-not ($winDiffs | Where-Object { $_.id -ceq $k })) { [void]$violations.Add("古い「仕様が古い」の項（差が実在しない）: $k") }
}

# ---- 4. 判定（nem.win の差だけ）
$results = New-Object System.Collections.ArrayList
foreach ($d in $winDiffs) {
    $cls = if ($usedDecl.ContainsKey($d.id)) { if ($usedDecl[$d.id].kind -eq "delegated") { "delegated" } else { "declared" } } elseif ($specStale.ContainsKey($d.id)) { "spec-stale" } elseif ($debt.ContainsKey($d.id)) { "debt" } else { "undeclared" }
    $ref = switch ($cls) { "declared" { $usedDecl[$d.id].file } "delegated" { $usedDecl[$d.id].file } "debt" { $debt[$d.id][1] } "spec-stale" { $specStale[$d.id][1] } default { "" } }
    [void]$results.Add(@{ id = $d.id; family = $d.family; kind = $d.kind; detail = $d.detail; class = $cls; ref = $ref })
}
$undeclared = @($results | Where-Object { $_.class -eq "undeclared" })
$debtList = @($results | Where-Object { $_.class -eq "debt" })
$staleList = @($results | Where-Object { $_.class -eq "spec-stale" })
$declaredN = @($results | Where-Object { $_.class -eq "declared" }).Count
$delegatedN = @($results | Where-Object { $_.class -eq "delegated" }).Count
$failed = $undeclared.Count -gt 0 -or $violations.Count -gt 0 -or $errors.Count -gt 0 -or ($debtList.Count -gt 0 -and -not $AcceptDebt)

if ($Json) {
    [pscustomobject]@{
        ok = (-not $failed); today = $Today; families = $wantNames; counts = $counts
        errors = @($errors); violations = @($violations)
        winDiffs = @($results | ForEach-Object { [pscustomobject]$_ })
    } | ConvertTo-Json -Depth 6
} else {
    foreach ($n in $wantNames) { if ($counts.ContainsKey($n)) { Write-Host ("[iface-diff] {0,-20} 仕様 {1} / win {2}" -f $n, $counts[$n].spec, $counts[$n].win) } }
    foreach ($e in $errors) { Write-Host "ERROR $e" }
    foreach ($v in $violations) { Write-Host "ERROR $v" }
    foreach ($u in $undeclared) { Write-Host "ERROR 差（宣言なし＝バグ）: $($u.id)  $($u.detail)" }
    foreach ($u in $debtList) { Write-Host "ERROR 負債（nem.win の基線 $($u.ref)）: $($u.id)  $($u.detail)" }
    Write-Host ("[iface-diff] nem.win の差 {0} 件（性能の宣言あり {1}・仕様が実装固有と定めた領域 {7}・仕様が古い {2}・負債 {3}・宣言なし {4}）／検査の不成立 {5} 件／宣言・基線の違反 {6} 件" -f $results.Count, $declaredN, $staleList.Count, $debtList.Count, $undeclared.Count, $errors.Count, $violations.Count, $delegatedN)
    Write-Host $(if ($failed) { "[iface-diff] FAIL" } else { "[iface-diff] PASS" })
}
$bom = New-Object System.Text.UTF8Encoding($true)
if ($Out) {
    $L = New-Object System.Collections.ArrayList
    [void]$L.Add("# iface-diff の結果（nem.win の実機 と 仕様。$Today）"); [void]$L.Add("")
    [void]$L.Add("種類: $($wantNames -join '・')。実機: $(if ($Static) { '取らない（-Static）' } else { $Exe.Replace($repo, '<repo>') })。比べるのは nem.win の実機と仕様の二者だけ。"); [void]$L.Add("")
    [void]$L.Add("| 種類 | 仕様 | win |"); [void]$L.Add("|---|---|---|")
    foreach ($n in $wantNames) { if ($counts.ContainsKey($n)) { [void]$L.Add("| $n | $($counts[$n].spec) | $($counts[$n].win) |") } }
    [void]$L.Add(""); [void]$L.Add("## エラー（検査の不成立・宣言の違反）"); [void]$L.Add("")
    foreach ($e in (@($errors) + @($violations))) { [void]$L.Add("- $e") }
    [void]$L.Add(""); [void]$L.Add("## nem.win と仕様の差（全件）"); [void]$L.Add(""); [void]$L.Add("| 判定 | ID | 内容 | 宣言・issue |"); [void]$L.Add("|---|---|---|---|")
    foreach ($r in ($results | Sort-Object { $_.class }, { $_.id })) { [void]$L.Add("| $($r.class) | ``$($r.id)`` | $($r.detail -replace '\|', '\|') | $($r.ref) |") }
    [void]$L.Add(""); [void]$L.Add("## 仕様が古い物（nem.mac の docs/spec を直す項目。nem.win の合否に入れない）"); [void]$L.Add("")
    foreach ($r in $staleList) { [void]$L.Add("- ``$($r.id)`` $($r.ref): $($r.detail)") }
    New-Item -ItemType Directory -Force -Path (Split-Path $Out -Parent) | Out-Null
    [System.IO.File]::WriteAllText($Out, ($L -join "`n") + "`n", $bom)
}
exit $(if ($failed) { 1 } else { 0 })
