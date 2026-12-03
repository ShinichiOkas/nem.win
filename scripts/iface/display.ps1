# 抽出器: display（docs\spec\display.md）。仕様の側 = §0 の表・§1.1 の桁数の規則（範囲を抽出して評価）・§2 の折り返し・§3 の横スクロールの式・§3 のエコーの文・§6.3 の表の例。
#   実機の側 = nem --drive（窓なし・画面の外）で同じ入力を流し、dump cells の桁の置き方・行・エコーから取る。顔の細部は registry 抽出器（faces）が受け持つ。
#   種類: display。ID: item:<名前>・width:<…>・wrap:<…>・hscroll:<…>・table:example・echo:<文>
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
. (Join-Path $PSScriptRoot "_dfam.ps1")
$out = New-Object System.Collections.ArrayList
# ---------- §6.5 判定の例（表）----------
# 仕様: 「例 `<番号>`: …」の行ごとに、あとに続くコードの段落 2 つ（バッファ・画面）を取る。段落の囲みは同じ長さの囲みで閉じる（中に ``` を含む例は 4 つ）。取れない例は未抽出。
function Get-DFences2([string[]]$Lines) {
    $res = @(); $open = $null; $buf = @()
    foreach ($l in $Lines) {
        if ($null -eq $open) { if ($l -match '^(`{3,})(.*)$') { $open = $Matches[1]; $buf = @() } }
        elseif ($l.Trim() -eq $open) { $res += , @($buf); $open = $null }
        else { $buf += $l }
    }
    , $res
}
function Get-DTableCases($spec) {
    $cases = @(); $bad = @()
    $sec = Get-DSection $spec "^6\.5"
    $groups = @(); $cur = $null
    foreach ($l in $sec) {
        if ($l -match '^例 `([A-Za-z0-9_-]+)`') { $cur = @{ id = $Matches[1]; lines = @() }; $groups += $cur } elseif ($cur) { $cur.lines += $l }
    }
    foreach ($g in $groups) {
        $f = Get-DFences2 $g.lines
        if ($f.Count -ne 2) { $bad += ("§6.5 の例 " + $g.id + " のコードの段落が 2 つでない: " + $f.Count + " 個"); continue }
        $cases += @{ id = $g.id; buffer = @($f[0]); screen = @($f[1] | ForEach-Object { $_.TrimEnd() }) }
    }
    if ($cases.Count -lt 10) { $bad += "§6.5 の判定の例が 10 件以上取れない: $($cases.Count) 件" }
    @{ cases = $cases; bad = $bad }
}
# 実機: バッファを入れて markdown-mode にし、dump cells の桁の置き方から画面を組み直す（字は自分の桁に置く。空けた桁は空白、区切りの行の fill は -）
function Convert-DRowsToScreen($Rows, $Ranges, $EmojiPres) {
    $screen = @()
    foreach ($r in $Rows) {
        if ($r.x.Count -lt 1) { continue }
        $elems = @(); $en = [System.Globalization.StringInfo]::GetTextElementEnumerator($r.text); while ($en.MoveNext()) { $elems += [string]$en.Current }
        $width = ($r.x[$r.x.Count - 1]); foreach ($f in $r.fills) { $width = [Math]::Max($width, $f[1]) }
        $cells = New-Object 'object[]' ($width + 2); for ($i = 0; $i -lt $cells.Length; $i++) { $cells[$i] = " " }
        for ($i = 0; $i -lt $elems.Count -and $i -lt $r.x.Count; $i++) {
            $w = Get-DWidth $elems[$i] $Ranges $EmojiPres
            $cells[$r.x[$i]] = $elems[$i]; for ($q = 1; $q -lt $w; $q++) { if ($r.x[$i] + $q -lt $cells.Length) { $cells[$r.x[$i] + $q] = $null } }
        }
        foreach ($f in $r.fills) { for ($q = $f[0]; $q -lt $f[1]; $q++) { $cells[$q] = "-" } }
        $screen += (($cells | Where-Object { $null -ne $_ }) -join "").TrimEnd()
    }
    , $screen
}
function Get-DTableCasesWin($Ctx, $Cases, $Ranges, $EmojiPres) {
    $res = @()
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine($script:DReady)
    $bsl = [string][char]92
    $i = 0
    foreach ($c in $Cases) {
        $i++
        $t = ($c.buffer -join "`n").Replace($bsl, $bsl + $bsl).Replace('"', $bsl + '"').Replace("`n", $bsl + "n")
        [void]$sb.AppendLine((New-DJsEval ('nem.setBufferText("*scratch*", "' + $t + '"); nem.call("markdown-mode")')))
        [void]$sb.AppendLine("dump cells tc$i")
    }
    $ds = Invoke-DDrive $Ctx "display-tablecases" $sb.ToString()
    $i = 0
    foreach ($c in $Cases) {
        $i++
        if (-not $ds.Contains("tc$i")) { continue }
        $rows = @(); foreach ($rw in (Get-DRows $ds["tc$i"])) { $rows += , (ConvertFrom-DRow $rw) }
        $scr = Convert-DRowsToScreen $rows $Ranges $EmojiPres
        $res += New-IfaceRec -Family display -Id ("tablecase:" + $c.id) -Attrs @{ screen = ($scr -join "`n") }
    }
    , $res
}
# ---------- §11.2 線の位置（表）と腕の端までの届き方 ----------
# 仕様: 11.2 の表（符号位置|字|形|格子）の全行を取る（格子 = 5 行を / で区切った 5 × 5 の 0|1。細線の太さ t として中心から -3t〜+3t の点が塗られるか）。
#   腕の届き方（腕のある側はマスの端まで届き、無い側には出ない）は 11.1 の表から導く（破線・丸い角・字形の字は対象外 "-"）。
#   実機は tests\box\main.cpp（nem-box-test。nem::box::rects の矩形だけを見る）を走らせて取る。-Static は build\iface-diff\drive-box-geometry.out（実機の写し）を読む。
function Get-DBoxRasterSpec($spec) {
    $res = @()
    $sec = Get-DSection $spec "^11\."
    $allTabs = Get-DTables $sec
    $tab = @($allTabs | Where-Object { $_.head.Count -eq 4 -and $_.head[0] -eq "符号位置" -and $_.head[1] -eq "字" -and $_.head[2] -eq "形" -and $_.head[3] -like "格子*" })
    if ($tab.Count -ne 1) { return @(New-IfaceRec -Family "_unextracted:display" -Id "§11.2 の表（符号位置|字|形|格子）が取れない" -Attrs @{}) }
    foreach ($row in $tab[0].rows) {
        $sp = @(Get-DSpans $row[3])
        if ($row.Count -ne 4 -or $row[0] -notmatch "^U\+[0-9A-F]{4}$" -or $sp.Count -ne 1 -or $sp[0] -notmatch "^[01]{5}(/[01]{5}){4}$") {
            $res += New-IfaceRec -Family "_unextracted:display" -Id ("§11.2 の表の行: " + ($row -join "|")) -Attrs @{ }; continue
        }
        $res += New-IfaceRec -Family display -Id ("box:raster:" + $row[0]) -Attrs @{ raster = $sp[0] }
    }
    if (@($res | Where-Object { $_.family -eq "display" }).Count -lt 8) { $res += New-IfaceRec -Family "_unextracted:display" -Id "§11.2 の表が 8 行以上取れない" -Attrs @{} }
    , $res
}
function Get-DBoxReachSpec($BoxRecs) {
    $res = @()
    foreach ($r in $BoxRecs) {
        if ($r.family -ne "display" -or $r.id -notmatch "^box:(U\+[0-9A-F]{4})$") { continue }
        $a = $r.attrs
        $v = if ($a.glyph -eq "true") { "-" } elseif ($a.dashes -ne "0" -or $a.round -eq "true") { "----" } else { (($a.up, $a.right, $a.down, $a.left | ForEach-Object { if ($_ -ne "0") { "1" } else { "0" } }) -join "") }
        $res += New-IfaceRec -Family display -Id ("box:reach:" + $Matches[1]) -Attrs @{ reach = $v }
    }
    , $res
}
function Get-DBoxGeomObs([hashtable]$Ctx) {
    $rec = Join-Path $Ctx.OutDir "drive-box-geometry.out"
    if ($Ctx.Static) {
        if (-not (Test-Path -LiteralPath $rec)) { throw "実機を取れない（-Static。直近の実機の記録 $rec が無い。-Static を付けずに 1 回走らせる）" }
        return (Read-Utf8 $rec)
    }
    $exe = Join-Path $Ctx.Root "build\nem-box-test.exe"
    $deps = @((Join-Path $Ctx.Root "src\boundary\BoxDrawing.cpp"), (Join-Path $Ctx.Root "include\nem\BoxDrawing.h"), (Join-Path $Ctx.Root "tests\box\main.cpp"))
    $stale = -not (Test-Path -LiteralPath $exe)
    if (-not $stale) { $t0 = (Get-Item -LiteralPath $exe).LastWriteTimeUtc; foreach ($d in $deps) { if ((Test-Path -LiteralPath $d) -and (Get-Item -LiteralPath $d).LastWriteTimeUtc -gt $t0) { $stale = $true } } }
    if ($stale) {
        $eap = $ErrorActionPreference; $ErrorActionPreference = "Continue"   # build.ps1 の標準エラー（vswhere の注意）で例外にしない
        try { & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Ctx.Root "build.ps1") -Target nem-box-test *> $null } finally { $ErrorActionPreference = $eap }
        if (-not (Test-Path -LiteralPath $exe)) { throw "罫線の線の位置の観測の実行ファイルが作れない（build.ps1 -Target nem-box-test）" }
    }
    $text = (& $exe) -join "`n"
    if ($LASTEXITCODE -ne 0 -or $text -notmatch "U\+257F") { throw "罫線の線の位置の観測（nem-box-test）が失敗した" }
    New-Item -ItemType Directory -Force -Path $Ctx.OutDir | Out-Null
    [System.IO.File]::WriteAllText($rec, $text + "`n", $script:DUtf8)
    $text
}
# ---------- §11 罫線（表 11.1 と倍率）----------
# 仕様: 11.1 の表（符号位置|字|上|右|下|左|破線|丸|字形）を全行取る。取れない行は未抽出。倍率は §11 の文（「太線は細線の N 倍」「細線の太さの N 倍ずつ」）。
function Get-DBoxSpec($spec) {
    $res = @()
    $arm = @{ "無" = "0"; "細" = "1"; "太" = "2"; "二重" = "3" }
    $sec = Get-DSection $spec "^11\."
    $allTabs = Get-DTables $sec; $tab = @($allTabs | Where-Object { ($_.head -join "|") -eq "符号位置|字|上|右|下|左|破線|丸|字形" })
    if ($tab.Count -ne 1) { return @(New-IfaceRec -Family "_unextracted:display" -Id "§11.1 の表（符号位置|字|上|右|下|左|破線|丸|字形）が取れない" -Attrs @{}) }
    $n = 0
    foreach ($row in $tab[0].rows) {
        if ($row[0] -notmatch "^U\+([0-9A-F]{4})$" -or $row.Count -ne 9) { $res += New-IfaceRec -Family "_unextracted:display" -Id ("§11.1 の表の行: " + ($row -join "|")) -Attrs @{}; continue }
        $cp = $Matches[1]; $bad = $false
        foreach ($i in 2..5) { if (-not $arm.ContainsKey($row[$i])) { $bad = $true } }
        if ($bad) { $res += New-IfaceRec -Family "_unextracted:display" -Id ("§11.1 の表の行（腕の語が不明）: " + ($row -join "|")) -Attrs @{}; continue }
        $a = @{ up = $arm[$row[2]]; right = $arm[$row[3]]; down = $arm[$row[4]]; left = $arm[$row[5]]
                dashes = $(if ($row[6] -eq "-") { "0" } else { $row[6] }); round = $(if ($row[7] -eq "丸") { "true" } else { "false" }); glyph = $(if ($row[8] -eq "字形") { "true" } else { "false" }) }
        $res += New-IfaceRec -Family display -Id ("box:U+" + $cp) -Attrs $a
        $n++
    }
    if ($n -ne 128) { $res += New-IfaceRec -Family "_unextracted:display" -Id "§11.1 の表が 128 行（U+2500〜257F）でない: $n 行" -Attrs @{} }
    $heavy = $null; $dbl = $null
    foreach ($l in $sec) {
        if ($l -match "太線は細線の\s*(\d+(?:\.\d+)?)\s*倍") { $heavy = $Matches[1] }
        if ($l -match "細線の太さの\s*(\d+(?:\.\d+)?)\s*倍") { $dbl = $Matches[1] }
    }
    if ($null -eq $heavy) { $res += New-IfaceRec -Family "_unextracted:display" -Id "§11 の「太線は細線の N 倍」が取れない" -Attrs @{} } else { $res += New-IfaceRec -Family display -Id "box:rule:heavy-ratio" -Attrs @{ ratio = (ConvertTo-Canon ([double]$heavy)) } }
    if ($null -eq $dbl) { $res += New-IfaceRec -Family "_unextracted:display" -Id "§11 の「細線の太さの N 倍ずつ」が取れない" -Attrs @{} } else { $res += New-IfaceRec -Family display -Id "box:rule:double-offset" -Attrs @{ ratio = (ConvertTo-Canon ([double]$dbl)) } }
    , $res
}
# 実機: nem.win の罫線の表（src\boundary\BoxDrawing.cpp の kTable。端末も文章のバッファもこの表から引く）と倍率の定数を読む
function Get-DBoxWin([hashtable]$Ctx) {
    $path = Join-Path $Ctx.Root "src\boundary\BoxDrawing.cpp"
    if (-not (Test-Path -LiteralPath $path)) { throw "罫線の表のソースが無い: src\boundary\BoxDrawing.cpp" }
    $src = Read-Utf8 $path
    $m = [regex]::Match($src, "kTable\[0x80\]\s*=\s*\{(.*?)\};", [System.Text.RegularExpressions.RegexOptions]::Singleline)
    if (-not $m.Success) { throw "kTable が取れない（src\boundary\BoxDrawing.cpp）" }
    $ents = @([regex]::Matches($m.Groups[1].Value, '"([0-9a-z]*)"') | ForEach-Object { $_.Groups[1].Value })
    if ($ents.Count -ne 128) { throw "kTable が 128 件でない: $($ents.Count)" }
    $res = @()
    for ($i = 0; $i -lt 128; $i++) {
        $s = $ents[$i]; $id = "box:U+{0:X4}" -f (0x2500 + $i)
        if ($s -eq "") { $res += New-IfaceRec -Family display -Id $id -Attrs @{ up = "0"; right = "0"; down = "0"; left = "0"; dashes = "0"; round = "false"; glyph = "true" }; continue }
        $e = [regex]::Match($s, '^(\d)(\d)(\d)(\d)(?:d(\d)|(r))?$')
        if (-not $e.Success) { throw "kTable の項目の形が違う: $id '$s'" }
        $res += New-IfaceRec -Family display -Id $id -Attrs @{ up = $e.Groups[1].Value; right = $e.Groups[2].Value; down = $e.Groups[3].Value; left = $e.Groups[4].Value
            dashes = $(if ($e.Groups[5].Success) { $e.Groups[5].Value } else { "0" }); round = $(if ($e.Groups[6].Success) { "true" } else { "false" }); glyph = "false" }
    }
    $d = [regex]::Match($src, "const float o = light \* ([0-9.]+)f;")
    $h = [regex]::Match($src, "w == 2 \? light \* ([0-9.]+)")
    if (-not $d.Success -or -not $h.Success) { throw "罫線の倍率の定数が取れない（BoxDrawing.cpp の o・thick）" }
    $res += New-IfaceRec -Family display -Id "box:rule:heavy-ratio" -Attrs @{ ratio = (ConvertTo-Canon ([double]$h.Groups[1].Value)) }
    $res += New-IfaceRec -Family display -Id "box:rule:double-offset" -Attrs @{ ratio = (ConvertTo-Canon ([double]$d.Groups[1].Value)) }
    , $res
}
function Add([object]$r) { [void]$out.Add($r) }
$emojiPres = @(0x231A, 0x231B, 0x23E9, 0x2614, 0x2615, 0x26BD, 0x1F680, 0x1F7E0, 0x1FA70)   # Emoji_Presentation の見本（全集合ではない）
$bt = $script:BT

