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
# §9.2.1 表「一覧」を読むコマンド（コマンド|候補|SPC で補完|一致を要る|履歴の名前）。呼ぶ側が決める一致の要否と履歴を、コマンドごとに全行取る
$listRows = @()
foreach ($t in (Get-DTables $sec9)) {
    if (($t.head -join "|") -ne "コマンド|候補|SPC で補完|一致を要る|履歴の名前") { continue }
    foreach ($row in $t.rows) {
        $sp = @(Get-DSpans $row[0]); $hs = @(Get-DSpans $row[4])
        if ($row.Count -ne 5 -or $sp.Count -ne 1 -or $hs.Count -ne 1 -or $row[2] -notmatch "^(する|しない)" -or $row[3] -notmatch "^(する|しない)") {
            Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id ("§9.2.1 の表の行: " + ($row -join "|")) -Attrs @{ }); continue
        }
        $listRows += @{ cmd = $sp[0]; spc = $(if ($row[2] -match "^する") { "true" } else { "false" }); require = $(if ($row[3] -match "^する") { "true" } else { "false" }); history = $hs[0] }
    }
}
if ($listRows.Count -lt 3) { Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id "§9.2.1 の表（コマンド|候補|SPC で補完|一致を要る|履歴の名前）が 3 行以上取れない: $($listRows.Count) 行" -Attrs @{}) }
# §9.2.2 *Completions* を出す窓の表（例|窓の数|選んでいる窓|一覧を出した後の窓|閉じた後の窓|閉じた後に選んでいる窓）。窓の列はバッファ名の `…` を上から並べたもの
$winRows = @()
foreach ($t in (Get-DTables $sec9)) {
    if (($t.head -join "|") -ne "例|窓の数|選んでいる窓|一覧を出した後の窓|閉じた後の窓|閉じた後に選んでいる窓") { continue }
    foreach ($row in $t.rows) {
        $a = @(Get-DSpans $row[3]); $c = @(Get-DSpans $row[4])
        if ($row.Count -ne 6 -or $a.Count -lt 1 -or $c.Count -lt 1 -or $row[1] -notmatch "^\d+$" -or $row[2] -notmatch "^\d+$" -or $row[5] -notmatch "^\d+$") {
            Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id ("§9.2.2 の表の行: " + ($row -join "|")) -Attrs @{ }); continue
        }
        $winRows += @{ id = $row[0]; windows = [int]$row[1]; selected = [int]$row[2]; after = ($a -join ","); closed = ($c -join ","); selectedAfter = [int]$row[5] }
    }
}
if ($winRows.Count -lt 3) { Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id "§9.2.2 の窓の表が 3 行以上取れない: $($winRows.Count) 行" -Attrs @{}) }
$complGone = $false
foreach ($l in $sec9) { if ($l -match "バッファの一覧からも消える") { $complGone = $true } }
if (-not $complGone) { Add (New-IfaceRec -Family "_unextracted:minibuffer" -Id "§9.2.2 の「閉じたあと、`*Completions*` は…バッファの一覧からも消える」の文が取れない" -Attrs @{}) }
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
    foreach ($r in $listRows) {
        Add (New-IfaceRec -Family minibuffer -Id ("list:" + $r.cmd + ":spc") -Attrs @{ value = $r.spc })
        Add (New-IfaceRec -Family minibuffer -Id ("list:" + $r.cmd + ":require") -Attrs @{ value = $r.require })
        Add (New-IfaceRec -Family minibuffer -Id ("list:" + $r.cmd + ":history") -Attrs @{ value = $r.history })
    }
    foreach ($w in $winRows) {
        Add (New-IfaceRec -Family minibuffer -Id ("completions-window:" + $w.id) -Attrs @{ windows = [string]$w.windows; selected = [string]$w.selected; after = $w.after; closed = $w.closed; selectedAfter = [string]$w.selectedAfter; bufferAfterClose = $(if ($complGone) { "none" } else { "?" }) })
    }
    return $out.ToArray()
}

