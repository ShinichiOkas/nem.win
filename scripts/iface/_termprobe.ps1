# terminal 抽出器の実機の側（--drive の偽の端末）。-Static のときは使わない。
#   偽の端末: 台本に fake の行があると M-x terminal は ConPTY を起こさず、子へ書くはずのバイト列を「##### pty-write <16 進>」で出す。
#   キー → バイト列（§7.2）・マウス（§8.1）・terminal-screen の形（§9）を、仕様の表・例から作った試験の列で実機に通す。
$ErrorActionPreference = "Stop"

# 仕様の「バイト列」の書き方 → 16 進（"1B 5B 41"）。ESC・CR は名前、1 字は ASCII、2 桁の 16 進だけの並びはそのまま
function ConvertFrom-SpecBytes([string]$Expr) {
    $e = ($Expr -replace '（[^）]*）', '' -replace '[`]', '').Trim()
    if ($e -eq "") { return $null }
    if ($e -match '^([0-9A-Fa-f]{2})( [0-9A-Fa-f]{2})*$') { return $e.ToUpper() }
    $o = New-Object System.Collections.ArrayList
    foreach ($tok in ($e -split '\s+')) {
        if ($tok -eq "ESC") { [void]$o.Add("1B"); continue }
        if ($tok -eq "CR") { [void]$o.Add("0D"); continue }
        foreach ($ch in $tok.ToCharArray()) { [void]$o.Add(("{0:X2}" -f [int]$ch)) }
    }
    ($o -join " ")
}
function ConvertTo-Utf8Hex([string]$S) { (([System.Text.Encoding]::UTF8.GetBytes($S) | ForEach-Object { "{0:X2}" -f $_ }) -join " ") }

