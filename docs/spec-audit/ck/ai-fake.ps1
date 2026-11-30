# 仕様の監査のうち AI の道（concepts §3.1・§4.4・§6.1、commands §3.1・§3.3・§11.3）を、手元の偽の Ollama（127.0.0.1）で確かめる。
# クラウドも本物の LLM も呼ばない。
#   powershell -File docs\spec-audit\ck\ai-fake.ps1 [-Exe next\build\nem-next.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$repo = Split-Path (Split-Path (Split-Path $here -Parent) -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "next\build\nem-next.exe" }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ck-ai-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
function Expect([string]$what, [bool]$ok, [string]$detail = "") {
    if ($ok) { Write-Host "PASS $what" } else { $script:failed++; Write-Host "FAIL $what"; Write-Host $detail }
}
function Call([string]$name, [string]$argsJson) { return '{"function":{"name":"' + $name + '","arguments":' + $argsJson + '}}' }

$flag = [char]::ConvertFromUtf32(0x1F1EF) + [char]::ConvertFromUtf32(0x1F1F5)
$toolCalls = @(
    (Call "call-command" '{"name":"save-buffers-kill-terminal"}'),
    (Call "call-command" '{"name":"forward-char","args":{"count":1.5}}'),
    (Call "call-command" '{"name":"buffer-string"}'),
    (Call "call-command" '{"name":"point"}'),
    (Call "call-command" '{"name":"dired-list"}'),
    (Call "call-command" '{"name":"transpose-chars"}')
) -join ","
$replies = '[{"role":"assistant","content":"REPLACED"},' +
    '{"role":"assistant","content":"","tool_calls":[' + $toolCalls + ']},' +
    '{"role":"assistant","content":"done."}]'
$repliesFile = Join-Path $work "replies.json"
$logFile = Join-Path $work "requests.jsonl"
$portFile = Join-Path $work "port.txt"
[System.IO.File]::WriteAllText($repliesFile, $replies, $utf8)

$server = $null
$savedOllama = [Environment]::GetEnvironmentVariable("OLLAMA_HOST")
try {
    $server = Start-Process -FilePath "python" -ArgumentList "-I", "`"$(Join-Path $here 'fake_ollama.py')`"", "`"$repliesFile`"", "`"$logFile`"", "`"$portFile`"" -PassThru -WindowStyle Hidden
    $until = (Get-Date).AddSeconds(15)
    while (-not (Test-Path -LiteralPath $portFile) -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 100 }
    Start-Sleep -Milliseconds 200
    $port = [System.IO.File]::ReadAllText($portFile).Trim()
    [Environment]::SetEnvironmentVariable("OLLAMA_HOST", "http://127.0.0.1:$port")

    # 1) llm: 有効でない領域でもマークがあれば使い、置き換えは 1 回の取り消しで戻る
    # 2) ai: ツールの結果（never・整数でない数・8000 字の切り詰め・読むコマンド・未実装）
    $steps = @"
sleep 2500
key M-:
type nem.call("llm-select-provider",{provider:"ollama"}),nem.call("llm-set-model",{model:"fake-model"}),"ok"
key RET
sleep 300
key M-:
type nem.insert("keep OLD tail"),nem.call("set-mark",{position:5}),nem.call("goto-char",{position:8}),"ok"
key RET
sleep 300
key C-g
dump before
key M-x
type llm
key RET
sleep 2500
dump replaced
key C-/
sleep 300
dump undone
key M-:
type nem.call("erase-buffer"),nem.insert("$flag".repeat(9000)),nem.call("goto-char",{position:0}),"ok"
key RET
sleep 500
key M-x
type ai
key RET
type do it
key RET
sleep 5000
dump ai
"@
    $file = Join-Path $work "ai.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("`r`n", "`n"), $utf8)
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
    $out = (& (Join-Path $repo "next\drive-check.ps1") -Script $file -Exe $Exe 6>&1 | Out-String).Replace("`r`n", "`n")
    function Section([string]$n) { $m = [regex]::Match($out, "(?ms)^##### dump $n`n(.*?)(?=^##### |\z)"); return $m.Groups[1].Value }
    Expect "llm は有効でない領域を置き換える" ((Section "replaced").Contains("| keep REPLACED tail")) (Section "replaced")
    Expect "llm の置き換えは 1 回で戻る" ((Section "undone").Contains("| keep OLD tail")) (Section "undone")
    $requests = @()
    if (Test-Path -LiteralPath $logFile) { $requests = @([System.IO.File]::ReadAllLines($logFile, $utf8) | ForEach-Object { $_ | ConvertFrom-Json }) }
    Expect "llm に渡るのは領域の文字列" ($requests.Count -ge 1 -and ($requests[0].body.messages | Where-Object { $_.role -eq "user" }).content -like "*OLD*" -and -not (($requests[0].body.messages | Where-Object { $_.role -eq "user" }).content -like "*tail*")) ([string]$requests.Count)
    $toolResults = @()
    if ($requests.Count -ge 3) { $toolResults = @($requests[2].body.messages | Where-Object { $_.role -eq "tool" } | ForEach-Object { [string]$_.content }) }
    Expect "ツールの結果が 6 つ返る" ($toolResults.Count -eq 6) ("requests=$($requests.Count) results=$($toolResults.Count)`n" + $out)
    if ($toolResults.Count -eq 6) {
        Expect "call-command で never は呼べない" ($toolResults[0] -eq "ERROR: save-buffers-kill-terminal は AI のツールからは呼べません") $toolResults[0]
        Expect "整数でない数はツールの誤り" ($toolResults[1].StartsWith("ERROR: 引数が読めません（数は整数だけ）: ")) $toolResults[1]
        $want = ($flag * 8000) + "…（9000 文字のうち 8000 文字）"
        Expect "ツールの結果は書記素で 8000 字に切る" ($toolResults[2] -ceq $want) ("len=$($toolResults[2].Length) tail=" + $toolResults[2].Substring([Math]::Max(0, $toolResults[2].Length - 40)))
        Expect "整数の戻り値" ($toolResults[3] -eq "0") $toolResults[3]
        Expect "誤りはツールの誤り" ($toolResults[4].StartsWith("ERROR: ")) $toolResults[4]
        Expect "未実装の call-command" ($toolResults[5] -eq "ERROR: 未実装: transpose-chars") $toolResults[5]
    }
} finally {
    [Environment]::SetEnvironmentVariable("OLLAMA_HOST", $savedOllama)
    if ($server -and -not $server.HasExited) { $server.Kill() }
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- ai-fake: 失敗 $script:failed"
exit ([int]($script:failed -gt 0))
