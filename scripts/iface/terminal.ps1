# 抽出器: terminal（docs\spec\terminal.md。仕様の表・文を規則で取り、実機の側はソースと実機で取る）
#   種類: terminal
#   spec 側 = docs\spec\terminal.md だけ（表の行を規則で読む。取れなかった表は _unextracted:terminal）
#   win 側  = 制御列の表は src\features\terminal\TerminalEmulator.cpp の分岐（case・比較）を静的に読む。
#             環境変数は ConPtyProcess.cpp・Terminal.cpp の設定の呼び出し。定数はソースの定数。
#             キー → バイト列・terminal-screen の形は実機（--drive の偽の端末。-Static では取らない＝両側とも出さない）
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
. (Join-Path $PSScriptRoot "_spec.ps1")
. (Join-Path $PSScriptRoot "_aiprobe.ps1")   # Get-SpecFence ほか
. (Join-Path $PSScriptRoot "_termprobe.ps1")
$fam = "terminal"
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
function Unex([string]$what) { Add (New-IfaceRec -Family "_unextracted:terminal" -Id $what) }

$lines = Get-SpecLines $Ctx "terminal.md"
$tables = Get-SpecTables $lines
$BQ = [string][char]2
function Fix-Tick([string]$s) { $s.Replace('`` ` ``', $BQ) }
function Cells([object]$row, [int]$n) { (Remove-Md (Fix-Tick $row[$n])).Replace($BQ, '`') }
function Raw([object]$row, [int]$n) { (Fix-Tick $row[$n]) }
function Not-Handled([string]$behavior) { $behavior -match '^\s*(未対応|無視)' }

# ---------------------------------------------------------------- 仕様の側（表の行 → 項目）
# 項目 = @{ kind; id; handled }（handled は「何かをする」か。無視・未対応は false）
$items = New-Object System.Collections.ArrayList
function Item([string]$kind, [string]$id, [bool]$handled) { [void]$items.Add(@{ kind = $kind; id = $id; handled = $handled }) }
$envRows = New-Object System.Collections.ArrayList          # @{ name; value }
$envRemove = New-Object System.Collections.ArrayList
$consts = @{}                                            # 名前 → 値（文字列）
$unextractedTables = New-Object System.Collections.ArrayList
$physKeys = New-Object System.Collections.Generic.HashSet[string]
$keyVec = $null; $mouseVec = $null; $screenSpec = $null
$palette = @{}
$inv = [System.Globalization.CultureInfo]::InvariantCulture
function Gray-Value([string]$s) { if ($s -match '灰\s*([\d\.]+)') { return ("{0:0.00}" -f [double]::Parse($Matches[1], $inv)) }; if ($s -match '白') { return "1.00" }; if ($s -match '黒') { return "0.00" }; return $s }
$grayOverride = @{}   # "dark:0" → 0.35