# ---------- 仕様のモデル ----------
$spec = Get-DSpecLines $Ctx "display.md"
$specReg = Get-SpecRegistry $Ctx
$tcSpec = Get-DTableCases $spec
function Get-ScopeWord([string]$s) { if ($s -match "バッファごと") { "buffer" } elseif ($s -match "全体") { "global" } else { "" } }
# §0 の表
$items = @()
$sec0 = Get-DSection $spec "^0\."
foreach ($t in (Get-DTables $sec0)) {
    if (($t.head -join "|") -ne "種類|名前|既定|キー") { continue }
    foreach ($row in $t.rows) {
        $kindCell = $row[0]; $nameCell = ($row[1] -replace '`', '').Trim(); $defCell = ($row[2] -replace '`', '').Trim(); $keyCell = ($row[3] -replace '`', '').Trim()
        $sp = @(Get-DSpans $row[1]); $name = if ($sp.Count -gt 0) { ($sp[0] -split "\s+")[0] } else { ($nameCell -split "\s+")[0] }
        $it = @{ name = $name; attrs = @{} }
        if ($kindCell -match "^設定項目（(\w+)・([^・]+)・``?(\w+)``?）") {
            $it.attrs.kind = "option"; $it.attrs.type = $Matches[1]; $it.attrs.scope = (Get-ScopeWord $Matches[2]); $it.attrs.group = $Matches[3]
            $it.attrs.default = ($defCell -split "[（\s]")[0]
        } elseif ($kindCell -eq "コマンド") { $it.attrs.kind = "command"; $it.attrs.key = $keyCell }
        elseif ($kindCell -eq "顔") {
            $it.attrs.kind = "face"
            $it.attrs.style = (($defCell -split "＋" | ForEach-Object { if ($_ -eq "太字") { "bold" } elseif ($_ -eq "斜体") { "italic" } else { "?" + $_ } }) -join "+")
        } elseif ($kindCell -like "文法の宣言の鍵*") { $it.attrs.kind = "grammar-key"; $it.attrs.aligned = "true" }
        else { Add (New-IfaceRec -Family "_unextracted:display" -Id ("§0 の表の行: " + $kindCell + " " + $nameCell) -Attrs @{}); continue }
        $items += $it
    }
}
if ($items.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:display" -Id "§0 の表（種類|名前|既定|キー）が取れない" -Attrs @{}) }

# §1.1 の範囲
$ranges = New-Object System.Collections.ArrayList
foreach ($l in (Get-DSection $spec "^1\.1")) {
    foreach ($m in [regex]::Matches($l, '`([0-9A-F]{4,6})[–-]([0-9A-F]{4,6})`')) { [void]$ranges.Add(@([Convert]::ToInt32($m.Groups[1].Value, 16), [Convert]::ToInt32($m.Groups[2].Value, 16))) }
}
if ($ranges.Count -lt 5) { Add (New-IfaceRec -Family "_unextracted:display" -Id "§1.1 の 2 桁の範囲の一覧が取れない" -Attrs @{}) }
$tabWidth = [int]((@($specReg.options | Where-Object { $_.name -eq "tab-width" })[0]).default)
if ($tabWidth -lt 1) { $tabWidth = 8 }

# 桁数の見本（仕様の範囲の両端と外側の隣・規則の例）
$cpSet = New-Object "System.Collections.Generic.SortedSet[int]"
foreach ($r in $ranges) { foreach ($c in @(($r[0] - 1), $r[0], $r[1], ($r[1] + 1))) { if (($c -band 0xFFFE) -ne 0xFFFE -and $c -ne 0xFE0F -and $c -ne 0xFE0E) { [void]$cpSet.Add($c) } } }
foreach ($c in $emojiPres) { [void]$cpSet.Add($c) }
[void]$cpSet.Add(0x10FF); [void]$cpSet.Add(0x0001)
$cps = @($cpSet)
$wideProbe = [string][char]::ConvertFromUtf32(0x2764) + [string][char]0xFE0F   # 異体字セレクタを含む書記素
$bufferLines = @(); $screenLines = @()
$sec63 = Get-DSection $spec "^6\.3"
$fences = Get-DFences $sec63
if ($fences.Count -ge 2) { $bufferLines = @($fences[$fences.Count - 2].lines); $screenLines = @($fences[$fences.Count - 1].lines) }
else { Add (New-IfaceRec -Family "_unextracted:display" -Id "§6.3 の例（バッファ・画面のコードの段落）が取れない" -Attrs @{}) }
# §5 行番号の欄の桁数: 「欄の桁数 = `max(2, バッファの行数の 10 進の桁数) + 2`」の定数を抜く
$lnMin = 0; $lnAdd = 0
foreach ($l in (Get-DSection $spec "^5\.")) { if ($l -match 'max\((\d+), [^)]*\)\s*\+\s*(\d+)') { $lnMin = [int]$Matches[1]; $lnAdd = [int]$Matches[2] } }
if ($lnMin -eq 0) { Add (New-IfaceRec -Family "_unextracted:display" -Id "§5 の欄の桁数の式（max(2, 桁数) + 2）が取れない" -Attrs @{}) }
# §3 のエコーの文
$echoes = @()
foreach ($l in (Get-DSection $spec "^3\.")) {
    $i = $l.IndexOf("エコー"); if ($i -lt 0) { continue }
    $rest = $l.Substring($i); $j = $rest.IndexOf("。"); if ($j -ge 0) { $rest = $rest.Substring(0, $j) }
    foreach ($m in [regex]::Matches($rest, '`([^`]+)`|「([^」]+)」')) { $echoes += $(if ($m.Groups[1].Success) { $m.Groups[1].Value } else { $m.Groups[2].Value }) }
}
# §2・§3 の数式の入力（本文 80 桁 × 20 行 = §4.2）
$colsC = 80

# item の集合は両方向で比べる（仕様にあって実装に無い・実装にあって仕様に無い）。登録簿（--dump-registry）が持つ分類は設定項目の群（group）だけなので、
#   §0 の表の名前の全部（種類を問わず。実機に在るかを見る）に加え、設定項目は群 display に属する全部を、仕様の登録簿（generated/registry.json）と実機の登録簿からそれぞれ数える。
#   §0 の表に載らない display 群の設定項目（font-family・font-size など）が片方だけに在れば差になる。コマンド・顔の集合は commands・faces の種類が両方向で比べる（登録簿にコマンド・顔の群は無い）。
$itemNames = @{}; foreach ($it in $items) { $itemNames[$it.name] = $true }
function Get-DisplayGroupOptionRecs($Registry) {
    $r = @()
    foreach ($o in @($Registry.options | Where-Object { $_.group -eq "display" -and -not $itemNames.ContainsKey($_.name) })) {
        $r += New-IfaceRec -Family display -Id ("item:" + $o.name) -Attrs @{ kind = "option"; type = $o.type; scope = $o.scope; group = [string]$o.group; default = (ConvertTo-Canon $o.default) }
    }
    , $r
}

if ($Party -eq "spec") {
    foreach ($it in $items) { Add (New-IfaceRec -Family display -Id ("item:" + $it.name) -Attrs $it.attrs) }
    foreach ($r in (Get-DisplayGroupOptionRecs $specReg)) { Add $r }
    foreach ($c in $cps) {
        $g = [char]::ConvertFromUtf32($c)
        Add (New-IfaceRec -Family display -Id ("width:U+{0:X4}" -f $c) -Attrs @{ cols = (Get-DWidth $g $ranges $emojiPres) })
    }
    Add (New-IfaceRec -Family display -Id "width:grapheme:U+2764U+FE0F" -Attrs @{ cols = (Get-DWidth $wideProbe $ranges $emojiPres) })
    Add (New-IfaceRec -Family display -Id "width:ascii:a" -Attrs @{ cols = 1 })
    Add (New-IfaceRec -Family display -Id "width:tab:col0" -Attrs @{ cols = $tabWidth })
    Add (New-IfaceRec -Family display -Id "width:tab:col3" -Attrs @{ cols = ($tabWidth - (3 % $tabWidth)) })
    # §2: 折り返し（中身は C-1 桁まで。最低 1 字）
    foreach ($case in @(@{ n = "ascii200"; w = 1; len = 200 }, @{ n = "wide100"; w = 2; len = 100 })) {
        $per = [Math]::Max(1, [int][Math]::Floor(($colsC - 1) / $case.w)); $rows = @(); $left = $case.len
        while ($left -gt 0) { $take = [Math]::Min($per, $left); $rows += $take; $left -= $take }
        Add (New-IfaceRec -Family display -Id ("wrap:" + $case.n) -Attrs @{ rowChars = ($rows -join ",") })
    }
    # §3: 自動の寄せ（ポイントが行末。H = 0 → cx+cw ≤ C-1 なら 0、そうでなければ max(0, cx - C/2)）
    foreach ($len in 100, 79, 70) {
        $cx = $len; $cw = 1; $H = 0
        $visible = ($cx -ge 0) -and ($cx + $cw -le $H + $colsC - 1)
        if (-not $visible) { if ($cx + $cw -le $colsC - 1) { $H = 0 } else { $H = [Math]::Max(0, $cx - [int][Math]::Floor($colsC / 2)) } }
        Add (New-IfaceRec -Family display -Id ("hscroll:eol$len") -Attrs @{ H = $H })
    }
    foreach ($e in $echoes) { Add (New-IfaceRec -Family display -Id ("echo:" + $e) -Attrs @{ shown = "true" }) }
    # §5: 行番号の欄の分だけ本文の幅 C が狭くなる（C = 80 - 欄の桁数）。折り返す行の 1 行の字数は C-1（§2）
    foreach ($lines in 1, 120) {
        $gut = [Math]::Max($lnMin, ([string]$lines).Length) + $lnAdd
        $per = $colsC - $gut - 1; $rows = @(); $left = 200
        while ($left -gt 0) { $take = [Math]::Min($per, $left); $rows += $take; $left -= $take }
        Add (New-IfaceRec -Family display -Id ("linenum:lines$lines") -Attrs @{ rowChars = ($rows -join ",") })
    }
    Add (New-IfaceRec -Family display -Id "table:example" -Attrs @{ screen = (($screenLines | ForEach-Object { $_.TrimEnd() }) -join "`n") })
    # §11 罫線: 各字の形の表（11.1）と、太線・二重線の倍率（§11 の文）。win は src\boundary\BoxDrawing.cpp の表と定数を静的に読む
    $boxRecs = Get-DBoxSpec $spec
    foreach ($r in $boxRecs) { Add $r }
    foreach ($r in (Get-DBoxRasterSpec $spec)) { Add $r }
    foreach ($r in (Get-DBoxReachSpec $boxRecs)) { Add $r }
    foreach ($m in $tcSpec.bad) { Add (New-IfaceRec -Family "_unextracted:display" -Id $m -Attrs @{}) }
    foreach ($c in $tcSpec.cases) { Add (New-IfaceRec -Family display -Id ("tablecase:" + $c.id) -Attrs @{ screen = ($c.screen -join "`n") }) }
    return $out.ToArray()
}

# ---------- 実機 ----------
$reg = Get-WinRegistry $Ctx
foreach ($it in $items) {
    $a = @{}
    if ($it.attrs.kind -eq "option") {
        $o = @($reg.options | Where-Object { $_.name -eq $it.name })
        if ($o.Count -gt 0) { $a.kind = "option"; $a.type = $o[0].type; $a.scope = $o[0].scope; $a.group = [string]$o[0].group; $a.default = (ConvertTo-Canon $o[0].default) }
    } elseif ($it.attrs.kind -eq "command") {
        $c = @($reg.commands | Where-Object { $_.name -eq $it.name })
        if ($c.Count -gt 0) {
            $a.kind = "command"
            $keys = @($reg.keymaps.global | Where-Object { $_.command -eq $it.name } | ForEach-Object { $_.key })
            $a.key = if ($keys.Count -gt 0) { $keys[0] } else { "" }
        }
    } elseif ($it.attrs.kind -eq "face") {
        $f = @($reg.faces | Where-Object { $_.name -eq $it.name })
        if ($f.Count -gt 0) { $a.kind = "face"; $s = @(); if ($f[0].style.bold) { $s += "bold" }; if ($f[0].style.italic) { $s += "italic" }; $a.style = ($s -join "+") }
    }
    if ($it.attrs.kind -ne "grammar-key" -and $a.Count -gt 0) { Add (New-IfaceRec -Family display -Id ("item:" + $it.name) -Attrs $a) }
}
foreach ($r in (Get-DisplayGroupOptionRecs $reg)) { Add $r }   # 実機の登録簿の display 群（実装だけにある項目もここで出る）

# 台本を組む
$s = New-Object System.Text.StringBuilder
function L([string]$x) { [void]$s.AppendLine($x) }
function EraseBuf() { L (New-DJsEval 'nem.call("erase-buffer")') }
L $script:DReady
L "key C-x"; L "key <"; L "dump cells echo-scroll-wrapped"
L ("commit " + ("a" * 200)); L "dump cells wrap-ascii200"; EraseBuf
L ("commit " + ("あ" * 100)); L "dump cells wrap-wide100"; EraseBuf
$chunk = 0
$probe = @()   # @{ id; text }
foreach ($c in $cps) { $probe += @{ id = ("width:U+{0:X4}" -f $c); text = ([char]::ConvertFromUtf32($c) + "b") } }
$probe += @{ id = "width:grapheme:U+2764U+FE0F"; text = ($wideProbe + "b") }
$probe += @{ id = "width:ascii:a"; text = "ab" }
$probe += @{ id = "width:tab:col0"; text = "`tb" }
$probe += @{ id = "width:tab:col3"; text = "abc`td" }
$chunks = @(); for ($i = 0; $i -lt $probe.Count; $i += 14) { $chunks += , @($probe[$i..([Math]::Min($i + 13, $probe.Count - 1))]) }
foreach ($ch in $chunks) {
    $chunk++
    foreach ($p in $ch) { L ("commit " + $p.text); L "key RET" }
    L "dump cells width$chunk"; EraseBuf
}
# 横スクロール（truncate-lines を入れる → 行末にポイント）
L "key C-x"; L "key x"; L "key t"; L "dump echo-toggle-on"
foreach ($len in 100, 79, 70) { L ("commit " + ("a" * $len)); L "dump cells hscroll$len"; EraseBuf }
L "key C-x"; L "key x"; L "key t"; L "dump echo-toggle-off"
# 行番号（display-line-numbers-mode。1 行のバッファと 120 行のバッファで 200 字の行の折り返しの字数を見る）
L "key M-x"; L "type display-line-numbers-mode"; L "key RET"
L ("commit " + ("a" * 200)); L "dump cells ln1"; EraseBuf
L (New-DJsEval 'nem.setBufferText("*scratch*", ("x" + String.fromCharCode(10)).repeat(119) + "a".repeat(200)); nem.call("goto-char", {position: 99999})'); L "dump cells ln120"; EraseBuf
L "key M-x"; L "type display-line-numbers-mode"; L "key RET"
# 表（fundamental で入れてから markdown-mode）
foreach ($i in 0..($bufferLines.Count - 1)) { L ("commit " + $bufferLines[$i]); if ($i -lt $bufferLines.Count - 1) { L "key RET" } }
L "key M-x"; L "type markdown-mode"; L "key RET"; L "dump cells table"
$ds = Invoke-DDrive $Ctx "display" $s.ToString()

# --- 桁数
$rowsOf = @{}
function Rows([string]$tag) { $res = @(); if ($ds.Contains($tag)) { foreach ($rw in (Get-DRows $ds[$tag])) { $res += , (ConvertFrom-DRow $rw) } }; , $res }
$k = 0
foreach ($ch in $chunks) {
    $k++
    $rows = Rows "width$k"
    for ($i = 0; $i -lt $ch.Count; $i++) {
        $p = $ch[$i]
        if ($i -ge $rows.Count) { continue }
        $x = $rows[$i].x
        $cols = "?"
        if ($p.id -eq "width:tab:col0") { if ($x.Count -ge 2) { $cols = [string]($x[1] - $x[0]) } }
        elseif ($p.id -eq "width:tab:col3") { if ($x.Count -ge 5) { $cols = [string]($x[4] - $x[3]) } }
        elseif ($x.Count -eq 3) { $cols = [string]($x[1] - $x[0]) }
        elseif ($p.id -eq "width:ascii:a" -and $x.Count -eq 3) { $cols = [string]($x[1] - $x[0]) }
        else { $cols = "書記素が " + ($x.Count - 1) + " 個" }
        Add (New-IfaceRec -Family display -Id $p.id -Attrs @{ cols = $cols })
    }
}
# --- 折り返し
foreach ($n in "ascii200", "wide100") {
    $rows = Rows ("wrap-" + $n)
    $counts = @(); foreach ($r in $rows) { if ($r.text.Length -gt 0 -or $r.x.Count -gt 1) { $counts += ($r.x.Count - 1) } }
    $counts = @($counts | Where-Object { $_ -gt 0 })
    Add (New-IfaceRec -Family display -Id ("wrap:" + $n) -Attrs @{ rowChars = ($counts -join ",") })
}
# --- 横スクロール
foreach ($len in 100, 79, 70) {
    $rows = Rows "hscroll$len"
    $H = 0; if ($rows.Count -gt 0) { $H = $rows[0].H }
    Add (New-IfaceRec -Family display -Id ("hscroll:eol$len") -Attrs @{ H = $H })
}
# --- 行番号の欄（本文の幅が欄の分だけ狭くなる。折り返す行の字数で見る）
foreach ($lines in 1, 120) {
    $rows = Rows "ln$lines"
    $counts = @(); foreach ($r in $rows) { if ($r.text -match '^a+\\?$' -and $r.x.Count -gt 1) { $counts += ($r.x.Count - 1) } }
    Add (New-IfaceRec -Family display -Id ("linenum:lines$lines") -Attrs @{ rowChars = ($counts -join ",") })
}
# --- エコー（観測した文だけを返す。無い文は win に無い＝差）
$seen = @{
    "Truncate long lines enabled"  = (Get-DEcho $ds["echo-toggle-on"])
    "Truncate long lines disabled" = (Get-DEcho $ds["echo-toggle-off"])
}
$wrapMsg = Get-DEcho $ds["echo-scroll-wrapped"]
foreach ($e in $echoes) {
    $obs = if ($seen.ContainsKey($e)) { $seen[$e] } else { $wrapMsg }
    if ($obs -eq $e) { Add (New-IfaceRec -Family display -Id ("echo:" + $e) -Attrs @{ shown = "true" }) }
}
# --- 表の例: 桁の置き方から画面を組み直す（字は自分の桁に置く。空けた桁は空白、区切りの行の fill は -）
$tab = Rows "table"
$screen = @()
foreach ($r in $tab) {
    if ($r.x.Count -lt 1) { continue }
    $elems = @(); $en = [System.Globalization.StringInfo]::GetTextElementEnumerator($r.text); while ($en.MoveNext()) { $elems += [string]$en.Current }
    $width = ($r.x[$r.x.Count - 1]); foreach ($f in $r.fills) { $width = [Math]::Max($width, $f[1]) }
    $cells = New-Object 'object[]' ($width + 2); for ($i = 0; $i -lt $cells.Length; $i++) { $cells[$i] = " " }
    for ($i = 0; $i -lt $elems.Count -and $i -lt $r.x.Count; $i++) {
        $w = Get-DWidth $elems[$i] $ranges $emojiPres
        $cells[$r.x[$i]] = $elems[$i]; for ($q = 1; $q -lt $w; $q++) { if ($r.x[$i] + $q -lt $cells.Length) { $cells[$r.x[$i] + $q] = $null } }
    }
    foreach ($f in $r.fills) { for ($q = $f[0]; $q -lt $f[1]; $q++) { $cells[$q] = "-" } }
    $screen += (($cells | Where-Object { $null -ne $_ }) -join "").TrimEnd()
}
Add (New-IfaceRec -Family display -Id "table:example" -Attrs @{ screen = ($screen -join "`n") })
# alignTables の実効（同梱の markdown-mode で表が揃ったか）は table:example の画面が示す。grammar-key の行は kind だけを実機の表の画面で確かめる
$aligned = (@($tab | Where-Object { $_.fills.Count -gt 0 }).Count -gt 0)
foreach ($it in $items) { if ($it.attrs.kind -eq "grammar-key") { Add (New-IfaceRec -Family display -Id ("item:" + $it.name) -Attrs @{ kind = "grammar-key"; aligned = [string]$aligned.ToString().ToLower() }) } }
foreach ($r in (Get-DBoxWin $Ctx)) { Add $r }
# 罫線の線の位置: 実機の矩形から。格子は仕様の表にある字だけ返す
$rasterIds = @{}; foreach ($r in (Get-DBoxRasterSpec $spec)) { if ($r.family -eq "display") { $rasterIds[$r.id.Substring(11)] = $true } }
foreach ($l in ((Get-DBoxGeomObs $Ctx) -split "\r?\n")) {
    if ($l -notmatch "^(U\+[0-9A-F]{4}) reach=(\S+) raster=(\S+)$") { continue }
    Add (New-IfaceRec -Family display -Id ("box:reach:" + $Matches[1]) -Attrs @{ reach = $Matches[2] })
    if ($rasterIds.ContainsKey($Matches[1])) { Add (New-IfaceRec -Family display -Id ("box:raster:" + $Matches[1]) -Attrs @{ raster = $Matches[3] }) }
}
foreach ($r in (Get-DTableCasesWin $Ctx $tcSpec.cases $ranges $emojiPres)) { Add $r }
$out.ToArray()
