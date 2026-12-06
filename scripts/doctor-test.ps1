# M-x doctor（共有 JS external\nem.mac\Resources\scripts\doctor.js。build.ps1 が build\nem-resources\scripts へ写す）の確かめ: 偽の提供元（127.0.0.1 だけ・tests\generate\fake\fake_provider.py）に NEM_TEST_AI_ENDPOINT を向け、
# 台本 tests\doctor\*.json を実行器（nem --conformance）で通し、偽の提供元が受けた要求の形を tests\doctor\check_requests.py で調べる。
# クラウドも本物の LLM も呼ばない。build\nem-resources\scripts に doctor.js が置いてあること（build.ps1 -NoInstall が置く）。pwsh 7 で走らせる。
#   pwsh -NoProfile -File scripts\doctor-test.ps1 [-Exe build\nem.exe] [-Only 30*]
param(
    [string]$Exe = "",
    [string[]]$Only = @()
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot "lib\only-filter.ps1")
Initialize-NemOnly ([IO.Path]::GetFileNameWithoutExtension($PSCommandPath)) $Only $args
if (-not (Test-NemOnlyArgs)) { exit 1 }
$Only = @($script:NemOnlyPatterns)   # "a,b"・"a","b"・-Only a b を読む。conformance.ps1 が 0 件・当たらない指定を失敗にする
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$dir = Join-Path $repo "tests\doctor"
$fake = Join-Path $repo "tests\generate\fake\fake_provider.py"
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-doctor-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$portFile = Join-Path $work "port.txt"
$logFile = Join-Path $work "requests.jsonl"
$server = $null
$code = 0
$saved = [Environment]::GetEnvironmentVariable("NEM_TEST_AI_ENDPOINT")
try {
    $server = Start-Process -FilePath "python" -ArgumentList "-I", "`"$fake`"", "`"$(Join-Path $dir 'fake\replies.json')`"", "`"$logFile`"", "`"$portFile`"" -PassThru -WindowStyle Hidden
    $until = (Get-Date).AddSeconds(15)
    while (-not (Test-Path -LiteralPath $portFile) -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 100 }
    Start-Sleep -Milliseconds 200
    $port = [System.IO.File]::ReadAllText($portFile).Trim()
    [Environment]::SetEnvironmentVariable("NEM_TEST_AI_ENDPOINT", "http://127.0.0.1:$port")
    $conf = @{ Exe = $Exe; ScriptDir = $dir; SkipRegistry = $true; Out = (Join-Path $work "out") }
    if ($Only.Count -gt 0) { $conf.Only = $Only }
    & (Join-Path $PSScriptRoot "conformance.ps1") @conf
    if ($LASTEXITCODE -ne 0) { $code = 1 }
    if (Test-Path -LiteralPath $logFile) {
        $env:PYTHONIOENCODING = "utf-8"
        & python -I (Join-Path $dir "check_requests.py") $logFile
        if ($LASTEXITCODE -ne 0) { $code = 1 }
    } else { Write-Host "[doctor] FAIL: 偽の提供元が要求を 1 つも受けていない"; $code = 1 }
} finally {
    [Environment]::SetEnvironmentVariable("NEM_TEST_AI_ENDPOINT", $saved)
    if ($server -and -not $server.HasExited) { $server.Kill() }
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
exit $code
