# 共通の台本の実行器（nem --conformance）が、段を 1 つも持たない台本（steps が無い・空）を合格にしないことの試験（#120。src\app\Conformance.cpp）。regress.ps1 から呼ばれる。
#   pwsh -File tests\conformance-empty\run.ps1 [-Exe build\nem.exe]
# 隔離した一時フォルダの台本を scripts\conformance.ps1 -ScriptDir で通す。利用者の ~/.nem・クリップボードには触れない。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$utf8 = New-Object System.Text.UTF8Encoding($false)
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-conf-empty-" + $PID)
$fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Detail = "") { if ($Ok) { Write-Host "PASS $Name" } else { $script:fail++; Write-Host "FAIL $Name $Detail" } }
function Run-Dir([string]$Name, [hashtable]$Files) {
    $d = Join-Path $tmp $Name
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    foreach ($k in $Files.Keys) { [System.IO.File]::WriteAllText((Join-Path $d $k), $Files[$k], $utf8) }
    $o = (& $ps -NoProfile -File (Join-Path $root "scripts\conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir $d -Out (Join-Path $tmp ("out-" + $Name)) 2>&1 | Out-String)
    [pscustomobject]@{ Code = $LASTEXITCODE; Out = $o }
}
try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $r = Run-Dir "ok" @{ "01-ok.json" = '{"name":"ok","steps":[{"type":"abc"},{"call":"buffer-string","expect":"abc"}]}' }
    Check "（対照）段のある台本は合格する" ($r.Code -eq 0) $r.Out
    $r = Run-Dir "empty" @{ "01-empty.json" = '{"name":"empty","steps":[]}' }
    Check "段が空の台本は失敗（exit 1・FAIL の行）" ($r.Code -ne 0 -and $r.Out -match "FAIL" -and $r.Out -match "steps") $r.Out
    $r = Run-Dir "nosteps" @{ "01-nosteps.json" = '{"name":"nosteps"}' }
    Check "steps の無い台本は失敗（exit 1・FAIL の行）" ($r.Code -ne 0 -and $r.Out -match "FAIL" -and $r.Out -match "steps") $r.Out
    $r = Run-Dir "mixed" @{ "01-ok.json" = '{"name":"ok","steps":[{"type":"abc"}]}'; "02-empty.json" = '{"name":"empty","steps":[]}' }
    Check "合格する台本に空の台本が混ざっても、全体は失敗" ($r.Code -ne 0) $r.Out
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($fail) { Write-Host "FAIL conformance-empty: $fail 件"; exit 1 }
Write-Host "conformance-empty: すべて通った"
exit 0
