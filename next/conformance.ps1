# 共通仕様の確かめ（conformance.md の 2 段）: 隔離した環境で nem-next を窓なしで走らせる。
#   1) 登録簿の突き合わせ: --dump-registry → external\nem.mac\scripts\spec-diff.py（Python は OS にある物。パッケージは要らない）
#   2) 振る舞いの台本: --conformance
#   powershell -File next\conformance.ps1 [-Exe next\build\nem-next.exe] [-Out <出力のディレクトリ>] [-Only 01*,07*]
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Only = @(),
    [string]$ScriptDir = "",   # 台本の置き場（省けば共通仕様の台本）
    [switch]$SkipRegistry,
    [switch]$SkipScripts
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$repo = Split-Path $root -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem-next.exe" }
if (-not $Out) { $Out = Join-Path $root "build\conformance" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-next-spec-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $root "lock.ps1")
$lock = Enter-NemLock
$code = 0
$registryFailed = $false   # 食い違い（固有を除く）があれば終了コード 1（conformance.md §1）
try {
    function Invoke-Nem([string[]]$ArgList, [int]$Seconds) {
        $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList $ArgList -WorkingDirectory $tmp -PassThru
        $null = $p.Handle
        if (-not $p.WaitForExit($Seconds * 1000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; Write-Host "[spec] FAIL: timeout"; return 124 }
        return $p.ExitCode
    }
    if (-not $SkipRegistry) {
        $reg = Join-Path $Out "registry.json"
        $null = Invoke-Nem @("--dump-registry", ('"' + $reg + '"')) 90
        $env:PYTHONIOENCODING = "utf-8"
        [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
        $diff = & python -I (Join-Path $repo "external\nem.mac\scripts\spec-diff.py") (Join-Path $repo "external\nem.mac\docs\spec\generated\registry.json") $reg
        [System.IO.File]::WriteAllLines((Join-Path $Out "spec-diff.txt"), [string[]]$diff)
        # spec-diff.py は --allow を渡すと使い方を出すだけになる（K-SPEC-1）ので、固有と決めた物（spec-allow-win.json の options）はここで除く
        $allow = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $root "spec-allow-win.json") | ConvertFrom-Json
        $must = @($diff | Where-Object { $_ -like "MUST:*" } | Where-Object { $line = $_; @($allow.options | Where-Object { $line -like "MUST: option $_.*" }).Count -eq 0 })
        $must | ForEach-Object { Write-Host $_ }
        if (-not ($diff | Where-Object { $_ -like "--- *" })) { Write-Host "[spec] FAIL: spec-diff.py が結果を出さない"; $registryFailed = $true }
        else { Write-Host ("--- registry: {0} must（固有として除いた後）" -f $must.Count); $registryFailed = $must.Count -gt 0 }
    }
    if (-not $SkipScripts) {
        if (-not $ScriptDir) { $ScriptDir = Join-Path $repo "external\nem.mac\docs\spec\conformance" }
        $scripts = @(Get-ChildItem -LiteralPath $ScriptDir -Filter *.json | Sort-Object Name)
        $Only = @($Only | ForEach-Object { $_ -split "," } | Where-Object { $_ })   # powershell -File は "a,b" を 1 つで渡す
        if ($Only.Count -gt 0) { $scripts = @($scripts | Where-Object { $n = $_.Name; @($Only | Where-Object { $n -like $_ }).Count -gt 0 }) }
        if ($scripts.Count -eq 0) { Write-Host "[spec] FAIL: no scripts"; exit 1 }   # 台本が 0 本なら nem-next を起こさない
        $log = Join-Path $Out "conformance.txt"
        if (Test-Path -LiteralPath $log) { Remove-Item -LiteralPath $log }
        $argList = @("--conformance", ('"' + $log + '"')) + @($scripts | ForEach-Object { '"' + $_.FullName + '"' })
        $code = Invoke-Nem $argList 480
        if (Test-Path -LiteralPath $log) { Get-Content -Encoding UTF8 -LiteralPath $log | ForEach-Object { Write-Host $_ } }
    }
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    # 終わった直後は WebView2 の子が場を掴んでいる。放すまで待って消す（最大 15 秒）
    for ($i = 0; $i -lt 30 -and (Test-Path -LiteralPath $tmp); $i++) {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $tmp) { Start-Sleep -Milliseconds 500 }
    }
}
if ($registryFailed -and $code -eq 0) { $code = 1 }
exit $code
