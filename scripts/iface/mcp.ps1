# 抽出器: mcp（外部操作の口 AD-3: nem 本体の通信路と nem-mcp の MCP）。仕様の側 = docs\spec\remote-mcp.md（表・コードブロック・JSON の例・規則の文）、
# 実機 = 隔離した nem（口）と nem-mcp.exe（標準入出力）を動かして観測（手で書き写さない）。
#   ID の形: sock.* = nem 本体の通信路、rpc.*・initialize.*・ping.*・tools-list.*・toolname*・call.* = nem-mcp
# 仕様の行を拾えなかったら _unextracted:mcp（エラー）。実機の結果は build\iface-diff\live-mcp.json に残す（-Static は新しければそれを使う）。
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
$FAM = "mcp"
$out = New-Object System.Collections.ArrayList
function Add-Rec([string]$Id, [hashtable]$Attrs = @{}) { [void]$out.Add((New-IfaceRec -Family $FAM -Id $Id -Attrs $Attrs)) }
function Add-Unx([string]$What) { [void]$out.Add((New-IfaceRec -Family "_unextracted:$FAM" -Id $What -Attrs @{})) }
function B($v) { if ($v) { "true" } else { "false" } }
$bt = [string][char]96

# ---- 規則: MCP のツール名の変換（仕様 §3.4。`+` → plus・英数字と _ - は残す・ほかは _・先頭 64 文字）
function ConvertTo-SpecToolName([string]$n) {
    $sb = New-Object System.Text.StringBuilder
    foreach ($ch in $n.ToCharArray()) {
        if ($ch -eq '+') { [void]$sb.Append("plus") }
        elseif ($ch -match '^[A-Za-z0-9_\-]$' -and [int]$ch -lt 128) { [void]$sb.Append($ch) }
        else { [void]$sb.Append("_") }
    }
    $s = $sb.ToString()
    if ($s.Length -gt 64) { $s = $s.Substring(0, 64) }
    $s
}
# 変換の確かめに使うコマンド名（実機では init.js で定義する）。仕様の例（c++-mode・buffer-lines）は仕様の側から足す
$ProbeNames = @("chk.dot", "chk/slash", "chk+p", "chk*star", "chk:colon", ("chk" + ([string][char]0x65E5) + "cmd"), ("chk-long-" + ("x" * 70)))

