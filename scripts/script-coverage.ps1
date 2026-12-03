# 台本から「確かめた」コマンドを数える（AD-1: 全コマンドは台本から検証できる）。登録簿の実装済み全コマンドが「確かめた」になるまで失敗にする。
# 台本の実行器（nem --conformance）が、台本の段（setup の外）が本体に入れたコマンドの名前を <出力>.coverage に書く（経路によらず Command.cpp の execute で 1 か所）。
#   1 行 1 名前: <名前>TAB<1|0>。1 = 確かめた（その段が自分で expect・error を持つか check を持ち、段が合格し、台本全体も合格した）。0 = 本体には入ったが確かめは無い。
# 落ちた台本のコマンドは「確かめていない」に数える（実行器がそうして書く）。落ちた台本があること自体も、別の失敗として表示する。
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
$failedDirs = @()
try {
    if ($Files.Count -eq 0) {
        $dirs = @("docs\spec\conformance", "tests\ad1-state", "tests\conformance-setup", "tests\files-state", "tests\display-table")
        $i = 0
        foreach ($d in $dirs) {
            $i++
            $cov = Join-Path $work "cov$i.txt"
            & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $repo $d) -Out (Join-Path $work "out$i") -CoverageOut $cov | Out-Host
            if ($LASTEXITCODE -ne 0) { $failedDirs += $d }   # 止まらずに数える（落ちた台本のコマンドは実行器が「確かめていない」で書く）
            $Files += $cov
        }
    }
    $ran = @{}; $verified = @{}
    foreach ($f in $Files) {
        if (-not (Test-Path -LiteralPath $f)) { Write-Host "[script-coverage] FAIL: 一覧が無い（$f）。conformance.ps1 -CoverageOut で作る"; exit 1 }
        foreach ($l in @(Get-Content -Encoding UTF8 -LiteralPath $f)) {
            if (-not $l.Trim()) { continue }
            $parts = $l.Split("`t")
            $name = $parts[0].Trim()
            $ran[$name] = 1
            if ($parts.Count -ge 2 -and $parts[1].Trim() -eq "1") { $verified[$name] = 1 }
        }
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
    $never = @($all | Where-Object { -not $ran.ContainsKey($_) } | Sort-Object)                                          # どの台本の段にも入らない
    $unverified = @($all | Where-Object { $ran.ContainsKey($_) -and -not $verified.ContainsKey($_) } | Sort-Object)    # 入るが、確かめる段（expect・error・check）が無い
    Write-Host ("[script-coverage] 登録簿のコマンド {0} 件のうち、確かめた {1} 件・本体に入るが確かめが無い {2} 件・どの台本の段にも入らない {3} 件" -f $all.Count, ($all.Count - $never.Count - $unverified.Count), $unverified.Count, $never.Count)
    $bad = $false
    if ($failedDirs.Count -gt 0) {
        Write-Host ("[script-coverage] FAIL: 落ちた台本がある（{0}）。そのコマンドは「確かめていない」に数えた" -f ($failedDirs -join ", "))
        $bad = $true
    }
    if ($never.Count -gt 0 -or $unverified.Count -gt 0) {
        foreach ($n in $never) { Write-Host "  台本の段に入らない: $n" }
        foreach ($n in $unverified) { Write-Host "  確かめが無い（段に expect・error・check を足す）: $n" }
        Write-Host "[script-coverage] FAIL: 台本に足す（docs\spec\conformance\*.json は nem.mac の仕様。nem.win だけのコマンドは tests\ の台本）"
        $bad = $true
    }
    if ($bad) { exit 1 }
    Write-Host "[script-coverage] PASS: 全コマンドが台本から確かめられる"
} finally {
    for ($i = 0; $i -lt 10 -and (Test-Path -LiteralPath $work); $i++) {
        Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $work) { Start-Sleep -Milliseconds 500 }
    }
}
