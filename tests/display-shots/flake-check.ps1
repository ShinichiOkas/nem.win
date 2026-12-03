# 負荷の下の撮影の確かめ（揺れの検出）: CPU を使う負荷（別プロセスの計算ループ）をかけたまま verify.ps1 を連続で通し、全部合格することを確かめる。
#   pwsh -File tests\display-shots\flake-check.ps1 [-Runs 3] [-Burners <本数>] [-Exe build\nem.exe] [-Only <場面>]
# 負荷は、このスクリプトが起こした計算ループだけ（終わりに必ず止める。親〔このスクリプト〕が消えても、計算ループは自分で終わる〔親の死を見る・上限 40 分〕。ほかのプロセスには触れない）。本数の既定は 4。
# -Exe を渡す（既定の build\nem.exe は、ソースより古い・版が違うと verify が stale-exe で失敗にする）。
# 判定: すべての回が verify の合格（終了コード 0）。取り直しで通った場面（揺れ）は数えて出す（0 が望ましいが、取り直しの仕組みで通れば合格）。
#   3 回とも取り直しなしで通れば「安定」。揺れがあれば、その場面名と 1 回目の落ちた判定を出す（直す手掛かり）。
# 重い（CPU を使う）ので、ほかの全体の確かめ（regress）が走っていない時に流す。ログ: <repo>\build\flake-check\run-<n>.log
param(
    [int]$Runs = 3,
    [int]$Burners = 0,
    [string]$Exe = "",
    [string[]]$Only = @()
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if ($Burners -le 0) { $Burners = 4 }
$logDir = Join-Path $repo "build\flake-check"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$verify = Join-Path $PSScriptRoot "verify.ps1"
$vArgs = @("-NoProfile", "-File", $verify)
if ($Exe) { $vArgs += @("-Exe", $Exe) }
if ($Only.Count -gt 0) { $vArgs += @("-Only", ($Only -join ",")) }

$burnProcs = @()
$burnCode = '$parent = __PARENT__; $end = (Get-Date).AddMinutes(40); while ((Get-Date) -lt $end -and (Get-Process -Id $parent -ErrorAction SilentlyContinue)) { $x = 0; for ($k = 0; $k -lt 100000; $k++) { $x += [Math]::Sqrt($k) } }'.Replace('__PARENT__', [string]$PID)
$bad = 0
$allFlakes = @()
try {
    $enc = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($burnCode))
    for ($i = 0; $i -lt $Burners; $i++) {
        $burnProcs += Start-Process -FilePath "pwsh" -ArgumentList @("-NoProfile", "-EncodedCommand", $enc) -PassThru -WindowStyle Hidden
    }
    Write-Host "flake-check: 負荷 $Burners 本（計算ループ）の下で verify を $Runs 回通す"
    for ($r = 1; $r -le $Runs; $r++) {
        $log = Join-Path $logDir "run-$r.log"
        $t0 = Get-Date
        & pwsh @vArgs *>&1 | Out-File -LiteralPath $log -Encoding utf8
        $code = $LASTEXITCODE
        $sec = [int]((Get-Date) - $t0).TotalSeconds
        $text = Get-Content -LiteralPath $log -Encoding utf8
        $flakes = @($text | Where-Object { $_ -like "FLAKE *" })
        $retries = @($text | Where-Object { $_ -like "RETRY *" }).Count
        $fails = @($text | Where-Object { $_ -like "FAIL *" })
        $allFlakes += $flakes
        $state = if ($code -eq 0) { "合格" } else { "失敗" }
        Write-Host ("  run {0}: {1}（終了コード {2}・{3} 秒・RETRY {4} 回・揺れ {5} 場面）" -f $r, $state, $code, $sec, $retries, $flakes.Count)
        foreach ($f in $flakes) { Write-Host "    $f" }
        foreach ($f in $fails) { Write-Host "    $f" }
        if ($code -ne 0) { $bad++ }
    }
} finally {
    foreach ($b in $burnProcs) { try { if (-not $b.HasExited) { $b.Kill() } } catch {} }
    foreach ($b in $burnProcs) { try { $null = $b.WaitForExit(5000) } catch {} }
}
if ($bad -gt 0) { Write-Host "flake-check: 失敗 $bad / $Runs 回"; exit 1 }
if ($allFlakes.Count -eq 0) { Write-Host "flake-check: $Runs 回とも取り直しなしで通った（安定）" }
else { Write-Host "flake-check: $Runs 回とも合格。ただし取り直しで通った場面が $($allFlakes.Count) 件（上の FLAKE。原因を直す手掛かり）" }
exit 0