# 表 §7.2 と周りの文から (モード, キー) → 期待のバイト列（16 進）か ERR の列を作る。取れない行は _unextracted の文字列で返す
function Get-SpecKeyVectors([object]$Table, [string[]]$Lines) {
    $vec = [ordered]@{}; $unex = New-Object System.Collections.ArrayList
    function V([string]$mode, [string]$key, [string]$bytes) { if (-not $vec.Contains("$mode|$key")) { $vec["$mode|$key"] = $bytes } }
    foreach ($r in $Table.rows) {
        $c0 = $r[0]; $c1 = $r[1]
        $keys0 = [string[]](Get-InlineCode $c0)
        $plain0 = Remove-Md $c0
        $codes1 = [string[]](Get-InlineCode $c1)
        $done = $false
        if ($plain0 -match '^修飾つきの上の名前キー') {
            foreach ($m in [regex]::Matches($c1, '`([^`]+)` → `([^`]+)`')) { V "normal" $m.Groups[1].Value (ConvertFrom-SpecBytes $m.Groups[2].Value) }
            $done = $true
        } elseif ($plain0 -match '^C-a…C-z') {
            if ($c1 -match '0x1F') { foreach ($ch in [int][char]'a'..[int][char]'z') { V "normal" ("C-" + [char]$ch) ("{0:X2}" -f ($ch -band 0x1F)); V "normal" ("C-" + [char]($ch - 32)) ("{0:X2}" -f ($ch -band 0x1F)) } } else { [void]$unex.Add("§7.2 の C-a…C-z の式を読めない: $c1") }
            $done = $true
        } elseif ($plain0 -match '^上のどれでもなく') {
            # 例の文字（`a`・`あ`・`<`・`hello`）→ その文字列の UTF-8
            $tailTxt = $c0.Substring($c0.LastIndexOf("（")); foreach ($m in [regex]::Matches($tailTxt, '`([^`]+)`')) { V "normal" $m.Groups[1].Value (ConvertTo-Utf8Hex $m.Groups[1].Value) }
            $done = $true
        } elseif ($plain0 -match '^M-<キー>' -or $plain0 -match '^C-M-<文字>') {
            foreach ($m in [regex]::Matches($c1, '`([^`]+)`\s*→\s*`([^`]+)`')) { V "normal" $m.Groups[1].Value (ConvertFrom-SpecBytes $m.Groups[2].Value) }
            $done = $true
        } elseif ($keys0.Count -ge 1) {
            # 通常の行: キー（複数あれば順に）と、バイト列（スラッシュ・「・」で並べた物は順に対応）
            $keys = New-Object System.Collections.ArrayList
            if ($plain0 -match '〜' -and $keys0.Count -eq 2 -and $keys0[0] -match '^<f(\d+)>$') {
                $a = [int]$Matches[1]; $keys0[1] -match '^<f(\d+)>$' | Out-Null; $b = [int]$Matches[1]
                foreach ($n in $a..$b) { [void]$keys.Add("<f$n>") }
            } else { foreach ($k in $keys0) { [void]$keys.Add($k) } }
            $dec = $null
            if ($c1 -match 'DECCKM on なら `([^`]+)`') { $dec = $Matches[1] }
            $first = if ($codes1.Count -gt 0) { $codes1[0] } else { "" }
            $alts = @()
            if ($c1 -match 'n = ([\d・]+)') {                       # <f5>〜<f12>: ESC [ n ~ の n の並び
                $ns = @($Matches[1] -split '・' | Where-Object { $_ })
                foreach ($n in $ns) { $alts += (ConvertFrom-SpecBytes (($first -replace '\bn\b', $n))) }
            } elseif ($codes1.Count -ge $keys.Count -and $keys.Count -gt 1 -and $first -notmatch '/') {   # `ESC [ 2 ~`・`ESC [ 3 ~`… の並び
                foreach ($k in 0..($keys.Count - 1)) { $alts += (ConvertFrom-SpecBytes $codes1[$k]) }
            } elseif ($first -match '(.*\S)\s+(\S+(?:/\S+)+)$') {     # `ESC [ A/B/C/D`
                $head = $Matches[1]; $tail = $Matches[2] -split '/'
                foreach ($t in $tail) { $alts += (ConvertFrom-SpecBytes "$head $t") }
            } else {
                foreach ($k in $keys) { $alts += (ConvertFrom-SpecBytes $first) }
            }
            if ($alts.Count -ne $keys.Count) { [void]$unex.Add("§7.2 の行の対応が取れない: $plain0 → $c1"); continue }
            for ($i = 0; $i -lt $keys.Count; $i++) {
                V "normal" $keys[$i] $alts[$i]
                if ($dec) {
                    $dh = $dec -replace '(.*\S)\s+(\S+(?:/\S+)+)$', '$1 ' ; $dalts = @()
                    if ($dec -match '(.*\S)\s+(\S+(?:/\S+)+)$') { $h = $Matches[1]; foreach ($t in ($Matches[2] -split '/')) { $dalts += (ConvertFrom-SpecBytes "$h $t") } }
                    if ($dalts.Count -eq $keys.Count) { V "appcursor" $keys[$i] $dalts[$i] }
                }
            }
            # 「・」で並べた別名の行（`ESC`・`C-[`、`C-SPC`・`C-@`、`C-_`・`C-/`）は 1 つのバイト列
            $done = $true
        } else { [void]$unex.Add("§7.2 の行を読めない: $plain0") }
    }
    # 別名の行: 1 つのバイト列を複数のキーが共有（`ESC`・`C-[` → 1B）
    foreach ($r in $Table.rows) {
        $keys0 = [string[]](Get-InlineCode $r[0]); $codes1 = [string[]](Get-InlineCode $r[1])
        if ($keys0.Count -ge 2 -and $codes1.Count -eq 0 -and $r[1] -match '^`?([0-9A-F]{2})`?') { foreach ($k in $keys0) { V "normal" $k $Matches[1] } }
    }
    # 送れないキー（必須）: 文に挙がった物 → 誤り
    foreach ($l in $Lines) {
        if ($l -match '^- \*\*送れないキー\*\*') {
            foreach ($c in (Get-InlineCode $l)) { if ($c -in "<help>", "S-<backtab>") { V "normal" $c "ERR" } }
            if ($l -match '`<f13>` 以上') { V "normal" "<f13>" "ERR" }
            if ($l -match '`C-<数字>`') { V "normal" "C-1" "ERR" }
            if ($l -match '`C-<記号>`') { V "normal" "C-." "ERR" }
        }
    }
    [pscustomobject]@{ vectors = $vec; unex = @($unex) }
}

