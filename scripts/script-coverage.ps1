# どの台本からも呼ばれないコマンドを数える（AD-1: 全コマンドは対話なしで呼べ、台本から確かめられる）。0 件でなければ失敗。
# 台本の実行器（nem --conformance）が、本体に入ったコマンドの名前を <出力>.coverage に書く（経路によらず Command.cpp の execute で 1 か所）。
# それを登録簿（nem --dump-registry の全コマンド・未実装を除く）と突き合わせる。
#   powershell -File scripts\script-coverage.ps1 [-Exe build\nem.exe] [-Files a.txt,b.txt]
#     -Files: scripts\conformance.ps1 -CoverageOut が残した一覧を束ねる（regress はこれ。台本を二度走らせない）。省けば台本を全部走らせて集める
param(
    [string]$Exe = "",
    [string[]]$Files = @()
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$Files = @($Files | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-scov-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
try {
    if ($Files.Count -eq 0) {
        $dirs = @("docs\spec\conformance", "tests\ad1-state", "tests\conformance-setup", "tests\files-state", "tests\display-table")
        $i = 0
        foreach ($d in $dirs) {
            $i++
            $cov = Join-Path $work "cov$i.txt"
            & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $repo $d) -Out (Join-Path $work "out$i") -CoverageOut $cov | Out-Host
            if ($LASTEXITCODE -ne 0) { Write-Host "[script-coverage] FAIL: 台本が通らない（$d）"; exit 1 }
            $Files += $cov
        }
    }
    $covered = @{}
    foreach ($f in $Files) {
        if (-not (Test-Path -LiteralPath $f)) { Write-Host "[script-coverage] FAIL: 一覧が無い（$f）。conformance.ps1 -CoverageOut で作る"; exit 1 }
        foreach ($l in @(Get-Content -Encoding UTF8 -LiteralPath $f)) { if ($l.Trim()) { $covered[$l.Trim()] = 1 } }
    }
    # 実機の登録簿（隔離。ad1-check.ps1 R4 と同じ作法）
    . (Join-Path $PSScriptRoot "lock.ps1")
    $tmp = Join-Path $work "iso"
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
    $saved = @{}
    foreach ($e in $envs.Keys) { $saved[$e] = [Environment]::GetEnvironmentVariable($e); [Environment]::SetEnvironmentVariable($e, $envs[$e]) }
    $lock = Enter-NemLock
    try {
        $reg = Join-Path $tmp "registry.json"
        $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList @("--dump-registry", ('"' + $reg + '"')) -WorkingDirectory $tmp -PassThru
        $null = $p.Handle
        if (-not $p.WaitForExit(90000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; Write-Host "[script-coverage] FAIL: --dump-registry が終わらない"; exit 1 }
        if (-not (Test-Path -LiteralPath $reg)) { Write-Host "[script-coverage] FAIL: registry.json が出ない"; exit 1 }
    } finally {
        Exit-NemLock $lock
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    $j = Get-Content -Raw -Encoding UTF8 -LiteralPath $reg | ConvertFrom-Json
    $all = @($j.commands | Where-Object { $_.implemented -ne $false } | ForEach-Object { [string]$_.name })
    $un = @($all | Where-Object { -not $covered.ContainsKey($_) } | Sort-Object)
    Write-Host ("[script-coverage] 登録簿のコマンド {0} 件のうち、台本が走らせたもの {1} 件・どの台本からも呼ばれないもの {2} 件" -f $all.Count, ($all.Count - $un.Count), $un.Count)
    if ($un.Count -gt 0) {
        foreach ($n in $un) { Write-Host "  未カバー: $n" }
        Write-Host "[script-coverage] FAIL: 台本に足す（docs\spec\conformance\*.json は nem.mac の仕様。nem.win だけのコマンドは tests\ の台本）"
        exit 1
    }
    Write-Host "[script-coverage] PASS: 全コマンドが台本から走る"
} finally {
    for ($i = 0; $i -lt 10 -and (Test-Path -LiteralPath $work); $i++) {
        Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $work) { Start-Sleep -Milliseconds 500 }
    }
}