foreach ($t in $tables) {
    switch ($t.no) {
        "2.1" { }   # コマンドの表は登録簿（commands の種類）が引き受ける
        "6.1" { }   # 状態の名前・モードライン・キーは keymaps／commands（登録簿）と §5 の文
        "7.4" { }   # 送信系のコマンドの表は commands（登録簿）。誤りの文言は messages で引く
        "2.5" {
            foreach ($r in $t.rows) {
                $name = Cells $r 0
                if ($name -notmatch '^[A-Z_]+$') { continue }
                $v = Cells $r 1
                [void]$envRows.Add(@{ name = $name; value = $(if ($v -match '^[A-Za-z0-9_\-\.]+$') { $v } else { "<規則>" }) })
            }
        }
        "3.1" {
            foreach ($r in $t.rows) {
                $ids = @([regex]::Matches((Cells $r 0), '0x[0-9A-Fa-f]{2}') | ForEach-Object { $_.Value.ToUpper().Replace("0X", "0x") })
                foreach ($id in $ids) { Item "c0" $id (-not (Not-Handled (Cells $r 2))) }
            }
        }
        "3.2" {
            foreach ($r in $t.rows) {
                $c = (Cells $r 0) -replace '＋ 1 文字', '' -replace 'など', ''
                foreach ($tok in ($c -split '・| / ')) {
                    $x = ($tok.Trim() -replace '^ESC\s+', '').Trim()
                    if ($x.Length -eq 1) { Item "esc" $x (-not (Not-Handled (Cells $r 1))) }
                }
                if ($r[0] -match 'ESC \]' -and (Cells $r 1) -match '本文は (\d+) バイトまで') { $consts["osc-max"] = $Matches[1] }
            }
        }
        "3.3" {
            foreach ($r in $t.rows) {
                $c0 = Cells $r 0
                if ($c0 -match '^その他') { continue }
                foreach ($tok in ($c0 -split '・| / ')) {
                    $x = ($tok.Trim() -replace '\s+', '')
                    if ($x.Length -ge 1 -and $x.Length -le 2) { Item "csi" $x (-not (Not-Handled (Cells $r 2))) }
                }
            }
        }
        "3.4" {
            foreach ($r in $t.rows) {
                $c0 = Cells $r 0
                if ($c0 -match '^その他') { continue }
                foreach ($tok in ($c0 -split '・')) { if ($tok.Trim() -match '^\d+$') { Item "decset" $tok.Trim() (-not (Not-Handled (Cells $r 2))) } }
            }
        }
        "3.5" {
            foreach ($r in $t.rows) {
                $c = (Cells $r 0) -replace '（[^）]*）', ''
                $handled = -not (Not-Handled (Cells $r 1))
                foreach ($tok in ($c -split '・| / ')) {
                    $x = $tok.Trim() -replace ' など$', ''
                    if ($x -match '^(\d+)[–-](\d+)$') { foreach ($n in [int]$Matches[1]..[int]$Matches[2]) { Item "sgr" ([string]$n) $handled } }
                    elseif ($x -match '^(\d+);(\d+);') { Item "sgr" ($Matches[1] + ";" + $Matches[2]) $handled }
                    elseif ($x -match '^(\d+):(\d+)::') { Item "sgr" ($Matches[1] + ":" + $Matches[2] + "::") $handled }
                    elseif ($x -match '^\d+$') { Item "sgr" $x $handled }
                    elseif ($x -ne "") { Unex ("§3.5 の行を読めない: " + $x) }
                }
            }
        }
        "3.6" {
            foreach ($r in $t.rows) {
                $c = (Cells $r 0) -replace '（[^）]*）', ''
                foreach ($tok in ($c -split '・| / ')) {
                    $x = ($tok.Trim() -replace ' など$', '')
                    if ($x -match '^(\d+)') { Item "osc" $Matches[1] (-not (Not-Handled (Cells $r 1))) }
                }
            }
        }
        "11" { }    # 性能の目標の表（インタフェースでない。計測は scripts\perf.ps1）
        "13" { }    # 未実装・保留の一覧: §3 の表の handled=false（未対応）・§7.2 の「送れないキー」・§2.1 の登録簿（implemented）と同じ事実の再掲
        "7.1" {
            foreach ($r in $t.rows) {
                foreach ($c in (Get-InlineCode (Fix-Tick $r[1]))) { if ($c -ne $BQ) { [void]$physKeys.Add($c) } }
            }
            # 表の下の注（char モードで Insert を <insert> にする）
            for ($k = $t.line; $k -lt [Math]::Min($lines.Count, $t.line + $t.rows.Count + 6); $k++) { foreach ($c in (Get-InlineCode $lines[$k])) { if ($c -eq "<insert>") { [void]$physKeys.Add($c) } } }
            if ($physKeys.Contains("<f1>") -and $physKeys.Contains("<f12>")) { foreach ($n in 2..11) { [void]$physKeys.Add("<f$n>") } }
        }
        "4.5" {
            foreach ($r in $t.rows) {
                for ($k = 0; $k + 1 -lt $r.Count; $k += 2) {
                    if ($r[$k] -match '^\d+$' -and $r[$k + 1] -match '^\(([\d\.]+),\s*([\d\.]+),\s*([\d\.]+)\)$') {
                        $palette[$r[$k]] = ("{0:0.00},{1:0.00},{2:0.00}" -f [double]::Parse($Matches[1], $inv), [double]::Parse($Matches[2], $inv), [double]::Parse($Matches[3], $inv))
                    }
                }
            }
        }
        "7.2" { if (-not $Ctx.Static) { $keyVec = Get-SpecKeyVectors $t $lines; foreach ($u in $keyVec.unex) { Unex $u } } }   # 実機が要る（-Static では両側とも出さない）
        "8.1" { if (-not $Ctx.Static) { $mouseVec = Get-SpecMouseVectors (Get-SpecFence $lines "8.1" 0); foreach ($u in $mouseVec.unex) { Unex $u } } }
        default { [void]$unextractedTables.Add($t) }
    }
}
# 文言: 誤り「…」・インライン・コードのうち画面・バッファに出る文（プロセスの終了の行・エコー）。実装のどこかに断片が全部ある
$msgs = New-Object System.Collections.Generic.HashSet[string]
$fenceT = $false
foreach ($l in $lines) {
    if ($l.TrimStart() -match '^(```|~~~)') { $fenceT = -not $fenceT; continue }
    if ($fenceT) { continue }
    foreach ($c in (Get-InlineCode $l)) {
        if ($c -match '^"?(\\n)*\[Process |プロセスが終了しました|^端末: ') { if ($c -notmatch '\[Process exited \d+\]') { [void]$msgs.Add(($c.Trim('"') -replace '^(\\n)+', '' -replace '(\\n)+$', '')) } }   # 例の [Process exited 0] は雛形（<終了コード>）の見本
    }
    if ($l -match '誤り' -or $l -match '「…」') { foreach ($m in [regex]::Matches($l, '「([^」]+)」(?!の文言)')) { $x = $m.Groups[1].Value; if ($x -notmatch '^…\s' ) { [void]$msgs.Add($x) } } }
}
# 表でない文（定数・環境変数の消すもの）
foreach ($l in $lines) {
    if ($l -match '^消すもの:') { foreach ($c in (Get-InlineCode $l)) { if ($c -match '^[A-Z_]+$') { [void]$envRemove.Add($c) } } }
    if ($l -match '履歴は \*\*(\d+) 行\*\*まで') { $consts["scrollback"] = $Matches[1] }
    if ($l -match '引数は (\d+) で頭打ち') { $consts["csi-param-max"] = $Matches[1] }
    if ($l -match '(\d+)ms（画面の 1 コマ程度）に 1 回へまとめる') { $consts["copy-interval-ms"] = $Matches[1] }
    if ($l -match '暗い外観では 0 → ([^・]+)・7 → ([^・]+)・15 → ([^、]+)、明るい外観では 0 → ([^・]+)・7 → ([^・]+)・15 → ([^。]+)') {
        $grayOverride["dark:0"] = Gray-Value $Matches[1]; $grayOverride["dark:7"] = Gray-Value $Matches[2]; $grayOverride["dark:15"] = Gray-Value $Matches[3]
        $grayOverride["light:0"] = Gray-Value $Matches[4]; $grayOverride["light:7"] = Gray-Value $Matches[5]; $grayOverride["light:15"] = Gray-Value $Matches[6]
    }
    if ($l -match '色立方体（各成分 ([\d, ]+)）。(\d+)–(\d+) は灰色（(\d+) \+ (\d+)×\(n−(\d+)\)）') {
        $consts["cube-levels"] = (($Matches[1] -split ',\s*') -join ",")
        $consts["gray-ramp"] = ($Matches[4] + "+" + $Matches[5] + "*(n-" + $Matches[6] + ")")
    }
}
# 取れなかった表は未抽出（§11 は性能の目標・§13 は保留の一覧・§7.1 は物理キー・§4.5 は表示の推奨）
foreach ($t in $unextractedTables) { Unex ("表 §" + $t.no + "（" + $t.heading + "）: " + ($t.header -join " | ")) }

