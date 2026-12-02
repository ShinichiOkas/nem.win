# 抽出器: macros-registers（docs\spec\features.md §5 キーボードマクロ・§6 レジスタ。commands.md §9.4 の記録のコマンド）。
#   仕様の側 = 入口の表（コマンド・キー）と、各行・各項の「誤り「…」」「エコー「…」」の文言（種類つき）。
#   実機の側 = nem --drive（窓なし）で打鍵・M-x・M-: を流し、エコーとビープから観測。観測できた文だけを返す（観測できない文は win に無い＝差）。
#   種類: macros-registers。ID: cmd:<名前>（key）・msg:<文言の雛形>（kind = error|echo）
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
. (Join-Path $PSScriptRoot "_dfam.ps1")
. (Join-Path $PSScriptRoot "_djson.ps1")
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }

# ---------- 記録の例（commands.md §9.3.1 の表）----------
# 仕様: 表（例|バッファ|点|操作|記録）を全行取る。操作の列は引用符つきの語は文字を打ち、引用符なしはキー。記録は鍵の順を問わない JSON。
# 種類 macros-registers の ID: record:<例>（recorded = 鍵を並べ直した JSON）。取れない行は未抽出（エラー）。実機は --drive で操作を流し kbd-macro-contents を読む。
$cmdSpec = Get-DSpecLines $Ctx "commands.md"
$recCases = @()
$recSec = Get-DSection $cmdSpec "^9\.3"
$recTabs = Get-DTables $recSec
foreach ($t in @($recTabs | Where-Object { ($_.head -join "|") -eq "例|バッファ|点|操作|記録" })) {
    foreach ($row in $t.rows) {
        try {
            if ($row.Count -ne 5) { throw "列が 5 つでない" }
            $bufSp = @(Get-DSpans $row[1]); $opSp = @(Get-DSpans $row[3]); $recSp = @(Get-DSpans $row[4])
            if ($bufSp.Count -ne 1 -or $recSp.Count -ne 1 -or $opSp.Count -lt 1) { throw "バッファ・記録は 1 つの `` で、操作は 1 つ以上の `` で書く" }
            if ($row[2] -ne "先頭" -and $row[2] -ne "末尾") { throw "点は 先頭 か 末尾" }
            $ops = @()
            foreach ($o in $opSp) {
                if ($o -match '^"(.*)"$') { $ops += @{ type = $true; text = $Matches[1] } } else { $ops += @{ type = $false; text = $o } }
            }
            $recCases += @{ id = $row[0]; text = $bufSp[0]; at = $row[2]; ops = $ops; recorded = (ConvertTo-DCanonJson $recSp[0]) }
        } catch { Add (New-IfaceRec -Family "_unextracted:macros-registers" -Id ("§9.3.1 の表の行: " + ($row -join "|") + " → " + $_.Exception.Message) -Attrs @{}) }
    }
}
if ($recCases.Count -lt 10) { Add (New-IfaceRec -Family "_unextracted:macros-registers" -Id "commands.md §9.3.1 の記録の例の表（例|バッファ|点|操作|記録）が 10 行以上取れない: $($recCases.Count) 行" -Attrs @{}) }

