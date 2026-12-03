# 速さ・軽さの予算の回帰（scripts\perf.ps1 -Budget）。regress.ps1 から呼ばれる。単独でも走る:
#   pwsh -File tests\perf-budget\run.ps1 [-Exe build\nem.exe]
# 1. 主な 4 測定（空の起動の 2 回目以降の最初の描画・最初の打鍵が画面に出る・10 万行の .txt を開く・C-v のスクロール）が予算（中央値 ms。実測の 3 倍前後の緩い値）内であること。
#    負荷で揺れる環境で誤検出しないよう、超過したら 1 回だけ取り直す（RETRY の行を出す。regress の最後の一覧に載る）。2 回続けて超過したら失敗
# 2. 変異: 予算を極端に小さくすると（NEM_PERF_BUDGET_SCALE=0.0001）失敗になり、測定の行（FAIL perf-budget）が出ること（予算の判定が効いていることの確かめ）
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$perf = Join-Path $root "scripts\perf.ps1"
$fail = 0
function Run-Perf([string]$Label) { (& pwsh -NoProfile -File $perf -Budget -Exe $Exe -Label $Label 2>&1 | Out-String) }
$o = Run-Perf "budget"
if ($LASTEXITCODE -ne 0) {
    Write-Host "RETRY perf-budget: 1 回目が予算超過（取り直し）: $((($o -split "`n") | Where-Object { $_ -match 'FAIL perf' }) -join ' / ')"
    $o = Run-Perf "budget-retry"
}
$code = $LASTEXITCODE
($o -split "`n") | Where-Object { $_ -match 'perf-budget' } | ForEach-Object { Write-Host $_.TrimEnd() }
if ($code -ne 0) { $fail++; Write-Host "FAIL perf-budget: 予算超過（2 回続けて）または測れない" }
$env:NEM_PERF_BUDGET_SCALE = "0.0001"
try { $m = Run-Perf "budget-mutation"; $mc = $LASTEXITCODE } finally { Remove-Item Env:NEM_PERF_BUDGET_SCALE -ErrorAction SilentlyContinue }
if ($mc -ne 0 -and $m -match 'FAIL perf-budget startup' -and $m -match 'FAIL perf-budget big') { Write-Host "PASS 変異: 予算を 0.0001 倍にすると失敗になる（判定が効いている）" }
else { $fail++; Write-Host "FAIL 変異: 予算を極端に小さくしても失敗にならない（exit $mc）" }
if ($fail) { exit 1 }
Write-Host "perf-budget: すべて通った"
exit 0