# ======================================================================= 仕様の側
if ($Party -eq "spec") {
    $path = Join-Path $Ctx.Root "docs\spec\remote-mcp.md"
    $text = Read-Utf8 $path
    $lines = $text -split "\r?\n"
    function Get-Fence([int]$from) {
        # $from 以降の最初の ``` ブロックの中身（行の配列）
        $i = $from
        while ($i -lt $lines.Count -and $lines[$i] -notmatch '^```') { $i++ }
        $i++; $buf = @()
        while ($i -lt $lines.Count -and $lines[$i] -notmatch '^```') { $buf += $lines[$i]; $i++ }
        , $buf
    }
    function Find-Line([string]$pat, [int]$from = 0) { for ($i = $from; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $pat) { return $i } }; -1 }
    function Get-Table([int]$from) {
        # $from 以降の最初の表の行（見出し・区切りを除く）。各行はセルの配列
        $i = $from
        while ($i -lt $lines.Count -and $lines[$i] -notmatch '^\|') { $i++ }
        $rows = @(); $n = 0
        while ($i -lt $lines.Count -and $lines[$i] -match '^\|') {
            $n++
            if ($n -gt 2) { $rows += , @($lines[$i].Trim().Trim('|') -split '\|' | ForEach-Object { $_.Trim() }) }
            $i++
        }
        , $rows
    }
    function Strip-Bt([string]$s) { $s.Replace($bt, "") }
    function First-Span([string]$s) { if ($s -match '`([^`]+)`') { $Matches[1] } else { $null } }
    function Spans([string]$s) { @([regex]::Matches($s, '`([^`]+)`') | ForEach-Object { $_.Groups[1].Value }) }

    # --- §3.1 対応するメソッド・未知のメソッドの誤り・通知・読めない行
    $i = Find-Line '対応するメソッドは'
    if ($i -lt 0) { Add-Unx "§3.1 対応するメソッドの文" } else {
        $ms = @(Spans $lines[$i] | Where-Object { $_ -match '^[a-z]+(/[a-z]+)?$' })
        $cnt = if ($lines[$i] -match '(\d+) つ') { [int]$Matches[1] } else { -1 }
        if ($ms.Count -eq 0 -or $ms.Count -ne $cnt) { Add-Unx "§3.1 対応するメソッド（件数 $cnt に対し $($ms.Count) 個）" }
        foreach ($m in $ms) { Add-Rec "rpc.method/$m" @{ supported = "true" } }
        $blk = Get-Fence $i
        $j = ($blk -join "`n")
        if ($j -match '"code":(-?\d+),"message":"([^"]+)"') { Add-Rec "rpc.unknown-method" @{ code = $Matches[1]; message = $Matches[2] } } else { Add-Unx "§3.1 未知のメソッドの誤り（JSON-RPC の例）" }
    }
    if ((Find-Line 'id.{1,2}の無いメッセージ.*には答えない') -ge 0) { Add-Rec "rpc.notification" @{ reply = "none" } } else { Add-Unx "§3.1 通知には答えない" }
    if ((Find-Line 'JSON として読めない行は飛ばす') -ge 0) { Add-Rec "rpc.unparsable-line" @{ reply = "none" } } else { Add-Unx "§3.1 読めない行は飛ばす" }
    if ((Find-Line '標準入力が閉じたら終わる') -ge 0) { Add-Rec "rpc.stdin-eof" @{ exits = "true" } } else { Add-Unx "§3.1 標準入力が閉じたら終わる" }

    # --- §3.2 initialize（JSON の例と規則の文）
    $i = Find-Line '^### 3\.2 initialize'
    if ($i -lt 0) { Add-Unx "§3.2 initialize の節" } else {
        $blk = (Get-Fence $i) -join "`n"
        $blk = $blk -replace '^\s*←\s*', ''
        try { $init = ConvertFrom-Json $blk -AsHashtable } catch { $init = $null }
        if (-not $init) { Add-Unx "§3.2 initialize の応答の例（JSON として読めない）" } else {
            $r = $init.result
            $def = if ($text -match '無ければ `"([0-9-]+)"`') { $Matches[1] } else { $null }
            $echo = ($text -match 'params\.protocolVersion` をそのまま返す')
            if ($def -and $echo) { Add-Rec "initialize.protocolVersion" @{ echo = "true"; default = $def } } else { Add-Unx "§3.2 protocolVersion の規則（そのまま返す・既定）" }
            Add-Rec "initialize.serverInfo.name" @{ value = [string]$r.serverInfo.name }
            # serverInfo.version の形（§3.2・features.md §22）: <大版>.<小版>.<修正番号>+spec.<仕様の版>。仕様の版は docs\spec\VERSION
            $verShape = if ($text -match 'serverInfo\.version` は `<大版>\.<小版>\.<修正番号>\+spec\.<仕様の版>`') { "<大>.<小>.<修>+spec.<仕様>" } else { $null }
            if (-not $verShape) { Add-Unx "§3.2 serverInfo.version の形（<大版>.<小版>.<修正番号>+spec.<仕様の版>）" }
            $specVerPath = Join-Path $Ctx.Root "docs\spec\VERSION"
            $specVer = if (Test-Path -LiteralPath $specVerPath) { (Read-Utf8 $specVerPath).Trim() } else { "" }
            Add-Rec "initialize.serverInfo.version" @{ type = "string"; shape = [string]$verShape; specPart = $specVer }
            Add-Rec "initialize.capabilities.tools.listChanged" @{ value = (B $r.capabilities.tools.listChanged) }
            if ($text -match 'resources・prompts は出さない') { Add-Rec "initialize.capabilities.keys" @{ keys = "tools" } } else { Add-Unx "§3.2 capabilities は tools だけ（resources・prompts は出さない）" }
            Add-Rec "initialize.instructions" @{ text = [string]$r.instructions }
            Add-Rec "initialize.keys" @{ keys = (@($r.Keys | Sort-Object) -join ",") }
        }
    }
    $i = Find-Line '`ping` には'
    if ($i -ge 0 -and $lines[$i] -match '"result":\{\}') { Add-Rec "ping.result" @{ value = "{}" } } else { Add-Unx "§3.2 ping の応答" }

    # --- §3.3 tools/list（対応の表・つなげないときの誤り）
    $i = Find-Line '^### 3\.3 tools/list'
    if ($i -lt 0) { Add-Unx "§3.3 tools/list の節" } else {
        $rows = Get-Table $i
        $want = @{ "name" = "name"; "description" = "description"; "input_schema" = "inputSchema" }
        $got = @{}
        foreach ($r in $rows) { if ($r.Count -ge 2) { $a = First-Span $r[0]; $b = First-Span $r[1]; if ($a -and $b) { $got[$a] = $b } } }
        foreach ($k in $got.Keys) { Add-Rec "tools-list.map/$k" @{ to = $got[$k] } }
        if ($got.Count -ne 3) { Add-Unx "§3.3 通信路の宣言 → MCP のツールの対応の表（3 行のはずが $($got.Count) 行）" }
        $blk = (Get-Fence $i) -join "`n"
        if ($blk -match '"code":(-?\d+),"message":"([^"]+)"') { Add-Rec "tools-list.no-socket" @{ code = $Matches[1]; message = $Matches[2] } } else { Add-Unx "§3.3 つなげないときの JSON-RPC の誤りの例" }
        if ((Find-Line 'ページ分け（`cursor`）はしない') -ge 0) { Add-Rec "tools-list.cursor" @{ paging = "none" } } else { Add-Unx "§3.3 ページ分けはしない" }
    }

    # --- §3.4 ツール名の変換（規則の関数と仕様の例が合うこと。合わなければ抽出できていない）
    $i = Find-Line '^### 3\.4 ツール名の変換'
    $exLine = if ($i -ge 0) { Find-Line '^例:' $i } else { -1 }
    $examples = @()
    if ($exLine -ge 0) {
        foreach ($m in [regex]::Matches($lines[$exLine], '`([^`]+)`\s*→\s*`([^`]+)`')) { $examples += , @($m.Groups[1].Value, $m.Groups[2].Value) }
    }
    if ($examples.Count -eq 0) { Add-Unx "§3.4 ツール名の変換の例" }
    foreach ($e in $examples) {
        if ((ConvertTo-SpecToolName $e[0]) -ne $e[1]) { Add-Unx "§3.4 変換の規則と例が合わない: $($e[0]) → $($e[1])（規則の読み違い）" }
        Add-Rec ("toolname/" + $e[0]) @{ mcp = $e[1] }
    }
    foreach ($n in $ProbeNames) { Add-Rec "toolname/$n" @{ mcp = (ConvertTo-SpecToolName $n) } }
    if ((Find-Line '後から来た方が表を上書きする') -ge 0) { Add-Rec "toolname.collision" @{ winner = "later" } } else { Add-Unx "§3.4 名前がぶつかったら後から来た方" }
    if ((Find-Line '表にあればコマンド名に戻し、無ければ受けた名前をそのまま使う') -ge 0) { Add-Rec "toolname.reverse-fallback" @{ unknown = "as-given" } } else { Add-Unx "§3.4 逆変換の表に無ければ受けた名前のまま" }

    # --- §3.5 tools/call（本文の作り方の表・待ち時間・arguments の既定・structuredContent）
    $i = Find-Line '本文（`text`）の作り方'
    if ($i -lt 0) { Add-Unx "§3.5 本文の作り方の表" } else {
        $rows = Get-Table $i
        $seen = @{}
        foreach ($r in $rows) {
            if ($r.Count -lt 3) { continue }
            $c0 = $r[0]; $c1 = $r[1]; $c2 = (Strip-Bt $r[2]).Trim()
            $key = $null; $canon = $null
            if ($c0 -match 'result.\s*が文字列') { $key = "string"; $canon = if ($c1 -match 'その文字列') { "result" } else { $c1 } }
            elseif ($c0 -match 'result.{1,2}が\s*.?null') { $key = "null"; $canon = (Strip-Bt $c1) }
            elseif ($c0 -match '配列・オブジェクト') { $key = "composite"; $canon = if ($c1 -match '整列' -and $c1 -match 'エスケープしない') { "sorted-json" } else { $c1 } }
            elseif ($c0 -match '数・真偽') { $key = "scalar"; $canon = if ($c1 -match '10 進' -and $c1 -match 'true') { "decimal-and-true-false" } else { $c1 } }
            elseif ($c0 -match 'ok: false') { $key = "fail"; $canon = if ($c1 -match 'error' -and $c1 -match '失敗しました') { "error-or-失敗しました" } else { $c1 } }
            elseif ($c0 -match '通信路につなげない') { $key = "nosock"; $canon = (Strip-Bt $c1) }
            elseif ($c0 -match '応答が来ない') { $key = "noreply"; $canon = (Strip-Bt $c1) }
            if (-not $key) { Add-Unx ("§3.5 本文の表の行: " + $c0); continue }
            $seen[$key] = $true
            Add-Rec "call.text/$key" @{ text = $canon; isError = $c2 }
        }
        foreach ($k in "string", "null", "composite", "scalar", "fail", "nosock", "noreply") { if (-not $seen[$k]) { Add-Unx "§3.5 本文の表に無い行: $k" } }
    }
    if ($text -match '受信の待ち時間は (\d+) 秒') { Add-Rec "call.timeout" @{ seconds = $Matches[1] } } else { Add-Unx "§3.5 受信の待ち時間" }
    if ($text -match 'params\.arguments`（無ければ `\{\}`）') { Add-Rec "call.arguments-default" @{ value = "{}" } } else { Add-Unx "§3.5 arguments の既定" }
    if ($text -match '構造化した出力（`structuredContent`）は出さない') { Add-Rec "call.structuredContent" @{ present = "false" } } else { Add-Unx "§3.5 structuredContent は出さない" }

    # --- §2.3 通信路の要求と応答（誤りの文の表・id・args・call-command の許可）
    $i = Find-Line '^誤りの文'
    if ($i -lt 0) { Add-Unx "§2.3 誤りの文の表" } else {
        $rows = Get-Table $i
        $seen = @{}
        foreach ($r in $rows) {
            if ($r.Count -lt 2) { continue }
            $c0 = $r[0]; $c1 = $r[1]
            $key = $null
            if ($c0 -match 'JSON オブジェクトでない') { $key = "not-json" }
            elseif ($c0 -match '`command` も') { $key = "no-command" }
            elseif ($c0 -match '登録簿に無い') { $key = "undefined" }
            elseif ($c0 -match '許されていない') { $key = "not-allowed" }
            elseif ($c0 -match 'コマンドが投げた') { $key = "threw" }
            if (-not $key) { Add-Unx ("§2.3 誤りの文の表の行: " + $c0); continue }
            $seen[$key] = $true
            $sp = @(Spans $c1)
            if ($sp.Count -eq 0) { Add-Unx ("§2.3 誤りの文が取れない: " + $c0); continue }
            if ($key -eq "threw") { for ($k = 0; $k -lt $sp.Count; $k++) { Add-Rec ("sock.error/threw." + ($k + 1)) @{ error = $sp[$k] } } }
            else {
                Add-Rec "sock.error/$key" @{ error = $sp[0]; idPresent = (B ($c1 -notmatch 'id` は付かない')) }
            }
        }
        foreach ($k in "not-json", "no-command", "undefined", "not-allowed", "threw") { if (-not $seen[$k]) { Add-Unx "§2.3 誤りの文の表に無い行: $k" } }
    }
    if ($text -match '誤り「(<name>: args が読めません（オブジェクトで、数は整数だけ）)」') { Add-Rec "sock.error/args-unreadable" @{ error = $Matches[1] } } else { Add-Unx "§2.3 args が読めません の誤りの文" }
    if ($text -match '誤り「(<name> は外からは呼べません)」') { Add-Rec "sock.error/call-command-never" @{ error = $Matches[1] } } else { Add-Unx "§2.3 call-command の許可の誤りの文" }
    if ((Find-Line '`id` は任意の JSON 値。そのまま応答に写す。無ければ応答の `id` は `null`') -ge 0) { Add-Rec "sock.id" @{ echo = "true"; absent = "null" } } else { Add-Unx "§2.3 id の扱い" }
    $i = Find-Line '宣言の形はコマンド登録簿'
    if ($i -lt 0) { Add-Unx "§2.3 ツールの宣言の形" } else {
        $keys = @(); for ($k = $i + 1; $k -lt $i + 6; $k++) { if ($lines[$k] -match '^\s*- `(name|description|input_schema)`') { $keys += $Matches[1] } }
        if ($keys.Count -ne 3) { Add-Unx "§2.3 ツールの宣言の鍵（name・description・input_schema の 3 つのはずが $($keys.Count)）" }
        Add-Rec "sock.tools.entry-keys" @{ keys = (@($keys | Sort-Object) -join ",") }
    }
    $j = Find-Line '`type` は `integer`'
    if ($j -ge 0) { Add-Rec "sock.tools.schema.types" @{ outsideAllowed = "none"; allowed = ((Spans $lines[$j] | Where-Object { $_ -match '^(integer|string|boolean|array|object)$' } | Sort-Object) -join ",") } } else { Add-Unx "§2.3 input_schema の type の集合" }
    if ((Find-Line '`default` は既定値が `null` 以外のときだけ出す') -ge 0) { Add-Rec "sock.tools.schema.default-null" @{ nullDefaultListed = "false" } } else { Add-Unx "§2.3 default は null 以外のときだけ" }
    if ((Find-Line '名前の昇順') -ge 0) { Add-Rec "sock.tools.order" @{ order = "ascending" } } else { Add-Unx "§2.3 ツールの一覧は名前の昇順" }

    # --- §2.4 許可（readCommands の 26 個・neverCommands・write の印）
    $i = Find-Line '^\*\*readCommands\*\*'
    if ($i -lt 0) { Add-Unx "§2.4 readCommands" } else {
        $want = if ($lines[$i] -match 'この (\d+) 個') { [int]$Matches[1] } else { -1 }
        $names = @((Get-Fence $i) -join " " -split '\s+' | Where-Object { $_ })
        if ($names.Count -ne $want) { Add-Unx "§2.4 readCommands の件数（仕様の文 $want 個・ブロック $($names.Count) 個）" }
        foreach ($n in $names) { Add-Rec "sock.tools.read/$n" @{ listed = "true" } }
    }
    $i = Find-Line '^\*\*neverCommands\*\*'
    if ($i -lt 0) { Add-Unx "§2.4 neverCommands" } else {
        $names = @()
        foreach ($l in (Get-Fence $i)) { $names += @(($l -replace '（.*$', '') -split '\s+' | Where-Object { $_ -match '^[a-z][a-z0-9-]*$' }) }
        if ($names.Count -eq 0) { Add-Unx "§2.4 neverCommands の名前が取れない" }
        foreach ($n in $names) { Add-Rec "sock.never/$n" @{ listedWithWrite = "false" } }
    }
    if ((Find-Line '`write` は `remote-allow-write` の今の値（真偽）') -ge 0) { Add-Rec "sock.tools.write-flag" @{ nilState = "false"; tState = "true" } } else { Add-Unx "§2.3 tools の write の印" }
    if ((Find-Line '環境変数 `NEM_SOCKET`（nem 本体・nem-mcp の両方が読む）') -ge 0) { Add-Rec "sock.env/NEM_SOCKET" @{ readBy = "nem,nem-mcp" } } else { Add-Unx "§2.1 環境変数 NEM_SOCKET" }
    return $out.ToArray()
}

