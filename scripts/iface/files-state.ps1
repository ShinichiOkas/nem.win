# 抽出器: files-state（files-state.md の全節: 状態の置き場・ファイルの形・読み込みの順・起動の知らせ・文字コード・開く口・インストール）
#   仕様の側: docs\spec\files-state.md の「全節・全表・全コードブロック・全行」から機械で取る（手で書き写さない）。
#     構造のある物（§1.2 の表・§1.3 の順と built-in の一覧と知らせの雛形・JSON の例の形・履歴の名前と定数・§3.6 の表・§3.5 のフック・環境変数・文言）は専用のレコード。
#     そのほかの行（箇条・段落・表の行）は全部 rule レコード（ID = rule:§節#通し番号 か rule:§節:row:先頭の列、digest = その行の SHA1 の先頭 8 桁）。
#     コードブロックは形を取れた物だけ。取れない物は _unextracted。
#   win の側: 隔離した NEM_HOME で nem --drive を起動して実際の書き出し・読み込み・順序・文言を測る（files-state-probes.ps1）。
#     rule は「検証した行の digest」を返す。検証が無い行は missing（エラー）、検証が通らない行は digest の欄に「不合格: 理由」。
#     検証の後で仕様の行が変わると digest が合わなくなり、検証し直すまでエラーになる。
#   -Static のときは実機の写し（out\iface\win-files-state.json。実行ファイルの印が合うときだけ）。
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_drive.ps1")
. (Join-Path $PSScriptRoot "_spec.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
$fsMd = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")
$lines = $fsMd -split "\r?\n"
$script:Sha = [System.Security.Cryptography.SHA1]::Create()
function Get-Digest([string]$s) { -join ($script:Sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($s))[0..3] | ForEach-Object { $_.ToString("x2") }) }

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
# custom.json の形（§1.4）: 「@faces」の値は顔の名前 → {fg・bg・bold・italic・underline・strike} で、色は整数 0〜255・小文字の "#rrggbb"・"@名前"、真偽の鍵は真のときだけ。そのほかの鍵は何でもよい JSON
function Get-CustomShape($j) {
    $ok = $true
    foreach ($p in $j.PSObject.Properties) {
        if ($p.Name -ne "@faces") { continue }
        foreach ($f in $p.Value.PSObject.Properties) {
            foreach ($k in $f.Value.PSObject.Properties) {
                if ($k.Name -notin @("fg", "bg", "bold", "italic", "underline", "strike")) { $ok = $false }
                elseif ($k.Name -in @("bold", "italic", "underline", "strike")) { if ($k.Value -ne $true) { $ok = $false } }
                else { $c = $k.Value; if (-not (($c -is [int] -or $c -is [long]) -and $c -ge 0 -and $c -le 255) -and -not ($c -is [string] -and ($c -cmatch '^#[0-9a-f]{6}$' -or $c -match '^@.+'))) { $ok = $false } }
            }
        }
    }
    @{ valid = ([string]$ok).ToLower() }
}
# ---- 仕様の構造（行・表・コードブロック）
function Get-FsStructure {
    $sec = ""; $started = $false; $fence = $false; $fenceLang = ""; $fenceBuf = New-Object System.Text.StringBuilder; $fenceStart = 0
    $blocks = New-Object System.Collections.ArrayList; $tables = New-Object System.Collections.ArrayList; $prose = New-Object System.Collections.ArrayList
    $cnt = @{}; $tab = $null
    for ($i = 0; $i -lt $lines.Count; $i++) {
        $l = $lines[$i]
        if ($l -match '^```(\w*)\s*$') {
            if (-not $fence) { $fence = $true; $fenceLang = $Matches[1]; [void]$fenceBuf.Clear(); $fenceStart = $i + 1 }
            else { $fence = $false; if ($started -and $sec -ne "x") { [void]$blocks.Add(@{ sec = $sec; lang = $fenceLang; body = $fenceBuf.ToString(); line = $fenceStart }) } }
            continue
        }
        if ($fence) { [void]$fenceBuf.AppendLine($l); continue }
        if ($l -match '^#{1,6}\s+(.*)$') {
            $h = $Matches[1]
            if ($h -match '^(\d+(?:\.\d+)*)[\.\s]') { $sec = $Matches[1]; $started = $true } elseif ($h -match '気になる点') { $sec = "x" }
            $tab = $null; continue
        }
        if (-not $started -or $sec -eq "x") { continue }
        if ($l -match '^\s*\|') {
            if ($l -match '^\s*\|\s*:?-{2,}') { continue }
            $cells = Split-MdRow $l
            if ($null -eq $tab) { $tab = @{ sec = $sec; header = $cells; rows = (New-Object System.Collections.ArrayList); line = $i + 1 }; [void]$tables.Add($tab) }
            else { [void]$tab.rows.Add(@{ cells = $cells; text = $l }) }
            continue
        }
        $tab = $null
        if ($l -match '^\s*$' -or $l -match '^---' -or $l -match '^（[^）]{0,30}）$') { continue }
        $cnt[$sec] = 1 + [int]$cnt[$sec]
        [void]$prose.Add(@{ sec = $sec; k = $cnt[$sec]; text = $l; line = $i + 1 })
    }
    @{ blocks = $blocks; tables = $tables; prose = $prose }
}