# ---------- 仕様 ----------
$spec = Get-DSpecLines $Ctx "features.md"
$cmds = @{}      # name -> key 集合の文字列
$msgs = [ordered]@{}   # 雛形 -> kind
foreach ($sec in @("^5\.", "^6\.")) {
    $lines = Get-DSection $spec $sec
    foreach ($t in (Get-DTables $lines)) {
        if ($t.head[0] -ne "コマンド") { continue }
        foreach ($row in $t.rows) {
            $name = ($row[0] -replace '`', '').Trim()
            $keyCell = ($row[1] -replace "（[^）]*）", "")   # 全角の括弧の中は変種の説明
            $keys = @(Get-DSpans $keyCell | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne "" })
            if ($keyCell.Trim() -eq "なし") { $keys = @() }
            $cmds[$name] = (($keys | Sort-Object) -join ",")
        }
    }
    if ($cmds.Count -eq 0) { Add (New-IfaceRec -Family "_unextracted:macros-registers" -Id ("入口の表が取れない: " + $sec) -Attrs @{}) }
    foreach ($l in $lines) {
        # 「誤り」「エコー」の語の後ろ、次の語までの区間の 「`…`」 を種類つきで
        $parts = [regex]::Split($l, "(?=(?:誤り|エコー|でなければ|無くなっていれば|でないものは))")
        foreach ($p in $parts) {
            $kind = if ($p -match "^(誤り|でなければ|無くなっていれば|でないものは)") { "error" } elseif ($p.StartsWith("エコー")) { "echo" } else { "" }
            if ($kind -eq "") { continue }
            foreach ($m in [regex]::Matches($p, '「`([^`]+)`」')) { if (-not $msgs.Contains($m.Groups[1].Value)) { $msgs[$m.Groups[1].Value] = $kind } }
        }
    }
}
if ($Party -eq "spec") {
    foreach ($n in $cmds.Keys) { Add (New-IfaceRec -Family macros-registers -Id ("cmd:" + $n) -Attrs @{ keys = $cmds[$n] }) }
    foreach ($m in $msgs.Keys) { Add (New-IfaceRec -Family macros-registers -Id ("msg:" + $m) -Attrs @{ kind = $msgs[$m] }) }
    foreach ($c in $recCases) { Add (New-IfaceRec -Family macros-registers -Id ("record:" + $c.id) -Attrs @{ recorded = $c.recorded }) }
    return $out.ToArray()
}

