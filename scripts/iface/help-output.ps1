# 抽出器: help-output（docs\spec\features.md §15 ヘルプ・§22 版の表記と version。commands.md §11.4 describe-command の書式）。
#   仕様の側 = §15 のキー表（<f1> のキー → コマンド）・各項の文言の雛形（`<キー> runs the command <名前>` など）・describe-option の 1 行目の形・§22 の版の表記の形と状態 1〜4 の文・describe-command の文の骨組み（§11.4 の例）。
#   実機の側 = nem --drive（窓なし）で <f1> のキー・M-x・M-: を流し、エコー・*Help* の行を観測して同じ雛形に直す。キー表は実機の登録簿（keymaps.global）。
#   種類: help-output。ID: key:<キー列>（command）・msg:<雛形>・help:describe-option.head・version:format・version:state<n>・help:describe-command.skeleton
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
. (Join-Path $PSScriptRoot "_dfam.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }

# ---------- 仕様 ----------
$feat = Get-DSpecLines $Ctx "features.md"
$cmdspec = Get-DSpecLines $Ctx "commands.md"
$sec15 = Get-DSection $feat "^15\."
$keys = [ordered]@{}
foreach ($t in (Get-DTables $sec15)) {
    if ($t.head[0] -ne "キー" -or $t.head[1] -ne "コマンド") { continue }
    foreach ($row in $t.rows) {
        $cmd = ($row[1] -replace '`', '').Trim()
        foreach ($k in (Get-DSpans $row[0])) { $keys[$k.Trim()] = $cmd }
    }
}
if ($keys.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:help-output" -Id "§15 のキー表（キー|コマンド）が取れない" -Attrs @{}) }
# 文言の雛形（エコー「…」）
$msgTemplates = @()
foreach ($l in $sec15) {
    foreach ($m in [regex]::Matches($l, '(?:エコー|結果:\s*エコー)「`([^`]+)`」|「`([^`]+)`」(?:か|\s*$)')) {
        $v = if ($m.Groups[1].Success) { $m.Groups[1].Value } else { $m.Groups[2].Value }
        if ($v -match "<") { $msgTemplates += $v }
    }
    foreach ($m in [regex]::Matches($l, '誤り「`([^`]+)`」')) { $msgTemplates += $m.Groups[1].Value }
}
$msgTemplates = @($msgTemplates | Select-Object -Unique)
# describe-option の 1 行目の形
$optHead = ""
foreach ($l in $sec15) { if ($l -match "^- ``describe-option``") { foreach ($sp in (Get-DSpans $l)) { if ($sp -match "^<名前>\s+\(") { $optHead = $sp } } } }
if ($optHead -eq "") { Add (New-IfaceRec -Family "_unextracted:help-output" -Id "§15 describe-option の 1 行目の形が取れない" -Attrs @{}) }
# §22 版の表記
$sec22 = Get-DSection $feat "^22\."
$verFormat = ""; $states = @()
foreach ($l in $sec22) {
    if ($l -match "^\*\*版の表記\*\*") { $sp = @(Get-DSpans $l); if ($sp.Count -gt 0) { $verFormat = $sp[0] } }
    if ($l -match '^\d\. .*?: `([^`]+)`') { $states += $Matches[1] }
}
if ($verFormat -eq "") { Add (New-IfaceRec -Family "_unextracted:help-output" -Id "§22 の版の表記の形が取れない" -Attrs @{}) }
if ($states.Count -ne 4) { Add (New-IfaceRec -Family "_unextracted:help-output" -Id "§22 の状態 1〜4 の文が 4 つ取れない（$($states.Count)）" -Attrs @{}) }
# describe-command の文の骨組み（commands.md §11.4 の例の段落）
$sec114 = Get-DSection $cmdspec "^11\.4"
$fn = Get-DFences $sec114
$exLines = @(); foreach ($f in $fn) { if ($f.lines.Count -gt 0 -and $f.lines[0] -match "^\s*forward-char\s*$") { $ind = 99; foreach ($x in $f.lines) { if ($x.Trim() -ne "") { $ind = [Math]::Min($ind, $x.Length - $x.TrimStart().Length) } }; $exLines = @($f.lines | ForEach-Object { if ($_.Length -ge $ind) { $_.Substring($ind).TrimEnd() } else { "" } }) } }
if ($exLines.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:help-output" -Id "§11.4 の describe-command の例（forward-char）が取れない" -Attrs @{} ) }
# 骨組みへの正規化（仕様の例と実機の *Help* の両方に同じ関数を当てる）
function Get-Skeleton([string[]]$Lines) {
    $o = @(); $first = $true; $afterBlankDoc = 0
    foreach ($raw in $Lines) {
        $l = $raw.TrimEnd()
        if ($l -eq "") { $o += ""; continue }
        if ($first) { $o += "<名前>"; $first = $false; continue }
        if ($l -match "^キー: ") { $o += "キー: <キー>"; continue }
        if ($l -eq "引数:") { $o += "引数:"; continue }
        if ($l -match "^  \S+ \([^)]*\) — ") { $o += "  <引数> (<型>[, 省略可[ 既定 <値>]]) — <doc>"; continue }
        if ($l -match "^マクロに記録: (する|しない)$") { $o += "マクロに記録: する|しない"; continue }
        if ($l -eq "ツール定義:") { $o += "ツール定義:"; continue }
        if ($l.StartsWith("{")) { $o += "<schema>"; continue }
        $o += "<doc>"
    }
    ($o -join "`n").TrimEnd()
}
# バージョンの文: 版の表記を雛形にする
function ConvertTo-VerTemplate([string]$s) {
    $t = [regex]::Replace($s, "nem \d+\.\d+\.\d+ \([^,]+, \d{4}-\d\d-\d\d \d\d:\d\d\)", "nem <大版>.<小版>.<修正番号> (<commit>, <ビルドの日時>)")
    $t
}
$verSpecTemplate = $verFormat -replace "<ビルドの日時（分まで）>", "<ビルドの日時>"

if ($Party -eq "spec") {
    foreach ($k in $keys.Keys) { Add (New-IfaceRec -Family help-output -Id ("key:" + $k) -Attrs @{ command = $keys[$k] }) }
    foreach ($m in $msgTemplates) { Add (New-IfaceRec -Family help-output -Id ("msg:" + $m) -Attrs @{ shown = "true" }) }
    if ($optHead) { Add (New-IfaceRec -Family help-output -Id "help:describe-option.head" -Attrs @{ template = $optHead }) }
    Add (New-IfaceRec -Family help-output -Id "version:format" -Attrs @{ template = $verSpecTemplate })
    for ($i = 0; $i -lt $states.Count; $i++) { Add (New-IfaceRec -Family help-output -Id ("version:state" + ($i + 1)) -Attrs @{ template = $states[$i] }) }
    if ($exLines.Count -gt 0) { Add (New-IfaceRec -Family help-output -Id "help:describe-command.skeleton" -Attrs @{ lines = (Get-Skeleton $exLines) }) }
    return $out.ToArray()
}

# ---------- 実機 ----------
$reg = Get-WinRegistry $Ctx
foreach ($k in $keys.Keys) {
    $b = @($reg.keymaps.global | Where-Object { $_.key -eq $k })
    if ($b.Count -gt 0) { Add (New-IfaceRec -Family help-output -Id ("key:" + $k) -Attrs @{ command = $b[0].command }) }
}
$s = New-Object System.Text.StringBuilder
function L([string]$x) { [void]$s.AppendLine($x) }
L $script:DReady
L "key <f1>"; L "key c"; L "key C-f"; L "dump echo-briefly"
L "key <f1>"; L "key c"; L "key <f9>"; L "dump echo-undefined"
L "key M-x"; L "type where-is"; L "key RET"; L "type forward-char"; L "key RET"; L "dump echo-whereis"
L "key M-x"; L "type where-is"; L "key RET"; L "type exit-minibuffer"; L "key RET"; L "dump echo-whereis-none"
L "key M-:"; L 'type try{nem.call("where-is",{name:"zzz-no-such"})}catch(e){e.message}'; L "key RET"; L "dump echo-whereis-undef"
L "key <f1>"; L "key o"; L "type truncate-lines"; L "key RET"; L "key C-x"; L "key o"; L "key C-x"; L "key 1"; L "dump help-option"
L "key <f1>"; L "key x"; L "type forward-char"; L "key RET"; L "key C-x"; L "key o"; L "key C-x"; L "key 1"; L "dump help-command"
L "key M-:"; L 'type nem.call("version")'; L "key RET"; L "dump version"
$ds = Invoke-DDrive $Ctx "help-output" $s.ToString()
function Get-ObsEcho([string]$tag) { if ($ds.Contains($tag)) { Get-DEcho $ds[$tag] } else { "" } }
function Match-Template([string]$Template, [string]$Text) {
    $re = "^" + [regex]::Escape($Template) -replace "<[^>]+>", "(.+)"
    $re = ([regex]::Escape($Template) -replace "<[^>]+>", "(.+)")   # <> は Escape されない
    $Text -match ("^" + $re + "$")
}
$probes = @(
    @{ t = "<キー> runs the command <名前>"; tag = "echo-briefly" }
    @{ t = "<キー> is undefined"; tag = "echo-undefined" }
    @{ t = "<名前> is on <キー>"; tag = "echo-whereis" }
    @{ t = "<名前> is not on any key"; tag = "echo-whereis-none" }
    @{ t = "<名前> は定義されていません"; tag = "echo-whereis-undef" }
)
foreach ($p in $probes) { if ($msgTemplates -contains $p.t -and (Match-Template $p.t (Get-ObsEcho $p.tag))) { Add (New-IfaceRec -Family help-output -Id ("msg:" + $p.t) -Attrs @{ shown = "true" }) } }
# *Help* の窓の行（モードラインに *Help* を持つ窓）
function Get-HelpRows([string]$tag) {
    if (-not $ds.Contains($tag)) { return @() }
    $grp = @(); $found = @()
    foreach ($l in $ds[$tag]) {
        if ($l -like "| *") { $grp += $l.Substring(2) }
        elseif ($l -like "= *") { if ($l -match "\*Help\*") { $found = $grp }; $grp = @() }
    }
    # 折り返した行（行末の \）は続きの表示行とつなぎ、桁の注記（    <cursor …>）を除く
    $res = @(); $acc = ""
    foreach ($raw in $found) {
        $wrapped = $raw.EndsWith("\")
        $i = $raw.IndexOf("    <"); $x = $raw; if ($i -ge 0) { $x = $raw.Substring(0, $i) } elseif ($wrapped) { $x = $raw.Substring(0, $raw.Length - 1) }
        if ($wrapped -and $i -ge 0) { }
        $acc += $x
        if (-not $wrapped) { $res += $acc; $acc = "" }
    }
    if ($acc -ne "") { $res += $acc }
    , $res
}
$ho = Get-HelpRows "help-option"
if ($ho.Count -gt 0 -and $ho[0] -match "^(\S+)  \((\w+)・(全体|バッファごと)・(\w+)\)\s*$") { Add (New-IfaceRec -Family help-output -Id "help:describe-option.head" -Attrs @{ template = "<名前>  (<型>・<全体|バッファごと>・<群>)" }) }
$hc = Get-HelpRows "help-command"
if ($hc.Count -gt 0) { Add (New-IfaceRec -Family help-output -Id "help:describe-command.skeleton" -Attrs @{ lines = (Get-Skeleton $hc) }) }
# version
$v = Get-ObsEcho "version"
if ($v -match "^nem \d+\.\d+\.\d+ \([^,]+, \d{4}-\d\d-\d\d \d\d:\d\d\)") { Add (New-IfaceRec -Family help-output -Id "version:format" -Attrs @{ template = (ConvertTo-VerTemplate ($Matches[0])) }) }
# 状態 1（同じ版）: 動いている版と置かれた版が同じ。<版>・<場所> を雛形に戻す
if ($v -match "^nem (\d+\.\d+\.\d+ \([^,]+, \d{4}-\d\d-\d\d \d\d:\d\d\)) 置かれた版と同じ (.+)$") { Add (New-IfaceRec -Family help-output -Id "version:state1" -Attrs @{ template = "nem <版> 置かれた版と同じ <場所>" }) }
$out.ToArray()