# §8.1 の例のコードの柵 → マウスの試験の列
function Get-SpecMouseVectors([string[]]$Fence) {
    $res = New-Object System.Collections.ArrayList; $unex = New-Object System.Collections.ArrayList
    $prev = $null
    foreach ($l in $Fence) {
        if ($l.Trim() -eq "") { continue }
        if ($l -notmatch '^(.*?)\s*→\s*(.+)$') { [void]$unex.Add("§8.1 の例を読めない: $l"); continue }
        $left = $Matches[1]; $bytes = ConvertFrom-SpecBytes $Matches[2]
        $v = @{ modes = $null; event = $null; button = 0; col = 0; row = 0; mods = "" }
        if ($prev) { $v.modes = $prev.modes; $v.button = $prev.button; $v.col = $prev.col; $v.row = $prev.row }
        if ($left -match '^(\d+(?:\+\d+)*)(（古い形）)?、') { $v.modes = @($Matches[1] -split '\+') }
        if ($left -match '左') { $v.button = 0 } elseif ($left -match '右') { $v.button = 2 } elseif ($left -match '中') { $v.button = 1 }
        if ($left -match '桁 (\d+)・行 (\d+)') { $v.col = [int]$Matches[1]; $v.row = [int]$Matches[2] }
        elseif ($left -match '\((\d+),(\d+)\)') { $v.col = [int]$Matches[1]; $v.row = [int]$Matches[2] }
        if ($left -match 'ホイール上') { $v.event = "wheel-up"; $v.button = 0 } elseif ($left -match 'ホイール下') { $v.event = "wheel-down"; $v.button = 0 }
        elseif ($left -match 'ドラッグ') { $v.event = "drag" } elseif ($left -match '離す') { $v.event = "release" } elseif ($left -match '押す') { $v.event = "press" }
        $mods = @(); if ($left -match 'Control') { $mods += "control" }; if ($left -match 'Shift') { $mods += "shift" }; if ($left -match 'Meta') { $mods += "meta" }
        $v.mods = ($mods -join " ")
        if (-not $v.event -or -not $v.modes) { [void]$unex.Add("§8.1 の例の事象・モードを読めない: $l"); continue }
        $v.bytes = $bytes
        $v.id = "modes=" + ($v.modes -join "+") + " event=" + $v.event + " button=" + $v.button + " col=" + $v.col + " row=" + $v.row + " mods=" + $(if ($v.mods) { $v.mods } else { "-" })
        $prev = $v
        [void]$res.Add($v)
    }
    [pscustomobject]@{ vectors = $res.ToArray(); unex = @($unex) }
}

