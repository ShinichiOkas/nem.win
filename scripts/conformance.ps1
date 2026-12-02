# 共通仕様の確かめ（conformance.md の 2 段）: 隔離した環境で nem を窓なしで走らせる。
#   1) 登録簿の突き合わせ: --dump-registry → external\nem.mac\scripts\spec-diff.py（Python は OS にある物。パッケージは要らない）
#   2) 振る舞いの台本: --conformance
#   powershell -File scripts\conformance.ps1 [-Exe build\nem.exe] [-Out <出力のディレクトリ>] [-Only 01*,07*]
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Only = @(),
    [string]$ScriptDir = "",   # 台本の置き場（省けば共通仕様の台本）
    [switch]$SkipRegistry,
    [switch]$SkipScripts
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
if (-not $Out) { $Out = Join-Path $repo "build\conformance" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-spec-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $PSScriptRoot "lock.ps1")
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
    # 固有と決めた物・Mac 追従待ちの既知（scripts\spec-allow-win.json）
    $allow = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot "spec-allow-win.json") | ConvertFrom-Json
    if (-not $SkipRegistry) {
        $reg = Join-Path $Out "registry.json"
        $null = Invoke-Nem @("--dump-registry", ('"' + $reg + '"')) 90
        $env:PYTHONIOENCODING = "utf-8"
        [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
        $diff = & python -I (Join-Path $repo "external\nem.mac\scripts\spec-diff.py") (Join-Path $repo "external\nem.mac\docs\spec\generated\registry.json") $reg
        [System.IO.File]::WriteAllLines((Join-Path $Out "spec-diff.txt"), [string[]]$diff)
        # spec-diff.py は --allow を渡すと使い方を出すだけになる（K-SPEC-1）ので、固有と決めた物（scripts\spec-allow-win.json の options）はここで除く
        $must = @($diff | Where-Object { $_ -like "MUST:*" } | Where-Object { $line = $_; @($allow.options | Where-Object { $line -like "MUST: option $_.*" }).Count -eq 0 })
        # nem.win が正で nem.mac が追従する既知の食い違い（macPendingRegistry）は一覧で出すだけにして、失敗にしない
        $pending = @($must | Where-Object { $allow.macPendingRegistry -contains $_ })
        $must = @($must | Where-Object { $allow.macPendingRegistry -notcontains $_ })
        $pending | ForEach-Object { Write-Host "[spec] Mac 追従待ちの既知: $_" }
        $must | ForEach-Object { Write-Host $_ }
        if (-not ($diff | Where-Object { $_ -like "--- *" })) { Write-Host "[spec] FAIL: spec-diff.py が結果を出さない"; $registryFailed = $true }
        else { Write-Host ("--- registry: {0} must（固有として除いた後・Mac 追従待ちの既知 {1} 件を除く）" -f $must.Count, $pending.Count); $registryFailed = $must.Count -gt 0 }
    }
    if (-not $SkipScripts) {
        $sharedDefault = $false
        if (-not $ScriptDir) { $ScriptDir = Join-Path $repo "external\nem.mac\docs\spec\conformance"; $sharedDefault = $true }
        $scripts = @(Get-ChildItem -LiteralPath $ScriptDir -Filter *.json | Sort-Object Name)
        # 偽の提供元が要る台本（needsFakeProvider）は、共通仕様の台本の既定の走りでは外す。scripts\generate-test.ps1・doctor-test.ps1 が偽の提供元を立てて通す
        if ($sharedDefault) { $scripts = @($scripts | Where-Object { $allow.needsFakeProvider -notcontains $_.BaseName }) }
        $Only = @($Only | ForEach-Object { $_ -split "," } | Where-Object { $_ })   # powershell -File は "a,b" を 1 つで渡す
        if ($Only.Count -gt 0) { $scripts = @($scripts | Where-Object { $n = $_.Name; @($Only | Where-Object { $n -like $_ }).Count -gt 0 }) }
        if ($scripts.Count -eq 0) { Write-Host "[spec] FAIL: no scripts"; exit 1 }   # 台本が 0 本なら nem を起こさない
        $log = Join-Path $Out "conformance.txt"
        if (Test-Path -LiteralPath $log) { Remove-Item -LiteralPath $log }
        $argList = @("--conformance", ('"' + $log + '"')) + @($scripts | ForEach-Object { '"' + $_.FullName + '"' })
        $code = Invoke-Nem $argList 480
        if (Test-Path -LiteralPath $log) {
            $knownFail = 0; $unknownFail = 0
            foreach ($l in @(Get-Content -Encoding UTF8 -LiteralPath $log)) {
                if ($sharedDefault -and $l -match '^FAIL (\S+) #(\d+):' -and $allow.macPendingScripts.PSObject.Properties.Name -contains $Matches[1] -and @($allow.macPendingScripts.($Matches[1])) -contains [int]$Matches[2]) {
                    $knownFail++; Write-Host ("[spec] Mac 追従待ちの既知: " + $l.Substring(0, [Math]::Min($l.Length, 160)))
                } else {
                    if ($l -like "FAIL *") { $unknownFail++ }
                    Write-Host $l
                }
            }
            # 失敗が Mac 追従待ちの既知だけなら失敗にしない（タイムアウトなど FAIL の行が無い失敗・知らない FAIL は残す）
            if ($code -ne 0 -and $code -ne 124 -and $knownFail -gt 0 -and $unknownFail -eq 0) { Write-Host "[spec] 失敗は Mac 追従待ちの既知 $knownFail 件だけ（nem.mac issue #1・docs/spec-sync.md）"; $code = 0 }
        }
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