# ======================================================================= nem.win の実機
. (Join-Path $PSScriptRoot "_live.ps1")
$cacheFile = $PSCommandPath
$cached = Get-IfaceLiveCache $Ctx "mcp" $cacheFile
if ($cached) {
    foreach ($r in $cached.recs) {
        $a = @{}; foreach ($k in $r.attrs.Keys) { $a[$k] = $r.attrs[$k] }
        [void]$out.Add((New-IfaceRec -Family $r.family -Id $r.id -Attrs $a))
    }
    return $out.ToArray()
}
. (Join-Path $PSScriptRoot "_live.ps1")
if (-not (Test-Path -LiteralPath $Ctx.Exe)) { throw "nem.exe が無い（$($Ctx.Exe)）。-Exe か build.ps1 -NoInstall" }
$mcpExe = Join-Path (Split-Path $Ctx.Exe -Parent) "nem-mcp.exe"
if (-not (Test-Path -LiteralPath $mcpExe)) { throw "nem-mcp.exe が無い（$mcpExe）" }
$srcRemote = Read-Utf8 (Join-Path $Ctx.Root "src\features\remote\RemoteServer.h")

# ---- 起動 A: 既定（書き換え不許可）。通信路を直接たたく
$A = Start-IfaceNem $Ctx "mcpA"
try {
    $sock = $A.Sb.Sock
    $tA = Invoke-IfaceCall $sock @{ id = 2; method = "tools" }
    $readNames = @($tA.result | ForEach-Object { $_.name })
    $nilState = (B $tA.write)
    foreach ($n in $readNames) { Add-Rec "sock.tools.read/$n" @{ listed = "true" } }
    $fakeName = "chk-no-such-command-x"
    $norm = { param([string]$s, [string]$name) if ($name) { $s.Replace($name, "<name>") } else { $s } }
    # 誤りの文の 5 つの場合
    $r = Invoke-IfaceSock $sock "これは JSON ではない"
    $o = $r | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.error/not-json" @{ error = [string]$o.error; idPresent = (B $o.ContainsKey("id")) }
    $o = (Invoke-IfaceSock $sock '{"id":3}') | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.error/no-command" @{ error = [string]$o.error; idPresent = (B $o.ContainsKey("id")) }
    $o = (Invoke-IfaceSock $sock ('{"id":4,"command":"' + $fakeName + '"}')) | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.error/undefined" @{ error = (& $norm ([string]$o.error) $fakeName); idPresent = (B $o.ContainsKey("id")) }
    $o = (Invoke-IfaceSock $sock '{"id":5,"command":"insert","args":{"text":"x"}}') | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.error/not-allowed" @{ error = (& $norm ([string]$o.error) "insert"); idPresent = (B $o.ContainsKey("id")) }
    $o = (Invoke-IfaceSock $sock '{"id":7,"command":"buffer-lines","args":{"start":"a"}}') | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.error/threw.2" @{ error = [string]$o.error }
    # id の扱い（任意の JSON 値をそのまま写す・無ければ null）
    $o1 = Invoke-IfaceSock $sock '{"id":{"a":[1,"x"]},"command":"point"}'
    $o2 = (Invoke-IfaceSock $sock '{"command":"point"}') | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.id" @{ echo = (B $o1.Contains('"id":{"a":[1,"x"]}')); absent = $(if ($o2.ContainsKey("id") -and $null -eq $o2.id) { "null" } else { "other" }) }
    # 宣言の形と並び
    $names = @($tA.result | ForEach-Object { $_.name })
    $sorted = @($names | Sort-Object { $_ } -CaseSensitive)
    $ordOk = $true; for ($k = 0; $k -lt $names.Count; $k++) { if ($names[$k] -ne $sorted[$k]) { $ordOk = $false; break } }
    Add-Rec "sock.tools.order" @{ order = $(if ($ordOk) { "ascending" } else { "not-ascending" }) }
    $keys = @($tA.result | ForEach-Object { $_.Keys } | Sort-Object -Unique)
    Add-Rec "sock.tools.entry-keys" @{ keys = ($keys -join ",") }
    $allowedTypes = "array,boolean,integer,object,string"
    $outside = @(); $nullDef = @()
    foreach ($t in $tA.result) {
        foreach ($pn in @($t.input_schema.properties.Keys)) {
            $p = $t.input_schema.properties[$pn]
            if ($p.ContainsKey("type") -and ($allowedTypes -split ",") -notcontains $p.type) { $outside += "$($t.name).$pn=$($p.type)" }
            if ($p.ContainsKey("default") -and $null -eq $p.default) { $nullDef += "$($t.name).$pn" }
        }
    }
    Add-Rec "sock.tools.schema.types" @{ outsideAllowed = $(if ($outside.Count) { $outside -join ";" } else { "none" }); allowed = $allowedTypes }
    Add-Rec "sock.tools.schema.default-null" @{ nullDefaultListed = (B ($nullDef.Count -gt 0)) }
    # NEM_SOCKET: この nem はそこで開いた（A の口）。nem-mcp が同じ NEM_SOCKET でつながることは B で確かめる
    $nemOpened = Test-Path -LiteralPath $sock
} finally { Stop-IfaceNem $A }

