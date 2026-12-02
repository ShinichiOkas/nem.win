# 抽出器: minibuffer（docs\spec\concepts.md §9 ミニバッファ）。
#   仕様の側 = §9.2 の補完の表（SPC で補完するか・一致を要るか・履歴の名前）・§9.1〜§9.3 の ` [..]` の通知と誤り・エコーの文言・履歴の名前の一覧と上限・*Completions* の見出し。
#   実機の側 = nem --drive（窓なし）でミニバッファを開いて打鍵し、mb:/echo:/窓の行から観測する。履歴の名前の一覧と上限はソース（src\）の静的抽出。
#   種類: minibuffer。ID: table:<表>:<spc|require|history>・notice:<文>・history:name:<名前>・history:limit・completions:header
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
. (Join-Path $PSScriptRoot "_dfam.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }

# ---------- 仕様 ----------
$spec = Get-DSpecLines $Ctx "concepts.md"
$sec9 = Get-DSection $spec "^9\. ミニバッファ"
$tables = @()          # @{ name; spc; require; history }
foreach ($t in (Get-DTables $sec9)) {
    if ($t.head[0] -ne "表") { continue }
    foreach ($row in $t.rows) {
        $name = ($row[0] -replace '`', '').Trim()
        $req = if ($row[3] -match "^する") { "true" } elseif ($row[3] -match "^しない") { "false" } else { "caller" }
        $tables += @{ name = $name; spc = $(if ($row[2] -match "^する") { "true" } else { "false" }); require = $req; history = ($row[4] -replace '`', '').Trim() }
    }
}
if ($tables.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id "§9.2 の補完の表（表|候補|…）が取れない" -Attrs @{}) }
$notices = [ordered]@{}   # 文 -> kind
$histNames = @(); $limit = ""; $complHeader = ""
foreach ($l in $sec9) {
    foreach ($sp in (Get-DSpans $l)) { if ($sp -match "^ \[.+\]$") { $notices[$sp] = "notice" } }
    foreach ($m in [regex]::Matches($l, '誤り `([^`]+)`')) { $notices[$m.Groups[1].Value] = "error" }
    foreach ($m in [regex]::Matches($l, 'エコー領域に `([^`]+)`')) { $notices[$m.Groups[1].Value] = "echo" }
    if ($l -match "履歴の名前:") { $histNames = @(Get-DSpans $l | Where-Object { $_ -match "^[a-z][a-z-]*$" }) }
    if ($l -match "上限は (\d+)") { $limit = $Matches[1] }
    foreach ($sp in (Get-DSpans $l)) { if ($sp -match "^<数> possible completions:$") { $complHeader = $sp } }
}
if ($histNames.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id "§9.3 の履歴の名前の一覧が取れない" -Attrs @{}) }
if ($limit -eq "") { Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id "§9.3 の履歴の上限が取れない" -Attrs @{}) }
if ($complHeader -eq "") { Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id "§9.2 の *Completions* の見出し（<数> possible completions:）が取れない" -Attrs @{}) }

if ($Party -eq "spec") {
    foreach ($t in $tables) {
        Add (New-IfaceRec -Family minibuffer -Id ("table:" + $t.name + ":spc") -Attrs @{ value = $t.spc })
        if ($t.require -ne "caller") { Add (New-IfaceRec -Family minibuffer -Id ("table:" + $t.name + ":require") -Attrs @{ value = $t.require }) }
        Add (New-IfaceRec -Family minibuffer -Id ("table:" + $t.name + ":history") -Attrs @{ value = $t.history })
    }
    foreach ($n in $notices.Keys) { Add (New-IfaceRec -Family minibuffer -Id ("notice:" + $n) -Attrs @{ kind = $notices[$n] }) }
    foreach ($n in $histNames) { Add (New-IfaceRec -Family minibuffer -Id ("history:name:" + $n) -Attrs @{}) }
    Add (New-IfaceRec -Family minibuffer -Id "history:limit" -Attrs @{ value = $limit })
    Add (New-IfaceRec -Family minibuffer -Id "completions:header" -Attrs @{ template = $complHeader })
    return $out.ToArray()
}