if ($Party -eq "spec") {
    foreach ($i in $items) { Add (New-IfaceRec -Family $fam -Id ($i.kind + ":" + $i.id) -Attrs @{ handled = [string]$i.handled }) }
    foreach ($e in $envRows) { Add (New-IfaceRec -Family $fam -Id ("env:" + $e.name) -Attrs @{ value = $e.value }) }
    foreach ($n in $envRemove) { Add (New-IfaceRec -Family $fam -Id ("envremove:" + $n)) }
    foreach ($k in ($consts.Keys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("const:" + $k) -Attrs @{ value = $consts[$k] }) }
    foreach ($k in ($physKeys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("physkey:" + $k)) }
    if (-not $Ctx.Static) {
        foreach ($k in $keyVec.vectors.Keys) { $mk = $k.Split("|", 2); Add (New-IfaceRec -Family $fam -Id ("key:" + $mk[0] + ":" + $mk[1]) -Attrs @{ bytes = $keyVec.vectors[$k] }) }
        foreach ($v in $mouseVec.vectors) { Add (New-IfaceRec -Family $fam -Id ("mouse:" + $v.id) -Attrs @{ bytes = $v.bytes }) }
        $scr = Get-SpecFence $lines "9" 0
        if ($null -eq $scr) { Unex "§9 の terminal-screen の例（コードの柵）を取れない" }
        else {
            $j = ConvertFrom-Json (($scr -join "`n"))
            function Ty($v) { if ($v -is [array]) { "array" } elseif ($v -is [bool]) { "boolean" } elseif ($v -is [string]) { "string" } elseif ($v -is [pscustomobject]) { "object" } elseif ($null -eq $v) { "null" } else { "number" } }
            foreach ($pn in $j.PSObject.Properties.Name) { Add (New-IfaceRec -Family $fam -Id ("screen:" + $pn) -Attrs @{ type = (Ty $j.$pn) }) }
            foreach ($pn in $j.cursor.PSObject.Properties.Name) { Add (New-IfaceRec -Family $fam -Id ("screen:cursor." + $pn) -Attrs @{ type = (Ty $j.cursor.$pn) }) }
        }
    }
    foreach ($m in ($msgs | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("msg:" + $m) -Attrs @{ inImpl = "True" }) }
    foreach ($k in ($palette.Keys | Sort-Object { [int]$_ })) { Add (New-IfaceRec -Family $fam -Id ("color16:" + $k) -Attrs @{ rgb = $palette[$k] }) }
    foreach ($k in ($grayOverride.Keys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("color16gray:" + $k) -Attrs @{ gray = $grayOverride[$k] }) }
    return $out.ToArray()
}