# ---------- 実機 ----------
# 静的抽出: 履歴の名前（history = L"…"）と上限（h.size() > N）
$names = @{}
foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $Ctx.Root "src") -Recurse -Include *.cpp,*.h -File)) {
    foreach ($m in [regex]::Matches((Read-Utf8 $f.FullName), 'history\s*=\s*L"([a-z][a-z-]*)"')) { $names[$m.Groups[1].Value] = $true }
}
$runSrc = Read-Utf8 (Join-Path $Ctx.Root "src\core\Run.cpp")
$staticLimit = $null; if ($runSrc -match "h\.size\(\)\s*>\s*(\d+)") { $staticLimit = $Matches[1] }   # 定義の式（-Static の代わり。実機の回は下で実際に残る件数を測る）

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
# 残りの履歴の名前（shell-command・grep・compile・ai・llm-provider・llm-model・occur・face）: その名前で尋ねるコマンドを実際に走らせる。
#   ai・llm は偽の提供元の道を閉じたポートへ向けて走らせる（下の Invoke-DDrive の前後で NEM_TEST_AI_ENDPOINT を差す。本物の提供元へは送らない）。シェル・grep・compile は隔離した作業の場所で走る。
L "key M-x"; L "type shell-command"; L "key RET"; L "type echo hq1"; L "key RET"; L "sleep 1200"
L "key M-x"; L "type grep"; L "key RET"; L "type hq2"; L "key RET"; L "sleep 1200"
L "key M-x"; L "type compile"; L "key RET"; L "type hq3"; L "key RET"; L "sleep 1200"
L "key M-x"; L "type ai"; L "key RET"; L "type hq4"; L "key RET"; L "sleep 1500"
L "key M-x"; L "type llm-select-provider"; L "key RET"; L "type ollama"; L "key RET"; L "sleep 500"
L "key M-x"; L "type llm-set-model"; L "key RET"; L "sleep 2500"; L "type hq5"; L "key RET"; L "sleep 500"
L "key M-x"; L "type occur"; L "key RET"; L "type hq6"; L "key RET"; L "sleep 800"
L "key M-x"; L "type highlight-regexp"; L "key RET"; L "type hq7"; L "key RET"; L "type hi-yellow"; L "key RET"; L "sleep 500"
# 15 個の名前それぞれについて、確定した入力（入力の印）がその名前の履歴に入っているか（実機の履歴の内容。静的な名前の拾い出しでは見ない）
$histProbe = [ordered]@{ command = "version"; option = "truncate-lines"; buffer = "zzq1"; file = "zzq2"; replace = "qrx1"; "replace-regexp" = "qrx2"; minibuffer = "display"
    "shell-command" = "hq1"; grep = "hq2"; compile = "hq3"; ai = "hq4"; "llm-provider" = "ollama"; "llm-model" = "hq5"; occur = "hq6"; face = "hi-yellow" }