# ---------- 実機 ----------
# 静的抽出: 履歴の名前（history = L"…"）と上限（h.size() > N）
$names = @{}
foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $Ctx.Root "src") -Recurse -Include *.cpp,*.h -File)) {
    foreach ($m in [regex]::Matches((Read-Utf8 $f.FullName), 'history\s*=\s*L"([a-z][a-z-]*)"')) { $names[$m.Groups[1].Value] = $true }
}
$runSrc = Read-Utf8 (Join-Path $Ctx.Root "src\core\Run.cpp")
if ($runSrc -match "h\.size\(\)\s*>\s*(\d+)") { Add (New-IfaceRec -Family minibuffer -Id "history:limit" -Attrs @{ value = $Matches[1] }) }

$s = New-Object System.Text.StringBuilder
function L([string]$x) { [void]$s.AppendLine($x) }
$tags = @{}
function D([string]$tag) { L "dump $tag" }
L $script:DReady
# 通知（mb: の末尾）
L "key M-x"; L "type zzzq"; L "key TAB"; D "n-nomatch"; L "key C-g"; D "n-quit"
L "key M-x"; L "type toggle-trunc"; L "key TAB"; D "n-sole"; L "key C-g"
L "key M-x"; L "type find-file"; L "key TAB"; D "n-notunique"; L "key C-g"
L "key M-x"; L "type kill-"; L "key RET"; D "n-incomplete"; L "key C-g"
L "key M-x"; L "type kill-"; L "key TAB"; D "n-completions"; L "key C-g"
L "key M-x"; L "key M-x"; D "n-nested"; L "key C-g"
L "key M-x"; L "key M-p"; D "n-histbegin"; L "key M-n"; D "n-histend"; L "key C-g"
L "key M-x"; L "type llm-set-api-key"; L "key RET"; L "type anthropic"; L "key RET"; L "key M-p"; D "n-nohistory"; L "key C-g"; L "key C-g"
# 表ごとの SPC と一致を要るか
$openers = [ordered]@{
    "コマンド名（M-x・describe-command）" = @("key M-x")
    "設定項目の名前" = @("key <f1>", "key o")
    "バッファ名（C-x b）" = @("key C-x", "key b")
    "バッファ名（C-x k）" = @("key C-x", "key k")
    "ファイル名（C-x C-f ほか）" = @("key C-x", "key C-f")
    "一覧（マクロ名・グループ名など）" = @("key M-x", "type customize-group", "key RET")
}
$ti = 0
foreach ($name in $openers.Keys) {
    $ti++
    foreach ($k in $openers[$name]) { L $k }
    L "type zzzq$ti"; L "key SPC"; D "t$ti-spc"
    L "key RET"; D "t$ti-ret"
    L "key C-g"; L "key C-g"
}
# 履歴の名前（確定した入力がどの名前の履歴に入るか）
L "key M-x"; L "type version"; L "key RET"
L "key <f1>"; L "key o"; L "type truncate-lines"; L "key RET"
L "key C-x"; L "key b"; L "type zzq3"; L "key RET"
L "key C-x"; L "key b"; L "type zzq1"; L "key RET"
L "key C-x"; L "key C-f"; L "key C-a"; L "key C-k"; L "type zzq2"; L "key RET"
L "key C-x"; L "key k"; L "type zzq3"; L "key RET"
L "key M-%"; L "type qrx1"; L "key RET"; L "type qry1"; L "key RET"
L "key C-M-%"; L "type qrx2"; L "key RET"; L "type qry2"; L "key RET"
L "key M-x"; L "type customize-group"; L "key RET"; L "type display"; L "key RET"
foreach ($h in "command", "option", "buffer", "file", "replace", "replace-regexp", "minibuffer") { L "key M-:"; L ('type nem.call("minibuffer-history",{name:"' + $h + '"})'); L "key RET"; D "h-$h" }
$ds = Invoke-DDrive $Ctx "minibuffer" $s.ToString()
function Mb([string]$tag) { if ($ds.Contains($tag)) { (Get-DEchoOrMb $ds[$tag]) } else { @{ mb = $null; echo = "" } } }
# 履歴の名前: 静的抽出（history = L"…"）と、実機で確定した入力が入った名前
$obsNames = @{ replace = "qrx1"; "replace-regexp" = "qrx2" }
foreach ($n in $obsNames.Keys) { if (@((Get-DEcho $ds["h-$n"]) -split ",") -contains $obsNames[$n]) { $names[$n] = $true } }
foreach ($n in $names.Keys) { Add (New-IfaceRec -Family minibuffer -Id ("history:name:" + $n) -Attrs @{}) }
# 通知
$nt = @{
    " [No match]" = "n-nomatch"; " [Sole completion]" = "n-sole"; " [Complete, but not unique]" = "n-notunique"; " [Incomplete]" = "n-incomplete"
    " [Beginning of history; no preceding item]" = "n-histbegin"; " [End of history; no default available]" = "n-histend"; " [No history]" = "n-nohistory"
}
foreach ($n in $notices.Keys) {
    if ($nt.ContainsKey($n)) { $r = Mb $nt[$n]; if ($null -ne $r.mb -and $r.mb.EndsWith($n)) { Add (New-IfaceRec -Family minibuffer -Id ("notice:" + $n) -Attrs @{ kind = "notice" }) } }
    elseif ($n -eq "Quit") { if ((Mb "n-quit").echo -eq "Quit") { Add (New-IfaceRec -Family minibuffer -Id "notice:Quit" -Attrs @{ kind = "echo" }) } }
    elseif ($n -eq "Command attempted to use minibuffer while in minibuffer") { if ((Mb "n-nested").echo -eq $n) { Add (New-IfaceRec -Family minibuffer -Id ("notice:" + $n) -Attrs @{ kind = "error" }) } }
}
# *Completions* の見出し（<数> possible completions: の形）
$hdr = $null
foreach ($l in @($ds["n-completions"])) { if ($l -match "^\|\s*(\d+) possible completions:") { $hdr = "<数> possible completions:" } }
if ($hdr) { Add (New-IfaceRec -Family minibuffer -Id "completions:header" -Attrs @{ template = $hdr }) }
# 表: SPC は補完（空白を入れない）か・一致を要る（RET で開いたまま）か
$ti = 0
foreach ($t in $tables) {
    $name = $t.name
    if (-not $openers.Contains($name)) { continue }
    $ti = @($openers.Keys).IndexOf($name) + 1
    $spc = Mb "t$ti-spc"; $ret = Mb "t$ti-ret"
    if ($null -ne $spc.mb) {
        Add (New-IfaceRec -Family minibuffer -Id ("table:" + $name + ":spc") -Attrs @{ value = $(if ($spc.mb -match ("zzzq" + $ti + " $")) { "false" } else { "true" }) })
        if ($t.require -ne "caller") { Add (New-IfaceRec -Family minibuffer -Id ("table:" + $name + ":require") -Attrs @{ value = $(if ($null -ne $ret.mb) { "true" } else { "false" }) }) }
    }
}
# 履歴の名前: 確定した入力が、その名前の履歴の末尾にあるか
$histObs = @{ "コマンド名（M-x・describe-command）" = @("command", "version"); "設定項目の名前" = @("option", "truncate-lines"); "バッファ名（C-x b）" = @("buffer", "zzq1"); "バッファ名（C-x k）" = @("buffer", "zzq3"); "ファイル名（C-x C-f ほか）" = @("file", "zzq2"); "一覧（マクロ名・グループ名など）" = @("minibuffer", "display") }
foreach ($t in $tables) {
    if (-not $histObs.ContainsKey($t.name)) { continue }
    $h = $histObs[$t.name][0]; $inp = $histObs[$t.name][1]
    $e = (Get-DEcho $ds["h-$h"])
    if (@($e -split ",") -contains $inp) { Add (New-IfaceRec -Family minibuffer -Id ("table:" + $t.name + ":history") -Attrs @{ value = $h }) }
}
$out.ToArray()