# ---------------------------------------------------------------- win の側（ソースの静的な読み）
$emu = Read-Utf8 (Join-Path $Ctx.Root "src\features\terminal\TerminalEmulator.cpp")
$emuH = Read-Utf8 (Join-Path $Ctx.Root "src\features\terminal\TerminalEmulator.h")
$conpty = Read-Utf8 (Join-Path $Ctx.Root "src\features\terminal\ConPtyProcess.cpp")
$term = Read-Utf8 (Join-Path $Ctx.Root "src\features\terminal\Terminal.cpp")

$impl = @{}   # kind → HashSet（実装が分岐で持つ ID）
foreach ($k in "c0", "esc", "csi", "decset", "sgr", "osc") { $impl[$k] = New-Object System.Collections.Generic.HashSet[string] }
$c0 = Get-CppFunctionBody $emu "TerminalEmulator::c0"
foreach ($m in [regex]::Matches($c0, 'case (0x[0-9A-Fa-f]{2}):')) { [void]$impl["c0"].Add($m.Groups[1].Value.ToUpper().Replace("0X", "0x")) }
if ((Get-CppFunctionBody $emu "TerminalEmulator::ground") -match 'b == 0x1B') { [void]$impl["c0"].Add("0x1B") }
$esc = Get-CppFunctionBody $emu "TerminalEmulator::escape"
foreach ($m in [regex]::Matches($esc, "case '(.)':")) { [void]$impl["esc"].Add($m.Groups[1].Value) }
$csi = Get-CppFunctionBody $emu "TerminalEmulator::csiDispatch"
foreach ($m in [regex]::Matches($csi, "case '(.)':")) { [void]$impl["csi"].Add($m.Groups[1].Value) }
if ($csi -match "priv_ == '>'[^\n]*f == '(.)'") { [void]$impl["csi"].Add(">" + $Matches[1]) }
$pm = Get-CppFunctionBody $emu "TerminalEmulator::privateMode"
foreach ($m in [regex]::Matches($pm, 'case (\d+):')) { [void]$impl["decset"].Add($m.Groups[1].Value) }
$sgr = Get-CppFunctionBody $emu "TerminalEmulator::sgr"
foreach ($m in [regex]::Matches($sgr, 'v == (\d+)')) { if ($m.Groups[1].Value -ne "38" -and $m.Groups[1].Value -ne "48") { [void]$impl["sgr"].Add($m.Groups[1].Value) } }   # 38・48 は下の続き（;5・;2・:2::）で出す
foreach ($m in [regex]::Matches($sgr, 'v >= (\d+) && v <= (\d+)')) { foreach ($n in [int]$m.Groups[1].Value..[int]$m.Groups[2].Value) { [void]$impl["sgr"].Add([string]$n) } }
foreach ($c in "38", "48") {
    if ($sgr -match "v == $c\b" -and $sgr -match 'mode == 5') { [void]$impl["sgr"].Add("$c;5") }
    if ($sgr -match "v == $c\b" -and $sgr -match 'mode == 2') { [void]$impl["sgr"].Add("$c;2") }
    # 仕様は 38 の形（38:2::r:g:b）だけを書く。48 は同じ規則なので、仕様の行に合わせて 38 だけ出す
    if ($c -eq "38" -and $sgr -match "v == $c\b" -and $sgr -match 'params_\[k\] < 0') { [void]$impl["sgr"].Add("${c}:2::") }
}
$osc = Get-CppFunctionBody $emu "TerminalEmulator::oscDispatch"
foreach ($m in [regex]::Matches($osc, 'n == (\d+)')) { [void]$impl["osc"].Add($m.Groups[1].Value) }