# ---------- 実機 ----------
$reg = Get-WinRegistry $Ctx
foreach ($n in $cmds.Keys) {
    if (@($reg.commands | Where-Object { $_.name -eq $n }).Count -eq 0) { continue }
    $keys = @($reg.keymaps.global | Where-Object { $_.command -eq $n } | ForEach-Object { $_.key })
    Add (New-IfaceRec -Family macros-registers -Id ("cmd:" + $n) -Attrs @{ keys = (($keys | Sort-Object) -join ",") })
}
# 観測の台本。probes: 雛形 -> @{ tag; fill = 具体の文言; js = 呼び出しの経路か }
$s = New-Object System.Text.StringBuilder
function L([string]$x) { [void]$s.AppendLine($x) }
$probes = @(); $idx = 0
function Probe([string]$Template, [string]$Concrete, [string]$Steps, [bool]$Js = $false) {
    $script:idx++; $tag = "p$($script:idx)"
    foreach ($l in ($Steps -split "`n")) { if ($l.Trim() -ne "") { L $l } }
    L "dump $tag"
    $script:probes += @{ template = $Template; concrete = $Concrete; tag = $tag; js = $Js }
}
function JsCall([string]$Js) { "key M-:`ntype try{" + $Js + "}catch(e){e.message}`nkey RET" }
L $script:DReady
Probe "Not defining kbd macro" "Not defining kbd macro" "key C-x`nkey )"
Probe "No kbd macro has been defined" "No kbd macro has been defined" "key C-x`nkey e"
Probe "Defining kbd macro..." "Defining kbd macro..." "key C-x`nkey ("
Probe "Already defining keyboard macro" "Already defining keyboard macro" "key C-x`nkey ("
L "key C-x"; L "key ("   # 誤りは定義も終える（W-16・S-90 の 5。Emacs の discard-input）ので、続きの確かめのために定義を始め直す
Probe "Can't execute anonymous macro while defining one" "Can't execute anonymous macro while defining one" "key C-x`nkey e"
L "key C-x"; L "key ("   # 同じ（この誤りでも定義が終わる）
L "type ab"
Probe "Keyboard macro defined" "Keyboard macro defined" "key C-x`nkey )"
Probe "(Type e to repeat macro)" "(Type e to repeat macro)" "key C-x`nkey e"
Probe "Appending to kbd macro..." "Appending to kbd macro..." "key C-u`nkey C-x`nkey ("
L "key C-x"; L "key )"
Probe "名前に空白は使えません: <名前>" "名前に空白は使えません: a b" (JsCall 'nem.call("name-last-kbd-macro",{name:"a b"})') $true
Probe "<名前> は既にあるコマンドです" "forward-char は既にあるコマンドです" (JsCall 'nem.call("name-last-kbd-macro",{name:"forward-char"})') $true
Probe "Macro named <名前>（保存しました）" "Macro named mymac（保存しました）" "key M-x`ntype name-last-kbd-macro`nkey RET`ntype mymac`nkey RET"
# レジスタ（マークの無い状態から）
Probe "The mark is not set now, so there is no region" "The mark is not set now, so there is no region" "key C-x`nkey r`nkey s`nkey a"
Probe "レジスタには 1 文字を使います: <キー>" "レジスタには 1 文字を使います: <f1>" "key C-x`nkey r`nkey s`nkey <f1>"
Probe "Register does not contain text" "Register does not contain text" "key C-x`nkey r`nkey i`nkey z"
L "key C-a"; L "key C-SPC"; L "key C-e"
Probe "Copied to register <r>" "Copied to register a" "key C-x`nkey r`nkey s`nkey a"
Probe "Register doesn't contain a buffer position" "Register doesn't contain a buffer position" "key C-x`nkey r`nkey j`nkey a"
L "key C-x"; L "key b"; L "type tmpbuf"; L "key RET"
L "key C-x"; L "key r"; L "key SPC"; L "key b"
L "key C-x"; L "key k"; L "key RET"
Probe "That register's buffer no longer exists" "That register's buffer no longer exists" "key C-x`nkey r`nkey j`nkey b"
$ds = Invoke-DDrive $Ctx "macros-registers" $s.ToString()
$prevBeeps = 0
foreach ($p in $probes) {
    if (-not $ds.Contains($p.tag)) { continue }
    $echo = Get-DEcho $ds[$p.tag]; $beeps = Get-DBeeps $ds[$p.tag]
    $kind = if ($p.js) { "error" } elseif ($beeps -gt $prevBeeps) { "error" } else { "echo" }
    $prevBeeps = $beeps
    if ($echo -eq $p.concrete -and $msgs.Contains($p.template)) { Add (New-IfaceRec -Family macros-registers -Id ("msg:" + $p.template) -Attrs @{ kind = $kind }) }
}
# 記録の例（§9.3.1）: 例ごとにバッファと点を整え、C-x ( … C-x ) の間で操作を流し、kbd-macro-contents を読む。読めなかった例は win に無い＝差
$r = New-Object System.Text.StringBuilder
function RL([string]$x) { [void]$r.AppendLine($x) }
RL $script:DReady
$ri = 0
foreach ($c in $recCases) {
    $ri++
    $js = 'nem.setBufferText("*scratch*", "' + $c.text + '"); nem.call("' + $(if ($c.at -eq "先頭") { "beginning-of-buffer" } else { "end-of-buffer" }) + '")'
    RL (New-DJsEval $js)
    RL "key C-x"; RL "key ("
    foreach ($o in $c.ops) { if ($o.type) { RL ("type " + $o.text) } else { RL ("key " + $o.text) } }
    RL "key C-x"; RL "key )"
    RL (New-DJsEval 'JSON.stringify(nem.call("kbd-macro-contents"))')
    RL "dump rec$ri"
}
$dr = Invoke-DDrive $Ctx "macros-record" $r.ToString()
$ri = 0
foreach ($c in $recCases) {
    $ri++
    if (-not $dr.Contains("rec$ri")) { continue }
    $e = Get-DEcho $dr["rec$ri"]
    $canon = "<読めない: " + $e + ">"
    try { $canon = ConvertTo-DCanonJson $e } catch {}
    Add (New-IfaceRec -Family macros-registers -Id ("record:" + $c.id) -Attrs @{ recorded = $canon })
}
$out.ToArray()
