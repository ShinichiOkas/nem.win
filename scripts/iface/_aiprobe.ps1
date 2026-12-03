# ai 抽出器の実機の側（偽の提供元と --drive の台本）。-Static のときは使わない。
#   偽の提供元: tests\generate\fake\fake_provider.py（127.0.0.1 だけ。クラウド・実 API は呼ばない）。NEM_TEST_AI_ENDPOINT で差し込む。
#   台本: nem --drive（scripts\drive-check.ps1）。eval-expression で nem.call を呼び、偽の提供元が受けた要求を記録から読む。
$ErrorActionPreference = "Stop"

# JSON の文字列の最上位の鍵（"…": の形。入れ子の中は見ない）
function Get-TopLevelJsonKeys([string]$Text) {
    $keys = New-Object System.Collections.ArrayList
    $depth = 0; $i = 0
    while ($i -lt $Text.Length) {
        $c = $Text[$i]
        if ($c -eq '"') {
            $j = $i + 1; $sb = New-Object System.Text.StringBuilder
            while ($j -lt $Text.Length -and $Text[$j] -ne '"') { if ($Text[$j] -eq '\') { $j++ }; [void]$sb.Append($Text[$j]); $j++ }
            $k = $j + 1
            while ($k -lt $Text.Length -and $Text[$k] -match '\s') { $k++ }
            if ($depth -eq 1 -and $k -lt $Text.Length -and $Text[$k] -eq ':') { [void]$keys.Add($sb.ToString()) }
            $i = $j + 1; continue
        }
        if ($c -eq '{' -or $c -eq '[') { $depth++ } elseif ($c -eq '}' -or $c -eq ']') { $depth-- }
        $i++
    }
    , @($keys.ToArray() | Sort-Object)
}

# 章の見出し番号の下にある n 番目のコードの柵の中の行
function Get-SpecFence([string[]]$Lines, [string]$SecNo, [int]$Index) {
    $sec = ""; $fence = $false; $n = -1; $cur = New-Object System.Collections.ArrayList
    foreach ($l in $Lines) {
        if (-not $fence -and $l -match '^#{1,6}\s+(\d+(?:\.\d+)*)[\.\s]') { $sec = $Matches[1] }
        if ($l.TrimStart() -match '^(```|~~~)') {
            if ($fence) { $fence = $false; if ($sec -eq $SecNo -and $n -eq $Index) { return , @($cur.ToArray()) } }
            else { $fence = $true; if ($sec -eq $SecNo) { $n++ }; $cur.Clear() }
            continue
        }
        if ($fence -and $sec -eq $SecNo -and $n -eq $Index) { [void]$cur.Add($l) }
    }
    $null
}

# 「// 提供元（…）」の見出しで区切った本体の鍵の集合。戻り値: 提供元の名前 → 鍵の配列、見出しの行 → ヘッダの名前
function Get-BodyKeysByProvider([string[]]$FenceLines) {
    $res = @{}; $hdrs = @{}
    $names = @(); $buf = New-Object System.Text.StringBuilder
    $flush = {
        if ($names.Count -gt 0 -and $buf.Length -gt 0) { foreach ($n in $names) { $res[$n] = Get-TopLevelJsonKeys $buf.ToString() } }
    }
    foreach ($l in $FenceLines) {
        if ($l -match '^//\s*([a-z・]+)') {
            & $flush
            $names = @($Matches[1] -split '・'); [void]$buf.Clear()
            foreach ($n in $names) { $hdrs[$n] = $l }
            continue
        }
        [void]$buf.Append($l + "`n")
    }
    & $flush
    $res.hdrs = $hdrs
    $res
}

function Get-HeaderNamesFromText([string]$Text) {
    $o = New-Object System.Collections.Generic.HashSet[string]
    foreach ($m in [regex]::Matches($Text, '([A-Za-z][A-Za-z\-]+):\s*(?:<key>|Bearer|\d{4}-|server-side|application)')) { [void]$o.Add($m.Groups[1].Value.ToLower()) }
    , @($o | Sort-Object)
}

# 偽の提供元を立てて、台本を走らせ、受けた要求の記録を返す
function Invoke-AiFakeProbe([hashtable]$Ctx, [string]$DriveScriptText) {
    $dir = Join-Path $Ctx.OutDir "ai-probe"
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $log = Join-Path $dir "requests.jsonl"; $portFile = Join-Path $dir "port.txt"; $repliesFile = Join-Path $dir "replies.json"
    foreach ($f in $log, $portFile) { if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f } }
    $ok = '{"body":{"message":{"role":"assistant","content":"ok"},"done":true}}'
    $replies = [ordered]@{
        "/localhost/api/chat" = @(1..4 | ForEach-Object { @{ body = @{ message = @{ role = "assistant"; content = "ok" }; done = $true } } })
        "/api.anthropic.com/v1/messages" = @(1..4 | ForEach-Object { @{ body = @{ content = @(@{ type = "text"; text = "ok" }); stop_reason = "end_turn" } } })
        "/api.openai.com/v1/chat/completions" = @(1..4 | ForEach-Object { @{ body = @{ choices = @(@{ message = @{ role = "assistant"; content = "ok" } }) } } })
        "/api.x.ai/v1/chat/completions" = @(1..4 | ForEach-Object { @{ body = @{ choices = @(@{ message = @{ role = "assistant"; content = "ok" } }) } } })
    }
    $u8 = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($repliesFile, ($replies | ConvertTo-Json -Depth 10), $u8)
    $py = Join-Path $Ctx.Root "tests\generate\fake\fake_provider.py"
    $server = Start-Process -FilePath "python" -ArgumentList "-I", "`"$py`"", "`"$repliesFile`"", "`"$log`"", "`"$portFile`"" -PassThru -WindowStyle Hidden
    $saved = @{}
    try {
        $until = (Get-Date).AddSeconds(15)
        while (-not (Test-Path -LiteralPath $portFile) -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 100 }
        $port = ""
        while ((Get-Date) -lt $until) {   # ポートのファイルが読めて、実際に接続できるまで待つ（固定の待ちにしない。#80）
            try { $port = [System.IO.File]::ReadAllText($portFile).Trim() } catch { $port = "" }
            if ($port -match '^\d+$') {
                $tcp = New-Object System.Net.Sockets.TcpClient
                try { $tcp.Connect("127.0.0.1", [int]$port); break } catch { $port = "" } finally { $tcp.Close() }
            }
            Start-Sleep -Milliseconds 100
        }
        if (-not $port) { throw "偽の提供元が立ち上がらない（ポートのファイルか接続）" }
        $envs = @{ NEM_TEST_AI_ENDPOINT = "http://127.0.0.1:$port"; ANTHROPIC_API_KEY = "k"; OPENAI_API_KEY = "k"; GEMINI_API_KEY = "k"; XAI_API_KEY = "k" }
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $script = Join-Path $dir "probe.txt"
        [System.IO.File]::WriteAllText($script, $DriveScriptText, $u8)
        . (Join-Path $Ctx.Root "scripts\lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
        $global:LASTEXITCODE = 0
        $drive = & (Join-Path $Ctx.Root "scripts\drive-check.ps1") -Script $script -Exe $Ctx.Exe 6>&1 2>&1
        $dp = @(Get-DriveCaseProblems -Out (($drive | ForEach-Object { [string]$_ }) -join "`n") -Code $LASTEXITCODE -NoExpect)
        if ($dp.Count) { throw "ai の実機の台本が失敗: $($dp -join '; ')" }
    } finally {
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
        if ($server -and -not $server.HasExited) { $server.Kill(); [void]$server.WaitForExit(5000) }
    }
    $reqs = @()
    if (Test-Path -LiteralPath $log) {
        $fs = $null
        for ($t = 0; $t -lt 50 -and -not $fs; $t++) {   # 偽の提供元が記録を握っている間は待つ（共有で開く。#80）
            try { $fs = New-Object System.IO.FileStream($log, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, ([System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete)) } catch { Start-Sleep -Milliseconds 100 }
        }
        if (-not $fs) { throw "偽の提供元の記録が開けない: $log" }
        $sr = New-Object System.IO.StreamReader($fs, $u8)
        try { $text = $sr.ReadToEnd() } finally { $sr.Dispose() }
        foreach ($l in ($text -split "`n")) { if ($l.Trim()) { $reqs += , (ConvertFrom-Json $l) } }
    }
    [pscustomobject]@{ requests = $reqs; drive = (($drive | ForEach-Object { [string]$_ }) -join "`n") }
}

# eval-expression で JS を 1 回走らせる台本の行
function Get-DriveEval([string]$Js, [int]$SleepMs = 900) {
    "key M-x`ntype eval-expression`nkey RET`ntype $Js`nkey RET`nsleep $SleepMs`n"
}

# 「POST <host>/api/chat」「GET https://…/v1/models」→ メソッドと、ホストを除いた道筋
function Get-SpecEndpoint([string]$Cell) {
    $c = (Remove-Md $Cell)
    if ($c -notmatch '^(POST|GET)\s+(\S+)') { return @{ method = ""; path = "" } }
    $u = $Matches[2] -replace '^https?://[^/]+', '' -replace '^<host>', ''
    @{ method = $Matches[1]; path = $u }
}