foreach ($kind in $impl.Keys) {
    $ids = New-Object System.Collections.Generic.HashSet[string]
    foreach ($i in $items) { if ($i.kind -eq $kind) { [void]$ids.Add($i.id) } }
    foreach ($x in $impl[$kind]) { [void]$ids.Add($x) }
    foreach ($id in $ids) { Add (New-IfaceRec -Family $fam -Id ($kind + ":" + $id) -Attrs @{ handled = [string]$impl[$kind].Contains($id) }) }
}

# 環境変数: set(L"X", L"v")・emplace_back(L"X", L"v")・vars.erase(L"X")
$envImpl = @{}
foreach ($src in $conpty, $term) {
    foreach ($ln in ($src -split "\r?\n")) {
        $m = [regex]::Match($ln, '(?:^|[^A-Za-z0-9_])(?:set|emplace_back)\(L"([A-Z_]+)",\s*(.*?)\)\)?;\s*(?://.*)?$')
        if (-not $m.Success) { continue }
        $arg = $m.Groups[2].Value.Trim()
        $envImpl[$m.Groups[1].Value] = $(if ($arg -match '^L"([^"]*)"$') { $Matches[1] } else { "<規則>" })
    }
}
foreach ($k in ($envImpl.Keys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("env:" + $k) -Attrs @{ value = $envImpl[$k] }) }
foreach ($m in [regex]::Matches($conpty, 'vars\.erase\(L"([A-Z_]+)"\)')) { Add (New-IfaceRec -Family $fam -Id ("envremove:" + $m.Groups[1].Value)) }

# 定数
function Const([string]$name, [string]$src, [string]$re) { $m = [regex]::Match($src, $re); if ($m.Success) { Add (New-IfaceRec -Family $fam -Id ("const:" + $name) -Attrs @{ value = $m.Groups[1].Value }) } }
if ($Ctx.Static) { Const "scrollback" $emuH 'kMaxScrollback\s*=\s*(\d+)' }   # 実機（-Static でない）は、超えたら捨てる処理が実際に残す行数を測る（下）
Const "osc-max" $emu 'kMaxOsc\s*=\s*(\d+)'
Const "csi-param-max" $emu 'kMaxParam\s*=\s*(\d+)'
Const "copy-interval-ms" $term 'kCoalesce\s*=\s*std::chrono::milliseconds\((\d+)\)'

# 文言: 実機が実際に出す物（子が終わったときの行）は実機で取る（偽の端末に ptyexit を送り、端末のバッファの本文を読む）。ほかは実装のどこかに断片が全部ある（補助。-Static ではこちらだけ）
$corpus = Get-ImplCorpus $Ctx @("src", "include", "js", "resources")
$exitText = $null
if (-not $Ctx.Static) { $exitText = Invoke-ExitMessageProbe $Ctx }
foreach ($m in ($msgs | Sort-Object)) {
    $frags = Get-MessageFragments $m
    $ok = $frags.Count -gt 0
    foreach ($f in $frags) { if (-not $corpus.Contains($f)) { $ok = $false; break } }
    if ($null -ne $exitText -and $m.StartsWith("[Process exited")) {
        # 実機が出した行に、仕様の文言（<終了コード> の穴は数字）が当たるか。静的な断片の存在では通さない
        $rx = [regex]::Escape($m) -replace '<[^>]*>', '-?\d+'
        $ok = ($exitText -match $rx)
    }
    Add (New-IfaceRec -Family $fam -Id ("msg:" + $m) -Attrs @{ inImpl = [string]$ok })
}
# 物理キー → 表記（ShellKeys.cpp の namedBase と keyNameFor）
$keys = Read-Utf8 (Join-Path $Ctx.Root "src\shell\ShellKeys.cpp")
$nb = Get-CppFunctionBody $keys "namedBase"
foreach ($m in [regex]::Matches($nb, 'return L"([^"]+)";')) { Add (New-IfaceRec -Family $fam -Id ("physkey:" + $m.Groups[1].Value)) }
$kn = Get-CppFunctionBody $keys "keyNameFor"
foreach ($m in [regex]::Matches($kn, 'return L"([^"]+)";')) { if ($m.Groups[1].Value -match '^(S-RET|<backtab>)$') { Add (New-IfaceRec -Family $fam -Id ("physkey:" + $m.Groups[1].Value)) } }
if ($kn -match "k\.vk == '2'\)\s*base = L'@'") { Add (New-IfaceRec -Family $fam -Id "physkey:C-@") }

