# 仕様の監査（概念・コマンド・キー）の台本を走らせる。失敗した段は元の *.nemt の行で示す。
#   powershell -File docs\spec-audit\ck\run.ps1 [-Only c-buffers*] [-Exe next\build\nem-next.exe]
param([string[]]$Only = @(), [string]$Exe = "")
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$repo = Split-Path (Split-Path (Split-Path $here -Parent) -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "next\build\nem-next.exe" }
$gen = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ck-gen-" + $PID)
$out = Join-Path $gen "out"
try {
    $srcs = @(Get-ChildItem -LiteralPath $here -Filter *.nemt | Sort-Object Name)
    if ($Only.Count -gt 0) { $srcs = @($srcs | Where-Object { $n = $_.BaseName; @($Only | Where-Object { $n -like $_ }).Count -gt 0 }) }
    $env:PYTHONIOENCODING = "utf-8"
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
    $null = & python -I (Join-Path $here "gen.py") $gen @($srcs | ForEach-Object { $_.FullName })
    if ($LASTEXITCODE -ne 0) { throw "gen.py failed" }
    $lines = & (Join-Path $repo "next\conformance.ps1") -Exe $Exe -Out $out -SkipRegistry -ScriptDir $gen 6>&1
    foreach ($l in $lines) {
        $s = [string]$l
        if ($s -match '^FAIL (\S+) #(\d+): (.*)$') {
            $name = $Matches[1]; $step = [int]$Matches[2]; $rest = $Matches[3]
            $map = Get-Content -LiteralPath (Join-Path $gen "$name.map")
            $row = $map | Where-Object { $_.StartsWith("$step`t") } | Select-Object -First 1
            $no = if ($row) { $row.Split("`t")[1] } else { "?" }
            Write-Host "FAIL ${name}:$no  $rest"
        } else { Write-Host $s }
    }
} finally {
    Remove-Item -LiteralPath $gen -Recurse -Force -ErrorAction SilentlyContinue
}