$probeArr = (@($histProbe.Keys | ForEach-Object { '"' + $_ + '|' + $histProbe[$_] + '"' }) -join ",")
L "key M-:"; L ('type JSON.stringify([' + $probeArr + '].filter(function(s){var a=s.split("|");return nem.call("minibuffer-history",{name:a[0]}).some(function(x){return x.indexOf(a[1])>=0})}))'); L "key RET"; D "h-live"
foreach ($h in "command", "option", "buffer", "file", "replace", "replace-regexp", "minibuffer") { L "key M-:"; L ('type nem.call("minibuffer-history",{name:"' + $h + '"})'); L "key RET"; D "h-$h" }
# 履歴の上限（使用側）: 異なる入力を ($lim + 5) 件確定し、どの名前の履歴も上限で止まる長さ（全部の名前の最大）を実機で読む（定義の定数でなく、超えたら古い方から捨てる処理が実際に残す件数）
$flood = 105; if ($limit -match '^\d+$') { $flood = [int]$limit + 5 }
for ($i = 1; $i -le $flood; $i++) { L "key M-:"; L ("type " + (1000 + $i)); L "key RET" }
L "key M-:"; L 'type Math.max.apply(null,["command","option","buffer","file","replace","replace-regexp","minibuffer","eval-expression"].map(function(n){return nem.call("minibuffer-history",{name:n}).length}))'; L "key RET"; D "h-limit"
$savedAiEp = [Environment]::GetEnvironmentVariable("NEM_TEST_AI_ENDPOINT")
try {
    [Environment]::SetEnvironmentVariable("NEM_TEST_AI_ENDPOINT", "http://127.0.0.1:1")   # 閉じたポート（ai・llm が本物の提供元へ出ない）
    $ds = Invoke-DDrive $Ctx "minibuffer" $s.ToString()
} finally { [Environment]::SetEnvironmentVariable("NEM_TEST_AI_ENDPOINT", $savedAiEp) }
function Mb([string]$tag) { if ($ds.Contains($tag)) { (Get-DEchoOrMb $ds[$tag]) } else { @{ mb = $null; echo = "" } } }
$hl = (Get-DEcho $ds["h-limit"])
if ("$hl" -match '^\d+$') { Add (New-IfaceRec -Family minibuffer -Id "history:limit" -Attrs @{ value = "$hl" }) } elseif ($Ctx.Static -and $staticLimit) { Add (New-IfaceRec -Family minibuffer -Id "history:limit" -Attrs @{ value = $staticLimit }) } else { throw "ミニバッファの履歴の上限を実機から取れない（h-limit: $hl）" }
# 履歴の名前: 仕様の名前は、実機で確定した入力がその名前の履歴に入ったものだけ（h-live）。実装のソースの静的な拾い出し（history = L"…"）は、
#   仕様に無い名前（実装だけにある名前＝extra）を見つけるのに使う。-Static（実機を起こさない）は静的な拾い出しだけ
if ($Ctx.Static) {
    $obsNames = @{ replace = "qrx1"; "replace-regexp" = "qrx2" }   # 記録（直近の実機）に入力が残っている名前は、ソースの拾い出しに無くても数える（従来どおり）
    foreach ($n in $obsNames.Keys) { if ($ds.Contains("h-$n") -and @((Get-DEcho $ds["h-$n"]) -split ",") -contains $obsNames[$n]) { $names[$n] = $true } }
    foreach ($n in $names.Keys) { Add (New-IfaceRec -Family minibuffer -Id ("history:name:" + $n) -Attrs @{}) }
} else {
    if (-not $ds.Contains("h-live")) { throw "ミニバッファの履歴の名前を実機から取れない（h-live の節が無い）" }
    $liveNames = @{}
    foreach ($m in [regex]::Matches((Get-DEcho $ds["h-live"]), '"([a-z][a-z-]*)\|[^"]*"')) { $liveNames[$m.Groups[1].Value] = $true }
    foreach ($n in $liveNames.Keys) { Add (New-IfaceRec -Family minibuffer -Id ("history:name:" + $n) -Attrs @{}) }
    foreach ($n in $names.Keys) { if ($histNames -notcontains $n -and -not $liveNames.ContainsKey($n)) { Add (New-IfaceRec -Family minibuffer -Id ("history:name:" + $n) -Attrs @{}) } }
}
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