# ---- 起動 B: 書き換えを許し、確かめ用のコマンドを定義（init.js）。nem-mcp を標準入出力で動かす
$initJs = @'
nem.call("set-option", {name: "remote-allow-write", value: true});
nem.defineCommand("chk.str", function () { return "hello"; }, "chk");
nem.defineCommand("chk.null", function () { return null; }, "chk");
nem.defineCommand("chk.obj", function () { return {b: 1, a: "x/y"}; }, "chk");
nem.defineCommand("chk.num", function () { return 42; }, "chk");
nem.defineCommand("chk.bool", function () { return true; }, "chk");
nem.defineCommand("chk.dot", function () { return "dot"; }, "chk");
nem.defineCommand("chk/slash", function () { return "slash"; }, "chk");
nem.defineCommand("chk+p", function () { return "p"; }, "chk");
nem.defineCommand("chk*star", function () { return "star"; }, "chk");
nem.defineCommand("chk:colon", function () { return "colon"; }, "chk");
nem.defineCommand("chk日cmd", function () { return "ja"; }, "chk");
nem.defineCommand("chk-long-" + "x".repeat(70), function () { return "long"; }, "chk");
nem.defineCommand("chk.dup", function () { return "dot"; }, "chk");
nem.defineCommand("chk/dup", function () { return "slash"; }, "chk");
'@
$B = Start-IfaceNem $Ctx "mcpB" $initJs
try {
    $sock = $B.Sb.Sock
    $tB = Invoke-IfaceCall $sock @{ id = 2; method = "tools" }
    Add-Rec "sock.tools.write-flag" @{ nilState = $nilState; tState = (B $tB.write) }
    $bNames = @($tB.result | ForEach-Object { $_.name })
    # never は書き換えを許しても一覧に出ない（仕様の名前ごと。仕様側の一覧は実機が知らない → 仕様の側の名前を使って確かめる）
    $specNever = @()
    # 仕様の neverCommands の名前は spec 抽出器と同じ規則で取る（実機の観測は「その名前が一覧に在るか」だけ）
    $specText = (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\remote-mcp.md")) -split "\r?\n"
    $ni = 0; for ($k = 0; $k -lt $specText.Count; $k++) { if ($specText[$k] -match '^\*\*neverCommands\*\*') { $ni = $k; break } }
    $k = $ni; while ($specText[$k] -notmatch '^```') { $k++ }; $k++
    while ($specText[$k] -notmatch '^```') { $specNever += @(($specText[$k] -replace '（.*$', '') -split '\s+' | Where-Object { $_ -match '^[a-z][a-z0-9-]*$' }); $k++ }
    # call-command で never は通らない（書き換えを許した下で。包んでも never は通らない）／整数でない数は誤り
    $o = (Invoke-IfaceSock $sock '{"id":6,"command":"call-command","args":{"name":"save-buffers-kill-terminal"}}') | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.error/call-command-never" @{ error = ([string]$o.error).Replace("save-buffers-kill-terminal", "<name>") }
    $o = (Invoke-IfaceSock $sock '{"id":8,"command":"goto-char","args":{"position":1.5}}') | ConvertFrom-Json -AsHashtable
    Add-Rec "sock.error/args-unreadable" @{ error = ([string]$o.error).Replace("goto-char", "<name>") }
    foreach ($n in $specNever) { Add-Rec "sock.never/$n" @{ listedWithWrite = (B ($bNames -contains $n)) } }

    $env = @{ NEM_SOCKET = $B.Sb.Sock }
    $lines = @(
        '{"jsonrpc":"2.0","id":101,"method":"initialize","params":{"protocolVersion":"1999-01-01"}}',
        '{"jsonrpc":"2.0","id":102,"method":"initialize"}',
        '{"jsonrpc":"2.0","id":103,"method":"ping"}',
        '{"jsonrpc":"2.0","method":"notifications/initialized"}',
        'これは JSON ではない',
        '{"jsonrpc":"2.0","id":104,"method":"resources/list"}',
        '{"jsonrpc":"2.0","id":105,"method":"tools/list"}'
    )
    $res = Invoke-IfaceExe $mcpExe @() $lines $B.Sb $env
    $by = @{}
    foreach ($l in $res.Out) { $o = $l | ConvertFrom-Json -AsHashtable; $by["$($o.id)"] = $o }
    $nOut = $res.Out.Count
    Add-Rec "rpc.notification" @{ reply = $(if ($nOut -eq 5) { "none" } else { "some" }) }   # id つきの要求 5 件に 5 つの応答。通知・読めない行では増えない
    Add-Rec "rpc.unparsable-line" @{ reply = $(if ($nOut -eq 5) { "none" } else { "some" }) }
    Add-Rec "rpc.stdin-eof" @{ exits = (B ($res.Code -eq 0)) }
    $u = $by["104"].error
    Add-Rec "rpc.unknown-method" @{ code = [string]$u.code; message = ([string]$u.message).Replace("resources/list", "<method>") }
    $mid = @{ "initialize" = "101"; "ping" = "103"; "tools/list" = "105" }
    foreach ($m in $mid.Keys) { $x = $by[$mid[$m]]; Add-Rec "rpc.method/$m" @{ supported = (B ($null -ne $x -and -not $x.ContainsKey("error"))) } }
    $i1 = $by["101"].result; $i2 = $by["102"].result
    Add-Rec "initialize.protocolVersion" @{ echo = (B ($i1.protocolVersion -eq "1999-01-01")); default = [string]$i2.protocolVersion }
    Add-Rec "initialize.serverInfo.name" @{ value = [string]$i1.serverInfo.name }
    $sv = [string]$i1.serverInfo.version
    $svOk = ($sv -match '^\d+\.\d+\.\d+\+spec\.(\d+\.\d+\.\d+)$')
    Add-Rec "initialize.serverInfo.version" @{ type = $(if ($i1.serverInfo.version -is [string]) { "string" } else { "other" }); shape = $(if ($svOk) { "<大>.<小>.<修>+spec.<仕様>" } else { "<解釈できない: $sv>" }); specPart = $(if ($svOk) { $Matches[1] } else { "" }) }
    Add-Rec "initialize.capabilities.tools.listChanged" @{ value = (B $i1.capabilities.tools.listChanged) }
    Add-Rec "initialize.capabilities.keys" @{ keys = (@($i1.capabilities.Keys | Sort-Object) -join ",") }
    $inst = [string]$i1.instructions
    if ($inst -match 'the user has open on (\S+)\. ') { $inst = $inst.Replace("open on " + $Matches[1] + ". ", "open on <OS>. ") }
    Add-Rec "initialize.instructions" @{ text = $inst }
    Add-Rec "initialize.keys" @{ keys = (@($i1.Keys | Sort-Object) -join ",") }
    Add-Rec "ping.result" @{ value = $(if ((@($by["103"].result.Keys)).Count -eq 0) { "{}" } else { "other" }) }
    Add-Rec "tools-list.cursor" @{ paging = $(if ($by["105"].result.ContainsKey("nextCursor")) { "cursor" } else { "none" }) }

    # tools/list の対応（socket の宣言 ⇔ MCP のツール）
    $mt = @($by["105"].result.tools)
    if ($mt.Count -ne $tB.result.Count) { throw "tools/list の件数が通信路と違う（通信路 $($tB.result.Count)・nem-mcp $($mt.Count)）" }
    $dst = @{}
    foreach ($sf in "name", "description", "input_schema") {
        $hits = @{}
        for ($k = 0; $k -lt $mt.Count; $k++) {
            $sv = ConvertTo-CanonH $tB.result[$k][$sf]
            if ($sf -eq "description" -and ($sv -eq (ConvertTo-CanonH "") -or $sv -eq "null")) { continue }
            foreach ($mf in @($mt[$k].Keys)) { if ($sv -eq (ConvertTo-CanonH $mt[$k][$mf]) -and ($sf -ne "description" -or $mf -ne "name")) { $hits[$mf] = ($hits[$mf] + 1) } }
        }
        $full = @($hits.Keys | Where-Object { $hits[$_] -ge ($mt.Count * 9 / 10) })     # ほぼ全部のツールで同じ値を持つ鍵
        $dst[$sf] = $(if ($full.Count -eq 1) { $full[0] } elseif ($full.Count -eq 0) { "<無>" } else { ($full | Sort-Object) -join "|" })
    }
    foreach ($sf in "name", "description", "input_schema") { Add-Rec "tools-list.map/$sf" @{ to = $dst[$sf] } }
    # ツール名の変換（仕様の例のコマンド＋確かめ用の名前）。仕様の例の名前は仕様の側と同じ規則で読む
    $specTextAll = (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\remote-mcp.md"))
    $exNames = @(); foreach ($m in [regex]::Matches($specTextAll, '(?m)^例: (.+)$')) { foreach ($x in [regex]::Matches($m.Groups[1].Value, '`([^`]+)`\s*→\s*`([^`]+)`')) { $exNames += $x.Groups[1].Value } }
    $mapOf = @{}
    for ($k = 0; $k -lt $mt.Count; $k++) { $mapOf[[string]$tB.result[$k].name] = [string]$mt[$k].name }
    foreach ($n in (@($exNames) + $ProbeNames | Sort-Object -Unique)) {
        Add-Rec "toolname/$n" @{ mcp = $(if ($mapOf.ContainsKey($n)) { $mapOf[$n] } else { "<無>" }) }
    }
    # 逆変換: ぶつかる 2 つ（chk.dup と chk/dup）。呼ぶと後から来た方（chk/dup）が動く。表に無い名前は受けた名前のまま
    $callLines = @(
        '{"jsonrpc":"2.0","id":201,"method":"tools/list"}',
        '{"jsonrpc":"2.0","id":202,"method":"tools/call","params":{"name":"chk_dup","arguments":{}}}',
        '{"jsonrpc":"2.0","id":203,"method":"tools/call","params":{"name":"chk.str"}}',
        '{"jsonrpc":"2.0","id":204,"method":"tools/call","params":{"name":"chk.null","arguments":{}}}',
        '{"jsonrpc":"2.0","id":205,"method":"tools/call","params":{"name":"chk.obj","arguments":{}}}',
        '{"jsonrpc":"2.0","id":206,"method":"tools/call","params":{"name":"chk.num","arguments":{}}}',
        '{"jsonrpc":"2.0","id":207,"method":"tools/call","params":{"name":"chk.bool","arguments":{}}}',
        '{"jsonrpc":"2.0","id":208,"method":"tools/call","params":{"name":"buffer-lines","arguments":{"start":"a"}}}',
        '{"jsonrpc":"2.0","id":209,"method":"tools/call","params":{"name":"point"}}'
    )
    $r2 = Invoke-IfaceExe $mcpExe @() $callLines $B.Sb $env
    $cb = @{}
    foreach ($l in $r2.Out) { $o = $l | ConvertFrom-Json -AsHashtable; $cb["$($o.id)"] = @{ o = $o; line = $l } }
    $txt = { param($k) [string]$cb[$k].o.result.content[0].text }
    $err = { param($k) [bool]$cb[$k].o.result.isError }
    $r3 = Invoke-IfaceExe $mcpExe @() @('{"jsonrpc":"2.0","id":401,"method":"tools/call","params":{"name":"chk.str"}}') $B.Sb $env
    $o3 = $r3.Out[0] | ConvertFrom-Json -AsHashtable
    Add-Rec "toolname.reverse-fallback" @{ unknown = $(if ($o3.result.content[0].text -ceq "hello") { "as-given" } else { "other:" + $o3.result.content[0].text }) }
    Add-Rec "toolname.collision" @{ winner = $(if ((& $txt "202") -eq "slash") { "later" } elseif ((& $txt "202") -eq "dot") { "earlier" } else { "other:" + (& $txt "202") }) }
    Add-Rec "call.text/string" @{ text = $(if ((& $txt "203") -eq "hello") { "result" } else { & $txt "203" }); isError = (B (& $err "203")) }
    Add-Rec "call.text/null" @{ text = (& $txt "204"); isError = (B (& $err "204")) }
    Add-Rec "call.text/composite" @{ text = $(if ((& $txt "205") -ceq '{"a":"x/y","b":1}') { "sorted-json" } else { & $txt "205" }); isError = (B (& $err "205")) }
    $sc = ((& $txt "206") -ceq "42") -and ((& $txt "207") -ceq "true")
    Add-Rec "call.text/scalar" @{ text = $(if ($sc) { "decimal-and-true-false" } else { (& $txt "206") + "/" + (& $txt "207") }); isError = (B ((& $err "206") -or (& $err "207"))) }
    $unimpl = if ((Get-ChildItem -LiteralPath (Join-Path $Ctx.Root "src") -Recurse -Include *.cpp,*.h | Select-String -SimpleMatch 'L"未実装: "' -List | Select-Object -First 1)) { "未実装: foo" } else { "<無>" }
    Add-Rec "sock.error/threw.1" @{ error = $unimpl }
    $sockErr = ([string](Invoke-IfaceCall $sock @{ id = 9; command = "buffer-lines"; args = @{ start = "a" } }).error)
    Add-Rec "call.text/fail" @{ text = $(if ((& $txt "208") -ceq $sockErr) { "error-or-失敗しました" } else { & $txt "208" }); isError = (B (& $err "208")) }
    Add-Rec "call.arguments-default" @{ value = $(if (-not (& $err "209")) { "{}" } else { "error:" + (& $txt "209") }) }
    Add-Rec "call.structuredContent" @{ present = (B $cb["209"].o.result.ContainsKey("structuredContent")) }
    Add-Rec "sock.env/NEM_SOCKET" @{ readBy = $(if ($nemOpened -and -not (& $err "209")) { "nem,nem-mcp" } else { "nem:$nemOpened" }) }
} finally { Stop-IfaceNem $B }

# ---- 口が無いとき（nem を起こさない。存在しない NEM_SOCKET）
$sb = New-IfaceSandbox $Ctx "mcpC"
try {
    $dead = Join-Path $sb.Dir "none.sock"
    $res = Invoke-IfaceExe $mcpExe @() @(
        '{"jsonrpc":"2.0","id":301,"method":"tools/list"}',
        '{"jsonrpc":"2.0","id":302,"method":"tools/call","params":{"name":"point"}}'
    ) $sb @{ NEM_SOCKET = $dead }
    $c = @{}; foreach ($l in $res.Out) { $o = $l | ConvertFrom-Json -AsHashtable; $c["$($o.id)"] = $o }
    Add-Rec "tools-list.no-socket" @{ code = [string]$c["301"].error.code; message = ([string]$c["301"].error.message).Replace($dead, "<つなぎ先>") }
    Add-Rec "call.text/nosock" @{ text = ([string]$c["302"].result.content[0].text).Replace($dead, "<path>"); isError = (B $c["302"].result.isError) }
    Add-Rec "rpc.method/tools/call" @{ supported = (B ($null -ne $c["302"] -and $null -eq $c["302"].error)) }
} finally { Remove-IfaceSandbox $sb }

# ---- 静的: 応答が来ないときの文と待ち時間（60 秒は実機で待たない。ソースの定数と文言から取る）
$srcCpp = Read-Utf8 (Join-Path $Ctx.Root "src\features\remote\RemoteServer.cpp")
$to = if ($srcRemote -match 'std::string ask\([^)]*int timeoutSeconds = (\d+)\)') { $Matches[1] } else { "<無>" }
Add-Rec "call.timeout" @{ seconds = $to }
$noReply = if ($srcCpp -match 'NemError\(L"(nem から応答がありません)"\)') { $Matches[1] } else { "<無>" }
Add-Rec "call.text/noreply" @{ text = $noReply; isError = "true" }
$specRef = $null
# 実機の残し（-Static 用）
Save-IfaceLiveCache $Ctx "mcp" @{ recs = @($out | ForEach-Object { @{ family = $_.family; id = $_.id; attrs = $_.attrs } }) }
$out.ToArray()
