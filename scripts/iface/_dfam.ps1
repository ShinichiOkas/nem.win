# display・minibuffer・macros-registers・help-output の抽出器が共有する道具（dot-source。_lib.ps1 の後で読む）。
#   仕様の側: docs\spec の見出し・表・コードの段落の規則的な形を機械で取る（手で書き写さない）
#   実機の側: nem --drive（窓なし・画面の外。SendInput 等は使わない）を隔離環境で走らせ、dump の出力を構造にする
$ErrorActionPreference = "Stop"
$script:DUtf8 = New-Object System.Text.UTF8Encoding($false)
$script:BT = [string][char]96

# ---------- 仕様の側 ----------
# 見出し（"## 6." や "### 9.2" など）から次の同じ階層以上の見出しまでの行を返す
function Get-DSection([string[]]$Lines, [string]$HeadingRegex) {
    $start = -1; $level = 0
    for ($i = 0; $i -lt $Lines.Count; $i++) {
        if ($Lines[$i] -match "^(#+)\s+(.*)$") { $hl = $Matches[1].Length; $ht = $Matches[2]; if ($ht -match $HeadingRegex) { $start = $i; $level = $hl; break } }
    }
    if ($start -lt 0) { throw "仕様に見出しが無い: $HeadingRegex" }
    $end = $Lines.Count
    for ($j = $start + 1; $j -lt $Lines.Count; $j++) {
        if ($Lines[$j] -match "^(#+)\s") { if ($Matches[1].Length -le $level) { $end = $j; break } }
    }
    , @($Lines[$start..($end - 1)])
}
function Get-DSpecLines([hashtable]$Ctx, [string]$File) {
    , @((Read-Utf8 (Join-Path $Ctx.Root ("docs\spec\" + $File))) -split "\r?\n")
}
# 行の中の ` ` で囲んだ部分を全部（順に）
function Get-DSpans([string]$Line) {
    $o = @(); foreach ($m in [regex]::Matches($Line, '`([^`]+)`')) { $o += $m.Groups[1].Value }
    return $o
}
# Markdown の表: 最初の「|---|」の行の前を見出し行、後ろを行とする。セルは前後の空白を除いた生の文字列
function Get-DTables([string[]]$Lines) {
    $tables = @(); $cur = $null
    foreach ($l in $Lines) {
        if ($l -match "^\s*\|") {
            $cells = @($l.Trim().Trim("|") -split "(?<!\\)\|" | ForEach-Object { $_.Trim() })
            if ($null -eq $cur) { $cur = @{ head = $cells; rows = @(); sep = $false }; continue }
            if (-not $cur.sep) { if ($cells[0] -match "^:?-+:?$") { $cur.sep = $true; continue } else { $cur = @{ head = $cells; rows = @(); sep = $false }; continue } }
            $cur.rows += , $cells
        } else {
            if ($null -ne $cur -and $cur.sep) { $tables += $cur }
            $cur = $null
        }
    }
    if ($null -ne $cur -and $cur.sep) { $tables += $cur }
    , $tables
}
# コードの段落 ``` … ``` を順に（info 文字列つき）
function Get-DFences([string[]]$Lines) {
    $res = @(); $in = $false; $buf = @(); $info = ""
    foreach ($l in $Lines) {
        if ($l -match "^\s*``````(.*)$") {
            if (-not $in) { $in = $true; $buf = @(); $info = $Matches[1].Trim() } else { $res += , @{ info = $info; lines = $buf }; $in = $false }
        } elseif ($in) { $buf += $l }
    }
    , $res
}

# 字の桁数（display.md §1.1 を抽出した範囲で評価する）。$Ranges = @(@(from,to)…)、$EmojiPres = 2 桁にする単独の字（Emoji_Presentation の見本）
function Get-DWidth([string]$Grapheme, $Ranges, $EmojiPres) {
    if ($Grapheme.Length -eq 1 -and [int][char]$Grapheme[0] -lt 128 -and [int][char]$Grapheme[0] -ge 32) { return 1 }
    if ($Grapheme.Contains([string][char]0xFE0F)) { return 2 }
    $v = [char]::ConvertToUtf32($Grapheme, 0)
    if ($v -lt 0x20 -or $v -eq 0x7F) { return 1 }
    if ($v -lt 0x1100) { return 1 }
    if ($EmojiPres -contains $v) { return 2 }
    foreach ($r in $Ranges) { if ($v -ge $r[0] -and $v -le $r[1]) { return 2 } }
    return 1
}

# ---------- 実機の側（nem --drive）----------
# 実機の記録・結果に残る PC・利用者の場所（実行ファイル・リポジトリ・TEMP・利用者の ProfilePath）を汎用の名前に直す（記録・フィクスチャは公開リポジトリに入る）
function Hide-DLocal([string]$s, [hashtable]$Ctx) {
    $b = [string][char]92
    $pairs = @(@($Ctx.Exe, "C:" + $b + "nem" + $b + "nem.exe"), @($Ctx.Root, "C:" + $b + "repo"), @([System.IO.Path]::GetTempPath().TrimEnd([char]92), "C:" + $b + "tmp"), @($env:USERPROFILE, "C:" + $b + "home"))
    foreach ($p in $pairs) {
        if (-not $p[0]) { continue }
        $s = $s.Replace([string]$p[0], [string]$p[1])
        try { $s = $s.Replace((Resolve-Path -LiteralPath $p[0] -ErrorAction Stop).Path, [string]$p[1]) } catch {}
        # 斜線の形（C:/…）と JSON の 2 重の逆斜線（C:\\…）でも残さない
        $s = $s.Replace(([string]$p[0]).Replace($b, "/"), ([string]$p[1]).Replace($b, "/"))
        $s = $s.Replace(([string]$p[0]).Replace($b, $b + $b), ([string]$p[1]).Replace($b, $b + $b))
    }
    # 最後の網: 上で拾えなかった C:\Users\<名前>\ の形と、この PC のユーザー名・PC 名（8.3 の短い名前を含む）を汎用の名前にする（scripts\privacy-check.ps1 が公開前に落とす物）
    $s = [regex]::Replace($s, '(?i)([A-Za-z]:)(\\{1,2}|/)Users(\\{1,2}|/)[^\\/\s"''<>|?*:;,()\[\]{}%$&=]+', '${1}${2}Users${3}<user>')
    foreach ($v in @($env:USERNAME, $env:COMPUTERNAME)) {
        if ($v -and $v.Length -ge 3 -and $v -notin @("user", "admin", "public", "default", "test", "work")) {
            $s = [regex]::Replace($s, "(?<![A-Za-z0-9])" + [regex]::Escape($v) + "(?![A-Za-z0-9])", "<user>", "IgnoreCase")
        }
    }
    $s
}
# 台本（1 行 1 手）を走らせ、dump の節を { 札 = 本文の行の配列 } で返す。-Static のときは直近の実機の記録（build\iface-diff\drive-<Name>.out）を読む
function Invoke-DDrive([hashtable]$Ctx, [string]$Name, [string]$Script) {
    if (-not $Ctx.Static) {
        # 同梱の JS の読み込みが済むまで待つ（M-x が開くかで確かめ、開かなければ待ちを倍にして撮り直す）
        $wait = 6000
        for ($try = 1; $try -le 3; $try++) {
            $res = Invoke-DDriveOnce $Ctx $Name ($Script.Replace($script:DReady, "sleep $wait`nkey M-x`ndump __ready`nkey C-g"))
            $ready = $false
            if ($res.Contains("__ready")) { foreach ($l in $res["__ready"]) { if ($l -like "mb: *") { $ready = $true } } }
            if ($ready) { return $res }
            $wait = $wait * 2
        }
        throw "同梱の JS の読み込みが済まない（M-x が開かない。待ち $wait ms まで試した）"
    }
    return (Invoke-DDriveOnce $Ctx $Name $Script)
}
function Invoke-DDriveOnce([hashtable]$Ctx, [string]$Name, [string]$Script) {
    $keep = Join-Path $Ctx.OutDir ("drive-" + $Name + ".out")
    if ($Ctx.Static) {
        if (-not (Test-Path -LiteralPath $keep)) { throw "実機を取れない（-Static。直近の実機の記録 $keep が無い。-Static を付けずに 1 回走らせる）" }
        # 古い記録は使わない（実行ファイル・抽出器が記録より新しければ取り直す。偽の合格・偽の差を出さない）
        $t0 = (Get-Item -LiteralPath $keep).LastWriteTimeUtc
        foreach ($dep in @($Ctx.Exe, (Join-Path $PSScriptRoot ($Name + ".ps1")), (Join-Path $PSScriptRoot "_dfam.ps1"))) {
            if ((Test-Path -LiteralPath $dep) -and (Get-Item -LiteralPath $dep).LastWriteTimeUtc -gt $t0) { throw "実機の記録が古い（$keep より $dep が新しい）。-Static を付けずに取り直す" }
        }
        $text = Read-Utf8 $keep
    } else {
        if (-not (Test-Path -LiteralPath $Ctx.Exe)) { throw "実機（$($Ctx.Exe)）が無い" }
        $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ifdrive-" + $Name + "-" + $PID)
        New-Item -ItemType Directory -Force -Path $tmp | Out-Null
        $scr = Join-Path $tmp "in.txt"; $out = Join-Path $tmp "out.txt"
        [System.IO.File]::WriteAllText($scr, $Script, $script:DUtf8)
        $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"; NEM_NO_CLIPBOARD = "1"; NEM_SHELL_OFFSCREEN = "1" }
        $saved = @{}
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        . (Join-Path $Ctx.Root "scripts\lock.ps1")
        $lock = Enter-NemLock
        try {
            $p = Start-Process -FilePath (Resolve-Path $Ctx.Exe).Path -ArgumentList "--drive", ('"' + $scr + '"'), ('"' + $out + '"') -WorkingDirectory $tmp -PassThru
            $null = $p.Handle
            if (-not $p.WaitForExit(280000)) { $p.Kill(); throw "実機の台本が時間切れ（$Name）" }
        } finally {
            Exit-NemLock $lock
            foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
        }
        if (-not (Test-Path -LiteralPath $out)) { throw "実機の台本の出力が無い（$Name）" }
        . (Join-Path $Ctx.Root "scripts\lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
        $dp = @(Get-DriveRawProblems -Out (Read-Utf8 $out) -Code $p.ExitCode -NoKeyError)
        if ($dp.Count) { throw "実機の台本が失敗（$Name）: $($dp -join '; ')" }
        $text = Hide-DLocal (Read-Utf8 $out) $Ctx
        New-Item -ItemType Directory -Force -Path $Ctx.OutDir | Out-Null
        [System.IO.File]::WriteAllText($keep, $text, $script:DUtf8)
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
    $sections = [ordered]@{}; $tag = $null
    foreach ($l in ($text -split "\r?\n")) {
        if ($l -match "^##### dump(?: cells)?(?: (.*))?$") { $tag = if ($Matches[1]) { $Matches[1] } else { "" }; $sections[$tag] = New-Object System.Collections.ArrayList; continue }
        if ($l -match "^##### ") { $tag = $null; continue }
        if ($null -ne $tag) { [void]$sections[$tag].Add($l) }
    }
    $sections
}
# dump の節から: エコー・ミニバッファ・ビープの回数・窓の行
function Get-DEcho($Lines) { foreach ($l in $Lines) { if ($l -like "echo: *") { return $l.Substring(6) } }; "" }
function Get-DEchoOrMb($Lines) {
    $mb = $null; $echo = ""
    foreach ($l in $Lines) { if ($l -like "mb: *") { $mb = $l.Substring(4) }; if ($l -like "echo: *") { $echo = $l.Substring(6) } }
    @{ mb = $mb; echo = $echo }
}
function Get-DBeeps($Lines) { foreach ($l in $Lines) { if ($l -match "^beeps: (\d+)") { return [int]$Matches[1] } }; 0 }
# -like は文化に依存する比較で、"| " の直後が結合文字（U+A980 など）の行を取りこぼす。順序どおりの比較で取る
function Get-DRows($Lines) { , @($Lines | Where-Object { $_.StartsWith("| ", [System.StringComparison]::Ordinal) }) }
# "dump cells" の行 → @{ text; x = @(…); fills = @(@(a,b)…); H; wrapped }
function ConvertFrom-DRow([string]$Row) {
    $line = $Row.Substring(2)
    $o = @{ text = $line; x = @(); fills = @(); H = 0; wrapped = $false }
    if ($line -match "^(.*?)    <x ([0-9 ]*)((?: fill \d+-\d+)*)>") {
        $o.text = $Matches[1]
        $o.x = @($Matches[2].Trim() -split " " | Where-Object { $_ -ne "" } | ForEach-Object { [int]$_ })
        foreach ($m in [regex]::Matches($Matches[3], "fill (\d+)-(\d+)")) { $o.fills += , @([int]$m.Groups[1].Value, [int]$m.Groups[2].Value) }
    }
    $i = $o.text.IndexOf("    <"); if ($i -ge 0) { $o.text = $o.text.Substring(0, $i) }
    $j = $o.text.IndexOf("    {"); if ($j -ge 0) { $o.text = $o.text.Substring(0, $j) }
    if ($line -match "    <H (\d+)>") { $o.H = [int]$Matches[1] }
    if ($line -match ">\\\s*$" -or $line -match "\\$") { $o.wrapped = $true }
    $o
}
# 台本の部品
function New-DJsEval([string]$Js) { "key M-:`ntype $Js`nkey RET" }
$script:DReady = "sleep 6000"   # 同梱の JS の読み込みを待つ（キーが先に走らないように）