if ($Party -eq "spec") {
    $st = Get-FsStructure
    # 1. §1.2 の表（ファイルの一覧）
    $n = 0
    foreach ($t in $st.tables) {
        if ($t.sec -ne "1.2") { continue }
        foreach ($row in $t.rows) {
            $cells = $row.cells
            if ($cells.Count -lt 5 -or $cells[0] -notmatch '^`([^`]+)`') { Add (New-IfaceRec -Family "_unextracted:files-state" -Id $row.text); continue }
            $name = $Matches[1]
            $kind = if ($cells[3] -match "JSON") { "json" } elseif ($cells[3] -match "JavaScript") { "js" } elseif ($cells[3] -match "通信路") { "socket" } else { "?" + $cells[3] }
            $a = @{ kind = $kind }
            if ($kind -eq "json") { $a.bom = $(if ($fsMd -match "JSON のファイルはすべて \*\*UTF-8・BOM なし\*\*") { "false" } else { "?" }) }
            $w = @([regex]::Matches(($cells[1] -replace '（[^）]*）', ""), '`([a-z][a-z0-9-]+)`') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
            if ($w.Count -gt 0) { $a.writers = ($w -join ",") }
            Add (New-IfaceRec -Family files-state -Id "file:$name" -Attrs $a); $n++
            Add (New-IfaceRec -Family files-state -Id "rule:§1.2:row:$name" -Attrs @{ digest = (Get-Digest $row.text) })
        }
    }
    if ($n -eq 0) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "files-state.md §1.2 の表") }
    # 2. コードブロック: 形を取れた物だけ。取れない物は未抽出
    foreach ($b in $st.blocks) {
        $sec = $b.sec; $body = $b.body
        if ($b.lang -eq "json" -and $sec -eq "1.4") {
            $s = Get-CustomShape (ConvertFrom-Json $body); Add (New-IfaceRec -Family files-state -Id "shape:custom.json" -Attrs $s)
        } elseif ($b.lang -eq "json" -and $sec -in @("1.5", "1.6", "1.7")) {
            $f = @{ "1.5" = "macros.json"; "1.6" = "compile-commands.json"; "1.7" = "history.json" }[$sec]
            Add (New-IfaceRec -Family files-state -Id "shape:$f" -Attrs @{ shape = (Get-Shape (ConvertFrom-Json $body) $true) })
        } elseif ($b.lang -eq "json" -and $sec -eq "3.6") {
            $j = ConvertFrom-Json $body
            Add (New-IfaceRec -Family files-state -Id "shape:describe-coding-system" -Attrs @{ keys = ((@($j.PSObject.Properties | ForEach-Object { $_.Name + ":" + (Get-Shape $_.Value $false) }) | Sort-Object) -join ",") })
        } elseif ($sec -eq "4.1" -and $body -match 'OpenRequest\s*\{\s*([^}]*)\}') {
            $ks = @($Matches[1] -split "," | ForEach-Object { ($_ -split ":")[0].Trim() } | Sort-Object)
            Add (New-IfaceRec -Family files-state -Id "shape:OpenRequest" -Attrs @{ keys = ($ks -join ",") })
        } elseif ($sec -eq "4.2" -and $body -match '^\s*nem\s') {
            Add (New-IfaceRec -Family files-state -Id "cli:nem-usage" -Attrs @{ form = ($body.Trim() -replace "\s+", " ") })
        } elseif ($sec -eq "4.3" -and $body -match '^nemac://open\?path=<[^>]+>&line=<[^>]+>&column=<[^>]+>') {
            Add (New-IfaceRec -Family files-state -Id "url:form" -Attrs @{ form = ($body.Trim()) })
        } elseif ($sec -eq "5.1" -and $body -match '^\s*install\s') {
            $ps = @([regex]::Matches($body, '-(\w+)\s+<') | ForEach-Object { $_.Groups[1].Value } | Sort-Object)
            Add (New-IfaceRec -Family files-state -Id "install:params" -Attrs @{ params = ($ps -join ",") })
        } else {
            Add (New-IfaceRec -Family "_unextracted:files-state" -Id ("§" + $sec + " のコードブロック（行 " + $b.line + "）: " + ($body.Trim() -split "\r?\n")[0]))
        }
    }
    # 3. §1.3 の読み込みの順（番号つきの項）・built-in の一覧・起動の知らせの雛形
    $order = New-Object System.Collections.ArrayList
    $msgs = New-Object System.Collections.ArrayList
    $sec13 = @($st.prose | Where-Object { $_.sec -eq "1.3" })
    $inMsg = $false
    foreach ($p in $sec13) {
        if ($p.text -match '^\s*(\d+)\.\s+(.*)$') {
            if ($inMsg) { [void]$msgs.Add(@{ n = [int]$Matches[1]; text = $Matches[2] }) } else { [void]$order.Add(@{ n = [int]$Matches[1]; text = $Matches[2] }) }
        } elseif ($p.text -match '2〜5 で起きた知らせ') { $inMsg = $true }
    }
    foreach ($o in $order) { Add (New-IfaceRec -Family files-state -Id ("load-step:" + $o.n) -Attrs @{ files = ((@([regex]::Matches($o.text, '`([^`]+)`') | ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -match '\.json$|^init\.js$|^nem\.sock$' }) | Sort-Object -Unique) -join ",") }) }
    for ($i = 0; $i -lt $order.Count - 1; $i++) { Add (New-IfaceRec -Family files-state -Id ("order:" + $order[$i].n + "-before-" + $order[$i + 1].n) -Attrs @{ holds = "true" }) }
    if ($order.Count -ne 8) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "§1.3 の読み込みの順が 8 項でない: $($order.Count)") }
    $b4 = @($order | Where-Object { $_.n -eq 4 })[0]
    $bi = @([regex]::Matches($b4.text, '`([a-z0-9-]+\.js)`') | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique)
    for ($i = 0; $i -lt $bi.Count; $i++) { Add (New-IfaceRec -Family files-state -Id ("builtin:" + ($bi[$i] -replace '\.js$', '')) -Attrs @{ index = [string]$i }) }
    if ($bi.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "§1.3 step 4 の built-in の一覧") }
    foreach ($m in $msgs) {
        $tpl = if ($m.text -match '^`([^`]+)`') { $Matches[1] } else { "" }
        if (-not $tpl) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id ("§1.3 の知らせの雛形: " + $m.text)); continue }
        Add (New-IfaceRec -Family files-state -Id ("startup-msg:" + $m.n) -Attrs @{ template = $tpl; matched = "true" })
    }
    if ($msgs.Count -ne 5) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "§1.3 の知らせの雛形が 5 つでない: $($msgs.Count)") }
    # 4. §1.7 の履歴の名前と定数・§1.5 の count
    $h7 = @($st.prose | Where-Object { $_.sec -eq "1.7" })
    $names = @($h7 | Where-Object { $_.text -match '^- 履歴の名前:' } | ForEach-Object { [regex]::Matches($_.text, '`([a-z-]+)`') | ForEach-Object { $_.Groups[1].Value } })
    foreach ($nm in $names) { Add (New-IfaceRec -Family files-state -Id "history-name:$nm" -Attrs @{ known = "true" }) }
    if ($names.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "§1.7 の履歴の名前") }
    $mx = @($h7 | Where-Object { $_.text -match '最大 \*\*(\d+)\*\* 件' })
    if ($mx.Count -gt 0) { Add (New-IfaceRec -Family files-state -Id "const:history-max" -Attrs @{ value = ([regex]::Match($mx[0].text, '最大 \*\*(\d+)\*\* 件').Groups[1].Value) }) } else { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "§1.7 の件数の上限") }
    $c5 = @($st.prose | Where-Object { $_.sec -eq "1.5" -and $_.text -match '`count`' })
    if ($c5.Count -gt 0 -and $c5[0].text -match '`count`（integer、既定 (\d+)。.*最大 (\d+) 回') { Add (New-IfaceRec -Family files-state -Id "const:macro-count" -Attrs @{ default = $Matches[1]; max = $Matches[2] }) } else { Add (New-IfaceRec -Family "_unextracted:files-state" -Id "§1.5 の count の既定と上限") }
    # 5. §3.6 の表（引数と受ける値）・§3.5 のフックの表・そのほかの表
    foreach ($t in $st.tables) {
        if ($t.sec -eq "3.6") {
            foreach ($row in $t.rows) {
                $arg = ($row.cells[0] -replace '`', '')
                $vals = $row.cells[1]
                if ($arg -notin @("coding", "eol")) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id $row.text); continue }
                $pre = if ($vals -match '別名') { $vals.Substring(0, $vals.IndexOf('別名')) } else { $vals }
                foreach ($m in [regex]::Matches(($pre -replace '末尾に.*', ''), '`([a-z0-9_-]+)`')) { Add (New-IfaceRec -Family files-state -Id "accept:${arg}:$($m.Groups[1].Value)" -Attrs @{ ok = "true" }) }
                if ($vals -match '別名\s+((?:`[^`]+`[・、]?)+)\s*は\s*`([a-z0-9-]+)`') {
                    $tgt = $Matches[2]
                    foreach ($m in [regex]::Matches($Matches[1], '`([^`]+)`')) { Add (New-IfaceRec -Family files-state -Id "alias:${arg}:$($m.Groups[1].Value)" -Attrs @{ target = $tgt }) }
                }
                foreach ($m in [regex]::Matches($vals, '`([a-z0-9_-]+)`＝(\w+)')) { Add (New-IfaceRec -Family files-state -Id "alias:${arg}:$($m.Groups[1].Value)" -Attrs @{ target = $m.Groups[2].Value }) }
                if ($vals -match '末尾に\s*((?:`-[a-z]+`[・、]?)+)\s*を付けてよい') { foreach ($m in [regex]::Matches($Matches[1], '`(-[a-z]+)`')) { Add (New-IfaceRec -Family files-state -Id "suffix:${arg}:$($m.Groups[1].Value)" -Attrs @{ ok = "true" }) } }
                Add (New-IfaceRec -Family files-state -Id "rule:§3.6:row:$arg" -Attrs @{ digest = (Get-Digest $row.text) })
            }
        } elseif ($t.sec -eq "3.5") {
            foreach ($row in $t.rows) {
                if ($row.cells[0] -notmatch '^`([a-z-]+-hook)`') { Add (New-IfaceRec -Family "_unextracted:files-state" -Id $row.text); continue }
                $hk = $Matches[1]
                Add (New-IfaceRec -Family files-state -Id ("hook:" + $hk) -Attrs @{ registered = "true" })
                Add (New-IfaceRec -Family files-state -Id ("rule:§3.5:row:" + $hk) -Attrs @{ digest = (Get-Digest $row.text) })
            }
        } elseif ($t.sec -in @("1.9", "4.3", "5.1")) {
            foreach ($row in $t.rows) {
                $key = ($row.cells[0] -replace '[`\*]', '')
                Add (New-IfaceRec -Family files-state -Id ("rule:§" + $t.sec + ":row:" + $key) -Attrs @{ digest = (Get-Digest $row.text) })
            }
        } elseif ($t.sec -ne "1.2") { foreach ($row in $t.rows) { Add (New-IfaceRec -Family "_unextracted:files-state" -Id ("§" + $t.sec + " の表の行: " + $row.text)) } }
    }
    # 6. 全部の行（箇条・段落）を rule に。digest はその行の SHA1 の先頭 8 桁
    foreach ($p in $st.prose) { Add (New-IfaceRec -Family files-state -Id ("rule:§" + $p.sec + "#" + $p.k) -Attrs @{ digest = (Get-Digest $p.text) }) }
    # 7. 環境変数の名前・文言
    $envs = @{}
    foreach ($m in [regex]::Matches($fsMd, '`([A-Z][A-Z0-9]*_[A-Z0-9_]+)`')) { $envs[$m.Groups[1].Value] = $true }
    foreach ($e in ($envs.Keys | Sort-Object)) { Add (New-IfaceRec -Family files-state -Id "env:$e" -Attrs @{ inSource = "true" }) }
    foreach ($m in (Get-SpecMessages $fsMd)) { Add (New-IfaceRec -Family files-state -Id ("msg:" + $m) -Attrs @{ inSource = "true" }) }
    return $out.ToArray()
}

# ---- win
. (Join-Path $PSScriptRoot "files-state-probes.ps1")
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
$probeRecs = @(Invoke-FsProbes $Ctx $fsMd)
Save-WinCache $Ctx "files-state" $probeRecs
@($probeRecs) + @(Get-SourceRecs)