# §9.2.1 表「一覧」を読むコマンド: 一致しない入力で SPC（空白が入るか）・RET（開いたままか）。確定した入力が、仕様の言う名前の履歴に入るか（M-: の入力も同じ履歴に入るので末尾は見ない）。
$validIn = @{ "customize-group" = "display"; "llm-select-provider" = "ollama"; "delete-kbd-macro" = "mmzz1" }
$LB = New-Object System.Text.StringBuilder
function LL([string]$x) { [void]$LB.AppendLine($x) }
LL $script:DReady
LL "key C-x"; LL "key ("; LL "type a"; LL "key C-x"; LL "key )"
LL (New-DJsEval 'nem.call("name-last-kbd-macro",{name:"mmzz1"})')
$li = 0
foreach ($r in $listRows) {
    $li++
    LL "key M-x"; LL ("type " + $r.cmd); LL "key RET"
    LL "type zzzq"; LL "key SPC"; LL "dump l$li-spc"
    LL "key RET"; LL "dump l$li-ret"
    LL "key C-g"; LL "key C-g"
    if ($validIn.ContainsKey($r.cmd)) {
        LL "key M-x"; LL ("type " + $r.cmd); LL "key RET"; LL ("type " + $validIn[$r.cmd]); LL "key RET"
        LL "key C-g"; LL "key C-g"
        # 確定した入力がどの名前の履歴に入ったか（仕様の名前を問わず、仕様の履歴の名前の一覧のうち入っている名前を全部）
        $nameList = (@($histNames + "minibuffer" | Select-Object -Unique) | ForEach-Object { '"' + $_ + '"' }) -join ","
        LL (New-DJsEval ('JSON.stringify([' + $nameList + '].filter(n=>nem.call("minibuffer-history",{name:n}).includes("' + $validIn[$r.cmd] + '")))')); LL "dump l$li-hist"
    }
}
$dl = Invoke-DDrive $Ctx "minibuffer-lists" $LB.ToString()
$li = 0
foreach ($r in $listRows) {
    $li++
    if (-not $dl.Contains("l$li-spc")) { continue }
    $spc = Get-DEchoOrMb $dl["l$li-spc"]; $ret = Get-DEchoOrMb $dl["l$li-ret"]
    if ($null -ne $spc.mb) {
        Add (New-IfaceRec -Family minibuffer -Id ("list:" + $r.cmd + ":spc") -Attrs @{ value = $(if ($spc.mb -match "zzzq $") { "false" } else { "true" }) })
        Add (New-IfaceRec -Family minibuffer -Id ("list:" + $r.cmd + ":require") -Attrs @{ value = $(if ($null -ne $ret.mb) { "true" } else { "false" }) })
    }
    if ($validIn.ContainsKey($r.cmd) -and $dl.Contains("l$li-hist")) {
        $e = Get-DEcho $dl["l$li-hist"]
        $found = @([regex]::Matches($e, '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value } | Sort-Object) -join ","
        Add (New-IfaceRec -Family minibuffer -Id ("list:" + $r.cmd + ":history") -Attrs @{ value = $found })
    }
}

# §9.2.2 *Completions* を出す窓: 窓の数・選んでいる窓ごとに、TAB で一覧を出した後と C-g で閉じた後の窓（モードラインのバッファ名を上から）・選んでいる窓・*Completions* のバッファが残るか
$WB = New-Object System.Text.StringBuilder
function WL([string]$x) { [void]$WB.AppendLine($x) }
WL $script:DReady
$wi = 0
foreach ($w in $winRows) {
    $wi++
    if ($w.windows -eq 2 -and $w.selected -eq 1 -and $wi -gt 1) { WL "key C-x"; WL "key 3" }
    if ($w.selected -eq 2 -and $w.windows -eq 2) { WL "key C-x"; WL "key o" }
    WL (New-DJsEval 'JSON.stringify(nem.call("window-list"))'); WL "dump wp$wi"
    WL "key M-x"; WL "type kill-"; WL "key TAB"; WL "dump wa$wi"
    WL "key C-g"; WL "dump wc$wi"
    WL (New-DJsEval 'JSON.stringify(nem.call("window-list"))'); WL "dump ws$wi"
    WL (New-DJsEval 'JSON.stringify(nem.call("buffer-list"))'); WL "dump wb$wi"
}
$dw = Invoke-DDrive $Ctx "minibuffer-windows" $WB.ToString()
function Get-DModeBuffers($Lines) {
    $r = @(); foreach ($l in $Lines) { if ($l -match '^=\s+\S+\s+(.+?)\s{2,}(?:All|Top|Bot|\d+%)\s') { $r += $Matches[1] } }
    , $r
}
$wi = 0
foreach ($w in $winRows) {
    $wi++
    if (-not ($dw.Contains("wp$wi") -and $dw.Contains("wa$wi") -and $dw.Contains("wc$wi") -and $dw.Contains("ws$wi") -and $dw.Contains("wb$wi"))) { continue }
    $after = (Get-DModeBuffers $dw["wa$wi"]) -join ","
    $closed = (Get-DModeBuffers $dw["wc$wi"]) -join ","
    $sel = "?"; if ((Get-DEcho $dw["ws$wi"]) -match '"index":(\d+),"buffer":"[^"]*","point":\d+,"selected":true') { $sel = [string]([int]$Matches[1] + 1) }
    $count = "?"; $selBefore = "?"
    $pl = Get-DEcho $dw["wp$wi"]
    $count = [string]([regex]::Matches($pl, '"index":')).Count
    if ($pl -match '"index":(\d+),"buffer":"[^"]*","point":\d+,"selected":true') { $selBefore = [string]([int]$Matches[1] + 1) }
    $bufs = if ((Get-DEcho $dw["wb$wi"]) -match [regex]::Escape("*Completions*")) { "present" } else { "none" }
    Add (New-IfaceRec -Family minibuffer -Id ("completions-window:" + $w.id) -Attrs @{ windows = $count; selected = $selBefore; after = $after; closed = $closed; selectedAfter = $sel; bufferAfterClose = $bufs })
}
$out.ToArray()