# 16 色・色立方体・灰色の段（ShellRules.cpp の resolveColor）
$rules = Read-Utf8 (Join-Path $Ctx.Root "src\boundary\ShellRules.cpp")
$a16 = [regex]::Match($rules, 'kAnsi16\[16\]\s*=\s*\{([^}]*)\}')
if ($a16.Success) {
    $hex = @([regex]::Matches($a16.Groups[1].Value, '0x([0-9A-Fa-f]{6})') | ForEach-Object { $_.Groups[1].Value })
    for ($n = 0; $n -lt $hex.Count; $n++) {
        $v = [Convert]::ToInt32($hex[$n], 16)
        Add (New-IfaceRec -Family $fam -Id ("color16:" + $n) -Attrs @{ rgb = ("{0:0.00},{1:0.00},{2:0.00}" -f ((($v -shr 16) -band 255) / 255.0), ((($v -shr 8) -band 255) / 255.0), (($v -band 255) / 255.0)) })
    }
}
foreach ($m in [regex]::Matches($rules, 'i == (\d+)\) return dark \? gray\((\d+)\) : gray\((\d+)\)')) {
    Add (New-IfaceRec -Family $fam -Id ("color16gray:dark:" + $m.Groups[1].Value) -Attrs @{ gray = ("{0:0.00}" -f ([int]$m.Groups[2].Value / 255.0)) })
    Add (New-IfaceRec -Family $fam -Id ("color16gray:light:" + $m.Groups[1].Value) -Attrs @{ gray = ("{0:0.00}" -f ([int]$m.Groups[3].Value / 255.0)) })
}
$lv = [regex]::Match($rules, 'return x == 0 \? 0u : static_cast<std::uint32_t>\((\d+) \+ x \* (\d+)\)')
if ($lv.Success) { Add (New-IfaceRec -Family $fam -Id "const:cube-levels" -Attrs @{ value = ((0..5 | ForEach-Object { if ($_ -eq 0) { 0 } else { [int]$lv.Groups[1].Value + $_ * [int]$lv.Groups[2].Value } }) -join ",") }) }
$gr = [regex]::Match($rules, 'return gray\((\d+) \+ \(i - (\d+)\) \* (\d+)\)')
if ($gr.Success) { Add (New-IfaceRec -Family $fam -Id "const:gray-ramp" -Attrs @{ value = ($gr.Groups[1].Value + "+" + $gr.Groups[3].Value + "*(n-" + $gr.Groups[2].Value + ")") }) }

# ---- 実機（偽の端末。-Static では取らない）
if (-not $Ctx.Static) {
    $kr = Invoke-KeyProbe $Ctx $keyVec.vectors
    foreach ($k in $keyVec.vectors.Keys) { $mk = $k.Split("|", 2); Add (New-IfaceRec -Family $fam -Id ("key:" + $mk[0] + ":" + $mk[1]) -Attrs @{ bytes = $kr[$k] }) }
    $mr = Invoke-MouseProbe $Ctx $mouseVec.vectors
    foreach ($v in $mouseVec.vectors) { Add (New-IfaceRec -Family $fam -Id ("mouse:" + $v.id) -Attrs @{ bytes = $mr[$v.id] }) }
    $lim = 5000; if ($consts -and $consts.ContainsKey("scrollback")) { $lim = [int]$consts["scrollback"] }   # 仕様の上限（なければ 5000）に 200 行足して出す
    Add (New-IfaceRec -Family $fam -Id "const:scrollback" -Attrs @{ value = [string](Invoke-ScrollbackProbe $Ctx $lim) })
    $sc = Invoke-ScreenProbe $Ctx
    foreach ($pn in $sc.top.PSObject.Properties.Name) { Add (New-IfaceRec -Family $fam -Id ("screen:" + $pn) -Attrs @{ type = $sc.top.$pn }) }
    foreach ($pn in $sc.cursor.PSObject.Properties.Name) { Add (New-IfaceRec -Family $fam -Id ("screen:cursor." + $pn) -Attrs @{ type = $sc.cursor.$pn }) }
}
$out.ToArray()
