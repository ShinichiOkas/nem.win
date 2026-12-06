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
    $t = [regex]::Replace($s, "nem \d+\.\d+\.\d+ \(spec [^,]+, [^,]+, \d{4}-\d\d-\d\d \d\d:\d\d\)", "nem <大版>.<小版>.<修正番号> (spec <仕様の版>, <commit>, <ビルドの日時>)")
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


# 版の文の状態 2〜4（置かれた版が新しい・古い・読めない）: 実行ファイルの写しを隔離した場所で起こし、走っている間に置かれた物を替えて version の文を見る
#（手順は scripts\version-test.ps1 と同じ。--drive の touch/waitfile の握手。起こすのは最初の写しだけ。版の情報を書き換えた物は起こさない）
function Get-VersionStates([hashtable]$Ctx, [int]$Wait = 9000) {
    $keep = Join-Path $Ctx.OutDir "drive-help-output-versions.json"
    if ($Ctx.Static) {
        if (-not (Test-Path -LiteralPath $keep)) { throw "実機を取れない（-Static。直近の記録 $keep が無い）" }
        $t0 = (Get-Item -LiteralPath $keep).LastWriteTimeUtc
        foreach ($dep in @($Ctx.Exe, (Join-Path $PSScriptRoot "help-output.ps1"))) {
            if ((Test-Path -LiteralPath $dep) -and (Get-Item -LiteralPath $dep).LastWriteTimeUtc -gt $t0) { throw "実機の記録が古い（$keep より $dep が新しい）。-Static を付けずに取り直す" }
        }
        $o = ConvertFrom-Json (Read-Utf8 $keep); $h = @{}; foreach ($pr in $o.PSObject.Properties) { $h[$pr.Name] = $pr.Value }; return $h
    }
    $exe = (Resolve-Path $Ctx.Exe).Path
    $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ifver-" + $PID)
    $app = Join-Path $tmp "app"; $work = Join-Path $tmp "work"
    New-Item -ItemType Directory -Force -Path $app, $work | Out-Null
    $exeCopy = Join-Path $app "nem.exe"
    Copy-Item -LiteralPath $exe -Destination $exeCopy
    Copy-Item -LiteralPath (Join-Path (Split-Path $exe -Parent) "nem-resources") -Destination (Join-Path $app "nem-resources") -Recurse
    $pv = [string](Get-Item -LiteralPath $exeCopy).VersionInfo.ProductVersion
    if ($pv -notmatch '^(\S+) \(spec (\S+), (\S+), (\d{4}-\d\d-\d\d \d\d:\d\d)\)$') { throw "版の情報が読めない: $pv" }
    $time = $Matches[4]
    $text = [System.Text.Encoding]::Unicode.GetString([System.IO.File]::ReadAllBytes($exeCopy))
    $m = [regex]::Match($text, [regex]::Escape($time) + ':\d\d')
    if (-not $m.Success) { $text = [System.Text.Encoding]::Unicode.GetString([System.IO.File]::ReadAllBytes($exeCopy), 1, (Get-Item -LiteralPath $exeCopy).Length - 1); $m = [regex]::Match($text, [regex]::Escape($time) + ':\d\d') }
    if (-not $m.Success) { throw "NemBuildTime が読めない" }
    $full = $m.Value
    $latin = [System.Text.Encoding]::GetEncoding(28591)
    function Write-Restamped([string]$to, [string]$newTime) {
        $s = $latin.GetString([System.IO.File]::ReadAllBytes($exe))
        $a = $latin.GetString([System.Text.Encoding]::Unicode.GetBytes($full)); $b = $latin.GetString([System.Text.Encoding]::Unicode.GetBytes($newTime))
        [System.IO.File]::WriteAllBytes($to, $latin.GetBytes($s.Replace($a, $b)))
    }
    $names = @("newer", "older", "missing")
    $lines = @("sleep $Wait", "key M-x", "dump __ready", "key C-g")
    foreach ($n in $names) { $lines += "touch $work\s$n", "waitfile $work\g$n", "key M-:", "type nem.call(`"version`")", "key RET", "dump $n" }
    $steps = Join-Path $work "steps.txt"; $outf = Join-Path $work "out.txt"
    [System.IO.File]::WriteAllText($steps, (($lines -join "`n") + "`n"), $script:DUtf8)
    $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"; NEM_NO_CLIPBOARD = "1"; NEM_SHELL_OFFSCREEN = "1" }
    $saved = @{}
    foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
    . (Join-Path $Ctx.Root "scripts\lock.ps1")
    $lock = Enter-NemLock
    $p = $null; $aside = 0; $res = @{}; $notReady = $false
    try {
        $p = Start-Process -FilePath $exeCopy -ArgumentList "--drive", ('"' + $steps + '"'), ('"' + $outf + '"') -WorkingDirectory $work -PassThru
        $null = $p.Handle
        foreach ($n in $names) {
            $until = (Get-Date).AddSeconds(120)
            while (-not (Test-Path -LiteralPath "$work\s$n") -and -not $p.HasExited -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 50 }
            if (-not (Test-Path -LiteralPath "$work\s$n")) { throw "段 $n の合図が来ない（exited=$($p.HasExited)）" }
            switch ($n) {
                "newer" { $aside++; [System.IO.File]::Move($exeCopy, "$exeCopy.$aside.deleteme"); Write-Restamped $exeCopy ("2999" + $full.Substring(4)) }
                "older" { Write-Restamped $exeCopy ("1999" + $full.Substring(4)) }
                "missing" { $aside++; [System.IO.File]::Move($exeCopy, "$exeCopy.$aside.deleteme") }
            }
            [System.IO.File]::WriteAllText("$work\g$n", "")
        }
        if (-not $p.WaitForExit(120000)) { throw "終わらない" }
        $txt = [System.IO.File]::ReadAllText($outf, $script:DUtf8)
        . (Join-Path $Ctx.Root "scripts\lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
        $dp = @(Get-DriveRawProblems -Out $txt -Code $p.ExitCode -NoKeyError)
        if ($dp.Count) { throw "nem --drive が失敗: $($dp -join '; ')" }
        $ready = $false
        foreach ($part in ($txt -split "##### ")) {
            $head = ($part -split "`r?`n")[0].Trim()
            $mm = [regex]::Match($part, '(?m)^echo: (.*?)\r?$')
            if ($head -eq "dump __ready" -and $part -match "(?m)^mb: ") { $ready = $true }
            if ($head -like "dump *" -and $mm.Success) { $res[$head.Substring(5)] = $mm.Groups[1].Value }
        }
        if (-not $ready) { $notReady = $true }
    } finally {
        if ($p -and -not $p.HasExited) { $p.Kill(); $null = $p.WaitForExit(5000) }
        Exit-NemLock $lock
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
        for ($i = 0; $i -lt 30 -and (Test-Path -LiteralPath $tmp); $i++) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue; if (Test-Path -LiteralPath $tmp) { Start-Sleep -Milliseconds 500 } }
    }
    if ($notReady) { return $null }   # 同梱の JS の読み込みが済む前に走った（待ちを延ばして撮り直す）
    foreach ($k in @($res.Keys)) { $res[$k] = Hide-DLocal ([string]$res[$k]) $Ctx }
    $res["__path"] = Hide-DLocal $exeCopy $Ctx
    New-Item -ItemType Directory -Force -Path $Ctx.OutDir | Out-Null
    [System.IO.File]::WriteAllText($keep, ($res | ConvertTo-Json), $script:DUtf8)
    $res
}
# 観測した version の文を、仕様の雛形（<版>・<置かれた版>・<場所>・<理由>）に戻す
function ConvertTo-VersionState([string]$Text, [string]$Path) {
    $s = $Text.Replace($Path, "<場所>")
    $stampRe = "\d+\.\d+\.\d+ \(.+?, \d{4}-\d\d-\d\d \d\d:\d\d\)"
    if ($s -match "^nem ") {
        $s = [regex]::Replace($s, "^nem $stampRe", "nem <版>")
        $s = [regex]::Replace($s, "読めません（[^）]*）", "読めません（<理由>）")
        return $s
    }
    $first = $true
    $s = [regex]::Replace($s, $stampRe, { param($m) if ($script:vFirst) { $script:vFirst = $false; "<置かれた版>" } else { "<版>" } })
    $s
}

# ---------- 実機 ----------
$reg = Get-WinRegistry $Ctx
foreach ($k in $keys.Keys) {
    $b = @($reg.keymaps.global | Where-Object { $_.key -ceq $k })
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
        if ($l.StartsWith("| ", [System.StringComparison]::Ordinal)) { $grp += $l.Substring(2) }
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
if ($v -match "^nem \d+\.\d+\.\d+ \(spec [^,]+, [^,]+, \d{4}-\d\d-\d\d \d\d:\d\d\)") { Add (New-IfaceRec -Family help-output -Id "version:format" -Attrs @{ template = (ConvertTo-VerTemplate ($Matches[0])) }) }
# 状態 1（同じ版）: 動いている版と置かれた版が同じ。<版>・<場所> を雛形に戻す
if ($v -match "^nem (\d+\.\d+\.\d+ \(spec [^,]+, [^,]+, \d{4}-\d\d-\d\d \d\d:\d\d\)) 置かれた版と同じ (.+)$") { Add (New-IfaceRec -Family help-output -Id "version:state1" -Attrs @{ template = "nem <版> 置かれた版と同じ <場所>" }) }
# 版の文の状態 2〜4（実行ファイルの差し替えを --drive の握手で作る）
$vs = $null
foreach ($w in 9000, 20000, 45000) { $vs = Get-VersionStates $Ctx $w; if ($vs) { break } }
if (-not $vs) { throw "版の文の観測で同梱の JS の読み込みが済まない（待ち 45 秒まで試した）" }
$vp = [string]$vs["__path"]
$stateOf = @{ newer = "version:state2"; older = "version:state3"; missing = "version:state4" }
foreach ($n in "newer", "older", "missing") {
    if (-not $vs.ContainsKey($n)) { continue }
    $script:vFirst = $true
    $tpl = ConvertTo-VersionState ([string]$vs[$n]) $vp
    Add (New-IfaceRec -Family help-output -Id $stateOf[$n] -Attrs @{ template = $tpl })
}
$out.ToArray()
