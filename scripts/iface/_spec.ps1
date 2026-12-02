# 抽出器（ai・terminal）が共有する道具（dot-source して使う。_lib.ps1 のあとに）。
#   仕様の章（docs\spec\*.md）の表・見出し・インライン・コードを規則的に取る。手で書き写さない。
$ErrorActionPreference = "Stop"

function Get-SpecLines([hashtable]$Ctx, [string]$Name) {
    $p = Join-Path $Ctx.Root ("docs\spec\" + $Name)
    if (-not (Test-Path -LiteralPath $p)) { throw "仕様の章がない: docs\spec\$Name" }
    , @((Read-Utf8 $p) -split "\r?\n")
}

# 表の行をセルに割る（バッククォートの中の | では割らない）。先頭・末尾の | は落とす
function Split-MdRow([string]$Line) {
    $bq = [string][char]2   # バッククォートそのものを書く形（2 つ・空白・1 つ・空白・2 つ）は 1 つの塊として扱う
    $t = $Line.Trim().Replace('`` ` ``', $bq)
    if ($t.StartsWith("|")) { $t = $t.Substring(1) }
    if ($t.EndsWith("|") -and -not $t.EndsWith("\|")) { $t = $t.Substring(0, $t.Length - 1) }
    $cells = New-Object System.Collections.ArrayList
    $sb = New-Object System.Text.StringBuilder
    $tick = $false
    for ($i = 0; $i -lt $t.Length; $i++) {
        $c = $t[$i]
        if ($c -eq [char]96) { $tick = -not $tick; [void]$sb.Append($c); continue }
        if ($c -eq "|" -and -not $tick) { [void]$cells.Add($sb.ToString().Trim()); [void]$sb.Clear(); continue }
        [void]$sb.Append($c)
    }
    [void]$cells.Add($sb.ToString().Trim())
    , @($cells.ToArray() | ForEach-Object { $_.Replace($bq, '`` ` ``') })
}

# 章の中の表を全部取る（コードの柵の外だけ。字下げした表も取る）。戻り値: { no; heading; line; header; rows }
#   no = 直前の見出しの番号（"3.3"・"13"）。番号の無い見出しは見出しの文字
function Get-SpecTables([string[]]$Lines) {
    $res = New-Object System.Collections.ArrayList
    $fence = $false; $heading = ""; $no = ""
    $i = 0
    while ($i -lt $Lines.Count) {
        $l = $Lines[$i]
        if ($l.TrimStart() -match '^(```|~~~)') { $fence = -not $fence; $i++; continue }
        if ($fence) { $i++; continue }
        if ($l -match '^#{1,6}\s+(.*)$') {
            $heading = $Matches[1].Trim()
            $no = if ($heading -match '^(\d+(?:\.\d+)*)[\.\s]') { $Matches[1] } else { $heading }
            $i++; continue
        }
        if ($l.TrimStart().StartsWith("|") -and $i + 1 -lt $Lines.Count -and $Lines[$i + 1].TrimStart() -match '^\|\s*:?-{2,}') {
            $hdr = Split-MdRow $l
            $rows = New-Object System.Collections.ArrayList
            $start = $i + 1
            $j = $i + 2
            while ($j -lt $Lines.Count -and $Lines[$j].TrimStart().StartsWith("|")) { [void]$rows.Add((Split-MdRow $Lines[$j])); $j++ }
            [void]$res.Add([pscustomobject]@{ no = $no; heading = $heading; line = ($start); header = $hdr; rows = $rows.ToArray() })
            $i = $j; continue
        }
        $i++
    }
    , @($res.ToArray())
}

function Remove-Md([string]$s) { ($s -replace '[`]', '' -replace '\*\*', '').Trim() }

# 行の中のインライン・コード（`…`）を全部。バッククォートは行の中で対にして数える
function Get-InlineCode([string]$Line) {
    $o = New-Object System.Collections.ArrayList
    foreach ($m in [regex]::Matches($Line, '`([^`]+)`')) { [void]$o.Add($m.Groups[1].Value) }
    , @($o.ToArray())
}

# 文言の雛形（`<…>`・`…` で割って、3 文字以上の断片）。実装に断片が全部あれば「ある」とする
function Get-MessageFragments([string]$Template) {
    $sep = [string][char]1
    $t = ($Template -replace '<[^<>]*>', $sep) -replace '…', $sep
    $f = New-Object System.Collections.ArrayList
    foreach ($p in ($t -split $sep)) {
        $q = $p.Trim()
        if ($q.Length -ge 3) { [void]$f.Add($q) }
    }
    , @($f.ToArray())
}

# 実装の文言の集合（src・include・js・resources・同梱の JS）。-Static でも実機でも同じ（ソースの静的な読み）
function Get-ImplCorpus([hashtable]$Ctx, [string[]]$SubDirs) {
    $sb = New-Object System.Text.StringBuilder
    foreach ($d in $SubDirs) {
        $p = Join-Path $Ctx.Root $d
        if (-not (Test-Path -LiteralPath $p)) { continue }
        foreach ($f in @(Get-ChildItem -LiteralPath $p -Recurse -File -Include *.cpp, *.h, *.js, *.json -ErrorAction SilentlyContinue)) {
            [void]$sb.Append((Read-Utf8 $f.FullName)); [void]$sb.Append("`n")
        }
    }
    $sb.ToString()
}

# C++ の関数の本体（"戻り値 クラス::名(" から次の関数の始まりまで）の文字列
function Get-CppFunctionBody([string]$Source, [string]$Qualified) {
    $m = [regex]::Match($Source, '(?m)^[A-Za-z_:<>\*& ]*\b' + [regex]::Escape($Qualified) + '\(')
    if (-not $m.Success) { throw "関数が見つからない: $Qualified" }
    $open = $Source.IndexOf("{", $m.Index)
    if ($open -lt 0) { throw "関数の本体が見つからない: $Qualified" }
    $depth = 0
    for ($k = $open; $k -lt $Source.Length; $k++) {
        $c = $Source[$k]
        if ($c -eq "{") { $depth++ } elseif ($c -eq "}") { $depth--; if ($depth -eq 0) { return $Source.Substring($open, $k - $open + 1) } }
    }
    throw "関数の本体が閉じない: $Qualified"
}