# 偽の端末で台本を走らせ、pty-write の列と画面の行を返す
function Invoke-TermDrive([hashtable]$Ctx, [string]$ScriptText, [string]$Name) {
    $dir = Join-Path $Ctx.OutDir "term-probe"
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $f = Join-Path $dir ($Name + ".txt")
    [System.IO.File]::WriteAllText($f, $ScriptText, (New-Object System.Text.UTF8Encoding($false)))
    . (Join-Path $Ctx.Root "scripts\lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
    $global:LASTEXITCODE = 0
    $o = & (Join-Path $Ctx.Root "scripts\drive-check.ps1") -Script $f -Exe $Ctx.Exe 6>&1 2>&1
    $driveCode = $LASTEXITCODE
    $text = (($o | ForEach-Object { [string]$_ }) -join "`n")
    $dp = @(Get-DriveCaseProblems -Out $text -Code $driveCode -NoExpect)
    if ($dp.Count) { throw "drive の台本が失敗（$Name）: $($dp -join '; ')" }
    [System.IO.File]::WriteAllText((Join-Path $dir ($Name + ".out.txt")), $text, (New-Object System.Text.UTF8Encoding($false)))
    $text
}

function Get-DriveHead() {
    "fake 0 ok x`nsleep 1500`nkey M-x`ntype terminal`nkey RET`nsleep 800`n"
}
function Get-DriveEval2([string]$Js, [int]$SleepMs = 400) { "key M-x`ntype eval-expression`nkey RET`ntype $Js`nkey RET`nsleep $SleepMs`n" }

# pty-write の列を、マーカー（@@<番号>@@）で区切って 番号 → 16 進（"E" の印が付けば ERR）
function ConvertFrom-PtyWrites([string]$DriveOut) {
    $bytes = New-Object System.Collections.ArrayList
    foreach ($l in ($DriveOut -split "`n")) {
        if ($l -match '^##### pty-write(( [0-9A-F]{2})+)\s*$') { foreach ($h in ($Matches[1].Trim() -split ' ')) { [void]$bytes.Add([Convert]::ToByte($h, 16)) } }
    }
    $latin = [System.Text.Encoding]::GetEncoding(28591).GetString($bytes.ToArray())
    $res = @{}
    foreach ($m in [regex]::Matches($latin, '(?s)@@(\d+)@@(.*?)(?=@@\d+@@|\z)')) {
        $seg = $m.Groups[2].Value
        if ($seg.EndsWith("@@E")) { $res[[int]$m.Groups[1].Value] = "ERR" }
        else { $res[[int]$m.Groups[1].Value] = (([System.Text.Encoding]::GetEncoding(28591).GetBytes($seg) | ForEach-Object { "{0:X2}" -f $_ }) -join " ") }
    }
    $res
}

function ConvertTo-JsString([string]$S) { '"' + ($S.Replace('\', '\\').Replace('"', '\"')) + '"' }

# キーの試験の列 → 台本 → 実機の結果（キーごと）
function Invoke-KeyProbe([hashtable]$Ctx, $Vectors) {
    $esc = [string][char]27
    $res = @{}
    $idx = 0
    $all = @($Vectors.Keys)
    $script = New-Object System.Text.StringBuilder
    [void]$script.Append((Get-DriveHead))
    $order = @()
    foreach ($mode in "normal", "appcursor") {
        if ($mode -eq "appcursor") { [void]$script.Append("ptyout ${esc}[?1h`n") }
        $keys = @($all | Where-Object { $_ -like "$mode|*" })
        for ($b = 0; $b -lt $keys.Count; $b += 25) {
            $chunk = $keys[$b..([Math]::Min($b + 24, $keys.Count - 1))]
            $js = New-Object System.Text.StringBuilder
            [void]$js.Append("var K=[")
            [void]$js.Append(((@($chunk | ForEach-Object { ConvertTo-JsString ($_.Substring($_.IndexOf("|") + 1)) })) -join ","))
            [void]$js.Append("];K.forEach(function(k,i){nem.call(""terminal-send-string"",{text:""@@""+(" + $idx + "+i)+""@@""});try{nem.call(""terminal-send-key"",{key:k})}catch(e){nem.call(""terminal-send-string"",{text:""@@E""})}});1")
            [void]$script.Append((Get-DriveEval2 $js.ToString() 500))
            foreach ($k in $chunk) { $order += $k }
            $idx += $chunk.Count
        }
    }
    $out = Invoke-TermDrive $Ctx $script.ToString() "keys"
    $w = ConvertFrom-PtyWrites $out
    for ($i = 0; $i -lt $order.Count; $i++) { $res[$order[$i]] = $(if ($w.ContainsKey($i)) { $w[$i] } else { "<出力なし>" }) }
    $res
}

function Invoke-MouseProbe([hashtable]$Ctx, $Vectors) {
    $esc = [string][char]27
    $script = New-Object System.Text.StringBuilder
    [void]$script.Append((Get-DriveHead))
    for ($i = 0; $i -lt $Vectors.Count; $i++) {
        $v = $Vectors[$i]
        [void]$script.Append("ptyout ${esc}c`n")
        foreach ($m in $v.modes) { [void]$script.Append("ptyout ${esc}[?${m}h`n") }
        $js = 'nem.call("terminal-send-string",{text:"@@' + $i + '@@"});nem.call("terminal-mouse",{event:"' + $v.event + '",col:' + $v.col + ',row:' + $v.row + ',button:' + $v.button + ',modifiers:"' + $v.mods + '"});1'
        [void]$script.Append((Get-DriveEval2 $js 400))
    }
    $w = ConvertFrom-PtyWrites (Invoke-TermDrive $Ctx $script.ToString() "mouse")
    $res = @{}
    for ($i = 0; $i -lt $Vectors.Count; $i++) { $res[$Vectors[$i].id] = $(if ($w.ContainsKey($i)) { $w[$i] } else { "<出力なし>" }) }
    $res
}

# terminal-screen の戻り値の形（鍵と型）
function Invoke-ScreenProbe([hashtable]$Ctx) {
    $js = 'var r=nem.call("terminal-screen");function t(v){return Array.isArray(v)?"array":(v===null?"null":typeof v)};var o={};Object.keys(r).forEach(function(k){o[k]=t(r[k])});var c={};Object.keys(r.cursor).forEach(function(k){c[k]=t(r.cursor[k])});JSON.stringify({top:o,cursor:c})'
    $out = Invoke-TermDrive $Ctx ((Get-DriveHead) + (Get-DriveEval2 $js 500) + "dump scr`n") "screen"
    $line = @($out -split "`n" | Where-Object { $_ -match '^echo: \{' }) | Select-Object -First 1
    if (-not $line) { throw "terminal-screen の形を実機から取れない（drive の出力に echo が無い）" }
    ConvertFrom-Json ($line -replace '^echo: ', '')
}

# 履歴の上限（使用側）を実機で測る: 偽の端末へ ($Limit + 200) 行を出し、端末のバッファの全行数 − 画面の行数 = 実際に残った履歴の行数
# （定義の定数でなく、超えたら古い方から捨てる処理が実際に効く行数。仕様 §3.8）
function Invoke-ScrollbackProbe([hashtable]$Ctx, [int]$Limit) {
    $n = $Limit + 200
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append((Get-DriveHead))
    for ($i = 1; $i -le $n; $i += 400) {
        $part = (($i..([Math]::Min($i + 399, $n)) | ForEach-Object { "L$_" }) -join '\r\n') + '\r\n'
        [void]$sb.Append("ptyout $part`n")
    }
    $js = 'var s=nem.call("terminal-screen");var b=nem.call("buffer-lines",{start:1,count:1});JSON.stringify({rows:s.rows,b:b})'
    [void]$sb.Append((Get-DriveEval2 $js 1500))
    [void]$sb.Append("dump scrollback`n")
    $out = Invoke-TermDrive $Ctx $sb.ToString() "scrollback"
    $line = @($out -split "`n" | Where-Object { $_ -match '^echo: \{' }) | Select-Object -First 1
    if (-not $line) { throw "履歴の上限を実機から取れない（drive の出力に echo が無い）" }
    $j = ConvertFrom-Json ($line -replace '^echo: ', '')
    if ($j.b -notmatch '全 (\d+) 行') { throw "履歴の行数を取れない: $($j.b)" }
    [int]$Matches[1] - [int]$j.rows
}

# 子が終わったときに端末のバッファへ実際に出る文言: 偽の端末へ ptyexit 3 を送り、端末のバッファの本文（buffer-string）を返す
function Invoke-ExitMessageProbe([hashtable]$Ctx) {
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append((Get-DriveHead))
    [void]$sb.Append("ptyout hi" + [char]92 + "r" + [char]92 + "n`nptyexit 3`nsleep 800`n")
    $js = 'JSON.stringify({s:nem.call("buffer-string")})'
    [void]$sb.Append((Get-DriveEval2 $js 800))
    [void]$sb.Append("dump exit`n")
    $out = Invoke-TermDrive $Ctx $sb.ToString() "exitmsg"
    $line = @($out -split "`n" | Where-Object { $_ -match '^echo: \{' }) | Select-Object -First 1
    if (-not $line) { throw "子の終了の文言を実機から取れない（drive の出力に echo が無い）" }
    [string](ConvertFrom-Json ($line -replace '^echo: ', '')).s
}
